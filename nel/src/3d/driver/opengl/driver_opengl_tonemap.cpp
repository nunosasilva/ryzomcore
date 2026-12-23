// NeL - MMORPG Framework <http://dev.ryzom.com/projects/nel/>
// Copyright (C) 2010  Winch Gate Property Limited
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

#include "stdopengl.h"

#include "driver_opengl.h"

#include "nel/3d/texture_blank.h"
#include "nel/3d/vertex_program.h"
#include "nel/3d/pixel_program.h"
#include "nel/misc/common.h"

#ifdef DEBUG_NEW
#define new DEBUG_NEW
#endif

namespace NL3D {

#ifdef NL_STATIC
#ifdef USE_OPENGLES
namespace NLDRIVERGLES {
#else
namespace NLDRIVERGL {
#endif
#endif

// ***************************************************************************
// Contrast / luminosity / gamma post-process for the legacy OpenGL driver.
//
// The Windows version of this driver applies the ramp through the display
// gamma LUT (SetDeviceGammaRamp). Linux and macOS have no portable equivalent
// that works under Wayland/gamescope or is visible in screenshots, so instead
// the backbuffer is copied to a texture and an ARB fragment program applies
// the same ramp to it before the buffer swap (and before a screenshot
// readback). The formula matches the Win32 one:
//
//   value = max(0, (value - 0.5) * pow(3, contrast) + 0.5)
//   value = pow(value, gamma > 0 ? 1 - 3*gamma/4 : 1 - gamma)
//   value = value + luminosity / 2, then clamp to [0, 1]
//
// The CPU precomputes pow(3, contrast), the gamma exponent and luminosity/2,
// so the fragment program only needs the gamma POW (one per channel) instead
// of the two powers per channel of the direct formula.
// ***************************************************************************
namespace {

// Fullscreen clip-space quad. The vertex program passes the position through
// untouched, so the pass does not depend on the current 2D/3D matrices.
constexpr char kToneMapVPSource[] =
	"!!ARBvp1.0\n"
	"PARAM uvScale = program.env[0];\n"
	"PARAM uvBias = program.env[1];\n"
	"PARAM zw = { 0.0, 0.0, 0.0, 1.0 };\n"
	"MOV result.position, vertex.position;\n"
	"MAD result.texcoord[0].xy, vertex.position, uvScale, uvBias;\n"
	"MOV result.texcoord[0].zw, zw;\n"
	"END\n";

// Fragment program env registers:
//   [0] = pow(3, contrast) per channel
//   [1] = luminosity / 2 per channel
//   [2] = gamma exponent per channel
constexpr char kToneMapPPSource[] =
	"!!ARBfp1.0\n"
	"OPTION ARB_precision_hint_nicest;\n"
	"PARAM contrastScale = program.env[0];\n"
	"PARAM luminosity = program.env[1];\n"
	"PARAM gammaExp = program.env[2];\n"
	"PARAM half = { 0.5, 0.5, 0.5, 0.5 };\n"
	"PARAM zero = { 0.0, 0.0, 0.0, 0.0 };\n"
	"TEMP c;\n"
	"TEMP v;\n"
	"TEX c, fragment.texcoord[0], texture[0], 2D;\n"
	"ADD v.x, c.x, -half.x;\n"
	"MAD v.x, v.x, contrastScale.x, half.x;\n"
	"MAX v.x, v.x, zero.x;\n"
	"POW v.x, v.x, gammaExp.x;\n"
	"ADD v.y, c.y, -half.y;\n"
	"MAD v.y, v.y, contrastScale.y, half.y;\n"
	"MAX v.y, v.y, zero.y;\n"
	"POW v.y, v.y, gammaExp.y;\n"
	"ADD v.z, c.z, -half.z;\n"
	"MAD v.z, v.z, contrastScale.z, half.z;\n"
	"MAX v.z, v.z, zero.z;\n"
	"POW v.z, v.z, gammaExp.z;\n"
	"ADD v.x, v.x, luminosity.x;\n"
	"ADD v.y, v.y, luminosity.y;\n"
	"ADD v.z, v.z, luminosity.z;\n"
	"MOV v.w, c.w;\n"
	"MOV_SAT result.color, v;\n"
	"END\n";

// Fullscreen quad in clip space. The vertex program derives the texture
// coordinates from these positions and scales them to the used part of the
// (power-of-two) copy texture.
constexpr float kToneMapPositions[4][3] = {
	{ -1.f, -1.f, 0.f },
	{  1.f, -1.f, 0.f },
	{  1.f,  1.f, 0.f },
	{ -1.f,  1.f, 0.f }
};
} // anonymous namespace

// ***************************************************************************
bool CDriverGL::monitorColorPropertiesActive() const
{
	for (int i = 0; i < 3; ++i)
	{
		if (_Contrast[i] != 0.f || _Luminosity[i] != 0.f || _Gamma[i] != 0.f)
			return true;
	}
	return false;
}

// ***************************************************************************
bool CDriverGL::ensureToneMapPass()
{
	// All five objects are created and released together; a complete pass is
	// implied by a non-null vertex program.
	if (_ToneMapVP != nullptr)
		return true;

	// Allocate first, then configure: new throws on failure in this codebase,
	// so this is a defensive guard, but it runs before the first dereference
	// rather than after all the method calls.
	_ToneMapVP = new CVertexProgram();
	_ToneMapPP = new CPixelProgram();
	_ToneMapTexture = new CTextureBlank();
	_ToneMapVB = new CVertexBuffer();
	_ToneMapMaterial = new CMaterial();
	if (!_ToneMapVP || !_ToneMapPP || !_ToneMapTexture || !_ToneMapVB || !_ToneMapMaterial)
	{
		releaseToneMapPass();
		_ToneMapBroken = true;
		return false;
	}

	{
		IProgram::CSource *src = new IProgram::CSource();
		src->Profile = CVertexProgram::arbvp1;
		src->DisplayName = "ToneMapVP/arbvp1";
		src->setSourcePtr(kToneMapVPSource);
		_ToneMapVP->addSource(src);
	}

	{
		IProgram::CSource *src = new IProgram::CSource();
		src->Profile = IProgram::arbfp1;
		src->DisplayName = "ToneMapPP/arbfp1";
		// The legacy driver only binds material textures when the pixel
		// program declares that it uses the material's texture stages.
		src->Features.MaterialFlags = CProgramFeatures::TextureStages;
		src->setSourcePtr(kToneMapPPSource);
		_ToneMapPP->addSource(src);
	}

	if (!compileVertexProgram(_ToneMapVP))
	{
		nlwarning("OpenGL: ToneMap VP failed to compile");
		releaseToneMapPass();
		_ToneMapBroken = true;
		return false;
	}
	if (!compilePixelProgram(_ToneMapPP))
	{
		nlwarning("OpenGL: ToneMap PP failed to compile");
		releaseToneMapPass();
		_ToneMapBroken = true;
		return false;
	}

	// Backbuffer copy texture. It stays a power-of-two 2D texture (some old
	// GL2 drivers have rectangle textures but no non-power-of-two support);
	// the vertex program scales the texture coordinates to the used area.
	_ToneMapTexture->setReleasable(false);
	_ToneMapTexture->setFilterMode(ITexture::Nearest, ITexture::NearestMipMapOff);
	_ToneMapTexture->setWrapS(ITexture::Clamp);
	_ToneMapTexture->setWrapT(ITexture::Clamp);
	_ToneMapTexture->setUploadFormat(ITexture::RGBA8888);

	_ToneMapVB->setVertexFormat(CVertexBuffer::PositionFlag);
	_ToneMapVB->setNumVertices(4);
	_ToneMapVB->setBufferUsage(CVertexBuffer::Immutable, true);
	{
		CVertexBufferReadWrite vba;
		_ToneMapVB->lock(vba);
		for (uint i = 0; i < 4; ++i)
			vba.setVertexCoord(i, kToneMapPositions[i][0], kToneMapPositions[i][1], kToneMapPositions[i][2]);
	}

	_ToneMapMaterial->initUnlit();
	_ToneMapMaterial->setShader(CMaterial::Normal);
	_ToneMapMaterial->setBlend(false);
	_ToneMapMaterial->setBlendFunc(CMaterial::one, CMaterial::zero);
	_ToneMapMaterial->setAlphaTest(false);
	_ToneMapMaterial->setZWrite(false);
	_ToneMapMaterial->setZFunc(CMaterial::always);
	_ToneMapMaterial->setDoubleSided(true);
	_ToneMapMaterial->setColor(CRGBA::White);
	_ToneMapMaterial->setTexture(0, _ToneMapTexture);

	return true;
}

// ***************************************************************************
void CDriverGL::restoreToneMapPrograms(bool vpWasEnabled, CVertexProgram *vp, bool ppWasEnabled, CPixelProgram *pp)
{
	// Restore the programs that were actually active before the pass, not the
	// legacy driver's cached "last set" pointers (which are not cleared when a
	// program is deactivated).
	if (vpWasEnabled && vp)
		activeVertexProgram(vp);
	else
		activeVertexProgram(nullptr);
	if (ppWasEnabled && pp)
		activePixelProgram(pp);
	else
		activePixelProgram(nullptr);

	// Restore the cached pointers too: activeVertexProgram(nullptr) and
	// activePixelProgram(nullptr) intentionally leave them on the last
	// activated program.
	_LastSetuppedVP = vp;
	_LastSetuppedPP = pp;
}

// ***************************************************************************
bool CDriverGL::applyToneMapPass()
{
#ifdef USE_OPENGLES
	// The GLES build has no ARB fragment programs.
	return false;
#elif defined(NL_OS_WINDOWS)
	// Windows keeps its display gamma ramp; do not apply a second ramp.
	return false;
#else
	H_AUTO_OGL(CDriverGL_applyToneMapPass)

	if (_ToneMapBroken)
		return false;

	// Only post-process the default backbuffer. When rendering to a texture
	// target the readback is not the frame the user sees.
	if (_RenderTargetFBO || _TextureTarget)
		return false;

	uint32 width = 0, height = 0;
	getWindowSize(width, height);
	if (width == 0 || height == 0)
		return false;

	// Save the program state before ensureToneMapPass(): compiling the
	// programs disables the vertex and fragment program stages, and the
	// legacy driver's _LastSetupped* pointers are not the active state.
	const bool vpWasEnabled = _VertexProgramEnabled;
	const bool ppWasEnabled = _PixelProgramEnabled;
	NLMISC::CRefPtr<CVertexProgram> savedVP = _LastSetuppedVP;
	NLMISC::CRefPtr<CPixelProgram> savedPP = _LastSetuppedPP;

	if (!ensureToneMapPass())
	{
		restoreToneMapPrograms(vpWasEnabled, savedVP, ppWasEnabled, savedPP);
		return false;
	}

	// Copy the backbuffer into a power-of-two texture. The extra border is
	// never sampled: the vertex program maps [0, 1] to [0, width/texWidth] x
	// [0, height/texHeight], so the used part is exactly the window.
	const uint32 texWidth = NLMISC::raiseToNextPowerOf2(width);
	const uint32 texHeight = NLMISC::raiseToNextPowerOf2(height);
	bool resized = false;
	if (_ToneMapTexture->getWidth() != texWidth || _ToneMapTexture->getHeight() != texHeight)
	{
		_ToneMapTexture->resize(texWidth, texHeight, CBitmap::RGBA, true);
		_ToneMapTexture->touch();
		resized = true;
	}

	// Create the driver texture. On a resize only allocate the storage (the
	// copy below fills the used part; the power-of-two border is never
	// sampled), so the zero-filled CPU bitmap is not uploaded just to be
	// overwritten. Later frames early-return here.
	if (resized)
	{
		// bUpload=false allocates the GL storage without uploading the
		// zero-filled CPU bitmap. The texture is always RGBA/RGBA8888, so
		// setupTextureEx's RGBA-conversion fallback (which forces an upload)
		// is not taken. allUploaded is an unused out-parameter.
		bool allUploaded = false;
		if (!setupTextureEx(*_ToneMapTexture, false, allUploaded))
		{
			nlwarning("OpenGL: tone map copy texture setup failed; disabling the pass until the ramp is set to all-zero");
			_ToneMapBroken = true;
			restoreToneMapPrograms(vpWasEnabled, savedVP, ppWasEnabled, savedPP);
			return false;
		}
	}
	else if (!setupTexture(*_ToneMapTexture))
	{
		nlwarning("OpenGL: tone map copy texture setup failed; disabling the pass until the ramp is set to all-zero");
		_ToneMapBroken = true;
		restoreToneMapPrograms(vpWasEnabled, savedVP, ppWasEnabled, savedPP);
		return false;
	}
	CTextureDrvInfosGL *gltext = (CTextureDrvInfosGL*)(ITextureDrvInfos*)_ToneMapTexture->TextureDrvShare->DrvTexture;
	if (!gltext)
	{
		nlwarning("OpenGL: tone map copy texture has no driver object; disabling the pass until the ramp is set to all-zero");
		_ToneMapBroken = true;
		restoreToneMapPrograms(vpWasEnabled, savedVP, ppWasEnabled, savedPP);
		return false;
	}
	_DriverGLStates.activeTextureARB(0);
	nglActiveTextureARB(GL_TEXTURE0_ARB);
	_DriverGLStates.setTextureMode(CDriverGLStates::Texture2D);
	glBindTexture(GL_TEXTURE_2D, gltext->ID);
	// Copy only the window-sized part of the backbuffer: never read outside
	// the framebuffer, and never touch the unused power-of-two border.
	glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, width, height);
	_DriverGLStates.setTextureMode(CDriverGLStates::TextureDisabled);
	_CurrentTexture[0] = nullptr;
	_CurrentTextureInfoGL[0] = nullptr;

