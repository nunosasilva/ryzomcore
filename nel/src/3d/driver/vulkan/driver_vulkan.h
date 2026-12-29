// NeL - MMORPG Framework <https://wiki.ryzom.dev/>
// Copyright (C) 2026  The Ryzom Core Community
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU Affero General Public License as
// published by the Free Software Foundation, either version 3 of the
// License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU Affero General Public License for more details.
//
// You should have received a copy of the GNU Affero General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.

#ifndef NL_DRIVER_VULKAN_H
#define NL_DRIVER_VULKAN_H

#include "stdvulkan.h"

#include "driver_vulkan_mega.h"

#include "nel/3d/driver.h"
#include "nel/3d/driver_user.h"
#include "nel/3d/vertex_buffer.h"
#include "nel/3d/index_buffer.h"
#include "nel/3d/material.h"
#include "nel/3d/texture.h"
#include "nel/3d/texture_cube.h"
#include "nel/3d/vertex_program.h"
#include "nel/3d/pixel_program.h"
#include "nel/3d/program.h"
#include "nel/3d/uniform_buffer.h"
#include "nel/3d/texture_mem.h"
#include "nel/misc/bitmap.h"
#include "nel/misc/event_emitter.h"

#if defined(NL_OS_UNIX) && !defined(NL_OS_MAC)
#include "unix_event_emitter.h"
#endif

#include <cstring>
#include <cstdlib>
#include <list>
#include <set>
#include <vector>

namespace NLVULKAN {

using namespace NL3D;
using namespace NLMISC;

/// Developer A/B environment switch. Returns the value in development builds
/// (FINAL_VERSION=0) and NULL in final builds, so a stray environment variable
/// cannot silently change rendering there. See docs/vulkan-driver-knobs.md.
inline const char *nlvkDevEnv(const char *name)
{
#if FINAL_VERSION
	(void)name;
	return NULL;
#else
	return getenv(name);
#endif
}

class CDriverVulkan;
class COcclusionQueryVulkan;

/// X11 cursor handle. The Vulkan driver only has an X11 window backend for
/// now, so this is the same type the GL3 driver uses on that platform.
#if defined(NL_OS_UNIX) && !defined(NL_OS_MAC)
typedef Cursor nlCursor;
static const nlCursor EmptyCursor = None;
#endif

/// Texture upload staging ring sizes. The initial size is what a spot load
/// needs; the loading phase can push one frame past it (tens of MiB of
/// textures in a single frame) and the ring doubles up to the maximum. In game
/// the traffic is tiny, so the ring is shrunk back once it stays below a
/// quarter of the initial size (see CDriverVulkan::swapBuffers()).
const uint32 NL_VK_STAGING_RING_INITIAL = 8u * 1024u * 1024u;
const uint32 NL_VK_STAGING_RING_MAX = 64u * 1024u * 1024u;

/// Idle shrink targets for the per-frame upload rings. The loading phase can
/// grow these rings to hundreds of MiB in a single frame while steady gameplay
/// needs only a few MiB per half; after a sustained low-water stretch the rings
/// are rebuilt at these sizes (see CDriverVulkan::swapBuffers()).
const uint32 NL_VK_VERTEX_RING_SHRINK_TARGET = 64u * 1024u * 1024u;
const uint32 NL_VK_INDEX_RING_SHRINK_TARGET = 8u * 1024u * 1024u;
const uint32 NL_VK_UNIFORM_RING_SHRINK_TARGET = 16u * 1024u * 1024u;
const uint32 NL_VK_RING_SHRINK_IDLE_FRAMES = 1800;

/// Caps for the per-frame upload rings. A ring only holds the data uploaded
/// in one frame (a snapshot of a CpuReadWrite buffer, a stream buffer, indices
/// or uniforms); 256 MiB of that is already pathological. The cap keeps a
/// runaway ring from reaching 2 GiB, where the old `newSize *= 2` growth
/// overflowed uint32 and spun forever in allocVertexRing().
// The loading screen can spend seconds in one "frame" and fill the ring with
// the buffers it prepares (measured: >128 MiB in a single frame, and the ring
// used to reach 512 MiB during a zone load). 2 GiB leaves a 1 GiB per-frame
// half; nextRingSize() uses 64-bit math and returns 0 above the cap, keeping
// the old ring.
const uint32 NL_VK_VERTEX_RING_MAX = 2u * 1024u * 1024u * 1024u;
// Every indexed draw copies its indices into this per-frame ring: vegetation
// sorted blocks and instance groups, landscape/polygon drawers, meshes, skinned
// meshes and UI quads. A loading screen can record a whole zone inside one
// "frame" (no swapBuffers for tens of seconds), so the ring must retain every
// index upload that frame's command buffer draws from. A 64 MiB ring (32 MiB
// per-frame half) was filled by the dense 2560x1440 Fairhaven teleport at
// density 1.0 with the loose far-band vegetsets: 17,076 uploads were dropped,
// 7.43 MiB of index data after the 32 MiB half filled, so the loaded frame
// needed ~40 MiB and its last vegetation/landscape draws vanished. 256 MiB
// gives a 128 MiB half, like the uniform ring; the ring still only grows when
// a frame needs it, so stock sessions keep the smaller ring.
const uint32 NL_VK_INDEX_RING_MAX = 256u * 1024u * 1024u;
// Dense vegetation scenes can exceed a 64 MiB uniform ring: the ring reached
// its cap and the last draws of the frame were dropped. 256 MiB leaves a
// 128 MiB per-frame half for the densest sessions; the ring only grows when a
// frame actually needs it, so ordinary sessions keep a smaller ring.
const uint32 NL_VK_UNIFORM_RING_MAX = 256u * 1024u * 1024u;

/// Size a ring buffer has to grow to for a `required`-byte upload: at least
/// twice the request (the ring is split in per-frame halves), at least twice
/// the current size, and never above `maxSize`. Returns 0 when that cannot be
/// done. The arithmetic is 64-bit on purpose: `size * 2` on uint32 (and an
/// uncapped `newSize *= 2`) hung the client when the vertex ring reached
/// 2 GiB.
static inline uint32 nextRingSize(uint32 current, uint32 initial, uint32 required, uint32 maxSize)
{
	const uint64 wanted = (uint64)required * 2;
	uint64 newSize = current ? current : initial;
	while (newSize < wanted || newSize <= current)
	{
		newSize *= 2;
		if (newSize > maxSize)
			return 0;
	}
	return (uint32)newSize;
}

/// Driver-side data of a compiled user vertex program.
///
/// A program is either a nelvp assembly program converted to Vulkan GLSL by
/// this driver, or a GLSL vertex program provided by the engine (the wind
/// tree, vegetable and landscape UBO programs). Both are compiled to a
/// VkShaderModule that replaces the mega vertex stage for the draws made
/// while the program is active; the mega pixel stage keeps drawing.
class CProgramDrvInfosVulkan : public IProgramDrvInfos
{
public:
	CProgramDrvInfosVulkan(CDriverVulkan *drv, ItGPUPrgDrvInfoPtrList it);
	virtual ~CProgramDrvInfosVulkan();
	virtual uint getUniformIndex(const char *name) const NL_OVERRIDE;

	CDriverVulkan					*_VkDriver;
	/// True for a nelvp program converted by convertNelvpToGLSL(): uniform
	/// writes are redirected into NelvpConstantUB at the engine's user VP
	/// binding instead of being ignored.
	bool							IsNelvpConverted;
	/// Name -> constant register map carried over from the nelvp source.
	std::map<std::string, uint>		ParamIndices;
	/// Constant registers in NlNelvpConstants (multiple of 4).
	uint32							RegisterCount;
	/// Constant register UBO, owned by this object (nelvp programs only).
	NLMISC::CRefPtr<CUniformBuffer>	NelvpConstantUB;
	/// Stable identity of the compiled shader in the pipeline cache.
	uint32							Id;
	/// Engine display name, for logs.
	std::string						DisplayName;
	/// True once the first draw using this program has been logged.
	bool							FirstDrawLogged;
	/// True when the program writes the specular colour varying; selects the
	/// mega pixel program variant, same contract as GL3's m_VPSpecularOutput.
	bool							OutputsSpecularColor;
	/// True for a glsl3vi insert program (GPU skinning / MRM geomorph). Such a
	/// program has no standalone shader: the executable is a mega vertex
	/// program variant with the engine's nlPreTransform() snippet spliced in,
	/// stored in the driver's _InsertVPShaders map instead of _UserVPShaders.
	bool							IsInsertProgram;
	/// True for a user pixel program, whose module lives in _UserPPShaders.
	bool							IsPixelProgram;
	/// CVertexBuffer texcoord flags the program writes as varyings. The pixel
	/// program uses them to decide which texCoordN to sample (bloom's blur
	/// writes four offset coordinates even though the quad has one UV set).
	uint16							WrittenTexCoords;
};

/// A Vulkan vertex buffer created on behalf of a NeL CVertexBuffer.
/// The memory is host visible and coherent: NeL writes vertex data through
/// lock()/unlock() (and through CVertexBuffer::fillBuffer when the engine keeps
/// a local copy), so the driver never has to stage uploads for vertex data.
class CVBDrvInfosVulkan : public IVBDrvInfos
{
public:
	CVBDrvInfosVulkan(CDriverVulkan *drv, ItVBDrvInfoPtrList it, CVertexBuffer *vb);
	virtual ~CVBDrvInfosVulkan();

	void	ensureCapacity(uint32 size);
	/// Retire the FullRewrite spill buffer (if any) through the driver's
	/// deferred destruction list and forget it.
	void	retireFullRewriteSpill();
	uint8	*lock(uint begin, uint end, bool readOnly);
	void	unlock(uint begin, uint end);
	/// Buffer and offset the current frame's vertices are in. Dynamic buffers
	/// point into the driver's per-frame vertex ring, static ones at their own
	/// VkBuffer.
	VkBuffer	currentBuffer() const { return _DrawBuffer; }
	uint32		currentOffset() const { return _DrawOffset; }

	/// One buffer per frame in flight for buffers the CPU rewrites in full but
	/// not necessarily every frame (skinning, water geometry). Static buffers
	/// use a single one.
	static const uint	MaxSlots = 2;
	/// True for buffers whose contents are undefined after swapBuffers
	/// (FullStream / SmallStream): their data goes to the per-frame vertex
	/// ring, so every lock gets its own storage and neither an earlier draw of
	/// this frame nor a previous frame can see a later write.
	bool		_Dynamic;
	VkBuffer	_VertexBuffer[MaxSlots];
	VkDeviceMemory	_Memory[MaxSlots];
	void		*_Mapped[MaxSlots];
	uint32		_SlotCount;
	uint32		_Slot;
	/// Swap-counter frame of the last draw that actually read each persistent
	/// slot (~0 if never). FullRewrite lock() checks slot age from these, not
	/// from lock time, so a slot written but not drawn is still reusable.
	uint64		_SlotFrame[MaxSlots];
	uint64		_LockFrame;
	/// True once a draw used the current target since the last lock (frame
	/// state flag; FullRewrite slot safety uses _SlotFrame/_SpillDrawFrame).
	bool		_Drawn;
	/// CpuReadWrite: the engine writes vertices into the buffer between draws
	/// of the same frame (MRM geomorph) and expects the driver to keep the
	/// draws it already recorded on their own copy, like GL's shadow buffer +
	/// orphaning. Such a write therefore snapshots the buffer into the vertex
	/// ring first (see lock()).
	bool		_CopyOnWrite;
	/// Swap counter of the last draw that used this buffer, ~0 if never drawn.
	uint64		_DrawFrame;
	/// Swap counter of the frame _DrawBuffer was set in. A ring copy only
	/// lives for one frame, so a draw that finds an older one (no lock this
	/// frame: an instance whose LOD needs no geomorph) falls back to the
	/// persistent buffer.
	uint64		_DrawBufferFrame;
	/// Vertex-ring generation _DrawBuffer was allocated in. Growing the ring
	/// replaces the buffer and restarts the per-frame offsets; a slice from an
	/// older generation must not be bound.
	uint32		_DrawBufferGeneration;
	/// Copy-on-write state (CpuReadWrite buffers). The engine writes such a
	/// buffer several times per frame before drawing it (skinning, morphing,
	/// geomorphing), and those writes must accumulate: one ring slice per frame
	/// and buffer, kept while it has not been drawn yet. A new slice is only
	/// taken when the previous one has already been referenced by a draw.
	uint64		_CoWFrame;
	uint32		_CoWGeneration;
	VkBuffer	_CoWBuffer;
	uint32		_CoWOffset;
	bool		_CoWDrawn;
	/// CpuReadWrite write shadow (F1). The engine writes vertices here - cached
	/// host memory, so its per-vertex MRM geomorph writes cost memory bandwidth
	/// instead of the ~0.1-0.3 GB/s of a write-combined mapping. The per-frame
	/// ring slice is copied straight from this shadow; the persistent buffer is
	/// only the fallback for a frame without a slice. unlock() therefore marks
	/// the persistent buffer stale instead of mirroring into it: the Goo fog's
	/// CpuReadWrite buffer is locked/unlocked hundreds of times per frame, and
	/// an eager mirror copied the whole buffer on every one of those unlocks
	/// (700+ MiB/frame) although only the last write is drawn.
	/// NLVK_VB_SHADOW=0 restores the old "hand the engine the ring slice"
	/// behaviour for A/B runs.
	bool		_ShadowEnabled;
	std::vector<uint8>	_WriteShadow;
	uint32		_ShadowBegin;
	uint32		_ShadowEnd;
	/// True when the shadow changed after the current slice was filled: the
	/// next draw needs a fresh slice (the recorded one must keep its vertices).
	bool		_ShadowDirty;
	/// The persistent buffer no longer matches the shadow and must be synced
	/// before a fallback draw reads it.
	bool		_ShadowPersistentDirty;
	/// Mirror the write shadow into the persistent buffer, lazily: only the
	/// fallback paths (snapshots disabled, or the ring is full) need it.
	void		syncShadowToPersistent()
	{
		if (!_ShadowPersistentDirty || !_CopyOnWrite || !_ShadowEnabled ||
			_WriteShadow.empty() || _Mapped[_Slot] == NULL || _Size == 0)
			return;
		const uint32 bytes = _Size < (uint32)_WriteShadow.size() ? _Size : (uint32)_WriteShadow.size();
		memcpy(_Mapped[_Slot], &_WriteShadow[0], bytes);
		_ShadowPersistentDirty = false;
	}
	/// Point the draw back at the persistent buffer (F9: the slot that was
	/// actually written, not always slot 0).
	/// A PartialWrite/UnsynchronizedWrite buffer has two persistent mapped slot
	/// buffers updated by flushPartialWrites(), plus the per-frame vertex ring
	/// as fallback for writes after a draw or when a slot is unavailable. At a
	/// frame boundary the pointer is cleared; flushPartialWrites() sets the
	/// buffer for the frame, and a failed fallback upload leaves it null so
	/// beginVertexDraw() skips the draw instead of reading stale vertices.
	/// A FullRewrite buffer resets to its latest backing (spill buffer or last
	/// written slot) so a draw next frame without a rewrite keeps its content.
	void		resetDrawBuffer()
	{
		if (_PartialWrite || _Dynamic)
			_DrawBuffer = VK_NULL_HANDLE;
		else if (_FullRewrite && _SpillBuffer != VK_NULL_HANDLE)
			_DrawBuffer = _SpillBuffer;
		else if (_FullRewrite && _FullRewriteTransient)
			_DrawBuffer = VK_NULL_HANDLE;
		else
			_DrawBuffer = (_Slot < _SlotCount && _Slot < MaxSlots) ? _VertexBuffer[_Slot] : VK_NULL_HANDLE;
		_DrawOffset = 0;
		_DrawBufferFrame = ~0ull;
		_DrawBufferGeneration = 0;
		_Drawn = false;
	}
	void		resetCoW()
	{
		_CoWFrame = ~0ull;
		_CoWGeneration = 0;
		_CoWBuffer = VK_NULL_HANDLE;
		_CoWOffset = 0;
		_CoWDrawn = false;
	}
	/// True when _DrawBuffer is one of the persistent slot buffers (or a
	/// FullRewrite spill buffer) rather than a per-frame vertex-ring slice.
	bool		isPersistentDrawBuffer() const
	{
		for (uint i = 0; i < MaxSlots; ++i)
			if (_VertexBuffer[i] != VK_NULL_HANDLE && _DrawBuffer == _VertexBuffer[i])
				return true;
		return _FullRewrite && _SpillBuffer != VK_NULL_HANDLE && _DrawBuffer == _SpillBuffer;
	}
	/// Frame boundary: forget last frame's copy and a draw pointer that is not
	/// from this frame. Called by the draw paths, which are the only place a
	/// stale copy can surface. A ring growth during the frame also invalidates
	/// every ring slice allocated before it, but not a persistent slot buffer.
	void		beginFrameState(uint64 now, uint32 ringGeneration)
	{
		if (_CoWFrame != now || _CoWGeneration != ringGeneration)
			resetCoW();
		if (_DrawBufferFrame != now ||
			(_DrawBufferGeneration != ringGeneration && !((_PartialWrite || _FullRewrite) && isPersistentDrawBuffer())))
			resetDrawBuffer();
	}
	/// A draw used the current copy in this frame: the next write needs a new
	/// slice so the recorded draw keeps its vertices. FullRewrite buffers
	/// stamp the actual persistent slot or spill buffer read by the draw so
	/// lock() never overwrites a backing still referenced by a recorded or
	/// in-flight frame.
	void		markDrawn(uint64 now)
	{
		if (_CoWFrame == now && _CoWBuffer != VK_NULL_HANDLE && _DrawBuffer == _CoWBuffer)
			_CoWDrawn = true;
		if (_FullRewrite)
		{
			if (_SpillBuffer != VK_NULL_HANDLE && _DrawBuffer == _SpillBuffer)
				_SpillDrawFrame = now;
			for (uint i = 0; i < _SlotCount && i < MaxSlots; ++i)
				if (_VertexBuffer[i] != VK_NULL_HANDLE && _DrawBuffer == _VertexBuffer[i])
					_SlotFrame[i] = now;
		}
	}
	/// Bytes a copy has to cover: the vertices the engine fills. Capacity can be
	/// much larger than what the engine writes, and a draw can only reference
	/// vertices below getNumVertices().
	uint32		copyLength() const
	{
		if (VertexBufferPtr != NULL)
		{
			const uint32 used = VertexBufferPtr->getNumVertices() * VertexBufferPtr->getVertexSize();
			if (used != 0 && used < _Size)
				return used;
		}
		return _Size;
	}
	/// PartialWrite / UnsynchronizedWrite: the engine writes parts of the buffer
	/// every frame (landscape tiles and fars, vegetation) and GL3 gives it a host
	/// shadow whose dirty ranges are uploaded in command-stream order. Same here:
	/// lock() hands out the shadow; the engine reports the vertices it rewrote
	/// with CVertexBuffer::invalidateRange(), and flushPartialWrites() copies only
	/// dirty pages into the persistent slot for this frame (two slots alternate so
	/// a frame still on the GPU is never overwritten).
	bool		_PartialWrite;
	std::vector<uint8>	_Shadow;
	/// Dirty-page bitset per persistent slot (64-byte pages of _Shadow). Every
	/// change is marked in all slots; a slot clears its bits when its mapped
	/// buffer has copied those pages, so a slot only copies changes since its
	/// last use instead of the whole buffer every frame.
	enum { PartialDirtyPage = 64 };
	std::vector<uint64>	_PartialDirty[MaxSlots];
	void		partialMarkDirty(uint32 begin, uint32 end);
	void		partialMarkAllDirty();
	bool		partialHasDirty(uint32 slot) const;
	uint32		partialApplyDirty(uint32 slot);
	/// Move the CVertexBuffer dirty ranges and the driver-side dirty span into
	/// the per-slot page bitsets. activeVertexBuffer() does this without
	/// copying to the GPU so a buffer that is activated but never drawn cannot
	/// accumulate unbounded dirty ranges; flushPartialWrites() uses
	/// takePartialDirty() so it still sees those deferred updates.
	bool		absorbPartialDirty(CVertexBuffer &vb);
	bool		takePartialDirty(CVertexBuffer &vb)
	{
		absorbPartialDirty(vb);
		const bool any = _PartialDirtyPending;
		_PartialDirtyPending = false;
		return any;
	}
	uint32		_DirtyBegin;
	uint32		_DirtyEnd;
	uint32		_LockBegin;
	uint32		_LockEnd;
	/// Highest byte offset ever locked for writing. Bytes beyond it have
	/// never been written and are zero in the shadow; flushPartialWrites()
	/// fills the used tail with the last written vertex instead of drawing
	/// vertices at the mirrored landscape centre (a huge spike) or NaNs.
	uint32		_WrittenHighWater;
	/// Tail already filled with duplicate vertices, so a repeated flush does
	/// not copy it again while _WrittenHighWater has not moved.
	uint32		_TailFilled;
	void		markDirty(uint32 begin, uint32 end)
	{
		if (end <= begin)
			return;
		if (_DirtyEnd <= _DirtyBegin)
		{
			_DirtyBegin = begin;
			_DirtyEnd = end;
		}
		else
		{
			_DirtyBegin = std::min(_DirtyBegin, begin);
			_DirtyEnd = std::max(_DirtyEnd, end);
		}
	}
	bool		hasDirty() const { return _DirtyEnd > _DirtyBegin; }
	void		clearDirty() { _DirtyBegin = 0; _DirtyEnd = 0; }
	VkBuffer	_DrawBuffer;
	uint32		_DrawOffset;
	uint32		_Size;
	/// FullRewrite only: when both persistent slot buffers are still referenced
	/// by a recorded draw or an in-flight frame, a write is orphaned into a
	/// fresh spill buffer (owned here until replaced and then deferred-
	/// destroyed) or, if its allocation fails, a per-frame vertex-ring slice.
	bool		_FullRewrite;
	/// FullRewrite: the latest content lives only in a per-frame ring slice (the
	/// spill/persistent fallback allocation failed). No persistent slot or spill
	/// buffer may be read as that content; a draw without a rewrite must skip
	/// and a partial rewrite that cannot recover the slice uses the host fallback
	/// scratch below (also draw-skipped) instead of copying stale vertices or
	/// returning null to callers that write through the lock.
	bool		_FullRewriteTransient;
	/// Host scratch handed out by FullRewrite lock() only when no safe GPU
	/// backing can be provided; _DrawBuffer stays null so the frame's draw is
	/// skipped and engine writers never dereference a null lock result.
	std::vector<uint8> _FullRewriteScratch;
	/// True when activeVertexBuffer() folded dirty ranges into the per-slot
	/// bitsets; the next draw still has to flush them.
	bool		_PartialDirtyPending;
	VkBuffer	_SpillBuffer;
	VkDeviceMemory	_SpillMemory;
	void		*_SpillMapped;
	/// Last swap-counter frame a draw read the spill buffer, ~0 if never.
	uint64		_SpillDrawFrame;
};

/// Driver-side data of an index buffer that has a host shadow and persistent
/// Vulkan index buffer(s): every index buffer usable by the engine's normal
/// path (not SmallStream/FullStream, not keepLocalMemory, not locked when
/// activated). Mirrors CIBDrvInfosGL3: once resident, the engine reads and
/// writes the indices through lock()/unlock() on m_Shadow, while draws bind a
/// persistent VkBuffer holding the uploaded prefix of that shadow.
///
/// Two slots are kept per index buffer. A buffer rewritten every frame is
/// uploaded to the other slot while the frame that drew the previous one is
/// still in flight; a slot is only overwritten when the last frame that drew
/// it is complete (lastDrawFrame + 2 <= current frame, the driver's two
/// frames in flight). If both slots are busy, the draw falls back to the
/// per-frame index ring instead of overwriting memory a submission still
/// reads.
class CIBDrvInfosVulkan : public IIBDrvInfos
{
public:
	static const uint SlotCount = 2;

