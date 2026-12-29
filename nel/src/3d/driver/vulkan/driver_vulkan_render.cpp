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
 * Rendering for the Vulkan driver: vertex/index buffers, pipeline cache,
 * materials, draw calls and the uniform upload.
 *
 * The simple shader path handles the 2D UI and draws the mega path does not
 * support; the mega shaders (driver_vulkan_mega*.cpp) handle the main world
 * materials, water and user programs.
 */

#include "stdvulkan.h"
#include "driver_vulkan.h"

#include "nel/3d/viewport.h"
#include "nel/3d/scissor.h"
#include "nel/3d/light.h"
#include "nel/3d/texture_bump.h"

#include <cmath>
#include <chrono>

#include <glslang/Public/ShaderLang.h>
#include <SPIRV/GlslangToSpv.h>
#include <glslang/Public/ResourceLimits.h>

using namespace std;
using namespace NLMISC;

/// NLVK_NOCULL is a diagnostic: read it once instead of scanning the
/// environment for every draw.
static bool noCullEnabled()
{
	static const bool enabled = NLVULKAN::nlvkDevEnv("NLVK_NOCULL") != NULL;
	return enabled;
}

/// Monotonic nanoseconds for the optional NLVK_STATS breakdown.
static uint64 nowNs()
{
	return (uint64)std::chrono::duration_cast<std::chrono::nanoseconds>(
		std::chrono::steady_clock::now().time_since_epoch()).count();
}

using namespace NL3D;

namespace NLVULKAN {

// ---------------------------------------------------------------------------
// Shaders
// ---------------------------------------------------------------------------

// Texture coordinate generation modes, the same values the mega vertex
// program receives in nlTexGenMode (and the GL3 driver in TexGenModeVP).
enum TSimpleTexGenMode
{
	SimpleTexGenReflectionMap = 0,	// GL_REFLECTION_MAP_ARB (cube texture)
	SimpleTexGenSphereMap = 1,		// GL_SPHERE_MAP (2D texture)
	SimpleTexGenObjectLinear = 2,	// GL_OBJECT_LINEAR
	SimpleTexGenEyeLinear = 3,		// GL_EYE_LINEAR
};

// std140 layout, matching CDriverVulkan::SSimpleUniforms member for member.
// Implicit padding is part of the contract (marked with the C offsets).
static const char *s_UniformBlockGLSL =
	"layout(set = 0, binding = 4) uniform NlSimple {\n"
	"    mat4 mvp;\n"                       // 0
	"    mat3 normalMatrix;\n"              // 64
	"    vec4 color;\n"                     // 112
	"    vec4 diffuse;\n"                   // 128
	"    vec4 ambient;\n"                   // 144
	"    float alphaRef;\n"                 // 160
	"    int flags;\n"                      // 164
	"    uint texEnv0;\n"                   // 168
	"    uint texEnv1;\n"                   // 172
	"    uint texEnv2;\n"                   // 176
	"    uint texEnv3;\n"                   // 180
	"    uint uvRouting;\n"                 // 184
	"    uint rtFlipMask;\n"                // 188 (render targets are stored top-down)
	"    vec4 lightDirOrPos[4];\n"          // 192
	"    vec4 lightDiffuse[4];\n"           // 256
	"    int lightCount;\n"                 // 320
	"    ivec4 texGenMode;\n"               // 336 (12 bytes of std140 padding above)
	"    vec4 fogColor;\n"                  // 352
	"    vec2 fogParams;\n"                 // 368 (start, end)
	"    float fogDensity;\n"               // 376
	"    int fogMode;\n"                    // 380
	"    int fogEnabled;\n"                 // 384
	"    vec4 texGenPlane[4][4];\n"         // 400 (12 bytes of std140 padding above)
	"    mat4 texMatrix[4];\n"              // 656
	"    mat4 specularTexMtx;\n"            // 912
	"    mat4 modelView;\n"                 // 976
	"    vec4 texEnvConstant[4];\n"         // 1040 (TexEnv stage constant colours)
	"    int  clipPlaneMask;\n"             // 1104 (user clip planes, water reflections)
	"    int  cubeFlip;\n"                  // 1108 (stage-0 cube render target: flip each face)
	"    vec4 clipPlane[6];\n"              // 1120 (eye space)
	"} nl;\n";                              // 1216

static std::string buildVertexShader(uint32 flags, bool writeClip, bool cube0)
{
	bool hasColor = (flags & CVertexBuffer::PrimaryColorFlag) != 0;
	bool hasNormal = (flags & CVertexBuffer::NormalFlag) != 0;

	std::string src;
	src += "#version 450\n";
	src += "layout(location = 0) in vec3 attrPosition;\n";
	if (hasNormal)
		src += "layout(location = 2) in vec3 attrNormal;\n";
	if (hasColor)
		src += "layout(location = 3) in vec4 attrColor;\n";
	for (uint i = 0; i < 4; ++i)
	{
		if (flags & (CVertexBuffer::TexCoord0Flag << i))
		{
			char line[64];
			// A cube map stage 0 (the water env map flatten pass) needs the
			// whole direction, which the engine stores in a 3-float TexCoord0.
			// Only that variant declares three components; every 2D stage
			// keeps the vec2 that NeL UVs fit in.
			snprintf(line, sizeof(line), "layout(location = %u) in %s attrTexCoord%u;\n",
				8 + i, (cube0 && i == 0) ? "vec3" : "vec2", i);
			src += line;
		}
	}
	src += s_UniformBlockGLSL;
	src += "layout(location = 0) out vec4 vColor;\n";
	src += "layout(location = 1) out vec4 vUv0;\n";
	src += "layout(location = 2) out vec4 vUv1;\n";
	src += "layout(location = 3) out vec4 vUv2;\n";
	src += "layout(location = 4) out vec4 vUv3;\n";
	src += "layout(location = 5) out float vFogDepth;\n";
	src += "vec4 selectUv(uint routing) {\n";
	bool anyUv = false;
	for (uint i = 0; i < 4; ++i)
	{
		if (flags & (CVertexBuffer::TexCoord0Flag << i))
		{
			char line[96];
			snprintf(line, sizeof(line), "    if (routing == %u) return vec4(attrTexCoord%u, %s);\n",
				i, i, (cube0 && i == 0) ? "1.0" : "0.0, 1.0");
			src += line;
			anyUv = true;
		}
	}
	if (!anyUv)
		src += "    // no vertex buffer texture coordinates: texgen or the white fallback\n";
	src += "    return vec4(0.0, 0.0, 0.0, 1.0);\n";
	src += "}\n";
	src += "void main() {\n"
		"    vec4 objPos = vec4(attrPosition, 1.0);\n"
		"    vec4 pos = nl.mvp * objPos;\n"
		"    pos.z = (pos.z + pos.w) * 0.5;\n";
	if (cube0)
	{
		// The only draw with a cube on stage 0 is the water env map flatten
		// pass, which builds a lookup image the water pixel program samples
		// with GL-oriented (V = 0 at the bottom) coordinates. Render targets
		// in this driver are stored top-down, so the pass is drawn vertically
		// mirrored to leave the image in GL's orientation. The material is
		// double sided, so flipping the winding is harmless.
		src += "    pos.y = -pos.y;\n";
	}
	src +=
		"    gl_Position = pos;\n"
		"    // Point-list draws (the flare occlusion probe) need a defined size;\n"
		"    // without this Vulkan leaves it undefined (1.0 on RADV, not elsewhere).\n"
		"    gl_PointSize = 1.0;\n"
		"    // Eye-space position: fog depth and the eye-linear texgen modes use it\n"
		"    // exactly like the mega vertex program (NeL eye space is Y = into screen).\n"
		"    vec4 eyePos = nl.modelView * objPos;\n"
		"    vec4 eyePosGL = vec4(eyePos.x, eyePos.z, -eyePos.y, eyePos.w);\n"
		"    vFogDepth = abs(eyePos.y / eyePos.w);\n";
	if (writeClip)
	{
		// User clip planes (water reflection passes): the planes are in the
		// same eye space as eyePos and folded on the per-draw mask, like the
		// mega vertex program's camera UBO planes. Vulkan always consumes a
		// written clip distance, so disabled planes must write a positive value.
		src +=
			"    if (nl.clipPlaneMask == 0) {\n"
			"        gl_ClipDistance[0] = 1.0;\n"
			"        gl_ClipDistance[1] = 1.0;\n"
			"        gl_ClipDistance[2] = 1.0;\n"
			"        gl_ClipDistance[3] = 1.0;\n"
			"        gl_ClipDistance[4] = 1.0;\n"
			"        gl_ClipDistance[5] = 1.0;\n"
			"    } else {\n";
		for (uint i = 0; i < 6; ++i)
		{
			char line[160];
			snprintf(line, sizeof(line),
				"        gl_ClipDistance[%u] = ((nl.clipPlaneMask & %u) != 0) ? dot(nl.clipPlane[%u], eyePos) : 1.0;\n",
				i, 1u << i, i);
			src += line;
		}
		src += "    }\n";
	}
	src +=
		"    // Lit materials use the diffuse colour (like the mega vertex program),\n"
		"    // unlit materials use the material colour.\n"
		"    vec4 vcol;\n"
		"    if ((nl.flags & 32) != 0) {\n";
	if (hasNormal)
	{
		src +=
			"        vec3 n = normalize(nl.normalMatrix * attrNormal);\n"
			"        vec3 lit = vec3(0.0);\n"
			"        for (int i = 0; i < nl.lightCount && i < 4; ++i) {\n"
			"            if (nl.lightDirOrPos[i].w < 0.5) {\n"
			"                vec3 ldir = normalize(-nl.lightDirOrPos[i].xyz);\n"
			"                lit += nl.lightDiffuse[i].rgb * max(dot(n, ldir), 0.0);\n"
			"            }\n"
			"        }\n"
			"        // Same split as the mega vertex program: the material diffuse\n"
			"        // modulates the lights only, the self-illumination term (ambient\n"
			"        // times material ambient, plus emissive) is added afterwards.\n"
			"        vec4 effectiveDiffuse = ((nl.flags & 64) != 0) ? vec4(1.0) : nl.diffuse;\n"
			"        vcol = vec4(effectiveDiffuse.rgb * lit + nl.ambient.rgb, 1.0);\n";
		if (hasColor)
			src +=
			"        if ((nl.flags & 64) != 0)\n"
			"            vcol *= attrColor;\n";
		src +=
			"        vcol = clamp(vcol, 0.0, 1.0);\n";
	}
	else
	{
		src +=
			"        // No normal: GL3 disables lighting for this draw.\n"
			"        vcol = nl.color;\n";
		if (hasColor)
			src += "        vcol = attrColor;\n";
	}
	src +=
		"    } else {\n"
		"        vcol = nl.color;\n";
	if (hasColor)
		src += "        vcol = attrColor;\n";
	src +=
		"    }\n"
		"    vColor = vcol;\n";
	if (hasNormal)
		src +=
		"    // Eye-space reflection vector, shared by the reflection/sphere texgen modes.\n"
		"    vec3 reflR = vec3(0.0, 0.0, -1.0);\n"
		"    {\n"
		"        vec3 n = normalize(nl.normalMatrix * attrNormal);\n"
		"        vec3 u = normalize(eyePos.xyz);\n"
		"        reflR = reflect(u, n);\n"
		"        reflR = vec3(reflR.x, reflR.z, -reflR.y); // OpenGL eye space\n"
		"    }\n";
	else
		src += "    vec3 reflR = vec3(0.0, 0.0, -1.0);\n";
	for (uint i = 0; i < 4; ++i)
	{
		char line[2048];
		snprintf(line, sizeof(line),
			"    {\n"
			"        vec4 uv = selectUv((nl.uvRouting >> %u) & 0xFu);\n"
			"        if (nl.texGenMode[%u] == %d)\n"
			"        {\n"
			"            // Object-linear, the shadow receiver's mode: the planes are the\n"
			"            // GL defaults (object position), then the stage's texture matrix.\n"
			"            vec4 tg = vec4(dot(nl.texGenPlane[%u][0], objPos), dot(nl.texGenPlane[%u][1], objPos),\n"
			"                           dot(nl.texGenPlane[%u][2], objPos), dot(nl.texGenPlane[%u][3], objPos));\n"
			"            uv = nl.texMatrix[%u] * tg;\n"
			"        }\n"
			"        else if (nl.texGenMode[%u] == %d)\n"
			"        {\n"
			"            vec4 tg = vec4(dot(nl.texGenPlane[%u][0], eyePosGL), dot(nl.texGenPlane[%u][1], eyePosGL),\n"
			"                           dot(nl.texGenPlane[%u][2], eyePosGL), dot(nl.texGenPlane[%u][3], eyePosGL));\n"
			"            uv = nl.texMatrix[%u] * tg;\n"
			"        }\n"
			"        else if (nl.texGenMode[%u] == %d)\n"
			"        {\n"
			"            float m = 2.0 * sqrt(reflR.x * reflR.x + reflR.y * reflR.y + (reflR.z + 1.0) * (reflR.z + 1.0));\n"
			"            uv = nl.texMatrix[%u] * vec4(reflR.x / m + 0.5, reflR.y / m + 0.5, 0.0, 1.0);\n"
			"        }\n"
			"        else if (nl.texGenMode[%u] == %d)\n"
			"        {\n"
			"            uv = nl.texMatrix[%u] * (nl.specularTexMtx * vec4(reflR, 1.0));\n"
			"        }\n"
			"        else\n"
			"        {\n"
			"            uv = nl.texMatrix[%u] * uv;\n"
			"        }\n"
			"        vUv%u = uv;\n"
			"    }\n",
			i * 4,
			i, (int)SimpleTexGenObjectLinear,
			i, i, i, i, i,
			i, (int)SimpleTexGenEyeLinear,
			i, i, i, i, i,
			i, (int)SimpleTexGenSphereMap, i,
			i, (int)SimpleTexGenReflectionMap, i, i,
			i);
		src += line;
	}
	src += "}\n";
	return src;
}


/// TexEnv interpreter, the same packing as CMaterial::CTexEnv (see the GL3 mega
/// pixel program for the reference implementation).
///
/// The cube variant is used by the one draw whose stage 0 is a cube texture:
/// the water environment map flatten pass. Stage 0 then samples a samplerCube
/// with the 3-component direction the flatten vertex buffer stores in
/// TexCoord0. Every other stage stays a 2D sampler.
static std::string buildFragmentShader(bool cube0)
{
	std::string src;
	src += "#version 450\n";
	src += "layout(location = 0) in vec4 vColor;\n";
	src += "layout(location = 1) in vec4 vUv0;\n";
	src += "layout(location = 2) in vec4 vUv1;\n";
	src += "layout(location = 3) in vec4 vUv2;\n";
	src += "layout(location = 4) in vec4 vUv3;\n";
	src += "layout(location = 5) in float vFogDepth;\n";
	if (cube0)
		src += "layout(binding = 0) uniform samplerCube tex0;\n";
	else
		src += "layout(binding = 0) uniform sampler2D tex0;\n";
	src += "layout(binding = 1) uniform sampler2D tex1;\n";
	src += "layout(binding = 2) uniform sampler2D tex2;\n";
	src += "layout(binding = 3) uniform sampler2D tex3;\n";
	src += s_UniformBlockGLSL;
	src += "layout(location = 0) out vec4 fragColor;\n";
	if (cube0)
	{
		// A cube render target is rendered one face at a time through a 2D
		// view, so each face's rows are stored top-down, the reverse of the GL
		// FBO orientation the flatten vertex buffer was built for. Vulkan cube
		// sampling addresses image row 0 as t = -1, so the sampled content is
		// mirrored vertically. Flipping the face's minor axis (the one the
		// cube map face table uses as t) per face undoes that and matches GL.
		src += "vec3 cubeTargetFlip(vec3 d) {\n"
			"    vec3 a = abs(d);\n"
			"    if (a.x >= a.y && a.x >= a.z) return vec3(d.x, -d.y, d.z);\n"
			"    if (a.y >= a.z) return vec3(d.x, d.y, -d.z);\n"
			"    return vec3(d.x, -d.y, d.z);\n"
			"}\n"
			"vec4 sampleCube0(vec4 uv) {\n"
			"    vec3 d = uv.xyz;\n"
			"    if (nl.cubeFlip != 0) d = cubeTargetFlip(d);\n"
			"    return texture(tex0, d);\n"
			"}\n";
	}
	src +=
	"vec4 getTexEnvSrc(int src, vec4 texel, vec4 previous, vec4 diffuse, vec4 cnst) {\n"
	"  return (src == 0) ? texel : (src == 1) ? previous : (src == 2) ? diffuse : cnst;\n"
	"}\n"
	"vec3 getArgRGB(int src, int op, vec4 texel, vec4 previous, vec4 diffuse, vec4 cnst) {\n"
	"  vec4 s = getTexEnvSrc(src, texel, previous, diffuse, cnst);\n"
	"  return (op == 0) ? s.rgb : (op == 1) ? (vec3(1.0) - s.rgb) : (op == 2) ? s.aaa : (vec3(1.0) - s.aaa);\n"
	"}\n"
	"float getArgA(int src, int op, vec4 texel, vec4 previous, vec4 diffuse, vec4 cnst) {\n"
	"  vec4 s = getTexEnvSrc(src, texel, previous, diffuse, cnst);\n"
	"  return (op == 0) ? s.a : (op == 1) ? (1.0 - s.a) : s.a;\n"
	"}\n"
	"vec3 combRGB(int op, vec3 a0, vec3 a1, vec3 a2, vec4 texel, vec4 prev, vec4 diff, vec4 cnst) {\n"
	"  if (op == 0) return a0;\n"
	"  if (op == 1) return a0 * a1;\n"
	"  if (op == 2) return a0 + a1;\n"
	"  if (op == 3) return a0 + a1 - vec3(0.5);\n"
	"  if (op == 4) { float s = texel.a; return a0 * s + a1 * (1.0 - s); }\n"
	"  if (op == 5) { float s = prev.a;  return a0 * s + a1 * (1.0 - s); }\n"
	"  if (op == 6) { float s = diff.a;  return a0 * s + a1 * (1.0 - s); }\n"
	"  if (op == 7) { float s = cnst.a;  return a0 * s + a1 * (1.0 - s); }\n"
	"  if (op == 9) return a0 * a1 + a2;\n"
	"  return a0;\n"
	"}\n"
	"float combA(int op, float a0, float a1, float a2, vec4 texel, vec4 prev, vec4 diff, vec4 cnst) {\n"
	"  if (op == 0) return a0;\n"
	"  if (op == 1) return a0 * a1;\n"
	"  if (op == 2) return a0 + a1;\n"
	"  if (op == 3) return a0 + a1 - 0.5;\n"
	"  if (op == 4) { float s = texel.a; return a0 * s + a1 * (1.0 - s); }\n"
	"  if (op == 5) { float s = prev.a;  return a0 * s + a1 * (1.0 - s); }\n"
	"  if (op == 6) { float s = diff.a;  return a0 * s + a1 * (1.0 - s); }\n"
	"  if (op == 7) { float s = cnst.a;  return a0 * s + a1 * (1.0 - s); }\n"
	"  if (op == 9) return a0 * a1 + a2;\n"
	"  return a0;\n"
	"}\n"
	"vec4 applyTexEnv(uint env, vec4 texel, vec4 prev, vec4 diff, vec4 cnst) {\n"
	"  int opRGB   = int(env & 0xFu);\n"
	"  int src0RGB = int((env >>  4) & 0x3u);\n"
	"  int op0RGB  = int((env >>  6) & 0x3u);\n"
	"  int src1RGB = int((env >>  8) & 0x3u);\n"
	"  int op1RGB  = int((env >> 10) & 0x3u);\n"
	"  int src2RGB = int((env >> 12) & 0x3u);\n"
	"  int op2RGB  = int((env >> 14) & 0x3u);\n"
	"  int opA     = int((env >> 16) & 0xFu);\n"
	"  int src0A   = int((env >> 20) & 0x3u);\n"
	"  int op0A    = int((env >> 22) & 0x3u);\n"
	"  int src1A   = int((env >> 24) & 0x3u);\n"
	"  int op1A    = int((env >> 26) & 0x3u);\n"
	"  int src2A   = int((env >> 28) & 0x3u);\n"
	"  int op2A    = int((env >> 30) & 0x3u);\n"
	"  vec3 a0r = getArgRGB(src0RGB, op0RGB, texel, prev, diff, cnst);\n"
	"  vec3 a1r = getArgRGB(src1RGB, op1RGB, texel, prev, diff, cnst);\n"
	"  vec3 a2r = getArgRGB(src2RGB, op2RGB, texel, prev, diff, cnst);\n"
	"  float a0a = getArgA(src0A, op0A, texel, prev, diff, cnst);\n"
	"  float a1a = getArgA(src1A, op1A, texel, prev, diff, cnst);\n"
	"  float a2a = getArgA(src2A, op2A, texel, prev, diff, cnst);\n"
	"  return vec4(combRGB(opRGB, a0r, a1r, a2r, texel, prev, diff, cnst),\n"
	"              combA(opA, a0a, a1a, a2a, texel, prev, diff, cnst));\n"
	"}\n"
	"// Texgen and the user texture matrices are projective: divide by q.\n"
	"vec2 uvOf(vec4 uv) { return uv.xy / (uv.w != 0.0 ? uv.w : 1.0); }\n"
	"// Render targets are stored top-down (Vulkan row 0 is the top), while NeL\n"
	"// texture coordinates have V = 0 at the bottom: flip V for those stages.\n"
	"vec2 uvOfStage(vec4 uv, uint flip) { vec2 st = uvOf(uv); return (flip != 0u) ? vec2(st.x, 1.0 - st.y) : st; }\n"
	"// Same fog equation and eye-space depth as the mega pixel program.\n"
	"vec4 applyFog(vec4 col) {\n"
	"    float z = vFogDepth;\n"
	"    float fogFactor;\n"
	"    if (nl.fogMode == 1) fogFactor = clamp(exp(-nl.fogDensity * z), 0.0, 1.0);\n"
	"    else if (nl.fogMode == 2) fogFactor = clamp(exp(-nl.fogDensity * nl.fogDensity * z * z), 0.0, 1.0);\n"
	"    else fogFactor = clamp((nl.fogParams.y - z) / (nl.fogParams.y - nl.fogParams.x), 0.0, 1.0);\n"
	"    vec4 fColor = mix(nl.fogColor, col, fogFactor);\n"
	"    fColor.a = col.a;\n"
	"    return fColor;\n"
	"}\n"
	"void main() {\n"
	"    vec4 frag = vColor;\n";
	if (cube0)
		src += "    if ((nl.flags & 1) != 0) frag = applyTexEnv(nl.texEnv0, sampleCube0(vUv0), frag, vColor, nl.texEnvConstant[0]);\n";
	else
		src += "    if ((nl.flags & 1) != 0) frag = applyTexEnv(nl.texEnv0, texture(tex0, uvOfStage(vUv0, nl.rtFlipMask & 1u)), frag, vColor, nl.texEnvConstant[0]);\n";
	src +=
	"    if ((nl.flags & 2) != 0) frag = applyTexEnv(nl.texEnv1, texture(tex1, uvOfStage(vUv1, nl.rtFlipMask & 2u)), frag, vColor, nl.texEnvConstant[1]);\n"
	"    if ((nl.flags & 4) != 0) frag = applyTexEnv(nl.texEnv2, texture(tex2, uvOfStage(vUv2, nl.rtFlipMask & 4u)), frag, vColor, nl.texEnvConstant[2]);\n"
	"    if ((nl.flags & 8) != 0) frag = applyTexEnv(nl.texEnv3, texture(tex3, uvOfStage(vUv3, nl.rtFlipMask & 8u)), frag, vColor, nl.texEnvConstant[3]);\n"
	"    if ((nl.flags & 16) != 0 && frag.a < nl.alphaRef) discard;\n"
	"    if (nl.fogEnabled != 0) frag = applyFog(frag);\n"
	"    fragColor = frag;\n"
	"}\n";
	return src;
}

struct SPushConstants
{
	float	MVP[16];
	float	Color[4];
	float	AlphaRef;
	sint32	Flags;
	uint32	TexEnv[4];
	uint32	UvRouting;
};

// ---------------------------------------------------------------------------
// Shader compilation
// ---------------------------------------------------------------------------

bool CDriverVulkan::compileShader(const char *glsl, VkShaderModule *outModule, bool vertex)
{
	static bool initialized = false;
	if (!initialized)
	{
		glslang::InitializeProcess();
		initialized = true;
	}

	EShLanguage stage = vertex ? EShLangVertex : EShLangFragment;
	glslang::TShader shader(stage);
	shader.setStrings(&glsl, 1);
	shader.setEnvInput(glslang::EShSourceGlsl, stage, glslang::EShClientVulkan, 100);
	shader.setEnvClient(glslang::EShClientVulkan, glslang::EShTargetVulkan_1_1);
	shader.setEnvTarget(glslang::EShTargetSpv, glslang::EShTargetSpv_1_3);

	if (!shader.parse(GetDefaultResources(), 450, false, EShMsgDefault))
	{
		nlwarning("Vulkan: shader compile failed: %s", shader.getInfoLog());
		// Temporary developer aid: keep the rejected source for inspection.
		static const char *dumpPath = getenv("NLVK_VP_DUMP");
		if (dumpPath && *dumpPath)
		{
			static int dumpCount = 0;
			char path[256];
			snprintf(path, sizeof(path), "%s/fail%d.glsl", dumpPath, dumpCount++);
			FILE *f = fopen(path, "wb");
			if (f) { fwrite(glsl, 1, strlen(glsl), f); fclose(f); }
		}
		return false;
	}

	glslang::TProgram program;
	program.addShader(&shader);
	if (!program.link(EShMsgDefault))
	{
		nlwarning("Vulkan: shader link failed: %s", program.getInfoLog());
		return false;
	}

	vector<uint32> spirv;
	glslang::GlslangToSpv(*program.getIntermediate(stage), spirv);

	VkShaderModuleCreateInfo smci;
	memset(&smci, 0, sizeof(smci));
	smci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
	smci.codeSize = spirv.size() * sizeof(uint32);
	smci.pCode = &spirv[0];
	if (vkCreateShaderModule(_Device, &smci, NULL, outModule) != VK_SUCCESS)
	{
		nlwarning("Vulkan: vkCreateShaderModule failed");
		return false;
	}
	return true;
}

VkShaderModule CDriverVulkan::createShaderModule(const std::vector<uint32> &code)
{
	VkShaderModule module = VK_NULL_HANDLE;
	VkShaderModuleCreateInfo smci;
	memset(&smci, 0, sizeof(smci));
	smci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
	smci.codeSize = code.size() * sizeof(uint32);
	smci.pCode = &code[0];
	vkCreateShaderModule(_Device, &smci, NULL, &module);
	return module;
}

// ---------------------------------------------------------------------------
// Vertex layout
// ---------------------------------------------------------------------------

/// Whether an integral vertex attribute is normalized when the vertex program
/// reads it. Matches GL3's ARBVertexProgramMustNormalizeAttrib table
/// (driver_opengl3_vertex.cpp): normals, colours and skin weights are
/// normalized; positions, texture coordinates (including the packed MRM morph
/// targets in TexCoord4..7), bone indices (PaletteSkin), fog and tangents stay
/// raw values that the shader scales or casts.
static bool attributeMustNormalize(uint value)
{
	switch (value)
	{
	case CVertexBuffer::Normal:
	case CVertexBuffer::PrimaryColor:
	case CVertexBuffer::SecondaryColor:
	case CVertexBuffer::Weight:
		return true;
	default:
		return false;
	}
}

static VkFormat vertexFormatForType(CVertexBuffer::TType type, bool normalize, uint &numComponents)
{
	switch (type)
	{
	case CVertexBuffer::Float1: numComponents = 1; return VK_FORMAT_R32_SFLOAT;
	case CVertexBuffer::Float2: numComponents = 2; return VK_FORMAT_R32G32_SFLOAT;
	case CVertexBuffer::Float3: numComponents = 3; return VK_FORMAT_R32G32B32_SFLOAT;
	case CVertexBuffer::Float4: numComponents = 4; return VK_FORMAT_R32G32B32A32_SFLOAT;
	case CVertexBuffer::UChar4:
		numComponents = 4;
		return normalize ? VK_FORMAT_R8G8B8A8_UNORM : VK_FORMAT_R8G8B8A8_USCALED;
	case CVertexBuffer::Short1:
		numComponents = 1;
		return normalize ? VK_FORMAT_R16_SNORM : VK_FORMAT_R16_SSCALED;
	case CVertexBuffer::Short2:
		numComponents = 2;
		return normalize ? VK_FORMAT_R16G16_SNORM : VK_FORMAT_R16G16_SSCALED;
	case CVertexBuffer::Short3:
		numComponents = 3;
		return normalize ? VK_FORMAT_R16G16B16_SNORM : VK_FORMAT_R16G16B16_SSCALED;
	case CVertexBuffer::Short4:
		numComponents = 4;
		return normalize ? VK_FORMAT_R16G16B16A16_SNORM : VK_FORMAT_R16G16B16A16_SSCALED;
	default:
		numComponents = 4;
		return VK_FORMAT_R32G32B32A32_SFLOAT;
	}
}

/// Attribute locations used by the engine-side vertex programs (same as GL3).
static const uint s_AttributeLocation[CVertexBuffer::NumValue] =
{
	0,	// Position
	2,	// Normal
	8,	// TexCoord0
	9,	// TexCoord1
	10,	// TexCoord2
	11,	// TexCoord3
	12,	// TexCoord4
	13,	// TexCoord5
	14,	// TexCoord6
	15,	// TexCoord7
	3,	// PrimaryColor
	4,	// SecondaryColor
	1,	// Weight
	6,	// PaletteSkin
	5,	// Fog
	7,	// Tangent
};

static uint32 makeVertexLayoutHash(CVertexBuffer &vb)
{
	const uint16 format = vb.getVertexFormat();
	uint32 hash = format;
	for (uint i = 0; i < CVertexBuffer::NumValue; ++i)
	{
		// Only include values present in the format: CVertexBuffer leaves the
		// type of absent values uninitialized, and reading it would make the
		// hash (and therefore pipeline cache hits) nondeterministic.
		if (!(format & (1u << i)))
			continue;
		hash = hash * 33 + (uint32)vb.getValueType(i);
	}
	return hash;
}

static void buildVertexLayout(CVertexBuffer &vb, vector<VkVertexInputAttributeDescription> &attributes)
{
	attributes.clear();
	uint16 format = vb.getVertexFormat();
	for (uint i = 0; i < CVertexBuffer::NumValue; ++i)
	{
		if (!(format & (1 << i)))
			continue;
		VkVertexInputAttributeDescription attribute;
		memset(&attribute, 0, sizeof(attribute));
		attribute.location = s_AttributeLocation[i];
		attribute.binding = 0;
		attribute.offset = vb.getValueOffEx((CVertexBuffer::TValue)i);
		uint components = 0;
		attribute.format = vertexFormatForType(vb.getValueType(i), attributeMustNormalize(i), components);
		// Drop components that the format does not provide.
		(void)components;
		attributes.push_back(attribute);
	}
}

// ---------------------------------------------------------------------------
// Pipelines
// ---------------------------------------------------------------------------

static VkBlendFactor toVkBlend(CMaterial::TBlend blend)
{
	switch (blend)
	{
	case CMaterial::one: return VK_BLEND_FACTOR_ONE;
	case CMaterial::zero: return VK_BLEND_FACTOR_ZERO;
	case CMaterial::srcalpha: return VK_BLEND_FACTOR_SRC_ALPHA;
	case CMaterial::invsrcalpha: return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
	case CMaterial::srccolor: return VK_BLEND_FACTOR_SRC_COLOR;
	case CMaterial::invsrccolor: return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
	case CMaterial::blendConstantColor: return VK_BLEND_FACTOR_CONSTANT_COLOR;
	case CMaterial::blendConstantInvColor: return VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR;
	case CMaterial::blendConstantAlpha: return VK_BLEND_FACTOR_CONSTANT_ALPHA;
	case CMaterial::blendConstantInvAlpha: return VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA;
	default: return VK_BLEND_FACTOR_ONE;
	}
}

static VkCompareOp toVkCompare(CMaterial::ZFunc func)
{
	switch (func)
	{
	case CMaterial::always: return VK_COMPARE_OP_ALWAYS;
	case CMaterial::never: return VK_COMPARE_OP_NEVER;
	case CMaterial::less: return VK_COMPARE_OP_LESS;
	case CMaterial::lessequal: return VK_COMPARE_OP_LESS_OR_EQUAL;
	case CMaterial::equal: return VK_COMPARE_OP_EQUAL;
	case CMaterial::notequal: return VK_COMPARE_OP_NOT_EQUAL;
	case CMaterial::greater: return VK_COMPARE_OP_GREATER;
	case CMaterial::greaterequal: return VK_COMPARE_OP_GREATER_OR_EQUAL;
	default: return VK_COMPARE_OP_LESS_OR_EQUAL;
	}
}

static uint32 pipelineKeyHash(const CPipelineKey &key)
{
	const uint32 *words = (const uint32 *)&key;
	const uint count = (uint)(sizeof(key) / sizeof(uint32));
	uint32 h = 2166136261u;
	for (uint i = 0; i < count; ++i)
		h = (h ^ words[i]) * 16777619u;
	return h;
}

VkPipeline CDriverVulkan::getPipeline(const CPipelineKey &key)
{
	if (_LastPipelineLookupValid && key == _LastPipelineLookupKey)
		return _LastPipelineLookupPipeline;
	// Most frames repeat a small set of pipeline keys; a direct-mapped cache
	// keeps them off the std::map lookup.
	const uint32 keyHash = pipelineKeyHash(key);
	SPipelineLookupEntry &lookup = _PipelineLookupCache[keyHash & (PipelineLookupCacheSize - 1)];
	if (lookup.Valid && lookup.Key == key)
	{
		_LastPipelineLookupValid = true;
		_LastPipelineLookupKey = key;
		_LastPipelineLookupPipeline = lookup.Pipeline;
		return lookup.Pipeline;
	}
	map<CPipelineKey, CPipelineVulkan>::iterator it = _PipelineCache.find(key);
	if (it != _PipelineCache.end())
	{
		_LastPipelineLookupValid = true;
		_LastPipelineLookupKey = key;
		_LastPipelineLookupPipeline = it->second.Pipeline;
		lookup.Key = key;
		lookup.Pipeline = it->second.Pipeline;
		lookup.Valid = true;
		return it->second.Pipeline;
	}

	// The simple vertex shader source depends on exactly these vertex flags:
	// PrimaryColorFlag picks the colour source of the unlit path, NormalFlag
	// picks the lit branch (and the reflection vector), and TexCoord0..3 pick
	// the UVs selectUv() can return. The cache key must cover all of them: with
	// only PrimaryColor|TexCoord0, a variant compiled for a vertex format
	// without a normal was reused for a lit draw that has one, so that draw
	// silently took the unlit path and painted its material colour. That is
	// what turned the untextured, lit sky/fog dome white in Prime Roots (the
	// dome is a lit material with a black diffuse, so the lit branch is black).
	const uint32 simpleVertexFlags =
		CVertexBuffer::PrimaryColorFlag | CVertexBuffer::NormalFlag |
		CVertexBuffer::TexCoord0Flag | CVertexBuffer::TexCoord1Flag |
		CVertexBuffer::TexCoord2Flag | CVertexBuffer::TexCoord3Flag;
	uint32 shaderFlags = key.VertexFlags & simpleVertexFlags;
	VkShaderModule vertexShader;
	VkShaderModule fragmentShader;
	VkPipelineLayout pipelineLayout = _PipelineLayout;
	if (key.Mega)
	{
		if (key.UserVP != 0)
		{
			if (key.UserVPInsert)
			{
				std::map<uint64, VkShaderModule>::iterator insertIt = _InsertVPShaders.find(
					insertVertexShaderKey(key.UserVP, 1, 0));
				vertexShader = insertIt != _InsertVPShaders.end() ? insertIt->second : VK_NULL_HANDLE;
				if (vertexShader == VK_NULL_HANDLE)
				{
					nlwarning("Vulkan: insert vertex program %u has no mega VP variant", key.UserVP);
					return VK_NULL_HANDLE;
				}
			}
			else
			{
				std::map<uint32, VkShaderModule>::iterator vpIt = _UserVPShaders.find(key.UserVP);
				vertexShader = vpIt != _UserVPShaders.end() ? vpIt->second : VK_NULL_HANDLE;
				if (vertexShader == VK_NULL_HANDLE)
				{
					nlwarning("Vulkan: user vertex program %u is no longer compiled", key.UserVP);
					return VK_NULL_HANDLE;
				}
			}
		}
		else
		{
			vertexShader = getMegaVertexShader();
		}
		if (key.WaterPP != 0)
		{
			// Water replaces the mega pixel stage as well; it reads the water
			// vertex program's texture coordinates and the mega descriptor set.
			fragmentShader = getWaterPixelShader(key.WaterCalcRefl != 0, key.WaterDiffuse != 0, key.WaterDepth != 0);
			if (fragmentShader == VK_NULL_HANDLE)
			{
				nlwarning("Vulkan: no water pixel program for this variant");
				return VK_NULL_HANDLE;
			}
		}
		else if (key.UserPP != 0)
		{
			// Active user pixel program (FXAA): it replaces the mega pixel
			// stage and reads the mega descriptor set for its UBO and samplers.
			std::map<uint32, VkShaderModule>::iterator ppIt = _UserPPShaders.find(key.UserPP);
			fragmentShader = ppIt != _UserPPShaders.end() ? ppIt->second : VK_NULL_HANDLE;
			if (fragmentShader == VK_NULL_HANDLE)
			{
				nlwarning("Vulkan: user pixel program %u is no longer compiled", key.UserPP);
				return VK_NULL_HANDLE;
			}
		}
		else
		{
			fragmentShader = getMegaPixelShader(key.MegaCube != 0, key.MegaSpecular != 0);
		}
		pipelineLayout = _MegaPipelineLayouts[megaDescLayoutFromKey(key)];
	}
	else
	{
		// A stage-0 cube changes the vertex input of TexCoord0 (3 floats, the
		// lookup direction) and the fragment program (samplerCube), so both
		// variants are part of the cache key.
		const uint32 cubeBit = key.SimpleCube0 != 0 ? 0x80000000u : 0u;
		shaderFlags |= cubeBit;
		vertexShader = _VertexShaderVariants[shaderFlags];
		if (vertexShader == VK_NULL_HANDLE)
		{
			std::string source = buildVertexShader(key.VertexFlags, _ShaderClipDistance, key.SimpleCube0 != 0);
			if (!compileShader(source.c_str(), &vertexShader, true))
				return VK_NULL_HANDLE;
			_VertexShaderVariants[shaderFlags] = vertexShader;
		}
		fragmentShader = key.SimpleCube0 != 0 ? _FragmentShaderCube : _FragmentShader;
		if (fragmentShader == VK_NULL_HANDLE)
		{
			std::string source = buildFragmentShader(key.SimpleCube0 != 0);
			if (!compileShader(source.c_str(), &fragmentShader, false))
				return VK_NULL_HANDLE;
			if (key.SimpleCube0 != 0)
				_FragmentShaderCube = fragmentShader;
			else
				_FragmentShader = fragmentShader;
		}
	}
	if (key.Mega && (vertexShader == VK_NULL_HANDLE || fragmentShader == VK_NULL_HANDLE) &&
		key.UserVP == 0 && key.UserPP == 0 && key.WaterPP == 0)
	{
		// The generated mega programs are unavailable (initMega() failed, or
		// the generated program did not compile, which turns _MegaEnabled off).
		// A vanilla draw must not be lost: rebuild the key for the simple path
		// and use that pipeline instead. Draws that replace the mega vertex or
		// pixel stage (user VP/PP, water) have no simple equivalent.
		CPipelineKey fallback = key;
		fallback.Mega = 0;
		fallback.MegaCube = 0;
		fallback.MegaSpecular = 0;
		fallback.SimpleCube0 = (_StageTextures[0] && _StageTextures[0]->Cube) ? 1 : 0;
		return getPipeline(fallback);
	}
	if (vertexShader == VK_NULL_HANDLE || fragmentShader == VK_NULL_HANDLE)
		return VK_NULL_HANDLE;

	CPipelineKey k = key;

	VkPipelineShaderStageCreateInfo stages[2];
	memset(stages, 0, sizeof(stages));
	stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
	stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
	stages[0].module = vertexShader;
	stages[0].pName = "main";
	stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
	stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
	stages[1].module = fragmentShader;
	stages[1].pName = "main";

	vector<VkVertexInputAttributeDescription> attributes;
	map<uint32, vector<VkVertexInputAttributeDescription> >::iterator layoutIt = _VertexLayouts.find(k.VertexFormat);
	if (layoutIt == _VertexLayouts.end())
	{
		// The layout is recreated from the current vertex buffer on first use.
		if (!_CurrentVB)
		{
			nlwarning("Vulkan: pipeline requested without a vertex buffer");
			return VK_NULL_HANDLE;
		}
		buildVertexLayout(*_CurrentVB, attributes);
		_VertexLayouts[k.VertexFormat] = attributes;
	}
	else
	{
		attributes = layoutIt->second;
	}

	if (key.Mega)
	{
		// The mega vertex program declares all 16 standard attribute locations.
		// Without the vertexAttributeRobustness/maintenance9 features, every
		// declared location must have an attribute description. The unused ones
		// get a single float read at offset 0; the shader never consumes them
		// (nlVertexFormat guards the code paths).
		bool present[16];
		memset(present, 0, sizeof(present));
		for (size_t i = 0; i < attributes.size(); ++i)
			if (attributes[i].location < 16)
				present[attributes[i].location] = true;
		for (uint location = 0; location < 16; ++location)
		{
			if (present[location])
				continue;
			VkVertexInputAttributeDescription attribute;
			memset(&attribute, 0, sizeof(attribute));
			attribute.location = location;
			attribute.binding = 0;
			attribute.format = VK_FORMAT_R32_SFLOAT;
			attribute.offset = 0;
			attributes.push_back(attribute);
		}
	}

	VkVertexInputBindingDescription binding;
	memset(&binding, 0, sizeof(binding));
	binding.binding = 0;
	binding.stride = k.VertexStride;
	binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

	VkPipelineVertexInputStateCreateInfo vertexInput;
	memset(&vertexInput, 0, sizeof(vertexInput));
	vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
	vertexInput.vertexBindingDescriptionCount = 1;
	vertexInput.pVertexBindingDescriptions = &binding;
	vertexInput.vertexAttributeDescriptionCount = (uint32)attributes.size();
	vertexInput.pVertexAttributeDescriptions = attributes.empty() ? NULL : &attributes[0];

	VkPipelineInputAssemblyStateCreateInfo inputAssembly;
	memset(&inputAssembly, 0, sizeof(inputAssembly));
	inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
	inputAssembly.topology = (VkPrimitiveTopology)k.Topology;
	inputAssembly.primitiveRestartEnable = VK_FALSE;

	VkPipelineViewportStateCreateInfo viewportState;
	memset(&viewportState, 0, sizeof(viewportState));
	viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
	viewportState.viewportCount = 1;
	viewportState.scissorCount = 1;

	VkPipelineRasterizationStateCreateInfo raster;
	memset(&raster, 0, sizeof(raster));
	raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
	raster.depthClampEnable = VK_FALSE;
	raster.rasterizerDiscardEnable = VK_FALSE;
	raster.polygonMode = VK_POLYGON_MODE_FILL;
	raster.lineWidth = 1.f;
	raster.cullMode = (VkCullModeFlags)k.CullMode;
	raster.frontFace = (VkFrontFace)k.FrontFace;
	raster.depthBiasEnable = VK_FALSE;

	VkPipelineMultisampleStateCreateInfo multisample;
	memset(&multisample, 0, sizeof(multisample));
	multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
	multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

	VkPipelineDepthStencilStateCreateInfo depthStencil;
	memset(&depthStencil, 0, sizeof(depthStencil));
	depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
	depthStencil.depthTestEnable = k.DepthTest ? VK_TRUE : VK_FALSE;
	depthStencil.depthWriteEnable = k.DepthWrite ? VK_TRUE : VK_FALSE;
	depthStencil.depthCompareOp = (VkCompareOp)k.DepthCompare;
	depthStencil.depthBoundsTestEnable = VK_FALSE;
	depthStencil.stencilTestEnable = VK_FALSE;

	VkPipelineColorBlendAttachmentState blendAttachment;
	memset(&blendAttachment, 0, sizeof(blendAttachment));
	blendAttachment.blendEnable = k.BlendEnable ? VK_TRUE : VK_FALSE;
	blendAttachment.srcColorBlendFactor = (VkBlendFactor)k.SrcBlend;
	blendAttachment.dstColorBlendFactor = (VkBlendFactor)k.DstBlend;
	blendAttachment.colorBlendOp = VK_BLEND_OP_ADD;
	blendAttachment.srcAlphaBlendFactor = (VkBlendFactor)k.SrcBlend;
	blendAttachment.dstAlphaBlendFactor = (VkBlendFactor)k.DstBlend;
	blendAttachment.alphaBlendOp = VK_BLEND_OP_ADD;
	// A zero mask means "write no colour", not "unspecified". NeL uses that
	// state for real draws (CFlareModel draws its occlusion and draw-query
	// proxy meshes with all writes masked), and every pipeline key carries the
	// current mask, initialised to 0xF, so the key is authoritative here. The
	// old "0 means unset" fallback turned those proxies into untextured white
	// polygons: the draw-query material has depth-compare ALWAYS, which is the
	// hard white hexagon that used to be painted over trees and hillsides at
	// the sun's screen position.
	blendAttachment.colorWriteMask = (VkColorComponentFlags)k.ColorWriteMask;

	VkPipelineColorBlendStateCreateInfo colorBlend;
	memset(&colorBlend, 0, sizeof(colorBlend));
	colorBlend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
	colorBlend.attachmentCount = 1;
	colorBlend.pAttachments = &blendAttachment;

	VkDynamicState dynamicStates[3] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_BLEND_CONSTANTS };
	VkPipelineDynamicStateCreateInfo dynamicState;
	memset(&dynamicState, 0, sizeof(dynamicState));
	dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
	dynamicState.dynamicStateCount = 3;
	dynamicState.pDynamicStates = dynamicStates;