	// Save the remaining state the pass touches. The legacy driver caches
	// some of it, so the cached values must be restored (or invalidated)
	// together with the raw GL state.
	CViewport savedViewport = _CurrViewport;
	CScissor savedScissor = _CurrScissor;
	const bool savedFog = _FogEnabled;
	const TPolygonMode savedPolygonMode = _PolygonMode;
	const bool savedColorMask[4] = { _ColorMask[0], _ColorMask[1], _ColorMask[2], _ColorMask[3] };
	// Raw query: the driver's _CurStencilTest cache is not trustworthy here
	// (forceDefaults() resets it without touching the raw GL state, and
	// setupMaterial() does not manage the stencil test), so restore exactly
	// the raw state found at entry.
	const GLboolean stencilWasEnabled = glIsEnabled(GL_STENCIL_TEST);
	const GLboolean colorSumWasEnabled = glIsEnabled(GL_COLOR_SUM_ARB);
	const uint savedClipPlaneMask = _UserClipPlaneEnableMask;
	// The pass writes vertex-program env registers 0..1 and fragment-program
	// env registers 0..2. Save the previous values so a user program active
	// before a mid-frame readback keeps its constants.
	GLfloat savedVPEnv[2][4];
	GLfloat savedPPEnv[3][4];
	const bool savedEnvQuery = nglGetProgramEnvParameterfvARB != nullptr;
	if (savedEnvQuery)
	{
		for (uint i = 0; i < 2; ++i)
			nglGetProgramEnvParameterfvARB(GL_VERTEX_PROGRAM_ARB, i, savedVPEnv[i]);
		for (uint i = 0; i < 3; ++i)
			nglGetProgramEnvParameterfvARB(GL_FRAGMENT_PROGRAM_ARB, i, savedPPEnv[i]);
	}