	CIBDrvInfosVulkan(CDriverVulkan *drv, ItIBDrvInfoPtrList it, CIndexBuffer *ib);
	virtual ~CIBDrvInfosVulkan() NL_OVERRIDE;
	/// Returns the shadow base, whatever range is asked for (like GL3).
	virtual void *lock(uint first, uint last, bool readOnly) NL_OVERRIDE;
	virtual void unlock(uint first, uint last) NL_OVERRIDE;

	/// Called when the index buffer is made active, with its used index count.
	void activate(uint numIndexes);
	bool isWriteLocked() const { return m_WriteLock; }
	/// True when the current slot holds the first end bytes of the shadow.
	bool inBuffer(uint32 end) const
	{
		return !m_Dirty && end <= m_UploadedBytes && m_Buffer[m_CurrentSlot] != VK_NULL_HANDLE;
	}
	/// The shadow indices, also the source of the ring fallback path.
	const uint8 *getIndices() const { return m_Shadow.empty() ? NULL : &m_Shadow[0]; }
	uint32 shadowSize() const { return (uint32)m_Shadow.size(); }
	uint32 activeBytes() const { return m_ActiveBytes; }
	VkBuffer currentBuffer() const { return m_Buffer[m_CurrentSlot]; }
	/// Upload the first endBytes of the shadow into a slot no recorded or
	/// in-flight frame can still read. Returns false if both slots are busy or
	/// the allocation failed; the caller then falls back to the index ring.
	bool upload(CDriverVulkan &drv, uint32 endBytes, uint64 frame);
	/// Record that the current slot is read by a draw of `frame`.
	void markDrawn(uint64 frame) { m_SlotFrame[m_CurrentSlot] = frame; }

private:
	bool slotSafe(uint slot, uint64 frame) const
	{
		return m_SlotFrame[slot] == ~0ull || m_SlotFrame[slot] + 2 <= frame;
	}
	bool ensureSlotBuffer(CDriverVulkan &drv, uint slot, uint32 size);

	CDriverVulkan *m_Driver;
	std::vector<uint8> m_Shadow; // capacity * index size
	VkBuffer m_Buffer[SlotCount];
	VkDeviceMemory m_Memory[SlotCount];
	void *m_Mapped[SlotCount];
	uint32 m_BufferSize[SlotCount];
	/// Last frame that drew from each slot, ~0ull if never drawn.
	uint64 m_SlotFrame[SlotCount];
	/// Slot holding the latest uploaded shadow prefix.
	uint32 m_CurrentSlot;
	uint32 m_UploadedBytes;
	/// Used size (numIndexes * indexBytes) requested by activate().
	uint32 m_ActiveBytes;
	bool m_Dirty;
	bool m_WriteLock;
};

/// Sampler state of an ITexture, as the driver has to translate it for
/// Vulkan. Samplers are immutable objects, so every distinct state gets one
/// VkSampler, shared by all the textures that ask for it. The fields hold the
/// ITexture enums (TWrapMode/TMagFilter/TMinFilter), not the VkFilter ones, so
/// that the key is easy to compare with the engine state.
struct CSamplerState
{
	CSamplerState()
		: WrapS(ITexture::Repeat), WrapT(ITexture::Repeat),
		  MagFilter(ITexture::Linear), MinFilter(ITexture::LinearMipMapLinear),
		  Aniso(1), Cube(false)
	{}

	uint8	WrapS;
	uint8	WrapT;
	uint8	MagFilter;
	uint8	MinFilter;
	/// Effective anisotropy (1 = isotropic). Already clamped to the device
	/// limit and to 1 when the samplerAnisotropy feature is unavailable.
	uint8	Aniso;
	/// Cube samplers always clamp: a face must never wrap into its neighbour.
	bool	Cube;

	bool operator<(const CSamplerState &o) const
	{
		if (WrapS != o.WrapS) return WrapS < o.WrapS;
		if (WrapT != o.WrapT) return WrapT < o.WrapT;
		if (MagFilter != o.MagFilter) return MagFilter < o.MagFilter;
		if (MinFilter != o.MinFilter) return MinFilter < o.MinFilter;
		if (Aniso != o.Aniso) return Aniso < o.Aniso;
		return Cube < o.Cube;
	}

	bool operator==(const CSamplerState &o) const
	{
		return WrapS == o.WrapS && WrapT == o.WrapT && MagFilter == o.MagFilter &&
			MinFilter == o.MinFilter && Aniso == o.Aniso && Cube == o.Cube;
	}
};

/// A Vulkan texture created on behalf of a NeL ITexture.
struct CTextureVulkan
{
	CTextureVulkan()
		: Image(VK_NULL_HANDLE), Memory(VK_NULL_HANDLE), MemorySize(0), View(VK_NULL_HANDLE), Sampler(VK_NULL_HANDLE)
		, DepthImage(VK_NULL_HANDLE), DepthMemory(VK_NULL_HANDLE), DepthView(VK_NULL_HANDLE), DepthSampler(VK_NULL_HANDLE)
		, DepthLayout(VK_IMAGE_LAYOUT_UNDEFINED)
		, Framebuffer(VK_NULL_HANDLE), Width(0), Height(0), MipLevels(1), Layers(1), Cube(false), HasAlpha(false), Uploaded(false)
		, Compressed(false), CompressFromRGBA(false), SourceFormat(CBitmap::DonTKnow), Format(VK_FORMAT_UNDEFINED), Usage(0)
		, Layout(VK_IMAGE_LAYOUT_UNDEFINED), DepthTarget(-1)
	{
		for (uint i = 0; i < 6; ++i)
		{
			FaceViews[i] = VK_NULL_HANDLE;
			FaceFramebuffers[i] = VK_NULL_HANDLE;
		}
	}

	VkImage			Image;
	VkDeviceMemory	Memory;
	/// Bytes allocated for Memory, from VkMemoryRequirements.
	VkDeviceSize	MemorySize;
	VkImageView		View;
	/// Handle into CDriverVulkan::_Samplers, not owned by this texture: any
	/// texture with the same ITexture sampler state shares it, and the driver
	/// destroys them all at shutdown.
	VkSampler		Sampler;
	/// State Sampler was built from, so a bind can skip the cache lookup when
	/// the engine has not changed the texture's wrap/filter mode.
	CSamplerState	SamplerState;
	/// Dedicated sampled depth attachment for render targets that asked for
	/// one (water reflection targets): same size as the colour image, usage
	/// DEPTH_STENCIL_ATTACHMENT | SAMPLED, owned by this texture.
	VkImage			DepthImage;
	VkDeviceMemory	DepthMemory;
	VkImageView		DepthView;
	/// Clamp/nearest sampler for DepthView (handle into the shared sampler cache).
	VkSampler		DepthSampler;
	/// Current layout of DepthImage (UNDEFINED -> depth attachment -> shader read).
	VkImageLayout	DepthLayout;
	/// Created when the texture is used as a render target, so that one image
	/// is both the colour attachment and the sampled texture. Always built
	/// with the offscreen render pass. Unused for cube targets, which need one
	/// framebuffer per face (FaceFramebuffers) instead.
	VkFramebuffer	Framebuffer;
	/// Cube render targets: a 2D, single-layer view of each face. Vulkan
	/// samples the cube image through View, but renders into one face at a
	/// time through these views (a framebuffer attachment cannot be a cube).
	VkImageView		FaceViews[6];
	VkFramebuffer	FaceFramebuffers[6];
	uint32			Width;
	uint32			Height;
	/// Number of mip levels the image was created with.
	uint32			MipLevels;
	uint32			Layers;
	/// True for a cube map uploaded as a VK_IMAGE_VIEW_TYPE_CUBE image with
	/// six array layers. Cube textures are only sampled by the mega path.
	bool			Cube;
	bool			HasAlpha;
	bool			Uploaded;
	/// True only when every mip/face has been uploaded. Region uploads set
	/// True when the pixels are kept compressed (DXTC uploaded as a BC
	/// format), which makes the driver keep the texture bitmap compressed and
	/// upload raw blocks instead of converting every texel to RGBA.
	bool			Compressed;
	/// True when the source bitmap is RGBA and the image is BC3: the upload
	/// path compresses each mip on the CPU (ForceDXTCCompression).
	bool			CompressFromRGBA;
	CBitmap::TType	SourceFormat;
	/// VkFormat of Image: NL_VK_TEXTURE_FORMAT for uncompressed textures,
	/// the matching BC format for compressed ones.
	VkFormat		Format;
	/// Usage flags the image was created with; render targets need
	/// COLOR_ATTACHMENT usage and are recreated if they were created without.
	VkImageUsageFlags	Usage;
	/// Current layout of Image. Sampled descriptors assume SHADER_READ_ONLY,
	/// which is where both uploads and render-target passes leave the image.
	VkImageLayout	Layout;
	/// Index in CDriverVulkan::_DepthTargets of the depth/stencil attachment
	/// shared with the other targets of this size (-1 when not a target).
	sint32			DepthTarget;
};

/// Driver-side data of one NeL texture. Owned by the texture's
/// ITexture::TextureDrvShare, so it lives exactly as long as an ITexture points
/// at it: when the engine frees a texture, the image is destroyed instead of
/// staying in the driver for the whole session. Textures that use the engine
/// sharing system (CTextureFile with sharing on, cube textures) share one
/// instance through the driver's name map, like the GL and GL3 drivers do.
class CTextureDrvInfosVulkan : public ITextureDrvInfos
{
public:
	CTextureDrvInfosVulkan(IDriver *drv, ItTexDrvInfoPtrMap it, CDriverVulkan *driver)
		: ITextureDrvInfos(drv, it), _Driver(driver), TextureMemory(0), LastUploadStagedFrame(~0ull) {}
	~CTextureDrvInfosVulkan() NL_OVERRIDE;

	/// For Debug info. Return the memory cost of this texture.
	uint getTextureMemoryUsed() const NL_OVERRIDE { return TextureMemory; }

	CDriverVulkan			*_Driver;
	CTextureVulkan			Texture;
	/// Device memory used by Texture (sum of all mip levels).
	uint32					TextureMemory;
	/// _SwapBufferCounter of the last upload staged for this texture. When a
	/// texture that requiresInFrameVersions() is updated again in the same
	/// frame, the new content goes to a fresh image instead of overwriting the
	/// one the frame's earlier draws already reference (Vulkan submits all
	/// texture copies before the frame's draws).
	uint64					LastUploadStagedFrame;
};

/// Per-frame-slot scene target for the monitor-color post-process. The scene
/// pass renders into this RGBA8 image (with its own depth attachment, like any
/// offscreen target) instead of the swapchain, so two frames in flight can be
/// recorded against two different scene images; the final present pass then
/// samples it and draws into the swapchain image. The two colour + two depth
/// images cost about 2 x 8 bytes per swapchain pixel while the pass is active;
/// they are retained after it is disabled, until the swapchain is recreated or
/// the driver shuts down.
struct CSceneTargetVulkan
{
	CSceneTargetVulkan()
		: Framebuffer(VK_NULL_HANDLE), DepthImage(VK_NULL_HANDLE), DepthMemory(VK_NULL_HANDLE)
		, DepthView(VK_NULL_HANDLE), DepthInitialized(false), Width(0), Height(0) {}