	VkGraphicsPipelineCreateInfo pci;
	memset(&pci, 0, sizeof(pci));
	pci.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
	pci.stageCount = 2;
	pci.pStages = stages;
	pci.pVertexInputState = &vertexInput;
	pci.pInputAssemblyState = &inputAssembly;
	pci.pViewportState = &viewportState;
	pci.pRasterizationState = &raster;
	pci.pMultisampleState = &multisample;
	pci.pDepthStencilState = &depthStencil;
	pci.pColorBlendState = &colorBlend;
	pci.pDynamicState = &dynamicState;
	pci.layout = pipelineLayout;
	pci.renderPass = key.Target ? _OffscreenRenderPass : _RenderPass;
	pci.subpass = 0;

	VkPipeline pipeline = VK_NULL_HANDLE;
	const uint64 pipelineStart = _StatsEnabled ? nowNs() : 0;
	VkResult res = vkCreateGraphicsPipelines(_Device, _VkPipelineCache, 1, &pci, NULL, &pipeline);
	if (_StatsEnabled)
	{
		const uint64 took = nowNs() - pipelineStart;
		_StatsPipelineCreateNs += took;
		++_StatsPipelineCreates;
		if (took > 20 * 1000 * 1000)
			nlinfo("Vulkan: pipeline compile took %.1f ms (mega %d, target %d, vertex flags 0x%x)",
				(double)took / 1e6, (int)key.Mega, (int)key.Target, (uint)key.VertexFlags);
	}
	if (res != VK_SUCCESS)
	{
		nlwarning("Vulkan: vkCreateGraphicsPipelines failed (%d)%s", (int)res,
			key.Mega ? ", retrying on the simple path" : "");
		if (key.Mega && key.UserVP != 0 && key.UserVPInsert != 0)
			_GpuSkin = false; // insert pipelines unavailable: CPU-skin from now on
		if (key.Mega && key.UserVP == 0)
			_MegaEnabled = false;
		if (key.Mega && key.UserVP == 0 && key.UserPP == 0 && key.WaterPP == 0)
		{
			CPipelineKey fallback = key;
			fallback.Mega = 0;
			fallback.MegaCube = 0;
			fallback.MegaSpecular = 0;
			fallback.SimpleCube0 = (_StageTextures[0] && _StageTextures[0]->Cube) ? 1 : 0;
			return getPipeline(fallback);
		}
		return VK_NULL_HANDLE;
	}

	CPipelineVulkan entry;
	entry.Pipeline = pipeline;
	_PipelineCache[k] = entry;
	_LastPipelineLookupValid = true;
	_LastPipelineLookupKey = k;
	_LastPipelineLookupPipeline = pipeline;
	lookup.Key = k;
	lookup.Pipeline = pipeline;
	lookup.Valid = true;
	return pipeline;
}

/// Debug-only fullscreen triangle, used to validate the frame plumbing
/// (render pass, viewport, pipeline and push constants) without the engine.
static const char *s_TestVertexShader =
	"#version 450\n"
	"layout(push_constant) uniform Push {\n"
	"    mat4 mvp;\n"
	"    vec4 color;\n"
	"    vec4 uvTransform;\n"
	"    float alphaRef;\n"
	"    int flags;\n"
	"} pc;\n"
	"layout(location = 0) out vec4 vColor;\n"
	"void main() {\n"
	"    vec2 pos = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);\n"
	"    gl_Position = vec4(pos * 2.0 - 1.0, 0.0, 1.0);\n"
	"    vColor = pc.color;\n"
	"}\n";

// ---------------------------------------------------------------------------
// Contrast / luminosity / gamma post-process (monitor color properties)
// ---------------------------------------------------------------------------

/// Standard fullscreen triangle (same clip positions as drawTestTriangle()):
/// two vertices at (-1,-1) and (3,-1), one at (-1,3).
static const char *s_FinalVertexShader =
	"#version 450\n"
	"layout(location = 0) out vec2 vUv;\n"
	"void main() {\n"
	"    vec2 pos = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);\n"
	"    vec2 clip = pos * 2.0 - 1.0;\n"
	"    vUv = vec2(clip.x * 0.5 + 0.5, clip.y * 0.5 + 0.5);\n"
	"    gl_Position = vec4(clip, 0.0, 1.0);\n"
	"}\n";

/// Per-channel ramp, identical to the Windows SetDeviceGammaRamp formula
/// (contrast around 0.5 with pow(3, contrast), gamma exponent, luminosity
/// offset, clamped to [0, 1]). The contrast scale and gamma exponent are
/// precomputed on the CPU, so the shader needs one pow() per channel instead
/// of two.
static const char *s_FinalFragmentShader =
	"#version 450\n"
	"layout(location = 0) in vec2 vUv;\n"
	"layout(location = 0) out vec4 outColor;\n"
	"layout(binding = 0) uniform sampler2D uScene;\n"
	"layout(push_constant) uniform PushConsts {\n"
	"    vec3 contrastScale;\n"
	"    vec3 luminosity;\n"
	"    vec3 gammaExp;\n"
	"} pc;\n"
	"float ramp(float v, float contrastScale, float luminosity, float gammaExp) {\n"
	"    v = max(0.0, (v - 0.5) * contrastScale + 0.5);\n"
	"    v = pow(v, gammaExp);\n"
	"    v = v + luminosity / 2.0;\n"
	"    return clamp(v, 0.0, 1.0);\n"
	"}\n"
	"void main() {\n"
	"    vec4 color = texture(uScene, vUv);\n"
	"    vec3 value = color.rgb;\n"
	"    value.r = ramp(value.r, pc.contrastScale.r, pc.luminosity.r, pc.gammaExp.r);\n"
	"    value.g = ramp(value.g, pc.contrastScale.g, pc.luminosity.g, pc.gammaExp.g);\n"
	"    value.b = ramp(value.b, pc.contrastScale.b, pc.luminosity.b, pc.gammaExp.b);\n"
	"    outColor = vec4(value, color.a);\n"
	"}\n";

/// Push-constant layout shared with s_FinalFragmentShader. A vec3 in a push
/// constant block occupies 16 bytes (12 + padding), so the three 3-float
/// arrays step by 16 bytes (offsets 0/16/32); the padding is required for the
/// std140/push-constant layout, not just decoration. contrastScale is
/// pow(3, Contrast[c]), gammaExp is the gamma exponent, both computed in
/// recordFinalPass() from the values set by setMonitorColorProperties().
struct SMonColorPushConstants
{
	float contrastScale[3];
	float pad0;
	float luminosity[3];
	float pad1;
	float gammaExp[3];
	float pad2;
};