	setupViewport(CViewport());
	setupScissor(CScissor());
	setColorMask(true, true, true, true);
	enableFog(false);
	setPolygonMode(Filled);
	if (stencilWasEnabled)
		glDisable(GL_STENCIL_TEST);
	for (uint i = 0; i < CDriverGLStates::MaxClipPlanes; ++i)
	{
		if (savedClipPlaneMask & (1u << i))
			enableClipPlane(i, false);
	}

	bool ok = false;
	if (activeVertexProgram(_ToneMapVP) && activePixelProgram(_ToneMapPP))
	{
		const float texScaleX = (float)width / (float)texWidth;
		const float texScaleY = (float)height / (float)texHeight;
		// Env params go to the ARB path: the arbvp1 tone-map VP is always
		// activated through activeARBVertexProgram (see activeVertexProgram),
		// which bypasses the extension-priority dispatch in setUniform4f() —
		// on an NVIDIA card that would set the parameters on a path the
		// program is not bound to.
		nglProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, 0, texScaleX * 0.5f, texScaleY * 0.5f, 0.f, 0.f);
		nglProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, 1, texScaleX * 0.5f, texScaleY * 0.5f, 0.f, 0.f);
		setUniform4f(PixelProgram, 0, _ContrastScale[0], _ContrastScale[1], _ContrastScale[2], 0.f);
		setUniform4f(PixelProgram, 1, _Luminosity[0] * 0.5f, _Luminosity[1] * 0.5f, _Luminosity[2] * 0.5f, 0.f);
		setUniform4f(PixelProgram, 2, _GammaExp[0], _GammaExp[1], _GammaExp[2], 0.f);