	CTextureVulkan	Texture;
	VkFramebuffer	Framebuffer;
	VkImage		DepthImage;
	VkDeviceMemory	DepthMemory;
	VkImageView		DepthView;
	/// False until the depth image has been transitioned out of UNDEFINED layout.
	bool			DepthInitialized;
	uint32			Width;
	uint32			Height;
};

/// Depth/stencil attachment shared by every offscreen target of a given size,
/// like GL3's CDepthStencilFBO cache. The image is never destroyed before the
/// device: targets of that size may come and go.
struct CDepthTargetVulkan
{
	CDepthTargetVulkan()
		: Image(VK_NULL_HANDLE), Memory(VK_NULL_HANDLE), View(VK_NULL_HANDLE)
		, Format(VK_FORMAT_UNDEFINED), Width(0), Height(0), Initialized(false) {}

	VkImage			Image;
	VkDeviceMemory	Memory;
	VkImageView		View;
	VkFormat		Format;
	uint32			Width;
	uint32			Height;
	/// False until the image has been transitioned out of UNDEFINED layout by
	/// the first render pass that uses it.
	bool			Initialized;
};

/// Descriptor-set layout variants of the mega path. The builtin mega shader
/// declares bindings 0-3; a normal user vertex program adds binding 4; glsl3vi
/// insert programs add bindings 4/6; user pixel programs and the driver's water
/// pixel stage add binding 5. Keeping unused bindings out of the layout shrinks
/// the descriptor set and the dynamic offset list passed per draw.
enum EMegaDescLayout
{
	MegaDescLayoutCompact = 0, // bindings 0-3 + samplers, 4 dynamic offsets
	MegaDescLayoutUserVP = 1,  // bindings 0-4 + samplers, 5 dynamic offsets
	MegaDescLayoutFull = 2,    // bindings 0-6 + samplers, 7 dynamic offsets
	MegaDescLayoutCount = 3
};

/// Number of dynamic uniform buffer bindings (and dynamic offsets) in a mega
/// descriptor set layout. Bindings 0..count-1 are all dynamic UBOs.
inline uint megaDescLayoutUbCount(EMegaDescLayout layout)
{
	switch (layout)
	{
	case MegaDescLayoutCompact: return 4;
	case MegaDescLayoutUserVP: return 5;
	case MegaDescLayoutFull: return 7;
	default: return 4;
	}
}

/// Pipeline state key: everything that changes the created VkPipeline.
struct CPipelineKey
{
	CPipelineKey()
	{
		memset(this, 0, sizeof(*this));
		FrontFace = VK_FRONT_FACE_CLOCKWISE;
		DepthCompare = VK_COMPARE_OP_LESS_OR_EQUAL;
	}
	uint32	VertexFormat;      // hash of the CVertexBuffer layout (format + value types)
	uint32	VertexFlags;       // CVertexBuffer format bits (attribute presence)
	uint32	VertexStride;
	uint32	Topology;
	uint32	BlendEnable;
	uint32	SrcBlend;
	uint32	DstBlend;
	uint32	BlendOp;
	uint32	DepthTest;
	uint32	DepthWrite;
	uint32	DepthCompare;
	uint32	CullMode;
	uint32	FrontFace;
	uint32	ColorWriteMask;
	uint32	AlphaTest;
	uint32	HasTexture0;
	uint32	AlphaBlendBits;
	uint32	Mega;             // use the mega VP/PP instead of the simple shader
	uint32	MegaCube;         // mega PP samples a cubemap at sampler1 (Specular)
	uint32	UserVP;           // active user vertex program id (0 = builtin mega VP)
	uint32	UserVPInsert;     // the id refers to a glsl3vi insert mega VP variant
	uint32	MegaSpecular;     // mega PP adds the specularColor varying (from the VP)
	uint32	Target;           // render pass the pipeline is used with (0 = swapchain, 1 = offscreen)
	uint32	UserPP;           // active user pixel program id (0 = builtin mega PP)
	uint32	WaterPP;          // water pixel stage (CMaterial::Water with the water VP)
	uint32	WaterCalcRefl;    // water PP derives alpha from the per-vertex reflectivity
	uint32	WaterDiffuse;     // water PP multiplies the colour map (stage 3)
	uint32	WaterDepth;       // water PP samples reflected-scene depth (sampler4) for weighted re-aim
	uint32	SimpleCube0;      // simple shader: stage 0 is a cube, sampled with .xyz

	bool operator==(const CPipelineKey &o) const { return memcmp(this, &o, sizeof(*this)) == 0; }
	bool operator<(const CPipelineKey &o) const { return memcmp(this, &o, sizeof(*this)) < 0; }
};

/// Mega descriptor layout selected for a pipeline key. Derived from the same
/// shader-variant fields that pick the vertex/pixel programs, so the pipeline
/// layout created for a key always matches the descriptor set bound for it.
/// WaterPP is the built-in water pixel program, which declares binding 5.
inline EMegaDescLayout megaDescLayoutFromKey(const CPipelineKey &key)
{
	if (key.UserPP != 0 || key.UserVPInsert != 0 || key.WaterPP != 0)
		return MegaDescLayoutFull;
	if (key.UserVP != 0)
		return MegaDescLayoutUserVP;
	return MegaDescLayoutCompact;
}

/// Same mapping as the GL3 driver: only the shaders the driver implements are
/// passed through, everything else renders as a plain textured material.
inline CMaterial::TShader getSupportedShader(CMaterial::TShader shader)
{
	switch (shader)
	{
	case CMaterial::Normal:
	case CMaterial::UserColor:
	case CMaterial::LightMap:
	case CMaterial::Specular:
		return shader;
	default:
		return CMaterial::Normal;
	}
}

/// Material-derived fields of the mega object UBO that do not depend on the
/// object, lights, camera or pass state. Cached with the per-material draw
/// state; the initial memset of _MaterialStateCache zeroes all entries.
struct SMaterialObjectState
{
	CRGBAF					Ambient;
	CRGBAF					Emissive;
	sint32					TexGenMode[IDRV_MAT_MAXTEXTURES];
	uint16					TexGenVertexBits;
	uint8					RtFlipMask;
	uint8					AddEmissive;
};

/// Cache slot of a material pointer: same multiplicative hash the material
/// state cache has always used, shared by the draw-state update and the mega
/// UBO staging so they always look at the same entry.
inline uint32 materialStateCacheSlot(const CMaterial &mat)
{
	const uint32 matHash = (uint32)((uintptr_t)&mat >> 4) * 2654435761u;
	return matHash >> (32 - 12);
}

/// Derived draw state of one material, kept per material pointer. A 64-bit
/// fingerprint of the raw material fields (plus the pointer itself) guards
/// the hit, so an unchanged material skips re-reading and re-converting every
/// field on each draw.
struct SMaterialStateCache
{
	const CMaterial			*Material;
	/// Fingerprint of the raw material fields the derived state comes from.
	/// Besides detecting a missed touched flag, this guards against a new
	/// material constructed at an address that a destroyed one used.
	uint64					Signature;
	uint8					BlendEnabled;
	uint8					SrcBlend;
	uint8					DstBlend;
	uint8					DepthWrite;
	uint8					TwoSided;
	uint8					Lighting;
	uint8					LightedVertexColor;
	uint8					AlphaTest;
	uint32					DepthFunc;
	float					AlphaRef;
	float					ZBias;
	CMaterial::TShader		Shader;
	CRGBA					Color;
	uint32					TexEnv[4];
	/// Material-derived object UBO fields, rebuilt on a cache miss.
	SMaterialObjectState	Object;
	/// Static material UBO template, built lazily on first mega draw and
	/// reused while MaterialUBOValid is set. Invalidated on a cache miss or
	/// when a user texture matrix changed without a signature change.
	CMaterialUBOData		MaterialUBO;
	uint8					MaterialUBOValid;
	/// Offset of the material block already staged in this frame's uniform
	/// ring half. A material drawn repeatedly in one frame (same material
	/// state, ring generation and active texture mask) reuses it instead of
	/// copying the block again. Per-frame only (the ring half is reset at
	/// the next frame boundary) and invalidated with MaterialUBOValid.
	uint32					MaterialUBOOffset;
	uint64					MaterialUBOOffsetFrame;
	uint32					MaterialUBOOffsetGeneration;
	uint32					MaterialUBOOffsetTextureMask;
	uint8					MaterialUBOOffsetValid;
};

/// Key of a cached mega descriptor set: the layout variant, the sampler
/// views/samplers bound for the eight stages, plus the buffers/ranges of the
/// user program bindings (4-6) present in that layout. All uniform buffers use
/// dynamic offsets, so their per-draw offsets are not part of the key.
struct SMegaDescCacheKey
{
	SMegaDescCacheKey()
		: Layout(MegaDescLayoutCompact)
	{
		memset(Views, 0, sizeof(Views));
		memset(Samplers, 0, sizeof(Samplers));
		memset(UBBuffers, 0, sizeof(UBBuffers));
		memset(UBRanges, 0, sizeof(UBRanges));
	}
	EMegaDescLayout Layout;
	VkImageView Views[NL_VK_MEGA_SAMPLER_COUNT];
	VkSampler Samplers[NL_VK_MEGA_SAMPLER_COUNT];
	/// User vertex/pixel/skeleton block buffers and ranges (bindings 4-6).
	/// The offsets are dynamic; the buffer (the uniform ring or the dummy
	/// user buffer) and the range are part of the descriptor itself. Entries
	/// for bindings absent from Layout stay zeroed.
	VkBuffer UBBuffers[3];
	uint32 UBRanges[3];
	bool operator==(const SMegaDescCacheKey &o) const
	{
		if (Layout != o.Layout)
			return false;
		for (uint i = 0; i < NL_VK_MEGA_SAMPLER_COUNT; ++i)
			if (Views[i] != o.Views[i] || Samplers[i] != o.Samplers[i])
				return false;
		for (uint i = 0; i < 3; ++i)
			if (UBBuffers[i] != o.UBBuffers[i] || UBRanges[i] != o.UBRanges[i])
				return false;
		return true;
	}
};
/// Open-addressed cache slot. Generation invalidates all entries without
/// clearing the key memory; an entry from an older generation is empty.
struct SMegaDescCacheEntry
{
	SMegaDescCacheKey Key;
	VkDescriptorSet Set;
	uint64 Hash;
	uint32 Generation;
	uint32 _pad; // 4 (trailing padding)
};

/// A compiled pipeline for a given key.
struct CPipelineVulkan
{
	VkPipeline			Pipeline;
};

/// Key of a glsl3vi mega vertex program variant: the insert program id plus
/// the two GL3 variant bits. Only (fogOrPpl=1, hwClip=0) is generated: the
/// mega pixel stage is always the fog/PPL variant and the clip planes are
/// folded at draw time from the camera UBO (see megavkVPGenerate). Keeping the
/// bits in the key leaves room for the remaining variants without invalidating
/// the insert program identity.
inline uint64 insertVertexShaderKey(uint32 programId, uint fogOrPpl, uint hwClip)
{
	return ((uint64)programId << 2) | ((uint64)(fogOrPpl & 1u) << 1) | (hwClip & 1u);
}

class CDriverVulkan : public IDriver
{
	friend class COcclusionQueryVulkan;
	friend class CIBDrvInfosVulkan;
public:
	CDriverVulkan();
	virtual ~CDriverVulkan();

	virtual bool init(uintptr_t windowIcon, emptyProc exitFunc) override;
	virtual bool release() override;
	virtual bool activate() override;
	virtual bool isLost() const override;
	virtual bool isActive() override;
	virtual bool flushTextureUploads() override;
	virtual bool isWindowMinimized() const override;
	virtual void restoreWindow() override;
	virtual void setMinimizedWindowPictureSupplied(bool supplied) override;
	virtual bool isMinimizedWindowPictureWanted() const override;
	virtual uint64 getSwapBufferCounter() const override;
	virtual void disableHardwareVertexProgram() override;
	virtual void disableHardwarePixelProgram() override;
	virtual void disableHardwareVertexArrayAGP() override;
	virtual void disableHardwareTextureShader() override;
	virtual bool setDisplay(nlWindow wnd, const GfxMode& mode, bool show, bool resizeable) override;
	virtual bool setMode(const GfxMode &mode) override;
	virtual bool getModes(std::vector<GfxMode> &modes) override;
	virtual void setWindowTitle(const ucstring &title) override;
	virtual void setWindowIcon(const std::vector<NLMISC::CBitmap> &bitmaps) override;
	virtual void setWindowPos(sint32 x, sint32 y) override;
	virtual void showWindow(bool show) override;
	virtual bool getCurrentScreenMode(GfxMode &mode) override;
	virtual void beginDialogMode() override;
	virtual void endDialogMode() override;
	virtual nlWindow getDisplay() override;
	virtual bool supportMonitorColorProperties() const override;
	virtual bool setMonitorColorProperties(const CMonitorColorProperties &properties) override;
	virtual emptyProc getWindowProc() override;
	virtual bool copyTextToClipboard(const std::string &text) override;
	virtual bool pasteTextFromClipboard(std::string &text) override;
	virtual uint8 getBitPerPixel() override;
	virtual void getWindowSize(uint32 &width, uint32 &height) override;
	virtual void getWindowPos(sint32 &x, sint32 &y) override;
	virtual bool clear2D(CRGBA rgba) override;
	virtual bool clearZBuffer(float zval) override;
	virtual bool clearStencilBuffer(sint stencilval) override;
	virtual void setColorMask(bool bRed, bool bGreen, bool bBlue, bool bAlpha) override;