/// Lazy creation of the final pass: descriptor set layout (one combined image
/// sampler), pipeline layout (with the push constant range), sampler and
/// pipeline. The render pass itself is created in createRenderPass() so the
/// per-image framebuffers can always be built.
bool CDriverVulkan::ensureFinalPass()
{
	if (_FinalPassBroken)
		return false;
	if (_FinalPipeline != VK_NULL_HANDLE)
		return true;

	VkDescriptorSetLayoutBinding binding;
	memset(&binding, 0, sizeof(binding));
	binding.binding = 0;
	binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	binding.descriptorCount = 1;
	binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
	VkDescriptorSetLayoutCreateInfo dslci;
	memset(&dslci, 0, sizeof(dslci));
	dslci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
	dslci.bindingCount = 1;
	dslci.pBindings = &binding;
	if (vkCreateDescriptorSetLayout(_Device, &dslci, NULL, &_FinalDescriptorSetLayout) != VK_SUCCESS)
	{
		nlwarning("Vulkan: vkCreateDescriptorSetLayout(final) failed");
		_FinalDescriptorSetLayout = VK_NULL_HANDLE;
		_FinalPassBroken = true;
		return false;
	}

	VkPushConstantRange pcRange;
	pcRange.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
	pcRange.offset = 0;
	pcRange.size = sizeof(SMonColorPushConstants);
	VkPipelineLayoutCreateInfo plci;
	memset(&plci, 0, sizeof(plci));
	plci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
	plci.setLayoutCount = 1;
	plci.pSetLayouts = &_FinalDescriptorSetLayout;
	plci.pushConstantRangeCount = 1;
	plci.pPushConstantRanges = &pcRange;
	if (vkCreatePipelineLayout(_Device, &plci, NULL, &_FinalPipelineLayout) != VK_SUCCESS)
	{
		nlwarning("Vulkan: vkCreatePipelineLayout(final) failed");
		if (_FinalDescriptorSetLayout) vkDestroyDescriptorSetLayout(_Device, _FinalDescriptorSetLayout, NULL);
		_FinalDescriptorSetLayout = VK_NULL_HANDLE;
		_FinalPipelineLayout = VK_NULL_HANDLE;
		_FinalPassBroken = true;
		return false;
	}

	// Clamp + nearest: samples the scene image 1:1 and must not wrap its edges.
	VkSamplerCreateInfo sci;
	memset(&sci, 0, sizeof(sci));
	sci.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
	sci.magFilter = VK_FILTER_NEAREST;
	sci.minFilter = VK_FILTER_NEAREST;
	sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
	sci.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	sci.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	sci.maxAnisotropy = 1.0f;
	sci.minLod = 0.0f;
	sci.maxLod = 1.0f;
	sci.compareEnable = VK_FALSE;
	if (vkCreateSampler(_Device, &sci, NULL, &_FinalSampler) != VK_SUCCESS)
	{
		nlwarning("Vulkan: vkCreateSampler(final) failed");
		if (_FinalPipelineLayout) vkDestroyPipelineLayout(_Device, _FinalPipelineLayout, NULL);
		_FinalPipelineLayout = VK_NULL_HANDLE;
		if (_FinalDescriptorSetLayout) vkDestroyDescriptorSetLayout(_Device, _FinalDescriptorSetLayout, NULL);
		_FinalDescriptorSetLayout = VK_NULL_HANDLE;
		_FinalSampler = VK_NULL_HANDLE;
		_FinalPassBroken = true;
		return false;
	}

	VkShaderModule vs = VK_NULL_HANDLE;
	VkShaderModule fs = VK_NULL_HANDLE;
	if (!compileShader(s_FinalVertexShader, &vs, true) || !compileShader(s_FinalFragmentShader, &fs, false))
	{
		if (vs) vkDestroyShaderModule(_Device, vs, NULL);
		if (fs) vkDestroyShaderModule(_Device, fs, NULL);
		if (_FinalSampler) vkDestroySampler(_Device, _FinalSampler, NULL);
		_FinalSampler = VK_NULL_HANDLE;
		if (_FinalPipelineLayout) vkDestroyPipelineLayout(_Device, _FinalPipelineLayout, NULL);
		_FinalPipelineLayout = VK_NULL_HANDLE;
		if (_FinalDescriptorSetLayout) vkDestroyDescriptorSetLayout(_Device, _FinalDescriptorSetLayout, NULL);
		_FinalDescriptorSetLayout = VK_NULL_HANDLE;
		_FinalPassBroken = true;
		return false;
	}

	VkPipelineShaderStageCreateInfo stages[2];
	memset(stages, 0, sizeof(stages));
	stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
	stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
	stages[0].module = vs;
	stages[0].pName = "main";
	stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
	stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
	stages[1].module = fs;
	stages[1].pName = "main";

	VkPipelineVertexInputStateCreateInfo vertexInput;
	memset(&vertexInput, 0, sizeof(vertexInput));
	vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;

	VkPipelineInputAssemblyStateCreateInfo inputAssembly;
	memset(&inputAssembly, 0, sizeof(inputAssembly));
	inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
	inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

	VkPipelineViewportStateCreateInfo viewportState;
	memset(&viewportState, 0, sizeof(viewportState));
	viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
	viewportState.viewportCount = 1;
	viewportState.scissorCount = 1;

	VkPipelineRasterizationStateCreateInfo raster;
	memset(&raster, 0, sizeof(raster));
	raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
	raster.polygonMode = VK_POLYGON_MODE_FILL;
	raster.lineWidth = 1.f;
	raster.cullMode = VK_CULL_MODE_NONE;
	raster.frontFace = VK_FRONT_FACE_CLOCKWISE;

	VkPipelineMultisampleStateCreateInfo multisample;
	memset(&multisample, 0, sizeof(multisample));
	multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
	multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

	VkPipelineDepthStencilStateCreateInfo depthStencil;
	memset(&depthStencil, 0, sizeof(depthStencil));
	depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;

	VkPipelineColorBlendAttachmentState blendAttachment;
	memset(&blendAttachment, 0, sizeof(blendAttachment));
	blendAttachment.blendEnable = VK_FALSE;
	blendAttachment.colorWriteMask = 0xF;

	VkPipelineColorBlendStateCreateInfo colorBlend;
	memset(&colorBlend, 0, sizeof(colorBlend));
	colorBlend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
	colorBlend.attachmentCount = 1;
	colorBlend.pAttachments = &blendAttachment;

	VkDynamicState dynamicStates[2] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
	VkPipelineDynamicStateCreateInfo dynamicState;
	memset(&dynamicState, 0, sizeof(dynamicState));
	dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
	dynamicState.dynamicStateCount = 2;
	dynamicState.pDynamicStates = dynamicStates;

	VkGraphicsPipelineCreateInfo pci;
	memset(&pci, 0, sizeof(pci));
	pci.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
	pci.stageCount = 2;
	pci.pStages = stages;
	pci.pVertexInputState = &vertexInput;
	pci.pInputAssemblyState = &inputAssembly;
	pci.pViewportState = &viewportState;
	pci.pRasterizationState = &raster;
	pci.pMultisampleState = &multisample;
	pci.pDepthStencilState = &depthStencil;
	pci.pColorBlendState = &colorBlend;
	pci.pDynamicState = &dynamicState;
	pci.layout = _FinalPipelineLayout;
	pci.renderPass = _FinalPassRenderPass;
	const VkResult pci_result = vkCreateGraphicsPipelines(_Device, _VkPipelineCache, 1, &pci, NULL, &_FinalPipeline);
	vkDestroyShaderModule(_Device, vs, NULL);
	vkDestroyShaderModule(_Device, fs, NULL);
	if (pci_result != VK_SUCCESS)
	{
		nlwarning("Vulkan: final pipeline creation failed (%d)", (int)pci_result);
		if (_FinalSampler) vkDestroySampler(_Device, _FinalSampler, NULL);
		_FinalSampler = VK_NULL_HANDLE;
		if (_FinalPipelineLayout) vkDestroyPipelineLayout(_Device, _FinalPipelineLayout, NULL);
		_FinalPipelineLayout = VK_NULL_HANDLE;
		if (_FinalDescriptorSetLayout) vkDestroyDescriptorSetLayout(_Device, _FinalDescriptorSetLayout, NULL);
		_FinalDescriptorSetLayout = VK_NULL_HANDLE;
		_FinalPipeline = VK_NULL_HANDLE;
		_FinalPassBroken = true;
		return false;
	}
	return true;
}

/// Lazy creation of the final-pass framebuffers (one per swapchain image).
/// Called from beginMainPass() before the scene is rendered, so a failure can
/// fall back to the plain swapchain pass without discarding a frame. The
/// failure is latched; destroySwapchain() clears it for a new swapchain and
/// setMonitorColorProperties() clears it when the ramp is turned off.
bool CDriverVulkan::ensureFinalFramebuffers()
{
	if (_FinalFramebuffersBroken)
		return false;
	if (!_FinalFramebuffers.empty())
		return true;
	if (_SwapchainViews.empty())
		return false;

	_FinalFramebuffers.assign(_SwapchainViews.size(), VK_NULL_HANDLE);
	for (uint i = 0; i < _SwapchainViews.size(); ++i)
	{
		VkFramebufferCreateInfo fci;
		memset(&fci, 0, sizeof(fci));
		fci.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
		fci.renderPass = _FinalPassRenderPass;
		fci.attachmentCount = 1;
		fci.pAttachments = &_SwapchainViews[i];
		fci.width = _SwapchainExtent.width;
		fci.height = _SwapchainExtent.height;
		fci.layers = 1;
		VkFramebuffer framebuffer = VK_NULL_HANDLE;
		if (vkCreateFramebuffer(_Device, &fci, NULL, &framebuffer) != VK_SUCCESS)
		{
			for (uint j = 0; j < _FinalFramebuffers.size(); ++j)
				if (_FinalFramebuffers[j]) vkDestroyFramebuffer(_Device, _FinalFramebuffers[j], NULL);
			_FinalFramebuffers.clear();
			_FinalFramebuffersBroken = true;
			nlwarning("Vulkan: final pass framebuffers unavailable; falling back to the plain swapchain pass.");
			return false;
		}
		_FinalFramebuffers[i] = framebuffer;
	}
	return true;
}

/// End-of-frame present pass: samples the scene target and draws the ramped
/// image into the swapchain image. Runs after vkCmdEndRenderPass() in
/// swapBuffers() and before the screenshot copy, so the screenshot sees the
/// post-processed frame. Returns true when the swapchain image was written;
/// 'transitioned' is set when the first-use barrier was recorded, in which case
/// the image is presentable even if the draw did not happen. On failure before
/// that barrier the image is left untouched.
bool CDriverVulkan::recordFinalPass(VkCommandBuffer cmd, bool &transitioned)
{
	transitioned = false;
	// The main-target choice was made by beginMainPass() and is captured by
	// _ScenePassBeganThisFrame; a live monitor-color change must not switch the
	// target mid-frame.
	if (!_FrameOpen || !_ScenePassBeganThisFrame)
		return false;
	_ScenePassBeganThisFrame = false;

	// A swapchain image starts in UNDEFINED. _FinalPassRenderPass expects
	// PRESENT_SRC_KHR (the layout a presented image is left in); on the first
	// use of each image, transition it once before anything else. This is done
	// ahead of the defensive checks below, so even an early return leaves the
	// image in a presentable layout (stale/undefined content, never an invalid
	// layout), and the caller marks it as presented after the submit.
	if (_ImageIndex < _SwapchainImagePresented.size() && !_SwapchainImagePresented[_ImageIndex])
	{
		VkImageMemoryBarrier initialBarrier;
		memset(&initialBarrier, 0, sizeof(initialBarrier));
		initialBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
		initialBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
		initialBarrier.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
		initialBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		initialBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		initialBarrier.image = _SwapchainImages[_ImageIndex];
		initialBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		initialBarrier.subresourceRange.levelCount = 1;
		initialBarrier.subresourceRange.layerCount = 1;
		initialBarrier.srcAccessMask = 0;
		initialBarrier.dstAccessMask = 0;
		vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
			VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 0, NULL, 0, NULL, 1, &initialBarrier);
		transitioned = true;
	}

	if (!ensureFinalPass())
		return false;

	// Layout invariant: the scene target is scene-only, so its colour image is
	// neither rendered nor sampled by anything but the scene pass and this
	// final pass. beginScenePass() transitions it to COLOR_ATTACHMENT_OPTIMAL;
	// this pass sets it to SHADER_READ_ONLY_OPTIMAL (below), which the next
	// frame's beginScenePass() transitions back. (Within a frame, a resume
	// after an offscreen target happens before this pass.)
	CSceneTargetVulkan &scene = _SceneTargets[_FrameIndex];
	// ensureSceneTarget() is not repeated here: beginScenePass() already created
	// the scene target. The framebuffer check stays as the safety net.
	if (scene.Framebuffer == VK_NULL_HANDLE)
		return false;

	// The framebuffers were created by beginMainPass() -> ensureFinalFramebuffers()
	// before the scene was rendered. This is only a safety net; reaching it means
	// the pass was bypassed (a frame is then discarded rather than drawn wrong).
	if (_FinalFramebuffers.empty() || _ImageIndex >= _FinalFramebuffers.size())
		return false;

	// The scene pass left the colour image in COLOR_ATTACHMENT_OPTIMAL.
	VkImageMemoryBarrier barrier;
	memset(&barrier, 0, sizeof(barrier));
	barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
	barrier.oldLayout = scene.Texture.Layout;
	barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.image = scene.Texture.Image;
	barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
	barrier.subresourceRange.levelCount = 1;
	barrier.subresourceRange.layerCount = 1;
	barrier.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
	barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
	vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
		VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, NULL, 0, NULL, 1, &barrier);
	scene.Texture.Layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

	// Allocate and write the descriptor set before beginning the final pass: if
	// the pool is exhausted, the scene keeps the previous frame (the image is in
	// a valid present layout either way) instead of a DONT_CARE pass over it.
	VkDescriptorSet set = allocDescriptorSet(_FinalDescriptorSetLayout);
	if (set == VK_NULL_HANDLE)
	{
		nlwarning("Vulkan: final pass descriptor allocation failed; falling back to the plain swapchain pass");
		_FinalPassBroken = true;
		return false;
	}
	VkDescriptorImageInfo imageInfo;
	imageInfo.sampler = _FinalSampler;
	imageInfo.imageView = scene.Texture.View;
	imageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	VkWriteDescriptorSet write;
	memset(&write, 0, sizeof(write));
	write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
	write.dstSet = set;
	write.dstBinding = 0;
	write.descriptorCount = 1;
	write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
	write.pImageInfo = &imageInfo;
	vkUpdateDescriptorSets(_Device, 1, &write, 0, NULL);

	VkExtent2D extent = _SwapchainExtent;
	VkRenderPassBeginInfo rbi;
	memset(&rbi, 0, sizeof(rbi));
	rbi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
	rbi.renderPass = _FinalPassRenderPass;
	rbi.framebuffer = _FinalFramebuffers[_ImageIndex];
	rbi.renderArea.offset.x = 0;
	rbi.renderArea.offset.y = 0;
	rbi.renderArea.extent = extent;
	rbi.clearValueCount = 0;
	rbi.pClearValues = NULL;
	vkCmdBeginRenderPass(cmd, &rbi, VK_SUBPASS_CONTENTS_INLINE);

	// Full-screen viewport/scissor: the engine's scissor (set for flare cell
	// clears and the like) must not apply to the present.
	VkViewport vkViewport;
	vkViewport.x = 0.f;
	vkViewport.y = 0.f;
	vkViewport.width = (float)extent.width;
	vkViewport.height = (float)extent.height;
	vkViewport.minDepth = 0.f;
	vkViewport.maxDepth = 1.f;
	vkCmdSetViewport(cmd, 0, 1, &vkViewport);
	VkRect2D scissor;
	scissor.offset.x = 0;
	scissor.offset.y = 0;
	scissor.extent = extent;
	vkCmdSetScissor(cmd, 0, 1, &scissor);

	vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, _FinalPipeline);
	vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, _FinalPipelineLayout, 0, 1, &set, 0, NULL);

	SMonColorPushConstants push;
	memset(&push, 0, sizeof(push));
	for (uint i = 0; i < 3; ++i)
	{
		// One pow() per channel and frame on the CPU instead of two per pixel.
		push.contrastScale[i] = (float)pow(3.0, (double)_MonitorColor.Contrast[i]);
		push.luminosity[i] = _MonitorColor.Luminosity[i];
		push.gammaExp[i] = _MonitorColor.Gamma[i] > 0.0f
			? 1.0f - 3.0f * _MonitorColor.Gamma[i] / 4.0f
			: 1.0f - _MonitorColor.Gamma[i];
	}
	vkCmdPushConstants(cmd, _FinalPipelineLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
	vkCmdDraw(cmd, 3, 1, 0, 0);
	vkCmdEndRenderPass(cmd);
	return true;
}

void CDriverVulkan::drawTestTriangle(VkCommandBuffer cmd)
{
	if (_TestPipeline == VK_NULL_HANDLE)
	{
		VkShaderModule vs = VK_NULL_HANDLE;
		if (!compileShader(s_TestVertexShader, &vs, true))
			return;
		VkPipelineShaderStageCreateInfo stages[2];
		memset(stages, 0, sizeof(stages));
		stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
		stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
		stages[0].module = vs;
		stages[0].pName = "main";
		stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
		stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
		stages[1].module = _FragmentShader;
		stages[1].pName = "main";

		VkPipelineVertexInputStateCreateInfo vertexInput;
		memset(&vertexInput, 0, sizeof(vertexInput));
		vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;

		VkPipelineInputAssemblyStateCreateInfo inputAssembly;
		memset(&inputAssembly, 0, sizeof(inputAssembly));
		inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
		inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

		VkPipelineViewportStateCreateInfo viewportState;
		memset(&viewportState, 0, sizeof(viewportState));
		viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
		viewportState.viewportCount = 1;
		viewportState.scissorCount = 1;

		VkPipelineRasterizationStateCreateInfo raster;
		memset(&raster, 0, sizeof(raster));
		raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
		raster.polygonMode = VK_POLYGON_MODE_FILL;
		raster.lineWidth = 1.f;
		raster.cullMode = VK_CULL_MODE_NONE;
		raster.frontFace = VK_FRONT_FACE_CLOCKWISE;

		VkPipelineMultisampleStateCreateInfo multisample;
		memset(&multisample, 0, sizeof(multisample));
		multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
		multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

		VkPipelineDepthStencilStateCreateInfo depthStencil;
		memset(&depthStencil, 0, sizeof(depthStencil));
		depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;

		VkPipelineColorBlendAttachmentState blendAttachment;
		memset(&blendAttachment, 0, sizeof(blendAttachment));
		blendAttachment.blendEnable = VK_FALSE;
		blendAttachment.colorWriteMask = 0xF;

		VkPipelineColorBlendStateCreateInfo colorBlend;
		memset(&colorBlend, 0, sizeof(colorBlend));
		colorBlend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
		colorBlend.attachmentCount = 1;
		colorBlend.pAttachments = &blendAttachment;

		VkDynamicState dynamicStates[2] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
		VkPipelineDynamicStateCreateInfo dynamicState;
		memset(&dynamicState, 0, sizeof(dynamicState));
		dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
		dynamicState.dynamicStateCount = 2;
		dynamicState.pDynamicStates = dynamicStates;

		VkGraphicsPipelineCreateInfo pci;
		memset(&pci, 0, sizeof(pci));
		pci.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
		pci.stageCount = 2;
		pci.pStages = stages;
		pci.pVertexInputState = &vertexInput;
		pci.pInputAssemblyState = &inputAssembly;
		pci.pViewportState = &viewportState;
		pci.pRasterizationState = &raster;
		pci.pMultisampleState = &multisample;
		pci.pDepthStencilState = &depthStencil;
		pci.pColorBlendState = &colorBlend;
		pci.pDynamicState = &dynamicState;
		pci.layout = _PipelineLayout;
		pci.renderPass = _RenderPass;
		const uint64 testStart = _StatsEnabled ? nowNs() : 0;
		const VkResult testRes = vkCreateGraphicsPipelines(_Device, _VkPipelineCache, 1, &pci, NULL, &_TestPipeline);
		if (_StatsEnabled)
		{
			_StatsPipelineCreateNs += nowNs() - testStart;
			++_StatsPipelineCreates;
		}
		if (testRes != VK_SUCCESS)
		{
			nlwarning("Vulkan: test pipeline creation failed");
			return;
		}
	}

	SPushConstants push;
	memset(&push, 0, sizeof(push));
	push.Color[0] = 1.f;
	push.Color[1] = 0.f;
	push.Color[2] = 1.f;
	push.Color[3] = 1.f;
	vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, _TestPipeline);
	vkCmdPushConstants(cmd, _PipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
	vkCmdDraw(cmd, 3, 1, 0, 0);
}

// ---------------------------------------------------------------------------
// Vertex buffers
// ---------------------------------------------------------------------------

CVBDrvInfosVulkan::CVBDrvInfosVulkan(CDriverVulkan *drv, ItVBDrvInfoPtrList it, CVertexBuffer *vb)
	: IVBDrvInfos(drv, it, vb)
	, _Dynamic(false)
	, _SlotCount(1)
	, _Slot(0)
	, _LockFrame(~0ull)
	, _Drawn(false)
	, _CopyOnWrite(false)
	, _DrawFrame(~0ull)
	, _DrawBufferFrame(~0ull)
	, _DrawBufferGeneration(0)
	, _CoWFrame(~0ull)
	, _CoWGeneration(0)
	, _CoWBuffer(VK_NULL_HANDLE)
	, _CoWOffset(0)
	, _CoWDrawn(false)
	, _PartialWrite(false)
	, _DirtyBegin(0)
	, _DirtyEnd(0)
	, _LockBegin(0)
	, _LockEnd(0)
	, _WrittenHighWater(0)
	, _TailFilled(0)
	, _ShadowEnabled(false)
	, _ShadowBegin(0)
	, _ShadowEnd(0)
	, _ShadowDirty(false)
	, _ShadowPersistentDirty(false)
	, _DrawBuffer(VK_NULL_HANDLE)
	, _DrawOffset(0)
	, _Size(0)
	, _FullRewrite(false)
	, _FullRewriteTransient(false)
	, _PartialDirtyPending(false)
	, _SpillBuffer(VK_NULL_HANDLE)
	, _SpillMemory(VK_NULL_HANDLE)
	, _SpillMapped(NULL)
	, _SpillDrawFrame(~0ull)
{
	for (uint i = 0; i < MaxSlots; ++i)
	{
		_VertexBuffer[i] = VK_NULL_HANDLE;
		_Memory[i] = VK_NULL_HANDLE;
		_Mapped[i] = NULL;
		_SlotFrame[i] = ~0ull;
	}

	// Buffers the engine rewrites while a previous draw or frame can still be
	// reading them need more than one copy. Streams are rewritten every frame
	// (their contents are undefined after swapBuffers), so they live in the
	// per-frame vertex ring; FullRewrite buffers keep their contents between
	// rewrites and use one persisted buffer per frame in flight.
	switch (vb ? vb->getBufferUsage() : CVertexBuffer::CpuReadWrite)
	{
	case CVertexBuffer::FullStream:
	case CVertexBuffer::SmallStream:
		_Dynamic = true;
		_SlotCount = 0;
		break;
	case CVertexBuffer::FullRewrite:
		_Dynamic = false;
		_SlotCount = MaxSlots;
		_FullRewrite = true;
		break;
	case CVertexBuffer::CpuReadWrite:
		// The engine rewrites this buffer when it wants (MRM geomorph runs
		// before every instance's draws), and expects the driver to keep the
		// already recorded draws on the vertices they were recorded with.
		_Dynamic = false;
		_SlotCount = 1;
		_CopyOnWrite = true;
		// The engine writes these vertices several times per frame; let it
		// write cached host memory (the shadow) and copy from there, instead of
		// writing a write-combined ring slice and reading that back.
		_ShadowEnabled = drv && drv->vbShadowEnabled();
		break;
	case CVertexBuffer::PartialWrite:
	case CVertexBuffer::UnsynchronizedWrite:
		// The engine rewrites parts of it while frames in flight may still read
		// the same memory (landscape tiles/fars, vegetation). Keep a CPU shadow
		// and two persistent mapped GPU slots: each frame copies only the dirty
		// pages into its slot, and the other slot keeps what an in-flight frame
		// reads. NLVK_NO_PARTIAL_UPLOAD=1 keeps the old write-through for A/B.
		_Dynamic = false;
		_PartialWrite = drv && drv->partialUploadEnabled();
		_SlotCount = _PartialWrite ? MaxSlots : 1;
		break;
	default:
		_Dynamic = false;
		_SlotCount = 1;
		break;
	}
}

CVBDrvInfosVulkan::~CVBDrvInfosVulkan()
{
	if (VertexBufferPtr)
		VertexBufferPtr->setLocation(CVertexBuffer::NotResident);
	CDriverVulkan *driver = static_cast<CDriverVulkan *>(_Driver);
	if (driver && driver->getDevice())
	{
		// The buffers may still be referenced by a recorded or in-flight frame.
		for (uint i = 0; i < _SlotCount; ++i)
			if (_VertexBuffer[i])
				driver->deferDestroyBuffer(_VertexBuffer[i], _Memory[i]);
		if (_SpillBuffer)
			driver->deferDestroyBuffer(_SpillBuffer, _SpillMemory);
	}
}

void CVBDrvInfosVulkan::retireFullRewriteSpill()
{
	if (_SpillBuffer == VK_NULL_HANDLE && _SpillMemory == VK_NULL_HANDLE)
	{
		_SpillMapped = NULL;
		_SpillDrawFrame = ~0ull;
		return;
	}
	CDriverVulkan *driver = static_cast<CDriverVulkan *>(_Driver);
	if (driver && driver->getDevice() && _SpillBuffer != VK_NULL_HANDLE)
		driver->deferDestroyBuffer(_SpillBuffer, _SpillMemory);
	_SpillBuffer = VK_NULL_HANDLE;
	_SpillMemory = VK_NULL_HANDLE;
	_SpillMapped = NULL;
	_SpillDrawFrame = ~0ull;
}