		if (activeVertexBuffer(*_ToneMapVB))
		{
			// Bind the copy explicitly on unit 0; the material's Program path
			// also does this, but doing it here keeps the sampler independent
			// of the material texture-stage bookkeeping.
			_DriverGLStates.activeTextureARB(0);
			nglActiveTextureARB(GL_TEXTURE0_ARB);
			_DriverGLStates.setTextureMode(CDriverGLStates::Texture2D);
			glBindTexture(GL_TEXTURE_2D, gltext->ID);
			_CurrentTexture[0] = nullptr;
			_CurrentTextureInfoGL[0] = nullptr;
			ok = renderRawQuads(*_ToneMapMaterial, 0, 1);
		}
	}

	// Restore the caller's state. The clip planes must be restored before the
	// programs: activeVertexProgram() picks the clip variant based on the
	// plane mask, and the user's program may have been the clip variant.
	setupViewport(savedViewport);
	setupScissor(savedScissor);
	setColorMask(savedColorMask[0], savedColorMask[1], savedColorMask[2], savedColorMask[3]);
	enableFog(savedFog);
	setPolygonMode(savedPolygonMode);
	if (stencilWasEnabled)
		glEnable(GL_STENCIL_TEST);
	for (uint i = 0; i < CDriverGLStates::MaxClipPlanes; ++i)
	{
		if (savedClipPlaneMask & (1u << i))
			enableClipPlane(i, true);
	}
	restoreToneMapPrograms(vpWasEnabled, savedVP, ppWasEnabled, savedPP);
	// Restore the raw color-sum state after restoreToneMapPrograms(), which
	// can enable/disable it from the restored vertex program.
	if (colorSumWasEnabled)
		glEnable(GL_COLOR_SUM_ARB);
	else
		glDisable(GL_COLOR_SUM_ARB);
	if (savedEnvQuery)
	{
		for (uint i = 0; i < 2; ++i)
			nglProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB, i,
				savedVPEnv[i][0], savedVPEnv[i][1], savedVPEnv[i][2], savedVPEnv[i][3]);
		for (uint i = 0; i < 3; ++i)
			nglProgramEnvParameter4fARB(GL_FRAGMENT_PROGRAM_ARB, i,
				savedPPEnv[i][0], savedPPEnv[i][1], savedPPEnv[i][2], savedPPEnv[i][3]);
	}

	// Invalidate the driver caches that now describe our material, vertex
	// buffer and texture, so the next draw rebinds its own objects. Disable
	// texture stage 0 as well: the pass's material left GL_TEXTURE_2D enabled
	// with the copy texture, and an untextured material would inherit it when
	// activateTexture(0, nullptr) early-outs on the null cache.
	if (_CurrentMaterial == _ToneMapMaterial)
		_CurrentMaterial = nullptr;
	_DriverGLStates.activeTextureARB(0);
	_DriverGLStates.setTextureMode(CDriverGLStates::TextureDisabled);
	_CurrentTexture[0] = nullptr;
	_CurrentTextureInfoGL[0] = nullptr;

	if (!ok)
	{
		// Do not retry every frame; the all-zero ramp clears the latch.
		nlwarning("OpenGL: tone map pass failed; disabling it until the ramp is set to all-zero");
		_ToneMapBroken = true;
	}
	return ok;