	virtual void getBuffer(CBitmap &bitmap) override;
	virtual void getZBuffer(std::vector<float> &zbuffer) override;
	virtual void getBufferPart(CBitmap &bitmap, NLMISC::CRect &rect) override;
	virtual void getZBufferPart(std::vector<float> &zbuffer, NLMISC::CRect &rect) override;
	virtual bool fillBuffer(CBitmap &bitmap) override;
	virtual void setDepthRange(float znear, float zfar) override;
	virtual void getDepthRange(float &znear, float &zfar) const override;
	virtual bool isTextureExist(const ITexture &tex) override;
	virtual bool setupTexture(ITexture &tex) override;
	virtual bool setupTextureEx(ITexture &tex, bool bUpload, bool &bAllUploaded, bool bMustRecreateSharedTexture) override;
	virtual bool uploadTexture(ITexture &tex, NLMISC::CRect &rect, uint8 nNumMipMap) override;
	virtual bool uploadTextureCube(ITexture &tex, NLMISC::CRect &rect, uint8 nNumMipMap, uint8 nNumFace) override;
	virtual void forceDXTCCompression(bool dxtcComp) override;
	virtual void setAnisotropicFilter(sint filter) override;
	virtual uint getAnisotropicFilter() const override;
	virtual uint getAnisotropicFilterMaximum() const override;
	virtual void forceTextureResize(uint divisor) override;
	virtual uint getNbTextureStages() const override;
	virtual void getNumPerStageConstant(uint &lightedMaterial, uint &unlightedMaterial) const override;
	virtual bool isTextureRectangle(ITexture *tex) const override;
	virtual bool supportNonPowerOfTwoTextures() const override;
	virtual bool stretchRect(ITexture *srcText, NLMISC::CRect &srcRect, ITexture *destText, NLMISC::CRect &destRect) override;
	virtual bool setupMaterial(CMaterial &mat) override;
	virtual void startSpecularBatch() override;
	virtual void endSpecularBatch() override;
	virtual sint beginMaterialMultiPass() override;
	virtual void setupMaterialPass(uint pass) override;
	virtual void endMaterialMultiPass() override;
	virtual bool supportPerPixelLighting(bool specular) const override;
	virtual bool supportWorldSpacePPL() const override;
	virtual void setFrustum(float left, float right, float bottom, float top, float znear, float zfar, bool perspective) override;
	virtual void setFrustumMatrix(CMatrix &frust) override;
	virtual CMatrix getFrustumMatrix() override;
	virtual float getClipSpaceZMin() const override;
	virtual void setupViewMatrix(const CMatrix &mtx) override;
	virtual void setupViewMatrixEx(const CMatrix &mtx, const CVector &cameraPos) override;
	virtual void setupModelMatrix(const CMatrix &mtx) override;
	virtual CMatrix getViewMatrix() const override;
	virtual void forceNormalize(bool normalize) override;
	virtual bool isForceNormalize() const override;
	virtual bool supportVertexBufferHard() const override;
	virtual bool supportVolatileVertexBuffer() const override;
	virtual bool supportIndexOffset() const override;
	virtual bool slowUnlockVertexBufferHard() const override;
	virtual uint getMaxVerticesByVertexBufferHard() const override;
	virtual bool initVertexBufferHard(uint agpMem, uint vramMem) override;
	virtual uint32 getAvailableVertexAGPMemory() override;
	virtual uint32 getAvailableVertexVRAMMemory() override;
	virtual bool activeVertexBuffer(CVertexBuffer &VB) override;
	virtual bool activeIndexBuffer(CIndexBuffer &IB) override;
	virtual bool renderLines(CMaterial &mat, uint32 firstIndex, uint32 nlines) override;
	virtual bool renderTriangles(CMaterial &mat, uint32 firstIndex, uint32 ntris) override;
	virtual bool renderSimpleTriangles(uint32 firstIndex, uint32 ntris) override;
	virtual bool renderRawPoints(CMaterial &mat, uint32 startIndex, uint32 numPoints) override;
	virtual bool renderRawLines(CMaterial &mat, uint32 startIndex, uint32 numLines) override;
	virtual bool renderRawTriangles(CMaterial &mat, uint32 startIndex, uint32 numTris) override;
	virtual bool renderLinesWithIndexOffset(CMaterial &mat, uint32 firstIndex, uint32 nlines, uint indexOffset) override;
	virtual bool renderTrianglesWithIndexOffset(CMaterial &mat, uint32 firstIndex, uint32 ntris, uint indexOffset) override;
	virtual bool renderSimpleTrianglesWithIndexOffset(uint32 firstIndex, uint32 ntris, uint indexOffset) override;
	virtual bool renderRawQuads(CMaterial &mat, uint32 startVertex, uint32 numQuads) override;
	virtual void mapTextureStageToUV(uint stage, uint uv) override;
	virtual bool swapBuffers() override;
	virtual void setSwapVBLInterval(uint interval) override;
	virtual uint getSwapVBLInterval() override;
	virtual void profileRenderedPrimitives(CPrimitiveProfile &pIn, CPrimitiveProfile &pOut) override;
	virtual uint32 profileAllocatedTextureMemory() override;
	virtual uint32 profileSetupedMaterials() const override;
	virtual uint32 profileSetupedModelMatrix() const override;
	virtual void enableUsedTextureMemorySum(bool enable) override;
	virtual uint32 getUsedTextureMemory() const override;
	virtual void startProfileVBHardLock() override;
	virtual void endProfileVBHardLock(std::vector<std::string> &result) override;
	virtual void profileVBHardAllocation(std::vector<std::string> &result) override;
	virtual void startProfileIBLock() override;
	virtual void endProfileIBLock(std::vector<std::string> &result) override;
	virtual void profileIBAllocation(std::vector<std::string> &result) override;
	virtual bool fogEnabled() override;
	virtual void enableFog(bool enable) override;
	virtual void setupFog(float start, float end, NLMISC::CRGBA color) override;
	virtual void setupFogMode(TFogMode mode, float density) override;
	virtual float getFogStart() const override;
	virtual float getFogEnd() const override;
	virtual NLMISC::CRGBA getFogColor() const override;
	virtual TFogMode getFogMode() const override;
	virtual float getFogDensity() const override;
	virtual void setupViewport(const class CViewport &viewport) override;
	virtual void getViewport(CViewport &viewport) override;
	virtual void setupScissor(const class CScissor &scissor) override;
	virtual uint32 getImplementationVersion() const override;
	virtual sint getTotalVideoMemory() const override;
	virtual void showCursor(bool b) override;
	virtual void setMousePos(float x, float y) override;
	virtual void setCapture(bool b) override;
	virtual bool isSystemCursorCaptured() override;
	virtual void addCursor(const std::string &name, const NLMISC::CBitmap &bitmap) override;
	virtual void setCursor(const std::string &name, NLMISC::CRGBA col, uint8 rot, sint hotSpotX, sint hotSpotY, bool forceRebuild) override;
	virtual void setCursorScale(float scale) override;
	virtual bool setRenderTarget(ITexture *tex, uint32 x, uint32 y, uint32 width, uint32 height, uint32 mipmapLevel, uint32 cubeFace) override;
	virtual bool getRenderTargetSize(uint32 &width, uint32 &height) override;
	virtual bool copyTargetToTexture(ITexture *tex, uint32 offsetx, uint32 offsety, uint32 x, uint32 y, uint32 width, uint32 height, uint32 mipmapLevel) override;
	virtual bool copyTargetToTextures(const TTargetCopyRequest *requests, uint32 count, uint8 *succeeded) override;
	virtual bool textureCoordinateAlternativeMode() const override;
	virtual uint getMaxLight() const override;
	virtual void setLight(uint8 num, const CLight &light) override;
	virtual void enableLight(uint8 num, bool enable) override;
	virtual void setAmbientColor(NLMISC::CRGBA color) override;
	virtual void setPerPixelLightingLight(NLMISC::CRGBA diffuse, NLMISC::CRGBA specular, float shininess) override;
	virtual void setLightMapDynamicLight(bool enable, const CLight &light) override;
	virtual void enableLightTableMode(bool enable) override;
	virtual void setLightTableSize(uint count) override;
	virtual void setLightTableEntry(uint index, const CLight &light) override;
	virtual void setLights(const sint16 *tableIndices, const uint8 *factors, uint numLights, uint numPerPixelLights, NLMISC::CRGBA ambient, bool attenuationInFactors) override;
	virtual bool isVertexProgramEmulated() const override;
	virtual bool supportVertexProgram(CVertexProgram::TProfile profile) const override;
	virtual bool compileVertexProgram(CVertexProgram *program) override;
	virtual bool activeVertexProgram(CVertexProgram *program) override;
	virtual bool supportPixelProgram(CPixelProgram::TProfile profile) const override;
	virtual bool compilePixelProgram(CPixelProgram *program) override;
	virtual bool activePixelProgram(CPixelProgram *program) override;
	virtual bool supportGeometryProgram(CGeometryProgram::TProfile profile) const override;
	virtual bool compileGeometryProgram(CGeometryProgram *program) override;
	virtual bool activeGeometryProgram(CGeometryProgram *program) override;
	virtual void setUniform1f(TProgram program, uint index, float f0) override;
	virtual void setUniform2f(TProgram program, uint index, float f0, float f1) override;
	virtual void setUniform3f(TProgram program, uint index, float f0, float f1, float f2) override;
	virtual void setUniform4f(TProgram program, uint index, float f0, float f1, float f2, float f3) override;
	virtual void setUniform1i(TProgram program, uint index, sint32 i0) override;
	virtual void setUniform2i(TProgram program, uint index, sint32 i0, sint32 i1) override;
	virtual void setUniform3i(TProgram program, uint index, sint32 i0, sint32 i1, sint32 i2) override;
	virtual void setUniform4i(TProgram program, uint index, sint32 i0, sint32 i1, sint32 i2, sint32 i3) override;
	virtual void setUniform1ui(TProgram program, uint index, uint32 ui0) override;
	virtual void setUniform2ui(TProgram program, uint index, uint32 ui0, uint32 ui1) override;
	virtual void setUniform3ui(TProgram program, uint index, uint32 ui0, uint32 ui1, uint32 ui2) override;
	virtual void setUniform4ui(TProgram program, uint index, uint32 ui0, uint32 ui1, uint32 ui2, uint32 ui3) override;
	virtual void setUniform3f(TProgram program, uint index, const NLMISC::CVector& v) override;
	virtual void setUniform4f(TProgram program, uint index, const NLMISC::CVector& v, float f3) override;
	virtual void setUniform4f(TProgram program, uint index, const NLMISC::CRGBAF& rgba) override;
	virtual void setUniform4x4f(TProgram program, uint index, const NLMISC::CMatrix& m) override;
	virtual void setUniform4fv(TProgram program, uint index, size_t num, const float *src) override;
	virtual void setUniform4iv(TProgram program, uint index, size_t num, const sint32 *src) override;
	virtual void setUniform4uiv(TProgram program, uint index, size_t num, const uint32 *src) override;
	virtual void setUniformMatrix(TProgram program, uint index, TMatrix matrix, TTransform transform) override;
	virtual void setUniformFog(TProgram program, uint index) override;
	virtual bool isUniformProgramState() override;
	virtual bool supportCloudRenderSinglePass() const override;
	virtual bool supportBloomEffect() const override;
	virtual bool supportVertexProgramDoubleSidedColor() const override;
	virtual bool supportTextureShaders() const override;
	virtual bool supportWaterShader() const override;
	virtual bool supportWaterReflectionDepth() const override;
	virtual bool cubemapZPositiveForward() const override;
	virtual bool supportTextureAddrMode(CMaterial::TTexAddressingMode mode) const override;
	virtual void setMatrix2DForTextureOffsetAddrMode(const uint stage, const float mat[4]) override;
	virtual bool supportEMBM() const override;
	virtual bool isEMBMSupportedAtStage(uint stage) const override;
	virtual void setEMBMMatrix(const uint stage, const float mat[4]) override;
	virtual bool supportBlendConstantColor() const override;
	virtual void setBlendConstantColor(NLMISC::CRGBA col) override;
	virtual NLMISC::CRGBA getBlendConstantColor() const override;
	virtual void finish() override;
	virtual void flush() override;
	virtual void enablePolygonSmoothing(bool smooth) override;
	virtual bool isPolygonSmoothingEnabled() const override;
	virtual void swapTextureHandle(ITexture &tex0, ITexture &tex1) override;
	virtual uintptr_t getTextureHandle(const ITexture&tex) override;
	virtual bool supportMADOperator() const override;
	virtual uint getNumAdapter() const override;
	virtual bool getAdapter(uint adapter, CAdapter &desc) const override;
	virtual bool setAdapter(uint adapter) override;
	virtual bool supportOcclusionQuery() const override;
	virtual void deleteOcclusionQuery(IOcclusionQuery *oq) override;
	virtual void setCullMode(TCullMode cullMode) override;
	virtual TCullMode getCullMode() const override;
	virtual void enableStencilTest(bool enable) override;
	virtual bool isStencilTestEnabled() const override;
	virtual void stencilFunc(TStencilFunc stencilFunc, int ref, uint mask) override;
	virtual void stencilOp(TStencilOp fail, TStencilOp zfail, TStencilOp zpass) override;
	virtual void stencilMask(uint mask) override;
	virtual void enableClipPlane(uint index, bool enable) override;
	virtual void setClipPlane(uint index, const NLMISC::CPlane &plane) override;
	// Not generated (pointer return types / default implementations in IDriver).
	virtual NLMISC::IEventEmitter *getEventEmitter() override;
	virtual const char *getDriverInformation() override;
	virtual const char *getVideocardInformation() override;
	/// The legacy shadow path needs 128px cells, a total 8-texel caster margin,
	/// every visible caster (not the 16-caster in-screen budget), and refreshes
	/// up to 24 casters per frame; GL/GL3 keep the upstream scene defaults.
	uint getDefaultShadowMapTextureSize() const override { return 128u; }
	uint getDefaultShadowMapMaxCasterInScreen() const override { return 0xFFFFFFFFu; }
	uint getShadowMapCasterMargin() const override { return 8u; }
	uint getShadowMapCastersPerFrame() const override { return 24u; }
	/// A full scene reflection pass is CPU-bound here; a distant pond/fountain
	/// below this projected area keeps the envmap look instead (GL/D3D keep 0).
	float getWaterReflectionMinPixels() const override { return 256.f; }
	virtual ITexture *getRenderTarget() const override;
	virtual IOcclusionQuery *createOcclusionQuery() override;
	virtual bool bindUniformBuffer(TUBBinding binding, CUniformBuffer *ub) override;
	virtual bool supportBuiltinUBO() const override { return !_NoUBO; }
	virtual uint getMaxLightTableSize() const override;
	/// User clip planes: the vertex shaders write gl_ClipDistance from the
	/// camera UBO (mega) or the per-draw block (simple path), so the engine's
	/// water reflection passes can clip geometry below the water plane.
	/// NLVK_NOCLIP=1 is a debug switch for A/B captures: it reports no clip
	/// support and so restores the static-envmap water path.
	virtual bool supportVertexProgramClipPlanes() const override
	{
		return !_NoClip && _ShaderClipDistance;
	}
	/// The shaders fold the plane mask at draw time, so no engine-side clip
	/// variant is needed (GL3 without GLES behaves the same way per pass).
	virtual bool needVertexProgramClipVariant() const override { return false; }
	virtual bool supportLargeUBOArrays() const override { return true; }
	/// The Vulkan target copy is a direct vkCmdCopyImage from the bound offscreen target.
	virtual bool supportsDirectTargetCopy() const override { return true; }
	virtual bool isTripleBufferPipelined() const override { return false; }
	/// Last frame that can still be executing, as the engine's deferred-free
	/// queues expect it (landscape and vegetable vertex buffers free a vertex
	/// when its stamp is older than this). 0 keeps those queues from ever
	/// freeing: safe, but the allocators grow instead of reusing vertices.
	/// NLVK_VB_INFLIGHT=<n> enables it with an n-frame margin for A/B runs.
	virtual uint64 getSwapBufferInFlight() const override
	{
		return (_FrameInFlightMargin != 0 && _SwapBufferCounter > _FrameInFlightMargin)
			? _SwapBufferCounter - _FrameInFlightMargin : 0;
	}
	virtual bool isFrameReady() override { return true; }
	virtual void setPolygonMode(TPolygonMode mode) override;
	virtual void enableVertexProgramDoubleSidedColor(bool doubleSided) override;
	virtual CVertexBuffer::TVertexColorType getVertexColorFormat() const override;
	virtual void startBench(bool wantStandardDeviation, bool quick, bool reset) override;
	virtual void endBench() override;
	virtual void displayBench(class NLMISC::CLog *log) override;

private:
	// --- Window / platform ---
	Display					*_Display;
	Window					_XWindow;
	bool					_OwnWindow;
	Atom					_WmDeleteMessage;
	uint32					_WindowWidth;
	uint32					_WindowHeight;
	bool					_WindowVisible;
	GfxMode					_CurrentMode;
	/// release() started: no more frames, no more swapchain work.
	bool					_ShuttingDown;
	/// The swapchain could not be recreated (surface gone): stop presenting.
	bool					_SwapchainLost;
	/// Fatal device error (VK_ERROR_DEVICE_LOST, or a frame state that cannot
	/// be recovered): isLost() reports it to the engine and no frame is drawn.
	bool					_Lost;
	/// The surface rejected the swapchain (an acquire or present returned
	/// VK_ERROR_OUT_OF_DATE_KHR) or a mode change asked for a new one.
	/// beginFrame() replaces it before acquiring the next image: the
	/// replacement must never happen while a frame is being recorded, see
	/// recreateSwapchain().
	bool					_SwapchainOutOfDate;
	/// NLVK_PRESENT_LOG=1: trace acquire/present per frame.
	bool					_PresentLog;
	/// Results of the calls of the frame being presented (for the present log).
	VkResult				_LastAcquireResult;
	VkResult				_LastFenceResult;
	VkResult				_LastSubmitResult;
	/// Timestamp of the previous logged present, for the frame interval.
	uint64					_PresentLogLastNs;
	/// Number of frames that could not be rendered/acquired, for the log.
	uint64					_SkippedFrames;
	/// Incremented on every successful swapchain creation.
	uint32					_SwapchainGeneration;
#if defined(NL_OS_UNIX) && !defined(NL_OS_MAC)
	NLMISC::CVulkanEventEmitter _EventEmitter;
#endif

	// --- Cursors (driver_vulkan_inputs.cpp) ---
	// Port of the GL3 driver's X11 cursor handling: the engine registers
	// hardware cursor bitmaps with addCursor() and selects one every frame in
	// CViewPointer::drawCursor(), and the driver applies it to the X window so
	// the pointer shape changes with the interface context.
	/// Name of the cursor selected by setCursor(), "" before the first
	/// selection, "none" while showCursor(false) hides the pointer.
	std::string				_CurrName;
	NLMISC::CRGBA			_CurrCol;
	uint8					_CurrRot;
	uint					_CurrHotSpotX;
	uint					_CurrHotSpotY;
	float					_CursorScale;
	/// A pointer grab is active (freelook). Unlike the WM resize cursor this
	/// only keeps the pointer in the window and is not a shape.
	bool					_MouseCaptured;
	/// Blank 8x8 cursor applied while the hardware pointer is hidden.
	nlCursor				_BlankCursor;
	/// Cursor currently defined on the window, to skip redundant requests
	/// (setCursor() runs every frame) and requests on a destroyed window.
	nlCursor				_AppliedCursor;
	bool					_AlphaBlendedCursorSupported;
	bool					_AlphaBlendedCursorSupportRetrieved;
	/// XRender version * 100, 0 when the extension is missing.
	uint32					_XRenderVersion;

	class CCursor
	{
	public:
		NLMISC::CBitmap		Src;
		uint				OrigHeight;
		float				HotspotScale;
		uint				HotspotOffsetX;
		uint				HotspotOffsetY;
		sint				HotSpotX;
		sint				HotSpotY;
		nlCursor			Cursor;
		NLMISC::CRGBA		Col;
		uint8				Rot;
		Display				*Dpy;

		CCursor();
		~CCursor();
		CCursor& operator=(const CCursor &from);

		void reset();
	};

	struct CStrCaseUnsensitiveCmp
	{
		bool operator()(const std::string &lhs, const std::string &rhs) const
		{
			return NLMISC::nlstricmp(lhs, rhs) < 0;
		}
	};

	typedef std::map<std::string, CCursor, CStrCaseUnsensitiveCmp> TCursorMap;
	TCursorMap				_Cursors;

	/// RGBA cursor bitmaps are usable through XCursor ARGB or XRender.
	bool					isAlphaBlendedCursorSupported();
	/// Create the blank cursor used to hide the hardware pointer.
	void					createCursors();
	/// Free every X cursor and undefine the one on the window.
	void					releaseCursors();
	/// Reapply _CurrName, rebuilding it if 'forceRebuild' is set.
	void					updateCursor(bool forceRebuild = false);
	/// Build the X cursor for a source bitmap at _CursorScale.
	nlCursor				buildCursor(const NLMISC::CBitmap &src, NLMISC::CRGBA col, uint8 rot, sint hotSpotX, sint hotSpotY);
	/// Upload one RGBA bitmap as an X cursor.
	bool					convertBitmapToCursor(const NLMISC::CBitmap &bitmap, nlCursor &cursor, uint iconWidth, uint iconHeight, const NLMISC::CRGBA &col, sint hotSpotX, sint hotSpotY);

	// --- Vulkan core ---
	VkInstance				_Instance;
	VkDebugUtilsMessengerEXT _DebugMessenger;
	VkPhysicalDevice		_PhysicalDevice;
	VkPhysicalDeviceProperties _DeviceProps;
	VkDevice				_Device;
	VkQueue					_GraphicsQueue;
	uint32					_GraphicsFamily;
	VkSurfaceKHR			_Surface;
	VkSwapchainKHR			_Swapchain;
	VkFormat				_SwapchainFormat;
	VkExtent2D				_SwapchainExtent;
	std::vector<VkImage>	_SwapchainImages;
	std::vector<VkImageView> _SwapchainViews;
	VkRenderPass			_RenderPass;
	std::vector<VkFramebuffer> _Framebuffers;
	/// Same attachments as _RenderPass but with LOAD ops: used to resume the
	/// main pass after an offscreen target was rendered in the middle of a
	/// frame. Render-pass compatible with _RenderPass, so it shares pipelines.
	VkRenderPass			_ResumeRenderPass;
	/// Colour + depth pass for render targets (RGBA8, same depth format).
	VkRenderPass			_OffscreenRenderPass;
	/// Depth/stencil images shared by offscreen targets of the same size.
	std::vector<CDepthTargetVulkan>	_DepthTargets;