void CVBDrvInfosVulkan::ensureCapacity(uint32 size)
{
	if (size <= _Size)
		return;
	_Size = size;

	// Ring-backed buffers only need the size: their storage is carved out of
	// the driver's vertex ring on every lock.
	if (_Dynamic)
		return;

	// A PartialWrite buffer keeps its content in a host shadow, plus two
	// persistent mapped buffers (one per frame slot) that receive only the dirty
	// pages. resize() preserves the shadow prefix; new slots are allocated below
	// and all pages are marked dirty so their contents are filled from the shadow
	// before the first draw.
	if (_PartialWrite)
		_Shadow.resize(size, 0);
	// CpuReadWrite: the engine's write target is a cached host shadow. The ring
	// slice is copied straight from it; the persistent buffer is only the
	// fallback for a frame without a slice, so it is synced lazily (see
	// syncShadowToPersistent()).
	if (_CopyOnWrite && _ShadowEnabled)
	{
		_WriteShadow.resize(size, 0);
		_ShadowDirty = true;
		_ShadowPersistentDirty = true;
	}

	CDriverVulkan *driver = static_cast<CDriverVulkan *>(_Driver);
	VkDevice device = driver->getDevice();
	// A FullRewrite spill buffer has the old size; its content is superseded by
	// the new backing allocated below.
	if (_FullRewrite)
	{
		retireFullRewriteSpill();
		_FullRewriteTransient = false;
	}
	for (uint slot = 0; slot < _SlotCount; ++slot)
	{
		if (_VertexBuffer[slot])
		{
			// The buffer may still be referenced by a recorded or in-flight
			// frame: destroy it at the next frame boundary, never immediately.
			driver->deferDestroyBuffer(_VertexBuffer[slot], _Memory[slot]);
			_VertexBuffer[slot] = VK_NULL_HANDLE;
			_Memory[slot] = VK_NULL_HANDLE;
			_Mapped[slot] = NULL;
		}
	}

	for (uint slot = 0; slot < _SlotCount; ++slot)
	{
		VkBufferCreateInfo bci;
		memset(&bci, 0, sizeof(bci));
		bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
		bci.size = size;
		bci.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
		bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
		if (vkCreateBuffer(device, &bci, NULL, &_VertexBuffer[slot]) != VK_SUCCESS)
		{
			nlwarning("Vulkan: vertex buffer creation failed (%u bytes)", size);
			_VertexBuffer[slot] = VK_NULL_HANDLE;
			continue;
		}
		VkMemoryRequirements req;
		vkGetBufferMemoryRequirements(device, _VertexBuffer[slot], &req);
		VkMemoryAllocateInfo mai;
		memset(&mai, 0, sizeof(mai));
		mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
		mai.allocationSize = req.size;
		// A CpuReadWrite buffer is read back by the CPU: lock() snapshots it into
		// the vertex ring on every frame the engine rewrites it. The memory type
		// findMemoryType() picks by default (the first host-visible coherent one)
		// is uncached on RADV, and an uncached read runs at ~0.33 GB/s there,
		// i.e. ~0.4 ms per 128 KiB snapshot - which is the whole F1 regression.
		// Ask for cached host memory when the device has it: the GPU reads it
		// just as well and the engine's writes get cheaper too. NLVK_VB_UNCACHED=1
		// keeps the old memory type for A/B runs.
		static const bool cachedHostMemory = NLVULKAN::nlvkDevEnv("NLVK_VB_UNCACHED") == NULL;
		static bool loggedCoWMemory = false;
		const VkMemoryPropertyFlags memProps = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
		const VkMemoryPropertyFlags wantCached = (_CopyOnWrite && cachedHostMemory) ? VK_MEMORY_PROPERTY_HOST_CACHED_BIT : 0;
		mai.memoryTypeIndex = driver->findMemoryType(req.memoryTypeBits, memProps, wantCached);
		if (_CopyOnWrite && !loggedCoWMemory)
		{
			// One line, once: the measurement run must be able to tell which
			// memory these buffers got.
			loggedCoWMemory = true;
			nlinfo("Vulkan: CpuReadWrite vertex buffers use memory type %u (%s), %u bytes",
				mai.memoryTypeIndex,
				wantCached ? "host cached" : "host uncached (NLVK_VB_UNCACHED or no cached type)",
				size);
		}
		if (vkAllocateMemory(device, &mai, NULL, &_Memory[slot]) != VK_SUCCESS)
		{
			nlwarning("Vulkan: vertex buffer memory allocation failed (%u bytes)", size);
			vkDestroyBuffer(device, _VertexBuffer[slot], NULL);
			_VertexBuffer[slot] = VK_NULL_HANDLE;
			continue;
		}
		if (vkBindBufferMemory(device, _VertexBuffer[slot], _Memory[slot], 0) != VK_SUCCESS)
		{
			nlwarning("Vulkan: vertex buffer memory bind failed (%u bytes)", size);
			vkDestroyBuffer(device, _VertexBuffer[slot], NULL);
			vkFreeMemory(device, _Memory[slot], NULL);
			_VertexBuffer[slot] = VK_NULL_HANDLE;
			_Memory[slot] = VK_NULL_HANDLE;
			_Mapped[slot] = NULL;
			continue;
		}
		if (vkMapMemory(device, _Memory[slot], 0, VK_WHOLE_SIZE, 0, &_Mapped[slot]) != VK_SUCCESS || _Mapped[slot] == NULL)
		{
			nlwarning("Vulkan: vertex buffer memory map failed (%u bytes)", size);
			_Mapped[slot] = NULL;
			vkDestroyBuffer(device, _VertexBuffer[slot], NULL);
			vkFreeMemory(device, _Memory[slot], NULL);
			_VertexBuffer[slot] = VK_NULL_HANDLE;
			_Memory[slot] = VK_NULL_HANDLE;
			continue;
		}
	}
	_Slot = 0;
	for (uint i = 0; i < MaxSlots; ++i)
		_SlotFrame[i] = ~0ull;
	_LockFrame = ~0ull;
	_Drawn = false;
	_DrawBuffer = _PartialWrite ? VK_NULL_HANDLE : _VertexBuffer[_Slot];
	_DrawOffset = 0;
	_PartialDirtyPending = false;
	if (_PartialWrite)
		partialMarkAllDirty();
}

void CVBDrvInfosVulkan::partialMarkDirty(uint32 begin, uint32 end)
{
	const uint32 shadowSize = (uint32)_Shadow.size();
	if (shadowSize == 0 || end <= begin || begin >= shadowSize)
		return;
	if (end > shadowSize)
		end = shadowSize;
	const uint32 firstPage = begin / PartialDirtyPage;
	const uint32 endPage = (end + PartialDirtyPage - 1) / PartialDirtyPage;
	const uint32 words = (shadowSize + PartialDirtyPage * 64 - 1) / (PartialDirtyPage * 64);
	for (uint slot = 0; slot < _SlotCount && slot < MaxSlots; ++slot)
	{
		std::vector<uint64> &bits = _PartialDirty[slot];
		if (bits.size() != words)
			bits.resize(words, ~(uint64)0);
		for (uint32 p = firstPage; p < endPage; ++p)
			bits[p >> 6] |= (uint64)1 << (p & 63);
	}
}

void CVBDrvInfosVulkan::partialMarkAllDirty()
{
	const uint32 shadowSize = (uint32)_Shadow.size();
	const uint32 words = (shadowSize + PartialDirtyPage * 64 - 1) / (PartialDirtyPage * 64);
	for (uint slot = 0; slot < _SlotCount && slot < MaxSlots; ++slot)
		_PartialDirty[slot].assign(words, ~(uint64)0);
}

bool CVBDrvInfosVulkan::partialHasDirty(uint32 slot) const
{
	if (slot >= _SlotCount || slot >= MaxSlots)
		return false;
	const std::vector<uint64> &bits = _PartialDirty[slot];
	for (size_t w = 0; w < bits.size(); ++w)
		if (bits[w] != 0)
			return true;
	return false;
}

uint32 CVBDrvInfosVulkan::partialApplyDirty(uint32 slot)
{
	if (slot >= _SlotCount || slot >= MaxSlots || _Mapped[slot] == NULL)
		return 0;
	std::vector<uint64> &bits = _PartialDirty[slot];
	const uint32 shadowSize = (uint32)_Shadow.size();
	uint32 copied = 0;
	for (size_t w = 0; w < bits.size(); ++w)
	{
		uint64 val = bits[w];
		if (val == 0)
			continue;
		bits[w] = 0;
		uint bit = 0;
		while (bit < 64)
		{
			while (bit < 64 && (val & ((uint64)1 << bit)) == 0)
				++bit;
			if (bit >= 64)
				break;
			const uint32 runStart = bit;
			++bit;
			while (bit < 64 && (val & ((uint64)1 << bit)) != 0)
				++bit;
			const uint32 runEnd = bit;
			const uint64 byteStart = (uint64)((uint32)w * 64 + runStart) * PartialDirtyPage;
			if (byteStart >= shadowSize)
				continue;
			uint64 byteEnd = (uint64)((uint32)w * 64 + runEnd) * PartialDirtyPage;
			if (byteEnd > shadowSize)
				byteEnd = shadowSize;
			const uint32 len = (uint32)(byteEnd - byteStart);
			memcpy((uint8 *)_Mapped[slot] + byteStart, &_Shadow[0] + byteStart, len);
			copied += len;
		}
	}
	return copied;
}

bool CVBDrvInfosVulkan::absorbPartialDirty(CVertexBuffer &vb)
{
	if (!_PartialWrite || _Shadow.empty())
		return false;
	bool anyDirty = false;
	const std::vector<CVertexBuffer::CDirtyRange> &ranges = vb.getDirtyRanges();
	for (size_t i = 0; i < ranges.size(); ++i)
	{
		partialMarkDirty(ranges[i].Begin, ranges[i].End);
		anyDirty = true;
	}
	if (!ranges.empty())
		vb.clearDirtyRanges();
	if (hasDirty())
	{
		partialMarkDirty(_DirtyBegin, _DirtyEnd);
		clearDirty();
		anyDirty = true;
	}
	if (anyDirty)
		_PartialDirtyPending = true;
	return anyDirty;
}

uint8 *CVBDrvInfosVulkan::lock(uint begin, uint end, bool readOnly)
{
	CDriverVulkan *driver = static_cast<CDriverVulkan *>(_Driver);
	if (_Dynamic)
	{
		if (readOnly)
		{
			if (!driver->vertexRingMapped())
				return NULL;
			return (uint8 *)driver->vertexRingMapped() + _DrawOffset + begin;
		}
		const uint32 offset = driver->allocVertexRing(_Size, VertexBufferPtr ? VertexBufferPtr->getName().c_str() : "");
		if (offset == 0xFFFFFFFFu)
		{
			// The ring is at its cap or could not grow (VRAM pressure). This is
			// a dynamic buffer: it has no persistent copy, and the engine writes
			// through the pointer returned below, so returning NULL would crash
			// it. Hand out a dedicated host-visible buffer instead; the draw
			// binds that buffer and the frame stays complete.
			void *mapped = NULL;
			VkBuffer buffer = driver->createDedicatedVertexUpload(_Size, mapped);
			if (buffer == VK_NULL_HANDLE || mapped == NULL)
			{
				// The dedicated allocation failed too: there is no memory to
				// write this buffer into. The engine may not survive a NULL
				// return, but this is not silent null-pointer arithmetic any
				// more.
				static bool warned = false;
				if (!warned)
				{
					warned = true;
					nlwarning("Vulkan: vertex ring exhausted and the %u-byte fallback upload buffer could not be allocated; a dynamic vertex buffer lock() returns NULL",
						_Size);
				}
				_DrawBuffer = VK_NULL_HANDLE;
				_DrawOffset = 0;
				_DrawBufferFrame = ~0ull;
				return NULL;
			}
			_DrawBuffer = buffer;
			_DrawOffset = 0;
			_DrawBufferFrame = driver->getSwapBufferCounter();
			_DrawBufferGeneration = driver->vertexRingGeneration();
			return (uint8 *)mapped + begin;
		}
		_DrawBuffer = driver->vertexRingBuffer();
		_DrawOffset = offset;
		_DrawBufferFrame = driver->getSwapBufferCounter();
		_DrawBufferGeneration = driver->vertexRingGeneration();
		if (!driver->vertexRingMapped())
			return NULL;
		return (uint8 *)driver->vertexRingMapped() + offset + begin;
	}

	// PartialWrite / UnsynchronizedWrite: hand out the host shadow. Writing into
	// the GPU copy here is what tears the landscape (F2); the shadow is uploaded
	// in order by flushPartialWrites().
	if (_PartialWrite && !_Shadow.empty())
	{
		if (!readOnly)
		{
			_LockBegin = begin;
			_LockEnd = end ? end : (uint32)_Shadow.size();
			if (_LockEnd > _Shadow.size())
				_LockEnd = (uint32)_Shadow.size();
			if (_LockBegin > _LockEnd)
				_LockBegin = _LockEnd;
			if (_LockEnd > _WrittenHighWater)
				_WrittenHighWater = _LockEnd;
		}
		return &_Shadow[begin];
	}

	// CpuReadWrite with the write shadow: the engine writes cached host memory
	// and unlock() mirrors the span into the persistent buffer. The draws get
	// their ring slice in beginVertexDraw(), after the write, so a slice always
	// holds the content the draw was recorded with.
	if (_CopyOnWrite && _ShadowEnabled && !_WriteShadow.empty())
	{
		if (!readOnly)
		{
			_ShadowBegin = begin;
			_ShadowEnd = end ? end : (uint32)_WriteShadow.size();
			if (_ShadowEnd > _WriteShadow.size())
				_ShadowEnd = (uint32)_WriteShadow.size();
			if (_ShadowBegin > _ShadowEnd)
				_ShadowBegin = _ShadowEnd;
		}
		return &_WriteShadow[begin];
	}

	// CpuReadWrite buffers are rewritten in place by the engine, several times
	// per frame and before the draws that read them (skinning, morphing, MRM
	// geomorph). This buffer is the GPU's source, so an in-place write would
	// also change the vertices of draws already recorded - another instance of
	// the same shape at another LOD (the totem spikes), or the same instance
	// earlier in the frame.
	//
	// The driver gives each such buffer ONE ring slice per frame and lets every
	// write accumulate in it; the copy is only renewed when the slice has
	// already been drawn (a recorded draw must keep the vertices it was
	// recorded with), or when the frame changed and a frame in flight can still
	// read the persistent copy. That is GL3's shadow buffer, minus the upload.
	//
	// NLVK_NO_VB_SNAPSHOT=1 restores the old write-through behaviour for A/B
	// runs (the MRM spikes come back when two instances of a shape are at
	// different LODs; use it to tell a snapshot problem from a shader/ring one).
	const bool snapshotEnabled = driver && driver->vbSnapshotsEnabled();
	if (_CopyOnWrite && _Size && driver && snapshotEnabled && !_ShadowEnabled && _Mapped[_Slot])
	{
		driver->countVBCoWLock();
		const uint64 now = driver->getSwapBufferCounter();
		const uint32 ringGeneration = driver->vertexRingGeneration();
		if (_CoWFrame != now || _CoWGeneration != ringGeneration)
			resetCoW();
		bool haveSlice = (_CoWFrame == now && _CoWGeneration == ringGeneration && _CoWBuffer != VK_NULL_HANDLE);
		void *ring = driver->vertexRingMapped();
		if (readOnly)
		{
			// F3: a read has to see the engine's current data, which lives in
			// this frame's slice once there is one - not in the persistent copy.
			_DrawBuffer = haveSlice ? _CoWBuffer : _VertexBuffer[_Slot];
			_DrawOffset = haveSlice ? _CoWOffset : 0;
			_DrawBufferFrame = now;
			_DrawBufferGeneration = ringGeneration;
			return (uint8 *)(haveSlice ? ring : _Mapped[_Slot]) + _DrawOffset + begin;
		}

		// A write. Keep accumulating into this frame's slice while no draw has
		// used it; otherwise take a fresh copy of the current content.
		const bool inUse = haveSlice || (_DrawFrame != ~0ull && _DrawFrame + 3 > now);
		const bool needCopy = !haveSlice || _CoWDrawn;
		const uint32 copyBytes = copyLength();
		if (inUse && needCopy && copyBytes != 0)
		{
			const uint64 statsStart = driver->statsEnabled() ? nowNs() : 0;
			const uint32 ringOffset = driver->allocVertexRing(copyBytes, VertexBufferPtr ? VertexBufferPtr->getName().c_str() : "");
			ring = driver->vertexRingMapped();
			const uint64 statsAlloc = statsStart ? nowNs() : 0;
			if (ringOffset != 0xFFFFFFFFu && ring)
			{
				// Source: the existing slice when this frame already wrote into
				// it (the accumulation F1 is about), the persistent copy
				// otherwise. The persistent copy is plain mapped memory: on
				// RADV the memory type findMemoryType() picks for it is
				// uncached, so reading it back costs ~0.4 ms per 128 KiB,
				// while reading a ring slice is the same kind of memory.
				const bool fromPersistent = !haveSlice;
				const uint8 *src = haveSlice ? (const uint8 *)ring + _CoWOffset
					: (const uint8 *)_Mapped[_Slot];
				memcpy((uint8 *)ring + ringOffset, src, copyBytes);
				if (statsStart)
					driver->countVBSnapshot(copyBytes, fromPersistent, statsAlloc - statsStart, nowNs() - statsStart);
				_CoWBuffer = driver->vertexRingBuffer();	// the ring may have grown
				_CoWOffset = ringOffset;
				_CoWFrame = now;
				_CoWGeneration = driver->vertexRingGeneration();
				_CoWDrawn = false;
				haveSlice = true;
			}
			else
			{
				// F5: never fall back to write-through silently. The vertices of
				// recorded draws would change under them; log, count, and keep
				// the state consistent so the frame degrades to "no snapshot"
				// instead of corrupting silently.
				driver->countVBSnapshotFail();
				resetCoW();
				_Drawn = false;
				_DrawBuffer = _VertexBuffer[_Slot];
				_DrawOffset = 0;
				_DrawBufferFrame = ~0ull;
				_DrawBufferGeneration = 0;
				return (uint8 *)_Mapped[_Slot] + begin;
			}
		}

		if (_CoWFrame == now && _CoWGeneration == driver->vertexRingGeneration() && _CoWBuffer != VK_NULL_HANDLE)
		{
			_DrawBuffer = _CoWBuffer;
			_DrawOffset = _CoWOffset;
			_DrawBufferFrame = now;
			_DrawBufferGeneration = _CoWGeneration;
			_Drawn = false;
			return (uint8 *)driver->vertexRingMapped() + _CoWOffset + begin;
		}
		// Nothing references the persistent copy and this frame has no slice:
		// write through (load-time uploads, a buffer drawn several frames ago).
	}

	if (_FullRewrite)
	{
		// FullRewrite buffers keep their content between rewrites and are
		// rewritten occasionally (water geometry, skinning streams). Two
		// persistent mapped slots are rotated so a frame still in flight reads
		// the copy it was recorded with. Slots are stamped when a draw actually
		// reads them (markDrawn), not on lock: a slot is safe only once no
		// recorded draw in this command buffer and no in-flight frame can still
		// read it. If both slots are busy, orphan the write into a fresh spill
		// buffer (kept as the latest content, retired by deferred destruction
		// when replaced) or, if that allocation fails, a vertex-ring slice.
		const uint64 now = driver ? driver->getSwapBufferCounter() : 0;
		const uint32 slotCount = std::min(_SlotCount, MaxSlots);
		const bool haveSpill = (_SpillBuffer != VK_NULL_HANDLE && _SpillMapped != NULL);
		auto scratchFallback = [&](uint begin) -> uint8 *
		{
			const size_t size = std::max<size_t>(_Size, 1);
			if (_FullRewriteScratch.size() < size)
				_FullRewriteScratch.resize(size);
			_DrawBuffer = VK_NULL_HANDLE;
			_DrawOffset = 0;
			_DrawBufferFrame = now;
			_DrawBufferGeneration = driver ? driver->vertexRingGeneration() : 0;
			_LockFrame = now;
			_Drawn = false;
			_FullRewriteTransient = true;
			return _FullRewriteScratch.data() + begin;
		};

		if (readOnly)
		{
			if (_FullRewriteTransient)
			{
				if (driver && _DrawBuffer == driver->vertexRingBuffer() && _DrawBufferFrame == now
					&& _DrawBufferGeneration == driver->vertexRingGeneration())
				{
					void *ring = driver->vertexRingMapped();
					if (ring != NULL)
						return (uint8 *)ring + _DrawOffset + begin;
				}
				return scratchFallback(begin);
			}
			if (haveSpill)
			{
				_DrawBuffer = _SpillBuffer;
				_DrawOffset = 0;
				_DrawBufferFrame = now;
				_DrawBufferGeneration = driver ? driver->vertexRingGeneration() : 0;
				return (uint8 *)_SpillMapped + begin;
			}
			if (_Slot < slotCount && _VertexBuffer[_Slot] != VK_NULL_HANDLE && _Mapped[_Slot] != NULL)
			{
				_DrawBuffer = _VertexBuffer[_Slot];
				_DrawOffset = 0;
				_DrawBufferFrame = now;
				_DrawBufferGeneration = driver ? driver->vertexRingGeneration() : 0;
				return (uint8 *)_Mapped[_Slot] + begin;
			}
			return NULL;
		}

		// During an open frame beginFrame() already waited the fence of frame
		// now-2, so draws at now and now-1 may still read a buffer. Between
		// frames the next beginFrame() has not waited anything yet and two
		// submissions (now-1 and now-2) can still be in flight: use the same
		// three-frame window as deferred destruction there.
		const uint64 safeMargin = (driver && driver->isFrameOpen()) ? 2 : 3;
		auto slotUsable = [&](uint s) {
			return s < slotCount && _VertexBuffer[s] != VK_NULL_HANDLE && _Mapped[s] != NULL;
		};
		auto slotSafe = [&](uint s) {
			return _SlotFrame[s] == ~0ull || _SlotFrame[s] + safeMargin <= now;
		};
		auto spillSafe = [&]() {
			return _SpillDrawFrame == ~0ull || _SpillDrawFrame + safeMargin <= now;
		};
		const uint32 usedBytes = copyLength();
		const bool fullRewrite = (begin == 0 && (end == 0 || end >= usedBytes));
		auto selectDraw = [&](VkBuffer buffer, uint32 offset, uint8 *mapped) -> uint8 *
		{
			_DrawBuffer = buffer;
			_DrawOffset = offset;
			_DrawBufferFrame = now;
			_DrawBufferGeneration = driver ? driver->vertexRingGeneration() : 0;
			_LockFrame = now;
			_Drawn = false;
			return mapped + begin;
		};
		auto contentSource = [&]() -> const uint8 *
		{
			if (haveSpill)
				return (const uint8 *)_SpillMapped;
			if (_FullRewriteTransient)
			{
				if (driver && _DrawBuffer == driver->vertexRingBuffer() && _DrawBufferFrame == now
					&& _DrawBufferGeneration == driver->vertexRingGeneration())
				{
					void *ring = driver->vertexRingMapped();
					if (ring != NULL)
						return (const uint8 *)ring + _DrawOffset;
				}
				return NULL;
			}
			return (_Slot < slotCount && _Mapped[_Slot] != NULL) ? (const uint8 *)_Mapped[_Slot] : NULL;
		};
		auto copyCurrentTo = [&](uint8 *dest) -> bool {
			if (fullRewrite || dest == NULL || usedBytes == 0)
				return true;
			const uint8 *src = contentSource();
			if (src == NULL)
				return false;
			if (src != dest)
				memcpy(dest, src, usedBytes);
			return true;
		};
		if (!fullRewrite && usedBytes != 0 && contentSource() == NULL)
		{
			static int remainNoContent = 5;
			if (remainNoContent > 0)
			{
				--remainNoContent;
				nlwarning("Vulkan: FullRewrite vertex buffer '%s' lost its transient backing and a partial lock cannot preserve its content; serving host scratch and skipping the draw",
					VertexBufferPtr ? VertexBufferPtr->getName().c_str() : "unnamed");
			}
			return scratchFallback(begin);
		}

		// Reuse the latest backing when it is still safe to write in place.
		if (haveSpill && spillSafe())
		{
			_FullRewriteTransient = false;
			return selectDraw(_SpillBuffer, 0, (uint8 *)_SpillMapped);
		}
		if (!_FullRewriteTransient && !haveSpill && slotUsable(_Slot) && slotSafe(_Slot))
			return selectDraw(_VertexBuffer[_Slot], 0, (uint8 *)_Mapped[_Slot]);

		// Otherwise move to another persistent slot no draw can still reference.
		// A partial rewrite into a slot that does not hold the current content
		// must first copy the untouched bytes over.
		uint candidates[MaxSlots];
		uint candidateCount = 0;
		if (_Slot < slotCount)
			candidates[candidateCount++] = _Slot;
		for (uint s = 0; s < slotCount; ++s)
			if (s != _Slot)
				candidates[candidateCount++] = s;
		for (uint c = 0; c < candidateCount; ++c)
		{
			const uint s = candidates[c];
			if (!slotUsable(s) || !slotSafe(s))
				continue;
			uint8 *dest = (uint8 *)_Mapped[s];
			if (!copyCurrentTo(dest))
				continue;
			if (haveSpill)
				retireFullRewriteSpill();
			_FullRewriteTransient = false;
			_Slot = s;
			return selectDraw(_VertexBuffer[s], 0, dest);
		}

		// Both persistent slots are still referenced: allocate fresh backing,
		// preserving the current content for a partial lock.
		if (driver && _Size != 0)
		{
			VkDeviceMemory newMemory = VK_NULL_HANDLE;
			void *newMapped = NULL;
			VkBuffer newBuffer = driver->createMappedVertexBuffer(_Size, newMemory, newMapped);
			if (newBuffer != VK_NULL_HANDLE && newMapped != NULL)
			{
				if (!fullRewrite && usedBytes != 0)
				{
					const uint8 *src = contentSource();
					if (src != NULL)
						memcpy(newMapped, src, usedBytes);
				}
				if (haveSpill)
					retireFullRewriteSpill();
				_SpillBuffer = newBuffer;
				_SpillMemory = newMemory;
				_SpillMapped = newMapped;
				_SpillDrawFrame = ~0ull;
				_FullRewriteTransient = false;
				return selectDraw(newBuffer, 0, (uint8 *)newMapped);
			}

			// Allocation failed: fall back to a slice of this frame's vertex
			// ring. The slice is valid for the current frame's draws only.
			const uint32 ringOffset = driver->allocVertexRing(_Size, VertexBufferPtr ? VertexBufferPtr->getName().c_str() : "");
			void *ring = driver->vertexRingMapped();
			if (ringOffset != 0xFFFFFFFFu && ring != NULL)
			{
				if (!fullRewrite && usedBytes != 0)
				{
					const uint8 *src = contentSource();
					if (src == NULL)
					{
						// allocVertexRing() grew the ring and invalidated the
						// old transient slice; the untouched bytes cannot be
						// preserved, so do not hand out a partial slice.
						static int remainRingGrowWarn = 5;
						if (remainRingGrowWarn > 0)
						{
							--remainRingGrowWarn;
							nlwarning("Vulkan: FullRewrite vertex buffer '%s' grew the vertex ring during fallback and lost its transient backing; partial lock cannot preserve its content; serving host scratch and skipping the draw",
								VertexBufferPtr ? VertexBufferPtr->getName().c_str() : "unnamed");
						}
						return scratchFallback(begin);
					}
					memcpy((uint8 *)ring + ringOffset, src, usedBytes);
				}
				if (haveSpill)
					retireFullRewriteSpill();
				_FullRewriteTransient = true;
				return selectDraw(driver->vertexRingBuffer(), ringOffset, (uint8 *)ring + ringOffset);
			}
		}

		static int remainWarnings = 5;
		if (remainWarnings > 0)
		{
			--remainWarnings;
			nlwarning("Vulkan: FullRewrite vertex buffer '%s' has no free slot and could not allocate a %u-byte orphan buffer or ring slice; serving host scratch and skipping the draw",
				VertexBufferPtr ? VertexBufferPtr->getName().c_str() : "unnamed", _Size);
		}
		return scratchFallback(begin);
	}

	// Static buffers use one persistent copy. (FullRewrite, PartialWrite and
	// CpuReadWrite have their own paths above.)
	_Drawn = false;
	_DrawBuffer = (_Slot < _SlotCount && _Slot < MaxSlots) ? _VertexBuffer[_Slot] : VK_NULL_HANDLE;
	_DrawOffset = 0;
	_DrawBufferFrame = driver ? driver->getSwapBufferCounter() : ~0ull;
	_DrawBufferGeneration = driver ? driver->vertexRingGeneration() : 0;
	if (_Slot >= _SlotCount || _Slot >= MaxSlots || !_Mapped[_Slot])
		return NULL;
	return (uint8 *)_Mapped[_Slot] + begin;
}