#endif
}

// ***************************************************************************
void CDriverGL::releaseToneMapPass()
{
	_ToneMapAppliedThisFrame = false;

	// Forget any cached reference to the objects deleted below. Do not touch
	// the vertex-buffer state here: ensureToneMapPass() calls this on a
	// failure path mid-frame, and clearing _CurrentVertexBufferHard /
	// _LastVB / _LastSetupGLArrayVertexProgram there would corrupt the next
	// draw's array setup.
	if (_LastSetuppedVP == _ToneMapVP)
		_LastSetuppedVP = nullptr;
	if (_LastSetuppedPP == _ToneMapPP)
		_LastSetuppedPP = nullptr;
	if (_CurrentMaterial == _ToneMapMaterial)
		_CurrentMaterial = nullptr;
	if (_CurrentTexture[0] == _ToneMapTexture)
	{
		_DriverGLStates.activeTextureARB(0);
		_DriverGLStates.setTextureMode(CDriverGLStates::TextureDisabled);
		_CurrentTexture[0] = nullptr;
		_CurrentTextureInfoGL[0] = nullptr;
	}

	if (_ToneMapMaterial)
	{
		_ToneMapMaterial->setTexture(0, nullptr);
		delete _ToneMapMaterial;
		_ToneMapMaterial = nullptr;
	}
	if (_ToneMapVB)
	{
		delete _ToneMapVB;
		_ToneMapVB = nullptr;
	}
	if (_ToneMapTexture)
	{
		delete _ToneMapTexture;
		_ToneMapTexture = nullptr;
	}
	if (_ToneMapPP)
	{
		delete _ToneMapPP;
		_ToneMapPP = nullptr;
	}
	if (_ToneMapVP)
	{
		delete _ToneMapVP;
		_ToneMapVP = nullptr;
	}

	_ToneMapBroken = false;
}

#ifdef NL_STATIC
} // NLDRIVERGL/ES
#endif

} // NL3D