	/// Render target state. _RenderTargetTexture is NULL while the main
	/// swapchain pass is bound; while it is set, the offscreen pass of that
	/// texture is the pass being recorded (_FrameOpen is still true).
	ITexture				*_RenderTargetTexture;
	CTextureVulkan			*_RenderTargetInfo;
	/// Cube face currently bound as the render target (0 for 2D targets).
	uint32					_RenderTargetFace;
	/// Number of setRenderTarget() binds, reported with the frame counters.
	uint64					_RenderTargetBinds;
	bool					_RenderTargetLogged;
	/// Viewport of the main target, saved when an offscreen target is bound
	/// and restored by setRenderTarget(NULL), like the GL3 driver.
	CViewport				_SavedViewport;

	VkFormat				_DepthFormat;
	/// _DepthFormat can also be sampled (depth-only format with SAMPLED_IMAGE).
	bool					_SampledDepthSupported;
	// One depth/stencil image per swapchain image: frames in flight must never
	// share a depth attachment.
	std::vector<VkImage>	_DepthImages;
	std::vector<VkDeviceMemory>	_DepthMemories;
	std::vector<VkImageView>	_DepthViews;

	VkCommandPool			_CommandPool;
	std::vector<VkCommandBuffer> _CommandBuffers;
	std::vector<VkFence>	_Fences;
	std::vector<VkSemaphore> _ImageAvailable;
	std::vector<VkSemaphore> _RenderFinished;
	/// NLVK_STATS: two GPU timestamps per frame slot (start/end of the frame
	/// command buffer), used for the GPU-time column of the report.
	VkQueryPool				_GpuTimeQuery;
	bool					_GpuTimeEnabled;
	double					_GpuTimePeriod;

	// --- Occlusion queries (flares) ---
	// One query pool per frame slot. beginFrame() resets the pool of the slot
	// it is about to record, before the render pass opens, and therefore
	// never touches a query that the other in-flight frame may still use.
	// Query objects take a fresh slot at every begin(), so an object that the
	// engine reuses cannot collide with its own previous, still-pending issue.
	static const uint32		NL_VK_OCCLUSION_SLOTS = 4096;
	VkQueryPool				_OcclusionPools[2];
	uint32					_OcclusionNextSlot[2];
	/// Frame counter of the last submission that recorded into each pool.
	uint64					_OcclusionIssuedFrame[2];
	/// Frame counter whose fence has been waited. A query result is readable
	/// when its issue frame is <= this.
	uint64					_OcclusionCompletedFrame[2];
	/// VK_QUERY_CONTROL_PRECISE_BIT is only valid when the device reports
	/// occlusionQueryPrecise; without it the sample counts may be 0/1.
	bool					_OcclusionPrecise;
	/// Query objects issued into each pool in the current round. beginFrame()
	/// harvests their results before the pool is reset, so a result survives
	/// even if the engine polls it a frame later than expected.
	std::vector<COcclusionQueryVulkan *>	_OcclusionFrameQueries[2];
	bool					createOcclusionPools();
	void					harvestOcclusionQueries(uint32 frame);

	// --- User clip planes (water reflection passes) ---
	/// shaderClipDistance device feature: when false the shaders are compiled
	/// without gl_ClipDistance writes and supportVertexProgramClipPlanes()
	/// stays false, so the engine keeps the static envmap water path.
	bool					_ShaderClipDistance;
	static const uint		MaxClipPlanes = 6;
	bool					_ClipPlaneEnabled[MaxClipPlanes];
	/// Planes in the same eye space as the vertex shaders' ecPos (world plane
	/// transformed by the inverse view matrix, see setClipPlane()).
	float					_ClipPlaneEye[MaxClipPlanes][4];
	/// Mask of _ClipPlaneEnabled, staged into the camera UBO and the simple
	/// per-draw block.
	sint32					clipPlaneMask() const;

	uint32					_FrameIndex;
	uint32					_ImageIndex;
	bool					_FrameOpen;
	uint64					_SwapBufferCounter;
	/// Frames of margin for getSwapBufferInFlight(); 0 = disabled (see there).
	uint64					_FrameInFlightMargin;

	// Pending clear values for the current frame.
	NLMISC::CRGBA			_ClearColor;
	float					_ClearDepth;
	sint					_ClearStencil;
	bool					_ClearColorPending;
	bool					_ClearDepthPending;
	bool					_ClearStencilPending;

	// --- Render state cache (subset of the IDriver state we honour) ---
	CMatrix					_ViewMatrix;
	CMatrix					_ModelMatrix;
	CMatrix					_ProjectionMatrix;
	CViewport				_Viewport;
	CScissor				_Scissor;
	TCullMode				_CullMode;
	bool					_ZWrite;
	bool					_ZTest;
	CMaterial				*_CurrentMaterial;
	bool					_ForceDXTCCompression;
	bool					_FogColorOverrideBlack; // additive blends get black fog (GL3 behaviour)

	bool					_FogEnabled;
	float					_FogStart;
	float					_FogEnd;
	NLMISC::CRGBA			_FogColor;
	TFogMode				_FogMode;
	float					_FogDensity;
	float					_DepthRangeNear;
	float					_DepthRangeFar;
	/// 1 / (zfar - znear) of the current frustum; converts a material zBias
	/// (expressed in NDC units) into the depth range offset GL uses.
	float					_OODeltaZ;
	/// mat.getZBias() * _OODeltaZ of the current draw, applied to the viewport
	/// depth range like the GL/GL3 drivers do (glDepthRange).
	float					_MaterialZBias;
	emptyProc				_ExitFunc;
	int						_ScreenshotFrame;
	VkBuffer				_ScreenshotBuffer;
	VkDeviceMemory			_ScreenshotMemory;
	void					*_ScreenshotMapped;
	VkDeviceSize			_ScreenshotSize;
	/// Debug switches on the frame path, read once at construction so a frame
	/// never walks environ: NLVK_TESTTRI, NLVK_TEXTEST, NLVK_FORCECLEAR and
	/// the NLVK_SCREENSHOT* group (_ScreenshotEvery is 0 for a single dump at
	/// NLVK_SCREENSHOT_FRAME, or the NLVK_SCREENSHOT_EVERY/_SEQ period).
	bool					_TestTriangle;
	bool					_TextureBlitTest;
	bool					_ForceClear;
	std::string				_ScreenshotPath;
	uint64					_ScreenshotEvery;
	uint32					_ArrayDrawCount;
	uint32					_IndexedDrawCount;

	// --- Helpers ---
	bool					initVulkan();
	void					shutdownVulkan();
	bool					checkVk(VkResult res, const char *what);
	void					noteDeviceLost(VkResult res)
	{
		if (res == VK_ERROR_DEVICE_LOST)
			_Lost = true;
	}
	bool					createSurface();
	bool					pickPhysicalDevice();
	bool					createLogicalDevice();
	/// Allocate one descriptor set for the current frame, adding a larger
	/// descriptor pool to that frame slot when the current one is full.
	VkDescriptorSet			allocDescriptorSet(VkDescriptorSetLayout layout);
	VkDescriptorSet			allocDescriptorSetFromPool(VkDescriptorPool pool, VkDescriptorSetLayout layout);
	bool					createDescriptorPool(uint32 frame, uint32 maxSets);
	/// Long-lived descriptor pool for cached mega descriptor sets of all layout
	/// variants: the sets only hold sampler views and the ring/user buffer
	/// handles (the per-draw offsets are dynamic), so they survive across frames
	/// until the uniform ring grows or a referenced image view is destroyed.
	/// The pool is sized for the Full layout (the largest variant).
	bool					createMegaDescriptorCachePool(uint32 maxSets);
	void					invalidateMegaDescriptorCache();
	/// Drop cached mega descriptor sets that sample `view`, before the view
	/// is destroyed: a later texture may reuse the handle, and the old set
	/// still holds the destroyed view.
	void					purgeMegaDescCacheView(VkImageView view);
	bool					createSwapchain();
	void					destroySwapchain();
	bool					createDepthResources();
	void					destroyDepthResources();
	bool					createRenderPass();
	bool					createFramebuffers();
	bool					createCommands();
	bool					createSyncObjects();
	bool					recreateSwapchain(const char *reason);
	/// True while the X window still exists (X errors are not fatal).
	bool					windowAlive();
	/// Add or remove _NET_WM_STATE_FULLSCREEN on the window we own. The WM
	/// decides the final geometry; the swapchain follows the surface extent.
	bool					setFullscreenState(bool fullscreen);
	/// True when the window has a drawable size. A minimised window (or a
	/// window-manager resize passing through 0x0) has none, and no swapchain
	/// can be created for it.
	bool					windowHasSize() const { return _WindowWidth > 0 && _WindowHeight > 0; }
	bool					beginFrame();
	bool					recordScreenshotCopy(VkCommandBuffer cmd);
	void					writeScreenshot(const char *path);

	// --- Render targets (driver_vulkan_target.cpp) ---
	/// Start the main pass (the scene target while the monitor-color post-process
	/// is active, else the swapchain). 'first' begins the frame (clears the target),
	/// otherwise the pass resumes after an offscreen target (loads it).
	void					beginMainPass(VkCommandBuffer cmd, bool first);
	/// Scene pass for the monitor-color post-process: the same as beginMainPass()
	/// but renders into the frame slot's scene target instead of the swapchain.
	bool					beginScenePass(VkCommandBuffer cmd, bool first);
	/// (Re)create the scene target of one frame slot to the current swapchain extent.
	void					ensureSceneTarget(CSceneTargetVulkan &scene);
	void					destroySceneTarget(CSceneTargetVulkan &scene);
	void					destroySceneTargets();
	/// Lazy creation of the final pass (descriptor set layout, pipeline, sampler).
	bool					ensureFinalPass();
	/// Lazy creation of the final-pass framebuffers (one per swapchain image),
	/// done in beginMainPass() before the scene is rendered so a failure can fall
	/// back to the plain swapchain pass without discarding a frame.
	bool					ensureFinalFramebuffers();
	/// End-of-frame present pass: sample the scene target and apply the
	/// contrast/luminosity/gamma ramp into the swapchain image. Returns true when
	/// the image was written; 'transitioned' is set when the first-use barrier was
	/// recorded (the image is then presentable even if the draw did not happen).
	bool					recordFinalPass(VkCommandBuffer cmd, bool &transitioned);
	/// Extent of the bound render target, or of the swapchain.
	VkExtent2D				currentTargetExtent() const;
	/// The current scissor as an image-space rect clamped to 'extent' (the
	/// same conversion as setupScissor(), with Vulkan's top-down Y). Clears
	/// use it because GL's glClear is affected by the scissor test and the
	/// engine relies on that: the shadow-map pass clears one caster cell at
	/// a time.
	VkRect2D				currentScissorRect(VkExtent2D extent) const;
	/// Bind the cached viewport/scissor, clamped to 'extent'.
	void					applyViewportScissor(VkCommandBuffer cmd, VkExtent2D extent);
	/// Viewport from _Viewport, the depth range and the current material zBias.
	VkViewport				computeViewport(VkExtent2D extent) const;
	/// Re-issue the dynamic viewport when the material zBias changes.
	void					applyDepthRange(VkCommandBuffer cmd);
	/// Depth/stencil attachment shared by the targets of this size.
	sint32					getDepthTarget(uint32 width, uint32 height);
	bool					createTargetFramebuffer(CTextureVulkan &target, VkRenderPass pass);
	/// Framebuffer that renders into one face of a cube target.
	bool					createCubeFaceFramebuffer(CTextureVulkan &target, uint32 face, VkRenderPass pass);
	/// Make 'tex' usable as a render target (image with colour-attachment
	/// usage, framebuffer or one framebuffer per cube face); recreated when
	/// the texture size or its cubeness changes.
	bool					ensureRenderTarget(ITexture &tex, CTextureVulkan &target);
	void					beginOffscreenPass(VkCommandBuffer cmd, CTextureVulkan &target, VkFramebuffer framebuffer, VkExtent2D extent);
	void					endOffscreenPass(VkCommandBuffer cmd, CTextureVulkan &target);
	void					destroyDepthTargets();

	VkShaderModule			createShaderModule(const std::vector<uint32> &code);
	VkFormat				findDepthFormat() const;

	// --- Rendering (driver_vulkan_render.cpp) ---
	bool					compileShader(const char *glsl, VkShaderModule *outModule, bool vertex);
	VkPipeline				getPipeline(const CPipelineKey &key);
	/// Dynamic state helpers: skip the call when the command buffer already
	/// has that pipeline / those blend constants.
	void					bindPipeline(VkCommandBuffer cmd, VkPipeline pipeline);
	void					setBlendConstants(VkCommandBuffer cmd);
	/// Bind stage 0's vertex buffer, skipping the call when the command buffer
	/// already has it bound (the stats count how many binds that saves).
	void					bindVertexBuffer(VkCommandBuffer cmd, VkBuffer buffer, VkDeviceSize offset);
	/// Bind an index buffer, skipping the call when the command buffer already
	/// has the same buffer, offset and index type bound.
	void					bindIndexBuffer(VkCommandBuffer cmd, VkBuffer buffer, VkDeviceSize offset, VkIndexType type);
	/// Forget the cached dynamic state: at every pass boundary and frame start,
	/// because Vulkan leaves a command buffer's state undefined there.
	void					forgetDrawState()
	{
		_LastPipeline = VK_NULL_HANDLE;
		_BlendConstantsSet = false;
		_LastVertexBuffer = VK_NULL_HANDLE;
		_LastVertexOffset = 0;
		_LastIndexBuffer = VK_NULL_HANDLE;
		_LastIndexOffset = 0;
		_LastIndexType = VK_INDEX_TYPE_UINT16;
	}
	VkPipeline				_LastPipeline;
	float					_BlendConstants[4];
	bool					_BlendConstantsSet;
	VkBuffer				_LastVertexBuffer;
	VkDeviceSize			_LastVertexOffset;
	VkBuffer				_LastIndexBuffer;
	VkDeviceSize			_LastIndexOffset;
	VkIndexType				_LastIndexType;
	void					updateMaterialState(CMaterial &mat);
	/// Derive the material-only fields of the mega object UBO (ambient,
	/// emissive, texgen modes/flags, stage 0-3 render-target flip bits).
	void					deriveMaterialObjectState(const CMaterial &mat, SMaterialObjectState &state);
	bool					setupVertexBuffer(CVertexBuffer &vb);
	bool					drawIndexed(CMaterial &mat, uint32 firstIndex, uint32 count, VkPrimitiveTopology topo, uint32 indexStride);
	bool					drawArrays(CMaterial &mat, uint32 firstVertex, uint32 count, VkPrimitiveTopology topo);
	bool					createVertexRing(uint32 size);
	bool					createIndexRing(uint32 size);
	VkBuffer				getIndexUploadBuffer(const void *data, uint32 size, uint32 stride);
	void					drawTestTriangle(VkCommandBuffer cmd);
	bool					commitPushConstants(const CPipelineKey &key, VkCommandBuffer cmd, CVertexBuffer &vb);

	// --- Mega shaders (driver_vulkan_mega_render.cpp) ---
	bool					initMega();
	void					shutdownMega();
	VkShaderModule			getMegaVertexShader();
	VkShaderModule			getMegaPixelShader(bool cube, bool specular);
	/// Water pixel stage, one variant per (calculated reflectivity, colour map, depth weight).
	VkShaderModule			getWaterPixelShader(bool calcReflectivity, bool diffuse, bool depth);
	bool					canUseMegaPath(bool &cube, bool allowUnsupportedMaterial = false);
	void					fillMegaPipelineKey(CPipelineKey &key);
	bool					bindMegaDescriptors(VkCommandBuffer cmd, CVertexBuffer &vb, EMegaDescLayout layout);
	const CCameraUBOData	&stageMegaCameraUBO();
	void					stageMegaLightTableUBO();
	void					stageMegaObjectUBO(CVertexBuffer &vb, CObjectUBOData &data);
	void					stageMegaMaterialUBO(CMaterial &mat, CMaterialUBOData &data, uint32 textureActive);
	/// True when this draw uses the LightMap material shader. GL3 replaces the
	/// object's light list on these draws with the engine's dynamic lightmap
	/// light (or none), so the baked lightmap is never doubled by scene lights.
	bool					isLightMapDraw() const;
	uint32					allocUniformBlock(const void *data, uint32 size);
	/// Make sure this frame's half of the uniform ring has room for `bytes`
	/// more in `blocks` aligned blocks, growing the ring once if it does not.
	/// Growing *between* two allocations would leave them in different buffers,
	/// which the mega path cannot express (bindings 0-3 are bound as one group
	/// per draw), so it reserves the whole per-draw group up front.
	bool					reserveUniformBlock(uint32 bytes, uint32 blocks);
	/// Make room for one more per-draw uniform block, growing the ring without
	/// invalidating blocks a frame in flight may still reference.
	bool					growUniformRing(uint32 required);
	/// Allocate a fresh uniform ring and retire the old one at a frame boundary.
	bool					createUniformRing(uint32 size);
	void					computeLightMapInfos(const CMaterial &mat);