void CVBDrvInfosVulkan::unlock(uint begin, uint end)
{
	// CpuReadWrite write shadow: only mark the cached shadow dirty. The
	// persistent buffer is synced lazily if a fallback draw actually needs it;
	// mirroring here made every unlock() copy the whole locked span (the Goo
	// fog locked/unlocked its big buffer hundreds of times per frame, 700+
	// MiB/frame of memcpy for content the ring slice never reads).
	if (_CopyOnWrite && _ShadowEnabled && !_WriteShadow.empty() && _Mapped[_Slot] &&
		_ShadowEnd > _ShadowBegin)
	{
		_ShadowDirty = true;
		_ShadowPersistentDirty = true;
		_ShadowBegin = _ShadowEnd = 0;
		return;
	}

	if (!_PartialWrite || _Shadow.empty())
		return;	// host coherent memory: nothing to do
	// PartialWrite writers report every rewritten vertex through
	// CVertexBuffer::invalidateRange(). Lock/unlock is held over whole refine
	// passes (including frames that change nothing), so marking the whole locked
	// range dirty here would upload the entire buffer every frame.
	if (VertexBufferPtr != NULL && VertexBufferPtr->getDirtyTracking())
		return;
	// The engine calls unlock(0,0) for "the whole buffer", so the range recorded
	// by lock() is what we have.
	markDirty(_LockBegin, _LockEnd);
}

bool CDriverVulkan::setupVertexBuffer(CVertexBuffer &vb)
{
	const bool touched = (vb.getTouchFlags() & (CVertexBuffer::TouchedReserve | CVertexBuffer::TouchedVertexFormat)) != 0;
	if (touched || vb.DrvInfos == NULL)
	{
		if (vb.DrvInfos)
		{
			delete vb.DrvInfos;
			vb.DrvInfos = NULL;
		}
		if (vb.getNumVertices() == 0)
			return true;

		ItVBDrvInfoPtrList it = _VBDrvInfos.insert(_VBDrvInfos.end(), (NL3D::IVBDrvInfos *)NULL);
		CVBDrvInfosVulkan *info = new CVBDrvInfosVulkan(this, it, &vb);
		*it = vb.DrvInfos = info;

		const uint size = vb.capacity() * vb.getVertexSize();
		info->ensureCapacity(size);
		vb.setLocation(CVertexBuffer::AGPResident);
		// The engine reports the ranges it rewrote through invalidateRange();
		// flushPartialWrites() uploads exactly those.
		if (info->_PartialWrite)
			vb.setDirtyTracking(true);
	}
	return true;
}

bool CDriverVulkan::activeVertexBuffer(CVertexBuffer &vb)
{
	if (!setupVertexBuffer(vb))
		return false;
	if (vb.getNumVertices() == 0)
		return true;
	vb.fillBuffer();
	// Activation is also used to make a growing or hidden buffer resident
	// before its content is complete. Only fold the reported dirty ranges into
	// the page bitsets here; the GPU copy is deferred to beginVertexDraw()
	// when a draw actually consumes the buffer. This keeps dirty ranges bounded
	// for a buffer that is activated but never drawn.
	CVBDrvInfosVulkan *info = dynamic_cast<CVBDrvInfosVulkan *>((IVBDrvInfos *)vb.DrvInfos);
	if (info && info->_PartialWrite)
		info->absorbPartialDirty(vb);
	_CurrentVB = &vb;
	return true;
}

/// GL3's flush(): the engine wrote into the host shadow, and the draws that
/// follow must read those bytes while draws already recorded keep the old ones.
///
/// Vulkan copies only the dirty pages of the shadow into the persistent mapped
/// slot for this frame (_FrameIndex; the other slot keeps what the previous
/// frame still reads). If the vertex buffer has already been drawn from this
/// frame, or the current slot cannot be used, the complete shadow goes into a
/// fresh slice of the per-frame vertex ring instead, so draws recorded earlier
/// keep the vertices they were recorded with.
bool CDriverVulkan::flushPartialWrites(CVertexBuffer &vb, CVBDrvInfosVulkan &info)
{
	if (!info._PartialWrite || info._Shadow.empty())
		return true;

	const uint64 now = getSwapBufferCounter();
	const uint32 ringGeneration = _VertexRingGeneration;

	// Collect the ranges the engine rewrote since the last flush and mark their
	// pages pending in both persistent slots. activeVertexBuffer() may already
	// have folded them into the bitsets; takePartialDirty() reports both those
	// deferred pages and any new ranges reported since. The current slot applies
	// its pending pages below; the other slot keeps them until its next frame.
	bool anyDirty = info.takePartialDirty(vb);

	// Only the vertices the engine fills; a draw cannot reference more.
	uint32 bytes = (uint32)info._Shadow.size();
	if (vb.getNumVertices() != 0 && vb.getVertexSize() != 0)
	{
		const uint32 used = vb.getNumVertices() * vb.getVertexSize();
		if (used != 0 && used < bytes)
			bytes = used;
	}
	if (bytes == 0)
		return true;

	// A zero vegetation vertex gives 0 * inf = NaN, and a zero landscape vertex
	// maps to the mirrored centre. Replace the never-written tail with copies of
	// the last written vertex: an invisible duplicate instead of garbage.
	const uint32 vertexSize = vb.getVertexSize();
	const uint32 highWater = std::min(info._WrittenHighWater, bytes);
	const uint32 fullWrittenEnd = vertexSize ? (highWater / vertexSize) * vertexSize : highWater;
	if (vertexSize != 0 && fullWrittenEnd != 0 && fullWrittenEnd < bytes)
	{
		const uint32 fillFrom = std::max(fullWrittenEnd, info._TailFilled);
		if (fillFrom < bytes)
		{
			uint8 *shadow = &info._Shadow[0];
			const uint32 src = fullWrittenEnd - vertexSize;
			for (uint32 dst = fillFrom; dst < bytes; dst += vertexSize)
			{
				const uint32 n = std::min(vertexSize, bytes - dst);
				memcpy(shadow + dst, shadow + src, n);
			}
			info._TailFilled = bytes;
			_StatsPartialTailBytes += bytes - fillFrom;
			info.partialMarkDirty(fillFrom, bytes);
			anyDirty = true;
		}
		static uint32 warnedTail = 0;
		if (warnedTail < 5)
		{
			++warnedTail;
			nlwarning("Vulkan: PartialWrite '%s' uses %u bytes but only %u were ever written; filling the tail with the last vertex",
				vb.getName().c_str(), bytes, fullWrittenEnd);
		}
	}

	const uint32 slot = (_FrameIndex < CVBDrvInfosVulkan::MaxSlots) ? _FrameIndex : 0;
	// Outside an open frame the fence of this slot has not been waited yet;
	// use a ring slice for this activation and let the first frame bind the
	// persistent slot once its fence is known complete.
	const bool usePersistent = _FrameOpen && slot < info._SlotCount && info._VertexBuffer[slot] != VK_NULL_HANDLE && info._Mapped[slot] != NULL;
	const bool persistentBound = usePersistent && info._DrawBuffer == info._VertexBuffer[slot];
	const bool firstThisFrame = info._DrawBufferFrame != now ||
		(!persistentBound && info._DrawBufferGeneration != ringGeneration);
	// Any draw of this VB recorded in this frame may read the persistent slot
	// if it was bound then: never mutate a slot after that, even if _DrawBuffer
	// was reset since (ring growth/drop). A new version goes to the ring and
	// the pending pages stay marked for the slot's next frame.
	const bool drawnThisFrame = (info._DrawFrame == now);

	bool needFullRingCopy = false;
	if (firstThisFrame)
	{
		if (usePersistent && !drawnThisFrame)
		{
			const uint32 copied = info.partialApplyDirty(slot);
			if (copied != 0)
			{
				if (_StatsEnabled)
				{
					++_StatsPartialFlushes;
					_StatsPartialBytes += copied;
				}
			}
			info._DrawBuffer = info._VertexBuffer[slot];
			info._DrawOffset = 0;
			info._DrawBufferFrame = now;
			info._DrawBufferGeneration = ringGeneration;
			info._Drawn = false;
			return true;
		}
		needFullRingCopy = true;
	}
	else if (drawnThisFrame)
	{
		// Recorded draws read the current buffer: a write after them needs a fresh
		// copy so those draws keep the vertices they were recorded with. The
		// persistent slots are updated on future frames from the pending pages.
		if (anyDirty)
			needFullRingCopy = true;
	}
	else if (persistentBound)
	{
		if (info.partialHasDirty(slot))
		{
			const uint32 copied = info.partialApplyDirty(slot);
			if (copied != 0 && _StatsEnabled)
			{
				++_StatsPartialFlushes;
				_StatsPartialBytes += copied;
			}
		}
		info._DrawBufferFrame = now;
		info._DrawBufferGeneration = ringGeneration;
		info._Drawn = false;
		return true;
	}
	else if (anyDirty)
	{
		needFullRingCopy = true;
	}

	if (!needFullRingCopy)
		return true;

	const uint32 ringOffset = allocVertexRing(bytes, vb.getName().c_str());
	void *ring = vertexRingMapped();
	if (ringOffset == 0xFFFFFFFFu || !ring)
	{
		// No staging room: drop this frame's copy rather than draw stale
		// vertices. Counted, so a 0 MiB/frame window is visible in NLVK_STATS.
		++_StatsPartialDrops;
		info._DrawBuffer = VK_NULL_HANDLE;
		info._DrawOffset = 0;
		info._DrawBufferFrame = ~0ull;
		info._DrawBufferGeneration = 0;
		info._Drawn = false;
		return true;
	}
	memcpy((uint8 *)ring + ringOffset, &info._Shadow[0], bytes);
	info._DrawBuffer = vertexRingBuffer();
	info._DrawOffset = ringOffset;
	info._DrawBufferFrame = now;
	info._DrawBufferGeneration = _VertexRingGeneration;
	info._Drawn = false;
	if (_StatsEnabled)
	{
		++_StatsPartialFlushes;
		_StatsPartialBytes += bytes;
	}
	return true;
}

bool CDriverVulkan::activeIndexBuffer(CIndexBuffer &ib)
{
	// Index buffers that are not rewritten every draw have a driver side with
	// persistent Vulkan index buffer(s), a host shadow and a lock()/unlock()
	// path for the engine (see CIBDrvInfosVulkan). Stream usages, local memory
	// buffers and a buffer currently locked by its user keep the existing ring
	// path, which draws from _IndexValues.
	const CIndexBuffer::TBufferUsage usage = ib.getBufferUsage();
	if (usage != CIndexBuffer::SmallStream && usage != CIndexBuffer::FullStream
	    && !ib.getKeepLocalMemory() && ib.capacity() != 0 && !ib.isLocked())
	{
		const bool touched = (ib.getTouchFlags() & (CIndexBuffer::TouchedReserve | CIndexBuffer::TouchedIndexFormat)) != 0;
		CIBDrvInfosVulkan *info = static_cast<CIBDrvInfosVulkan *>(static_cast<IIBDrvInfos *>(ib.DrvInfos));
		if (touched || !info)
		{
			// Another capacity or format: the driver side is made again.
			if (ib.DrvInfos)
				delete ib.DrvInfos;

			// In the list of the driver, so that it is deleted when the driver is released.
			ItIBDrvInfoPtrList it = _IBDrvInfos.insert(_IBDrvInfos.end(), (NL3D::IIBDrvInfos *)NULL);
			info = new CIBDrvInfosVulkan(this, it, &ib);
			*it = info;
			ib.DrvInfos = info;

			// The engine copies its indices to the driver side through a lock,
			// and frees its own copy unless the usage is Immutable. RAM resident:
			// the engine may then read the indices through a lock, and takes them
			// back when the driver side goes.
			ib.setLocation(CIndexBuffer::RAMResident);
		}

		info->activate(ib.getNumIndexes());
		_CurrentIB = &ib;
		_CurrentIBInfo = info;
		_IndexValues = info->getIndices();
		_IndexFormat = (ib.getFormat() == CIndexBuffer::Indices16) ? 16 : 32;
		return true;
	}

	// Ring fallback: stream buffers, local memory buffers, buffers locked by
	// their user, and buffers without capacity.
	_CurrentIBInfo = NULL;
	CIndexBufferReadWrite access;
	ib.lock(access);
	_CurrentIB = &ib;
	_IndexValues = (const uint8 *)access.getPtr();
	_IndexFormat = (access.getFormat() == CIndexBuffer::Indices16) ? 16 : 32;
	return true;
}

// ---------------------------------------------------------------------------
// Persistent index buffers
// ---------------------------------------------------------------------------

CIBDrvInfosVulkan::CIBDrvInfosVulkan(CDriverVulkan *drv, ItIBDrvInfoPtrList it, CIndexBuffer *ib)
	: IIBDrvInfos(drv, it, ib)
	, m_Driver(drv)
	, m_CurrentSlot(0)
	, m_UploadedBytes(0)
	, m_ActiveBytes(0)
	, m_Dirty(true)
	, m_WriteLock(false)
{
	for (uint slot = 0; slot < SlotCount; ++slot)
	{
		m_Buffer[slot] = VK_NULL_HANDLE;
		m_Memory[slot] = VK_NULL_HANDLE;
		m_Mapped[slot] = NULL;
		m_BufferSize[slot] = 0;
		m_SlotFrame[slot] = ~0ull;
	}
	m_Shadow.resize((size_t)ib->capacity() * ib->getIndexNumBytes(), 0);
}

CIBDrvInfosVulkan::~CIBDrvInfosVulkan()
{
	// The engine takes its indices back, through a lock of this object.
	CIndexBuffer *ib = IndexBufferPtr;
	if (IndexBufferPtr)
	{
		IndexBufferPtr->setLocation(CIndexBuffer::NotResident);
		IndexBufferPtr = NULL;
	}

	if (m_Driver)
	{
		// No driver cache may keep pointing to this object or its shadow.
		// On CIndexBuffer destruction/restoreNonResidentMemory() the engine has
		// already cleared IndexBufferPtr before deleting this info, so clear
		// _CurrentIB whenever this info is the active index buffer info too.
		const bool wasCurrent = (m_Driver->_CurrentIBInfo == this);
		if (wasCurrent)
		{
			m_Driver->_CurrentIBInfo = NULL;
			m_Driver->_CurrentIB = NULL;
		}
		if (ib && m_Driver->_CurrentIB == ib)
			m_Driver->_CurrentIB = NULL;
		if (m_Driver->_IndexValues && m_Driver->_IndexValues == getIndices())
			m_Driver->_IndexValues = NULL;

		for (uint slot = 0; slot < SlotCount; ++slot)
		{
			if (m_Buffer[slot] == VK_NULL_HANDLE)
				continue;
			if (m_Driver->_LastIndexBuffer == m_Buffer[slot])
			{
				m_Driver->_LastIndexBuffer = VK_NULL_HANDLE;
				m_Driver->_LastIndexOffset = 0;
				m_Driver->_LastIndexType = VK_INDEX_TYPE_UINT16;
			}
			// The buffers may still be referenced by a recorded or in-flight frame.
			if (m_Driver->getDevice())
				m_Driver->deferDestroyBuffer(m_Buffer[slot], m_Memory[slot]);
			m_Buffer[slot] = VK_NULL_HANDLE;
			m_Memory[slot] = VK_NULL_HANDLE;
			m_Mapped[slot] = NULL;
			m_BufferSize[slot] = 0;
		}
	}
}

void *CIBDrvInfosVulkan::lock(uint /* first */, uint /* last */, bool readOnly)
{
	// From a lock for writing on, no persistent buffer has the indices as they
	// are: a draw issued while the lock is held goes through the index ring,
	// copying from the shadow.
	m_WriteLock = !readOnly;
	if (m_WriteLock)
		m_Dirty = true;
	return m_Shadow.empty() ? NULL : &m_Shadow[0];
}

void CIBDrvInfosVulkan::unlock(uint /* first */, uint /* last */)
{
	if (m_WriteLock)
	{
		m_WriteLock = false;
		m_Dirty = true;
	}
}

void CIBDrvInfosVulkan::activate(uint numIndexes)
{
	const uint indexBytes = IndexBufferPtr ? IndexBufferPtr->getIndexNumBytes() : 0;
	const uint64 needed64 = (uint64)numIndexes * (uint64)indexBytes;
	m_ActiveBytes = needed64 > (uint64)m_Shadow.size() ? (uint32)m_Shadow.size() : (uint32)needed64;
	// More indices are in use than the current slot was given.
	if (m_ActiveBytes > m_UploadedBytes)
		m_Dirty = true;
}

