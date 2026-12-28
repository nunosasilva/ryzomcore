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
 * Mega shader GPU resources for the Vulkan driver.
 *
 * Creates the descriptor set layout and pipeline layout that match the
 * bindings injected into the generated GLSL, and stages the same UBO data
 * that the GL3 driver hands to its mega shaders:
 *   binding 0 NlCamera       (per camera: view, fog, clip planes)
 *   binding 1 NlLightTable   (shared light table, once per frame)
 *   binding 2 NlModel        (per draw: matrices, light indices, controls)
 *   binding 3 NlMaterial     (per material: colours, texenv, tex matrices)
 *   binding 4-6              user VP/PP/skeleton UBOs
 *   binding 8-15             sampler0-7
 */

#include "stdvulkan.h"
#include "driver_vulkan.h"

#include "nel/3d/light.h"
#include "nel/3d/texture_bump.h"

#include <algorithm>

using namespace std;
using namespace NLMISC;
using namespace NL3D;

namespace NLVULKAN {

static void convColor(CRGBA col, float out[4])
{
	out[0] = col.R / 255.f;
	out[1] = col.G / 255.f;
	out[2] = col.B / 255.f;
	out[3] = col.A / 255.f;
}

/// Fill the material-derived part of the mega material UBO: the static base
/// (default TexEnv constants and identity texture matrices), the material
/// colours/lighting parameters and, for Normal/UserColor shaders, its TexEnv
/// modes/constants and enabled user texture matrices. nlTextureActive is left
/// zero and filled per draw by stageMegaMaterialUBO().
static void buildStaticMaterialUBO(const CMaterial &mat, CMaterialUBOData &data)
{
	static const CMaterialUBOData base = []()
	{
		CMaterialUBOData d;
		memset(&d, 0, sizeof(d));
		CMaterial::CTexEnv def;
		for (uint stage = 0; stage < IDRV_MAT_MAXTEXTURES; ++stage)
		{
			d.nlTexEnvMode[stage] = def.EnvPacked;
			convColor(def.ConstantColor, d.constant[stage]);
			memcpy(d.texMatrix[stage], CMatrix::Identity.get(), 16 * sizeof(float));
		}
		return d;
	}();
	memcpy(&data, &base, sizeof(data));

	const CMaterial::TShader shader = getSupportedShader(mat.getShader());
	convColor(mat.getColor(), data.materialColor);
	convColor(mat.getDiffuse(), data.materialDiffuse);
	convColor(mat.getSpecular(), data.materialSpecular);
	data.materialShininess = mat.getShininess();
	data.alphaRef = mat.getAlphaTestThreshold();
	data.nlShader = (sint32)shader;
	data.nlAlphaTest = (mat.getFlags() & IDRV_MAT_ALPHA_TEST) ? 1 : 0;
	data.nlLightMapScale = 1.f;

	// getTexEnvMode() asserts that the material is a Normal/UserColor shader;
	// Specular, LightMap and Water materials keep the template's default TexEnv
	// and identity texture matrices, matching the upstream GL3 material setup.
	// Read the packed field directly so the helper can take a const material.
	const bool texEnvShader = mat.getShader() == CMaterial::Normal || mat.getShader() == CMaterial::UserColor;
	if (texEnvShader)
	{
		for (uint stage = 0; stage < IDRV_MAT_MAXTEXTURES; ++stage)
		{
			data.nlTexEnvMode[stage] = mat._TexEnvs[stage].EnvPacked;
			convColor(mat._TexEnvs[stage].ConstantColor, data.constant[stage]);
		}
		// constant[4-7] hold the EMBM matrices; this driver does not stage EMBM.
		const uint texMatMask = (mat.getFlags() & IDRV_MAT_USER_TEX_MAT_ALL) >> IDRV_MAT_USER_TEX_FIRST_BIT;
		for (uint stage = 0; stage < IDRV_MAT_MAXTEXTURES; ++stage)
		{
			if (texMatMask & (1 << stage))
				memcpy(data.texMatrix[stage], mat.getUserTexMat(stage).get(), 16 * sizeof(float));
		}
	}
}

bool CDriverVulkan::canUseMegaPath(bool &cube, bool allowUnsupportedMaterial)
{
	cube = false;
	if (!_MegaResourcesReady || !_CurrentMaterial)
		return false;
	// NLVK_MEGA=1 (debug A/B): skip the material-class filter. The shader
	// generator maps the classes it does not implement to a plain textured
	// material, like the GL3 driver's getSupportedShader().
	if (!_MegaForceAll && !allowUnsupportedMaterial)
	{
		switch (_CurrentMaterial->getShader())
		{
		case CMaterial::Normal:
		case CMaterial::UserColor:
		case CMaterial::Specular:
			break;
		// LightMap materials are drawn by the multi-pass staging implemented
		// in beginMaterialMultiPass()/setupMaterialPass().
		case CMaterial::LightMap:
			break;
		// Water uses the engine's water vertex program and the driver's water
		// pixel program (see getWaterPixelShader()).
		case CMaterial::Water:
			break;
		default:
			return false;
		}
	}

	// The mega pixel program declares sampler1 as samplerCube for the Specular
	// reflection stage and every other sampler as sampler2D. A cube texture on
	// another stage has no pixel-program variant (the forced mega path for an
	// insert VP binds a white 2D fallback for it, see bindMegaDescriptors()).
	for (uint stage = 0; stage < IDRV_MAT_MAXTEXTURES; ++stage)
	{
		ITexture *tex = _CurrentMaterial->getTexture(stage);
		if (tex && tex->isTextureCube())
		{
			// A non-square cube cannot be a cube image: GL's upload fails and
			// it samples opaque black, which Vulkan mirrors with a 1x1 black
			// 2D image (uploadTextureCubeVulkan), so uploadedCube is false and
			// it is sampled as black with the 2D sampler on any stage. A real
			// cube image is only usable on stage 1.
			const bool uploadedCube = _StageTextures[stage] && _StageTextures[stage]->Cube;
			if (!uploadedCube)
				continue;
			if (stage != 1)
			{
				if (!allowUnsupportedMaterial)
					return false;
				continue;
			}
			cube = true;
		}
	}
	return true;
}

void CDriverVulkan::fillMegaPipelineKey(CPipelineKey &key)
{
	// Pipelines are render-pass specific: the swapchain pass and the offscreen
	// pass have different colour formats, so the target selector is part of the
	// key. The monitor-color scene target is rendered through _OffscreenRenderPass
	// as well, so it must take the offscreen variant even though no engine render
	// target is bound. _ScenePassBeganThisFrame is the frame's sticky main-target
	// choice (set by beginScenePass), so a live value change cannot flip the key
	// mid-pass. Every draw path finishes its key here, hence the assignment here.
	key.Target = (_RenderTargetInfo || _ScenePassBeganThisFrame) ? 1 : 0;

	bool cube = false;
	bool materialOk = canUseMegaPath(cube);
	const bool userVP = hasActiveUserVPS();
	const bool insertVP = userVP && _ActiveUserVP->IsInsertProgram;
	if (!materialOk && insertVP)
	{
		// GPU-skin vertex buffers cannot be drawn by the simple shader (it has
		// no insert transform and expects float attributes), so an insert VP
		// takes mega for every material class it can be drawn with, exactly
		// like GL3's getSupportedShader() mapping. Real cube views on other
		// stages are substituted with a white 2D fallback by
		// bindMegaDescriptors(); non-square cubes are opaque black 2D uploads.
		materialOk = canUseMegaPath(cube, true);
	}
	// The mega path is the default for every draw whose material class and
	// texture bindings it supports (see canUseMegaPath()). It is also required
	// for the draws of an active user vertex program and for a user pixel
	// program (they need the mega descriptor layout for their UBO and
	// samplers). NLVK_MEGA=0 keeps those required draws on mega but returns
	// everything else to the simple shader.
	// Cube textures and Specular materials also require it: the simple shader has
	// neither a samplerCube nor the Specular blend equation, and applying the
	// material's texenv to a Specular reflection mask would zero the alpha and
	// make alpha-tested materials (the Karavan tents) disappear.
	const bool userPP = _ActiveUserPP != NULL;
	const bool specular = _CurrentMaterial && _CurrentMaterial->getShader() == CMaterial::Specular;
	// Water draws replace the mega pixel stage with the water pixel program. It
	// needs the water vertex program (the engine activates it together with the
	// material), otherwise the texture coordinates it reads do not exist.
	const bool water = userVP && _CurrentMaterial && _CurrentMaterial->getShader() == CMaterial::Water;
	if (materialOk && (_MegaEnabled || userVP || userPP || cube || specular))
	{
		key.Mega = 1;
		key.MegaCube = cube ? 1 : 0;
		key.UserVP = userVP ? _ActiveUserVP->Id : 0;
		key.UserVPInsert = userVP && _ActiveUserVP->IsInsertProgram ? 1 : 0;
		key.MegaSpecular = _VPSpecularOutput ? 1 : 0;
		key.UserPP = userPP ? _ActiveUserPP->Id : 0;
		key.WaterPP = water ? 1 : 0;
		key.WaterCalcRefl = water && _CurrentMaterial->isWaterCalcReflectivity() ? 1 : 0;
		key.WaterDiffuse = water && _CurrentMaterial->getTexture(3) != NULL ? 1 : 0;
		key.WaterDepth = water && _StageTextures[2] && _StageTextures[2]->DepthView != VK_NULL_HANDLE ? 1 : 0;
		_WaterPPVariant = key.WaterPP
			? (1u | (key.WaterCalcRefl << 1) | (key.WaterDiffuse << 2) | (key.WaterDepth << 3))
			: 0u;
	}
	else
	{
		key.Mega = 0;
		key.MegaCube = 0;
		key.UserVP = 0;
		key.UserVPInsert = 0;
		key.MegaSpecular = 0;
		key.UserPP = 0;
		key.WaterPP = 0;
		key.WaterCalcRefl = 0;
		key.WaterDiffuse = 0;
		key.WaterDepth = 0;
		key.SimpleCube0 = (_StageTextures[0] && _StageTextures[0]->Cube) ? 1 : 0;
		_WaterPPVariant = 0;
	}
}

bool CDriverVulkan::initMega()
{
	// One descriptor set layout / pipeline layout per mega layout variant:
	// compact (bindings 0-3), user VP (0-4) and full (0-6), each plus the same
	// sampler block. Binding 7 stays unused so the sampler block starts at the
	// same index as the GL3 sampler numbering.
	for (uint layoutIndex = 0; layoutIndex < MegaDescLayoutCount; ++layoutIndex)
	{
		const EMegaDescLayout layout = (EMegaDescLayout)layoutIndex;
		const uint ubCount = megaDescLayoutUbCount(layout);
		VkDescriptorSetLayoutBinding bindings[15];
		memset(bindings, 0, sizeof(bindings));
		uint count = 0;
		for (uint i = 0; i < ubCount; ++i)
		{
			bindings[count].binding = i;
			bindings[count].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
			bindings[count].descriptorCount = 1;
			bindings[count].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
			++count;
		}
		for (uint i = 0; i < NL_VK_MEGA_SAMPLER_COUNT; ++i)
		{
			bindings[count].binding = NL_VK_MEGA_BINDING_SAMPLER_BASE + i;
			bindings[count].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
			bindings[count].descriptorCount = 1;
			bindings[count].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
			++count;
		}

		VkDescriptorSetLayoutCreateInfo dslci;
		memset(&dslci, 0, sizeof(dslci));
		dslci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
		dslci.bindingCount = count;
		dslci.pBindings = bindings;
		if (vkCreateDescriptorSetLayout(_Device, &dslci, NULL, &_MegaDescriptorSetLayouts[layoutIndex]) != VK_SUCCESS)
		{
			nlwarning("Vulkan: mega descriptor set layout creation failed (layout %u)", layoutIndex);
			shutdownMega();
			return false;
		}

		VkPipelineLayoutCreateInfo plci;
		memset(&plci, 0, sizeof(plci));
		plci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
		plci.setLayoutCount = 1;
		plci.pSetLayouts = &_MegaDescriptorSetLayouts[layoutIndex];
		if (vkCreatePipelineLayout(_Device, &plci, NULL, &_MegaPipelineLayouts[layoutIndex]) != VK_SUCCESS)
		{
			nlwarning("Vulkan: mega pipeline layout creation failed (layout %u)", layoutIndex);
			shutdownMega();
			return false;
		}
	}

	// Placeholder for the user UBO bindings (4-6): no engine UBOs are bound
	// yet, but the descriptors must be valid for the set to be usable.
	{
		VkBufferCreateInfo bci;
		memset(&bci, 0, sizeof(bci));
		bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
		bci.size = NL_VK_MEGA_USER_BUFFER_SIZE;
		bci.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
		bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
		if (vkCreateBuffer(_Device, &bci, NULL, &_MegaUserBuffer) != VK_SUCCESS)
		{
			nlwarning("Vulkan: mega user UBO placeholder creation failed");
			shutdownMega();
			return false;
		}
		VkMemoryRequirements req;
		vkGetBufferMemoryRequirements(_Device, _MegaUserBuffer, &req);
		VkMemoryAllocateInfo mai;
		memset(&mai, 0, sizeof(mai));
		mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
		mai.allocationSize = req.size;
		mai.memoryTypeIndex = findMemoryType(req.memoryTypeBits,
			VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
		if (vkAllocateMemory(_Device, &mai, NULL, &_MegaUserBufferMemory) != VK_SUCCESS)
		{
			nlwarning("Vulkan: mega user UBO placeholder allocation failed");
			shutdownMega();
			return false;
		}
		if (vkBindBufferMemory(_Device, _MegaUserBuffer, _MegaUserBufferMemory, 0) != VK_SUCCESS)
		{
			nlwarning("Vulkan: mega user UBO placeholder bind failed");
			shutdownMega();
			return false;
		}
		void *mapped = NULL;
		if (vkMapMemory(_Device, _MegaUserBufferMemory, 0, VK_WHOLE_SIZE, 0, &mapped) != VK_SUCCESS || mapped == NULL)
		{
			nlwarning("Vulkan: mega user UBO placeholder map failed");
			shutdownMega();
			return false;
		}
		memset(mapped, 0, NL_VK_MEGA_USER_BUFFER_SIZE);
	}

	_MegaCameraDirty = true;
	_MegaResourcesReady = true;
	nlinfo("Vulkan: mega shader resources ready; user vertex programs enabled");
	return true;
}

void CDriverVulkan::shutdownMega()
{
	_ActiveUserVP = NULL;
	_NelvpActiveUB = NULL;
	for (uint i = 0; i < UBBindingCount; ++i)
		_BoundUserUB[i] = NULL;
	_MegaResourcesReady = false;
	// A new device gets a fresh compile attempt.
	_MegaVertexShaderFailed = false;
	if (!_Device)
	{
		_UserVPShaders.clear();
		_InsertVPShaders.clear();
		return;
	}
	// Program driver infos may outlive the device; clearing the map before the
	// device dies keeps their destructors from touching destroyed modules.
	for (std::map<uint32, VkShaderModule>::iterator it = _UserVPShaders.begin(); it != _UserVPShaders.end(); ++it)
		if (it->second)
			vkDestroyShaderModule(_Device, it->second, NULL);
	_UserVPShaders.clear();
	for (std::map<uint64, VkShaderModule>::iterator it = _InsertVPShaders.begin(); it != _InsertVPShaders.end(); ++it)
		if (it->second)
			vkDestroyShaderModule(_Device, it->second, NULL);
	_InsertVPShaders.clear();

	for (map<uint32, VkShaderModule>::iterator it = _MegaPixelShaderVariants.begin(); it != _MegaPixelShaderVariants.end(); ++it)
		if (it->second)
			vkDestroyShaderModule(_Device, it->second, NULL);
	_MegaPixelShaderVariants.clear();
	for (map<uint32, VkShaderModule>::iterator it = _WaterPixelShaderVariants.begin(); it != _WaterPixelShaderVariants.end(); ++it)
		if (it->second)
			vkDestroyShaderModule(_Device, it->second, NULL);
	_WaterPixelShaderVariants.clear();
	if (_MegaVertexShader)
	{
		vkDestroyShaderModule(_Device, _MegaVertexShader, NULL);
		_MegaVertexShader = VK_NULL_HANDLE;
	}
	if (_MegaUserBuffer)
	{
		vkDestroyBuffer(_Device, _MegaUserBuffer, NULL);
		_MegaUserBuffer = VK_NULL_HANDLE;
	}
	if (_MegaUserBufferMemory)
	{
		vkFreeMemory(_Device, _MegaUserBufferMemory, NULL);
		_MegaUserBufferMemory = VK_NULL_HANDLE;
	}
	for (uint i = 0; i < MegaDescLayoutCount; ++i)
	{
		if (_MegaPipelineLayouts[i])
		{
			vkDestroyPipelineLayout(_Device, _MegaPipelineLayouts[i], NULL);
			_MegaPipelineLayouts[i] = VK_NULL_HANDLE;
		}
	}
	for (uint i = 0; i < MegaDescLayoutCount; ++i)
	{
		if (_MegaDescriptorSetLayouts[i])
		{
			vkDestroyDescriptorSetLayout(_Device, _MegaDescriptorSetLayouts[i], NULL);
			_MegaDescriptorSetLayouts[i] = VK_NULL_HANDLE;
		}
	}
}

// ---------------------------------------------------------------------------
// Shader sources
// ---------------------------------------------------------------------------

/// Build a complete program from a generated body: keep its #version line on
/// top, inject the builtin UBO declarations, then append the rest. userUBOs is
/// the active vertex program's block map; insert programs declare NlMorph at
/// binding 4 and NlSkeleton at binding 6 through it.
bool assembleMegaSource(const std::string &body,
	const std::map<sint, NLMISC::CSmartPtr<CUniformBufferFormat> > *userUBOs,
	std::string &outSource)
{
	const size_t versionEnd = body.find('\n');
	std::string src = body.substr(0, versionEnd + 1);
	if (userUBOs && !userUBOs->empty())
	{
		bool ok = true;
		src += buildVertexProgramUBOHeaders(*userUBOs, ok);
		if (!ok)
			return false;
	}
	else
	{
		src += "// Builtin UBO blocks (bindings 0-3)\n";
		src += buildVulkanLightTableHeader((sint)NL_VK_MEGA_MAX_LIGHT_TABLE);
		src += VulkanCameraHeader;
		src += VulkanObjectHeader;
		src += VulkanMaterialHeader;
	}
	src += body.substr(versionEnd + 1);
	outSource = src;
	return true;
}

VkShaderModule CDriverVulkan::getMegaVertexShader()
{
	if (_MegaVertexShader != VK_NULL_HANDLE)
		return _MegaVertexShader;
	if (_MegaVertexShaderFailed)
		return VK_NULL_HANDLE;

	std::string body;
	megavkVPGenerate(body, true, NULL, _ShaderClipDistance);
	std::string source;
	if (!assembleMegaSource(body, NULL, source))
	{
		nlwarning("Vulkan: mega vertex program could not be assembled");
		_MegaEnabled = false;
		_MegaVertexShaderFailed = true;
		_GpuSkin = false; // insert VPs need the mega pipeline; let the engine CPU-skin
		return VK_NULL_HANDLE;
	}
	VkShaderModule module = VK_NULL_HANDLE;
	if (!compileShader(source.c_str(), &module, true))
	{
		// Retrying the same compile on every draw would only repeat the failure.
		nlwarning("Vulkan: mega vertex program failed to compile, falling back to the simple shader");
		_MegaEnabled = false;
		_MegaVertexShaderFailed = true;
		_GpuSkin = false;
		return VK_NULL_HANDLE;
	}
	nlinfo("Vulkan: compiled mega vertex program");
	_MegaVertexShader = module;
	return module;
}

VkShaderModule CDriverVulkan::getMegaPixelShader(bool cube, bool specular)
{
	const uint32 key = (cube ? 1u : 0u) | (specular ? 2u : 0u);
	map<uint32, VkShaderModule>::iterator it = _MegaPixelShaderVariants.find(key);
	if (it != _MegaPixelShaderVariants.end())
		return it->second;

	std::string body;
	megavkPPGenerate(body, true, cube, specular);
	std::string source;
	if (!assembleMegaSource(body, NULL, source))
	{
		nlwarning("Vulkan: mega pixel program could not be assembled");
		_MegaEnabled = false;
		_GpuSkin = false;
		_MegaPixelShaderVariants[key] = VK_NULL_HANDLE;
		return VK_NULL_HANDLE;
	}
	VkShaderModule module = VK_NULL_HANDLE;
	if (!compileShader(source.c_str(), &module, false))
	{
		nlwarning("Vulkan: mega pixel program failed to compile, falling back to the simple shader");
		_MegaEnabled = false;
		_GpuSkin = false;
		_MegaPixelShaderVariants[key] = VK_NULL_HANDLE;
		return VK_NULL_HANDLE;
	}
	nlinfo("Vulkan: compiled mega pixel program (cube=%d, specular=%d)", cube ? 1 : 0, specular ? 1 : 0);
	_MegaPixelShaderVariants[key] = module;
	return module;
}

VkShaderModule CDriverVulkan::getWaterPixelShader(bool calcReflectivity, bool diffuse, bool depth)
{
	const uint32 key = (calcReflectivity ? 1u : 0u) | (diffuse ? 2u : 0u) | (depth ? 4u : 0u);
	map<uint32, VkShaderModule>::iterator it = _WaterPixelShaderVariants.find(key);
	if (it != _WaterPixelShaderVariants.end())
		return it->second;

	std::string body;
	watervkPPGenerate(body, calcReflectivity, diffuse, depth);
	std::string source;
	if (!assembleMegaSource(body, NULL, source))
	{
		nlwarning("Vulkan: water pixel program could not be assembled");
		return VK_NULL_HANDLE;
	}
	VkShaderModule module = VK_NULL_HANDLE;
	if (!compileShader(source.c_str(), &module, false))
	{
		nlwarning("Vulkan: water pixel program failed to compile");
		return VK_NULL_HANDLE;
	}
	nlinfo("Vulkan: compiled water pixel program (calcReflectivity=%d, diffuse=%d, depth=%d)",
		calcReflectivity ? 1 : 0, diffuse ? 1 : 0, depth ? 1 : 0);
	_WaterPixelShaderVariants[key] = module;
	return module;
}

// ---------------------------------------------------------------------------
// UBO staging
// ---------------------------------------------------------------------------

/// Bump-map normalisation factor, with the 0.25 scale the GL3 water pass
/// applies (the bump textures store a scaled normal). Non-bump stages
/// contribute a neutral factor of 1.
static float bumpNormalizationFactor(ITexture *tex)
{
	if (!tex || !tex->isBumpMap())
		return 1.f;
	return NLMISC::safe_cast<CTextureBump *>(tex)->getNormalizationFactor();
}

const CCameraUBOData &CDriverVulkan::stageMegaCameraUBO()
{
	if (!_MegaCameraDirty)
		return _MegaCameraData;
	_MegaCameraBlockValid = false;
	_MegaCameraBlockFogBlackValid = false;

	CCameraUBOData &data = _MegaCameraData;
	memset(&data, 0, sizeof(data));

	// The mega shaders expect the full engine view matrix. The engine may hand
	// us a PZB view with the translation in the camera position; using the full
	// matrix with a zero PZB position is equivalent and keeps both drivers on
	// the same data.
	memcpy(data.viewMatrix, _ViewMatrix.get(), 16 * sizeof(float));

	convColor(_FogColor, data.fogColor);
	data.pzbCameraPos[0] = 0.f;
	data.pzbCameraPos[1] = 0.f;
	data.pzbCameraPos[2] = 0.f;
	data.fogDensity = _FogDensity;
	data.fogParams[0] = _FogStart;
	data.fogParams[1] = _FogEnd;
	data.fogMode = (sint32)_FogMode;
	data.clipPlaneMask = clipPlaneMask();
	for (uint i = 0; i < MaxClipPlanes; ++i)
		memcpy(data.clipPlane[i], _ClipPlaneEye[i], 4 * sizeof(float));

	// Camera world position: inverse view translation (used by PPL).
	{
		CMatrix invView = _ViewMatrix;
		invView.invert();
		CVector cwp = invView.getPos();
		data.cameraWorldPos[0] = cwp.x;
		data.cameraWorldPos[1] = cwp.y;
		data.cameraWorldPos[2] = cwp.z;
	}

	// Reflection lookup: map the OpenGL eye-space reflection vector to the
	// world in the OpenGL basis the cube faces are uploaded in, exactly like
	// GL3's updateSpecularTexMtx() (_ChangeBasis * (_ChangeBasis * view)^-1).
	{
		CMatrix viewGL = _ChangeBasis * _ViewMatrix;
		viewGL.setPos(CVector::Null);
		viewGL.invert();
		CMatrix specularTexMtx = _ChangeBasis * viewGL;
		memcpy(data.specularTexMtx, specularTexMtx.get(), 16 * sizeof(float));
	}

	// inv(Projection * ChangeBasis): clip-space -> NeL eye-space, used by
	// converted user vertex programs to rebuild ecPos for fog.
	{
		CMatrix invProjBasis = _GLProjMat * _ChangeBasis;
		invProjBasis.invert();
		memcpy(data.inverseProjectionBasis, invProjBasis.get(), 16 * sizeof(float));
	}

	_MegaCameraDirty = false;
	return _MegaCameraData;
}

void CDriverVulkan::stageMegaLightTableUBO()
{
	// The table is uploaded through the per-frame uniform ring in
	// bindMegaDescriptors(): it is small enough (12 KB) and this keeps it on
	// the same host-visible buffer as the camera/object/material blocks.
	const uint count = _LightTableMode ? std::min(_LightTableSize, (uint)NL_VK_MEGA_MAX_LIGHT_TABLE) : 8;
	for (uint i = 0; i < NL_VK_MEGA_MAX_LIGHT_TABLE; ++i)
	{
		if (i < count && (_LightTableMode ? i < _LightTableSize : _Lights[i].Enabled))
			_MegaLightTableEntries[i] = _LightTableMode ? _LightTable[i].Entry : _Lights[i].Entry;
		else
		{
			memset(&_MegaLightTableEntries[i], 0, sizeof(_MegaLightTableEntries[i]));
			_MegaLightTableEntries[i].mode = -1;
		}
	}
}

void CDriverVulkan::stageMegaObjectUBO(CVertexBuffer &vb, CObjectUBOData &data)
{
	memset(&data, 0, sizeof(data));

	// Same rule as the GL3 driver's drawLightAttenuationInFactors(): the
	// dynamic LightMap light is an entry with the attenuation it is lit with.
	data.attenuationInFactors = (_LightTableMode && _LightTableAttenuationInFactors
		&& !isLightMapDraw()) ? 1 : 0;

	// Matrices
	CMatrix mvp = _ProjChangeBasis * _ModelViewMatrix;
	memcpy(data.modelViewProjection, mvp.get(), 16 * sizeof(float));
	memcpy(data.modelView, _ModelViewMatrix.get(), 16 * sizeof(float));

	// NormalMatrix (3x3 -> std140 mat3 = 3 columns of vec4, padded)
	const float *mv = _ModelViewMatrix.get();
	data.normalMatrix[0] = mv[0];
	data.normalMatrix[1] = mv[1];
	data.normalMatrix[2] = mv[2];
	data.normalMatrix[3] = 0.f;
	data.normalMatrix[4] = mv[4];
	data.normalMatrix[5] = mv[5];
	data.normalMatrix[6] = mv[6];
	data.normalMatrix[7] = 0.f;
	data.normalMatrix[8] = mv[8];
	data.normalMatrix[9] = mv[9];
	data.normalMatrix[10] = mv[10];
	data.normalMatrix[11] = 0.f;

	// Light indices and factors (packed into ivec4 / vec4)
	for (uint i = 0; i < 8; ++i)
	{
		sint32 lightIdx;
		float lightFactor;
		if (_LightTableMode)
		{
			lightIdx = (sint32)_LightIndices[i];
			lightFactor = (float)(_LightFactors[i] + (_LightFactors[i] >> 7)) / 256.f;
		}
		else
		{
			lightIdx = (i < 8 && _Lights[i].Enabled) ? (sint32)i : -1;
			lightFactor = 1.f;
		}
		if (i < 4)
		{
			data.lightIndices01[i] = lightIdx;
			data.lightFactors01[i] = lightFactor;
		}
		else
		{
			data.lightIndices45[i - 4] = lightIdx;
			data.lightFactors45[i - 4] = lightFactor;
		}
	}

	// Static lightmapped geometry: GL3's setupLightMapDynamicLighting() gives
	// these vertices only the engine's dynamic light (the player torch), or no
	// light at all, never the scene's lights: the lightmap already contains
	// them. Entry 0 of the dedicated table bound for these draws holds the
	// dynamic light (see bindMegaDescriptors()).
	if (isLightMapDraw())
	{
		const sint32 dynIndex = _LightMapDynamicLightEnabled ? 0 : -1;
		for (uint i = 0; i < 4; ++i)
		{
			data.lightIndices01[i] = (i == 0) ? dynIndex : -1;
			data.lightFactors01[i] = (i == 0 && dynIndex >= 0) ? 1.f : 0.f;
			data.lightIndices45[i] = -1;
			data.lightFactors45[i] = 0.f;
		}
	}

	// Self illumination (ambient + per-light ambient, modulated by the material
	// ambient, plus the material emissive)
	const CMaterial &mat = *_CurrentMaterial;
	SMaterialStateCache &entry = _MaterialStateCache[materialStateCacheSlot(mat)];
	const bool cacheMatch = entry.Material == &mat;
	SMaterialObjectState fallback;
	const SMaterialObjectState *state;
	if (cacheMatch)
		state = &entry.Object;
	else
	{
		// Defensive fallback: updateMaterialState() normally populated the
		// entry before any mega draw.
		deriveMaterialObjectState(mat, fallback);
		state = &fallback;
	}
	CRGBAF selfIllumination(_AmbientColor);
	if (_LightTableMode)
		selfIllumination += CRGBAF(_ObjectAmbient);
	else
		for (uint i = 0; i < 8; ++i)
			if (_Lights[i].Enabled)
				selfIllumination += CRGBAF(_Lights[i].Ambient);
	selfIllumination *= state->Ambient;
	if (state->AddEmissive)
		selfIllumination += state->Emissive;
	data.selfIllumination[0] = selfIllumination.R;
	data.selfIllumination[1] = selfIllumination.G;
	data.selfIllumination[2] = selfIllumination.B;
	data.selfIllumination[3] = 0.f;

	// UV routing (from the vertex buffer, with the driver stage -> UV mapping)
	const uint8 *uvRouting = vb.getUVRouting();
	for (uint i = 0; i < IDRV_MAT_MAXTEXTURES; ++i)
	{
		uint8 route = uvRouting ? uvRouting[i] : (uint8)i;
		if (_MappedUV[i] < IDRV_MAT_MAXTEXTURES)
			route = _MappedUV[i];
		data.uvRouting[i] = (sint32)route;
	}

	// LightMap draws with real lightmaps sample the lightmap with UV1 and the
	// diffuse texture with UV0, like the GL2 driver. Restrict this to materials
	// that actually have a lightmap: the LightMap shader is also used by
	// unlightmapped character/NPC materials, which must keep their own routing.
	if (isLightMapDraw() && _NLightMaps > 0)
	{
		data.uvRouting[0] = 0;
		data.uvRouting[1] = 1;
	}

	// Texture coordinate generation, same mode values as the GL3 driver. The
	// shadow receiver is the main user: it draws terrain triangles with no UVs
	// and projects the shadow map through the stage's user texture matrix.
	// Modes and vertex-format bits are material-derived and cached.
	for (uint i = 0; i < IDRV_MAT_MAXTEXTURES; ++i)
		data.texGenMode[i] = state->TexGenMode[i];

	// Render-target textures are stored top-down, while NeL texture coordinates
	// have V = 0 at the bottom. Tell the pixel program which stages to flip.
	// This covers every target, CTextureMem ones (shadow maps and their blur
	// textures, clouds) included: they are rendered through the same GL-like
	// viewport, so they are stored top-down too.
	// Stages 0..3 are material-derived and cached; stages 4..7 depend on the
	// textures currently staged for the pass.
	data.rtFlipMask = state->RtFlipMask;
	// LightMap passes can bind their base texture on stages 4..7; these have
	// no ITexture slot on CMaterial, but a render target has a framebuffer.
	for (uint i = IDRV_MAT_MAXTEXTURES; i < NL_VK_MEGA_SAMPLER_COUNT; ++i)
	{
		const CTextureVulkan *tex = _StageTextures[i];
		if (tex && tex->Framebuffer != VK_NULL_HANDLE)
			data.rtFlipMask |= (1 << i);
	}

	if (cacheMatch)
	{
		data.lighting = entry.Lighting ? 1 : 0;
		data.vertexColorLighted = entry.LightedVertexColor ? 1 : 0;
	}
	else
	{
		data.lighting = mat.isLighted() ? 1 : 0;
		data.vertexColorLighted = (mat.getFlags() & IDRV_MAT_LIGHTED_VERTEX_COLOR) ? 1 : 0;
	}
	// The pixel program samples texCoordN for a stage only when the matching
	// vertex-format bit is set. Generated coordinates have no vertex attribute,
	// and a user vertex program can write texCoordN varyings the vertex buffer
	// does not describe (bloom's blur writes four offset coordinates), so both
	// sources are added to the buffer format here. GL3 does the same for texgen.
	// The vertex program separately has the raw VB format to distinguish a
	// bound attribute from a generated coordinate when choosing attribute
	// defaults (Vulkan has no GL default attribute value).
	data.vertexBufferFormat = (sint32)vb.getVertexFormat();
	uint16 vertexFormat = vb.getVertexFormat();
	vertexFormat |= state->TexGenVertexBits;
	if (_ActiveUserVP && _ActiveUserVP->WrittenTexCoords)
		vertexFormat |= _ActiveUserVP->WrittenTexCoords;
	data.vertexFormat = (sint32)vertexFormat;
	// Per-pixel lights need world-space position and normal; the vertex program
	// emits them when these flags are set (same contract as the GL3 driver).
	data.worldSpaceNormal = _NumPerPixelLights > 0 ? 1 : 0;
	data.worldSpacePosition = _NumPerPixelLights > 0 ? 1 : 0;
	data.numPerPixelLights = (sint32)_NumPerPixelLights;
	// Fog is enabled per draw from the engine state. Both paths (the mega
	// programs and the simple generated shader) use the same camera fog data
	// and eye-space depth, so they render identical fog.
	data.fogEnabled = _FogEnabled ? 1 : 0;
	if (_MegaPassOverrideActive)
	{
		// LightMap pass override, same contract as the GL3 driver: self
		// illumination carries the pass' LMC ambient, and the dynamic light is
		// only added in the first pass.
		memcpy(data.selfIllumination, _MegaPassSelfIllumination, sizeof(data.selfIllumination));
		if (_MegaPassZeroLightFactors)
		{
			memset(data.lightFactors01, 0, sizeof(data.lightFactors01));
			memset(data.lightFactors45, 0, sizeof(data.lightFactors45));
		}
		data.lighting = 1;
		data.vertexColorLighted = 0;
	}
}

void CDriverVulkan::stageMegaMaterialUBO(CMaterial &mat, CMaterialUBOData &data, uint32 textureActive)
{
	SMaterialStateCache &entry = _MaterialStateCache[materialStateCacheSlot(mat)];
	if (entry.Material == &mat)
	{
		// The static template is built once per material and only rebuilt after
		// a cache miss or a user texture matrix change detected in
		// updateMaterialState().
		if (!entry.MaterialUBOValid)
		{
			buildStaticMaterialUBO(mat, entry.MaterialUBO);
			entry.MaterialUBOValid = 1;
			entry.MaterialUBOOffsetValid = 0;
		}
		memcpy(&data, &entry.MaterialUBO, sizeof(data));
	}
	else
	{
		// Defensive fallback: updateMaterialState() normally populated the
		// cache entry before the mega path stages this draw.
		buildStaticMaterialUBO(mat, data);
	}

	data.nlTextureActive = (sint32)textureActive;

	if (_MegaPassOverrideActive)
	{
		// Per-pass material overrides for LightMap, mirroring GL3's
		// MaterialUBO slots: no material diffuse/specular colour, the lightmap
		// factors live in constant[0..7], and texture matrices are identity.
		data.materialDiffuse[0] = _MegaPassDiffuse;
		data.materialDiffuse[1] = _MegaPassDiffuse;
		data.materialDiffuse[2] = _MegaPassDiffuse;
		data.materialDiffuse[3] = 1.f;
		memset(data.materialSpecular, 0, sizeof(data.materialSpecular));
		data.nlLightMapScale = _MegaPassLightMapScale;
		memcpy(data.constant, _MegaPassConstants, sizeof(data.constant));
		for (uint stage = 0; stage < IDRV_MAT_MAXTEXTURES; ++stage)
			memcpy(data.texMatrix[stage], CMatrix::Identity.get(), 16 * sizeof(float));
	}
}

uint32 CDriverVulkan::allocUniformBlock(const void *data, uint32 size)
{
	uint32 align = _DeviceProps.limits.minUniformBufferOffsetAlignment;
	if (align < 16)
		align = 16;
	uint32 offset = (_UniformRingOffset + align - 1) & ~(align - 1);
	if ((uint64)offset + size > (uint64)_UniformRingFrameBase + _UniformRingHalf)
	{
		// Wrapping would overwrite blocks already referenced by the command
		// buffer being recorded. Grow instead; the old buffer stays alive until
		// the next frame boundary (see growUniformRing()).
		if (!growUniformRing(size))
			return 0xFFFFFFFF;
		offset = (_UniformRingOffset + align - 1) & ~(align - 1);
	}
	if (data)
		memcpy((uint8 *)_UniformRingMapped + offset, data, size);
	_UniformRingOffset = offset + size;
	const uint64 used = (uint64)(_UniformRingOffset - _UniformRingFrameBase);
	if (used > _UniformRingFramePeak)
		_UniformRingFramePeak = used;
	return offset;
}

/// Reserve room in this frame's uniform ring half for `bytes` more, spread over
/// `blocks` allocations, growing the ring once if it does not fit.
/// allocUniformBlock() grows on demand, but a growth between two of the mega
/// path's per-draw blocks would put the first in the old buffer and the rest in
/// the new one: the four blocks are bound as one group with their own offsets,
/// so they cannot straddle two rings (the draw would read a zero
/// camera/light table/object/material). Reserving the whole group first makes
/// that impossible, and grows at most once per group.
bool CDriverVulkan::reserveUniformBlock(uint32 bytes, uint32 blocks)
{
	// allocUniformBlock() aligns every block start, so the span the group can
	// occupy is `bytes` plus one alignment gap per block.
	uint32 align = _DeviceProps.limits.minUniformBufferOffsetAlignment;
	if (align < 16)
		align = 16;
	const uint64 span = (uint64)bytes + (uint64)blocks * align;
	const uint64 required = (uint64)_UniformRingOffset + span;
	if (required <= (uint64)_UniformRingFrameBase + _UniformRingHalf)
		return true;
	// The new ring's half is at least twice `required` (see nextRingSize()).
	return growUniformRing((uint32)span);
}

bool CDriverVulkan::createUniformRing(uint32 size)
{
	VkBufferCreateInfo bci;
	memset(&bci, 0, sizeof(bci));
	bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
	bci.size = size;
	bci.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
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

	if (_UniformRing)
		deferDestroyBuffer(_UniformRing, _UniformRingMemory);
	_UniformRing = buffer;
	_UniformRingMemory = memory;
	_UniformRingMapped = mapped;
	_UniformRingSize = size;
	_UniformRingHalf = size / 2;
	_UniformRingFrameBase = _FrameIndex * _UniformRingHalf;
	_UniformRingOffset = _UniformRingFrameBase;
	++_UniformRingGeneration;
	// Cached user-block offsets referred to the old buffer.
	memset(_UserUBStageCache, 0, sizeof(_UserUBStageCache));
	memset(_UserUBStageSize, 0, sizeof(_UserUBStageSize));
	// The frame's light table/camera blocks lived in the old buffer too.
	_MegaLightTableValid = false;
	_MegaLightMapDynTableValid = false;
	_MegaCameraBlockValid = false;
	_MegaCameraBlockFogBlackValid = false;
	// Cached mega descriptor sets reference the old ring buffer; they must not
	// be reused with offsets into the new ring, nor may cached material UBO
	// offsets from the previous ring generation.
	invalidateMegaDescriptorCache();
	_UniformRingIdleFrames = 0;
	_UniformRingIdlePeak = 0;
	return true;
}

bool CDriverVulkan::growUniformRing(uint32 required)
{
	// Capped and 64-bit, like the vertex/index rings: a 2 GiB ring used to
	// overflow the doubling loop and hang the client (see nextRingSize()).
	const uint32 newSize = nextRingSize(_UniformRingSize, 4u * 1024u * 1024u, required, NL_VK_UNIFORM_RING_MAX);
	if (newSize == 0)
	{
		nlwarning("Vulkan: uniform ring would exceed %u MiB for a %u-byte upload (ring %u MiB)",
			NL_VK_UNIFORM_RING_MAX / (1024u * 1024u), required, _UniformRingSize / (1024u * 1024u));
		return false;
	}
	if (!createUniformRing(newSize))
		return false;
	nlinfo("Vulkan: uniform ring grown to %u bytes", newSize);
	return true;
}

// ---------------------------------------------------------------------------
// Per-draw descriptor set
// ---------------------------------------------------------------------------


template <typename T>
static uint64 vkHandleHashValue(T handle)
{
	uint64 value = 0;
	memcpy(&value, &handle, sizeof(handle));
	return value;
}

void CDriverVulkan::invalidateMegaDescriptorCache()
{
	++_MegaDescCacheGeneration;
	if (_MegaDescCacheGeneration == 0)
	{
		_MegaDescCacheGeneration = 1;
		for (size_t i = 0; i < _MegaDescSetCache.size(); ++i)
		{
			_MegaDescSetCache[i].Generation = 0;
			_MegaDescSetCache[i].Set = VK_NULL_HANDLE;
		}
	}
	if (_MegaDescCachePool != VK_NULL_HANDLE)
	{
		_PendingDescriptorPoolDestroy.push_back(std::make_pair(_SwapBufferCounter, _MegaDescCachePool));
		_MegaDescCachePool = VK_NULL_HANDLE;
		_MegaDescCachePoolSets = 0;
	}
}

void CDriverVulkan::purgeMegaDescCacheView(VkImageView view)
{
	if (view == VK_NULL_HANDLE || _MegaDescSetCache.empty())
		return;
	for (size_t idx = 0; idx < _MegaDescSetCache.size(); ++idx)
	{
		SMegaDescCacheEntry &e = _MegaDescSetCache[idx];
		if (e.Generation != _MegaDescCacheGeneration || e.Set == VK_NULL_HANDLE)
			continue;
		for (uint i = 0; i < NL_VK_MEGA_SAMPLER_COUNT; ++i)
		{
			if (e.Key.Views[i] == view)
			{
				// The texture is destroyed at a frame-safe point (deferred
				// three frames, or after vkDeviceWaitIdle), so its cached
				// sets are no longer referenced by an in-flight command buffer.
				if (_MegaDescCachePool != VK_NULL_HANDLE)
					vkFreeDescriptorSets(_Device, _MegaDescCachePool, 1, &e.Set);
				e.Generation = 0;
				e.Set = VK_NULL_HANDLE;
				break;
			}
		}
	}
}

bool CDriverVulkan::bindMegaDescriptors(VkCommandBuffer cmd, CVertexBuffer &vb, EMegaDescLayout layout)
{
	if (!_CurrentMaterial)
		return false;
	const uint dynamicBindingCount = megaDescLayoutUbCount(layout);
	const VkDescriptorSetLayout descriptorSetLayout = _MegaDescriptorSetLayouts[layout];
	const VkPipelineLayout pipelineLayout = _MegaPipelineLayouts[layout];
	if (descriptorSetLayout == VK_NULL_HANDLE || pipelineLayout == VK_NULL_HANDLE)
		return false;

	CObjectUBOData objectData;
	stageMegaObjectUBO(vb, objectData);
	// The light table is scene state, not per-object: stage it once per frame
	// (or after a light change) instead of copying 12 KiB for every mega draw.
	// LightMap draws with an engine dynamic light bind a dedicated table that
	// holds only that light: their vertices must not see the scene lights.
	const bool lightMapDyn = isLightMapDraw() && _LightMapDynamicLightEnabled;
	const uint32 lightTableBytes = NL_VK_MEGA_MAX_LIGHT_TABLE * sizeof(CLightTableUBOEntry);

	// The four per-draw blocks are bound as one group with their own offsets, so
	// they must not straddle a ring growth: reserve the whole group (light
	// table included) before any of them is allocated. A growth here also
	// clears _MegaLightTableValid, which is why the light table is staged after
	// this point - it then lands in the ring the offsets refer to.
	const bool waterBlock = layout == MegaDescLayoutFull && _WaterPPVariant != 0;
	if (!reserveUniformBlock(lightTableBytes + sizeof(CCameraUBOData) +
		sizeof(CObjectUBOData) + sizeof(CMaterialUBOData) +
		(waterBlock ? sizeof(CWaterUBOData) : 0), waterBlock ? 6 : 5))
		return false;
	const VkBuffer ring = _UniformRing;
	if (lightMapDyn)
	{
		if (!_MegaLightMapDynTableValid)
		{
			CLightTableUBOEntry entries[NL_VK_MEGA_MAX_LIGHT_TABLE];
			for (uint i = 0; i < NL_VK_MEGA_MAX_LIGHT_TABLE; ++i)
			{
				memset(&entries[i], 0, sizeof(entries[i]));
				entries[i].mode = -1;
			}
			entries[0] = _LightMapDynLightEntry;
			_MegaLightMapDynTableOffset = allocUniformBlock(entries, sizeof(entries));
			if (_MegaLightMapDynTableOffset == 0xFFFFFFFF)
				return false;
			_MegaLightMapDynTableValid = true;
		}
	}
	else if (!_MegaLightTableValid)
	{
		stageMegaLightTableUBO();
		_MegaLightTableOffset = allocUniformBlock(_MegaLightTableEntries, sizeof(_MegaLightTableEntries));
		if (_MegaLightTableOffset == 0xFFFFFFFF)
			return false;
		_MegaLightTableValid = true;
	}
	const bool fogBlack = _MegaPassFogBlack || _FogColorOverrideBlack;
	uint32 &cameraOffset = fogBlack ? _MegaCameraBlockFogBlackOffset : _MegaCameraBlockOffset;
	bool &cameraValid = fogBlack ? _MegaCameraBlockFogBlackValid : _MegaCameraBlockValid;
	// The camera can change inside a frame (water reflection frustum, clip
	// planes, fog, shadow passes); _MegaCameraDirty makes the cached offset
	// stale even when this frame already staged the camera once.
	if (!cameraValid || _MegaCameraDirty)
	{
		CCameraUBOData cameraData = stageMegaCameraUBO();
		if (fogBlack)
		{
			// Additive passes must not add fog again: LightMap passes > 0 and any
			// additive-blended materials get a black fog colour (GL3 behaviour).
			cameraData.fogColor[0] = 0.f;
			cameraData.fogColor[1] = 0.f;
			cameraData.fogColor[2] = 0.f;
		}
		cameraOffset = allocUniformBlock(&cameraData, sizeof(cameraData));
		cameraValid = true;
	}
	const uint32 lightTableOffset = lightMapDyn ? _MegaLightMapDynTableOffset : _MegaLightTableOffset;
	const uint32 objectOffset = allocUniformBlock(&objectData, sizeof(objectData));
	// Repeated draws of the same material in one frame reuse the material block
	// already staged in this frame's ring half. The key is the material cache
	// entry, the ring generation (bumped on any ring replacement), the frame and
	// the active texture mask that stageMegaMaterialUBO() writes into
	// nlTextureActive. Multipass overrides change the block per pass and bypass
	// this cache.
	uint32 materialOffset = 0xFFFFFFFF;
	{
		SMaterialStateCache &materialEntry = _MaterialStateCache[materialStateCacheSlot(*_CurrentMaterial)];
		uint32 textureActive = 0;
		for (uint stage = 0; stage < NL_VK_MEGA_SAMPLER_COUNT; ++stage)
		{
			if (_StageTextures[stage])
				textureActive |= (1u << stage);
		}
		const uint32 ringGeneration = _UniformRingGeneration;
		const bool materialHit = !_MegaPassOverrideActive &&
			materialEntry.Material == _CurrentMaterial &&
			materialEntry.MaterialUBOValid && materialEntry.MaterialUBOOffsetValid &&
			materialEntry.MaterialUBOOffsetFrame == _SwapBufferCounter &&
			materialEntry.MaterialUBOOffsetGeneration == ringGeneration &&
			materialEntry.MaterialUBOOffsetTextureMask == textureActive;
		if (_StatsEnabled)
		{
			if (materialHit)
				++_StatsMaterialUBOCacheHits;
			else
				++_StatsMaterialUBOCacheMisses;
		}
		if (materialHit)
		{
			materialOffset = materialEntry.MaterialUBOOffset;
		}
		else
		{
			CMaterialUBOData materialData;
			stageMegaMaterialUBO(*_CurrentMaterial, materialData, textureActive);
			materialOffset = allocUniformBlock(&materialData, sizeof(materialData));
			if (materialOffset != 0xFFFFFFFF && !_MegaPassOverrideActive &&
				_UniformRing == ring && _UniformRingGeneration == ringGeneration &&
				materialEntry.Material == _CurrentMaterial && materialEntry.MaterialUBOValid)
			{
				materialEntry.MaterialUBOOffset = materialOffset;
				materialEntry.MaterialUBOOffsetFrame = _SwapBufferCounter;
				materialEntry.MaterialUBOOffsetGeneration = ringGeneration;
				materialEntry.MaterialUBOOffsetTextureMask = textureActive;
				materialEntry.MaterialUBOOffsetValid = 1;
			}
		}
	}
	if (cameraOffset == 0xFFFFFFFF || lightTableOffset == 0xFFFFFFFF ||
		objectOffset == 0xFFFFFFFF || materialOffset == 0xFFFFFFFF)
	{
		nlwarning("Vulkan: mega uniform ring exhausted");
		return false;
	}

	// reserveUniformBlock() made room for all of them, so none of these four
	// allocations could have grown the ring: they are all in `ring`. Check it
	// rather than assume it - nlassert() is compiled out (types_nl.h defines
	// NL_NO_ASSERT unconditionally) and a growth here would leave the bindings
	// pointing at the new ring with offsets from the old one, so the draw would
	// read a zero camera/light table/object/material.
	if (_UniformRing != ring)
	{
		static bool warned = false;
		if (!warned)
		{
			warned = true;
			nlwarning("Vulkan: mega uniform ring grew inside the per-draw group; dropping the draw");
		}
		return false;
	}

	// Bindings 0-6 are all dynamic-offset uniform buffers:
	// 0 camera, 1 light table, 2 object, 3 material, 4 user vertex block,
	// 5 user pixel block (or the water block), 6 skeleton. Offsets are passed
	// at bind time, so a descriptor set depends only on its layout variant, its
	// sampler views and the buffers/ranges of the user bindings it contains.
	// Only the bindings in the selected layout are staged, written and bound.
	VkDescriptorBufferInfo bufferInfos[7];
	const VkDeviceSize dynRanges[4] = {
		sizeof(CCameraUBOData), (VkDeviceSize)lightTableBytes,
		sizeof(CObjectUBOData), sizeof(CMaterialUBOData)
	};
	uint32 dynOffsets[7] = { cameraOffset, lightTableOffset, objectOffset, materialOffset, 0, 0, 0 };
	for (uint i = 0; i < 4; ++i)
	{
		bufferInfos[i].buffer = ring;
		bufferInfos[i].offset = 0;
		bufferInfos[i].range = dynRanges[i];
	}
	// Placeholder descriptors for bindings 4-6 keep the Full layout valid when
	// no active program uses that block. An active program's stageUserUB()
	// overwrites the relevant entries below.
	for (uint i = 4; i < 7; ++i)
	{
		bufferInfos[i].buffer = _MegaUserBuffer;
		bufferInfos[i].offset = 0;
		bufferInfos[i].range = NL_VK_MEGA_USER_BUFFER_SIZE;
	}
	// A water draw stages the bump-map normalisation its pixel program reads
	// at the user pixel program binding (GL3 binds the same data as NlWater).
	// WaterPP selects the Full layout because the water VP also uses binding 4.
	if (layout == MegaDescLayoutFull && _WaterPPVariant != 0)
	{
		CWaterUBOData waterData;
		memset(&waterData, 0, sizeof(waterData));
		// GL3 scales bump 0 by 0.25 and bump 1 not at all (the first map is
		// the height field, the second the detail normal). Applying 0.25 to
		// both made the detail perturbation 4x weaker than GL3, which left
		// the coarse per-vertex envmap steps of the water screen grid visible.
		// Keep GL3's non-bump default (1) too, not 0.25 * 1.
		ITexture *bump0 = _CurrentMaterial->getTexture(0);
		ITexture *bump1 = _CurrentMaterial->getTexture(1);
		const float factor0 = (bump0 && bump0->isBumpMap())
			? 0.25f * bumpNormalizationFactor(bump0) : 1.f;
		const float factor1 = (bump1 && bump1->isBumpMap())
			? bumpNormalizationFactor(bump1) : 1.f;
		waterData.bump0ScaleBias[0] = 2.f * factor0;
		waterData.bump0ScaleBias[1] = -factor0;
		waterData.bump1ScaleBias[0] = 2.f * factor1;
		waterData.bump1ScaleBias[1] = -factor1;
		if (_CurrentMaterial)
		{
			const float *deltaH = _CurrentMaterial->getWaterReflectionDeltaH();
			waterData.reflDeltaH[0] = deltaH[0];
			waterData.reflDeltaH[1] = deltaH[1];
			waterData.reflDeltaH[2] = deltaH[2];
			waterData.reflDepth[0] = _CurrentMaterial->getWaterReflectionNear();
			waterData.reflDepth[1] = _CurrentMaterial->getWaterReflectionFar();
			waterData.reflDepth[2] = _CurrentMaterial->isWaterReflectionDepthActive() ? 1.f : 0.f;
		}
		const uint32 waterOffset = allocUniformBlock(&waterData, sizeof(waterData));
		if (waterOffset == 0xFFFFFFFF)
			return false;
		bufferInfos[5].buffer = _UniformRing;
		bufferInfos[5].offset = 0;
		bufferInfos[5].range = sizeof(waterData);
		dynOffsets[5] = waterOffset;
	}
	// The user vertex program reads its own block at binding 4: the
	// NlNelvpConstants registers for a converted nelvp program, or the UBO the
	// engine bound for a GLSL program. glsl3vi insert programs also read the
	// skeleton bones at binding 6 (bound once per skeleton before the draws).
	// A user pixel program reads its own block at binding 5 (FXAA's NlFXAA).
	if (dynamicBindingCount > NL_VK_MEGA_BINDING_USER_VERTEX_PROGRAM &&
		_ActiveUserVP && !stageUserUB(UBBindingVertexProgram, bufferInfos[4]))
		return false;
	if (dynamicBindingCount > NL_VK_MEGA_BINDING_USER_VERTEX_PROGRAM && _ActiveUserVP)
	{
		dynOffsets[4] = (uint32)bufferInfos[4].offset;
		bufferInfos[4].offset = 0;
	}
	if (dynamicBindingCount > NL_VK_MEGA_BINDING_USER_PIXEL_PROGRAM &&
		_ActiveUserPP && !stageUserUB(UBBindingPixelProgram, bufferInfos[5]))
		return false;
	if (dynamicBindingCount > NL_VK_MEGA_BINDING_USER_PIXEL_PROGRAM && _ActiveUserPP)
	{
		dynOffsets[5] = (uint32)bufferInfos[5].offset;
		bufferInfos[5].offset = 0;
	}
	if (dynamicBindingCount > NL_VK_MEGA_BINDING_USER_SKELETON &&
		_ActiveUserVP && _ActiveUserVP->IsInsertProgram)
	{
		if (!stageUserUB(UBBindingSkeleton, bufferInfos[6]))
			return false;
		dynOffsets[6] = (uint32)bufferInfos[6].offset;
		bufferInfos[6].offset = 0;
	}
	if (_ActiveUserVP && !_ActiveUserVP->FirstDrawLogged)
	{
		_ActiveUserVP->FirstDrawLogged = true;
		nlinfo("Vulkan: first draw with user vertex program '%s' (vb format 0x%x, shader %d, texture0 %p)",
			_ActiveUserVP->DisplayName.c_str(), vb.getVertexFormat(),
			(int)_CurrentMaterial->getShader(), (void *)_StageTextures[0]);
	}
	// Stage 1 is declared samplerCube by the mega pixel program when the
	// material's reflection texture is a cube map: a missing image there needs
	// a cube view, not the white 2D fallback.
	ITexture *stage1Tex = _CurrentMaterial->getTexture(1);
	const bool cubeStage1 = stage1Tex && stage1Tex->isTextureCube() &&
		_StageTextures[1] && _StageTextures[1]->Cube;
	VkDescriptorImageInfo imageInfos[NL_VK_MEGA_SAMPLER_COUNT];
	SMegaDescCacheKey descKey;
	descKey.Layout = layout;
	uint64 descHash = 1469598103934665603ull;
	descHash = (descHash ^ (uint64)descKey.Layout) * 1099511628211ull;
	const bool waterDepth = (_WaterPPVariant & 8u) != 0;
	for (uint stage = 0; stage < NL_VK_MEGA_SAMPLER_COUNT; ++stage)
	{
		CTextureVulkan *tex = _StageTextures[stage];
		imageInfos[stage].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
		const bool cubeStage = cubeStage1 && stage == 1;
		if (!tex && cubeStage && getWhiteCubeTexture() == VK_NULL_HANDLE)
			return false;
		if (stage == 4 && waterDepth && _StageTextures[2] && _StageTextures[2]->DepthView != VK_NULL_HANDLE)
		{
			// Water depth-weighted re-aim: sample the reflection target's
			// dedicated depth attachment through the free stage 4 sampler.
			imageInfos[stage].imageView = _StageTextures[2]->DepthView;
			imageInfos[stage].sampler = _StageTextures[2]->DepthSampler
				? _StageTextures[2]->DepthSampler : _WhiteTexture.Sampler;
		}
		else if (tex && tex->Cube && !cubeStage)
		{
			// A cube view cannot be bound to a sampler2D. This only happens on
			// the forced mega path (an insert VP material with a real cube on
			// a non-reflection stage); bind the white 2D fallback for that
			// stage so the skinned draw still renders coherently.
			imageInfos[stage].imageView = getWhiteTexture();
			imageInfos[stage].sampler = _WhiteTexture.Sampler;
		}
		else
		{
			imageInfos[stage].imageView = tex ? tex->View : (cubeStage ? _WhiteCubeTexture.View : getWhiteTexture());
			imageInfos[stage].sampler = tex ? tex->Sampler : (cubeStage ? _WhiteCubeTexture.Sampler : _WhiteTexture.Sampler);
		}
		descKey.Views[stage] = imageInfos[stage].imageView;
		descKey.Samplers[stage] = imageInfos[stage].sampler;
		descHash = (descHash ^ vkHandleHashValue(descKey.Views[stage])) * 1099511628211ull;
		descHash = (descHash ^ vkHandleHashValue(descKey.Samplers[stage])) * 1099511628211ull;
	}
	// Only the user bindings present in this layout are part of the key; the
	// constructor zeroed the rest, so a Compact/UserVP key can never alias a
	// Full key that happens to share its samplers.
	for (uint i = 0; i < 3; ++i)
	{
		if (NL_VK_MEGA_BINDING_USER_VERTEX_PROGRAM + i >= dynamicBindingCount)
			continue;
		descKey.UBBuffers[i] = bufferInfos[4 + i].buffer;
		descKey.UBRanges[i] = (uint32)bufferInfos[4 + i].range;
		descHash = (descHash ^ vkHandleHashValue(descKey.UBBuffers[i])) * 1099511628211ull;
		descHash = (descHash ^ (uint64)descKey.UBRanges[i]) * 1099511628211ull;
	}
	// A draw whose staging grew the uniform ring has bindings 0-3 in the old
	// ring and binding 5 in the new one. It is valid for this frame, but its
	// descriptor set must not be cached under a sampler-only key.
	const bool cacheable = (_UniformRing == ring);
	VkDescriptorSet descriptorSet = VK_NULL_HANDLE;
	size_t descInsertSlot = 0;
	bool descInsert = false;
	if (cacheable)
	{
		// Bounded open-addressed probe. Slots from an older generation and
		// slots whose set was freed by purgeMegaDescCacheView() are reusable,
		// but they are holes, not the end of the chain: remember the first
		// reusable slot and keep probing so a matching key farther along a
		// collision chain (including across table wraparound) is still found
		// instead of being duplicated.
		const size_t mask = _MegaDescSetCache.size() - 1;
		size_t idx = (size_t)descHash & mask;
		for (uint probe = 0; probe < 16; ++probe, idx = (idx + 1) & mask)
		{
			SMegaDescCacheEntry &e = _MegaDescSetCache[idx];
			if (e.Generation != _MegaDescCacheGeneration || e.Set == VK_NULL_HANDLE)
			{
				if (!descInsert)
				{
					descInsertSlot = idx;
					descInsert = true;
				}
				continue;
			}
			if (e.Hash == descHash && e.Key == descKey)
			{
				descriptorSet = e.Set;
				break;
			}
		}
	}
	if (descriptorSet == VK_NULL_HANDLE)
	{
		if (descInsert)
		{
			if (_MegaDescCachePool == VK_NULL_HANDLE)
			{
				if (!createMegaDescriptorCachePool(_MegaDescCachePoolHint ? _MegaDescCachePoolHint : 8192u))
					return false;
			}
			descriptorSet = allocDescriptorSetFromPool(_MegaDescCachePool, descriptorSetLayout);
			if (descriptorSet == VK_NULL_HANDLE)
			{
				// The persistent pool filled up: retire it and start a larger
				// one with a fresh cache instead of dropping draws.
				const uint32 nextSets = _MegaDescCachePoolSets ? std::min(_MegaDescCachePoolSets * 2, 65536u) : 8192u;
				invalidateMegaDescriptorCache();
				if (!createMegaDescriptorCachePool(nextSets))
					return false;
				descriptorSet = allocDescriptorSetFromPool(_MegaDescCachePool, descriptorSetLayout);
				descInsertSlot = (size_t)descHash & (_MegaDescSetCache.size() - 1);
			}
		}
		else
			descriptorSet = allocDescriptorSet(descriptorSetLayout);
		if (descriptorSet == VK_NULL_HANDLE)
			return false;
		if (_StatsEnabled)
			++_StatsDescriptorSets;
		VkWriteDescriptorSet writes[15];
		memset(writes, 0, sizeof(writes));
		uint writeCount = 0;
		// Write exactly the bindings declared by the selected layout.
		for (uint i = 0; i < dynamicBindingCount; ++i)
		{
			writes[writeCount].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			writes[writeCount].dstSet = descriptorSet;
			writes[writeCount].dstBinding = i;
			writes[writeCount].descriptorCount = 1;
			writes[writeCount].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
			writes[writeCount].pBufferInfo = &bufferInfos[i];
			++writeCount;
		}
		for (uint i = 0; i < NL_VK_MEGA_SAMPLER_COUNT; ++i)
		{
			writes[writeCount].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			writes[writeCount].dstSet = descriptorSet;
			writes[writeCount].dstBinding = NL_VK_MEGA_BINDING_SAMPLER_BASE + i;
			writes[writeCount].descriptorCount = 1;
			writes[writeCount].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
			writes[writeCount].pImageInfo = &imageInfos[i];
			++writeCount;
		}
		if (_StatsEnabled)
			_StatsMegaDescWrites += writeCount;
		vkUpdateDescriptorSets(_Device, writeCount, writes, 0, NULL);
		if (descInsert)
		{
			SMegaDescCacheEntry &e = _MegaDescSetCache[descInsertSlot];
			e.Key = descKey;
			e.Set = descriptorSet;
			e.Hash = descHash;
			e.Generation = _MegaDescCacheGeneration;
		}
	}
	vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout, 0, 1, &descriptorSet, dynamicBindingCount, dynOffsets);

	// The mega pipelines declare VK_DYNAMIC_STATE_BLEND_CONSTANTS like the
	// simple ones, so the state must be set on both paths.
	setBlendConstants(cmd);
	return true;
}

// ---------------------------------------------------------------------------
// LightMap pass setup (ported from driver_opengl3_material.cpp)
// ---------------------------------------------------------------------------

void CDriverVulkan::computeLightMapInfos(const CMaterial &mat)
{
	static const uint32 RGBMaskPacked = CRGBA(255, 255, 255, 0).getPacked();

	nlassert(mat._LightMaps.size() <= NL_VK_MAX_LIGHTMAP);

	// Only lightmaps with a non-null RGB factor are used; build the LUT.
	_NLightMaps = 0;
	for (uint i = 0; i < mat._LightMaps.size(); ++i)
	{
		if (mat._LightMaps[i].Factor.getPacked() & RGBMaskPacked)
		{
			_LightMapLUT[_NLightMaps] = i;
			++_NLightMaps;
		}
	}

	// One stage is reserved for the material texture.
	_NLightMapPerPass = NL_VK_MEGA_SAMPLER_COUNT - 1;
	_NLightMapPass = (_NLightMaps + _NLightMapPerPass - 1) / _NLightMapPerPass;
	// NB: _NLightMaps == 0 means the material has no lightmap at all.
}

} /* namespace NLVULKAN */

/* end of file */