	// --- User vertex programs (driver_vulkan_vp.cpp) ---
	/// True when a compiled user VP is selected and its shader exists.
	bool					hasActiveUserVPS();
	/// The engine UBO the active user VP reads at a binding (nelvp programs
	/// answer UBBindingVertexProgram with their constant register block).
	CUniformBuffer			*activeUserUB(TUBBinding binding);
	/// Copy that block into the per-frame ring for the descriptor at 'binding'.
	bool					stageUserUB(TUBBinding binding, VkDescriptorBufferInfo &info);
	/// Per-draw staging cache for user uniform blocks (see stageUserUB).
	CUniformBuffer			*_UserUBStageCache[UBBindingCount];
	uint32					_UserUBStageOffset[UBBindingCount];
	uint32					_UserUBStageSize[UBBindingCount];
	/// NLVK_STATS=1: per-draw CPU cost counters, logged every 120 frames.
	bool					_StatsEnabled;
	uint64					_StatsDraws;
	/// Flare occlusion queries issued/harvested in the stats window, and the
	/// number of query objects the engine has created.
	uint64					_StatsOcclusionIssued;
	uint64					_StatsOcclusionHarvested;
	uint64					_OcclusionCreatedCount;
	uint64					_StatsDescriptorNs;
	uint64					_StatsIndexNs;
	/// Breakdown of the per-draw region: pipeline-key build, pipeline lookup,
	/// descriptor/binding setup, and the final vertex/index/draw commands.
	uint64					_StatsKeyNs;
	uint64					_StatsPipelineNs;
	uint64					_StatsBindNs;
	uint64					_StatsSubmitNs;
	/// CPU frame recording and the waits that bound it, per NLVK_STATS window.
	uint64					_StatsCpuNs;
	uint64					_StatsFenceWaitNs;
	uint64					_StatsAcquireNs;
	/// GPU time between the frame's two timestamps, per NLVK_STATS window.
	uint64					_StatsGpuNs;
	uint64					_StatsGpuSamples;
	uint64					_StatsStagingPeak;
	/// Time at which the current frame started recording (0 outside a frame).
	uint64					_FrameCpuStartNs;
	/// Texture copies (buffer -> image commands and layout-only transitions)
	/// recorded per NLVK_STATS window. The in-frame version image copy has its
	/// own counter below and is deliberately excluded from this one.
	uint64					_StatsTextureCopies;
	/// Per NLVK_STATS window: in-frame version image path activity. `pool hits`
	/// and `new` are acquired version images, `retired` are old active images
	/// entering the pending pool, `destroyed` are pooled images freed because
	/// the pool was full, and `gpu copies` / `full uploads` split the version
	/// replacements between the GPU image copy and the full-upload path
	/// (all-invalidated upload or fallback).
	uint64					_StatsVersionPoolHits;
	uint64					_StatsVersionImageAllocs;
	uint64					_StatsVersionImagesRetired;
	uint64					_StatsVersionImagesDestroyed;
	uint64					_StatsVersionGpuCopies;
	uint64					_StatsVersionFullUploads;
	/// CpuReadWrite vertex-buffer snapshots taken by CVBDrvInfosVulkan::lock()
	/// (bytes and count) in the current stat window.
	uint64					_StatsVBSnapshots;
	uint64					_StatsVBSnapshotFails;
	/// Where that cost is: nanoseconds spent in the snapshot block (ring
	/// allocation + memcpy + bookkeeping), of which the allocation, and how
	/// many copies read their source from the persistent buffer (host memory,
	/// uncached on RADV) rather than from this frame's slice.
	uint64					_StatsVBSnapshotNs;
	uint64					_StatsVBSnapshotAllocNs;
	uint64					_StatsVBSnapshotFromPersistent;
	uint64					_StatsVBSnapshotFromSlice;
	/// lock() calls that went through the CpuReadWrite copy-on-write block,
	/// with and without taking a copy: the copies are the ones counted above.
	uint64					_StatsVBCoWLocks;
	/// CpuReadWrite write-shadow: engine writes mirrored into the persistent
	/// buffer per NLVK_STATS window (count and bytes).
	uint64					_StatsShadowSyncs;
	uint64					_StatsShadowSyncBytes;
	/// PartialWrite flushes (count and bytes) in the current NLVK_STATS window.
	uint64					_StatsPartialFlushes;
	uint64					_StatsPartialBytes;
	uint64					_StatsPartialDrops;
	uint64					_StatsPartialTailBytes;
	/// Vertex-ring upload failures (all buffers, including the hard VB) and the
	/// per-frame high-water of the ring offset.
	uint64					_StatsVertexRingDrops;
	uint64					_StatsVertexRingDropBytes;
	uint64					_StatsVertexRingHighWater;
	uint64					_StatsVertexRingHighWaterMax;
	uint64					_StatsVertexRingSizeMax;
	uint64					_StatsStaleStreamDraws;
	uint64					_StatsVBSnapshotBytes;
	uint64					_StatsUploadBytes;
	/// Time spent in vkCreateGraphicsPipelines and in texture image creation,
	/// per NLVK_STATS window: the two synchronous costs of a zone load.
	uint64					_StatsPipelineCreateNs;
	uint64					_StatsPipelineCreates;
	uint64					_StatsTextureCreateNs;
	/// Textures created without pixels and zero-cleared instead (4dd79583c),
	/// per NLVK_STATS window: part of the "texture create" cost above.
	uint64					_StatsTexImageCreateNs;
	uint64					_StatsTexImageMiscNs;
	uint64					_StatsTexImageAllocNs;
	uint64					_StatsTexImageViewNs;
	uint64					_StatsTexClearNs;
	uint64					_StatsTexClearCount;
	uint64					_StatsTexClearBytes;
	uint64					_StatsTextureCreates;
	/// Time of the previous swapBuffers, for the >100 ms frame stall log.
	uint64					_StatsLastSwapNs;
	/// State changes the GPU sees, per NLVK_STATS window: pipeline binds,
	/// descriptor sets written, and texture stages bound to a real image.
	uint64					_StatsPipelineBinds;
	uint64					_StatsDescriptorSets;
	uint64					_StatsTextureBinds;
	/// Vertex-buffer binds issued, and how many of them repeated the buffer and
	/// offset the previous draw of this command buffer had already bound.
	uint64					_StatsVertexBinds;
	uint64					_StatsVertexBindRepeats;
	/// VkWriteDescriptorSet records the mega path issues per window: 15 per mega
	/// draw, i.e. the descriptor cost of the mega path's per-draw setup.
	uint64					_StatsMegaDescWrites;
	/// Per-draw material UBO offset cache activity in the current window.
	uint64					_StatsMaterialUBOCacheHits;
	uint64					_StatsMaterialUBOCacheMisses;
	/// Vertex layouts of the draws in the window, for the vertex-format report:
	/// {CVertexBuffer flags, stride, draw count}, most frequent first.
	struct SVertexFormatDraw
	{
		uint32			Flags;
		uint32			Stride;
		uint64			Draws;
	};
	SVertexFormatDraw		_StatsVertexFormats[16];
	uint					_StatsVertexFormatCount;
	void					countVertexFormat(uint32 flags, uint32 stride);
	uint64					_StatsWindowStartNs;
	uint64					_StatsWindowFrames;
	/// NLVK_STATS: uniform-ring usage high-water (bytes) in the current
	/// window and over the run, plus the largest ring size reached.
	uint32					_StatsUniformHighWater;
	uint32					_StatsUniformHighWaterMax;
	uint32					_StatsUniformRingMax;
	/// NLVK_STATS: index-ring per-frame high-water (bytes) in the current
	/// window and over the run, the largest ring reached, and the cumulative
	/// dropped uploads. The high-water is the peak use of one ring generation
	/// plus the bytes its dropped uploads asked for, so a run that hits the cap
	/// still reports the half size a frame really needed.
	uint64					_StatsIndexRingHighWater;
	uint64					_StatsIndexRingHighWaterMax;
	uint32					_StatsIndexRingSizeMax;
	uint64					_StatsIndexRingDrops;
	uint64					_StatsIndexRingDropBytes;
	/// NLVK_STATS: persistent-index-buffer cache activity in the current
	/// window: draws bound from a persistent slot, draws that did not need an
	/// upload (cache hits), draws that fell back to the index ring, shadow
	/// uploads and bytes copied, slot rotations, and quad batches.
	uint64					_StatsIndexPersistentDraws;
	uint64					_StatsIndexCacheHits;
	uint64					_StatsIndexRingDraws;
	uint64					_StatsIndexUploads;
	uint64					_StatsIndexUploadBytes;
	uint64					_StatsIndexSlotSwitches;
	uint64					_StatsIndexQuadBatches;
	uint64					_StatsLastTargetBinds;
	/// Compile a glsl3vi snippet into the mega VP variants it can select.
	bool					compileInsertVertexProgram(CVertexProgram *program, IProgram::CSource *insertSrc);

	// --- Textures (driver_vulkan_texture.cpp) ---
	/// Driver data of `tex`, created (and registered in the share-name map for
	/// shared textures) on first use.
	CTextureDrvInfosVulkan	*getTextureDrvInfos(ITexture &tex, bool *created = NULL);
	/// Same, but only returns an existing entry (NULL when the texture has
	/// never been set up).
	CTextureDrvInfosVulkan	*findTextureDrvInfos(const ITexture &tex) const;
	CTextureVulkan			*getTextureVulkan(ITexture &tex);
	bool					uploadTextureVulkan(ITexture &tex, CTextureVulkan &out, bool upload);
	/// Create the image of a texture used as a render target. Cube textures
	/// get a six-layer, cube-compatible image plus one 2D view per face.
	bool					createRenderTargetImage(ITexture &tex, CTextureVulkan &out);
	/// Size of a render target texture in pixels; cube textures take it from
	/// their face textures when the cube itself has no size.
	static void				renderTargetSize(ITexture &tex, uint32 &width, uint32 &height);
	/// Upload all six faces of a CTextureCube into one cube image. The mega
	/// pixel program samples stage 1 of a Specular material as a cube map.
	/// Non-square faces cannot form a Vulkan cube image: match GL3's failed
	/// upload/incomplete texture by creating a 1x1 opaque black 2D image.
	bool					uploadTextureCubeVulkan(ITexture &tex, CTextureVulkan &out);
	bool					createTextureImage(uint32 width, uint32 height, uint mipCount,
								VkImageUsageFlags usage, VkFormat format, CTextureVulkan &out,
								uint32 layers = 1, bool cube = false);
	/// VkFormat for a DXTC bitmap, or VK_FORMAT_UNDEFINED when the texture is
	/// not compressed (or the device has no BC support).
	VkFormat				compressedTextureFormat(CBitmap::TType format) const;
	/// Decide the GPU representation for a generated texture (BC when the
	/// bitmap is compressed or ForceDXTC asks for it, RGBA8 otherwise).
	/// Returns true when `format` is a block-compressed VkFormat.
	bool					resolveTextureUploadFormat(const ITexture &tex, VkFormat &format, bool &compressFromRGBA) const;
	void					destroyTexture(CTextureVulkan &tex);
	/// Destroy the Vulkan objects of a texture immediately. Only for objects
	/// no submitted command can reference any more.
	void					freeTextureObjects(CTextureVulkan &tex);
	/// Install a newly uploaded image in `info`, retiring the previous one
	/// and keeping the texture-memory counter in sync. With `recycleOld` set,
	/// a poolable previous image is moved to the pending version image pool
	/// instead of being destroyed.
	void					setTextureImage(CTextureDrvInfosVulkan &info, CTextureVulkan &created, bool recycleOld = false);
	/// Replace the image of a texture that is updated again in the same frame
	/// (requiresInFrameVersions): acquire a pooled image with the same shape,
	/// GPU-copy the old pixels and overlay the touched rects, or fall back to
	/// uploadTextureVulkan(). The previous image goes to the pending pool.
	bool					setInFrameTextureVersion(ITexture &tex, CTextureDrvInfosVulkan &info, bool &bAllUploaded);
	/// True for a plain 2D upload image (no cube layers, framebuffer or face
	/// views, no colour-attachment usage) that can be pooled and reused.
	bool					isVersionImagePoolable(const CTextureVulkan &tex) const;
	/// True when the in-frame version path can GPU-copy `old` into a new image:
	/// defined layout, uncompressed RGBA, one mip and layer, non-cube upload
	/// image with both transfer usages.
	bool					canGpuCopyTextureVersion(const ITexture &tex, const CTextureVulkan &old) const;
	/// Reuse a pooled image matching every creation property of `like`, or
	/// create a new one. `out` is not counted in _VersionImagePoolMemory yet.
	bool					acquireVersionImage(const CTextureVulkan &like, CTextureVulkan &out);
	/// Return an image no recorded command references to the available pool
	/// (or destroy it when the pool is full).
	void					releaseUnusedVersionImage(CTextureVulkan &tex);
	/// Retire an image that may still be referenced by recorded commands: it
	/// waits in _PendingVersionImagePool for the three-frame safety window,
	/// then joins _VersionImagePool for reuse.
	void					retireVersionImage(CTextureVulkan &tex);
	/// Move retired version images whose safety window has elapsed into the
	/// available pool, destroying any excess. `allSafe` skips the frame check
	/// when called after vkDeviceWaitIdle().
	void					drainPendingVersionImages(bool allSafe);
	/// Destroy every pooled version image (after vkDeviceWaitIdle at shutdown).
	void					destroyVersionImagePool();
	/// Record a full-image GPU copy from the old active image into the new
	/// version image in the upload command buffer, with layout transitions
	/// back to SHADER_READ_ONLY for both images.
	bool					recordTextureImageCopy(CTextureVulkan &old, CTextureVulkan &created);
	/// Sampler state `tex` asks for, with the requested anisotropy clamped to
	/// the device limit (and dropped when the feature is unavailable).
	CSamplerState			textureSamplerState(const ITexture &tex) const;
	/// VkSampler for a state, created on first use and cached.
	VkSampler				getSampler(const CSamplerState &state);
	/// Point a texture at the sampler its ITexture asks for and clear the
	/// engine's "filter/wrap mode touched" flag.
	void					updateTextureSampler(ITexture &tex, CTextureVulkan &vk);
	VkImageView				getWhiteTexture();
	/// 1x1 opaque black, sampled by a stage whose texture exists in the
	/// material but has no image (a missing texture file). GL samples an
	/// incomplete texture as black; dropping the stage instead would fall back
	/// to the vertex/material colour (white on untextured materials).
	VkImageView				getBlackTexture();
	VkImageView				getSolidTexture(CTextureVulkan &target, uint8 r, uint8 g, uint8 b, uint8 a);
	/// 1x1 white cube, bound in place of a cube-map stage that has no image so
	/// that the samplerCube descriptor stays valid (mega cube variant).
	VkImageView				getWhiteCubeTexture();