bool CIBDrvInfosVulkan::ensureSlotBuffer(CDriverVulkan &drv, uint slot, uint32 size)
{
	if (m_Buffer[slot] != VK_NULL_HANDLE && m_BufferSize[slot] >= size)
		return true;
	if (size == 0)
		return false;

	VkDeviceMemory memory = VK_NULL_HANDLE;
	void *mapped = NULL;
	VkBuffer buffer = drv.createStagingBuffer(size, &memory, &mapped, VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
	if (buffer == VK_NULL_HANDLE || memory == VK_NULL_HANDLE || mapped == NULL)
	{
		if (drv.getDevice())
		{
			if (buffer != VK_NULL_HANDLE)
				vkDestroyBuffer(drv.getDevice(), buffer, NULL);
			if (memory != VK_NULL_HANDLE)
				vkFreeMemory(drv.getDevice(), memory, NULL);
		}
		static bool warned = false;
		if (!warned)
		{
			warned = true;
			nlwarning("Vulkan: persistent index buffer allocation failed (%u bytes); falling back to the index ring", size);
		}
		return false;
	}

	if (m_Buffer[slot] != VK_NULL_HANDLE)
	{
		// The old buffer may still be referenced by a recorded or in-flight frame.
		drv.deferDestroyBuffer(m_Buffer[slot], m_Memory[slot]);
	}
	m_Buffer[slot] = buffer;
	m_Memory[slot] = memory;
	m_Mapped[slot] = mapped;
	m_BufferSize[slot] = size;
	m_SlotFrame[slot] = ~0ull; // the new buffer has not been drawn from yet
	return true;
}

bool CIBDrvInfosVulkan::upload(CDriverVulkan &drv, uint32 endBytes, uint64 frame)
{
	if (m_WriteLock || endBytes == 0 || endBytes > m_Shadow.size())
		return false;

	// Prefer the slot whose content is being replaced (fewer allocations), but
	// only if no recorded or in-flight frame can still read it.
	const uint32 cur = m_CurrentSlot;
	uint32 chosen;
	if (slotSafe(cur, frame))
		chosen = cur;
	else if (slotSafe(cur ^ 1u, frame))
		chosen = cur ^ 1u;
	else
		return false;

	if (!ensureSlotBuffer(drv, chosen, endBytes))
		return false;

	memcpy(m_Mapped[chosen], &m_Shadow[0], endBytes);
	if (chosen != m_CurrentSlot)
	{
		m_CurrentSlot = chosen;
		if (drv._StatsEnabled)
			++drv._StatsIndexSlotSwitches;
	}
	m_UploadedBytes = endBytes;
	m_Dirty = false;
	if (drv._StatsEnabled)
	{
		++drv._StatsIndexUploads;
		drv._StatsIndexUploadBytes += endBytes;
	}
	return true;
}

// ---------------------------------------------------------------------------
// Per-frame vertex upload ring
// ---------------------------------------------------------------------------

bool CDriverVulkan::createVertexRing(uint32 size)
{
	VkBufferCreateInfo bci;
	memset(&bci, 0, sizeof(bci));
	bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
	bci.size = size;
	// Also the staging source of flushPartialWrites() (vkCmdCopyBuffer).
	bci.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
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
	// Draws already recorded in this frame reference the old buffer; it is
	// released once no in-flight frame can use it.
	if (_VertexRing)
		deferDestroyBuffer(_VertexRing, _VertexRingMemory);
	_VertexRing = buffer;
	_VertexRingMemory = memory;
	_VertexRingMapped = mapped;
	_VertexRingSize = size;
	_VertexRingHalf = size / 2;
	_VertexRingFrameBase = _FrameIndex * _VertexRingHalf;
	_VertexRingOffset = _VertexRingFrameBase;
	++_VertexRingGeneration;
	_VertexRingIdleFrames = 0;
	_VertexRingIdlePeak = 0;
	return true;
}

uint32 CDriverVulkan::allocVertexRing(uint32 size, const char *label)
{
	const uint64 usedBefore = _VertexRingOffset >= _VertexRingFrameBase
		? (uint64)(_VertexRingOffset - _VertexRingFrameBase) : 0;
	if (usedBefore > _VertexRingFramePeak)
		_VertexRingFramePeak = usedBefore;
	const uint64 required = (uint64)_VertexRingOffset + size;
	const bool grow = (_VertexRing == VK_NULL_HANDLE ||
		required > (uint64)_VertexRingFrameBase + _VertexRingHalf);
	if (grow)
	{
		// Each frame has its own half: a previous frame may still be reading
		// the vertices it uploaded at the same offsets. Never let the ring
		// grow without bound: nextRingSize() uses 64-bit math and returns 0
		// above the cap, keeping the old ring.
		const uint32 newSize = nextRingSize(_VertexRingSize, 4u * 1024u * 1024u, size, NL_VK_VERTEX_RING_MAX);
		if (newSize == 0)
		{
			// A full loading frame can hit this in a burst; keep the log usable.
			++_StatsVertexRingDrops;
			_StatsVertexRingDropBytes += size;
			static uint32 warnCount = 0;
			if (warnCount < 3 || (warnCount % 1000) == 0)
				nlwarning("Vulkan: vertex ring would exceed %u MiB for a %u-byte upload '%s' (ring %u MiB); drops %llu (%llu MiB)",
					NL_VK_VERTEX_RING_MAX / (1024u * 1024u), size, label ? label : "unnamed",
					_VertexRingSize / (1024u * 1024u),
					(unsigned long long)_StatsVertexRingDrops,
					(unsigned long long)(_StatsVertexRingDropBytes / (1024ull * 1024ull)));
			++warnCount;
			return 0xFFFFFFFFu;
		}
		if (!createVertexRing(newSize))
		{
			++_StatsVertexRingDrops;
			_StatsVertexRingDropBytes += size;
			nlwarning("Vulkan: vertex ring growth to %u MiB failed for a %u-byte upload '%s'; keeping the %u MiB ring",
				newSize / (1024u * 1024u), size, label ? label : "unnamed", _VertexRingSize / (1024u * 1024u));
			return 0xFFFFFFFFu;
		}
		nlinfo("Vulkan: vertex ring grown to %u bytes", newSize);
	}
	const uint32 offset = (_VertexRingOffset + 3) & ~3u;
	_VertexRingOffset = offset + size;
	const uint64 used = (uint64)(_VertexRingOffset - _VertexRingFrameBase);
	if (used > _VertexRingFramePeak)
		_VertexRingFramePeak = used;
	return offset;
}

/// Allocate a host-visible mapped vertex buffer owned by the caller. Used as
/// FullRewrite orphan backing (kept as the latest content until replaced) and
/// by the dynamic fallback below (queued for deferred destruction immediately).
VkBuffer CDriverVulkan::createMappedVertexBuffer(uint32 size, VkDeviceMemory &memory, void *&mapped)
{
	memory = VK_NULL_HANDLE;
	mapped = NULL;
	VkBuffer buffer = createStagingBuffer(size, &memory, &mapped, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
	if (buffer == VK_NULL_HANDLE || mapped == NULL)
	{
		if (buffer != VK_NULL_HANDLE)
			vkDestroyBuffer(_Device, buffer, NULL);
		if (memory != VK_NULL_HANDLE)
			vkFreeMemory(_Device, memory, NULL);
		memory = VK_NULL_HANDLE;
		mapped = NULL;
		return VK_NULL_HANDLE;
	}
	return buffer;
}

/// Last-resort storage for a dynamic vertex buffer whose upload cannot use the
/// ring (the ring is at NL_VK_VERTEX_RING_MAX, or growing it failed under VRAM
/// pressure). Dynamic buffers have no persistent copy, so the only alternative
/// is returning NULL from lock() - and the engine writes through that pointer.
/// One host-visible vertex buffer per call, retired by the same tag+3 rule as
/// the ring: the draw that reads it is recorded this frame, and a dynamic
/// buffer's slices are rewritten next frame anyway.
VkBuffer CDriverVulkan::createDedicatedVertexUpload(uint32 size, void *&mapped)
{
	VkDeviceMemory memory = VK_NULL_HANDLE;
	VkBuffer buffer = createMappedVertexBuffer(size, memory, mapped);
	if (buffer != VK_NULL_HANDLE)
		deferDestroyBuffer(buffer, memory);
	return buffer;
}

// ---------------------------------------------------------------------------
// Per-frame index upload ring
// ---------------------------------------------------------------------------

bool CDriverVulkan::createIndexRing(uint32 size)
{
	VkBufferCreateInfo bci;
	memset(&bci, 0, sizeof(bci));
	bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
	bci.size = size;
	bci.usage = VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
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
	// The old ring is still referenced by the command buffer being recorded
	// (and possibly the other in-flight frame); release it at the next frame
	// boundary.
	if (_IndexRing)
		deferDestroyBuffer(_IndexRing, _IndexRingMemory);
	_IndexRing = buffer;
	_IndexRingMemory = memory;
	_IndexRingMapped = mapped;
	_IndexRingSize = size;
	_IndexRingHalf = size / 2;
	_IndexRingFrameBase = _FrameIndex * _IndexRingHalf;
	_IndexRingOffset = _IndexRingFrameBase;
	_IndexRingDrawOffset = _IndexRingOffset;
	_IndexRingIdleFrames = 0;
	_IndexRingIdlePeak = 0;
	return true;
}

VkBuffer CDriverVulkan::getIndexUploadBuffer(const void *data, uint32 size, uint32 stride)
{
	(void)stride;
	const uint32 alignedSize = (size + 3) & ~3u;
	const uint64 required = (uint64)_IndexRingOffset + size;
	if (_IndexRing == VK_NULL_HANDLE || required > (uint64)_IndexRingFrameBase + _IndexRingHalf)
	{
		// Record how much this generation used before a growth replaces it.
		// A mid-frame growth starts a new generation in a new buffer and the
		// old one stays alive until submit; the ring half only has to fit one
		// generation, so the high-water is the peak of those, not their sum.
		const uint64 used = _IndexRingOffset - _IndexRingFrameBase;
		if (used > _IndexRingFrameHighWater)
			_IndexRingFrameHighWater = used;
		// Each frame has its own half: the previous frame may still be reading
		// the indices it copied at the same offsets. Cap it like the vertex
		// ring (see nextRingSize()).
		const uint32 newSize = nextRingSize(_IndexRingSize, 2u * 1024u * 1024u, size, NL_VK_INDEX_RING_MAX);
		if (newSize == 0)
		{
			++_StatsIndexRingDrops;
			_StatsIndexRingDropBytes += size;
			++_IndexRingFrameDrops;
			_IndexRingFrameDropBytes += size;
			// This generation is full; its real requirement is what it holds
			// plus every upload the cap refused (offset does not advance).
			const uint64 needed = (_IndexRingOffset - _IndexRingFrameBase) + _IndexRingFrameDropBytes;
			if (needed > _IndexRingFrameHighWater)
				_IndexRingFrameHighWater = needed;
			// Warn once per frame: the zone load that first hit this limit
			// logged 17,076 identical warnings and rotated the log.
			if (!_IndexRingDropReported)
			{
				_IndexRingDropReported = true;
				nlwarning("Vulkan: index ring would exceed %u MiB for a %u-byte upload (ring %u MiB, %llu KiB requested in this half); dropping dynamic index draws",
					NL_VK_INDEX_RING_MAX / (1024u * 1024u), size,
					_IndexRingSize / (1024u * 1024u),
					(unsigned long long)(needed / 1024));
			}
			return VK_NULL_HANDLE;
		}
		if (!createIndexRing(newSize))
			return VK_NULL_HANDLE;
		nlinfo("Vulkan: index ring grown to %u bytes", newSize);
	}
	// Always 4-byte align: 16- and 32-bit index draws share this ring, and
	// vkCmdBindIndexBuffer needs the offset to be a multiple of the index size.
	_IndexRingOffset = (_IndexRingOffset + 3) & ~3u;
	memcpy((uint8 *)_IndexRingMapped + _IndexRingOffset, data, size);
	_IndexRingDrawOffset = _IndexRingOffset;
	_IndexRingOffset += alignedSize;
	const uint64 used = _IndexRingOffset - _IndexRingFrameBase;
	if (used > _IndexRingFrameHighWater)
		_IndexRingFrameHighWater = used;
	return _IndexRing;
}

// ---------------------------------------------------------------------------
// Materials and draw state
// ---------------------------------------------------------------------------

/// Fingerprint of every raw CMaterial field updateMaterialState, the cached
/// material UBO template and the cached object-derived fields are built from.
/// Unlike the touched bits alone this also catches a fresh material
/// constructed at an address a destroyed one used (the constructor initializes
/// its fields directly with _Touched == 0). User texture matrices are not
/// hashed here: they are validated against the cached template on cache hits
/// because they can be animated without touching the material flags.
static uint64 materialStateSignature(const CMaterial &mat)
{
	uint64 h = 1469598103934665603ull;
	const uint32 flags = mat.getFlags();
	h = (h ^ flags) * 1099511628211ull;
	h = (h ^ (uint32)mat.getSrcBlend()) * 1099511628211ull;
	h = (h ^ (uint32)mat.getDstBlend()) * 1099511628211ull;
	h = (h ^ (uint32)mat.getZFunc()) * 1099511628211ull;
	h = (h ^ (uint32)mat.getShader()) * 1099511628211ull;
	h = (h ^ mat.getColor().getPacked()) * 1099511628211ull;
	const float zbias = mat.getZBias();
	const float alphaRef = mat.getAlphaTestThreshold();
	uint32 bits;
	memcpy(&bits, &zbias, sizeof(bits));
	h = (h ^ bits) * 1099511628211ull;
	memcpy(&bits, &alphaRef, sizeof(bits));
	h = (h ^ bits) * 1099511628211ull;
	for (uint stage = 0; stage < 4; ++stage)
		h = (h ^ mat._TexEnvs[stage].EnvPacked) * 1099511628211ull;

	// Material UBO inputs (colours, shininess, TexEnv constants, texgen and
	// the texture properties that affect object texgen / flip bits).
	h = (h ^ mat.getDiffuse().getPacked()) * 1099511628211ull;
	h = (h ^ mat.getSpecular().getPacked()) * 1099511628211ull;
	h = (h ^ mat.getAmbient().getPacked()) * 1099511628211ull;
	h = (h ^ mat.getEmissive().getPacked()) * 1099511628211ull;
	float shininess = mat.getShininess();
	memcpy(&bits, &shininess, sizeof(bits));
	h = (h ^ bits) * 1099511628211ull;
	for (uint stage = 0; stage < 4; ++stage)
		h = (h ^ mat._TexEnvs[stage].ConstantColor.getPacked()) * 1099511628211ull;
	for (uint stage = 0; stage < 4; ++stage)
		h = (h ^ (uint32)mat.getTexCoordGenMode(stage)) * 1099511628211ull;
	for (uint stage = 0; stage < 4; ++stage)
	{
		// Only the texture properties the cached state derives from are part of
		// the signature: terrain/water/shadow materials swap regular textures
		// every draw and must still hit the cache. Presence, cube and render
		// target bits cover every read (deriveMaterialObjectState()).
		const ITexture *tex = mat.getTexture(stage);
		uint32 props = 0;
		if (tex)
		{
			props = 4u;
			if (tex->isTextureCube())
				props |= 1u;
			if (tex->getRenderTarget())
				props |= 2u;
		}
		h = (h ^ props) * 1099511628211ull;
	}
	return h;
}

void CDriverVulkan::deriveMaterialObjectState(const CMaterial &mat, SMaterialObjectState &state)
{
	memset(&state, 0, sizeof(state));
	state.Ambient = CRGBAF(mat.getAmbient());
	state.Emissive = CRGBAF(mat.getEmissive());
	const CMaterial::TShader shader = getSupportedShader(mat.getShader());
	state.AddEmissive = (shader != CMaterial::LightMap) ? 1 : 0;
	for (uint stage = 0; stage < IDRV_MAT_MAXTEXTURES; ++stage)
	{
		state.TexGenMode[stage] = -1;
		const ITexture *tex = mat.getTexture(stage);
		// GL3 forces reflection texgen on stage 1 for every Specular material
		// (driver_opengl3_material.cpp, setupSpecularBegin), whether or not the
		// material's own texcoord-generation flag is set, because the specular
		// texture is the reflection map, not UV1. Stage 0 is never generated.
		if (shader == CMaterial::Specular)
		{
			if (stage == 1 && tex)
				state.TexGenMode[stage] = 0; // ReflectionMap
		}
		else if (tex && mat.getTexCoordGen(stage))
		{
			switch (mat.getTexCoordGenMode(stage))
			{
			case CMaterial::TexCoordGenReflect:
				state.TexGenMode[stage] = tex->isTextureCube() ? 0 /* ReflectionMap */ : 1 /* SphereMap */;
				break;
			case CMaterial::TexCoordGenObjectSpace:
				state.TexGenMode[stage] = 2; // ObjectLinear
				break;
			case CMaterial::TexCoordGenEyeSpace:
				state.TexGenMode[stage] = 3; // EyeLinear
				break;
			}
		}
		if (state.TexGenMode[stage] >= 0)
			state.TexGenVertexBits |= (uint16)(CVertexBuffer::TexCoord0Flag << stage);
		if (tex && tex->getRenderTarget())
			state.RtFlipMask |= (uint8)(1u << stage);
	}
}

void CDriverVulkan::updateMaterialState(CMaterial &mat)
{
	const uint64 signature = materialStateSignature(mat);
	SMaterialStateCache &entry = _MaterialStateCache[materialStateCacheSlot(mat)];
	const bool cacheHit = entry.Material == &mat && entry.Signature == signature;
	if (cacheHit)
	{
		_BlendEnabled = entry.BlendEnabled != 0;
		_SrcBlend = entry.SrcBlend;
		_DstBlend = entry.DstBlend;
		_DepthWriteEnabled = entry.DepthWrite != 0;
		_DepthTestEnabled = true;
		_DepthFunc = entry.DepthFunc;
		_MaterialTwoSided = entry.TwoSided != 0;
		_MaterialLighting = entry.Lighting != 0;
		_MaterialLightedVertexColor = entry.LightedVertexColor != 0;
		_MaterialAlphaTest = entry.AlphaTest != 0;
		_MaterialAlphaRef = entry.AlphaRef;
		_MaterialZBias = entry.ZBias * _OODeltaZ;
		_MaterialShader = entry.Shader;
		_MaterialColor = entry.Color;
		memcpy(_TexEnv, entry.TexEnv, sizeof(_TexEnv));
		// User texture matrices can change without changing the material flags
		// or any hashed scalar. Validate the enabled stages against the cached
		// material UBO template; a mismatch makes the next mega draw rebuild it.
		if (entry.MaterialUBOValid)
		{
			const CMaterial::TShader rawShader = mat.getShader();
			if (rawShader == CMaterial::Normal || rawShader == CMaterial::UserColor)
			{
				const uint32 texMatMask = (mat.getFlags() & IDRV_MAT_USER_TEX_MAT_ALL) >> IDRV_MAT_USER_TEX_FIRST_BIT;
				for (uint stage = 0; stage < IDRV_MAT_MAXTEXTURES; ++stage)
				{
					if (!(texMatMask & (1u << stage)))
						continue;
					if (memcmp(entry.MaterialUBO.texMatrix[stage],
						mat.getUserTexMat(stage).get(), 16 * sizeof(float)) != 0)
					{
						entry.MaterialUBOValid = 0;
						entry.MaterialUBOOffsetValid = 0;
						break;
					}
				}
			}
		}
	}
	else
	{
		_BlendEnabled = (mat.getFlags() & IDRV_MAT_BLEND) != 0;
		_SrcBlend = toVkBlend(mat.getSrcBlend());
		_DstBlend = toVkBlend(mat.getDstBlend());
		_DepthWriteEnabled = (mat.getFlags() & IDRV_MAT_ZWRITE) != 0;
		_DepthTestEnabled = true;
		_DepthFunc = toVkCompare(mat.getZFunc());
		_MaterialTwoSided = (mat.getFlags() & IDRV_MAT_DOUBLE_SIDED) != 0;
		_MaterialLighting = (mat.getFlags() & IDRV_MAT_LIGHTING) != 0;
		_MaterialLightedVertexColor = (mat.getFlags() & IDRV_MAT_LIGHTED_VERTEX_COLOR) != 0;
		_MaterialAlphaTest = (mat.getFlags() & IDRV_MAT_ALPHA_TEST) != 0;
		_MaterialAlphaRef = mat.getAlphaTestThreshold();
		// Same conversion as the GL3 driver: getZBias() is in NDC units, the
		// viewport depth range is what actually moves the geometry.
		_MaterialZBias = mat.getZBias() * _OODeltaZ;
		_MaterialShader = mat.getShader();
		_MaterialColor = mat.getColor();
		// Lightmapped and specular materials ignore the material colour: the
		// result comes from the textures (and the lightmaps for LightMap).
		if (_MaterialShader == CMaterial::LightMap || _MaterialShader == CMaterial::Specular)
			_MaterialColor = CRGBA(255, 255, 255, _MaterialColor.A);
		// getTexEnvMode() is only valid for Normal and UserColor shaders; the
		// other material classes use the default TexEnv, as upstream GL3 does.
		const bool texEnvShader = _MaterialShader == CMaterial::Normal || _MaterialShader == CMaterial::UserColor;
		static const CMaterial::CTexEnv defaultTexEnv;
		for (uint stage = 0; stage < 4; ++stage)
			_TexEnv[stage] = texEnvShader ? mat.getTexEnvMode(stage) : defaultTexEnv.EnvPacked;

		entry.Material = &mat;
		entry.Signature = signature;
		entry.BlendEnabled = _BlendEnabled ? 1 : 0;
		entry.SrcBlend = (uint8)_SrcBlend;
		entry.DstBlend = (uint8)_DstBlend;
		entry.DepthWrite = _DepthWriteEnabled ? 1 : 0;
		entry.DepthFunc = _DepthFunc;
		entry.TwoSided = _MaterialTwoSided ? 1 : 0;
		entry.Lighting = _MaterialLighting ? 1 : 0;
		entry.LightedVertexColor = _MaterialLightedVertexColor ? 1 : 0;
		entry.AlphaTest = _MaterialAlphaTest ? 1 : 0;
		entry.AlphaRef = _MaterialAlphaRef;
		entry.ZBias = mat.getZBias();
		entry.Shader = _MaterialShader;
		entry.Color = _MaterialColor;
		memcpy(entry.TexEnv, _TexEnv, sizeof(entry.TexEnv));
		entry.MaterialUBOValid = 0;
		entry.MaterialUBOOffsetValid = 0;
		deriveMaterialObjectState(mat, entry.Object);
	}
	// Additive blended passes must not add the fog colour on top of the scene:
	// with a fully fogged fragment they would otherwise add fogColor and wash
	// out (or tint) everything behind them. GL3 overrides the fog colour with
	// black for these draws.
	_FogColorOverrideBlack = _BlendEnabled && _DstBlend == VK_BLEND_FACTOR_ONE && _FogEnabled;
	_CurrentMaterial = &mat;

	// The water pixel program reads the bump maps' normalisation factors and
	// their texels as unsigned bytes. CTextureBump generates either a signed
	// DsDt bitmap or an RGBA one depending on the requested upload format, so
	// ask for RGBA before the first generation, exactly like GL3's
	// setupWaterPass(). Without this the bitmap stayed DsDt, the RGBA upload
	// could not read it, and the water lost its bump detail (and with it the
	// fine ripple pattern that hides the coarse screen-grid interpolation).
	if (mat.getShader() == CMaterial::Water)
	{
		for (uint stage = 0; stage < 2; ++stage)
		{
			ITexture *texture = mat.getTexture(stage);
			if (texture && texture->isBumpMap())
			{
				texture->setUploadFormat(ITexture::RGBA8888);
				NLMISC::safe_cast<CTextureBump *>(texture)->getNormalizationFactor();
			}
		}
	}

	for (uint stage = 0; stage < 4; ++stage)
		_MappedUV[stage] = 0xFF;
	for (uint stage = 0; stage < IDRV_PROGRAM_MAXSAMPLERS; ++stage)
	{
		ITexture *texture = (stage < IDRV_MAT_MAXTEXTURES) ? mat.getTexture(stage) : NULL;
		// Fast path: this stage still holds the image of that texture and the
		// engine has not touched it since. setupTextureEx() would rebuild the
		// share name (two allocations) and look it up under the driver lock
		// for every draw, which the profile shows as the driver's main cost.
		// A wrap/filter change is flagged separately from touch() and only
		// needs the sampler re-resolved.
		if (texture && texture == _StageTextureSrc[stage] &&
			_StageTextures[stage] && _StageTextures[stage] == _StageTextureVk[stage] &&
			_StageTextureGen[stage] == _TextureGeneration && !texture->touched() &&
			!texture->filterOrWrapModeTouched())
			continue;
		_StageTextures[stage] = NULL;
		_StageTextureSrc[stage] = NULL;
		_StageTextureVk[stage] = NULL;
		if (!texture)
			continue;
		bool allUploaded = false;
		if (setupTextureEx(*texture, true, allUploaded, false))
		{
			_StageTextures[stage] = getTextureVulkan(*texture);
			if (_StageTextures[stage])
			{
				_StageTextureSrc[stage] = texture;
				_StageTextureVk[stage] = _StageTextures[stage];
				_StageTextureGen[stage] = _TextureGeneration;
			}
			if (_UsedTextureMemorySumEnabled)
			{
				CTextureDrvInfosVulkan *info = findTextureDrvInfos(*texture);
				if (info)
					_TextureUsed.insert(info);
			}
		}
		else if (texture->getWidth() == 0 || texture->getHeight() == 0)
		{
			// The material references a texture that has no image: the file is
			// missing (or could not be decoded). GL binds it anyway and an
			// incomplete texture samples as opaque black there. Dropping the
			// stage instead would make the shader use the vertex/material
			// colour, which is white on the untextured landscape and sky
			// materials and turns a missing texture into a bright patch.
			if (getBlackTexture() != VK_NULL_HANDLE)
			{
				_StageTextures[stage] = &_BlackTexture;
				_StageTextureSrc[stage] = texture;
				_StageTextureVk[stage] = &_BlackTexture;
				_StageTextureGen[stage] = _TextureGeneration;
				// The image-less texture never gets a sampler of its own; do
				// not let a wrap/filter change re-run this path every draw.
				texture->clearFilterOrWrapModeTouched();
			}
		}
	}
	_TexturesDirty = true;
}

bool CDriverVulkan::setupMaterial(CMaterial &mat)
{
	updateMaterialState(mat);
	// The depth range is part of the dynamic viewport state in Vulkan. It is
	// re-issued for every material because the material zBias changes it.
	if (_FrameOpen)
		applyDepthRange(_CommandBuffers[_FrameIndex]);
	// DBG: NLVK_RT_FEEDBACK_DBG=1 reports a draw that samples the image it is
	// currently rendering into (feedback loop: undefined values), and a sampled
	// render target that is not in the shader-read layout the descriptor
	// assumes. Read-only: nothing is changed, this is how the "1-frame across
	// the screen" artifact in water (Fairhaven) gets a name. The switch is a
	// member: this function runs on every material change, thousands per frame.
	if (_RTFeedbackDbg && _RenderTargetInfo != NULL)
	{
		for (uint stage = 0; stage < IDRV_PROGRAM_MAXSAMPLERS; ++stage)
		{
			CTextureVulkan *tex = _StageTextures[stage];
			if (tex == NULL || tex->Image == VK_NULL_HANDLE)
				continue;
			if (tex->Image == _RenderTargetInfo->Image)
			{
				static int remain = 20;
				if (remain > 0)
				{
					--remain;
					nlwarning("Vulkan RT feedback: draw samples stage %u which IS the current render target (%ux%u, layout %d)",
						stage, tex->Width, tex->Height, (int)_RenderTargetInfo->Layout);
				}
			}
			else if (tex->Layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL && tex->Framebuffer != VK_NULL_HANDLE)
			{
				// A sampled render target that is not in the layout the
				// descriptor declares: undefined sampling for this draw.
				static int remainLayout = 20;
				if (remainLayout > 0)
				{
					--remainLayout;
					nlwarning("Vulkan RT layout: draw samples stage %u render target %ux%u in layout %d, expected SHADER_READ_ONLY_OPTIMAL",
						stage, tex->Width, tex->Height, (int)tex->Layout);
				}
			}
		}
	}
	return true;
}

sint CDriverVulkan::beginMaterialMultiPass()
{
	bool cube = false;
	// The simple path keeps drawing one pass. Only the mega path implements the
	// lightmap passes, so leaving a LightMap material on the simple path keeps
	// its previous single-pass behaviour.
	if (!_MegaEnabled || !_CurrentMaterial || _CurrentMaterial->getShader() != CMaterial::LightMap
		|| !canUseMegaPath(cube))
		return 1;

	computeLightMapInfos(*_CurrentMaterial);
	if (!_LightMapLogged)
	{
		_LightMapLogged = true;
		nlinfo("Vulkan: LightMap mega path active: %u lightmaps in %u pass(es), %u per pass",
			_NLightMaps, _NLightMapPass, _NLightMapPerPass);
	}
	memcpy(_BaseStageTextures, _StageTextures, sizeof(_BaseStageTextures));
	_MegaMultiPassActive = true;
	return (sint)std::max(_NLightMapPass, (uint)1);
}

void CDriverVulkan::setupMaterialPass(uint pass)
{
	if (!_MegaMultiPassActive || !_MegaEnabled || !_CurrentMaterial)
		return;

	CMaterial &mat = *_CurrentMaterial;
	_MegaPassOverrideActive = true;
	_MegaPassDiffuse = 1.f;
	_MegaPassLightMapScale = 1.f;
	memset(_MegaPassConstants, 0, sizeof(_MegaPassConstants));
	memset(_MegaPassSelfIllumination, 0, sizeof(_MegaPassSelfIllumination));
	_MegaPassZeroLightFactors = false;
	_MegaPassFogBlack = false;

	for (uint stage = 0; stage < IDRV_PROGRAM_MAXSAMPLERS; ++stage)
		_StageTextures[stage] = NULL;

	// A LightMap material without a base texture is drawn with a white one:
	// its lightmaps are the visible colour (upstream GL3 does the same).
	const auto setupBaseTexture = [&](uint stage)
	{
		ITexture *texture = mat.getTexture(0);
		if (texture)
		{
			bool allUploaded = false;
			if (setupTextureEx(*texture, true, allUploaded, false))
				_StageTextures[stage] = getTextureVulkan(*texture);
			else if (getBlackTexture() != VK_NULL_HANDLE)
				_StageTextures[stage] = &_BlackTexture;
		}
		else if (getWhiteTexture() != VK_NULL_HANDLE)
		{
			_StageTextures[stage] = &_WhiteTexture;
		}
	};

	// No usable lightmap: draw the material texture once, with the dynamic
	// lighting kept as-is (no lightmap colour to add).
	if (_NLightMaps == 0)
	{
		setupBaseTexture(0);
		// Keep dynamic light only: white diffuse, no specular, no lightmap scale.
		_MegaPassLightMapScale = 1.f;
		return;
	}

	nlassert(pass < _NLightMapPass);

	// Stage layout, same as GL3: 0..nstages-2 are this pass' lightmaps,
	// nstages-1 is the material texture. Lightmap factors become the TexEnv
	// constants so the mega pixel program can accumulate them.
	const uint lmapId = pass * _NLightMapPerPass;
	const uint nstages = std::min(_NLightMapPerPass, _NLightMaps - lmapId) + 1;
	uint r = 0, g = 0, b = 0;
	for (uint sa = 0; sa < nstages - 1; ++sa)
	{
		const CMaterial::CLightMap &lm = mat._LightMaps[_LightMapLUT[lmapId + sa]];
		r += ((uint32)lm.Factor.R * ((uint32)lm.LMCAmbient.R + (lm.LMCAmbient.R >> 7))) >> 8;
		g += ((uint32)lm.Factor.G * ((uint32)lm.LMCAmbient.G + (lm.LMCAmbient.G >> 7))) >> 8;
		b += ((uint32)lm.Factor.B * ((uint32)lm.LMCAmbient.B + (lm.LMCAmbient.B >> 7))) >> 8;
	}
	const CRGBA ambient((uint8)std::min(r, 255u), (uint8)std::min(g, 255u), (uint8)std::min(b, 255u), 255);
	_MegaPassSelfIllumination[0] = ambient.R / 255.f;
	_MegaPassSelfIllumination[1] = ambient.G / 255.f;
	_MegaPassSelfIllumination[2] = ambient.B / 255.f;
	_MegaPassSelfIllumination[3] = 0.f;
	// Additive passes must not add the dynamic light again.
	_MegaPassZeroLightFactors = (pass > 0);
	_MegaPassFogBlack = (pass > 0 && _FogEnabled);

	uint nextLightMap = lmapId;
	for (uint stage = 0; stage < IDRV_PROGRAM_MAXSAMPLERS; ++stage)
	{
		if (stage < nstages - 1)
		{
			const CMaterial::CLightMap &lm = mat._LightMaps[_LightMapLUT[nextLightMap]];
			ITexture *texture = lm.Texture;
			if (texture)
			{
				bool allUploaded = false;
				if (setupTextureEx(*texture, true, allUploaded, false))
					_StageTextures[stage] = getTextureVulkan(*texture);
			}
			// The factor is modulated by the lightmap compression diffuse term,
			// matching GL3 (LMC 8-bit lightmaps).
			CRGBA factor = lm.Factor;
			factor.R = (uint8)(((uint32)factor.R * ((uint32)lm.LMCDiffuse.R + (lm.LMCDiffuse.R >> 7))) >> 8);
			factor.G = (uint8)(((uint32)factor.G * ((uint32)lm.LMCDiffuse.G + (lm.LMCDiffuse.G >> 7))) >> 8);
			factor.B = (uint8)(((uint32)factor.B * ((uint32)lm.LMCDiffuse.B + (lm.LMCDiffuse.B >> 7))) >> 8);
			factor.A = 255;
			_MegaPassConstants[stage][0] = factor.R / 255.f;
			_MegaPassConstants[stage][1] = factor.G / 255.f;
			_MegaPassConstants[stage][2] = factor.B / 255.f;
			_MegaPassConstants[stage][3] = factor.A / 255.f;
			++nextLightMap;
		}
		else if (stage < nstages)
		{
			setupBaseTexture(stage);
		}
	}

	// x2 lightmap mode (legacy GL_RGB_SCALE=2): the vertex lighting is halved
	// and the whole lightmap sum is scaled by two in the pixel program.
	_MegaPassLightMapScale = mat._LightMapsMulx2 ? 2.f : 1.f;
	_MegaPassDiffuse = 1.f / _MegaPassLightMapScale;
}

void CDriverVulkan::endMaterialMultiPass()
{
	if (!_MegaMultiPassActive)
		return;
	memcpy(_StageTextures, _BaseStageTextures, sizeof(_BaseStageTextures));
	_MegaMultiPassActive = false;
	_MegaPassOverrideActive = false;
	_MegaPassZeroLightFactors = false;
	_MegaPassFogBlack = false;
	memset(_MegaPassConstants, 0, sizeof(_MegaPassConstants));
	memset(_MegaPassSelfIllumination, 0, sizeof(_MegaPassSelfIllumination));
}

void CDriverVulkan::startSpecularBatch()
{
}

void CDriverVulkan::endSpecularBatch()
{
}

// ---------------------------------------------------------------------------
// Push constants and descriptor sets
// ---------------------------------------------------------------------------

bool CDriverVulkan::commitPushConstants(const CPipelineKey &key, VkCommandBuffer cmd, CVertexBuffer &vb)
{
	SSimpleUniforms u;
	memset(&u, 0, sizeof(u));

	CMatrix mvp = _ProjChangeBasis * _ModelViewMatrix;
	memcpy(u.MVP, mvp.get(), sizeof(u.MVP));

	const float *mv = _ModelViewMatrix.get();
	u.NormalMatrix[0] = mv[0]; u.NormalMatrix[1] = mv[1]; u.NormalMatrix[2] = mv[2]; u.NormalMatrix[3] = 0.f;
	u.NormalMatrix[4] = mv[4]; u.NormalMatrix[5] = mv[5]; u.NormalMatrix[6] = mv[6]; u.NormalMatrix[7] = 0.f;
	u.NormalMatrix[8] = mv[8]; u.NormalMatrix[9] = mv[9]; u.NormalMatrix[10] = mv[10]; u.NormalMatrix[11] = 0.f;

	u.Color[0] = _MaterialColor.R / 255.f;
	u.Color[1] = _MaterialColor.G / 255.f;
	u.Color[2] = _MaterialColor.B / 255.f;
	u.Color[3] = _MaterialColor.A / 255.f;

	// Same split as the mega vertex program: lit draws use the diffuse colour,
	// unlit draws use the material colour.
	if (_CurrentMaterial)
	{
		const CRGBA diffuse = _CurrentMaterial->getDiffuse();
		u.Diffuse[0] = diffuse.R / 255.f;
		u.Diffuse[1] = diffuse.G / 255.f;
		u.Diffuse[2] = diffuse.B / 255.f;
		u.Diffuse[3] = diffuse.A / 255.f;
	}
	else
	{
		u.Diffuse[0] = u.Color[0];
		u.Diffuse[1] = u.Color[1];
		u.Diffuse[2] = u.Color[2];
		u.Diffuse[3] = u.Color[3];
	}

	// Self-illumination staged exactly like the mega object UBO: the global
	// ambient plus the per-light ambient (light table ambient for this object
	// in table mode) modulates the material ambient, then the material
	// emissive is added. The vertex program adds this term after the lights,
	// so it must not be multiplied by the material diffuse.
	CRGBAF selfIllumination(_AmbientColor);
	if (_CurrentMaterial)
	{
		if (_LightTableMode)
			selfIllumination += CRGBAF(_ObjectAmbient);
		else
			for (uint i = 0; i < 8; ++i)
				if (_Lights[i].Enabled)
					selfIllumination += CRGBAF(_Lights[i].Ambient);
		selfIllumination *= CRGBAF(_CurrentMaterial->getAmbient());
		if (_CurrentMaterial->getShader() != CMaterial::LightMap)
			selfIllumination += CRGBAF(_CurrentMaterial->getEmissive());
	}
	u.Ambient[0] = selfIllumination.R;
	u.Ambient[1] = selfIllumination.G;
	u.Ambient[2] = selfIllumination.B;
	u.Ambient[3] = 1.f;

	u.AlphaRef = _MaterialAlphaRef;

	int flags = 0;
	for (uint stage = 0; stage < 4; ++stage)
		if (_StageTextures[stage])
			flags |= (1 << stage);
	if (_MaterialAlphaTest)
		flags |= 16;
	if (_MaterialLighting)
		flags |= 32;
	if (_MaterialLightedVertexColor)
		flags |= 64;
	u.Flags = flags;

	const bool texEnvShader = _MaterialShader == CMaterial::Normal || _MaterialShader == CMaterial::UserColor;
	CMaterial::CTexEnv defaultTexEnv;
	defaultTexEnv.setDefault();
	for (uint stage = 0; stage < 4; ++stage)
	{
		u.TexEnv[stage] = _TexEnv[stage];
		if (_CurrentMaterial)
		{
			const CRGBA &constant = texEnvShader
				? _CurrentMaterial->_TexEnvs[stage].ConstantColor : defaultTexEnv.ConstantColor;
			u.TexEnvConstant[stage][0] = constant.R / 255.f;
			u.TexEnvConstant[stage][1] = constant.G / 255.f;
			u.TexEnvConstant[stage][2] = constant.B / 255.f;
			u.TexEnvConstant[stage][3] = constant.A / 255.f;
		}
	}

	u.UvRouting = 0;
	const uint8 *routing = vb.getUVRouting();
	for (uint stage = 0; stage < 4; ++stage)
	{
		uint8 route = routing ? routing[stage] : (uint8)stage;
		if (_MappedUV[stage] < 4)
			route = _MappedUV[stage];
		u.UvRouting |= ((uint32)(route & 0xF)) << (stage * 4);
	}

	// A render target image is sampled with V = 0 at the top, while NeL texture
	// coordinates put V = 0 at the bottom. Every stage bound to a target is
	// flipped in the pixel shader (the bloom passes and the final scene blit
	// would otherwise be upside down). A stage-0 cube render target is the
	// exception: its lookup is a direction, so the fragment program flips the
	// face's vertical axis instead (see buildFragmentShader()).
	u.RtFlipMask = 0;
	for (uint stage = 0; stage < 4; ++stage)
	{
		const ITexture *texture = _CurrentMaterial->getTexture(stage);
		// Every render-target image is stored top-down here, CTextureMem ones
		// included: the offscreen passes use a GL-like (negative height)
		// viewport, so image row 0 holds the top of what was rendered. NeL
		// texture coordinates are bottom-up, so sampling any target without
		// this flip reads it upside down. That included the shadow maps and
		// their blur textures: the shadow-map copy pass reads one cell of the
		// larger blur texture, so a vertical mismatch does not cancel out.
		if (texture && texture->getRenderTarget())
			u.RtFlipMask |= (1u << stage);
	}
	const ITexture *stage0Tex = _CurrentMaterial->getTexture(0);
	u.CubeFlip = (key.SimpleCube0 != 0 && stage0Tex && stage0Tex->getRenderTarget()) ? 1 : 0;

	// Resolve up to four lights for this object (std140: separate vec4 arrays).
	uint lightCount = 0;
	if (_LightTableMode && _LightCount > 0)
	{
		for (uint i = 0; i < _LightCount && lightCount < 4; ++i)
		{
			sint16 index = _LightIndices[i];
			if (index < 0 || (uint)index >= _LightTableSize)
				continue;
			const SLightState &light = _LightTable[index];
			// Same expansion as the mega object UBO: 0..255 -> 0..1 in 1/256 steps.
			float factor = (float)(_LightFactors[i] + (_LightFactors[i] >> 7)) / 256.f;
			// The shader lights eye-space normals, so transform the world-space
			// light data exactly like the mega vertex program's viewMatrix does.
			const CVector lightEye = light.Mode == CLight::DirectionalLight
				? _ViewMatrix.mulVector(light.DirOrPos)
				: _ViewMatrix.mulPoint(light.DirOrPos);
			u.LightDirOrPos[lightCount][0] = lightEye.x;
			u.LightDirOrPos[lightCount][1] = lightEye.y;
			u.LightDirOrPos[lightCount][2] = lightEye.z;
			u.LightDirOrPos[lightCount][3] = light.Mode == 0 ? 0.f : 1.f;
			u.LightDiffuse[lightCount][0] = (light.Diffuse.R / 255.f) * factor;
			u.LightDiffuse[lightCount][1] = (light.Diffuse.G / 255.f) * factor;
			u.LightDiffuse[lightCount][2] = (light.Diffuse.B / 255.f) * factor;
			u.LightDiffuse[lightCount][3] = 1.f;
			++lightCount;
		}
	}
	else
	{
		for (uint i = 0; i < 8 && lightCount < 4; ++i)
		{
			if (!_Lights[i].Enabled)
				continue;
			const CVector lightEye = _Lights[i].Mode == CLight::DirectionalLight
				? _ViewMatrix.mulVector(_Lights[i].DirOrPos)
				: _ViewMatrix.mulPoint(_Lights[i].DirOrPos);
			u.LightDirOrPos[lightCount][0] = lightEye.x;
			u.LightDirOrPos[lightCount][1] = lightEye.y;
			u.LightDirOrPos[lightCount][2] = lightEye.z;
			u.LightDirOrPos[lightCount][3] = _Lights[i].Mode == 0 ? 0.f : 1.f;
			u.LightDiffuse[lightCount][0] = _Lights[i].Diffuse.R / 255.f;
			u.LightDiffuse[lightCount][1] = _Lights[i].Diffuse.G / 255.f;
			u.LightDiffuse[lightCount][2] = _Lights[i].Diffuse.B / 255.f;
			u.LightDiffuse[lightCount][3] = 1.f;
			++lightCount;
		}
	}
	u.LightCount = (int)lightCount;

	// Eye-space position (texgen, fog) and the reflection lookup matrix.
	memcpy(u.ModelView, _ModelViewMatrix.get(), sizeof(u.ModelView));
	memcpy(u.SpecularTexMtx, stageMegaCameraUBO().specularTexMtx, sizeof(u.SpecularTexMtx));

	// User clip planes for the water reflection pass, in the same eye space
	// as u.ModelView (see setClipPlane()).
	u.ClipPlaneMask = clipPlaneMask();
	for (uint i = 0; i < MaxClipPlanes; ++i)
		memcpy(u.ClipPlane[i], _ClipPlaneEye[i], 4 * sizeof(float));

	// Texture coordinate generation and user texture matrices. The shadow
	// receiver is the main user of object-space generation: it draws meshes
	// with no vertex UVs and projects the shadow map through a user matrix.
	const uint uintTexMatMask = (uint)(_CurrentMaterial->getFlags() & IDRV_MAT_USER_TEX_MAT_ALL) >> IDRV_MAT_USER_TEX_FIRST_BIT;
	static const float identityPlane[4][4] =
	{
		{ 1.f, 0.f, 0.f, 0.f },
		{ 0.f, 1.f, 0.f, 0.f },
		{ 0.f, 0.f, 1.f, 0.f },
		{ 0.f, 0.f, 0.f, 1.f },
	};
	for (uint stage = 0; stage < 4; ++stage)
	{
		sint32 texGenMode = -1;
		const ITexture *texture = _CurrentMaterial->getTexture(stage);
		if (_CurrentMaterial->getShader() == CMaterial::Specular)
		{
			// As GL3 (setupSpecularBegin): stage 1 is always the reflection
			// map, whether the texture is a cube or a 2D fallback, and even
			// when the vertex buffer has UV1.
			if (stage == 1 && texture)
				texGenMode = SimpleTexGenReflectionMap;
		}
		else if (texture && _CurrentMaterial->getTexCoordGen(stage))
		{
			switch (_CurrentMaterial->getTexCoordGenMode(stage))
			{
			case CMaterial::TexCoordGenReflect:
				texGenMode = texture->isTextureCube() ? SimpleTexGenReflectionMap : SimpleTexGenSphereMap;
				break;
			case CMaterial::TexCoordGenObjectSpace:
				texGenMode = SimpleTexGenObjectLinear;
				break;
			case CMaterial::TexCoordGenEyeSpace:
				texGenMode = SimpleTexGenEyeLinear;
				break;
			}
		}
		u.TexGenMode[stage] = texGenMode;
		memcpy(u.TexGenPlane[stage], identityPlane, sizeof(identityPlane));
		// Like the mega material UBO (and GL3 setupSpecularMaterial), user
		// texture matrices belong to Normal/UserColor TexEnv stages only.
		const bool texEnvShader = _CurrentMaterial->getShader() == CMaterial::Normal
			|| _CurrentMaterial->getShader() == CMaterial::UserColor;
		if (texEnvShader && (uintTexMatMask & (1u << stage)))
			memcpy(u.TexMatrix[stage], _CurrentMaterial->getUserTexMat(stage).get(), 16 * sizeof(float));
		else
			memcpy(u.TexMatrix[stage], CMatrix::Identity.get(), 16 * sizeof(float));
	}

	// Fog, with the same additive-blend black override as the mega path.
	CRGBA fogColor = _FogColorOverrideBlack ? CRGBA(0, 0, 0, 0) : _FogColor;
	u.FogColor[0] = fogColor.R / 255.f;
	u.FogColor[1] = fogColor.G / 255.f;
	u.FogColor[2] = fogColor.B / 255.f;
	u.FogColor[3] = fogColor.A / 255.f;
	u.FogParams[0] = _FogStart;
	u.FogParams[1] = _FogEnd;
	u.FogDensity = _FogDensity;
	u.FogMode = (sint32)_FogMode;
	u.FogEnabled = _FogEnabled ? 1 : 0;

	// Upload into the per-frame uniform ring.
	const uint32 slot = (sizeof(u) + 15) & ~15u;
	if (_UniformRingOffset + slot > _UniformRingFrameBase + _UniformRingHalf)
	{
		if (!growUniformRing(slot))
			return false;
	}
	uint8 *dst = (uint8 *)_UniformRingMapped + _UniformRingOffset;
	memcpy(dst, &u, sizeof(u));

	VkDescriptorBufferInfo bufferInfo;
	bufferInfo.buffer = _UniformRing;
	bufferInfo.offset = _UniformRingOffset;
	bufferInfo.range = sizeof(u);
	_UniformRingOffset += slot;

	VkDescriptorSet descriptorSet = allocDescriptorSet(_DescriptorSetLayout);
	if (descriptorSet == VK_NULL_HANDLE)
		return false;
	if (_StatsEnabled)
		++_StatsDescriptorSets;

	VkDescriptorImageInfo infos[4];
	for (uint stage = 0; stage < 4; ++stage)
	{
		CTextureVulkan *tex = _StageTextures[stage];
		// The simple fragment shader declares every other stage as sampler2D.
		// A cube texture on a draw that the mega path cannot take (a non-stage-1
		// cube) would be an incompatible descriptor; bind the white 2D texture
		// there. Stage 0 is the exception: its shader variant declares a cube.
		if (tex && tex->Cube && !(stage == 0 && key.SimpleCube0 != 0))
			tex = NULL;
		infos[stage].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
		infos[stage].imageView = tex ? tex->View : getWhiteTexture();
		infos[stage].sampler = tex ? tex->Sampler : _WhiteTexture.Sampler;
	}
	VkWriteDescriptorSet writes[5];
	memset(writes, 0, sizeof(writes));
	for (uint stage = 0; stage < 4; ++stage)
	{
		writes[stage].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		writes[stage].dstSet = descriptorSet;
		writes[stage].dstBinding = stage;
		writes[stage].descriptorCount = 1;
		writes[stage].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		writes[stage].pImageInfo = &infos[stage];
	}
	writes[4].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
	writes[4].dstSet = descriptorSet;
	writes[4].dstBinding = 4;
	writes[4].descriptorCount = 1;
	writes[4].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
	writes[4].pBufferInfo = &bufferInfo;
	vkUpdateDescriptorSets(_Device, 5, writes, 0, NULL);
	vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, _PipelineLayout, 0, 1, &descriptorSet, 0, NULL);
	setBlendConstants(cmd);
	return true;
}

// ---------------------------------------------------------------------------
// Draws
// ---------------------------------------------------------------------------

/// vkCmdSetBlendConstants() only when the value differs from the one already
/// set in this command buffer; most consecutive draws share it.
void CDriverVulkan::setBlendConstants(VkCommandBuffer cmd)
{
	const float value[4] = {
		_BlendConstantColor.R / 255.f,
		_BlendConstantColor.G / 255.f,
		_BlendConstantColor.B / 255.f,
		_BlendConstantColor.A / 255.f,
	};
	if (_BlendConstantsSet && memcmp(value, _BlendConstants, sizeof(value)) == 0)
		return;
	vkCmdSetBlendConstants(cmd, value);
	memcpy(_BlendConstants, value, sizeof(value));
	_BlendConstantsSet = true;
}

/// vkCmdBindPipeline() only when it differs from the pipeline already bound in
/// this command buffer. Pipelines are render-pass compatible by construction
/// (the key carries the target), so the skip is always valid.
void CDriverVulkan::bindPipeline(VkCommandBuffer cmd, VkPipeline pipeline)
{
	if (pipeline == _LastPipeline)
		return;
	vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
	_LastPipeline = pipeline;
	if (_StatsEnabled)
		++_StatsPipelineBinds;
}

/// vkCmdBindVertexBuffers() for stage 0, skipped when the command buffer
/// already binds that buffer at that offset. A run of draws of the same buffer
/// (a CoW buffer's slice, a landscape tile's ring slice) re-binds the same
/// pair; at 1.7 k draws/frame that is worth more than the call it saves.
void CDriverVulkan::bindVertexBuffer(VkCommandBuffer cmd, VkBuffer buffer, VkDeviceSize offset)
{
	if (_StatsEnabled)
		++_StatsVertexBinds;
	if (buffer != _LastVertexBuffer || offset != _LastVertexOffset)
	{
		vkCmdBindVertexBuffers(cmd, 0, 1, &buffer, &offset);
		_LastVertexBuffer = buffer;
		_LastVertexOffset = offset;
	}
	else if (_StatsEnabled)
		++_StatsVertexBindRepeats;
}

/// Like bindVertexBuffer(), for the index buffer bound by vkCmdBindIndexBuffer().
void CDriverVulkan::bindIndexBuffer(VkCommandBuffer cmd, VkBuffer buffer, VkDeviceSize offset, VkIndexType type)
{
	if (buffer == _LastIndexBuffer && offset == _LastIndexOffset && type == _LastIndexType)
		return;
	vkCmdBindIndexBuffer(cmd, buffer, offset, type);
	_LastIndexBuffer = buffer;
	_LastIndexOffset = offset;
	_LastIndexType = type;
}

/// CpuReadWrite draws read the write shadow through a ring slice: one slice per
/// frame and buffer, refreshed whenever the shadow changed after the slice was
/// filled. The source is the write shadow (cached host memory, the engine's
/// latest content) and the destination the write-combined ring, so a refresh is
/// one sequential copy of the used vertices - it never reads the ring back, and
/// it never lets the engine write write-combined memory.
void CDriverVulkan::makeShadowSlice(CVBDrvInfosVulkan &info, uint64 now)
{
	const uint32 ringGeneration = _VertexRingGeneration;
	const bool haveSlice = (info._CoWFrame == now && info._CoWGeneration == ringGeneration &&
		info._CoWBuffer != VK_NULL_HANDLE);
	// A slice that was filled before the last write must not be reused: the draw
	// would read stale vertices. A slice filled after the last write is shared by
	// every draw of this frame that does not write in between (the accumulation
	// F1 is about).
	if (!haveSlice || info._ShadowDirty)
	{
		const uint32 bytes = info.copyLength();
		const uint64 statsStart = _StatsEnabled ? nowNs() : 0;
		const uint32 ringOffset = allocVertexRing(bytes, info.VertexBufferPtr ? info.VertexBufferPtr->getName().c_str() : "");
		const uint64 statsAlloc = statsStart ? nowNs() : 0;
		void *ring = vertexRingMapped();
		const uint8 *src = !info._WriteShadow.empty() ? &info._WriteShadow[0]
			: (const uint8 *)info._Mapped[info._Slot];
		if (bytes != 0 && ringOffset != 0xFFFFFFFFu && ring && src)
		{
			memcpy((uint8 *)ring + ringOffset, src, bytes);
			if (statsStart)
				countVBSnapshot(bytes, true, statsAlloc - statsStart, nowNs() - statsStart);
			info._CoWBuffer = vertexRingBuffer();	// the ring may have grown
			info._CoWOffset = ringOffset;
			info._CoWFrame = now;
			info._CoWGeneration = _VertexRingGeneration;
			info._CoWDrawn = false;
			info._ShadowDirty = false;
		}
		else
		{
			// No ring room: fall back to the persistent buffer for this draw
			// instead of binding a stale slice. The persistent buffer is synced
			// lazily from the write shadow, so it has the latest content.
			countVBSnapshotFail();
			info.syncShadowToPersistent();
			info.resetCoW();
		}
	}
	if (info._CoWFrame == now && info._CoWGeneration == ringGeneration &&
		info._CoWBuffer != VK_NULL_HANDLE)
	{
		info._DrawBuffer = info._CoWBuffer;
		info._DrawOffset = info._CoWOffset;
		info._DrawBufferFrame = now;
		info._DrawBufferGeneration = info._CoWGeneration;
	}
	else
	{
		info._DrawBuffer = info._VertexBuffer[info._Slot];
		info._DrawOffset = 0;
		info._DrawBufferFrame = now;
		info._DrawBufferGeneration = ringGeneration;
	}
}

bool CDriverVulkan::beginVertexDraw(CVBDrvInfosVulkan &info)
{
	const uint64 now = getSwapBufferCounter();
	info.beginFrameState(now, vertexRingGeneration());
	if (info._PartialWrite && info.VertexBufferPtr &&
		(info.currentBuffer() == VK_NULL_HANDLE || info._PartialDirtyPending ||
		 info.hasDirty() || !info.VertexBufferPtr->getDirtyRanges().empty()))
	{
		// The frame fence was waited by beginFrame() and beginFrameState()
		// reset a stale draw buffer. Flush only now that a draw consumes the
		// buffer, so an activation that just grows or makes it resident does
		// not copy vertices no draw will read.
		if (!flushPartialWrites(*info.VertexBufferPtr, info))
			return false;
	}
	if (info._CopyOnWrite && info._ShadowEnabled && info._Size)
	{
		if (_VbSnapshots)
			makeShadowSlice(info, now);
		else
			info.syncShadowToPersistent();
	}
	// No buffer after the frame-state reset: a stream buffer drawn without a
	// lock this frame (it has no persistent copy), or a PartialWrite flush
	// that could not get ring space. Both are the one-frame flicker
	// countStaleStreamDraw() was added to catch, and binding the null handle
	// would take the renderer down instead of showing a flicker.
	if (info.currentBuffer() == VK_NULL_HANDLE)
	{
		countStaleStreamDraw(info);
		return false;
	}
	return true;
}

bool CDriverVulkan::drawArrays(CMaterial &mat, uint32 firstVertex, uint32 count, VkPrimitiveTopology topo)
{
	if (!_CurrentVB || count == 0)
		return false;
	if (!_FrameOpen && !beginFrame())
		return false;

	CVBDrvInfosVulkan *info = static_cast<CVBDrvInfosVulkan *>((IVBDrvInfos *)_CurrentVB->DrvInfos);
	if (!info || !beginVertexDraw(*info))
		return false;
	CPipelineKey key;
	key.VertexFormat = makeVertexLayoutHash(*_CurrentVB);
	key.VertexFlags = _CurrentVB->getVertexFormat();
	key.VertexStride = _CurrentVB->getVertexSize();
	key.Topology = (uint32)topo;
	key.BlendEnable = _BlendEnabled ? 1 : 0;
	key.SrcBlend = _SrcBlend;
	key.DstBlend = _DstBlend;
	key.DepthTest = _DepthTestEnabled ? 1 : 0;
	key.DepthWrite = _DepthWriteEnabled ? 1 : 0;
	key.DepthCompare = _DepthFunc;
	key.CullMode = noCullEnabled() ? VK_CULL_MODE_NONE : (_MaterialTwoSided ? VK_CULL_MODE_NONE : (_CullMode == CW ? VK_CULL_MODE_FRONT_BIT : VK_CULL_MODE_BACK_BIT));
	key.FrontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
	key.ColorWriteMask = _ClearColorMask;
	key.AlphaTest = _MaterialAlphaTest ? 1 : 0;
	key.HasTexture0 = _StageTextures[0] ? 1 : 0;
	fillMegaPipelineKey(key);

	VkPipeline pipeline = getPipeline(key);
	if (pipeline == VK_NULL_HANDLE)
		return false;

	VkCommandBuffer cmd = _CommandBuffers[_FrameIndex];
	bindPipeline(cmd, pipeline);
	if (_StatsEnabled)
	{
		for (uint stage = 0; stage < 4; ++stage)
			if (_StageTextures[stage])
				++_StatsTextureBinds;
		countVertexFormat(key.VertexFlags, key.VertexStride);
	}
	if (key.Mega)
	{
		if (!bindMegaDescriptors(cmd, *_CurrentVB, megaDescLayoutFromKey(key)))
			return false;
	}
	else
	{
		if (!commitPushConstants(key, cmd, *_CurrentVB))
			return false;
	}

	VkDeviceSize offset = info->currentOffset();
	bindVertexBuffer(cmd, info->currentBuffer(), offset);
	vkCmdDraw(cmd, count, 1, firstVertex, 0);
	info->_Drawn = true;
	info->_DrawFrame = getSwapBufferCounter();
	info->markDrawn(info->_DrawFrame);
	++_ArrayDrawCount;
	return true;
}

bool CDriverVulkan::drawIndexed(CMaterial &mat, uint32 firstIndex, uint32 count, VkPrimitiveTopology topo, uint32 indexStride)
{
	if (!_CurrentVB || !_IndexValues || count == 0)
		return false;
	if (!_FrameOpen && !beginFrame())
		return false;

	CVBDrvInfosVulkan *info = static_cast<CVBDrvInfosVulkan *>((IVBDrvInfos *)_CurrentVB->DrvInfos);
	if (!info || !beginVertexDraw(*info))
		return false;

	const uint32 bytes = count * indexStride;
	if (bytes == 0)
		return false;

	const uint64 now = getSwapBufferCounter();
	VkBuffer indexBuffer = VK_NULL_HANDLE;
	VkDeviceSize indexOffset = 0;
	const VkIndexType indexType = (indexStride == 2) ? VK_INDEX_TYPE_UINT16 : VK_INDEX_TYPE_UINT32;
	CIBDrvInfosVulkan *ibInfo = _CurrentIBInfo;
	bool persistentIndex = false;
	uint64 ringCopyNs = 0;

	if (ibInfo && !ibInfo->isWriteLocked() && ibInfo->getIndexNumBytes() == indexStride)
	{
		const uint64 end64 = ((uint64)firstIndex + (uint64)count) * (uint64)indexStride;
		if (end64 <= (uint64)ibInfo->shadowSize())
		{
			const uint32 end = (uint32)end64;
			if (ibInfo->inBuffer(end))
			{
				// The persistent slot already has the shadow prefix this draw
				// needs: bind it at offset 0 and pass firstIndex to vkCmdDrawIndexed.
				indexBuffer = ibInfo->currentBuffer();
				indexOffset = 0;
				persistentIndex = true;
				if (_StatsEnabled)
					++_StatsIndexCacheHits;
			}
			else
			{
				// Dirty shadow or a draw range past the uploaded prefix: upload
				// to a slot no frame can still read, or fall back to the ring.
				uint32 uploadEnd = std::max(end, ibInfo->activeBytes());
				if (uploadEnd > ibInfo->shadowSize())
					uploadEnd = ibInfo->shadowSize();
				if (uploadEnd >= end && ibInfo->upload(*this, uploadEnd, now))
				{
					indexBuffer = ibInfo->currentBuffer();
					indexOffset = 0;
					persistentIndex = true;
				}
			}
		}
	}

	if (!persistentIndex)
	{
		const uint64 copyStart = _StatsEnabled ? nowNs() : 0;
		indexBuffer = getIndexUploadBuffer(_IndexValues + (uint64)firstIndex * indexStride, bytes, indexStride);
		if (indexBuffer == VK_NULL_HANDLE)
			return false;
		indexOffset = _IndexRingDrawOffset;
		if (_StatsEnabled)
			ringCopyNs = nowNs() - copyStart;
	}

	const uint64 statsIndexed = _StatsEnabled ? nowNs() : 0;

	CPipelineKey key;
	key.VertexFormat = makeVertexLayoutHash(*_CurrentVB);
	key.VertexFlags = _CurrentVB->getVertexFormat();
	key.VertexStride = _CurrentVB->getVertexSize();
	key.Topology = (uint32)topo;
	key.BlendEnable = _BlendEnabled ? 1 : 0;
	key.SrcBlend = _SrcBlend;
	key.DstBlend = _DstBlend;
	key.DepthTest = _DepthTestEnabled ? 1 : 0;
	key.DepthWrite = _DepthWriteEnabled ? 1 : 0;
	key.DepthCompare = _DepthFunc;
	key.CullMode = noCullEnabled() ? VK_CULL_MODE_NONE : (_MaterialTwoSided ? VK_CULL_MODE_NONE : (_CullMode == CW ? VK_CULL_MODE_FRONT_BIT : VK_CULL_MODE_BACK_BIT));
	key.FrontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
	key.ColorWriteMask = _ClearColorMask;
	key.AlphaTest = _MaterialAlphaTest ? 1 : 0;
	key.HasTexture0 = _StageTextures[0] ? 1 : 0;
	fillMegaPipelineKey(key);
	const uint64 statsKeyEnd = _StatsEnabled ? nowNs() : 0;

	if (_IndexedDrawCount == 0)
	{
		nlinfo("Vulkan: first indexed draw: count=%u stride=%u vflags=0x%x mat flags=0x%x diffuse=(%u,%u,%u,%u) tex0=%p blend=%d zfunc=%d",
			count, _CurrentVB->getVertexSize(), _CurrentVB->getVertexFormat(), mat.getFlags(),
			mat.getDiffuse().R, mat.getDiffuse().G, mat.getDiffuse().B, mat.getDiffuse().A,
			(void *)mat.getTexture(0), (int)_BlendEnabled, (int)mat.getZFunc());
		nlinfo("Vulkan: mvp row0 = %f %f %f %f", _ModelViewMatrix.get()[0], _ModelViewMatrix.get()[1], _ModelViewMatrix.get()[2], _ModelViewMatrix.get()[3]);
		nlinfo("Vulkan: proj = %f %f %f %f", _GLProjMat.get()[0], _GLProjMat.get()[1], _GLProjMat.get()[2], _GLProjMat.get()[3]);
	}

	VkPipeline pipeline = getPipeline(key);
	if (pipeline == VK_NULL_HANDLE)
		return false;
	const uint64 statsPipelineEnd = _StatsEnabled ? nowNs() : 0;

	VkCommandBuffer cmd = _CommandBuffers[_FrameIndex];
	bindPipeline(cmd, pipeline);
	if (_StatsEnabled)
	{
		for (uint stage = 0; stage < 4; ++stage)
			if (_StageTextures[stage])
				++_StatsTextureBinds;
		countVertexFormat(key.VertexFlags, key.VertexStride);
	}
	if (key.Mega)
	{
		if (!bindMegaDescriptors(cmd, *_CurrentVB, megaDescLayoutFromKey(key)))
			return false;
	}
	else
	{
		if (!commitPushConstants(key, cmd, *_CurrentVB))
			return false;
	}
	const uint64 statsBindEnd = _StatsEnabled ? nowNs() : 0;

	VkDeviceSize offset = info->currentOffset();
	bindVertexBuffer(cmd, info->currentBuffer(), offset);
	bindIndexBuffer(cmd, indexBuffer, indexOffset, indexType);
	if (persistentIndex)
	{
		// The slot holds the indices from index 0: firstIndex is the Vulkan
		// firstIndex parameter instead of a byte offset into the ring.
		vkCmdDrawIndexed(cmd, count, 1, firstIndex, 0, 0);
		if (ibInfo)
			ibInfo->markDrawn(now);
	}
	else
	{
		vkCmdDrawIndexed(cmd, count, 1, 0, 0, 0);
	}
	info->_Drawn = true;
	info->_DrawFrame = getSwapBufferCounter();
	info->markDrawn(info->_DrawFrame);
	++_IndexedDrawCount;
	if (_StatsEnabled)
	{
		const uint64 statsEnd = nowNs();
		++_StatsDraws;
		if (persistentIndex)
			++_StatsIndexPersistentDraws;
		else
			++_StatsIndexRingDraws;
		_StatsIndexNs += ringCopyNs;
		_StatsDescriptorNs += statsEnd - statsIndexed;
		_StatsKeyNs += statsKeyEnd - statsIndexed;
		_StatsPipelineNs += statsPipelineEnd - statsKeyEnd;
		_StatsBindNs += statsBindEnd - statsPipelineEnd;
		_StatsSubmitNs += statsEnd - statsBindEnd;
	}
	return true;
}

void CDriverVulkan::mapTextureStageToUV(uint stage, uint uvId)
{
	if (stage < 4)
		_MappedUV[stage] = (uint8)uvId;
}

bool CDriverVulkan::renderTriangles(CMaterial &mat, uint32 firstIndex, uint32 nlines)
{
	if (!setupMaterial(mat))
		return false;
	sint passes = beginMaterialMultiPass();
	bool ok = true;
	for (sint pass = 0; pass < passes; ++pass)
	{
		setupMaterialPass((uint)pass);
		if (!drawIndexed(mat, firstIndex, nlines * 3, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, _IndexFormat / 8))
		{
			ok = false;
			break;
		}
	}
	endMaterialMultiPass();
	return ok;
}

bool CDriverVulkan::renderLines(CMaterial &mat, uint32 firstIndex, uint32 nlines)
{
	if (!setupMaterial(mat))
		return false;
	sint passes = beginMaterialMultiPass();
	bool ok = true;
	for (sint pass = 0; pass < passes; ++pass)
	{
		setupMaterialPass((uint)pass);
		if (!drawIndexed(mat, firstIndex, nlines * 2, VK_PRIMITIVE_TOPOLOGY_LINE_LIST, _IndexFormat / 8))
		{
			ok = false;
			break;
		}
	}
	endMaterialMultiPass();
	return ok;
}

bool CDriverVulkan::renderSimpleTriangles(uint32 firstIndex, uint32 ntris)
{
	return drawIndexed(*_CurrentMaterial, firstIndex, ntris * 3, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, _IndexFormat / 8);
}

bool CDriverVulkan::renderRawTriangles(CMaterial &mat, uint32 startIndex, uint32 numTris)
{
	if (!setupMaterial(mat))
		return false;
	sint passes = beginMaterialMultiPass();
	bool ok = true;
	for (sint pass = 0; pass < passes; ++pass)
	{
		setupMaterialPass((uint)pass);
		// startIndex is the first vertex, as in the other drivers (GL3 passes
		// it straight to glDrawArrays); the engine already multiplied the
		// water's first triangle by 3.
		if (!drawArrays(mat, startIndex, numTris * 3, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST))
		{
			ok = false;
			break;
		}
	}
	endMaterialMultiPass();
	return ok;
}

bool CDriverVulkan::renderRawLines(CMaterial &mat, uint32 startIndex, uint32 numLines)
{
	if (!setupMaterial(mat))
		return false;
	sint passes = beginMaterialMultiPass();
	bool ok = true;
	for (sint pass = 0; pass < passes; ++pass)
	{
		setupMaterialPass((uint)pass);
		// startIndex is the first vertex, as in the other drivers (GL3 passes
		// it straight to glDrawArrays).
		if (!drawArrays(mat, startIndex, numLines * 2, VK_PRIMITIVE_TOPOLOGY_LINE_LIST))
		{
			ok = false;
			break;
		}
	}
	endMaterialMultiPass();
	return ok;
}

bool CDriverVulkan::renderRawPoints(CMaterial &mat, uint32 startIndex, uint32 numPoints)
{
	if (!setupMaterial(mat))
		return false;
	sint passes = beginMaterialMultiPass();
	bool ok = true;
	for (sint pass = 0; pass < passes; ++pass)
	{
		setupMaterialPass((uint)pass);
		if (!drawArrays(mat, startIndex, numPoints, VK_PRIMITIVE_TOPOLOGY_POINT_LIST))
		{
			ok = false;
			break;
		}
	}
	endMaterialMultiPass();
	return ok;
}

bool CDriverVulkan::renderRawQuads(CMaterial &mat, uint32 startVertex, uint32 numQuads)
{
	if (numQuads == 0)
		return true;
	if (!setupMaterial(mat))
		return false;

	// Same quad index pattern as the GL3 driver: (0,1,2) and (0,2,3).
	const uint32 QUAD_BATCH_SIZE = 2048;
	static uint16 s_QuadIndices[QUAD_BATCH_SIZE * 6];
	static bool initialized = false;
	if (!initialized)
	{
		for (uint32 k = 0; k < QUAD_BATCH_SIZE; ++k)
		{
			s_QuadIndices[k * 6 + 0] = (uint16)(k * 4 + 0);
			s_QuadIndices[k * 6 + 1] = (uint16)(k * 4 + 1);
			s_QuadIndices[k * 6 + 2] = (uint16)(k * 4 + 2);
			s_QuadIndices[k * 6 + 3] = (uint16)(k * 4 + 0);
			s_QuadIndices[k * 6 + 4] = (uint16)(k * 4 + 2);
			s_QuadIndices[k * 6 + 5] = (uint16)(k * 4 + 3);
		}
		initialized = true;
	}

	if (!_CurrentVB)
		return false;
	if (!_FrameOpen && !beginFrame())
		return false;
	CVBDrvInfosVulkan *info = static_cast<CVBDrvInfosVulkan *>((IVBDrvInfos *)_CurrentVB->DrvInfos);
	if (!info || !beginVertexDraw(*info))
		return false;
	// One persistent index buffer for the whole static quad table. Created
	// lazily on the first quad draw and filled once; if allocation fails the
	// per-batch ring copy below remains the fallback.
	if (_QuadIndexBuffer == VK_NULL_HANDLE && !_QuadIndexBufferAttempted)
	{
		_QuadIndexBufferAttempted = true;
		VkDeviceMemory memory = VK_NULL_HANDLE;
		void *mapped = NULL;
		VkBuffer buffer = createStagingBuffer((VkDeviceSize)sizeof(s_QuadIndices), &memory, &mapped,
			VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
		if (buffer != VK_NULL_HANDLE && memory != VK_NULL_HANDLE && mapped != NULL)
		{
			memcpy(mapped, s_QuadIndices, sizeof(s_QuadIndices));
			_QuadIndexBuffer = buffer;
			_QuadIndexBufferMemory = memory;
			_QuadIndexBufferMapped = mapped;
			nlinfo("Vulkan: persistent quad index buffer created (%u bytes)", (uint)sizeof(s_QuadIndices));
		}
		else
		{
			if (_Device)
			{
				if (buffer != VK_NULL_HANDLE)
					vkDestroyBuffer(_Device, buffer, NULL);
				if (memory != VK_NULL_HANDLE)
					vkFreeMemory(_Device, memory, NULL);
			}
			nlwarning("Vulkan: persistent quad index buffer allocation failed; using the index ring");
		}
	}

	sint passes = beginMaterialMultiPass();
	bool ok = true;
	for (sint pass = 0; pass < passes && ok; ++pass)
	{
		setupMaterialPass((uint)pass);
		uint32 remaining = numQuads;
		uint32 base = 0;
		while (remaining > 0)
		{
			uint32 batch = std::min(remaining, QUAD_BATCH_SIZE);
			VkBuffer indexBuffer = _QuadIndexBuffer;
			VkDeviceSize indexOffset = 0;
			if (indexBuffer == VK_NULL_HANDLE)
			{
				const uint32 bytes = batch * 6 * sizeof(uint16);
				indexBuffer = getIndexUploadBuffer(s_QuadIndices, bytes, sizeof(uint16));
				if (indexBuffer == VK_NULL_HANDLE)
				{
					ok = false;
					break;
				}
				indexOffset = _IndexRingDrawOffset;
			}
			if (_StatsEnabled)
				++_StatsIndexQuadBatches;

			CPipelineKey key;
			key.VertexFormat = makeVertexLayoutHash(*_CurrentVB);
			key.VertexFlags = _CurrentVB->getVertexFormat();
			key.VertexStride = _CurrentVB->getVertexSize();
			key.Topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
			key.BlendEnable = _BlendEnabled ? 1 : 0;
			key.SrcBlend = _SrcBlend;
			key.DstBlend = _DstBlend;
			key.DepthTest = _DepthTestEnabled ? 1 : 0;
			key.DepthWrite = _DepthWriteEnabled ? 1 : 0;
			key.DepthCompare = _DepthFunc;
			key.CullMode = noCullEnabled() ? VK_CULL_MODE_NONE : (_MaterialTwoSided ? VK_CULL_MODE_NONE : (_CullMode == CW ? VK_CULL_MODE_FRONT_BIT : VK_CULL_MODE_BACK_BIT));
			key.FrontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
			key.ColorWriteMask = _ClearColorMask;
			key.AlphaTest = _MaterialAlphaTest ? 1 : 0;
			key.HasTexture0 = _StageTextures[0] ? 1 : 0;
			fillMegaPipelineKey(key);

			VkPipeline pipeline = getPipeline(key);
			if (pipeline == VK_NULL_HANDLE)
			{
				ok = false;
				break;
			}

			VkCommandBuffer cmd = _CommandBuffers[_FrameIndex];
			bindPipeline(cmd, pipeline);
			if (key.Mega)
			{
				if (!bindMegaDescriptors(cmd, *_CurrentVB, megaDescLayoutFromKey(key)))
				{
					ok = false;
					break;
				}
			}
			else
			{
				if (!commitPushConstants(key, cmd, *_CurrentVB))
				{
					ok = false;
					break;
				}
			}
			VkDeviceSize offset = info->currentOffset();
			bindVertexBuffer(cmd, info->currentBuffer(), offset);
			bindIndexBuffer(cmd, indexBuffer, indexOffset, VK_INDEX_TYPE_UINT16);
			info->_Drawn = true;
			info->_DrawFrame = getSwapBufferCounter();
			info->markDrawn(info->_DrawFrame);

			// The quad index pattern addresses vertices relative to the batch start.
			sint32 firstVertex = (sint32)(startVertex + base);
			vkCmdDrawIndexed(cmd, batch * 6, 1, 0, firstVertex, 0);
			++_IndexedDrawCount;

			base += batch * 4;
			remaining -= batch;
		}
	}
	endMaterialMultiPass();
	return ok;
}

bool CDriverVulkan::renderTrianglesWithIndexOffset(CMaterial &mat, uint32 firstIndex, uint32 ntris, uint indexOffset)
{
	if (!setupMaterial(mat))
		return false;
	sint passes = beginMaterialMultiPass();
	bool ok = true;
	for (sint pass = 0; pass < passes; ++pass)
	{
		setupMaterialPass((uint)pass);
		if (!drawIndexed(mat, firstIndex, ntris * 3, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, _IndexFormat / 8))
		{
			ok = false;
			break;
		}
	}
	endMaterialMultiPass();
	return ok;
}

bool CDriverVulkan::renderLinesWithIndexOffset(CMaterial &mat, uint32 firstIndex, uint32 nlines, uint indexOffset)
{
	if (!setupMaterial(mat))
		return false;
	sint passes = beginMaterialMultiPass();
	bool ok = true;
	for (sint pass = 0; pass < passes; ++pass)
	{
		setupMaterialPass((uint)pass);
		if (!drawIndexed(mat, firstIndex, nlines * 2, VK_PRIMITIVE_TOPOLOGY_LINE_LIST, _IndexFormat / 8))
		{
			ok = false;
			break;
		}
	}
	endMaterialMultiPass();
	return ok;
}

bool CDriverVulkan::renderSimpleTrianglesWithIndexOffset(uint32 firstIndex, uint32 ntris, uint indexOffset)
{
	return drawIndexed(*_CurrentMaterial, firstIndex, ntris * 3, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, _IndexFormat / 8);
}

// ---------------------------------------------------------------------------
// Lights
// ---------------------------------------------------------------------------

/// Pack a CLight into the std140 layout the mega shaders read from NlLightTable.
static void packLightToEntry(CLightTableUBOEntry &e, const CLight &light)
{
	const CLight::TLightMode mode = light.getMode();
	e.mode = (sint32)mode;

	if (mode == CLight::DirectionalLight)
	{
		const CVector dir = light.getDirection();
		e.dirOrPos[0] = dir.x;
		e.dirOrPos[1] = dir.y;
		e.dirOrPos[2] = dir.z;
	}
	else
	{
		const CVector pos = light.getPosition();
		e.dirOrPos[0] = pos.x;
		e.dirOrPos[1] = pos.y;
		e.dirOrPos[2] = pos.z;
	}

	const CRGBAF diff(light.getDiffuse());
	e.diffuse[0] = diff.R;
	e.diffuse[1] = diff.G;
	e.diffuse[2] = diff.B;
	e.diffuse[3] = diff.A;

	const CRGBAF spec(light.getSpecular());
	e.specular[0] = spec.R;
	e.specular[1] = spec.G;
	e.specular[2] = spec.B;
	e.specular[3] = spec.A;

	e.constAttn = light.getConstantAttenuation();
	e.linAttn = light.getLinearAttenuation();
	e.quadAttn = light.getQuadraticAttenuation();
	e.spotExp = light.getExponent();

	const CVector spotDir = light.getDirection();
	e.spotDir[0] = spotDir.x;
	e.spotDir[1] = spotDir.y;
	e.spotDir[2] = spotDir.z;
	e.spotCutoff = cosf(light.getCutoff());

	const CRGBAF amb(light.getAmbiant());
	e.ambient[0] = amb.R;
	e.ambient[1] = amb.G;
	e.ambient[2] = amb.B;
	e.ambient[3] = amb.A;
}

void CDriverVulkan::setLight(uint8 num, const CLight &light)
{
	_MegaLightTableValid = false;
	if (num < 8)
	{
		_Lights[num].Mode = (uint8)light.getMode();
		_Lights[num].DirOrPos = (_Lights[num].Mode == CLight::DirectionalLight) ? light.getDirection() : light.getPosition();
		_Lights[num].Diffuse = light.getDiffuse();
		_Lights[num].Ambient = light.getAmbiant();
		_Lights[num].Enabled = true;
		packLightToEntry(_Lights[num].Entry, light);
	}
}

void CDriverVulkan::enableLight(uint8 num, bool enable)
{
	if (num < 8)
	{
		_Lights[num].Enabled = enable;
	}
}

void CDriverVulkan::setAmbientColor(CRGBA color)
{
	_AmbientColor = color;
}

void CDriverVulkan::setPerPixelLightingLight(CRGBA diffuse, CRGBA specular, float shininess)
{
}

void CDriverVulkan::setLightMapDynamicLight(bool enable, const CLight &light)
{
	// Stored, like GL3, until the next LightMap material draw stages it. The
	// light is not added to the scene's light table: it only affects the
	// static lightmapped geometry, through a dedicated 1-entry table.
	_LightMapDynamicLightEnabled = enable;
	if (enable)
	{
		packLightToEntry(_LightMapDynLightEntry, light);
		if (!_LightMapDynLogged)
		{
			_LightMapDynLogged = true;
			const CVector pos = light.getPosition();
			const CRGBA diffuse = light.getDiffuse();
			nlinfo("Vulkan: dynamic lightmap light enabled (diffuse %u,%u,%u pos %.2f,%.2f,%.2f attn %.2f..%.2f)",
				(uint)diffuse.R, (uint)diffuse.G, (uint)diffuse.B,
				pos.x, pos.y, pos.z,
				light.getConstantAttenuation(), light.getQuadraticAttenuation());
		}
	}
	_MegaLightMapDynTableValid = false;
}

bool CDriverVulkan::isLightMapDraw() const
{
	return _CurrentMaterial && _CurrentMaterial->getShader() == CMaterial::LightMap;
}

void CDriverVulkan::enableLightTableMode(bool enable)
{
	_MegaLightTableValid = false;
	_LightTableMode = enable;
}

void CDriverVulkan::setLightTableSize(uint count)
{
	_MegaLightTableValid = false;
	_LightTableSize = std::min(count, 128u);
}

void CDriverVulkan::setLightTableEntry(uint index, const CLight &light)
{
	_MegaLightTableValid = false;
	if (index < 128)
	{
		_LightTable[index].Mode = (uint8)light.getMode();
		_LightTable[index].DirOrPos = (_LightTable[index].Mode == CLight::DirectionalLight) ? light.getDirection() : light.getPosition();
		_LightTable[index].Diffuse = light.getDiffuse();
		_LightTable[index].Ambient = light.getAmbiant();
		_LightTable[index].Enabled = true;
		packLightToEntry(_LightTable[index].Entry, light);
	}
}

void CDriverVulkan::setLights(const sint16 *tableIndices, const uint8 *factors, uint numLights, uint numPerPixelLights, CRGBA ambient, bool attenuationInFactors)
{
	_LightTableAttenuationInFactors = attenuationInFactors;
	// Clear all slots first: the mega shaders read eight packed indices.
	for (uint i = 0; i < 8; ++i)
	{
		_LightIndices[i] = -1;
		_LightFactors[i] = 0;
	}
	_LightCount = std::min(numLights, 8u);
	_NumPerPixelLights = std::min(numPerPixelLights, _LightCount);
	for (uint i = 0; i < _LightCount; ++i)
	{
		const sint16 index = tableIndices[i];
		if (index < 0 || (uint)index >= _LightTableSize || (uint)index >= 128)
			continue;
		_LightIndices[i] = index;
		_LightFactors[i] = factors[i];
	}
	_ObjectAmbient = ambient;
}

// ---------------------------------------------------------------------------
// Matrices / viewport / scissor
// ---------------------------------------------------------------------------

void CDriverVulkan::setFrustum(float left, float right, float bottom, float top, float znear, float zfar, bool perspective)
{
	if (perspective)
		_GLProjMat.frustum(left, right, bottom, top, znear, zfar);
	else
		_GLProjMat.ortho(left, right, bottom, top, znear, zfar);
	if (zfar != znear)
		_OODeltaZ = 1.f / (zfar - znear);
	_ProjChangeBasis = _GLProjMat * _ChangeBasis;
	_MegaCameraDirty = true;
}

void CDriverVulkan::setFrustumMatrix(CMatrix &frustumMatrix)
{
	_GLProjMat = frustumMatrix;
	_ProjChangeBasis = _GLProjMat * _ChangeBasis;
	_MegaCameraDirty = true;
}

CMatrix CDriverVulkan::getFrustumMatrix()
{
	return _GLProjMat;
}

void CDriverVulkan::setupViewMatrix(const CMatrix &mtx)
{
	_ViewMatrix = mtx;
	_ModelViewMatrix = mtx * _ModelMatrix;
	_MegaCameraDirty = true;
}

void CDriverVulkan::setupViewMatrixEx(const CMatrix &mtx, const CVector &cameraPos)
{
	_ViewMatrix = mtx;
	_ModelViewMatrix = mtx * _ModelMatrix;
	_MegaCameraDirty = true;
}

void CDriverVulkan::setupModelMatrix(const CMatrix &mtx)
{
	_ModelMatrix = mtx;
	_ModelViewMatrix = _ViewMatrix * mtx;
}

CMatrix CDriverVulkan::getViewMatrix() const
{
	return _ViewMatrix;
}

// ---------------------------------------------------------------------------
// User clip planes (water reflection passes)
// ---------------------------------------------------------------------------

sint32 CDriverVulkan::clipPlaneMask() const
{
	sint32 mask = 0;
	for (uint i = 0; i < MaxClipPlanes; ++i)
		if (_ClipPlaneEnabled[i])
			mask |= (1 << i);
	return mask;
}

void CDriverVulkan::enableClipPlane(uint index, bool enable)
{
	if (index >= MaxClipPlanes)
		return;
	if (_ClipPlaneEnabled[index] == enable)
		return;
	_ClipPlaneEnabled[index] = enable;
	// The camera UBO carries the mask the vertex shaders fold on.
	_MegaCameraDirty = true;
}

void CDriverVulkan::setClipPlane(uint index, const NLMISC::CPlane &plane)
{
	if (index >= MaxClipPlanes)
		return;

	// The plane is in NeL world space. The shaders' eye-space position is
	// _ViewMatrix * world position; unlike GL3 this driver keeps the whole
	// view matrix (PZB camera position zero), so first move the plane to the
	// camera origin, then transform its normal by the inverse view rotation
	// (the same math as CDriverGL3::setClipPlane with _PZBCameraPos folded in).
	const float pa = plane.a;
	const float pb = plane.b;
	const float pc = plane.c;
	CMatrix invView = _ViewMatrix;
	CMatrix viewToWorld = _ViewMatrix;
	viewToWorld.invert();
	const CVector camPos = viewToWorld.getPos();
	const float pd = plane.d + pa * camPos.x + pb * camPos.y + pc * camPos.z;

	invView.setPos(CVector::Null);
	invView.invert();
	const CVector invI = invView.getI();
	const CVector invJ = invView.getJ();
	const CVector invK = invView.getK();

	_ClipPlaneEye[index][0] = invI.x * pa + invI.y * pb + invI.z * pc;
	_ClipPlaneEye[index][1] = invJ.x * pa + invJ.y * pb + invJ.z * pc;
	_ClipPlaneEye[index][2] = invK.x * pa + invK.y * pb + invK.z * pc;
	_ClipPlaneEye[index][3] = pd;
	_MegaCameraDirty = true;
}

void CDriverVulkan::setupViewport(const CViewport &viewport)
{
	_Viewport = viewport;
	if (_FrameOpen)
	{
		VkViewport vk = computeViewport(currentTargetExtent());
		vkCmdSetViewport(_CommandBuffers[_FrameIndex], 0, 1, &vk);
		_LastViewport = vk;
		_LastViewportValid = true;
	}
}

void CDriverVulkan::getViewport(CViewport &viewport)
{
	viewport = _Viewport;
}

void CDriverVulkan::setupScissor(const CScissor &scissor)
{
	_Scissor = scissor;
	if (_FrameOpen)
	{
		VkExtent2D extent = currentTargetExtent();
		VkRect2D rect;
		rect.offset.x = (sint32)(scissor.X * extent.width);
		rect.offset.y = (sint32)(extent.height - (scissor.Y + scissor.Height) * extent.height);
		rect.extent.width = (uint32)(scissor.Width * extent.width);
		rect.extent.height = (uint32)(scissor.Height * extent.height);
		vkCmdSetScissor(_CommandBuffers[_FrameIndex], 0, 1, &rect);
	}
}

// ---------------------------------------------------------------------------
// Simple state
// ---------------------------------------------------------------------------

void CDriverVulkan::setCullMode(IDriver::TCullMode cullMode)
{
	_CullMode = cullMode;
}

IDriver::TCullMode CDriverVulkan::getCullMode() const
{
	return _CullMode;
}

void CDriverVulkan::setColorMask(bool bRed, bool bGreen, bool bBlue, bool bAlpha)
{
	_ClearColorMask = (bRed ? VK_COLOR_COMPONENT_R_BIT : 0) |
		(bGreen ? VK_COLOR_COMPONENT_G_BIT : 0) |
		(bBlue ? VK_COLOR_COMPONENT_B_BIT : 0) |
		(bAlpha ? VK_COLOR_COMPONENT_A_BIT : 0);
}

void CDriverVulkan::setBlendConstantColor(CRGBA col)
{
	_BlendConstantColor = col;
}

CRGBA CDriverVulkan::getBlendConstantColor() const
{
	return _BlendConstantColor;
}

bool CDriverVulkan::fogEnabled()
{
	return _FogEnabled;
}

void CDriverVulkan::enableFog(bool enable)
{
	_FogEnabled = enable;
}

void CDriverVulkan::setupFog(float start, float end, CRGBA color)
{
	_FogStart = start;
	_FogEnd = end;
	_FogColor = color;
	_MegaCameraDirty = true;
}

void CDriverVulkan::setupFogMode(IDriver::TFogMode mode, float density)
{
	_FogMode = mode;
	_FogDensity = density;
	_MegaCameraDirty = true;
}

float CDriverVulkan::getFogStart() const { return _FogStart; }
float CDriverVulkan::getFogEnd() const { return _FogEnd; }
CRGBA CDriverVulkan::getFogColor() const { return _FogColor; }
IDriver::TFogMode CDriverVulkan::getFogMode() const { return _FogMode; }
float CDriverVulkan::getFogDensity() const { return _FogDensity; }

} /* namespace NLVULKAN */
