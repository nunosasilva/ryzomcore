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

/**
 * Texture handling for the Vulkan driver.
 *
 * Textures are uploaded to device-local images through a staging buffer.
 * Compressed (DXTC) textures are uploaded directly as BC images when the
 * device supports them, and otherwise converted to RGBA8 on the CPU.
 */

#include "stdvulkan.h"
#include "driver_vulkan.h"

#include "nel/3d/texture_cube.h"
#include "nel/3d/texture_offscreen.h"

#include <chrono>
#include <cstdlib>

using namespace std;
using namespace NLMISC;
using namespace NL3D;

namespace NLVULKAN {

/// Monotonic nanoseconds for the NLVK_STATS upload counters.
static uint64 uploadNowNs()
{
	return (uint64)std::chrono::duration_cast<std::chrono::nanoseconds>(
		std::chrono::steady_clock::now().time_since_epoch()).count();
}

/// Accumulate the duration of a scope into the NLVK_STATS texture counters.
class CTextureCreateTimer
{
public:
	CTextureCreateTimer(bool enabled, uint64 *total, uint64 *count)
		: _Enabled(enabled), _Start(enabled ? uploadNowNs() : 0), _Total(total), _Count(count) {}
	~CTextureCreateTimer()
	{
		if (_Enabled)
		{
			*_Total += uploadNowNs() - _Start;
			++*_Count;
		}
	}
private:
	bool	_Enabled;
	uint64	_Start;
	uint64	*_Total;
	uint64	*_Count;
};

// ---------------------------------------------------------------------------
// Samplers
// ---------------------------------------------------------------------------

/// State of a texture the driver has no ITexture for yet (the 1x1 fallbacks)
/// or that has not been used through getTextureVulkan() yet: the engine's
/// own defaults, which is what every texture was sampled with before.
static CSamplerState defaultSamplerState(bool cube)
{
	CSamplerState state;
	state.Cube = cube;
	return state;
}

CSamplerState CDriverVulkan::textureSamplerState(const ITexture &tex) const
{
	CSamplerState state;
	state.Cube = tex.isTextureCube();
	// GL3 always clamps cube maps, whatever the ITexture says: sampling a
	// direction outside one face must not wrap it into the opposite one.
	state.WrapS = (uint8)(state.Cube ? ITexture::Clamp : tex.getWrapS());
	state.WrapT = (uint8)(state.Cube ? ITexture::Clamp : tex.getWrapT());
	state.MagFilter = (uint8)tex.getMagFilter();
	state.MinFilter = (uint8)tex.getMinFilter();
	// Same rule as GL3's setupTextureBasicParameters(): anisotropy only
	// applies to min filters that interpolate (mipmapped or not).
	if (_AnisotropicFilter > 1 && _SamplerAnisotropy &&
		tex.getMinFilter() > ITexture::NearestMipMapLinear)
	{
		uint aniso = (uint)_AnisotropicFilter;
		if (aniso > _MaxAnisotropy)
			aniso = _MaxAnisotropy;
		if (aniso > 255)
			aniso = 255;
		if (aniso > 1)
			state.Aniso = (uint8)aniso;
	}
	return state;
}

VkSampler CDriverVulkan::getSampler(const CSamplerState &state)
{
	++_StatsSamplerLookups;
	std::map<CSamplerState, VkSampler>::const_iterator it = _Samplers.find(state);
	if (it != _Samplers.end())
		return it->second;

	VkSamplerCreateInfo sci;
	memset(&sci, 0, sizeof(sci));
	sci.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
	sci.magFilter = state.MagFilter == ITexture::Nearest ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
	// The ITexture min filter names both the texture filter and the mip
	// filter, which Vulkan splits into minFilter and mipmapMode.
	switch (state.MinFilter)
	{
	case ITexture::NearestMipMapOff:
		sci.minFilter = VK_FILTER_NEAREST;
		sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
		break;
	case ITexture::NearestMipMapNearest:
		sci.minFilter = VK_FILTER_NEAREST;
		sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
		break;
	case ITexture::NearestMipMapLinear:
		sci.minFilter = VK_FILTER_NEAREST;
		sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
		break;
	case ITexture::LinearMipMapOff:
		sci.minFilter = VK_FILTER_LINEAR;
		sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
		break;
	case ITexture::LinearMipMapNearest:
		sci.minFilter = VK_FILTER_LINEAR;
		sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
		break;
	case ITexture::LinearMipMapLinear:
	default:
		sci.minFilter = VK_FILTER_LINEAR;
		sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
		break;
	}
	const VkSamplerAddressMode wrapS = state.WrapS == ITexture::Repeat
		? VK_SAMPLER_ADDRESS_MODE_REPEAT : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	const VkSamplerAddressMode wrapT = state.WrapT == ITexture::Repeat
		? VK_SAMPLER_ADDRESS_MODE_REPEAT : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	sci.addressModeU = wrapS;
	sci.addressModeV = wrapT;
	// W only addresses the third dimension of 3D/cube images. Cube faces must
	// not wrap into each other, so they clamp like GL3's cube samplers.
	sci.addressModeW = state.Cube ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : wrapT;
	sci.anisotropyEnable = state.Aniso > 1 ? VK_TRUE : VK_FALSE;
	sci.maxAnisotropy = state.Aniso > 1 ? (float)state.Aniso : 1.f;
	sci.minLod = 0.f;
	// GL's no-mipmap modes (GL_LINEAR / GL_NEAREST) sample level 0 only.
	// Vulkan has no "mipmapping disabled" flag: the equivalent is maxLod 0,
	// without which a texture would still be minified through its mip chain.
	// For the mipmapped modes the engine samples whatever chain the texture
	// has; Vulkan clamps an LOD past the last level to that level, so the
	// sampler needs no knowledge of the image's mip count (textures sharing a
	// state can differ there).
	const bool mipMapped = state.MinFilter != ITexture::NearestMipMapOff &&
		state.MinFilter != ITexture::LinearMipMapOff;
	sci.maxLod = mipMapped ? VK_LOD_CLAMP_NONE : 0.f;

	if (_StatsEnabled)
		++_StatsSamplerCreates;
	VkSampler sampler = VK_NULL_HANDLE;
	if (vkCreateSampler(_Device, &sci, NULL, &sampler) != VK_SUCCESS)
	{
		nlwarning("Vulkan: vkCreateSampler failed (wrap %u/%u, filters %u/%u, aniso %u)",
			state.WrapS, state.WrapT, state.MagFilter, state.MinFilter, state.Aniso);
		return VK_NULL_HANDLE;
	}
	_Samplers.insert(std::make_pair(state, sampler));
	return sampler;
}

void CDriverVulkan::updateTextureSampler(ITexture &tex, CTextureVulkan &vk)
{
	CSamplerState state = textureSamplerState(tex);
	// The state has been applied; GL3 clears the same flag after
	// setupTextureBasicParameters(). Only setWrapS/T and setFilterMode raise
	// it, so a texture that never changes its sampler state pays one compare.
	tex.clearFilterOrWrapModeTouched();
	if (vk.Sampler != VK_NULL_HANDLE && vk.SamplerState == state)
		return;
	VkSampler sampler = getSampler(state);
	if (sampler == VK_NULL_HANDLE)
		return;
	vk.Sampler = sampler;
	vk.SamplerState = state;
}

void CDriverVulkan::setAnisotropicFilter(sint filter)
{
	// The client config uses 0 (and -1) for "off"; filter 1 is the same thing
	// to the hardware.
	if (filter < 1)
		filter = 1;
	if (!_SamplerAnisotropy)
		filter = 1;
	else if ((uint)filter > _MaxAnisotropy)
		filter = (sint)_MaxAnisotropy;
	if (filter == _AnisotropicFilter)
		return;
	_AnisotropicFilter = filter;
	// Samplers already handed to textures stay valid (the cache is never
	// pruned), so nothing is destroyed and no frame in flight is disturbed.
	// Bumping the generation makes the next material setup resolve the stage
	// again and pick a sampler with the new anisotropy.
	++_TextureGeneration;
}

uint CDriverVulkan::getAnisotropicFilter() const
{
	return (uint)_AnisotropicFilter;
}

uint CDriverVulkan::getAnisotropicFilterMaximum() const
{
	return _MaxAnisotropy;
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

VkBuffer CDriverVulkan::createStagingBuffer(VkDeviceSize size, VkDeviceMemory *memory, void **mapped,
	VkBufferUsageFlags usage)
{
	if (memory)
		*memory = VK_NULL_HANDLE;
	if (mapped)
		*mapped = NULL;
	VkBufferCreateInfo bci;
	memset(&bci, 0, sizeof(bci));
	bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
	bci.size = size;
	bci.usage = usage;
	bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

	VkBuffer buffer = VK_NULL_HANDLE;
	if (vkCreateBuffer(_Device, &bci, NULL, &buffer) != VK_SUCCESS)
		return VK_NULL_HANDLE;

	VkMemoryRequirements req;
	vkGetBufferMemoryRequirements(_Device, buffer, &req);

	VkPhysicalDeviceMemoryProperties memProps;
	vkGetPhysicalDeviceMemoryProperties(_PhysicalDevice, &memProps);
	uint32 typeIndex = 0;
	bool found = false;
	for (uint32 i = 0; i < memProps.memoryTypeCount; ++i)
	{
		if ((req.memoryTypeBits & (1u << i)) &&
			(memProps.memoryTypes[i].propertyFlags & (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)) ==
			(VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT))
		{
			typeIndex = i;
			found = true;
			break;
		}
	}
	if (!found)
	{
		vkDestroyBuffer(_Device, buffer, NULL);
		return VK_NULL_HANDLE;
	}

	VkMemoryAllocateInfo mai;
	memset(&mai, 0, sizeof(mai));
	mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
	mai.allocationSize = req.size;
	mai.memoryTypeIndex = typeIndex;
	if (vkAllocateMemory(_Device, &mai, NULL, memory) != VK_SUCCESS)
	{
		vkDestroyBuffer(_Device, buffer, NULL);
		return VK_NULL_HANDLE;
	}
	if (vkBindBufferMemory(_Device, buffer, *memory, 0) != VK_SUCCESS)
	{
		vkDestroyBuffer(_Device, buffer, NULL);
		vkFreeMemory(_Device, *memory, NULL);
		*memory = VK_NULL_HANDLE;
		return VK_NULL_HANDLE;
	}
	if (mapped && vkMapMemory(_Device, *memory, 0, VK_WHOLE_SIZE, 0, mapped) != VK_SUCCESS)
	{
		vkDestroyBuffer(_Device, buffer, NULL);
		vkFreeMemory(_Device, *memory, NULL);
		*memory = VK_NULL_HANDLE;
		*mapped = NULL;
		return VK_NULL_HANDLE;
	}
	return buffer;
}

void CDriverVulkan::freeTextureObjects(CTextureVulkan &tex)
{
	if (!_Device)
		return;
	// A texture view recreated in place (createTextureImage) must also
	// invalidate the per-stage texture bind cache; the sampling view itself is
	// purged from the mega descriptor cache before it is destroyed below.
	if (tex.View != VK_NULL_HANDLE || tex.FaceViews[0] != VK_NULL_HANDLE || tex.DepthView != VK_NULL_HANDLE)
		++_TextureGeneration;
	for (uint i = 0; i < 6; ++i)
	{
		if (tex.FaceFramebuffers[i]) vkDestroyFramebuffer(_Device, tex.FaceFramebuffers[i], NULL);
		// Face views are only framebuffer attachments, never in the mega
		// descriptor cache (that uses the cube sampling view in tex.View).
		if (tex.FaceViews[i]) vkDestroyImageView(_Device, tex.FaceViews[i], NULL);
	}
	if (tex.Framebuffer) vkDestroyFramebuffer(_Device, tex.Framebuffer, NULL);
	// tex.Sampler and tex.DepthSampler are handles into the driver's sampler
	// cache, shared with other textures: they are not destroyed here.
	if (tex.View)
	{
		purgeMegaDescCacheView(tex.View);
		vkDestroyImageView(_Device, tex.View, NULL);
	}
	if (tex.DepthView)
	{
		purgeMegaDescCacheView(tex.DepthView);
		vkDestroyImageView(_Device, tex.DepthView, NULL);
	}
	if (tex.Image) vkDestroyImage(_Device, tex.Image, NULL);
	if (tex.Memory) vkFreeMemory(_Device, tex.Memory, NULL);
	if (tex.DepthImage) vkDestroyImage(_Device, tex.DepthImage, NULL);
	if (tex.DepthMemory) vkFreeMemory(_Device, tex.DepthMemory, NULL);
	tex = CTextureVulkan();
}

void CDriverVulkan::destroyTexture(CTextureVulkan &tex)
{
	if (!_Device)
		return;
	if (tex.Image == VK_NULL_HANDLE && tex.Memory == VK_NULL_HANDLE &&
		tex.View == VK_NULL_HANDLE && tex.Sampler == VK_NULL_HANDLE &&
		tex.DepthImage == VK_NULL_HANDLE && tex.DepthMemory == VK_NULL_HANDLE && tex.DepthView == VK_NULL_HANDLE &&
		tex.Framebuffer == VK_NULL_HANDLE &&
		tex.FaceViews[0] == VK_NULL_HANDLE && tex.FaceFramebuffers[0] == VK_NULL_HANDLE)
		return;
	// Commands that reference this texture may still be recording or in flight,
	// so retire it; beginFrame() frees it once no in-flight frame can use it.
	_PendingTextureDestroy.push_back(std::make_pair(_SwapBufferCounter, tex));
	tex = CTextureVulkan();
}

VkFormat CDriverVulkan::compressedTextureFormat(CBitmap::TType format) const
{
	// All BC formats are sampleable when textureCompressionBC is supported.
	// DXT1 loses its punch-through alpha if uploaded as BC1_RGB, so keep the
	// RGBA variant: Ryzom uses DXT1 for foliage and other masked textures.
	if (!_SupportsBC)
		return VK_FORMAT_UNDEFINED;
	switch (format)
	{
	case CBitmap::DXTC1:
	case CBitmap::DXTC1Alpha:	return VK_FORMAT_BC1_RGBA_UNORM_BLOCK;
	case CBitmap::DXTC3:		return VK_FORMAT_BC2_UNORM_BLOCK;
	case CBitmap::DXTC5:		return VK_FORMAT_BC3_UNORM_BLOCK;
	default:					return VK_FORMAT_UNDEFINED;
	}
}

void CDriverVulkan::releaseTextureDrvInfo(CTextureDrvInfosVulkan &info)
{
	// Invalidate the per-stage bind cache: it may hold a pointer into this
	// infos, and a later ITexture allocated at the same address must not hit it.
	++_TextureGeneration;
	_TextureUsed.erase(&info);
	if (_AllocatedTextureMemory >= info.TextureMemory)
		_AllocatedTextureMemory -= info.TextureMemory;
	else
		_AllocatedTextureMemory = 0;
	info.TextureMemory = 0;
	destroyTexture(info.Texture);
}

CTextureDrvInfosVulkan::~CTextureDrvInfosVulkan()
{
	// _Driver is always valid for the textures this driver created: IDriver's
	// release() destroys every CTextureDrvShare (and therefore every entry)
	// before the Vulkan device goes away.
	if (_Driver)
		_Driver->releaseTextureDrvInfo(*this);
}

/// Create the image, memory, view and sampler of a texture. Used for both
/// uploaded textures and render targets: the only difference is the usage
/// flags (render targets add COLOR_ATTACHMENT) and the format (compressed
/// textures keep their BC format, everything else is RGBA8).
bool CDriverVulkan::createTextureImage(uint32 width, uint32 height, uint mipCount,
	VkImageUsageFlags usage, VkFormat format, CTextureVulkan &out, uint32 layers, bool cube)
{
	CTextureCreateTimer statsTimer(_StatsEnabled, &_StatsTextureCreateNs, &_StatsTextureCreates);

	VkImageCreateInfo ici;
	memset(&ici, 0, sizeof(ici));
	ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
	ici.imageType = VK_IMAGE_TYPE_2D;
	ici.extent.width = width;
	ici.extent.height = height;
	ici.extent.depth = 1;
	ici.mipLevels = mipCount;
	ici.arrayLayers = layers;
	ici.flags = cube ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0;
	ici.format = format;
	ici.tiling = VK_IMAGE_TILING_OPTIMAL;
	ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	ici.usage = usage;
	ici.samples = VK_SAMPLE_COUNT_1_BIT;
	ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
	// NLVK_STATS: split the per-image cost. Loading creates thousands of
	// images and each one used to cost ~1.6 ms, which is the driver's whole
	// contribution to a zone load; this says which call owns it.
	uint64 stepStart = _StatsEnabled ? uploadNowNs() : 0;
	if (vkCreateImage(_Device, &ici, NULL, &out.Image) != VK_SUCCESS)
		return false;
	if (_StatsEnabled)
	{
		const uint64 n = uploadNowNs();
		_StatsTexImageCreateNs += n - stepStart;
		stepStart = n;
	}

	VkMemoryRequirements req;
	vkGetImageMemoryRequirements(_Device, out.Image, &req);
	out.MemorySize = req.size;
	VkMemoryAllocateInfo mai;
	memset(&mai, 0, sizeof(mai));
	mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
	mai.allocationSize = req.size;
	mai.memoryTypeIndex = findMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
	if (_StatsEnabled)
	{
		const uint64 n = uploadNowNs();
		_StatsTexImageMiscNs += n - stepStart;
		stepStart = n;
	}
	if (vkAllocateMemory(_Device, &mai, NULL, &out.Memory) != VK_SUCCESS)
	{
		freeTextureObjects(out);
		return false;
	}
	if (_StatsEnabled)
	{
		const uint64 n = uploadNowNs();
		_StatsTexImageAllocNs += n - stepStart;
		stepStart = n;
	}
	if (vkBindImageMemory(_Device, out.Image, out.Memory, 0) != VK_SUCCESS)
	{
		freeTextureObjects(out);
		return false;
	}

	VkImageViewCreateInfo vci;
	memset(&vci, 0, sizeof(vci));
	vci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
	vci.image = out.Image;
	vci.viewType = cube ? VK_IMAGE_VIEW_TYPE_CUBE : VK_IMAGE_VIEW_TYPE_2D;
	vci.format = format;
	vci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	vci.subresourceRange.levelCount = mipCount;
	vci.subresourceRange.layerCount = layers;
	if (vkCreateImageView(_Device, &vci, NULL, &out.View) != VK_SUCCESS)
	{
		freeTextureObjects(out);
		return false;
	}
	if (_StatsEnabled)
		_StatsTexImageViewNs += uploadNowNs() - stepStart;

	// A texture starts with the engine's default state (repeat wrap, linear
	// filtering, linear mips); getTextureVulkan() replaces this handle as soon
	// as it has an ITexture to read the real state from. The sampler is shared
	// with every other texture that asks for the same state.
	out.Sampler = getSampler(defaultSamplerState(cube));
	out.SamplerState = defaultSamplerState(cube);

	out.Width = width;
	out.Height = height;
	out.MipLevels = mipCount;
	out.Layers = layers;
	out.Cube = cube;
	out.Usage = usage;
	out.Format = format;
	out.Layout = VK_IMAGE_LAYOUT_UNDEFINED;
	return true;
}

/// NeL cube face -> standard (GL/Vulkan) cube image layer. NeL names its faces
/// in its Z-up world (+X, -X, +Y, -Y, +Z, -Z), but its +Y texture is the
/// standard (Y-up) -Z face and its +Z texture the standard +Y face. The GL
/// drivers apply this remap when they upload or render a cube texture
/// (CDriverGL::NLCubeFaceToGLCubeFace); the Vulkan cube sampler follows the
/// same convention, so NeL face k has to live in layer s_nelCubeFaceLayer[k]
/// for a lookup direction to sample the same NeL face as in GL.
static const uint32 s_nelCubeFaceLayer[6] = { 0, 1, 5, 4, 2, 3 };

/// Size of a texture used as a render target, in pixels. Cube textures keep
/// their size on the face textures (CTextureCube itself has none), so fall
/// back to the first non-null face when the cube does not report a size.
void CDriverVulkan::renderTargetSize(ITexture &tex, uint32 &width, uint32 &height)
{
	width = tex.getWidth();
	height = tex.getHeight();
	if (width != 0 && height != 0)
		return;
	CTextureCube *cube = dynamic_cast<CTextureCube *>(&tex);
	width = 0;
	height = 0;
	if (!cube)
		return;
	for (uint i = 0; i < 6; ++i)
	{
		ITexture *face = cube->getTexture((CTextureCube::TFace)i);
		if (face && face->getWidth() != 0 && face->getHeight() != 0)
		{
			width = face->getWidth();
			height = face->getHeight();
			return;
		}
	}
}

bool CDriverVulkan::createRenderTargetImage(ITexture &tex, CTextureVulkan &out)
{
	const bool cube = tex.isTextureCube();
	uint32 width = 0;
	uint32 height = 0;
	renderTargetSize(tex, width, height);
	if (width == 0 || height == 0)
		return false;

	// A cube render target is six faces of one image. Vulkan cannot attach a
	// cube view to a framebuffer, so the faces get their own 2D views and
	// framebuffers (see ensureRenderTarget()), while the sampling view stays a
	// cube view so the flatten pass can read it like GL does.
	if (cube && width != height)
	{
		nlwarning("Vulkan: cube render target with non-square faces %ux%u is not supported", width, height);
		return false;
	}

	const VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
		VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
	if (!createTextureImage(width, height, 1, usage, NL_VK_TEXTURE_FORMAT, out, cube ? 6 : 1, cube))
	{
		freeTextureObjects(out);
		return false;
	}
	// A colour render target can be sampled before the first draw fills it
	// (reflection, goo, particle or shadow reads). Vulkan does not
	// zero-initialise colour images, so clear it once at creation; the image
	// ends in SHADER_READ_ONLY and ensureRenderTarget() transitions from
	// whatever layout it is in. Cube targets are written face by face by the
	// env-map passes; leave their per-face setup to the render target code.
	if (!cube)
		clearTextureImage(out, 1);
	out.HasAlpha = true;
	out.SourceFormat = tex.getPixelFormat();

	// Water reflection targets can ask for a private sampled depth image:
	// separate from the shared depth pool, so it retains the reflected-scene
	// depth of this target for per-pixel depth-weighted reflection re-aim.
	const CTextureOffscreen *offscreen = dynamic_cast<const CTextureOffscreen *>(&tex);
	if (!cube && offscreen && offscreen->needsSampleableDepth() && _SampledDepthSupported)
	{
		VkImageCreateInfo dici;
		memset(&dici, 0, sizeof(dici));
		dici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
		dici.imageType = VK_IMAGE_TYPE_2D;
		dici.extent.width = width;
		dici.extent.height = height;
		dici.extent.depth = 1;
		dici.mipLevels = 1;
		dici.arrayLayers = 1;
		dici.format = _DepthFormat;
		dici.tiling = VK_IMAGE_TILING_OPTIMAL;
		dici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
		dici.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
		dici.samples = VK_SAMPLE_COUNT_1_BIT;
		dici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
		if (vkCreateImage(_Device, &dici, NULL, &out.DepthImage) != VK_SUCCESS)
		{
			freeTextureObjects(out);
			return false;
		}
		VkMemoryRequirements dreq;
		vkGetImageMemoryRequirements(_Device, out.DepthImage, &dreq);
		VkMemoryAllocateInfo dmai;
		memset(&dmai, 0, sizeof(dmai));
		dmai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
		dmai.allocationSize = dreq.size;
		dmai.memoryTypeIndex = findMemoryType(dreq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
		if (vkAllocateMemory(_Device, &dmai, NULL, &out.DepthMemory) != VK_SUCCESS ||
			vkBindImageMemory(_Device, out.DepthImage, out.DepthMemory, 0) != VK_SUCCESS)
		{
			freeTextureObjects(out);
			return false;
		}
		out.MemorySize += dreq.size;
		VkImageViewCreateInfo dvci;
		memset(&dvci, 0, sizeof(dvci));
		dvci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
		dvci.image = out.DepthImage;
		dvci.viewType = VK_IMAGE_VIEW_TYPE_2D;
		dvci.format = _DepthFormat;
		dvci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
		dvci.subresourceRange.levelCount = 1;
		dvci.subresourceRange.layerCount = 1;
		if (vkCreateImageView(_Device, &dvci, NULL, &out.DepthView) != VK_SUCCESS)
		{
			freeTextureObjects(out);
			return false;
		}
		CSamplerState depthState;
		depthState.WrapS = ITexture::Clamp;
		depthState.WrapT = ITexture::Clamp;
		depthState.MagFilter = ITexture::Nearest;
		depthState.MinFilter = ITexture::NearestMipMapOff;
		depthState.Aniso = 1;
		depthState.Cube = false;
		out.DepthSampler = getSampler(depthState);
		out.DepthLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	}

	if (cube)
	{
		for (uint32 face = 0; face < 6; ++face)
		{
			VkImageViewCreateInfo vci;
			memset(&vci, 0, sizeof(vci));
			vci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
			vci.image = out.Image;
			vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
			vci.format = out.Format;
			vci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
			vci.subresourceRange.baseMipLevel = 0;
			vci.subresourceRange.levelCount = 1;
			vci.subresourceRange.baseArrayLayer = s_nelCubeFaceLayer[face];
			vci.subresourceRange.layerCount = 1;
			if (vkCreateImageView(_Device, &vci, NULL, &out.FaceViews[face]) != VK_SUCCESS)
			{
				freeTextureObjects(out);
				return false;
			}
		}
	}
	nldebug("Vulkan: %srender target %ux%u created", cube ? "cube " : "", width, height);
	return true;
}

VkImageView CDriverVulkan::getWhiteTexture()
{
	return getSolidTexture(_WhiteTexture, 255, 255, 255, 255);
}

VkImageView CDriverVulkan::getBlackTexture()
{
	return getSolidTexture(_BlackTexture, 0, 0, 0, 255);
}

/// Create (once) a 1x1 texture with the given colour and return its view.
/// Bound in place of a material texture stage that has no usable image, so
/// that the descriptor stays valid and the shader samples what GL samples
/// from an incomplete texture (opaque black for a missing file).
VkImageView CDriverVulkan::getSolidTexture(CTextureVulkan &target, uint8 r, uint8 g, uint8 b, uint8 a)
{
	if (target.View != VK_NULL_HANDLE)
		return target.View;
	// A failed earlier attempt cleans up after itself; be defensive about any
	// partial handles that may still be present before retrying.
	if (target.Image != VK_NULL_HANDLE || target.Memory != VK_NULL_HANDLE)
		freeTextureObjects(target);

	const VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	if (!createTextureImage(1, 1, 1, usage, NL_VK_TEXTURE_FORMAT, target, 1, false))
		return VK_NULL_HANDLE;

	STextureStaging staging;
	if (!allocTextureStaging(4, staging))
	{
		freeTextureObjects(target);
		return VK_NULL_HANDLE;
	}
	uint8 *pixel = (uint8 *)staging.Mapped;
	pixel[0] = r;
	pixel[1] = g;
	pixel[2] = b;
	pixel[3] = a;

	STextureCopy copy;
	memset(&copy, 0, sizeof(copy));
	copy.Image = target.Image;
	copy.OldLayout = target.Layout;
	copy.BaseLevel = 0;
	copy.LevelCount = 1;
	copy.BaseLayer = 0;
	copy.LayerCount = 1;
	copy.Staging = staging.Buffer;
	copy.StagingBytes = 4;
	VkBufferImageCopy &region = copy.Regions[0];
	memset(&region, 0, sizeof(region));
	region.bufferOffset = staging.Offset;
	region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	region.imageSubresource.mipLevel = 0;
	region.imageSubresource.layerCount = 1;
	region.imageExtent.width = 1;
	region.imageExtent.height = 1;
	region.imageExtent.depth = 1;
	copy.RegionCount = 1;
	const bool recorded = recordTextureCopy(copy);
	if (staging.Dedicated != VK_NULL_HANDLE)
		deferDestroyBuffer(staging.Buffer, staging.Dedicated);
	if (!recorded)
	{
		freeTextureObjects(target);
		return VK_NULL_HANDLE;
	}
	// Every texel of a 1x1 fallback is the same colour, so the sampler does
	// not matter; use the shared default one.
	target.SamplerState = defaultSamplerState(false);
	target.Sampler = getSampler(target.SamplerState);
	target.Layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	target.Uploaded = true;
	return target.View;
}

VkImageView CDriverVulkan::getWhiteCubeTexture()
{
	if (_WhiteCubeTexture.View != VK_NULL_HANDLE)
		return _WhiteCubeTexture.View;
	if (_WhiteCubeTexture.Image != VK_NULL_HANDLE || _WhiteCubeTexture.Memory != VK_NULL_HANDLE)
		freeTextureObjects(_WhiteCubeTexture);
	const VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	if (!createTextureImage(1, 1, 1, usage, NL_VK_TEXTURE_FORMAT, _WhiteCubeTexture, 6, true))
		return VK_NULL_HANDLE;

	STextureStaging staging;
	if (!allocTextureStaging(6 * 4, staging))
	{
		freeTextureObjects(_WhiteCubeTexture);
		return VK_NULL_HANDLE;
	}
	for (uint i = 0; i < 6; ++i)
		memset((uint8 *)staging.Mapped + i * 4, 255, 4);

	STextureCopy copy;
	memset(&copy, 0, sizeof(copy));
	copy.Image = _WhiteCubeTexture.Image;
	copy.OldLayout = _WhiteCubeTexture.Layout;
	copy.BaseLevel = 0;
	copy.LevelCount = 1;
	copy.BaseLayer = 0;
	copy.LayerCount = 6;
	copy.Staging = staging.Buffer;
	copy.StagingBytes = 6 * 4;
	for (uint i = 0; i < 6; ++i)
	{
		VkBufferImageCopy &region = copy.Regions[copy.RegionCount];
		memset(&region, 0, sizeof(region));
		region.bufferOffset = staging.Offset + i * 4;
		region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		region.imageSubresource.baseArrayLayer = i;
		region.imageSubresource.layerCount = 1;
		region.imageExtent.width = 1;
		region.imageExtent.height = 1;
		region.imageExtent.depth = 1;
		++copy.RegionCount;
	}
	const bool recorded = recordTextureCopy(copy);
	if (staging.Dedicated != VK_NULL_HANDLE)
		deferDestroyBuffer(staging.Buffer, staging.Dedicated);
	if (!recorded)
	{
		freeTextureObjects(_WhiteCubeTexture);
		return VK_NULL_HANDLE;
	}
	_WhiteCubeTexture.Layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	_WhiteCubeTexture.Uploaded = true;
	return _WhiteCubeTexture.View;
}

// ---------------------------------------------------------------------------
// Upload
// ---------------------------------------------------------------------------

/// Bytes of one 4x4 block of a BC format, or 0 for other formats.
static uint32 compressedBlockBytes(VkFormat format)
{
	switch (format)
	{
	case VK_FORMAT_BC1_RGBA_UNORM_BLOCK:
	case VK_FORMAT_BC1_RGB_UNORM_BLOCK:	return 8;
	case VK_FORMAT_BC2_UNORM_BLOCK:
	case VK_FORMAT_BC3_UNORM_BLOCK:		return 16;
	default:							return 0;
	}
}

/// Bytes of the BC3 image of a mip level (4x4 blocks, 16 bytes each).
static uint32 bc3DataSize(uint32 width, uint32 height)
{
	return ((width + 3) / 4) * ((height + 3) / 4) * 16;
}

/// Pack an 8-bit RGB triple into a 565 endpoint.
static uint16 toRGB565(uint32 r, uint32 g, uint32 b)
{
	return (uint16)(((r * 31 + 127) / 255) << 11 | ((g * 63 + 127) / 255) << 5 | ((b * 31 + 127) / 255));
}

/// Nearest BC3 alpha code for a value relative to its block's max/min.
/// The original palette is min + the relative palette of d = max - min, so
/// the nearest index depends only on d and x = max - a. The table is built
/// once from the exact integer palette and the original ascending-index
/// tie-breaking (the common all-opaque / equal-alpha block needs no lookup).
struct CBC3AlphaCodeTable
{
	uint8_t Code[256][256];

	CBC3AlphaCodeTable()
	{
		for (uint32_t d = 0; d <= 255; ++d)
		{
			uint8_t alpha[8];
			alpha[0] = (uint8_t)d;
			alpha[1] = 0;
			for (uint32_t i = 2; i < 8; ++i)
				alpha[i] = d ? (uint8_t)(((8 - i) * d) / 7) : 0;
			for (uint32_t x = 0; x <= d; ++x)
			{
				const int a = (int)d - (int)x;
				uint32_t best = 0;
				uint32_t bestDist = 0xFFFFFFFFu;
				for (uint32_t p = 0; p < 8; ++p)
				{
					const uint32_t dist = (uint32_t)abs(a - (int)alpha[p]);
					if (dist < bestDist)
					{
						bestDist = dist;
						best = p;
					}
				}
				Code[d][x] = (uint8_t)best;
			}
		}
	}
};

static const CBC3AlphaCodeTable &alphaCodeTable()
{
	static const CBC3AlphaCodeTable table;
	return table;
}

/// Encode one 4x4 RGBA block as BC3 (DXT5): an 8-byte interpolation alpha
/// block followed by an 8-byte colour block. Edge blocks replicate the last
/// row/column, which is what the GPU reads back for a partial block.
///
/// The endpoints are the per-block bounding box (min/max per channel), the
/// classic simple encoder. It is not the highest-quality DXT encoder, but it
/// is deterministic, symmetric and good enough for the ForceDXTC request:
/// the client asks for a memory reduction, not for offline DDS quality.
/// This is scalar and output-identical to the straightforward 8-way/4-way
/// search, just reordered: alpha uses a precomputed relative-palette table,
/// the local bounds are found in one pass, and colour candidates are scored
/// over the whole block per palette entry (which the compiler vectorizes).
static NL_FORCE_INLINE void compressBlockBC3(const uint8 *src, uint32 srcStride, uint32 srcWidth, uint32 srcHeight,
	uint32 blockX, uint32 blockY, uint8 *dst)
{
	uint8 block[16 * 4];
	for (uint32 y = 0; y < 4; ++y)
	{
		const uint32 sy = std::min(blockY + y, srcHeight - 1);
		const uint8 *row = src + (size_t)sy * srcStride;
		for (uint32 x = 0; x < 4; ++x)
		{
			const uint32 sx = std::min(blockX + x, srcWidth - 1);
			memcpy(block + (y * 4 + x) * 4, row + (size_t)sx * 4, 4);
		}
	}

	// One pass for the alpha and colour bounds.
	uint32 minA = 255, maxA = 0;
	uint32 minR = 255, minG = 255, minB = 255;
	uint32 maxR = 0, maxG = 0, maxB = 0;
	for (uint32 i = 0; i < 16; ++i)
	{
		const uint8 *p = block + i * 4;
		const uint32 a = p[3];
		minA = std::min(minA, a); maxA = std::max(maxA, a);
		minR = std::min(minR, (uint32)p[0]); maxR = std::max(maxR, (uint32)p[0]);
		minG = std::min(minG, (uint32)p[1]); maxG = std::max(maxG, (uint32)p[1]);
		minB = std::min(minB, (uint32)p[2]); maxB = std::max(maxB, (uint32)p[2]);
	}

	// --- Alpha: 8-value palette between the block minimum and maximum ---
	// code 0 (max) wins every tie, so an equal-alpha block is all zero bits.
	dst[0] = (uint8)maxA;
	dst[1] = (uint8)minA;
	uint64 alphaBits = 0;
	if (maxA != minA)
	{
		const uint8 *code = alphaCodeTable().Code[maxA - minA];
		for (uint32 i = 0; i < 16; ++i)
			alphaBits |= (uint64)code[maxA - block[i * 4 + 3]] << (i * 3);
	}
	for (uint32 i = 0; i < 6; ++i)
		dst[2 + i] = (uint8)(alphaBits >> (i * 8));

	// --- Colour: bounding box endpoints in 565, 4-value mode ---
	uint16 c0 = toRGB565(maxR, maxG, maxB);
	uint16 c1 = toRGB565(minR, minG, minB);
	if (c0 < c1)
		std::swap(c0, c1); // 4-colour mode requires c0 > c1
	dst[8] = (uint8)c0;
	dst[9] = (uint8)(c0 >> 8);
	dst[10] = (uint8)c1;
	dst[11] = (uint8)(c1 >> 8);

	uint32 colorBits = 0;
	// code 0 wins every tie, so a block whose colour bounds are equal is all
	// zero bits without scoring any palette entry.
	if (!(minR == maxR && minG == maxG && minB == maxB))
	{
		// Expand the endpoints back to 8 bits, then the two interpolated colours.
		uint32 pal[4][3];
		const uint32 r0 = ((c0 >> 11) & 0x1F) * 255 / 31, g0 = ((c0 >> 5) & 0x3F) * 255 / 63, b0 = (c0 & 0x1F) * 255 / 31;
		const uint32 r1 = ((c1 >> 11) & 0x1F) * 255 / 31, g1 = ((c1 >> 5) & 0x3F) * 255 / 63, b1 = (c1 & 0x1F) * 255 / 31;
		pal[0][0] = r0; pal[0][1] = g0; pal[0][2] = b0;
		pal[1][0] = r1; pal[1][1] = g1; pal[1][2] = b1;
		pal[2][0] = (2 * r0 + r1) / 3; pal[2][1] = (2 * g0 + g1) / 3; pal[2][2] = (2 * b0 + b1) / 3;
		pal[3][0] = (r0 + 2 * r1) / 3; pal[3][1] = (g0 + 2 * g1) / 3; pal[3][2] = (b0 + 2 * b1) / 3;

		// Score each palette entry over all 16 pixels. Updating only on a
		// strict improvement keeps the original q = 0..3 tie order.
		uint32 bestDist[16];
		uint8 best[16];
		for (uint32 i = 0; i < 16; ++i)
		{
			bestDist[i] = 0xFFFFFFFFu;
			best[i] = 0;
		}
		for (uint32 q = 0; q < 4; ++q)
		{
			const int pr = (int)pal[q][0];
			const int pg = (int)pal[q][1];
			const int pb = (int)pal[q][2];
			for (uint32 i = 0; i < 16; ++i)
			{
				const uint8 *p = block + i * 4;
				const int dr = (int)p[0] - pr;
				const int dg = (int)p[1] - pg;
				const int db = (int)p[2] - pb;
				const uint32 d = (uint32)(dr * dr + dg * dg + db * db);
				if (d < bestDist[i])
				{
					bestDist[i] = d;
					best[i] = (uint8)q;
				}
			}
		}
		for (uint32 i = 0; i < 16; ++i)
			colorBits |= (uint32)best[i] << (i * 2);
	}
	dst[12] = (uint8)colorBits;
	dst[13] = (uint8)(colorBits >> 8);
	dst[14] = (uint8)(colorBits >> 16);
	dst[15] = (uint8)(colorBits >> 24);
}

/// Compress a whole RGBA mip level to BC3.
static void compressRGBAtoBC3(const uint8 *src, uint32 width, uint32 height, uint8 *dst)
{
	const uint32 blocksX = (width + 3) / 4;
	const uint32 blocksY = (height + 3) / 4;
	for (uint by = 0; by < blocksY; ++by)
	{
		for (uint bx = 0; bx < blocksX; ++bx)
		{
			compressBlockBC3(src, width * 4, width, height, bx * 4, by * 4,
				dst + ((size_t)by * blocksX + bx) * 16);
		}
	}
}

/// Bytes per texel of an uncompressed CBitmap format, or 0 for a format that
/// has to be converted before it can be read (the compressed ones).
static uint sourcePixelSize(CBitmap::TType format)
{
	switch (format)
	{
	case CBitmap::RGBA:				return 4;
	case CBitmap::AlphaLuminance:	return 2;
	case CBitmap::Alpha:
	case CBitmap::Luminance:		return 1;
	default:						return 0;
	}
}

/// Make sure the texture bitmap is in a format the upload can read directly.
///
/// Compressed textures are decompressed in place once (they are file data and
/// never receive partial updates after that). The uncompressed formats are
/// read where they are and the texture is NOT modified: in particular
/// CTextureFont owns an Alpha atlas that it keeps writing one coverage byte
/// per texel to between uploads, and rewriting that bitmap as RGBA here (as an
/// unconditional convertToType() used to do) corrupts the whole glyph atlas.
static bool prepareTexturePixels(ITexture &tex)
{
	if (sourcePixelSize(tex.getPixelFormat()) != 0)
		return true;
	return tex.convertToType(CBitmap::RGBA);
}

/// Convert `count` texels of one bitmap row to RGBA8.
static void convertRowToRGBA(const uint8 *src, uint count, CBitmap::TType format, uint8 *dst)
{
	switch (format)
	{
	case CBitmap::RGBA:
		memcpy(dst, src, (size_t)count * 4);
		break;
	case CBitmap::Alpha:
		// Coverage mask: the colour comes from the material / vertex colour.
		for (uint i = 0; i < count; ++i)
		{
			dst[i * 4 + 0] = 255;
			dst[i * 4 + 1] = 255;
			dst[i * 4 + 2] = 255;
			dst[i * 4 + 3] = src[i];
		}
		break;
	case CBitmap::Luminance:
		for (uint i = 0; i < count; ++i)
		{
			dst[i * 4 + 0] = src[i];
			dst[i * 4 + 1] = src[i];
			dst[i * 4 + 2] = src[i];
			dst[i * 4 + 3] = 255;
		}
		break;
	case CBitmap::AlphaLuminance:
		for (uint i = 0; i < count; ++i)
		{
			dst[i * 4 + 0] = src[i * 2 + 0];
			dst[i * 4 + 1] = src[i * 2 + 0];
			dst[i * 4 + 2] = src[i * 2 + 0];
			dst[i * 4 + 3] = src[i * 2 + 1];
		}
		break;
	default:
		nlassert(sourcePixelSize(format) != 0);
		break;
	}
}

/// Copy a rect of one mip level to `dst` as tightly packed RGBA8.
static void copyTextureRect(ITexture &tex, uint mipLevel, const NLMISC::CRect &rect, uint8 *dst)
{
	const CBitmap::TType format = tex.getPixelFormat();
	const uint bytesPerPixel = sourcePixelSize(format);
	const uint srcWidth = tex.getWidth(mipLevel);
	const uint8 *src = (const uint8 *)tex.getPixels(mipLevel).getPtr();
	if (format == CBitmap::RGBA)
	{
		if (rect.X == 0 && rect.Width == (sint)srcWidth)
		{
			memcpy(dst, src + (size_t)rect.Y * srcWidth * 4, (size_t)rect.Width * rect.Height * 4);
			return;
		}
		for (sint y = 0; y < rect.Height; ++y)
		{
			const uint8 *row = src + ((size_t)(rect.Y + y) * srcWidth + rect.X) * 4;
			memcpy(dst + (size_t)y * rect.Width * 4, row, (size_t)rect.Width * 4);
		}
		return;
	}
	for (sint y = 0; y < rect.Height; ++y)
	{
		const uint8 *row = src + ((size_t)(rect.Y + y) * srcWidth + rect.X) * bytesPerPixel;
		convertRowToRGBA(row, rect.Width, format, dst + (size_t)y * rect.Width * 4);
	}
}

/// Clip a client rect to a mip level. Returns false when nothing is left.
static bool clampTextureRect(NLMISC::CRect &rect, uint width, uint height)
{
	sint x0 = rect.X, y0 = rect.Y;
	sint x1 = rect.X + rect.Width, y1 = rect.Y + rect.Height;
	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 > (sint)width) x1 = (sint)width;
	if (y1 > (sint)height) y1 = (sint)height;
	if (x1 <= x0 || y1 <= y0)
		return false;
	rect.X = x0;
	rect.Y = y0;
	rect.Width = x1 - x0;
	rect.Height = y1 - y0;
	return true;
}

/// True when two valid rects share at least one texel. Regions passed to one
/// vkCmdCopyBufferToImage must not overlap.
static bool overlapTextureRects(const NLMISC::CRect &a, const NLMISC::CRect &b)
{
	return a.X < b.X + (sint32)b.Width && b.X < a.X + (sint32)a.Width &&
		a.Y < b.Y + (sint32)b.Height && b.Y < a.Y + (sint32)a.Height;
}


// ---------------------------------------------------------------------------
// Texture debug hook (NLVK_TEXDBG=<substring>|1)
//
// Prints, for the textures whose share name matches the filter, which stage
// created the image, with which format/mip count and whether the pixels were
// uploaded, plus every share-name hit and every streaming region. This is what
// is needed to tell a partially-uploaded shared image from a wrong bind.
// ---------------------------------------------------------------------------
static const char *texDbgEnv()
{
	static const char *env = NULL;
	static bool init = false;
	if (!init)
	{
		env = getenv("NLVK_TEXDBG");
		init = true;
	}
	return (env && *env) ? env : NULL;
}

static bool texDbgActive()
{
	return texDbgEnv() != NULL;
}

static bool texDbgEnabled(const std::string &name)
{
	const char *env = texDbgEnv();
	if (!env)
		return false;
	if (!strcmp(env, "1"))
		return true;
	return toLowerAscii(name).find(toLowerAscii(std::string(env))) != std::string::npos;
}

static void texDbgName(ITexture &tex, std::string &out)
{
	out.clear();
	// Only shared textures have a getShareName() contract; CTextureMem and
	// other unshared classes assert when it is called without sharing.
	if (tex.supportSharing())
		out = toLowerAscii(tex.getShareName());
	if (out.empty())
		out = "<unshared>";
}


/// Extent (in texels, as vkCmdCopyBufferToImage expects even for compressed
/// formats) and byte size of one mip level. The byte size accounts for the
/// 4x4 compressed blocks.
static bool textureLevelLayout(VkFormat format, uint32 width, uint32 height, VkExtent3D &extent, VkDeviceSize &bytes)
{
	if (width == 0 || height == 0)
		return false;
	extent.width = width;
	extent.height = height;
	extent.depth = 1;
	switch (format)
	{
	case VK_FORMAT_BC1_RGB_UNORM_BLOCK:
	case VK_FORMAT_BC1_RGBA_UNORM_BLOCK:
		bytes = (VkDeviceSize)max(1u, (width + 3) / 4) * max(1u, (height + 3) / 4) * 8;
		return true;
	case VK_FORMAT_BC2_UNORM_BLOCK:
	case VK_FORMAT_BC3_UNORM_BLOCK:
	case VK_FORMAT_BC4_UNORM_BLOCK:
	case VK_FORMAT_BC5_UNORM_BLOCK:
	case VK_FORMAT_BC6H_UFLOAT_BLOCK:
	case VK_FORMAT_BC7_UNORM_BLOCK:
		bytes = (VkDeviceSize)max(1u, (width + 3) / 4) * max(1u, (height + 3) / 4) * 16;
		return true;
	case VK_FORMAT_R8G8B8A8_UNORM:
	case VK_FORMAT_R8G8B8A8_SRGB:
		bytes = (VkDeviceSize)width * height * 4;
		return true;
	default:
		return false;
	}
}

/// Fill every mip level with zeros (black, or transparent for the BC formats
/// with alpha). Used when an image is created before its pixels are streamed
/// in: without it the sampler reads *undefined* device memory in the frames
/// between the creation and the end of the upload, which shows up as
/// green/magenta garbage on the meshes that are drawn meanwhile.
bool CDriverVulkan::ensureClearStaging(VkDeviceSize size)
{
	if (_ClearStaging != VK_NULL_HANDLE && _ClearStagingSize >= size)
		return true;

	// 16 MiB covers every streamed mip zero we have seen; a larger image
	// grows the buffer instead of silently reading past it. The old buffer
	// can still be referenced by a pending copy, so retire it normally.
	const VkDeviceSize sixteenMiB = (VkDeviceSize)16 * 1024 * 1024;
	const VkDeviceSize capacity = size > sixteenMiB ? size : sixteenMiB;
	void *mapped = NULL;
	VkDeviceMemory memory = VK_NULL_HANDLE;
	VkBuffer buffer = createStagingBuffer(capacity, &memory, &mapped);
	if (buffer == VK_NULL_HANDLE)
		return false;
	memset(mapped, 0, (size_t)capacity);
	if (_ClearStaging != VK_NULL_HANDLE)
		deferDestroyBuffer(_ClearStaging, _ClearStagingMemory);
	_ClearStaging = buffer;
	_ClearStagingMemory = memory;
	_ClearStagingSize = capacity;
	return true;
}

/// Fill every mip level with zeros (black, or transparent for the BC formats
/// with alpha). Used when an image is created before its pixels are streamed
/// in: without it the sampler reads *undefined* device memory in the frames
/// between the creation and the end of the upload, which shows up as
/// green/magenta garbage on the meshes that are drawn meanwhile.
///
/// The zero source is a persistent buffer outside the shared staging ring.
/// When the clear used the ring it could shift or be overwritten by the large
/// map/UI/streamed uploads, and the 3D image then sampled their pixels (the
/// Fairhaven stable/arched artefacts).
bool CDriverVulkan::clearTextureImage(CTextureVulkan &out, uint32 mipCount)
{
	// NLVK_NO_TEX_CLEAR=1 A/B switch: fall back to the old layout-only
	// transition, i.e. the image keeps undefined contents until its streamed
	// regions arrive. Only for measuring this path; the pixels are garbage.
	if (!_TextureClearEnabled)
		return false;

	if (out.Image == VK_NULL_HANDLE || mipCount == 0)
		return false;

	if (mipCount > MaxTextureCopyRegions)
		nlwarning("Vulkan: clearing %u mips of a %ux%u image exceeds the %u-region batch",
			mipCount, out.Width, out.Height, MaxTextureCopyRegions);

	VkExtent3D extent;
	VkDeviceSize levelBytes = 0;
	if (!textureLevelLayout(out.Format, out.Width, out.Height, extent, levelBytes) || levelBytes == 0)
		return false;

	const uint32 clearMips = min(mipCount, MaxTextureCopyRegions);
	if (!ensureClearStaging(levelBytes))
		return false;

	CTextureCreateTimer statsTimer(_StatsEnabled, &_StatsTexClearNs, &_StatsTexClearCount);
	if (_StatsEnabled)
		_StatsTexClearBytes += levelBytes;

	STextureCopy copy;
	copy.Image = out.Image;
	copy.OldLayout = out.Layout;
	copy.BaseLevel = 0;
	copy.LevelCount = clearMips;
	copy.BaseLayer = 0;
	copy.LayerCount = 1;
	copy.Staging = _ClearStaging;
	copy.StagingBytes = levelBytes;

	uint32 w = out.Width, h = out.Height;
	for (uint32 i = 0; i < clearMips; ++i)
	{
		VkExtent3D levelExtent;
		VkDeviceSize bytes = 0;
		if (!textureLevelLayout(out.Format, w, h, levelExtent, bytes))
			break;
		VkBufferImageCopy &region = copy.Regions[copy.RegionCount];
		memset(&region, 0, sizeof(region));
		// Every level reads from the start of the persistent zero buffer:
		// the buffer only has to hold the biggest level (mip 0).
		region.bufferOffset = 0;
		region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		region.imageSubresource.mipLevel = i;
		region.imageSubresource.baseArrayLayer = 0;
		region.imageSubresource.layerCount = 1;
		region.imageExtent = levelExtent;
		++copy.RegionCount;
		w = max(1u, w >> 1);
		h = max(1u, h >> 1);
	}

	return recordTextureCopy(copy);
}

bool CDriverVulkan::resolveTextureUploadFormat(const ITexture &tex, VkFormat &format, bool &compressFromRGBA) const
{
	format = VK_FORMAT_UNDEFINED;
	compressFromRGBA = false;
	const ITexture::TUploadFormat uploadFormat = tex.getUploadFormat();
	const CBitmap::TType pixelFormat = tex.getPixelFormat();

	// Compressed textures stay compressed all the way to the GPU when the
	// device can sample BC images. Automatic format takes whatever the bitmap
	// holds. An explicit DXTC5 also keeps BC3 when the bitmap really is DXTC5
	// (landscape tiles are DXT5 DDS files); an explicit format on an RGBA
	// bitmap (UI textures set DXTC5 without being compressed) stays RGBA8.
	if (uploadFormat == ITexture::Auto ||
	    (uploadFormat == ITexture::DXTC5 && pixelFormat == CBitmap::DXTC5))
		format = compressedTextureFormat(pixelFormat);
	if (format != VK_FORMAT_UNDEFINED)
		return true;

	// ForceDXTCCompression: the client asks for runtime DXT compression of
	// uncompressed RGBA textures (client.cfg ForceDXTC). The engine has no
	// RGBA->DXT compressor (CBitmap::convertToDXTC5 only rewrites DXT1 data),
	// so the driver encodes BC3 here when the device can sample BC images.
	if (_ForceDXTCCompression && _SupportsBC &&
		uploadFormat == ITexture::Auto && pixelFormat == CBitmap::RGBA &&
		tex.allowDegradation())
	{
		format = VK_FORMAT_BC3_UNORM_BLOCK;
		compressFromRGBA = true;
		return true;
	}

	format = NL_VK_TEXTURE_FORMAT;
	return false;
}

bool CDriverVulkan::uploadTextureVulkan(ITexture &tex, CTextureVulkan &out, bool upload)
{
	destroyTexture(out);

	// A render target is drawn into, not uploaded: give it an image the
	// render-target path can attach and skip pixel generation entirely. Cube
	// render targets get six layers and one view per face.
	const bool renderTarget = tex.getRenderTarget();
	if (!renderTarget)
	{
		// A fresh image uploads the whole bitmap: a texture that normally
		// regenerates only invalid rects must rebuild all of it (CTextureFar).
		tex.requestFullGenerate();
		tex.generate();
	}
	if (renderTarget)
		return createRenderTargetImage(tex, out);

	// Cube maps are six face textures, not a bitmap on the ITexture itself:
	// they need a cube image and a face-by-face upload.
	if (tex.isTextureCube())
		return uploadTextureCubeVulkan(tex, out);

	uint width = tex.getWidth();
	uint height = tex.getHeight();
	if (width == 0 || height == 0)
		return false;

	VkFormat format = NL_VK_TEXTURE_FORMAT;
	bool compressFromRGBA = false;
	const bool compressed = resolveTextureUploadFormat(tex, format, compressFromRGBA);

	std::string dbgName;
	bool dbg = false;
	if (texDbgActive())
	{
		texDbgName(tex, dbgName);
		dbg = texDbgEnabled(dbgName);
	}

	uint mipCount = 1;
	if (tex.mipMapOn())
	{
		if (compressed && !compressFromRGBA)
		{
			// DDS files ship their mip chain; CBitmap::buildMipMaps() only
			// works on RGBA data and would decompress the whole texture.
			mipCount = max(1u, (uint)tex.getMipMapCount());
		}
		else
		{
			tex.buildMipMaps();
			mipCount = max(1u, (uint)tex.getMipMapCount());
		}
	}
	// TRANSFER_SRC is always on so any texture can be the source of
	// stretchRect()'s vkCmdBlitImage (the engine also stretches plain textures).
	VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
		VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
	if (!createTextureImage(width, height, mipCount, usage, format, out))
		return false;

	out.HasAlpha = true;
	out.Compressed = compressed;
	out.CompressFromRGBA = compressFromRGBA;
	out.SourceFormat = tex.getPixelFormat();
	if (dbg)
		nlinfo("VulkanTexDbg: create '%s' image=%p %ux%u srcFmt=%d upFmt=%d compressed=%d vkFmt=%d mips=%u upload=%d",
			dbgName.c_str(), (void *)out.Image, width, height, (int)out.SourceFormat, (int)tex.getUploadFormat(),
			(int)compressed, (int)format, mipCount, (int)upload);
	if (compressFromRGBA)
		nldebug("Vulkan: ForceDXTC: compressing RGBA texture %ux%u (%u mips) to BC3", width, height, mipCount);

	if (compressed)
		nldebug("Vulkan: compressed texture %ux%u %u mips format=%d uploaded as BC",
			width, height, mipCount, (int)out.SourceFormat);

	if (!upload)
	{
		// No pixels yet (a texture the caller streams in with
		// uploadTexture()/touchRect()). The image view covers every mip
		// level and the sampler may read any of them, while a region upload
		// only ever transitions the level it writes, so put the whole image in
		// the shader-read layout now. The contents are undefined either way.
		// Zero the whole chain: the caller streams the real pixels in later
		// (uploadTexture()/uploadTextureRegion()), and until it does the meshes
		// that are already drawn sample this image. Leaving it undefined shows
		// whatever the tiled device memory happened to contain (green/magenta
		// checkers for a few seconds after a shape is loaded).
		out.Layout = VK_IMAGE_LAYOUT_UNDEFINED;
		if (!clearTextureImage(out, mipCount))
		{
			// No clear possible for this format: fall back to the layout-only
			// transition so the image is at least sampleable.
			STextureCopy copy;
			copy.Image = out.Image;
			copy.OldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
			copy.BaseLevel = 0;
			copy.LevelCount = mipCount;
			if (!recordTextureCopy(copy))
				return false;
		}
		out.Layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
		// NB: not "uploaded": the pixels are still the zero clear, the real
		// ones are streamed in later through uploadTexture().
		out.Uploaded = false;
		if (dbg)
			nlinfo("VulkanTexDbg: '%s' image created WITHOUT pixels (cleared to zero, %u mips)", dbgName.c_str(), mipCount);
		return true;
	}

	return uploadTexturePixels(tex, out);
}

// ---------------------------------------------------------------------------
// Upload staging ring
// ---------------------------------------------------------------------------

bool CDriverVulkan::createStagingRing(uint32 size)
{
	VkBufferCreateInfo bci;
	memset(&bci, 0, sizeof(bci));
	bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
	bci.size = size;
	bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
	bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
	VkBuffer buffer = VK_NULL_HANDLE;
	if (vkCreateBuffer(_Device, &bci, NULL, &buffer) != VK_SUCCESS)
		return false;
	VkMemoryRequirements req;
	vkGetBufferMemoryRequirements(_Device, buffer, &req);
	VkMemoryAllocateInfo mai;
	memset(&mai, 0, sizeof(mai));
	mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
	mai.allocationSize = req.size;
	mai.memoryTypeIndex = findMemoryType(req.memoryTypeBits,
		VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
	VkDeviceMemory memory = VK_NULL_HANDLE;
	if (vkAllocateMemory(_Device, &mai, NULL, &memory) != VK_SUCCESS)
	{
		vkDestroyBuffer(_Device, buffer, NULL);
		return false;
	}
	vkBindBufferMemory(_Device, buffer, memory, 0);
	void *mapped = NULL;
	if (vkMapMemory(_Device, memory, 0, VK_WHOLE_SIZE, 0, &mapped) != VK_SUCCESS)
	{
		vkDestroyBuffer(_Device, buffer, NULL);
		vkFreeMemory(_Device, memory, NULL);
		return false;
	}

	// Copies already recorded reference the old buffer: retire it at a frame
	// boundary like every other ring.
	if (_StagingRing)
		deferDestroyBuffer(_StagingRing, _StagingRingMemory);
	_StagingRing = buffer;
	_StagingRingMemory = memory;
	_StagingRingMapped = mapped;
	_StagingRingSize = size;
	_StagingRingHalf = size / 2;
	_StagingRingFrameBase = _FrameIndex * _StagingRingHalf;
	_StagingRingOffset = _StagingRingFrameBase;
	_StagingRingOffsetSlot = _FrameIndex;
	_StagingRingIdleFrames = 0;
	return true;
}

bool CDriverVulkan::growStagingRing(uint32 required)
{
	// One copy cannot be split over two buffers, so the ring must have a half
	// that fits it. Very large textures get a dedicated staging buffer instead
	// (see allocTextureStaging()), which keeps the ring small.
	uint32 newSize = _StagingRingSize ? _StagingRingSize : NL_VK_STAGING_RING_INITIAL;
	// Always double: the ring grew because this frame's slice did not fit, not
	// necessarily because one copy is bigger than the current half.
	while (newSize / 2 < required || newSize <= _StagingRingSize)
	{
		if (newSize >= NL_VK_STAGING_RING_MAX)
			return false;
		newSize *= 2;
	}
	if (!createStagingRing(newSize))
		return false;
	nlinfo("Vulkan: texture staging ring grown to %u bytes (%u bytes needed)", newSize, required);
	return true;
}

void CDriverVulkan::shrinkStagingRing()
{
	// The loading phase can grow the ring to tens of MiB; in game the traffic
	// is a few KiB per frame. Rebuild it at its initial size once it is idle
	// (see swapBuffers()), so the memory comes back. The old buffer is retired
	// with the frame that may still read it, like any other ring growth.
	if (_StagingRingSize <= NL_VK_STAGING_RING_INITIAL)
		return;
	if (createStagingRing(NL_VK_STAGING_RING_INITIAL))
		nlinfo("Vulkan: texture staging ring shrunk to %u bytes (idle)", NL_VK_STAGING_RING_INITIAL);
}

bool CDriverVulkan::allocTextureStaging(VkDeviceSize size, STextureStaging &out)
{
	out.Buffer = VK_NULL_HANDLE;
	out.Dedicated = VK_NULL_HANDLE;
	out.Offset = 0;
	out.Mapped = NULL;
	if (size == 0 || size > 0xFFFFFFFFu)
		return false;

	// BC blocks are at most 16 bytes and RGBA texels 4, so 16-byte alignment
	// satisfies every bufferOffset requirement of vkCmdCopyBufferToImage.
	const VkDeviceSize alignment = 16;
	// This frame slot's half of the ring. Uploads can also arrive between two
	// frames, after _FrameIndex moved to the next slot but before beginFrame()
	// updated _StagingRingFrameBase; always use this slot's base, not the
	// member, or the first such upload would grow the ring for no reason.
	const uint32 frameBase = _StagingRingHalf ? _FrameIndex * _StagingRingHalf : 0;
	// Claim this slot's half only if the current offset belongs to the other
	// slot (or is out of range). An offset sitting exactly at the end of our
	// own half is a full half: the next allocation grows the ring or uses a
	// dedicated buffer rather than wrapping and overwriting staged copies.
	if (_StagingRingHalf &&
		(_StagingRingOffsetSlot != _FrameIndex ||
		 _StagingRingOffset < frameBase || _StagingRingOffset > frameBase + _StagingRingHalf))
	{
		_StagingRingOffset = frameBase;
		_StagingRingOffsetSlot = _FrameIndex;
	}
	VkDeviceSize offset = ((VkDeviceSize)_StagingRingOffset + alignment - 1) & ~(alignment - 1);
	if (_StagingRing == VK_NULL_HANDLE || offset + size > (VkDeviceSize)frameBase + _StagingRingHalf)
	{
		// Grow so that this frame's whole upload set fits: the copies already
		// recorded still occupy their slices, so only the space after them
		// helps. Passing just `size` doubles the ring once per copy instead.
		const uint64 needed64 = (offset - frameBase) + size;
		const uint32 needed = needed64 > 0xFFFFFFFFull ? 0xFFFFFFFFu : (uint32)needed64;
		if (!growStagingRing(needed))
		{
			// Too large for the ring: one dedicated allocation, retired with the
			// frame that reads it.
			void *mapped = NULL;
			VkDeviceMemory memory = VK_NULL_HANDLE;
			out.Buffer = createStagingBuffer(size, &memory, &mapped);
			if (out.Buffer == VK_NULL_HANDLE)
				return false;
			out.Dedicated = memory;
			out.Mapped = mapped;
			return true;
		}
		offset = ((VkDeviceSize)_StagingRingOffset + alignment - 1) & ~(alignment - 1);
	}

	// Uploads can arrive after swapBuffers() advanced _FrameIndex but before the
	// next beginFrame() waits that slot's fence. The bytes of this half belong
	// to the submission made two frames ago, which beginFrame() has not waited
	// yet; writing them here would race the GPU that may still be reading that
	// half for the previous upload batch, and the recorded copies would later
	// commit the overwritten bytes. beginFrame() does the same wait moments
	// later, so this only moves it before the first between-frame write.
	if (_StagingRingHalf && !_UploadRecording && _SwapBufferCounter > _FrameIndex)
	{
		VkResult fence;
		uint32 stalled = 0;
		for (;;)
		{
			fence = vkWaitForFences(_Device, 1, &_Fences[_FrameIndex], VK_TRUE, 5000000000ull);
			if (fence != VK_TIMEOUT)
				break;
			++stalled;
			nlwarning("Vulkan: staging upload fence for frame %u still unsignalled after %u s - the GPU is not making progress",
				_FrameIndex, stalled * 5);
		}
		if (fence != VK_SUCCESS)
		{
			noteDeviceLost(fence);
			nlwarning("Vulkan: staging upload fence wait failed (%d)", (int)fence);
			return false;
		}
	}

	out.Buffer = _StagingRing;
	out.Offset = offset;
	out.Mapped = (uint8 *)_StagingRingMapped + offset;
	_StagingRingOffset = (uint32)(offset + size);
	return true;
}

// ---------------------------------------------------------------------------
// Upload recording
// ---------------------------------------------------------------------------

bool CDriverVulkan::beginUploadBatch()
{
	// Called by beginFrame() after the frame fence proved that the submission
	// which used this command buffer last has finished.
	_UploadRecording = false;
	_UploadEndFailed = false;
	_UploadCopyCount = 0;
	VkCommandBufferBeginInfo bi;
	memset(&bi, 0, sizeof(bi));
	bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
	bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
	if (vkBeginCommandBuffer(_UploadCommandBuffers[_FrameIndex], &bi) != VK_SUCCESS)
	{
		nlwarning("Vulkan: vkBeginCommandBuffer(upload) failed");
		return false;
	}
	_UploadRecording = true;

	// Copies the engine asked for between the previous frame and this one.
	for (size_t i = 0; i < _PendingTextureCopies.size(); ++i)
		recordTextureCopy(_PendingTextureCopies[i]);
	_PendingTextureCopies.clear();
	return true;
}

bool CDriverVulkan::submitUploadBatch()
{
	if (!_UploadRecording)
		return false;
	_UploadRecording = false;
	if (vkEndCommandBuffer(_UploadCommandBuffers[_FrameIndex]) != VK_SUCCESS)
	{
		_UploadEndFailed = true;
		nlwarning("Vulkan: vkEndCommandBuffer(upload) failed");
		return false;
	}
	return _UploadCopyCount > 0;
}

bool CDriverVulkan::recordTextureCopy(const STextureCopy &copy)
{
	if (copy.Image == VK_NULL_HANDLE)
		return false;
	if (!_UploadRecording)
	{
		// No frame is being recorded, so the upload command buffer still belongs
		// to a submission that may be executing; keep the copy for beginFrame().
		_PendingTextureCopies.push_back(copy);
		return true;
	}

	VkCommandBuffer cmd = _UploadCommandBuffers[_FrameIndex];
	VkImageMemoryBarrier barrier;
	memset(&barrier, 0, sizeof(barrier));
	barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	barrier.oldLayout = copy.OldLayout;
	barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
	barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.image = copy.Image;
	barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	barrier.subresourceRange.baseMipLevel = copy.BaseLevel;
	barrier.subresourceRange.levelCount = copy.LevelCount;
	barrier.subresourceRange.baseArrayLayer = copy.BaseLayer;
	barrier.subresourceRange.layerCount = copy.LayerCount;
	barrier.srcAccessMask = copy.OldLayout == VK_IMAGE_LAYOUT_UNDEFINED ? 0
		: (VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT);
	barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
	// The source scope covers the previous frame's sampling of this image (and a
	// previous frame's copy of it): its commands were submitted to this queue
	// earlier, and submission order plus this barrier is what orders them, with
	// no CPU wait. Vertex, fragment and transfer are the stages that can touch a
	// texture; ALL_COMMANDS is not needed and would flush more caches than the
	// copy depends on.
	vkCmdPipelineBarrier(cmd,
		copy.OldLayout == VK_IMAGE_LAYOUT_UNDEFINED ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT
			: VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
		VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1, &barrier);

	if (copy.RegionCount)
	{
		vkCmdCopyBufferToImage(cmd, copy.Staging, copy.Image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
			copy.RegionCount, copy.Regions);
	}

	// Back to the layout every sampled descriptor declares. The frame's draws
	// read the image after this copy, in a later command buffer of the same
	// submission.
	barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
	barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
	barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
	vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
		VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT,
		0, 0, NULL, 0, NULL, 1, &barrier);
	++_StatsTextureCopies;
	_StatsUploadBytes += (uint64)copy.StagingBytes;
	++_UploadCopyCount;
	return true;
}

// ---------------------------------------------------------------------------
// Cube maps
// ---------------------------------------------------------------------------

/// Copy one face of a CTextureCube to tightly packed RGBA8, applying the same
/// face orientation fixes as the GL3 driver's cube upload: Vulkan and GL agree
/// on the cube layout, so the flips that adapt NeL's face bitmaps are the same.
static bool copyCubeFaceRGBA(ITexture &face, bool flipH, bool flipV, uint8 *dst, uint32 width, uint32 height)
{
	if (face.getWidth() < width || face.getHeight() < height)
		return false;
	if (!prepareTexturePixels(face))
		return false;
	const uint8 *src = (const uint8 *)face.getPixels(0).getPtr();
	if (!src)
		return false;
	const uint32 srcWidth = face.getWidth();
	for (uint32 y = 0; y < height; ++y)
	{
		const uint32 sy = flipV ? (height - 1 - y) : y;
		const uint8 *row = src + (size_t)sy * srcWidth * 4;
		uint8 *out = dst + (size_t)y * width * 4;
		for (uint32 x = 0; x < width; ++x)
		{
			const uint32 sx = flipH ? (width - 1 - x) : x;
			memcpy(out + (size_t)x * 4, row + (size_t)sx * 4, 4);
		}
	}
	return true;
}

bool CDriverVulkan::uploadTextureCubeVulkan(ITexture &tex, CTextureVulkan &out)
{
	CTextureCube *cube = dynamic_cast<CTextureCube *>(&tex);
	if (!cube)
		return false;

	ITexture *firstFace = NULL;
	for (uint i = 0; i < 6; ++i)
	{
		firstFace = cube->getTexture((CTextureCube::TFace)i);
		if (firstFace)
			break;
	}
	if (!firstFace)
		return false;
	const uint32 width = firstFace->getWidth();
	const uint32 height = firstFace->getHeight();
	if (width == 0 || height == 0)
		return false;

	// Vulkan requires square cube faces. GL keeps the same rule: its
	// glTexImage2D on a non-square cube face fails with GL_INVALID_VALUE, so
	// the cube texture stays incomplete (stages are still activated) and
	// samples as opaque black (0,0,0,1). A few authored event/object
	// specular cube maps (ge_partylamp_*, xmas_ginger*) have non-square
	// faces; give them a 1x1 opaque black 2D image so the sampler2D path
	// returns the same black instead of sampling face 0 with reflection-vector
	// coordinates.
	if (width != height)
	{
		nldebug("Vulkan: cube texture with non-square faces %ux%u cannot be a cube image; sampling opaque black like GL3",
			width, height);
		const VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
			VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
		if (!createTextureImage(1, 1, 1, usage, NL_VK_TEXTURE_FORMAT, out, 1, false))
			return false;

		STextureStaging staging;
		if (!allocTextureStaging(4, staging))
			return false;
		uint8 *pixel = (uint8 *)staging.Mapped;
		pixel[0] = 0; pixel[1] = 0; pixel[2] = 0; pixel[3] = 255;

		STextureCopy copy;
		memset(&copy, 0, sizeof(copy));
		copy.Image = out.Image;
		copy.OldLayout = out.Layout;
		copy.BaseLevel = 0;
		copy.LevelCount = 1;
		copy.BaseLayer = 0;
		copy.LayerCount = 1;
		copy.Staging = staging.Buffer;
		copy.StagingBytes = 4;
		VkBufferImageCopy &region = copy.Regions[0];
		memset(&region, 0, sizeof(region));
		region.bufferOffset = staging.Offset;
		region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		region.imageSubresource.mipLevel = 0;
		region.imageSubresource.layerCount = 1;
		region.imageExtent.width = 1;
		region.imageExtent.height = 1;
		region.imageExtent.depth = 1;
		copy.RegionCount = 1;
		const bool recorded = recordTextureCopy(copy);
		if (staging.Dedicated != VK_NULL_HANDLE)
			deferDestroyBuffer(staging.Buffer, staging.Dedicated);
		if (!recorded)
			return false;

		out.SourceFormat = CBitmap::RGBA;
		out.HasAlpha = true;
		out.Compressed = false;
		out.CompressFromRGBA = false;
		out.Layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
		out.Uploaded = true;
		return true;
	}

	// Reflection cube maps are sampled at the top mip only; keeping one mip
	// also keeps the upload self-contained per face.
	const VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
		VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
	if (!createTextureImage(width, height, 1, usage, NL_VK_TEXTURE_FORMAT, out, 6, true))
		return false;

	const VkDeviceSize faceBytes = (VkDeviceSize)width * height * 4;
	STextureStaging staging;
	if (!allocTextureStaging(faceBytes * 6, staging))
		return false;

	STextureCopy copy;
	copy.Image = out.Image;
	copy.OldLayout = out.Layout;
	copy.BaseLevel = 0;
	copy.LevelCount = 1;
	copy.BaseLayer = 0;
	copy.LayerCount = 6;
	copy.Staging = staging.Buffer;
	copy.StagingBytes = faceBytes * 6;

	uint8 *dst = (uint8 *)staging.Mapped;
	for (uint i = 0; i < 6; ++i)
	{
		const bool flipH = i == CTextureCube::positive_x || i == CTextureCube::negative_x ||
			i == CTextureCube::positive_y || i == CTextureCube::negative_y;
		const bool flipV = i == CTextureCube::positive_z || i == CTextureCube::negative_z;
		ITexture *face = cube->getTexture((CTextureCube::TFace)i);
		const uint32 layer = s_nelCubeFaceLayer[i];
		if (face)
			copyCubeFaceRGBA(*face, flipH, flipV, dst + faceBytes * layer, width, height);
		else
			memset(dst + faceBytes * layer, 0, (size_t)faceBytes);

		VkBufferImageCopy &region = copy.Regions[copy.RegionCount];
		memset(&region, 0, sizeof(region));
		region.bufferOffset = staging.Offset + faceBytes * layer;
		region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		region.imageSubresource.mipLevel = 0;
		region.imageSubresource.baseArrayLayer = layer;
		region.imageSubresource.layerCount = 1;
		region.imageExtent.width = width;
		region.imageExtent.height = height;
		region.imageExtent.depth = 1;
		++copy.RegionCount;
	}

	const bool recorded = recordTextureCopy(copy);
	if (staging.Dedicated != VK_NULL_HANDLE)
		deferDestroyBuffer(staging.Buffer, staging.Dedicated);
	if (!recorded)
		return false;

	out.SourceFormat = firstFace->getPixelFormat();
	out.Layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	out.Uploaded = true;
	return true;
}

// ---------------------------------------------------------------------------
// Upload
// ---------------------------------------------------------------------------

bool CDriverVulkan::uploadTexturePixels(ITexture &tex, CTextureVulkan &out)
{
	if (out.Image == VK_NULL_HANDLE)
		return false;

	const uint32 mipCount = out.MipLevels ? out.MipLevels : 1;
	if (mipCount > MaxTextureCopyRegions)
		nlwarning("Vulkan: uploading %u mips of a %ux%u image exceeds the %u-region batch",
			mipCount, out.Width, out.Height, MaxTextureCopyRegions);

	// Compressed textures are copied straight from the CBitmap: its mip chain
	// is already DXT data, so nothing is converted or generated on the CPU.
	// ForceDXTC textures are compressed from their RGBA mips in the loop below.
	if (!out.Compressed && !prepareTexturePixels(tex))
		return false;

	// Build the staging data and the copy regions for all mip levels.
	VkDeviceSize totalSize = 0;
	for (uint i = 0; i < mipCount; ++i)
	{
		if (out.CompressFromRGBA)
		{
			const VkDeviceSize need = (VkDeviceSize)tex.getWidth(i) * tex.getHeight(i) * 4;
			if (tex.getPixels(i).size() < need)
			{
				nlwarning("Vulkan: RGBA texture %ux%u mip %u does not hold its %u bytes (has %u) for ForceDXTC",
					tex.getWidth(), tex.getHeight(), i, (uint)need, (uint)tex.getPixels(i).size());
				return false;
			}
			totalSize += bc3DataSize(tex.getWidth(i), tex.getHeight(i));
		}
		else if (out.Compressed)
		{
			VkExtent3D levelExtent;
			VkDeviceSize levelBytes = 0;
			if (!textureLevelLayout(out.Format, tex.getWidth(i), tex.getHeight(i), levelExtent, levelBytes) ||
				tex.getPixels(i).size() < levelBytes)
			{
				nlwarning("Vulkan: compressed texture %ux%u mip %u does not hold its %u bytes (has %u) for format %d",
					tex.getWidth(), tex.getHeight(), i, (uint)levelBytes, (uint)tex.getPixels(i).size(), (int)out.Format);
				return false;
			}
			totalSize += levelBytes;
		}
		else
			totalSize += (VkDeviceSize)tex.getWidth(i) * tex.getHeight(i) * 4;
	}
	if (totalSize == 0)
		return false;

	STextureStaging staging;
	if (!allocTextureStaging(totalSize, staging))
		return false;

	STextureCopy copy;
	copy.Image = out.Image;
	copy.OldLayout = out.Layout;
	copy.BaseLevel = 0;
	copy.LevelCount = mipCount;
	copy.Staging = staging.Buffer;
	copy.StagingBytes = totalSize;
	VkDeviceSize offset = 0;
	for (uint i = 0; i < mipCount && copy.RegionCount < MaxTextureCopyRegions; ++i)
	{
		uint w = tex.getWidth(i);
		uint h = tex.getHeight(i);
		VkDeviceSize size;
		if (out.CompressFromRGBA)
		{
			size = bc3DataSize(w, h);
			compressRGBAtoBC3((const uint8 *)tex.getPixels(i).getPtr(), w, h, (uint8 *)staging.Mapped + offset);
		}
		else if (out.Compressed)
		{
			VkExtent3D levelExtent;
			if (!textureLevelLayout(out.Format, w, h, levelExtent, size))
				return false;
			memcpy((uint8 *)staging.Mapped + offset, tex.getPixels(i).getPtr(), (size_t)size);
		}
		else
		{
			size = (VkDeviceSize)w * h * 4;
			copyTextureRect(tex, i, CRect(0, 0, w, h), (uint8 *)staging.Mapped + offset);
		}
		VkBufferImageCopy &region = copy.Regions[copy.RegionCount];
		memset(&region, 0, sizeof(region));
		region.bufferOffset = staging.Offset + offset;
		region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		region.imageSubresource.mipLevel = i;
		region.imageSubresource.layerCount = 1;
		region.imageExtent.width = w;
		region.imageExtent.height = h;
		region.imageExtent.depth = 1;
		offset += size;
		++copy.RegionCount;
	}

	const bool recorded = recordTextureCopy(copy);
	// A dedicated staging buffer is read by the copy command of this frame.
	if (staging.Dedicated != VK_NULL_HANDLE)
		deferDestroyBuffer(staging.Buffer, staging.Dedicated);
	if (!recorded)
		return false;

	out.Layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	out.Uploaded = true;
	return true;
}

bool CDriverVulkan::uploadTextureRegion(ITexture &tex, CTextureVulkan &out, const NLMISC::CRect &rect, uint mipLevel)
{
	if (out.Image == VK_NULL_HANDLE || tex.getWidth(mipLevel) == 0 || tex.getHeight(mipLevel) == 0)
		return false;

	// A ForceDXTC texture is RGBA on the CPU and BC3 on the GPU: a rectangle
	// would have to be recompressed in place, so just re-upload every mip.
	if (out.CompressFromRGBA)
		return uploadTexturePixels(tex, out);

	STextureCopy copy;
	copy.Image = out.Image;
	copy.OldLayout = out.Layout;
	copy.BaseLevel = mipLevel;
	copy.LevelCount = 1;

	if (out.Compressed)
	{
		// Compressed textures are updated in whole 4x4 blocks. This is the path
		// CAsyncTextureManager uses to stream a DDS texture in a few block rows at
		// a time, so it must not decompress anything.
		const uint32 blockBytes = compressedBlockBytes(out.Format);
		if (blockBytes == 0 || mipLevel >= tex.getMipMapCount() || mipLevel >= out.MipLevels)
			return false;
		const uint32 mipWidth = tex.getWidth(mipLevel);
		const uint32 mipHeight = tex.getHeight(mipLevel);
		const uint32 blocksX = (mipWidth + 3) / 4;
		const uint32 blocksY = (mipHeight + 3) / 4;
		// The engine streams full-width rows in multiples of 4 lines, but clamp
		// an arbitrary rect to the mip first, then round outward to whole 4x4
		// blocks (the same rect clipping as the uncompressed path above).
		const sint x0 = std::max(0, rect.X);
		const sint y0 = std::max(0, rect.Y);
		const sint x1 = std::min<sint>(mipWidth, rect.X + rect.Width);
		const sint y1 = std::min<sint>(mipHeight, rect.Y + rect.Height);
		if (x1 <= x0 || y1 <= y0)
			return true;
		const sint bx0 = x0 / 4;
		const sint by0 = y0 / 4;
		const sint bx1 = std::min<sint>(blocksX, (x1 + 3) / 4);
		const sint by1 = std::min<sint>(blocksY, (y1 + 3) / 4);
		if (bx1 <= bx0 || by1 <= by0)
			return true;
		const VkDeviceSize levelBytes = (VkDeviceSize)blocksX * blocksY * blockBytes;
		if (tex.getPixels(mipLevel).size() < levelBytes)
		{
			nlwarning("Vulkan: compressed texture %ux%u mip %u does not hold its %u bytes (has %u) for format %d",
				tex.getWidth(), tex.getHeight(), mipLevel, (uint)levelBytes,
				(uint)tex.getPixels(mipLevel).size(), (int)out.Format);
			return false;
		}
		const uint32 rowBytes = (uint32)(bx1 - bx0) * blockBytes;
		const uint32 srcRowStride = blocksX * blockBytes;
		const uint8 *src = (const uint8 *)tex.getPixels(mipLevel).getPtr();
		if (!src)
			return false;

		STextureStaging staging;
		if (!allocTextureStaging((VkDeviceSize)rowBytes * (by1 - by0), staging))
			return false;
		for (sint by = by0; by < by1; ++by)
			memcpy((uint8 *)staging.Mapped + (by - by0) * rowBytes,
				src + by * srcRowStride + bx0 * blockBytes, rowBytes);

		VkBufferImageCopy &region = copy.Regions[0];
		memset(&region, 0, sizeof(region));
		region.bufferOffset = staging.Offset;
		region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		region.imageSubresource.mipLevel = mipLevel;
		region.imageSubresource.layerCount = 1;
		region.imageOffset.x = bx0 * 4;
		region.imageOffset.y = by0 * 4;
		// Never run past the mip's partial edge block (imageOffset is already
		// included in the extent bound).
		region.imageExtent.width = std::min((uint32)(bx1 - bx0) * 4, mipWidth - (uint32)bx0 * 4);
		region.imageExtent.height = std::min((uint32)(by1 - by0) * 4, mipHeight - (uint32)by0 * 4);
		region.imageExtent.depth = 1;
		copy.Staging = staging.Buffer;
		copy.StagingBytes = (VkDeviceSize)rowBytes * (by1 - by0);
		copy.RegionCount = 1;

		const bool recorded = recordTextureCopy(copy);
		if (staging.Dedicated != VK_NULL_HANDLE)
			deferDestroyBuffer(staging.Buffer, staging.Dedicated);
		if (!recorded)
			return false;
		out.Layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
		out.Uploaded = true;
		return true;
	}

	CRect clipped = rect;
	if (!clampTextureRect(clipped, tex.getWidth(mipLevel), tex.getHeight(mipLevel)))
		return true; // fully outside the mip: nothing to update

	// See the note in prepareTexturePixels(): keep Alpha/Luminance textures as
	// they are, so CTextureFont can keep drawing into its atlas.
	if (!prepareTexturePixels(tex))
		return false;

	STextureStaging staging;
	if (!allocTextureStaging((VkDeviceSize)clipped.Width * clipped.Height * 4, staging))
		return false;
	copyTextureRect(tex, mipLevel, clipped, (uint8 *)staging.Mapped);

	// Unlike a full upload this must preserve the rest of the image, so the old
	// layout is the one the image is actually in (UNDEFINED on first touch).
	VkBufferImageCopy &region = copy.Regions[0];
	memset(&region, 0, sizeof(region));
	region.bufferOffset = staging.Offset;
	region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	region.imageSubresource.mipLevel = mipLevel;
	region.imageSubresource.layerCount = 1;
	region.imageOffset.x = clipped.X;
	region.imageOffset.y = clipped.Y;
	region.imageExtent.width = clipped.Width;
	region.imageExtent.height = clipped.Height;
	region.imageExtent.depth = 1;
	copy.Staging = staging.Buffer;
	copy.StagingBytes = (VkDeviceSize)clipped.Width * clipped.Height * 4;
	copy.RegionCount = 1;

	const bool recorded = recordTextureCopy(copy);
	if (staging.Dedicated != VK_NULL_HANDLE)
		deferDestroyBuffer(staging.Buffer, staging.Dedicated);
	if (!recorded)
		return false;
	out.Layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	out.Uploaded = true;
	return true;
}

bool CDriverVulkan::uploadTextureRegions(ITexture &tex, CTextureVulkan &out, const std::list<NLMISC::CRect> &rects, uint mipLevel)
{
	if (rects.empty())
		return true;
	// Keep the common one-rect update (font glyph, single touch) on the
	// allocation-free path.
	if (rects.size() == 1)
		return uploadTextureRegion(tex, out, *rects.begin(), mipLevel);
	if (out.Image == VK_NULL_HANDLE || tex.getWidth(mipLevel) == 0 || tex.getHeight(mipLevel) == 0)
		return false;

	// A ForceDXTC texture is RGBA on the CPU and BC3 on the GPU: a rectangle
	// would have to be recompressed in place, so just re-upload every mip once.
	if (out.CompressFromRGBA)
		return uploadTexturePixels(tex, out);

	// Compressed textures use block-granular clipping in uploadTextureRegion();
	// keep the single-region path for them.
	if (out.Compressed)
	{
		for (list<CRect>::const_iterator r = rects.begin(); r != rects.end(); ++r)
		{
			if (!uploadTextureRegion(tex, out, *r, mipLevel))
				return false;
		}
		return true;
	}

	// Clip, drop exact duplicates and split into batches of disjoint rects.
	// Rect order is kept deterministic. A rect overlapping one already in the
	// current batch starts a new batch so no single copy command has overlapping
	// regions; copies of the same bitmap are idempotent, so overlapping rects
	// in separate commands still write the same pixels in any order.
	const uint width = tex.getWidth(mipLevel);
	const uint height = tex.getHeight(mipLevel);
	std::vector<CRect> seen;
	std::vector< std::vector<CRect> > batches;
	for (list<CRect>::const_iterator it = rects.begin(); it != rects.end(); ++it)
	{
		CRect clipped = *it;
		if (!clampTextureRect(clipped, width, height))
			continue;

		bool duplicate = false;
		for (size_t i = 0; i < seen.size(); ++i)
		{
			if (seen[i].X == clipped.X && seen[i].Y == clipped.Y &&
				seen[i].Width == clipped.Width && seen[i].Height == clipped.Height)
			{
				duplicate = true;
				break;
			}
		}
		if (duplicate)
			continue;
		seen.push_back(clipped);

		bool newBatch = batches.empty() || batches.back().size() >= MaxTextureCopyRegions;
		if (!newBatch)
		{
			const std::vector<CRect> &current = batches.back();
			for (size_t i = 0; i < current.size(); ++i)
			{
				if (overlapTextureRects(current[i], clipped))
				{
					newBatch = true;
					break;
				}
			}
		}
		if (newBatch)
			batches.push_back(std::vector<CRect>());
		batches.back().push_back(clipped);
	}

	if (batches.empty())
		return true;

	// See the note in prepareTexturePixels(): keep Alpha/Luminance textures as
	// they are, so CTextureFont can keep drawing into its atlas.
	if (!prepareTexturePixels(tex))
		return false;

	// Match allocTextureStaging()'s alignment: every region's bufferOffset has
	// to be a multiple of its texel block size (at most 16 bytes).
	const VkDeviceSize alignment = 16;
	VkImageLayout currentLayout = out.Layout;
	for (size_t b = 0; b < batches.size(); ++b)
	{
		const std::vector<CRect> &batch = batches[b];
		std::vector<VkDeviceSize> offsets(batch.size());
		VkDeviceSize totalSize = 0;
		VkDeviceSize stagedBytes = 0;
		for (size_t i = 0; i < batch.size(); ++i)
		{
			totalSize = (totalSize + alignment - 1) & ~(alignment - 1);
			offsets[i] = totalSize;
			const VkDeviceSize bytes = (VkDeviceSize)batch[i].Width * batch[i].Height * 4;
			totalSize += bytes;
			stagedBytes += bytes;
		}
		if (totalSize == 0)
			continue;

		STextureStaging staging;
		if (!allocTextureStaging(totalSize, staging))
			return false;

		STextureCopy copy;
		copy.Image = out.Image;
		copy.OldLayout = currentLayout;
		copy.BaseLevel = mipLevel;
		copy.LevelCount = 1;
		copy.Staging = staging.Buffer;
		copy.StagingBytes = stagedBytes;

		for (size_t i = 0; i < batch.size(); ++i)
		{
			const CRect &r = batch[i];
			copyTextureRect(tex, mipLevel, r, (uint8 *)staging.Mapped + offsets[i]);

			VkBufferImageCopy &region = copy.Regions[copy.RegionCount];
			memset(&region, 0, sizeof(region));
			region.bufferOffset = staging.Offset + offsets[i];
			region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
			region.imageSubresource.mipLevel = mipLevel;
			region.imageSubresource.layerCount = 1;
			region.imageOffset.x = r.X;
			region.imageOffset.y = r.Y;
			region.imageExtent.width = r.Width;
			region.imageExtent.height = r.Height;
			region.imageExtent.depth = 1;
			++copy.RegionCount;
		}

		const bool recorded = recordTextureCopy(copy);
		if (staging.Dedicated != VK_NULL_HANDLE)
			deferDestroyBuffer(staging.Buffer, staging.Dedicated);
		if (!recorded)
			return false;
		currentLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
		out.Layout = currentLayout;
		out.Uploaded = true;
	}
	return true;
}

// ---------------------------------------------------------------------------
// Driver texture infos
// ---------------------------------------------------------------------------

/// True when two images were created with identical properties. Only the
/// VkImage creation shape is compared: the pooled image keeps its original
/// VkImageView, so cached descriptors referring to it stay valid.
static bool sameVersionImageCreateProps(const CTextureVulkan &a, const CTextureVulkan &b)
{
	return a.Width == b.Width && a.Height == b.Height &&
		a.MipLevels == b.MipLevels && a.Layers == b.Layers &&
		a.Cube == b.Cube && a.Usage == b.Usage && a.Format == b.Format;
}

bool CDriverVulkan::isVersionImagePoolable(const CTextureVulkan &tex) const
{
	if (tex.Image == VK_NULL_HANDLE || tex.Memory == VK_NULL_HANDLE || tex.View == VK_NULL_HANDLE)
		return false;
	if (tex.Width == 0 || tex.Height == 0 || tex.MipLevels == 0)
		return false;
	// Plain 2D upload images only: no cube/array layers, framebuffer or face
	// views, and no colour-attachment usage.
	if (tex.Cube || tex.Layers != 1)
		return false;
	if (tex.Framebuffer != VK_NULL_HANDLE || tex.DepthTarget >= 0)
		return false;
	if (tex.DepthImage != VK_NULL_HANDLE || tex.DepthMemory != VK_NULL_HANDLE || tex.DepthView != VK_NULL_HANDLE)
		return false;
	for (uint i = 0; i < 6; ++i)
		if (tex.FaceViews[i] != VK_NULL_HANDLE || tex.FaceFramebuffers[i] != VK_NULL_HANDLE)
			return false;
	const VkImageUsageFlags need = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
		VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
	if ((tex.Usage & need) != need)
		return false;
	if (tex.Usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)
		return false;
	return true;
}

bool CDriverVulkan::canGpuCopyTextureVersion(const ITexture &tex, const CTextureVulkan &old) const
{
	if (!_FrameOpen || !_UploadRecording)
		return false;
	if (!isVersionImagePoolable(old))
		return false;
	// The copy path assumes a fully uploaded image currently in the sampled
	// layout (the restore barrier below returns it there for the frame's
	// earlier draws); anything else takes the full-upload fallback.
	if (!old.Uploaded || old.Layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
		return false;
	// Only uncompressed RGBA8 with one mip and one layer is copied directly;
	// compressed/mipmapped data, cubes and render targets take the full upload.
	if (old.Compressed || old.CompressFromRGBA)
		return false;
	if (old.Format != NL_VK_TEXTURE_FORMAT)
		return false;
	if (old.MipLevels != 1 || old.Layers != 1 || old.Cube)
		return false;
	// createTextureImage() always creates single-sample images; the check here
	// is only for the usage bit pair vkCmdCopyImage needs.
	if ((old.Usage & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) == 0 ||
		(old.Usage & VK_IMAGE_USAGE_TRANSFER_DST_BIT) == 0)
		return false;
	if (tex.getRenderTarget() || tex.isTextureCube())
		return false;
	return true;
}

bool CDriverVulkan::acquireVersionImage(const CTextureVulkan &like, CTextureVulkan &out)
{
	for (size_t i = 0; i < _VersionImagePool.size(); ++i)
	{
		if (!sameVersionImageCreateProps(_VersionImagePool[i], like))
			continue;
		out = _VersionImagePool[i];
		_VersionImagePool[i] = _VersionImagePool.back();
		_VersionImagePool.pop_back();
		_VersionImagePoolMemory = _VersionImagePoolMemory >= (uint64)out.MemorySize
			? _VersionImagePoolMemory - (uint64)out.MemorySize : 0;
		if (_StatsEnabled)
			++_StatsVersionPoolHits;
		return true;
	}
	if (!createTextureImage(like.Width, like.Height, like.MipLevels, like.Usage, like.Format,
		out, like.Layers, like.Cube))
	{
		// createTextureImage() can leave a partially created image behind.
		freeTextureObjects(out);
		return false;
	}
	if (_StatsEnabled)
		++_StatsVersionImageAllocs;
	return true;
}

void CDriverVulkan::releaseUnusedVersionImage(CTextureVulkan &tex)
{
	if (tex.Image == VK_NULL_HANDLE && tex.Memory == VK_NULL_HANDLE && tex.View == VK_NULL_HANDLE)
	{
		tex = CTextureVulkan();
		return;
	}
	// The image was just acquired (pool memory already subtracted) or freshly
	// created, so it is not counted in _VersionImagePoolMemory yet.
	_VersionImagePoolMemory += (uint64)tex.MemorySize;
	if (!isVersionImagePoolable(tex) || _VersionImagePool.size() >= MaxVersionImagePoolSize)
	{
		_VersionImagePoolMemory = _VersionImagePoolMemory >= (uint64)tex.MemorySize
			? _VersionImagePoolMemory - (uint64)tex.MemorySize : 0;
		freeTextureObjects(tex);
		if (_StatsEnabled)
			++_StatsVersionImagesDestroyed;
		return;
	}
	_VersionImagePool.push_back(tex);
	tex = CTextureVulkan();
}

void CDriverVulkan::retireVersionImage(CTextureVulkan &tex)
{
	if (tex.Image == VK_NULL_HANDLE && tex.Memory == VK_NULL_HANDLE && tex.View == VK_NULL_HANDLE)
	{
		tex = CTextureVulkan();
		return;
	}
	if (!isVersionImagePoolable(tex))
	{
		// Render targets, cubes and other non-upload images keep the existing
		// deferred destroy path.
		destroyTexture(tex);
		return;
	}
	// The image leaves a texture's info (and its TextureMemory accounting) and
	// is counted as pooled while it waits in the pending list.
	_VersionImagePoolMemory += (uint64)tex.MemorySize;
	_PendingVersionImagePool.push_back(std::make_pair(_SwapBufferCounter, tex));
	tex = CTextureVulkan();
	if (_StatsEnabled)
		++_StatsVersionImagesRetired;
}

void CDriverVulkan::drainPendingVersionImages(bool allSafe)
{
	for (size_t i = 0; i < _PendingVersionImagePool.size(); )
	{
		if (!allSafe && _PendingVersionImagePool[i].first + 3 > _SwapBufferCounter)
		{
			++i;
			continue;
		}
		CTextureVulkan tex = _PendingVersionImagePool[i].second;
		_PendingVersionImagePool[i] = _PendingVersionImagePool.back();
		_PendingVersionImagePool.pop_back();
		if (!isVersionImagePoolable(tex) || _VersionImagePool.size() >= MaxVersionImagePoolSize)
		{
			_VersionImagePoolMemory = _VersionImagePoolMemory >= (uint64)tex.MemorySize
				? _VersionImagePoolMemory - (uint64)tex.MemorySize : 0;
			freeTextureObjects(tex);
			if (_StatsEnabled)
				++_StatsVersionImagesDestroyed;
		}
		else
		{
			// Already counted in _VersionImagePoolMemory.
			_VersionImagePool.push_back(tex);
		}
	}
}

void CDriverVulkan::destroyVersionImagePool()
{
	for (size_t i = 0; i < _VersionImagePool.size(); ++i)
	{
		CTextureVulkan tex = _VersionImagePool[i];
		if (_StatsEnabled)
			++_StatsVersionImagesDestroyed;
		freeTextureObjects(tex);
	}
	_VersionImagePool.clear();
	for (size_t i = 0; i < _PendingVersionImagePool.size(); ++i)
	{
		CTextureVulkan tex = _PendingVersionImagePool[i].second;
		if (_StatsEnabled)
			++_StatsVersionImagesDestroyed;
		freeTextureObjects(tex);
	}
	_PendingVersionImagePool.clear();
	_VersionImagePoolMemory = 0;
}

bool CDriverVulkan::recordTextureImageCopy(CTextureVulkan &old, CTextureVulkan &created)
{
	if (!_UploadRecording || old.Image == VK_NULL_HANDLE || created.Image == VK_NULL_HANDLE ||
		old.Image == created.Image)
		return false;
	if (old.Layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
		return false;
	// Defensive checks: the copy path is only valid for a same-size,
	// single-mip/layer, uncompressed RGBA upload pair with transfer usages.
	if (old.Width == 0 || old.Height == 0 || old.Width != created.Width || old.Height != created.Height)
		return false;
	if (old.MipLevels != 1 || created.MipLevels != 1 || old.Layers != 1 || created.Layers != 1 ||
		old.Cube || created.Cube)
		return false;
	if (old.Compressed || created.Compressed || old.CompressFromRGBA || created.CompressFromRGBA)
		return false;
	if (old.Format != NL_VK_TEXTURE_FORMAT || created.Format != old.Format)
		return false;
	if ((old.Usage & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) == 0 ||
		(created.Usage & VK_IMAGE_USAGE_TRANSFER_DST_BIT) == 0)
		return false;

	VkCommandBuffer cmd = _UploadCommandBuffers[_FrameIndex];
	VkImageMemoryBarrier barriers[2];
	memset(barriers, 0, sizeof(barriers));

	// Old active version: declared layout -> TRANSFER_SRC. The source scope
	// matches recordTextureCopy() so prior frame sampling and any upload write
	// recorded earlier in this frame's upload batch are covered.
	barriers[0].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	barriers[0].oldLayout = old.Layout;
	barriers[0].newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
	barriers[0].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barriers[0].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barriers[0].image = old.Image;
	barriers[0].subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	barriers[0].subresourceRange.levelCount = 1;
	barriers[0].subresourceRange.layerCount = 1;
	barriers[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
	barriers[0].dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;

	// New version image: fresh/previous layout -> TRANSFER_DST. A pooled image
	// may be SHADER_READ_ONLY, a new one UNDEFINED; the full-image copy below
	// overwrites every texel, so stale contents are never visible.
	barriers[1].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	barriers[1].oldLayout = created.Layout;
	barriers[1].newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
	barriers[1].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barriers[1].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barriers[1].image = created.Image;
	barriers[1].subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	barriers[1].subresourceRange.levelCount = 1;
	barriers[1].subresourceRange.layerCount = 1;
	barriers[1].srcAccessMask = created.Layout == VK_IMAGE_LAYOUT_UNDEFINED ? 0
		: (VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT);
	barriers[1].dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;

	vkCmdPipelineBarrier(cmd,
		VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
			VK_PIPELINE_STAGE_TRANSFER_BIT,
		VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 2, barriers);

	VkImageCopy region;
	memset(&region, 0, sizeof(region));
	region.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	region.srcSubresource.mipLevel = 0;
	region.srcSubresource.baseArrayLayer = 0;
	region.srcSubresource.layerCount = 1;
	region.dstSubresource = region.srcSubresource;
	region.extent.width = old.Width;
	region.extent.height = old.Height;
	region.extent.depth = 1;
	vkCmdCopyImage(cmd, old.Image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
		created.Image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

	// Old image back to the layout the earlier draws of this frame sample it
	// in (this upload command buffer executes before the frame command buffer);
	// new image ready for this version's draws and any dirty-rect overlay.
	memset(barriers, 0, sizeof(barriers));
	barriers[0].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	barriers[0].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
	barriers[0].newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	barriers[0].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barriers[0].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barriers[0].image = old.Image;
	barriers[0].subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	barriers[0].subresourceRange.levelCount = 1;
	barriers[0].subresourceRange.layerCount = 1;
	barriers[0].srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
	barriers[0].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

	barriers[1].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	barriers[1].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
	barriers[1].newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	barriers[1].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barriers[1].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barriers[1].image = created.Image;
	barriers[1].subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	barriers[1].subresourceRange.levelCount = 1;
	barriers[1].subresourceRange.layerCount = 1;
	barriers[1].srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
	barriers[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
	vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
		VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT,
		0, 0, NULL, 0, NULL, 2, barriers);

	old.Layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	created.Layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	// The upload batch must be submitted even when this copy is the only
	// command in it (empty dirty-rect list). _StatsTextureCopies keeps its
	// meaning (recordTextureCopy() commands); the image copy has its own stat.
	++_UploadCopyCount;
	if (_StatsEnabled)
		++_StatsVersionGpuCopies;
	return true;
}

void CDriverVulkan::setTextureImage(CTextureDrvInfosVulkan &info, CTextureVulkan &created, bool recycleOld)
{
	if (_AllocatedTextureMemory >= info.TextureMemory)
		_AllocatedTextureMemory -= info.TextureMemory;
	else
		_AllocatedTextureMemory = 0;
	if (recycleOld)
		retireVersionImage(info.Texture);
	else
		destroyTexture(info.Texture);
	info.Texture = created;
	info.TextureMemory = (uint32)created.MemorySize;
	_AllocatedTextureMemory += info.TextureMemory;
	created = CTextureVulkan();
}

bool CDriverVulkan::setInFrameTextureVersion(ITexture &tex, CTextureDrvInfosVulkan &info, bool &bAllUploaded)
{
	bAllUploaded = false;
	const bool allInvalidated = tex.isAllInvalidated();
	const bool gpuCopy = !allInvalidated && canGpuCopyTextureVersion(tex, info.Texture);
	// A whole-texture invalidation needs no copy from the old image, but can
	// still build the new version directly in a recycled image of the same
	// shape. Outside a recording upload batch fall back like every other case.
	const bool recycle = (allInvalidated || gpuCopy) && _FrameOpen && _UploadRecording &&
		isVersionImagePoolable(info.Texture);

	bool installed = false;
	if (recycle)
	{
		CTextureVulkan created;
		if (acquireVersionImage(info.Texture, created))
		{
			created.HasAlpha = info.Texture.HasAlpha;
			created.Compressed = info.Texture.Compressed;
			created.CompressFromRGBA = info.Texture.CompressFromRGBA;
			created.SourceFormat = tex.getPixelFormat();
			created.Sampler = info.Texture.Sampler;
			created.SamplerState = info.Texture.SamplerState;
			created.Uploaded = false;

			if (allInvalidated)
			{
				// All pixels are regenerated: upload the full bitmap straight
				// into the new version, without copying the obsolete old image.
				if (uploadTexturePixels(tex, created))
				{
					created.Layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
					created.Uploaded = true;
					setTextureImage(info, created, true);
					installed = true;
					if (_StatsEnabled)
						++_StatsVersionFullUploads;
				}
				else
				{
					releaseUnusedVersionImage(created);
				}
			}
			else if (recordTextureImageCopy(info.Texture, created))
			{
				// Overlay only the dirty rects of this version. An empty list is
				// valid too: the GPU copy alone is the complete new version.
				if (tex._ListInvalidRect.empty() ||
					uploadTextureRegions(tex, created, tex._ListInvalidRect, 0))
				{
					created.Layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
					created.Uploaded = true;
					setTextureImage(info, created, true);
					installed = true;
				}
				else
				{
					// The copy command in this frame's upload batch already
					// references `created`, so it can only be reused after the
					// three-frame safety window; fall back to a full upload.
					retireVersionImage(created);
				}
			}
			else
			{
				releaseUnusedVersionImage(created);
			}
		}
	}

	if (!installed)
	{
		// Existing full CPU upload path: incompatible texture properties, old
		// layout UNDEFINED, acquisition failure or a failed copy/overlay.
		CTextureVulkan created;
		if (!uploadTextureVulkan(tex, created, true))
		{
			// No command references this half-built image: uploadTextureVulkan()
			// only fails before recording any copy. Free any partial objects now.
			freeTextureObjects(created);
			return false;
		}
		setTextureImage(info, created, true);
		if (_StatsEnabled)
			++_StatsVersionFullUploads;
	}

	info.LastUploadStagedFrame = _SwapBufferCounter;
	tex.clearTouched();
	bAllUploaded = true;
	return true;
}

CTextureDrvInfosVulkan *CDriverVulkan::getTextureDrvInfos(ITexture &tex, bool *created)
{
	if (created)
		*created = false;

	// Fast path: an untouched texture is already resolved to its driver infos.
	// Rebuilding the share name (a lower-case copy plus two allocations) and
	// searching the map for it is pure overhead in that case: setupTextureEx()
	// returns as soon as it sees the untouched flag. The share name is fixed
	// once a texture has been generated; anything that regenerates it sets the
	// touched flag, which sends the texture through the lookup below.
	if (!tex.touched() && tex.TextureDrvShare && tex.TextureDrvShare->DrvTexture)
	{
		if (_StatsEnabled)
			++_StatsTexInfoHits;
		if (created)
			*created = false;
		return static_cast<CTextureDrvInfosVulkan *>((ITextureDrvInfos *)tex.TextureDrvShare->DrvTexture);
	}
	if (_StatsEnabled)
		++_StatsTexInfoMisses;

	// First use by the engine: create the per-texture share object, and get it
	// registered so that IDriver::release() tears it down with the driver.
	if (!tex.TextureDrvShare)
	{
		ItTexDrvSharePtrList it = _TexDrvShares.insert(_TexDrvShares.end(), (NL3D::CTextureDrvShare *)NULL);
		*it = tex.TextureDrvShare = new CTextureDrvShare(this, it, &tex);
	}

	// Shared textures: one image per share name, whatever the number of
	// ITexture instances that point at it. This is what keeps the client from
	// uploading the same .dds once per mesh that uses it.
	if (tex.supportSharing())
	{
		string name;
		getTextureShareName(tex, name);

		// The destructor of a replaced infos removes its map entry and takes
		// _SyncTexDrvInfos, so the previous entry must die outside the lock.
		NLMISC::CSmartPtr<ITextureDrvInfos> maybeDeleted;
		CTextureDrvInfosVulkan *info = NULL;
		{
			CSynchronized<TTexDrvInfoPtrMap>::CAccessor access(&_SyncTexDrvInfos);
			TTexDrvInfoPtrMap &map = access.value();
			ItTexDrvInfoPtrMap it = map.find(name);
			const bool dbgHit = texDbgEnabled(name);
			if (dbgHit)
			{
				const CTextureDrvInfosVulkan *hitInfo = (it == map.end()) ? NULL
					: static_cast<const CTextureDrvInfosVulkan *>((const ITextureDrvInfos *)it->second);
				nlinfo("VulkanTexDbg: share lookup '%s' -> %s image=%p uploaded=%d", name.c_str(),
					(it == map.end()) ? "miss (create)" : "hit (reuse image)",
					hitInfo ? (void *)hitInfo->Texture.Image : (void *)0,
					hitInfo ? (int)hitInfo->Texture.Uploaded : -1);
			}
			if (it == map.end())
			{
				it = map.insert(make_pair(name, (ITextureDrvInfos *)NULL)).first;
				info = new CTextureDrvInfosVulkan(this, it, this);
				it->second = info;
				if (created)
					*created = true;
			}
			else
			{
				info = static_cast<CTextureDrvInfosVulkan *>((ITextureDrvInfos *)it->second);
			}
			maybeDeleted = tex.TextureDrvShare->DrvTexture;
			tex.TextureDrvShare->DrvTexture = info;
		}
		return info;
	}

	if (!tex.TextureDrvShare->DrvTexture)
	{
		// Unshared texture: the infos dies with the ITexture. Passing a NULL
		// driver keeps it out of the share-name map.
		tex.TextureDrvShare->DrvTexture = new CTextureDrvInfosVulkan(NULL, ItTexDrvInfoPtrMap(), this);
		if (created)
			*created = true;
	}
	return static_cast<CTextureDrvInfosVulkan *>((ITextureDrvInfos *)tex.TextureDrvShare->DrvTexture);
}

CTextureDrvInfosVulkan *CDriverVulkan::findTextureDrvInfos(const ITexture &tex) const
{
	if (!tex.TextureDrvShare || !tex.TextureDrvShare->DrvTexture)
		return NULL;
	return static_cast<CTextureDrvInfosVulkan *>((ITextureDrvInfos *)tex.TextureDrvShare->DrvTexture);
}

CTextureVulkan *CDriverVulkan::getTextureVulkan(ITexture &tex)
{
	CTextureDrvInfosVulkan *info = getTextureDrvInfos(tex);
	if (info->Texture.Image == VK_NULL_HANDLE)
	{
		CTextureVulkan created;
		if (!uploadTextureVulkan(tex, created, true))
		{
			// No copy command references a failed fresh upload: free any
			// partial image/memory/view now instead of retrying and leaking.
			freeTextureObjects(created);
			return NULL;
		}
		setTextureImage(*info, created);
	}
	// The sampler follows the ITexture state (wrap, filters, anisotropy),
	// whoever ends up sampling the image: a material stage, a render target
	// read back as a texture, or the blit helpers.
	updateTextureSampler(tex, info->Texture);
	return &info->Texture;
}

bool CDriverVulkan::isTextureExist(const ITexture &tex)
{
	const CTextureDrvInfosVulkan *info = findTextureDrvInfos(tex);
	return info != NULL && info->Texture.Image != VK_NULL_HANDLE;
}

bool CDriverVulkan::setupTexture(ITexture &tex)
{
	bool allUploaded = false;
	return setupTextureEx(tex, true, allUploaded, false);
}

bool CDriverVulkan::flushTextureUploads()
{
	if (!_Device || _ShuttingDown || _Lost)
		return false;

	// Bring every touched texture to the GPU, the way a bind would during a
	// draw (the window is minimized and no frame is being drawn).
	bool ok = true;
	for (ItTexDrvSharePtrList it = _TexDrvShares.begin(); it != _TexDrvShares.end(); ++it)
	{
		if (!(*it))
			continue;
		ITexture *tex = (*it)->getOwnerTexture();
		if (tex && tex->touched())
		{
			if (!setupTexture(*tex))
				ok = false;
		}
	}

	// No frame is open to carry the upload command buffer: submit the queued
	// copies synchronously so they reach the GPU now. When a frame is open its
	// own submission carries the uploads and drains retired resources.
	if (_FrameOpen || _UploadRecording)
		return ok;
	const bool hasPendingCopies = !_PendingTextureCopies.empty();
	const bool hasRetiredResources = !_PendingBufferDestroy.empty() || !_PendingTextureDestroy.empty() ||
		!_PendingVersionImagePool.empty();
	if (!hasPendingCopies && !hasRetiredResources)
		return ok;

	{
		const VkResult idle = vkDeviceWaitIdle(_Device);
		noteDeviceLost(idle);
		if (idle != VK_SUCCESS)
		{
			nlwarning("Vulkan: vkDeviceWaitIdle(flushTextureUploads) failed (%d)", (int)idle);
			return false;
		}
	}

	// The device is idle: every prior submission is finished, so the staging
	// ring can be reused from its current half. Retired resources are freed
	// only after the pending copies below have been submitted and waited:
	// those copies may still reference an old ring, a dedicated staging
	// buffer, or an old clear buffer sitting in _PendingBufferDestroy.
	auto freeRetiredResources = [this]()
	{
		for (size_t i = 0; i < _PendingBufferDestroy.size(); ++i)
		{
			vkDestroyBuffer(_Device, _PendingBufferDestroy[i].second.first, NULL);
			if (_PendingBufferDestroy[i].second.second)
				vkFreeMemory(_Device, _PendingBufferDestroy[i].second.second, NULL);
		}
		_PendingBufferDestroy.clear();
		for (size_t i = 0; i < _PendingTextureDestroy.size(); ++i)
		{
			CTextureVulkan tex = _PendingTextureDestroy[i].second;
			freeTextureObjects(tex);
		}
		_PendingTextureDestroy.clear();
		// The device is idle: every retired version image is safe to reuse.
		drainPendingVersionImages(true);
	};
	if (!hasPendingCopies)
	{
		freeRetiredResources();
		return ok;
	}
	_StagingRingOffset = _StagingRingHalf ? _FrameIndex * _StagingRingHalf : 0;
	_StagingRingFrameBase = _StagingRingOffset;
	_StagingRingOffsetSlot = _FrameIndex;
	if (_StagingRingSize > NL_VK_STAGING_RING_INITIAL)
		shrinkStagingRing();

	VkFenceCreateInfo fci;
	memset(&fci, 0, sizeof(fci));
	fci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
	VkFence fence = VK_NULL_HANDLE;
	if (vkCreateFence(_Device, &fci, NULL, &fence) != VK_SUCCESS)
	{
		nlwarning("Vulkan: vkCreateFence(flushTextureUploads) failed");
		return false;
	}

	if (!beginUploadBatch())
	{
		vkDestroyFence(_Device, fence, NULL);
		return false;
	}
	const bool uploadsPending = submitUploadBatch();
	if (_UploadEndFailed)
	{
		vkDestroyFence(_Device, fence, NULL);
		freeRetiredResources();
		nlwarning("Vulkan: flushTextureUploads could not record the upload batch");
		return false;
	}
	if (!uploadsPending)
	{
		vkDestroyFence(_Device, fence, NULL);
		freeRetiredResources();
		return ok;
	}

	VkSubmitInfo si;
	memset(&si, 0, sizeof(si));
	si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
	si.commandBufferCount = 1;
	si.pCommandBuffers = &_UploadCommandBuffers[_FrameIndex];

	VkResult result = vkQueueSubmit(_GraphicsQueue, 1, &si, fence);
	noteDeviceLost(result);
	const bool submitted = (result == VK_SUCCESS);
	if (submitted)
	{
		for (;;)
		{
			result = vkWaitForFences(_Device, 1, &fence, VK_TRUE, 5000000000ull);
			if (result != VK_TIMEOUT)
				break;
			nlwarning("Vulkan: flushTextureUploads fence still unsignalled after 5 s (window minimized)");
		}
		noteDeviceLost(result);
	}
	if (result != VK_ERROR_DEVICE_LOST)
		vkDestroyFence(_Device, fence, NULL);
	if (result != VK_SUCCESS)
	{
		nlwarning("Vulkan: flushTextureUploads submit failed (%d)", (int)result);
		// Nothing reached the GPU when the submit itself failed, so the
		// retired resources can be released; after a wait failure they may
		// still be in use and are left to the normal frame path.
		if (!submitted)
			freeRetiredResources();
		return false;
	}

	// All copies were submitted and completed: their staging bytes can be
	// reused immediately even though no frame advanced the ring offsets, and
	// every retired buffer/texture is now unreferenced.
	_StagingRingOffset = _StagingRingHalf ? _FrameIndex * _StagingRingHalf : 0;
	_StagingRingFrameBase = _StagingRingOffset;
	_StagingRingOffsetSlot = _FrameIndex;
	freeRetiredResources();
	return ok;
}

bool CDriverVulkan::setupTextureEx(ITexture &tex, bool bUpload, bool &bAllUploaded, bool bMustRecreateSharedTexture)
{
	bAllUploaded = false;

	bool createdInfo = false;
	CTextureDrvInfosVulkan *info = getTextureDrvInfos(tex, &createdInfo);
	CTextureVulkan &vk = info->Texture;

	// Render targets are never uploaded from the CPU: their contents come from
	// rendering. setRenderTarget() touches the texture on every bind, so this
	// early-out is what keeps the rendered image from being overwritten.
	if (tex.getRenderTarget())
	{
		const CTextureOffscreen *offscreen = dynamic_cast<const CTextureOffscreen *>(&tex);
		const bool wantDepth = offscreen && offscreen->needsSampleableDepth() && _SampledDepthSupported;
		if (vk.Image != VK_NULL_HANDLE && vk.Width == tex.getWidth() && vk.Height == tex.getHeight() &&
			(!wantDepth || vk.DepthView != VK_NULL_HANDLE))
		{
			tex.clearTouched();
			bAllUploaded = true;
			return true;
		}
		CTextureVulkan created;
		if (!uploadTextureVulkan(tex, created, false))
		{
			freeTextureObjects(created);
			return false;
		}
		setTextureImage(*info, created);
		tex.clearTouched();
		bAllUploaded = true;
		return true;
	}

	// Shared textures follow the upstream GL3 driver: a texture whose share
	// name already has a driver image is linked to it, without reloading or
	// re-uploading it, even when bUpload is true or the wrapper is touched.
	// The shape bank and the async texture manager stream the mips into that
	// image themselves.
	if (tex.supportSharing() && !createdInfo && !bMustRecreateSharedTexture && vk.Image != VK_NULL_HANDLE)
	{
		tex.clearTouched();
		return true;
	}

	if (vk.Image != VK_NULL_HANDLE && !bMustRecreateSharedTexture && !tex.touched())
		return true;

	// Generate before inspecting the bitmap: doGenerate() can change its
	// dimensions, pixel format or mip count (a reloaded file, an emboss
	// texture resetting its mip chain, ...), and both the representation check
	// and the upload below must see the generated bitmap. Even when the caller
	// does not want an upload (the shape bank linking a streamed texture), a
	// touched texture must be generated here: GL3's partial path does the same,
	// and clearing the touched flag without regenerating makes the later
	// uploadTexture() copy stale or released bitmap data.
	const bool needsNewImage = (vk.Image == VK_NULL_HANDLE || bMustRecreateSharedTexture);
	if (needsNewImage)
		tex.requestFullGenerate();
	if (bUpload || tex.touched() || needsNewImage)
		tex.generate();

	// The in-place branch reuses the image's format and mip chain. Compare what
	// the generated texture needs with what the image holds; on a mismatch fall
	// through and recreate the image below. Prepare the mip chain exactly as
	// uploadTextureVulkan() does so the count and upload agree.
	VkFormat wantedFormat = NL_VK_TEXTURE_FORMAT;
	bool compressFromRGBANow = false;
	const bool compressedWanted = resolveTextureUploadFormat(tex, wantedFormat, compressFromRGBANow);
	uint32 wantedMipLevels = 1;
	if (tex.mipMapOn())
	{
		if (compressedWanted && !compressFromRGBANow)
			wantedMipLevels = max(1u, (uint)tex.getMipMapCount());
		else
		{
			tex.buildMipMaps();
			wantedMipLevels = max(1u, (uint)tex.getMipMapCount());
		}
	}
	if (vk.Image != VK_NULL_HANDLE && !bMustRecreateSharedTexture &&
		vk.Width == tex.getWidth() && vk.Height == tex.getHeight() &&
		vk.MipLevels == wantedMipLevels && vk.Format == wantedFormat &&
		vk.Compressed == compressedWanted && vk.CompressFromRGBA == compressFromRGBANow)
	{
		// Same size: update the pixels in place so that nothing is destroyed
		// while commands reference it (animated textures hit this path a lot).
		if (bUpload)
		{

			// A texture whose intermediate versions are sampled within a frame
			// (CTextureDLM: the landscape compiles it for the near, far and
			// vegetable passes) must not overwrite the image the frame's earlier
			// draws already reference. The upload command buffer is submitted
			// before the frame's draws, so an in-place update would give every
			// draw of the frame the LAST content. Give this version a separate
			// image instead (a pooled image plus a GPU copy of the old content
			// when compatible); the old one is retired after the in-flight
			// frames. Only when a frame is actually recording: between frames
			// (including the minimized-window flush, where the swap counter does
			// not move) no draw can reference the earlier content, and
			// allocating a fresh image per flush would only retire images
			// nothing drains.
			if (_FrameOpen && tex.requiresInFrameVersions() && info->LastUploadStagedFrame == _SwapBufferCounter)
			{
				return setInFrameTextureVersion(tex, *info, bAllUploaded);
			}

			// A texture that was fully invalidated, and any mipmapped texture
			// (touching it rebuilds the mip chain from the whole bitmap), needs
			// a complete upload. Otherwise only send the touched rectangles:
			// that is the hot path of the font atlas, which adds one glyph tile
			// at a time and must not have older tiles overwritten with stale
			// copies.
			if (tex.isAllInvalidated() || tex.mipMapOn())
			{
				if (!uploadTexturePixels(tex, vk))
					return false;
			}
			else
			{
				if (!uploadTextureRegions(tex, vk, tex._ListInvalidRect, 0))
					return false;
			}
			if (_FrameOpen)
				info->LastUploadStagedFrame = _SwapBufferCounter;
		}
		tex.clearTouched();
		bAllUploaded = bUpload;
		return true;
	}

	CTextureVulkan created;
	if (!uploadTextureVulkan(tex, created, bUpload))
	{
		freeTextureObjects(created);
		return false;
	}
	setTextureImage(*info, created);
	if (bUpload && _FrameOpen)
		info->LastUploadStagedFrame = _SwapBufferCounter;
	tex.clearTouched();
	bAllUploaded = bUpload;
	return true;
}

bool CDriverVulkan::uploadTexture(ITexture &tex, CRect &rect, uint8 nNumMipMap)
{
	CTextureDrvInfosVulkan *info = getTextureDrvInfos(tex);

	if (texDbgActive())
	{
		std::string dbgName;
		texDbgName(tex, dbgName);
		if (texDbgEnabled(dbgName))
			nlinfo("VulkanTexDbg: '%s' region upload mip=%u rect=(%d,%d)-(%d,%d) image=%s",
				dbgName.c_str(), (uint)nNumMipMap, rect.left(), rect.top(), rect.right(), rect.bottom(),
				(info->Texture.Image == VK_NULL_HANDLE) ? "new" : "existing");
	}

	// Create the image without pixels if this is the first use: the caller is
	// streaming one rectangle of a mip level in (shape bank / async texture
	// manager), so uploading the whole bitmap here would read regions that have
	// not been generated yet.
	//
	// A streaming caller can hold a texture wrapper whose bitmap was already
	// released (getWidth()/getHeight() == 0) for a shared image another wrapper
	// uploaded: do not replace that image with an empty one, the zero-sized
	// region below is a no-op. GL3 keeps the existing texture object here too.
	const uint32 texWidth = tex.getWidth();
	const uint32 texHeight = tex.getHeight();
	if (info->Texture.Image == VK_NULL_HANDLE)
	{
		CTextureVulkan created;
		if (!uploadTextureVulkan(tex, created, false))
		{
			freeTextureObjects(created);
			return false;
		}
		setTextureImage(*info, created);
	}
	else if (texWidth == 0 || texHeight == 0)
	{
		// The wrapper has no bitmap (a released shared wrapper): the existing
		// image belongs to another wrapper and must stay as it is.
		return true;
	}
	else if (info->Texture.Width != texWidth || info->Texture.Height != texHeight)
	{
		CTextureVulkan created;
		if (!uploadTextureVulkan(tex, created, false))
		{
			freeTextureObjects(created);
			return false;
		}
		setTextureImage(*info, created);
	}

	return uploadTextureRegion(tex, info->Texture, rect, nNumMipMap);
}

bool CDriverVulkan::uploadTextureCube(ITexture &tex, CRect &rect, uint8 nNumMipMap, uint8 nNumFace)
{
	return setupTexture(tex);
}

uintptr_t CDriverVulkan::getTextureHandle(const ITexture &tex)
{
	const CTextureDrvInfosVulkan *info = findTextureDrvInfos(tex);
	if (!info)
		return 0;
	return (uintptr_t)info->Texture.Image;
}

void CDriverVulkan::swapTextureHandle(ITexture &tex0, ITexture &tex1)
{
	// Both textures must have driver data before their contents are swapped.
	bool allUploaded = false;
	setupTextureEx(tex0, true, allUploaded, false);
	setupTextureEx(tex1, true, allUploaded, false);
	CTextureDrvInfosVulkan *a = getTextureDrvInfos(tex0);
	CTextureDrvInfosVulkan *b = getTextureDrvInfos(tex1);
	swap(a->Texture, b->Texture);
	swap(a->TextureMemory, b->TextureMemory);
	swap(a->LastUploadStagedFrame, b->LastUploadStagedFrame);
}

} /* namespace NLVULKAN */