	// --- Cached Vulkan render objects ---
	std::map<CPipelineKey, CPipelineVulkan>	_PipelineCache;
	/// Driver-side pipeline cache, kept in memory for the process. Disk
	/// persistence is opt-in: NLVK_PIPELINE_CACHE=1 loads and saves it. The
	/// memory cache stays either way.
	VkPipelineCache			_VkPipelineCache;
	std::string				_PipelineCachePath;
	bool					createPipelineCache();
	void					savePipelineCache();
	VkPipelineLayout			_PipelineLayout;
	VkPipeline				_TestPipeline;
	VkDescriptorSetLayout		_DescriptorSetLayout;
	// --- Monitor color post-process (driver_vulkan_render.cpp) ---
	// While any of the three values is non-zero, beginMainPass() renders the
	// scene into one of the per-frame-slot scene targets instead of the
	// swapchain; recordFinalPass() then draws a fullscreen triangle from the
	// scene target into the swapchain image applying the ramp. An all-zero
	// frame takes the exact same path as before (no extra pass, no extra image).
	CMonitorColorProperties	_MonitorColor;
	bool				_MonitorColorActive;
	/// The frame's main-target choice: set by beginScenePass() when the scene
	/// target pass begins, still true while an offscreen target is bound and
	/// after the scene pass is ended, consumed by recordFinalPass(). A frame that
	/// started on the swapchain never switches to the scene target on a resume,
	/// and vice versa. beginMainPass() clears it when the plain swapchain pass
	/// is taken — including the resume-path fallback, which presents the
	/// previous frame's image. fillMegaPipelineKey() also reads it for the
	/// offscreen pipeline variant while the scene target is the main target.
	bool			_ScenePassBeganThisFrame;
	/// Set when the scene target cannot be created: stop retrying (and stop
	/// logging) until the ramp goes all-zero or the swapchain is recreated.
	bool			_SceneTargetBroken;
	CSceneTargetVulkan		_SceneTargets[2];
	// The final pass: a swapchain-view single-attachment pass with the same
	// UNORM format and PRESENT_SRC_KHR final layout as the swapchain pass,
	// so the screenshot copy and the present keep working unchanged.
	VkRenderPass			_FinalPassRenderPass;
	VkPipelineLayout			_FinalPipelineLayout;
	VkDescriptorSetLayout		_FinalDescriptorSetLayout;
	VkPipeline			_FinalPipeline;
	VkSampler			_FinalSampler;
	/// Set when the final pass cannot be created, or its descriptor set cannot
	/// be allocated: present the scene through the swapchain as if the ramp
	/// were disabled (cleared when the ramp goes all-zero).
	bool				_FinalPassBroken;
	/// Set when final-framebuffer creation fails in ensureFinalFramebuffers():
	/// do not retry every frame. beginMainPass() then uses the plain swapchain
	/// pass (the scene is rendered straight to the swapchain; the failure is
	/// decided before anything is drawn, so no stale image is presented). Reset
	/// in destroySwapchain() and when the ramp goes all-zero.
	bool				_FinalFramebuffersBroken;
	/// One framebuffer per swapchain image for the final pass. Created lazily
	/// by ensureFinalFramebuffers() from beginMainPass() (only once the ramp is
	/// actually used); destroyed in destroySwapchain().
	std::vector<VkFramebuffer>	_FinalFramebuffers;
	/// One flag per swapchain image: set once the image has been written by a
	/// submitted frame (both the plain swapchain pass and the final pass leave it
	/// in PRESENT_SRC_KHR), or when the final pass recorded its first-use
	/// UNDEFINED -> PRESENT_SRC_KHR barrier. The final pass declares
	/// PRESENT_SRC_KHR as its initial layout, which is only valid after that; a
	/// freshly created image starts in UNDEFINED and is transitioned on first use.
	std::vector<uint8_t>	_SwapchainImagePresented;
	/// One descriptor pool list per frame slot. A draw allocates one set from
	/// the last pool; a frame with more draws than the current pool holds adds
	/// another pool, and all of them are reset (not recreated) when the frame
	/// slot is reused. Fixed-size pools would silently drop the draws that do
	/// not fit, which loses the end of the frame (the interface and the final
	/// scene blit).
	std::vector<VkDescriptorPool> _DescriptorPools[2];
	std::map<uint32, VkShaderModule>	_VertexShaderVariants;
	std::map<uint32, VkShaderModule>	_FragmentShaderVariants;
	VkShaderModule				_VertexShader;
	VkShaderModule				_FragmentShader;
	/// Simple fragment program for a draw whose stage 0 is a cube (the water
	/// env map flatten pass): binding 0 is a samplerCube.
	VkShaderModule				_FragmentShaderCube;
	/// One immutable VkSampler per distinct ITexture sampler state (wrap,
	/// filters, anisotropy, cube). Textures keep a handle into this map, so a
	/// state used by a thousand textures still costs one sampler object.
	std::map<CSamplerState, VkSampler>	_Samplers;
	/// Anisotropy the client asked for (already clamped to the device limit;
	/// 1 = disabled).
	sint						_AnisotropicFilter;
	/// VkPhysicalDeviceLimits::maxSamplerAnisotropy, or 1 when the
	/// samplerAnisotropy feature is not available.
	uint						_MaxAnisotropy;
	/// True when the device feature samplerAnisotropy was enabled.
	bool						_SamplerAnisotropy;
	CTextureVulkan				_WhiteTexture;
	CTextureVulkan				_BlackTexture;
	CTextureVulkan				_WhiteCubeTexture;
	/// True when the device supports BC (DXTC) compressed sampled images.
	bool						_SupportsBC;
	/// Device memory of every live texture, for texture profiling and the
	/// driver's used-memory counter.
	uint64						_AllocatedTextureMemory;
	/// Device memory held by the version image pool (both lists below). Kept
	/// separate from _AllocatedTextureMemory, which stays the live texture sum.
	uint64						_VersionImagePoolMemory;
	std::set<CTextureDrvInfosVulkan *>	_TextureUsed;
	/// Offscreen colour targets already cleared in this frame. Vulkan does not
	/// zero-initialise colour images, so a target the engine never clears (the
	/// FXAA scene target relies on the sky/geometry to cover it) would show the
	/// previous frame's content (or the allocation's old pixels) wherever
	/// nothing is drawn. GL's FBO textures are effectively black there.
	std::set<std::pair<VkImage, uint32> >	_FrameClearedTargets;
	bool						_UsedTextureMemorySumEnabled;

	/// Developer A/B switches that the engine asks for per instance per frame
	/// (NLVK_NOVP, NLVK_GPUSKIN, NLVK_NOUBO, NLVK_NOCLIP, NLVK_NOQUERIES).
	/// getenv() scans environ, and supportVertexProgram() alone runs hundreds of
	/// times per frame on a crowded scene, so they are read once here.
	/// _GpuSkin is on unless NLVK_GPUSKIN=0.
	bool						_NoVP;
	bool						_GpuSkin;
	bool						_NoUBO;
	bool						_NoClip;
	bool						_NoQueries;
	/// NLVK_VB_SHADOW=0 / NLVK_NO_VB_SNAPSHOT=1 (read once, see the ctor).
	bool						_VbShadow;
	bool						_VbSnapshots;
	/// NLVK_NO_PARTIAL_UPLOAD=1 / NLVK_NO_TEX_CLEAR=1 (read once, see the
	/// ctor). These used to call getenv() per vertex buffer / per texture;
	/// both are created many times at load and while streaming new zones.
	bool						_PartialUploadEnabled;
	bool						_TextureClearEnabled;
	/// NLVK_RT_FEEDBACK_DBG=1: setupMaterial() inspects the bound stages for a
	/// draw that samples the render target it is drawing into. setupMaterial()
	/// runs on every material change, so the switch is read once here.
	bool						_RTFeedbackDbg;

	// --- Mega shader resources ---
	/// Select the mega (GL3-equivalent) shader for the draws it supports. On by
	/// default; NLVK_MEGA=0 restores the small generated "simple" shader for
	/// A/B, and a failed init/compile turns it off for the session.
	bool						_MegaEnabled;
	/// NLVK_MEGA=1: also use the mega shader for the material classes
	/// canUseMegaPath() normally declines (debug A/B only). Resource checks
	/// (mega resources, cube bindings) still apply.
	bool						_MegaForceAll;
	/// Once the generated mega vertex program fails to compile it never will;
	/// remember that so the forced draws (specular/cube/user VP) do not retry
	/// and re-log it on every draw. Pixel variants cache the failure in their
	/// map with a null module.
	bool						_MegaVertexShaderFailed;
	bool						_MegaResourcesReady; // mega descriptor layouts/pipeline layouts exist
	/// One descriptor set layout and pipeline layout per EMegaDescLayout.
	VkDescriptorSetLayout		_MegaDescriptorSetLayouts[MegaDescLayoutCount];
	VkPipelineLayout			_MegaPipelineLayouts[MegaDescLayoutCount];
	VkShaderModule				_MegaVertexShader;
	std::map<uint32, VkShaderModule>	_MegaPixelShaderVariants;
	std::map<uint32, VkShaderModule>	_WaterPixelShaderVariants;
	/// Water pipeline variant selected by the draw being recorded (0 = not a
	/// water draw). Keeps the descriptor binding of the water bump parameters
	/// in sync with the pipeline key without threading the key through the
	/// descriptor path.
	uint32						_WaterPPVariant;
	/// Staged light table, uploaded through the per-frame uniform ring at draw
	/// time (same path as the camera/object/material blocks).
	CLightTableUBOEntry			_MegaLightTableEntries[NL_VK_MEGA_MAX_LIGHT_TABLE];
	/// Offset of this frame's light table block in the uniform ring, and
	/// whether it still matches the engine's light state.
	bool						_MegaLightTableValid;
	uint32						_MegaLightTableOffset;
	/// Dynamic light applied to static lightmapped geometry (the player torch).
	/// GL3 replaces the object's light list with this single light on LightMap
	/// draws; Vulkan binds it through a dedicated 1-entry table so the scene's
	/// light table stays untouched.
	CLightTableUBOEntry			_LightMapDynLightEntry;
	bool						_LightMapDynamicLightEnabled;
	bool						_MegaLightMapDynTableValid;
	uint32						_MegaLightMapDynTableOffset;
	/// One-shot diagnostic for the dynamic lightmap light.
	bool						_LightMapDynLogged;
	VkBuffer					_MegaUserBuffer;
	VkDeviceMemory				_MegaUserBufferMemory;
	CCameraUBOData				_MegaCameraData;
	bool						_MegaCameraDirty;
	/// Per-frame cached camera UBO block offsets in the uniform ring (plain and
	/// fog-black override). Camera data is scene state, not per-draw state.
	uint32						_MegaCameraBlockOffset;
	uint32						_MegaCameraBlockFogBlackOffset;
	bool						_MegaCameraBlockValid;
	bool						_MegaCameraBlockFogBlackValid;
	/// Persistent mega descriptor set cache keyed by sampler views/samplers and
	/// the bindings 4-6 buffers/ranges. All UBO bindings use dynamic offsets,
	/// so draws sharing the same textures reuse one set across frames instead
	/// of calling vkAllocateDescriptorSets/vkUpdateDescriptorSets per draw.
	std::vector<SMegaDescCacheEntry> _MegaDescSetCache;
	uint32					_MegaDescCacheGeneration;
	VkDescriptorPool			_MegaDescCachePool;
	uint32					_MegaDescCachePoolSets;
	/// Last pool size the descriptor cache grew to; kept across invalidations so a
	/// ring replacement does not restart the cache at the initial size.
	uint32					_MegaDescCachePoolHint;
	std::vector<std::pair<uint64, VkDescriptorPool> > _PendingDescriptorPoolDestroy;

	// --- User vertex programs (driver_vulkan_vp.cpp) ---
	// The active program replaces the mega vertex stage for every draw made
	// while it is selected. _NelvpActiveUB is the constant register block a
	// converted nelvp program writes through setUniform*; _BoundUserUB holds
	// the UBO the engine bound explicitly for a GLSL user program.
	CProgramDrvInfosVulkan		*_ActiveUserVP;
	CUniformBuffer				*_NelvpActiveUB;
	CUniformBuffer				*_BoundUserUB[UBBindingCount];
	bool						_VPSpecularOutput;
	uint32						_NextUserVPId;
	std::map<uint32, VkShaderModule>	_UserVPShaders;

	// --- User pixel programs (driver_vulkan_vp.cpp) ---
	// A user PP replaces the mega pixel stage while it is active (FXAA is the
	// only engine user today). It draws on the mega pipeline so the UBOs and
	// samplers keep the same bindings.
	CProgramDrvInfosVulkan		*_ActiveUserPP;
	uint32						_NextUserPPId;
	std::map<uint32, VkShaderModule>	_UserPPShaders;
	/// glsl3vi insert mega VP variants, keyed by insertVertexShaderKey().
	std::map<uint64, VkShaderModule>	_InsertVPShaders;

	// --- Mega lightmap multi-pass staging ---
	// Mirrors the GL3 driver: the engine draws a LightMap material once per
	// pass, with stages 0..N-2 holding the pass' lightmaps and stage N-1 the
	// material texture.
	bool						_MegaMultiPassActive;
	/// One-shot diagnostic: the mega path renders a LightMap material.
	bool						_LightMapLogged;
	CTextureVulkan				*_BaseStageTextures[IDRV_PROGRAM_MAXSAMPLERS];
	uint						_NLightMaps;
	uint						_LightMapLUT[NL_VK_MAX_LIGHTMAP];
	uint						_NLightMapPerPass;
	uint						_NLightMapPass;
	bool						_MegaPassOverrideActive;
	float						_MegaPassDiffuse;
	float						_MegaPassLightMapScale;
	float						_MegaPassConstants[IDRV_PROGRAM_MAXSAMPLERS][4];
	float						_MegaPassSelfIllumination[4];
	bool						_MegaPassZeroLightFactors;
	bool						_MegaPassFogBlack;

	/// Textures retired during the given swap-buffer frame. They are freed once
	/// every frame that can reference them is known to be finished, three frame
	/// slots later, without a device-wide wait (see beginFrame()).
	std::vector<std::pair<uint64, CTextureVulkan> >	_PendingTextureDestroy;
	std::vector<std::pair<uint64, std::pair<VkBuffer, VkDeviceMemory> > >	_PendingBufferDestroy;
	/// In-frame version images retired from active texture infos, waiting for
	/// the same three-frame safety window as _PendingTextureDestroy before they
	/// join _VersionImagePool. Keeping their VkImageView alive lets persistent
	/// mega descriptor cache entries keyed by it stay valid across reuse.
	std::vector<std::pair<uint64, CTextureVulkan> >	_PendingVersionImagePool;
	/// Reusable upload-version images, grouped only by the exact creation
	/// properties (shape, layers, cube flag, usage and format).
	std::vector<CTextureVulkan>	_VersionImagePool;
	static const uint32		MaxVersionImagePoolSize = 8;

	// --- Texture uploads ---
	// Every texture copy (the pixels of a new image, an in-place update of an
	// animated texture, one font glyph tile) is recorded into the upload command
	// buffer of the frame being recorded, which is submitted in the same
	// vkQueueSubmit as the frame, ahead of its draw commands. Consequences:
	//  - the copies execute before any draw of that frame, so an image is in its
	//    final layout and has its final content when the frame starts;
	//  - the pipeline barriers in the buffer are ordered against the previous
	//    frame's sampling (submission order on the graphics queue), which is what
	//    used to cost a vkDeviceWaitIdle + submit + vkQueueWaitIdle per update;
	//  - no CPU wait is needed at all: the frame's own fence covers the uploads.
	// Updating the same image twice in one frame is simply two copies in the
	// same buffer, in recording order; the frame sees the last one.
	// One command buffer per frame in flight: beginFrame() waits for that slot's
	// fence, which is what makes it safe to reuse.
	VkCommandBuffer			_UploadCommandBuffers[2];
	bool					_UploadRecording;
	bool					_UploadEndFailed;
	/// Copies recorded in the current command buffer (0 = nothing to submit).
	uint32					_UploadCopyCount;
	/// Maximum rects/mip spans one copy command can record (batched touched
	/// rects and multi-level copies both share this array).
	static constexpr uint	MaxTextureCopyRegions = 32;
	/// One image copy: layout transitions around a vkCmdCopyBufferToImage, or a
	/// layout-only transition when RegionCount is 0.
	struct STextureCopy
	{
		STextureCopy()
			: Image(VK_NULL_HANDLE), OldLayout(VK_IMAGE_LAYOUT_UNDEFINED), BaseLevel(0), LevelCount(1)
			, BaseLayer(0), LayerCount(1), Staging(VK_NULL_HANDLE), StagingBytes(0), RegionCount(0) {}
		VkImage			Image;
		VkImageLayout	OldLayout;
		uint32			BaseLevel;
		uint32			LevelCount;
		/// Array layers covered by the layout transitions. The copy regions
		/// carry their own baseArrayLayer; a cube upload sets LayerCount=6 so
		/// every face is transitioned before the copy.
		uint32			BaseLayer;
		uint32			LayerCount;
		VkBuffer		Staging;
		/// Bytes copied out of Staging (0 for a layout-only transition).
		VkDeviceSize	StagingBytes;
		uint32			RegionCount;
		VkBufferImageCopy	Regions[MaxTextureCopyRegions];
	};
	/// Copies requested while no frame was open (the engine sets textures up
	/// between two frames); beginFrame() replays them.
	std::vector<STextureCopy>	_PendingTextureCopies;
	/// Upload staging ring: host visible, written by the CPU and read by the
	/// copy commands, one half per frame in flight. A slice stays valid until
	/// the submission that reads it has finished, i.e. until the same frame slot
	/// comes round again (beginFrame() waits for that fence).
	VkBuffer				_StagingRing;
	VkDeviceMemory			_StagingRingMemory;
	void					*_StagingRingMapped;
	uint32					_StagingRingSize;
	uint32					_StagingRingOffset;
	/// Slot (frame index) whose half _StagingRingOffset belongs to. An offset
	/// alone cannot tell a full slot 0 (offset == half) from an empty slot 1
	/// starting at its base (also == half).
	uint32					_StagingRingOffsetSlot;
	uint32					_StagingRingFrameBase;
	uint32					_StagingRingHalf;

	/// Persistent zero source for texture clears, outside the shared staging
	/// ring. A clear must never be able to shift or overwrite the slices used
	/// by streamed uploads; this buffer is written once and only read.
	VkBuffer				_ClearStaging;
	VkDeviceMemory			_ClearStagingMemory;
	VkDeviceSize			_ClearStagingSize;
	/// Staging memory for one upload.
	struct STextureStaging
	{
		VkBuffer		Buffer;
		/// Dedicated allocation (too large for the ring) to retire with the
		/// frame; VK_NULL_HANDLE when Buffer is a slice of the ring.
		VkDeviceMemory	Dedicated;
		VkDeviceSize	Offset;
		void			*Mapped;
	};
	bool					beginUploadBatch();
	/// End the upload command buffer. Returns true when it holds copies and has
	/// to be submitted with the frame.
	bool					submitUploadBatch();
	/// Record one copy, or queue it for the next beginUploadBatch().
	bool					recordTextureCopy(const STextureCopy &copy);
	/// Reserve upload staging for `size` bytes in the current frame.
	bool					allocTextureStaging(VkDeviceSize size, STextureStaging &out);
	bool					ensureClearStaging(VkDeviceSize size);
	/// Zero every mip level of a freshly created image (see the .cpp).
	bool					clearTextureImage(CTextureVulkan &out, uint32 mipCount);
	/// Host visible buffer for texture traffic that does not go through the
	/// staging ring: uploads too large for it (TRANSFER_SRC) and the one-shot
	/// BC self-test readback (TRANSFER_DST).
	VkBuffer				createStagingBuffer(VkDeviceSize size, VkDeviceMemory *memory, void **mapped,
								VkBufferUsageFlags usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
	/// Allocate a ring of `size` bytes (two halves) and retire the previous
	/// one at a frame boundary.
	bool					createStagingRing(uint32 size);
	bool					growStagingRing(uint32 required);
	/// Give the idle frames after loading their memory back: the ring is
	/// rebuilt at its initial size once no upload has used it for a while.
	void					shrinkStagingRing();
	/// Frames since the staging ring was last used; the idle shrink runs after
	/// a long enough stretch (a texture burst resets the counter).
	uint32					_StagingRingIdleFrames;
	/// Upload all mip levels of the bitmap.
	bool					uploadTexturePixels(ITexture &tex, CTextureVulkan &out);
	/// Upload a sub-rectangle of one mip level, leaving the rest of the image
	/// intact (used by touchRect() and uploadTexture()).
	bool					uploadTextureRegion(ITexture &tex, CTextureVulkan &out, const NLMISC::CRect &rect, uint mipLevel);
	/// Upload several sub-rectangles of one mip level, packing up to
	/// MaxTextureCopyRegions disjoint rects into one staging allocation and one
	/// copy command (the touched-rect path of setupTextureEx()).
	bool					uploadTextureRegions(ITexture &tex, CTextureVulkan &out, const std::list<NLMISC::CRect> &rects, uint mipLevel);
	/// stretchRect() implementation: scaled image blit between two NeL textures.
	bool					stretchRectImage(ITexture *srcText, NLMISC::CRect &srcRect, ITexture *destText, NLMISC::CRect &destRect);
	/// NLVK_TEXTEST=1: one-shot check of the compressed stretchRect paths (see
	/// driver_vulkan_target.cpp). Stage 0 = to run, 1 = waiting for the copy to
	/// complete, 2 = done.
	int						_BlitTestStage;
	bool					_BlitTestRequestOk;
	CTextureMem				_BlitTestSrc;
	CTextureMem				_BlitTestDst;
	void					runTextureBlitTest();
	void					checkTextureBlitTest();
	std::map<uint32, std::vector<VkVertexInputAttributeDescription> >	_VertexLayouts;

	// Per-frame index upload ring.
	// Per-draw uniform data (lighting + material + matrices + texgen + fog).
	// This layout must match the std140 NlSimple block in the shaders exactly.
	// Padding members only exist to make the C offsets line up with the
	// implicit std140 padding; the std140 member order is the GLSL declaration
	// order in s_UniformBlockGLSL (driver_vulkan_render.cpp).
	struct SSimpleUniforms
	{
		float	MVP[16];				// 0
		float	NormalMatrix[12];		// 64
		float	Color[4];				// 112
		float	Diffuse[4];				// 128
		float	Ambient[4];				// 144
		float	AlphaRef;				// 160
		sint32	Flags;					// 164
		uint32	TexEnv[4];				// 168
		uint32	UvRouting;				// 184
		uint32	RtFlipMask;				// 188 (V flip for render-target stages)
		float	LightDirOrPos[4][4];	// 192
		float	LightDiffuse[4][4];		// 256
		sint32	LightCount;				// 320
		sint32	Pad1[3];				// 324 (std140: texGenMode is ivec4-aligned)
		sint32	TexGenMode[4];			// 336 (-1 = disabled, else TexGen* mode)
		float	FogColor[4];			// 352
		float	FogParams[2];			// 368 (start, end)
		float	FogDensity;				// 376
		sint32	FogMode;				// 380
		sint32	FogEnabled;				// 384
		sint32	Pad2[3];				// 388 (std140: texGenPlane is vec4-aligned)
		// Four planes per stage (s, t, r, q), identity unless the engine ever
		// exposes GL's TEXTURE_GEN plane coefficients: the GL driver always uses
		// the default object/eye planes, so only the user texture matrix moves
		// the coordinates.
		float	TexGenPlane[4][4][4];	// 400
		float	TexMatrix[4][16];		// 656 (user texture matrix per stage)
		float	SpecularTexMtx[16];		// 912 (GL eye-space reflection -> GL world, reflection texgen)
		float	ModelView[16];			// 976 (eye-space position for texgen and fog)
		float	TexEnvConstant[4][4];	// 1040 (TexEnv stage constant colours)
		sint32	ClipPlaneMask;			// 1104 (bit i = user clip plane i enabled)
		sint32	CubeFlip;				// 1108 (stage-0 cube target: flip each face vertically)
		sint32	Pad3[2];				// 1112 (std140: clipPlane is vec4-aligned)
		float	ClipPlane[6][4];		// 1120 (eye-space user clip planes)
	};									// 1216
	static_assert(sizeof(SSimpleUniforms) == 1216, "SSimpleUniforms must match the std140 NlSimple block");

	VkBuffer				_UniformRing;
	VkDeviceMemory			_UniformRingMemory;
	void					*_UniformRingMapped;
	uint32					_UniformRingSize;
	uint32					_UniformRingOffset;
	/// Each frame writes into its own half of the ring: the previous frame can
	/// still be executing (and reading its descriptor blocks) while the next
	/// one is recorded. Without this, a draw of frame N would read the uniform
	/// block frame N+1 just wrote at the same offset.
	uint32					_UniformRingFrameBase;
	uint32					_UniformRingHalf;
	/// Bumped whenever the uniform ring buffer is replaced (growth or idle
	/// shrink); per-frame cached offsets and descriptors refer to the old one.
	uint32					_UniformRingGeneration;
	/// Per-frame usage peak, used for the idle shrink check.
	uint64					_UniformRingFramePeak;
	uint32					_UniformRingIdleFrames;
	uint64					_UniformRingIdlePeak;

	// Light state tracked from the IDriver calls.
	struct SLightState
	{
		CVector		DirOrPos;
		CRGBA		Diffuse;
		CRGBA		Ambient;
		uint8		Mode;
		bool		Enabled;
		CLightTableUBOEntry	Entry; // full std140 light table entry for the mega shaders
	};
	SLightState				_Lights[8];
	SLightState				_LightTable[128];
	uint32					_LightTableSize;
	bool					_LightTableMode;
	/// The factors passed to setLights() already hold the attenuation of the
	/// point and spot lights (true for models without local attenuation).
	bool					_LightTableAttenuationInFactors;
	sint16					_LightIndices[8];
	uint8					_LightFactors[8];
	uint32					_LightCount;
	uint32					_NumPerPixelLights;
	CRGBA					_ObjectAmbient;
	CRGBA					_AmbientColor;

	/// Per-frame vertex upload ring for dynamic vertex buffers. Same layout
	/// and lifetime rules as the index ring below.
	VkBuffer				_VertexRing;
	VkDeviceMemory			_VertexRingMemory;
	void					*_VertexRingMapped;
	uint32					_VertexRingSize;
	uint32					_VertexRingOffset;
	uint32					_VertexRingFrameBase;
	uint32					_VertexRingHalf;
	/// Bumped whenever the ring buffer is replaced by a growth or idle shrink.
	/// Slices from the old ring are then invalid even though the swap counter is unchanged.
	uint32					_VertexRingGeneration;
	/// Per-frame usage peak, used for the idle shrink check.
	uint64					_VertexRingFramePeak;
	uint32					_VertexRingIdleFrames;
	uint64					_VertexRingIdlePeak;
	VkBuffer				_IndexRing;
	VkDeviceMemory			_IndexRingMemory;
	void					*_IndexRingMapped;
	uint32					_IndexRingSize;
	uint32					_IndexRingOffset;
	uint32					_IndexRingDrawOffset;
	/// Per-frame halves, same reason as the uniform ring.
	uint32					_IndexRingFrameBase;
	uint32					_IndexRingHalf;
	/// Largest usage of any ring generation in the frame being recorded.
	/// A mid-frame growth starts a new generation (the old buffer stays alive
	/// separately until submit), so the half only has to fit one generation;
	/// the peak is what the shader-visible half must hold. Dropped bytes are
	/// included, so a frame that hits the cap reports what it really needed.
	uint64					_IndexRingFrameHighWater;
	/// Uploads dropped because the half was full, and the bytes they asked
	/// for. The first drop warns; the frame total is reported at swap.
	uint64					_IndexRingFrameDrops;
	uint64					_IndexRingFrameDropBytes;
	bool					_IndexRingDropReported;
	uint32					_IndexRingIdleFrames;
	uint64					_IndexRingIdlePeak;

	/// Static quad index pattern for renderRawQuads(): one host-visible
	/// VK_BUFFER_USAGE_INDEX_BUFFER_BIT buffer of 2048*6*2 bytes, created
	/// lazily and filled once. NULL until created or if allocation failed (the
	/// ring fallback then carries the quad indices).
	VkBuffer				_QuadIndexBuffer;
	VkDeviceMemory			_QuadIndexBufferMemory;
	void					*_QuadIndexBufferMapped;
	bool					_QuadIndexBufferAttempted;

	// --- Cached draw state ---
	/// Last viewport sent to the current command buffer, so material changes
	/// with the same zBias do not re-emit vkCmdSetViewport.
	VkViewport				_LastViewport;
	bool						_LastViewportValid;
	/// Last pipeline key -> pipeline hit (most consecutive draws share it).
	bool						_LastPipelineLookupValid;
	CPipelineKey				_LastPipelineLookupKey;
	VkPipeline					_LastPipelineLookupPipeline;
	/// Small direct-mapped pipeline lookup cache in front of _PipelineCache.
	struct SPipelineLookupEntry
	{
		CPipelineKey Key;
		VkPipeline Pipeline;
		bool Valid;
	};
	static const uint			PipelineLookupCacheSize = 256;
	SPipelineLookupEntry		_PipelineLookupCache[PipelineLookupCacheSize];
	CMatrix					_GLProjMat;
	/// _GLProjMat * _ChangeBasis, refreshed when the projection changes.
	CMatrix					_ProjChangeBasis;
	CMatrix					_ChangeBasis;
	CMatrix					_ModelViewMatrix;
	CVertexBuffer			*_CurrentVB;
	CIndexBuffer			*_CurrentIB;
	/// Driver side of _CurrentIB when it uses the persistent index buffer
	/// path, NULL when the draw must copy indices into the index ring.
	CIBDrvInfosVulkan		*_CurrentIBInfo;
	const uint8				*_IndexValues;
	uint32					_IndexFormat;
	bool					_BlendEnabled;
	uint32					_SrcBlend;
	uint32					_DstBlend;
	bool					_DepthTestEnabled;
	bool					_DepthWriteEnabled;
	uint32					_DepthFunc;
	CRGBA					_BlendConstantColor;
	CTextureVulkan			*_StageTextures[IDRV_PROGRAM_MAXSAMPLERS];
	/// Stage binds of the previous material. When the next material asks for
	/// the same texture in the same stage and the engine has not touched it,
	/// the image is already current: skip the share-name build and the infos
	/// lookup (measured at ~18% of a Debug frame, 1445 stage binds/frame).
	ITexture				*_StageTextureSrc[IDRV_PROGRAM_MAXSAMPLERS];
	CTextureVulkan			*_StageTextureVk[IDRV_PROGRAM_MAXSAMPLERS];
	uint64					_StageTextureGen[IDRV_PROGRAM_MAXSAMPLERS];
	/// Bumped when a texture drv infos is destroyed, so a recycled ITexture
	/// address can never match a cached stage entry.
	uint64					_TextureGeneration;
	uint64					_StatsTexInfoHits;
	uint64					_StatsTexInfoMisses;
	/// NLVK_STATS: sampler cache activity, per window. Lookups include the
	/// hits; creates counts the vkCreateSampler calls since startup.
	uint64					_StatsSamplerLookups;
	uint64					_StatsSamplerCreates;
	CRGBA					_MaterialColor;
	uint32					_TexEnv[4];
	uint8					_MappedUV[4];
	bool					_MaterialLighting;
	bool					_MaterialLightedVertexColor;
	bool					_MaterialAlphaTest;
	float					_MaterialAlphaRef;
	bool					_MaterialTwoSided;
	CMaterial::TShader		_MaterialShader;
	bool					_TexturesDirty;
	uint32					_ClearColorMask;
	SMaterialStateCache		_MaterialStateCache[4096];


public:
	// Used by the factory and by the vertex buffer driver infos.
	static const char		*driverName() { return "Vulkan"; }
	VkDevice				getDevice() const { return _Device; }
	bool					isFrameOpen() const { return _FrameOpen; }
	void					deferDestroyBuffer(VkBuffer buffer, VkDeviceMemory memory) { _PendingBufferDestroy.push_back(std::make_pair(_SwapBufferCounter, std::make_pair(buffer, memory))); }
	/// Release a user VP shader module and forget its cache entry.
	void					releaseUserVPShader(uint32 id);
	/// Release a user PP shader module and forget its cache entry.
	void					releaseUserPPShader(uint32 id);
	/// Destroy the Vulkan objects of a texture whose last ITexture is gone.
	void					releaseTextureDrvInfo(CTextureDrvInfosVulkan &info);

	/// First memory type that has `props`. `preferred` (optional) is asked for
	/// on top of `props` and silently dropped when the device has no such type,
	/// which is how the CpuReadWrite vertex buffers ask for cached host memory.
	uint32					findMemoryType(uint32 typeBits, VkMemoryPropertyFlags props,
								VkMemoryPropertyFlags preferred = 0) const;
	/// Reserve `size` bytes in the current frame's vertex ring (4-byte aligned)
	/// and return the offset, or 0xFFFFFFFF when the ring could not grow.
	uint32					allocVertexRing(uint32 size, const char *label = nullptr);
	/// Fallback for an upload that cannot use the vertex ring: a dedicated
	/// host-visible vertex buffer, returned mapped; null when even that
	/// allocation fails. `mapped` is the whole buffer, so lock() can hand the
	/// engine `mapped + begin`.
	VkBuffer				createDedicatedVertexUpload(uint32 size, void *&mapped);
	/// Allocate a host-visible mapped vertex buffer owned by the caller (not
	/// queued for deferred destruction). Used for FullRewrite orphan backing.
	VkBuffer				createMappedVertexBuffer(uint32 size, VkDeviceMemory &memory, void *&mapped);
	/// Upload a PartialWrite buffer's dirty shadow ranges into this frame's
	/// command buffer, in order with the draws that follow (GL3's flush()).
	bool					flushPartialWrites(CVertexBuffer &vb, CVBDrvInfosVulkan &info);
	/// Account one CpuReadWrite vertex-buffer snapshot (NLVK_STATS windows):
	/// bytes, time spent, and whether the source was the persistent buffer
	/// (host memory - uncached on RADV, so a copy costs ~0.4 ms per 128 KiB
	/// there) or this frame's earlier slice.
	void					countVBSnapshot(uint32 bytes, bool fromPersistent, uint64 allocNs, uint64 totalNs)	{
		++_StatsVBSnapshots;
		_StatsVBSnapshotBytes += bytes;
		_StatsVBSnapshotAllocNs += allocNs;
		_StatsVBSnapshotNs += totalNs;
		if (fromPersistent)
			++_StatsVBSnapshotFromPersistent;
		else
			++_StatsVBSnapshotFromSlice;
	}
	/// NLVK_STATS: true while the counters are kept. lock() is called several
	/// times per frame and only times itself when they are.
	bool					statsEnabled() const { return _StatsEnabled; }
	/// Account one lock() through the CpuReadWrite copy-on-write block.
	void					countVBCoWLock() { ++_StatsVBCoWLocks; }
	/// NLVK_VB_SHADOW: false restores writing into the ring slice (A/B only).
	bool					vbShadowEnabled() const { return _VbShadow; }
	/// NLVK_NO_VB_SNAPSHOT: false makes CoW draws bind the persistent buffer.
	bool					vbSnapshotsEnabled() const { return _VbSnapshots; }
	/// NLVK_NO_PARTIAL_UPLOAD: false keeps the old write-through for A/B.
	bool					partialUploadEnabled() const { return _PartialUploadEnabled; }
	/// Account an unlock() that mirrored the engine's write-shadow span into the
	/// persistent buffer (bytes), when the stats window is open.
	void					countShadowSync(uint32 bytes)
	{
		++_StatsShadowSyncs;
		_StatsShadowSyncBytes += bytes;
	}
	/// Give a CpuReadWrite draw its own copy of the shadow in the vertex ring.
	void					makeShadowSlice(CVBDrvInfosVulkan &info, uint64 now);
	/// CoW snapshot could not be allocated (ring exhausted): the build fell back
	/// to write-through, which is exactly the corruption the snapshot prevents.
	/// Rate-limited warning; counted in the NLVK_STATS window.
	void					countVBSnapshotFail()
	{
		++_StatsVBSnapshotFails;
		static int remain = 5;
		if (remain > 0)
		{
			--remain;
			nlwarning("Vulkan: vertex ring exhausted (ring %u KiB), a CpuReadWrite buffer is written through - recorded draws may see changed vertices",
				_VertexRingSize / 1024);
		}
	}
	/// Draw prologue shared by drawArrays()/drawIndexed()/renderRawQuads():
	/// advance the vertex buffer's frame state and report whether it has a
	/// buffer that can be bound. beginFrameState() resets _DrawBuffer to the
	/// persistent buffer, which is VK_NULL_HANDLE for _Dynamic (its data is in
	/// the ring) and for _PartialWrite (host shadow only), so the null check
	/// has to run after it. A draw that ends up without a buffer is counted and
	/// dropped: vkCmdBindVertexBuffers() with a null handle is a validation
	/// error and undefined behaviour.
	bool					beginVertexDraw(CVBDrvInfosVulkan &info);
	/// DBG-PERF: a draw was dropped because its stream buffer has no ring slice
	/// for this frame (ring exhausted, or the engine drew it without a lock).
	/// Should stay 0; a nonzero count is missing geometry, and before the
	/// PartialWrite fallback was removed it was garbage geometry.
	void					countStaleStreamDraw(const CVBDrvInfosVulkan &info)
	{
		++_StatsStaleStreamDraws;
		static int remain = 20;
		if (remain > 0)
		{
			--remain;
			nlwarning("Vulkan: stream vertex buffer has no ring slice for this frame (off=%u frame=%llu now=%llu); draw skipped",
				info._DrawOffset, (unsigned long long)info._DrawBufferFrame,
				(unsigned long long)_SwapBufferCounter);
		}
	}
	VkBuffer				vertexRingBuffer() const { return _VertexRing; }
	void					*vertexRingMapped() const { return _VertexRingMapped; }
	uint32					vertexRingGeneration() const { return _VertexRingGeneration; }
};

} /* namespace NLVULKAN */

#endif /* NL_DRIVER_VULKAN_H */
