/**
 * \file ut_3d_water_reflection.it.cpp
 * \brief The water reflections and the shadow maps around them, drawn with the drivers of the build into a
 * window that is never shown.
 *
 * A frozen water surface (as the instance groups freeze theirs) lies below the camera. The camera looks
 * at it, turns away from it for longer than the scene water envmap keeps its renders, and turns back.
 * In the frame it turns back the water must find its realtime reflection pass, or the scene water
 * envmap rendered for that frame: the frame before had no water to report either of them. The same from
 * inside a building, with the water seen only through its openings; reflection settings changed after the
 * frame is planned; the inputs of the water model; shadow maps through the reflection renders; and the
 * simple render off the water shader.
 */

// NeL - MMORPG Framework <https://wiki.ryzom.dev/>
// Copyright (C) 2010-2026  Winch Gate Property Limited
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

#include "ut_3d_driver_support.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <vector>

#include <nel/misc/types_nl.h>
#include <nel/misc/app_context.h>
#include <nel/misc/common.h>
#include <nel/misc/matrix.h>
#include <nel/misc/bitmap.h>
#include <nel/misc/polygon.h>
#include <nel/misc/rect.h>
#include <nel/misc/vector.h>

#include <nel/3d/clip_trav.h>
#include <nel/3d/cluster.h>
#include <nel/3d/driver.h>
#include <nel/3d/driver_user.h>
#include <nel/3d/material.h>
#include <nel/3d/mesh.h>
#include <nel/3d/portal.h>
#include <nel/3d/scene.h>
#include <nel/3d/scene_group.h>
#include <nel/3d/scene_user.h>
#include <nel/3d/shadow_map.h>
#include <nel/3d/shadow_map_manager.h>
#include <nel/3d/shape_bank.h>
#include <nel/3d/texture_mem.h>
#include <nel/3d/texture_user.h>
#include <nel/3d/u_camera.h>
#include <nel/3d/u_driver.h>
#include <nel/3d/u_instance.h>
#include <nel/3d/u_scene.h>
#include <nel/3d/u_water_env_map.h>
#include <nel/3d/water_model.h>
#include <nel/3d/water_reflection_manager.h>
#include <nel/3d/water_shape.h>

#ifdef NL_OS_WINDOWS
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {

const uint32 s_ViewSize = 128;
// The water is a square of twice this side at height 0; the camera stands this far south of its center,
// this high above it
const float s_HalfSide = 20.f;
const float s_CameraDistance = 30.f;
const float s_CameraHeight = 10.f;
const float s_Fov = (float)NLMISC::Pi / 3.f;
const float s_NearPlane = 0.1f;
const float s_FarPlane = 1000.f;
// A water whose pass needs only a part of the view
const float s_SmallHalfSide = 0.25f * s_HalfSide;
// Where a camera turned away from the water looks: south, a little up (or down under the water)
const NLMISC::CVector s_AwayDirection(0.f, -1.f, 0.3f);
// The animation step of a frame, and the time the scene water envmap keeps a render
const double s_FrameTime = 0.04;
const double s_EnvMapUpdateTime = 0.5;
// The faces a water envmap renders: all but negative z, its lower hemisphere is not used
const uint s_EnvMapFaces = (1u << NL3D::IWaterEnvMapRender::negative_z) - 1;
// Frames looking away: longer than the envmap keeps its render
const uint s_AwayFrames = (uint)(s_EnvMapUpdateTime / s_FrameTime) + 1;
// Frames looking at the water before a case changes something: one that plans with the water seen, and one
// that must find the same plan
const uint s_LookFrames = 2;
// The scene water envmap: small, the tests count its faces and read one colour
const uint s_EnvMapCubeSize = 16;
const uint s_EnvMap2DSize = 32;

class CNelEnvironment : public ::testing::Environment
{
public:
	void SetUp() override
	{
		if (!NLMISC::INelContext::isContextInitialised())
			m_Context = new NLMISC::CApplicationContext();
	}
	void TearDown() override
	{
		delete m_Context;
		m_Context = nullptr;
	}

private:
	NLMISC::CApplicationContext *m_Context = nullptr;
};

::testing::Environment *const s_NelEnvironment = ::testing::AddGlobalTestEnvironment(new CNelEnvironment());

TTestDriver testDriver(NL3D::UDriver::TDriver driver)
{
	switch (driver)
	{
	case NL3D::UDriver::OpenGl:
		return TestDriverOpenGl;
	case NL3D::UDriver::OpenGl3:
		return TestDriverOpenGl3;
	case NL3D::UDriver::Direct3d:
		return TestDriverDirect3d;
	default:
		return TestDriverCount;
	}
}

const char *driverName(NL3D::UDriver::TDriver driver) { return testDriverName(testDriver(driver)); }

/// Whether this build has the driver; the test depends on the drivers it has, so a missing library is a fault
bool driverBuilt(NL3D::UDriver::TDriver driver) { return testDriverBuilt(testDriver(driver)); }

// The drivers every test runs with
const NL3D::UDriver::TDriver s_Drivers[] = { NL3D::UDriver::OpenGl, NL3D::UDriver::OpenGl3, NL3D::UDriver::Direct3d };
const uint s_NumDrivers = sizeof(s_Drivers) / sizeof(s_Drivers[0]);

// Why a case does not run
const char *const s_WindowsOnly = "the hidden native window of this test is made on Windows only";
std::string notBuilt(NL3D::UDriver::TDriver driver) { return NLMISC::toString("this build has no %s driver", driverName(driver)); }
std::string noReflectionPasses(NL3D::UDriver::TDriver driver)
{
	return NLMISC::toString("the %s driver renders no water reflection (no user clip planes with vertex programs)", driverName(driver));
}
std::string noWaterShader(NL3D::UDriver::TDriver driver)
{
	return NLMISC::toString("the %s driver has no water shader: the envmap fallback of the reflections is not drawn", driverName(driver));
}

/// A grey texture of a few pixels, for the maps of the water; the bump maps of the water share their
/// height maps by name
NL3D::ITexture *buildGreyTexture(const std::string &shareName)
{
	const uint size = 4;
	uint8 *data = new uint8[size * size * 4];
	for (uint i = 0; i < size * size * 4; ++i)
		data[i] = 128;
	NL3D::CTextureMem *texture = new NL3D::CTextureMem(data, size * size * 4, true, false, size, size, NLMISC::CBitmap::RGBA);
	texture->setShareName(shareName);
	return texture;
}

/// How the water of the case asks for its reflection, and how the camera sees it
enum TWaterLook
{
	PlanarReflection, // a realtime reflection pass of its plane
	ShapeSceneEnvMap, // the shape shows the scene water envmap
	EnvMapFallback, // realtime reflection with no pass in the budget: the scene water envmap in its place
	EnvMapFallbackSecondPlane, // two planes, a budget of one pass: the smaller one shows the scene water envmap
	EnvMapFallbackFromBelow, // the camera under the water keeps the scene water envmap of the fallback rendered
	Orthographic, // an orthographic camera: the water draws no envmap, none is rendered for it
};

struct CCase
{
	NL3D::UDriver::TDriver Driver;
	TWaterLook Look;
};

const char *lookName(TWaterLook look)
{
	switch (look)
	{
	case PlanarReflection:
		return "PlanarReflection";
	case ShapeSceneEnvMap:
		return "ShapeSceneEnvMap";
	case EnvMapFallback:
		return "EnvMapFallback";
	case EnvMapFallbackSecondPlane:
		return "EnvMapFallbackSecondPlane";
	case EnvMapFallbackFromBelow:
		return "EnvMapFallbackFromBelow";
	case Orthographic:
		return "Orthographic";
	default:
		return "Other";
	}
}

bool usesShapeFlag(TWaterLook look) { return look == ShapeSceneEnvMap || look == Orthographic; }
bool usesFallback(TWaterLook look) { return look == EnvMapFallback || look == EnvMapFallbackSecondPlane || look == EnvMapFallbackFromBelow; }

/// The instance unrotated at this position
void placeAt(NL3D::UTransform &instance, const NLMISC::CVector &pos)
{
	instance.setTransformMode(NL3D::UTransformable::DirectMatrix);
	NLMISC::CMatrix m;
	m.identity();
	m.setPos(pos);
	instance.setMatrix(m);
}

/// A box of 2 m standing on its origin, a model that can cast a shadow map
NL3D::CMesh *buildCasterShape()
{
	NL3D::CMesh::CMeshBuild build;
	build.VertexFlags = NL3D::CVertexBuffer::PositionFlag;
	for (uint v = 0; v < 8; ++v)
		build.Vertices.push_back(NLMISC::CVector((v & 1) ? 1.f : -1.f, (v & 2) ? 1.f : -1.f, (v & 4) ? 2.f : 0.f));
	static const uint quads[6][4] = { { 0, 2, 3, 1 }, { 4, 5, 7, 6 }, { 0, 1, 5, 4 }, { 2, 6, 7, 3 }, { 0, 4, 6, 2 }, { 1, 3, 7, 5 } };
	for (uint q = 0; q < 6; ++q)
	{
		for (uint t = 0; t < 2; ++t)
		{
			NL3D::CMesh::CFace face;
			face.MaterialId = 0;
			face.SmoothGroup = 0;
			const uint corners[3] = { quads[q][0], quads[q][t + 1], quads[q][t + 2] };
			for (uint k = 0; k < 3; ++k)
				face.Corner[k].Vertex = (sint32)corners[k];
			build.Faces.push_back(face);
		}
	}
	NL3D::CMaterial material;
	material.initUnlit();
	material.setDoubleSided(true);
	NL3D::CMeshBase::CMeshBaseBuild base;
	base.Materials.push_back(material);
	NL3D::CMesh *mesh = new NL3D::CMesh();
	mesh->build(base, build);
	return mesh;
}

/// A square of water of this half side around its origin
NL3D::CWaterShape *buildWaterShape(bool shapeSceneEnvMap, float halfSide)
{
	NL3D::CWaterShape *shape = new NL3D::CWaterShape();
	NLMISC::CPolygon2D poly;
	poly.Vertices.push_back(NLMISC::CVector2f(-halfSide, -halfSide));
	poly.Vertices.push_back(NLMISC::CVector2f(halfSide, -halfSide));
	poly.Vertices.push_back(NLMISC::CVector2f(halfSide, halfSide));
	poly.Vertices.push_back(NLMISC::CVector2f(-halfSide, halfSide));
	shape->setShape(poly);
	for (uint k = 0; k < 2; ++k)
	{
		shape->setEnvMap(k, buildGreyTexture(NLMISC::toString("ut_water_envmap%u", k)));
		shape->setHeightMap(k, buildGreyTexture(NLMISC::toString("ut_water_heightmap%u", k)));
	}
	shape->enableRealtimeReflection(!shapeSceneEnvMap);
	shape->setUseSceneWaterEnvMap(0, shapeSceneEnvMap);
	return shape;
}

/// A camera at this position looking at this point
NLMISC::CMatrix cameraLookingAt(const NLMISC::CVector &pos, const NLMISC::CVector &target)
{
	const NLMISC::CVector j = (target - pos).normed();
	const NLMISC::CVector i = (j ^ NLMISC::CVector::K).normed();
	const NLMISC::CVector k = i ^ j;
	NLMISC::CMatrix m;
	m.identity();
	m.setRot(i, j, k);
	m.setPos(pos);
	return m;
}

/// The camera south of the water, looking at it from above (or from below), or turned away to the south
NLMISC::CMatrix waterCamera(bool lookAtWater, bool below)
{
	const float height = below ? -s_CameraHeight : s_CameraHeight;
	const NLMISC::CVector pos(0.f, -s_CameraDistance, height);
	const NLMISC::CVector away(s_AwayDirection.x, s_AwayDirection.y, below ? -s_AwayDirection.z : s_AwayDirection.z);
	return cameraLookingAt(pos, lookAtWater ? NLMISC::CVector::Null : pos + away);
}

/// The faces the scene water envmap renders: how many, which ones, at what time and into which driver
class CFaceCounter : public NL3D::IWaterEnvMapRender
{
public:
	uint Faces = 0;
	uint FaceBits = 0;
	NL3D::TGlobalAnimationTime Time = 0.0;
	NL3D::UDriver *Driver = nullptr;
	/// The colour the faces are cleared to, none when its alpha is 0
	NLMISC::CRGBA Color = NLMISC::CRGBA(0, 0, 0, 0);
	void render(TFace face, NL3D::TGlobalAnimationTime time, NL3D::UDriver &drv) override
	{
		if (Color.A != 0)
			drv.clearBuffers(Color);
		++Faces;
		FaceBits |= 1u << face;
		Time = time;
		Driver = &drv;
	}
};

class CWaterRenders
{
public:
	~CWaterRenders() { release(); }

	/// Driver, scene and scene water envmap; false with the reason when the driver cannot draw here. Without
	/// programs, the driver runs with its vertex, pixel and texture shader programs disabled.
	bool init(NL3D::UDriver::TDriver driverType, nlWindow window, std::string &error, bool withPrograms = true)
	{
		try
		{
			m_Driver = NL3D::UDriver::createDriver(0, driverType);
		}
		catch (const NLMISC::Exception &e)
		{
			error = NLMISC::toString("The %s driver cannot be loaded: %s", driverName(driverType), e.what());
			m_Driver = nullptr;
			return false;
		}
		if (!m_Driver)
		{
			error = NLMISC::toString("The %s driver cannot be loaded.", driverName(driverType));
			return false;
		}
		if (!withPrograms)
		{
			m_Driver->disableHardwareVertexProgram();
			m_Driver->disableHardwarePixelProgram();
			m_Driver->disableHardwareTextureShader();
		}
		if (!m_Driver->setDisplay(window, NL3D::UDriver::CMode((uint16)s_ViewSize, (uint16)s_ViewSize, 32, true), false, true))
		{
			error = NLMISC::toString("The %s driver cannot draw into the hidden window (its log says why).", driverName(driverType));
			return false;
		}
#ifdef NL_OS_WINDOWS
		// The driver learns the size of a window it did not create from WM_SIZE, which reaches it
		// only through its window procedure: nothing passes the messages of the hidden window on
		NL3D::IDriver *driver = static_cast<NL3D::CDriverUser *>(m_Driver)->getDriver();
		typedef void (*TWindowProc)(NL3D::IDriver *, HWND, UINT, WPARAM, LPARAM);
		TWindowProc proc = (TWindowProc)driver->getWindowProc();
		if (proc)
			proc(driver, (HWND)window, WM_SIZE, SIZE_RESTORED, MAKELPARAM(s_ViewSize, s_ViewSize));
#endif
		m_Scene = m_Driver->createScene(false);
		m_Scene->setRealtimeWaterReflectionsEnabled(true);
		m_EnvMap = m_Driver->createWaterEnvMap();
		m_EnvMap->init(s_EnvMapCubeSize, s_EnvMap2DSize, s_EnvMapUpdateTime);
		m_EnvMap->setWaterEnvMapRenderCallback(&m_FaceCounter);
		m_Scene->setWaterEnvMap(m_EnvMap);
		m_Camera = m_Scene->getCam();
		m_Camera.setTransformMode(NL3D::UTransformable::DirectMatrix);
		m_Camera.setPerspective(s_Fov, 1.f, s_NearPlane, s_FarPlane);
		return true;
	}

	void setReflections(uint maxReflections, bool envMapFallback)
	{
		m_Scene->setMaxRealtimeWaterReflections(maxReflections);
		m_Scene->setRealtimeWaterReflectionEnvMapFallback(envMapFallback);
	}

	void setOrthographic() { m_Camera.setFrustum(4.f * s_HalfSide, 4.f * s_HalfSide, s_NearPlane, s_FarPlane, false); }

	/// The shape of the water added i-th
	static std::string waterShapeName(uint i) { return NLMISC::toString("ut_water%u.shape", i); }

	/// A square of water at this position, of this cluster system (none: the world)
	bool addWater(bool shapeSceneEnvMap, float halfSide, const NLMISC::CVector &pos, std::string &error,
	    NL3D::CInstanceGroup *clusterSystem = nullptr)
	{
		const std::string shapeName = waterShapeName((uint)m_Water.size());
		getScene().getShapeBank()->add(shapeName, buildWaterShape(shapeSceneEnvMap, halfSide));
		NL3D::UInstance water = m_Scene->createInstance(shapeName);
		if (water.empty())
		{
			error = "The water has no instance.";
			return false;
		}
		placeAt(water, pos);
		if (clusterSystem)
			water.getObjectPtr()->setClusterSystem(clusterSystem);
		m_Water.push_back(water);
		return true;
	}

	NL3D::UInstance &water(uint i) { return m_Water[i]; }

	/// A building of these clusters and portals, added to the scene as the client adds its instance groups
	NL3D::CInstanceGroup *addBuilding(const std::vector<NL3D::CCluster> &clusters, const std::vector<NL3D::CPortal> &portals)
	{
		NL3D::CInstanceGroup *ig = new NL3D::CInstanceGroup();
		ig->build(NLMISC::CVector::Null, NL3D::CInstanceGroup::TInstanceArray(), clusters, portals);
		EXPECT_TRUE(ig->addToScene(getScene(), &getDriver()));
		m_Buildings.push_back(ig);
		return ig;
	}

	void setCameraClusterSystem(NL3D::CInstanceGroup *clusterSystem) { getScene().getCam()->setClusterSystem(clusterSystem); }

	void release()
	{
		if (m_Scene)
		{
			m_Scene->setWaterEnvMap(nullptr);
			for (uint i = 0; i < m_Water.size(); ++i)
				m_Scene->deleteInstance(m_Water[i]);
			m_Water.clear();
			for (uint i = 0; i < m_Buildings.size(); ++i)
			{
				EXPECT_TRUE(m_Buildings[i]->removeFromScene(getScene()));
				delete m_Buildings[i];
			}
			m_Buildings.clear();
			m_Driver->deleteScene(m_Scene);
			m_Scene = nullptr;
		}
		if (m_Driver)
		{
			if (m_EnvMap)
				m_Driver->deleteWaterEnvMap(m_EnvMap);
			m_EnvMap = nullptr;
			m_Driver->release();
			delete m_Driver;
			m_Driver = nullptr;
		}
	}

	NL3D::CScene &getScene() { return static_cast<NL3D::CSceneUser *>(m_Scene)->getScene(); }
	NL3D::IDriver &getDriver() { return *static_cast<NL3D::CDriverUser *>(m_Driver)->getDriver(); }
	CFaceCounter &faceCounter() { return m_FaceCounter; }
	NL3D::UDriver *userDriver() const { return m_Driver; }
	double time() const { return m_Time; }

	/// Frozen as the instance groups freeze their water: the next render unlinks it from the hierarchy. Water
	/// kept at the scene root cannot leave it.
	void freezeWater()
	{
		for (uint i = 0; i < m_Water.size(); ++i)
			if (!m_Water[i].getObjectPtr()->getForceClipRoot())
				m_Water[i].freezeHRC();
	}

	/// The start of a frame, as the client runs it: animation, camera, envmaps, passes
	void beginFrame(const NLMISC::CMatrix &camera)
	{
		updateEnvMaps(camera);
		beginPasses();
	}

	/// The first part of beginFrame(): animation, camera, envmaps, which plan the frame
	void updateEnvMaps(const NLMISC::CMatrix &camera)
	{
		startFrame(camera);
		renderEnvMaps();
	}

	/// A new frame: animation and camera
	void startFrame(const NLMISC::CMatrix &camera)
	{
		m_Time += s_FrameTime;
		m_Scene->animate(m_Time);
		m_Driver->setViewport(NL3D::CViewport());
		m_Driver->clearBuffers(NLMISC::CRGBA(0, 0, 0, 255));
		m_Scene->setViewport(NL3D::CViewport());
		m_Camera.setMatrix(camera);
	}

	/// The scene water envmap of the frame, planned again when a setting changed since the plan
	void renderEnvMaps() { m_Scene->updateWaterEnvMaps(m_Time); }

	/// The second part of beginFrame(): the passes of the frame
	void beginPasses() { m_NumPasses = m_Scene->beginWaterReflectionPasses(); }

	NL3D::UScene &getUScene() { return *m_Scene; }
	uint numPasses() const { return m_NumPasses; }
	/// The heights of the planes the passes of the last frame reflected
	const std::vector<float> &passPlanes() const { return m_PassPlanes; }
	/// The width of the render target of the first pass of the last frame, 0 without passes
	uint32 passTextureWidth() const { return m_PassTextureWidth; }
	/// The width at the near plane of the reflected frustum of the first pass of the last frame, 0 without passes
	float passFrustumWidth() const { return m_PassFrustumWidth; }
	/// The view (eye) the main render of the following frames is drawn as: 0 for a single view
	void setMainView(uint view) { m_MainView = view; }

	/// The passes and the view, then the end of the frame
	void renderFrame()
	{
		m_PassPlanes.clear();
		m_PassTextureWidth = 0;
		m_PassFrustumWidth = 0.f;
		for (uint p = 0; p < m_NumPasses; ++p)
		{
			NL3D::UWaterReflectionInfo info;
			m_Scene->beginWaterReflectionPass(p, info);
			m_PassPlanes.push_back(info.PlaneZ);
			if (p == 0)
			{
				m_PassTextureWidth = dynamic_cast<NL3D::CTextureUser *>(info.Texture)->getITexture()->getWidth();
				m_PassFrustumWidth = info.FrustumRight - info.FrustumLeft;
			}
			render(false, true);
			m_Scene->endWaterReflectionPass(p);
		}
		m_Scene->setViewport(NL3D::CViewport());
		if (m_MainView != 0)
			m_Scene->setWaterReflectionView(m_MainView);
		render(true, false);
		m_Scene->endWaterReflectionPasses();
		if (m_MainView != 0)
			m_Scene->setWaterReflectionView(0);
		NLMISC::CBitmap center;
		NLMISC::CRect rect(s_ViewSize / 2, s_ViewSize / 2, 1, 1);
		m_Driver->getBufferPart(center, rect);
		m_CenterPixel = center.getPixelColor(0, 0);
		m_Driver->swapBuffers();
	}

	/// The colour in the middle of the view in the last frame
	NLMISC::CRGBA centerPixel() const { return m_CenterPixel; }

private:
	void render(bool doTrav, bool keepTrav)
	{
		m_Scene->beginPartRender();
		m_Scene->renderPart(NL3D::UScene::RenderOpaque, true, doTrav, keepTrav);
		m_Scene->renderPart((NL3D::UScene::TRenderPart)(NL3D::UScene::RenderTransparent | NL3D::UScene::RenderFlare), true, doTrav, keepTrav);
		m_Scene->endPartRender(!keepTrav, true, keepTrav);
	}

	NL3D::UDriver *m_Driver = nullptr;
	NL3D::UScene *m_Scene = nullptr;
	NL3D::UWaterEnvMap *m_EnvMap = nullptr;
	std::vector<NL3D::UInstance> m_Water;
	std::vector<NL3D::CInstanceGroup *> m_Buildings;
	NL3D::UCamera m_Camera;
	CFaceCounter m_FaceCounter;
	double m_Time = 0.0;
	uint32 m_PassTextureWidth = 0;
	float m_PassFrustumWidth = 0.f;
	NLMISC::CRGBA m_CenterPixel = NLMISC::CRGBA(0, 0, 0, 0);
	uint m_MainView = 0;
	uint m_NumPasses = 0;
	std::vector<float> m_PassPlanes;
};

/// The frames of a case: the water frozen, the camera turned away for longer than the scene water envmap keeps
/// its renders, then the frame it turns back
class CReturnFrames
{
public:
	CReturnFrames(CWaterRenders &renders, const NLMISC::CMatrix &look, const NLMISC::CMatrix &away)
		: m_Renders(renders), m_Look(look), m_Away(away)
	{
	}

	/// After the first frame of the water: frozen, looked at with these passes, turned away, up to the plan of
	/// the frame the camera turns back
	void run(uint lookPasses)
	{
		m_Renders.freezeWater();
		for (uint f = 0; f < s_LookFrames; ++f)
		{
			m_Renders.beginFrame(m_Look);
			EXPECT_EQ(m_Renders.numPasses(), lookPasses) << "frame " << f << " looking at the water";
			m_Renders.renderFrame();
		}
		for (uint f = 0; f < s_AwayFrames; ++f)
		{
			m_Renders.beginFrame(m_Away);
			// the first frame away still has the report of the water from the frame before, and its use of
			// the envmap
			if (f > 0)
				EXPECT_EQ(m_Renders.numPasses(), 0u) << "frame " << f << " looking away from the water";
			if (f == 1)
			{
				m_FacesAway = m_Renders.faceCounter().Faces;
				m_Renders.faceCounter().FaceBits = 0;
			}
			m_Renders.renderFrame();
		}
		EXPECT_EQ(m_Renders.faceCounter().Faces, m_FacesAway) << "the scene water envmap is rendered while no water in view shows it";
		m_Renders.beginFrame(m_Look);
	}

	uint newFaces() const { return m_Renders.faceCounter().Faces - m_FacesAway; }

	/// The scene water envmap is rendered whole in the frame the camera turns back: its top hemisphere (the
	/// faces but negative z), at the time of that frame, into the scene's driver
	void expectEnvMapRenderedNow() const
	{
		const CFaceCounter &counter = m_Renders.faceCounter();
		EXPECT_EQ(counter.FaceBits, s_EnvMapFaces) << "the scene water envmap is not rendered in the frame the water comes back into view";
		EXPECT_EQ(counter.Time, m_Renders.time()) << "the faces are rendered for another time than this frame's";
		EXPECT_EQ(counter.Driver, m_Renders.userDriver()) << "the faces are rendered into another driver";
	}

private:
	CWaterRenders &m_Renders;
	NLMISC::CMatrix m_Look;
	NLMISC::CMatrix m_Away;
	uint m_FacesAway = 0;
};

NL3D::UDriver::TDriver driverOf(NL3D::UDriver::TDriver driver) { return driver; }
template <class TCase>
NL3D::UDriver::TDriver driverOf(const TCase &c) { return c.Driver; }

/// The renders of a case with its driver in a hidden window; skipped when this build or platform has no such driver
template <class TParam>
class CWaterRendersTest : public ::testing::TestWithParam<TParam>
{
protected:
	void SetUp() override
	{
#ifndef NL_OS_WINDOWS
		GTEST_SKIP() << s_WindowsOnly;
#else
		const NL3D::UDriver::TDriver driver = driverOf(this->GetParam());
		if (!driverBuilt(driver))
			GTEST_SKIP() << notBuilt(driver);
		m_Window = new CHiddenWindow(s_ViewSize, s_ViewSize);
		ASSERT_TRUE(m_Window->isValid()) << m_Window->error();
		std::string error;
		ASSERT_TRUE(m_Renders.init(driver, m_Window->child(), error)) << error;
#endif
	}

	void TearDown() override
	{
		m_Renders.release();
		delete m_Window;
		m_Window = nullptr;
	}

	CHiddenWindow *m_Window = nullptr;
	CWaterRenders m_Renders;
};

class CUT3DWaterReflection : public CWaterRendersTest<CCase>
{
};

TEST_P(CUT3DWaterReflection, waterBackInViewFindsItsReflectionInItsFirstFrame)
{
	const CCase c = GetParam();
	std::string error;
	const bool drawsPasses = m_Renders.getDriver().supportVertexProgramClipPlanes();
	if (c.Look == PlanarReflection && !drawsPasses)
		GTEST_SKIP() << noReflectionPasses(c.Driver);
	if (usesFallback(c.Look) && !m_Renders.getDriver().supportWaterShader())
		GTEST_SKIP() << noWaterShader(c.Driver);
	m_Renders.setReflections((c.Look == EnvMapFallback || c.Look == EnvMapFallbackFromBelow) ? 0 : 1, usesFallback(c.Look));
	if (c.Look == Orthographic)
		m_Renders.setOrthographic();
	ASSERT_TRUE(m_Renders.addWater(usesShapeFlag(c.Look), s_HalfSide, NLMISC::CVector::Null, error)) << error;
	if (c.Look == EnvMapFallbackSecondPlane)
	{
		// a small plane a little lower behind the first one: the first plane takes the one pass
		ASSERT_TRUE(m_Renders.addWater(false, s_SmallHalfSide, NLMISC::CVector(0.f, s_HalfSide, -1.f), error)) << error;
	}
	const bool wantsEnvMap = c.Look != PlanarReflection && c.Look != Orthographic;
	const uint numPlanarPasses = (c.Look == PlanarReflection || (c.Look == EnvMapFallbackSecondPlane && drawsPasses)) ? 1 : 0;
	const bool below = c.Look == EnvMapFallbackFromBelow;

	m_Renders.beginFrame(waterCamera(true, below));
	m_Renders.renderFrame();
	// clipped against the camera of this frame, not of the render before (none yet: the origin, at its height)
	EXPECT_TRUE(m_Renders.water(0).getObjectPtr()->isClipVisible()) << "the water is not drawn in its first frame";
	CReturnFrames frames(m_Renders, waterCamera(true, below), waterCamera(false, below));
	frames.run(numPlanarPasses);

	// The frame the camera turns back
	EXPECT_EQ(m_Renders.numPasses(), numPlanarPasses) << "the reflection passes of the frame the water comes back into view";
	if (wantsEnvMap)
	{
		// all faces of the envmap rendered at once for this frame, as it was older than it keeps them
		frames.expectEnvMapRenderedNow();
		EXPECT_TRUE(m_Renders.getScene().useWaterEnvMap() != nullptr) << "the water has no scene water envmap in the frame it comes back into view";
	}
	else
	{
		EXPECT_EQ(frames.newFaces(), 0u) << "the scene water envmap is rendered for water that does not show it";
	}
	m_Renders.renderFrame();
}

std::vector<CCase> allCases()
{
	std::vector<CCase> cases;
	const TWaterLook looks[] = { PlanarReflection, ShapeSceneEnvMap, EnvMapFallback, EnvMapFallbackSecondPlane, EnvMapFallbackFromBelow, Orthographic };
	for (uint d = 0; d < s_NumDrivers; ++d)
	{
		for (uint l = 0; l < sizeof(looks) / sizeof(looks[0]); ++l)
		{
			CCase c;
			c.Driver = s_Drivers[d];
			c.Look = looks[l];
			cases.push_back(c);
		}
	}
	return cases;
}

std::string caseName(const ::testing::TestParamInfo<CCase> &info)
{
	return std::string(driverName(info.param.Driver)) + "_" + lookName(info.param.Look);
}

INSTANTIATE_TEST_SUITE_P(Renders, CUT3DWaterReflection, ::testing::ValuesIn(allCases()), caseName);

// ***************************************************************************
// The camera inside a building: the water outside counts as seen only through the openings the clip traversal
// looks through, as the main render draws it.

/// A cluster of this box; its planes face out of it
NL3D::CCluster boxCluster(const NLMISC::CVector &lo, const NLMISC::CVector &hi, bool fatherVisible, bool visibleFromFather, const char *name)
{
	NL3D::CCluster cluster;
	const float x0 = lo.x, y0 = lo.y, z0 = lo.z, x1 = hi.x, y1 = hi.y, z1 = hi.z;
	// each face from three corners turning around its outward normal
	EXPECT_TRUE(cluster.makeVolume(NLMISC::CVector(x1, y0, z0), NLMISC::CVector(x1, y1, z0), NLMISC::CVector(x1, y1, z1)));
	EXPECT_TRUE(cluster.makeVolume(NLMISC::CVector(x0, y0, z0), NLMISC::CVector(x0, y0, z1), NLMISC::CVector(x0, y1, z1)));
	EXPECT_TRUE(cluster.makeVolume(NLMISC::CVector(x0, y1, z0), NLMISC::CVector(x0, y1, z1), NLMISC::CVector(x1, y1, z1)));
	EXPECT_TRUE(cluster.makeVolume(NLMISC::CVector(x0, y0, z0), NLMISC::CVector(x1, y0, z0), NLMISC::CVector(x1, y0, z1)));
	EXPECT_TRUE(cluster.makeVolume(NLMISC::CVector(x0, y0, z1), NLMISC::CVector(x1, y0, z1), NLMISC::CVector(x1, y1, z1)));
	EXPECT_TRUE(cluster.makeVolume(NLMISC::CVector(x0, y0, z0), NLMISC::CVector(x0, y1, z0), NLMISC::CVector(x1, y1, z0)));
	cluster.FatherVisible = fatherVisible;
	cluster.VisibleFromFather = visibleFromFather;
	cluster.Name = name;
	return cluster;
}

/// A portal of the rectangle x0..x1, z0..z1 in the plane y; its front (CPortal::isInFront) faces +y, or -y,
/// towards the camera of the cases
NL3D::CPortal yPortal(float y, float x0, float x1, float z0, float z1, bool frontToCamera, const char *name)
{
	std::vector<NLMISC::CVector> poly;
	poly.push_back(NLMISC::CVector(x0, y, z0));
	poly.push_back(NLMISC::CVector(x0, y, z1));
	poly.push_back(NLMISC::CVector(x1, y, z1));
	poly.push_back(NLMISC::CVector(x1, y, z0));
	if (frontToCamera)
		std::reverse(poly.begin(), poly.end());
	NL3D::CPortal portal;
	EXPECT_TRUE(portal.setPoly(poly));
	portal.setName(name);
	return portal;
}

/// A portal of the rectangle y0..y1, z0..z1 in the plane x
NL3D::CPortal xPortal(float x, float y0, float y1, float z0, float z1, const char *name)
{
	std::vector<NLMISC::CVector> poly;
	poly.push_back(NLMISC::CVector(x, y0, z0));
	poly.push_back(NLMISC::CVector(x, y1, z0));
	poly.push_back(NLMISC::CVector(x, y1, z1));
	poly.push_back(NLMISC::CVector(x, y0, z1));
	NL3D::CPortal portal;
	EXPECT_TRUE(portal.setPoly(poly));
	portal.setName(name);
	return portal;
}

enum TBuildingCase
{
	OpenPortal, // the water through an open portal in view
	ClosedPortal, // the same portal closed
	PortalOutOfView, // the only portal out of view, the water in the frustum behind the wall
	PortalsInRow, // two portals in a row whose openings do not overlap
	TwoOpenings, // the pass goes to the plane in an opening, not to a larger one behind the wall
	TwoOpeningsSwapped, // the same with the portals in the other order
	AutoClusterSystem, // the camera of the automatic cluster system
	FatherVisibleNoPortal, // an interior that sees its father, with no portal
	BackfaceFront, // the root only through a child cluster's portal, the camera in front of it
	BackfaceBehind, // the same, the camera behind it
	OtherClusterSystemOutside, // water of the building's cluster system outside its clusters
	WaterInInterior, // water linked into the interior cluster
	DistMaxGuard, // water beyond its DistMax counts as seen
	OverlappingCameraClusters, // the camera in two clusters, the root through a portal of one of them
	OverlappingCameraClustersSwapped, // the same with the clusters in the other order
	ClippedFromSceneRoot, // water the main render clips from the scene root, the portal closed: seen
};

const char *buildingCaseName(TBuildingCase c)
{
	switch (c)
	{
	case OpenPortal:
		return "OpenPortal";
	case ClosedPortal:
		return "ClosedPortal";
	case PortalOutOfView:
		return "PortalOutOfView";
	case PortalsInRow:
		return "PortalsInRow";
	case TwoOpenings:
		return "TwoOpenings";
	case TwoOpeningsSwapped:
		return "TwoOpeningsSwapped";
	case AutoClusterSystem:
		return "AutoClusterSystem";
	case FatherVisibleNoPortal:
		return "FatherVisibleNoPortal";
	case BackfaceFront:
		return "BackfaceFront";
	case BackfaceBehind:
		return "BackfaceBehind";
	case OtherClusterSystemOutside:
		return "OtherClusterSystemOutside";
	case WaterInInterior:
		return "WaterInInterior";
	case DistMaxGuard:
		return "DistMaxGuard";
	case OverlappingCameraClusters:
		return "OverlappingCameraClusters";
	case OverlappingCameraClustersSwapped:
		return "OverlappingCameraClustersSwapped";
	case ClippedFromSceneRoot:
		return "ClippedFromSceneRoot";
	default:
		return "Other";
	}
}

struct CBuildingCase
{
	NL3D::UDriver::TDriver Driver;
	TBuildingCase Case;
	bool EnvMap; // the scene water envmap in place of the passes (no pass in the budget)
};

// The camera stands in the interior box, south of the water, and looks at the middle of the water through
// the north wall at y = s_WallY
const NLMISC::CVector s_InsideCamera(0.f, -s_CameraDistance, s_CameraHeight);
const float s_WallY = -25.f;
const NLMISC::CVector s_InteriorMin(-5.f, -35.f, 5.f);
const NLMISC::CVector s_InteriorMax(5.f, s_WallY, 15.f);
// outside the north wall, and the door in its middle
const NLMISC::CVector s_ExteriorMin(-5.f, s_WallY, 5.f);
const NLMISC::CVector s_ExteriorMax(5.f, -20.f, 15.f);
const char *const s_DoorName = "door";
// the height of every door, at eye height of the camera
const float s_DoorBottom = 8.f;
const float s_DoorTop = 12.f;
NL3D::CPortal middleDoor() { return yPortal(s_WallY, -2.f, 2.f, s_DoorBottom, s_DoorTop, false, s_DoorName); }
// the water outside, far enough from the clusters that the clip traversal links none of them to it
const NLMISC::CVector s_OutsideWater(0.f, 10.f, 0.f);
const float s_OutsideHalfSide = 8.f;

class CUT3DWaterReflectionBuilding : public CWaterRendersTest<CBuildingCase>
{
};

TEST_P(CUT3DWaterReflectionBuilding, waterOutsideCountsAsSeenOnlyThroughTheOpenings)
{
	const CBuildingCase c = GetParam();
	std::string error;
	if (!c.EnvMap && !m_Renders.getDriver().supportVertexProgramClipPlanes())
		GTEST_SKIP() << noReflectionPasses(c.Driver);
	if (c.EnvMap && !m_Renders.getDriver().supportWaterShader())
		GTEST_SKIP() << noWaterShader(c.Driver);
	m_Renders.setReflections(c.EnvMap ? 0 : 1, true);
	m_Renders.getScene().getClipTrav().setClusterVisibilityTracking(true);

	std::vector<NL3D::CCluster> clusters;
	std::vector<NL3D::CPortal> portals;
	const NLMISC::CVector camera = s_InsideCamera;
	NLMISC::CVector target = NLMISC::CVector::Null;
	bool seen = true;
	switch (c.Case)
	{
	case OpenPortal:
	case ClosedPortal:
	case AutoClusterSystem:
	case DistMaxGuard:
	case ClippedFromSceneRoot:
		clusters.push_back(boxCluster(s_InteriorMin, s_InteriorMax, false, false, "interior"));
		clusters.push_back(boxCluster(s_ExteriorMin, s_ExteriorMax, true, false, "exterior"));
		portals.push_back(middleDoor());
		seen = c.Case != ClosedPortal;
		break;
	case PortalOutOfView:
		// a door in the east wall, at right angles to the view
		clusters.push_back(boxCluster(s_InteriorMin, s_InteriorMax, false, false, "interior"));
		clusters.push_back(boxCluster(NLMISC::CVector(5.f, -35.f, 5.f), NLMISC::CVector(10.f, s_WallY, 15.f), true, false, "exterior"));
		portals.push_back(xPortal(5.f, -31.f, -29.f, s_DoorBottom, s_DoorTop, s_DoorName));
		seen = false;
		break;
	case PortalsInRow:
		// through the first door the view goes left, the second door is to the right
		clusters.push_back(boxCluster(s_InteriorMin, s_InteriorMax, false, false, "interior"));
		clusters.push_back(boxCluster(NLMISC::CVector(-8.f, s_WallY, 5.f), NLMISC::CVector(8.f, -22.f, 15.f), false, false, "middle"));
		clusters.push_back(boxCluster(NLMISC::CVector(-8.f, -22.f, 5.f), NLMISC::CVector(8.f, -18.f, 15.f), true, false, "exterior"));
		portals.push_back(yPortal(s_WallY, -4.f, -2.f, s_DoorBottom, s_DoorTop, false, s_DoorName));
		portals.push_back(yPortal(-22.f, 2.f, 4.f, s_DoorBottom, s_DoorTop, false, "door2"));
		seen = false;
		break;
	case TwoOpenings:
	case TwoOpeningsSwapped:
	{
		// through the middle door the view meets the water at z = 0 beyond y = -5, the other door looks to
		// the right of the small plane; the larger plane at z = -2 between y = -20 and y = -3 lies behind the wall
		clusters.push_back(boxCluster(s_InteriorMin, s_InteriorMax, false, false, "interior"));
		clusters.push_back(boxCluster(s_ExteriorMin, s_ExteriorMax, true, false, "exterior"));
		NL3D::CPortal middle = middleDoor();
		NL3D::CPortal right = yPortal(s_WallY, 2.2f, 2.8f, s_DoorBottom, s_DoorTop, false, "door2");
		portals.push_back(c.Case == TwoOpenings ? middle : right);
		portals.push_back(c.Case == TwoOpenings ? right : middle);
		target = NLMISC::CVector(0.f, -5.f, 0.f);
		break;
	}
	case FatherVisibleNoPortal:
		clusters.push_back(boxCluster(s_InteriorMin, s_InteriorMax, true, false, "interior"));
		break;
	case BackfaceFront:
	case BackfaceBehind:
		// built below: two groups
		break;
	case OtherClusterSystemOutside:
	case WaterInInterior:
		clusters.push_back(boxCluster(s_InteriorMin, s_InteriorMax, false, false, "interior"));
		clusters.push_back(boxCluster(s_ExteriorMin, s_ExteriorMax, true, false, "exterior"));
		portals.push_back(middleDoor());
		seen = c.Case == OtherClusterSystemOutside;
		if (c.Case == WaterInInterior)
			target = NLMISC::CVector(0.f, -20.f, 0.f);
		break;
	case OverlappingCameraClusters:
	case OverlappingCameraClustersSwapped:
	{
		// one cluster has no way out, the other overlaps it around the camera and has the door; the clusters
		// are found in the order of the clip traversal's grid, both orders are tested
		NL3D::CCluster closedRoom = boxCluster(s_InteriorMin, NLMISC::CVector(5.f, -27.f, 15.f), false, false, "closed room");
		NL3D::CCluster hall = boxCluster(NLMISC::CVector(-3.f, -32.f, 5.f), NLMISC::CVector(3.f, s_WallY, 15.f), false, false, "hall");
		clusters.push_back(c.Case == OverlappingCameraClusters ? closedRoom : hall);
		clusters.push_back(c.Case == OverlappingCameraClusters ? hall : closedRoom);
		clusters.push_back(boxCluster(NLMISC::CVector(-3.f, s_WallY, 5.f), NLMISC::CVector(3.f, -20.f, 15.f), true, false, "exterior"));
		portals.push_back(middleDoor());
		break;
	}
	}

	NL3D::CInstanceGroup *building = nullptr;
	if (c.Case == BackfaceFront || c.Case == BackfaceBehind)
	{
		// The camera's group: one big cluster with no way out. The second group's cluster straddles its north
		// boundary and becomes its child (linkToParent); it is seen from its father and has a portal outside
		// the father, into a cluster that sees the root and touches no volume of the first group
		std::vector<NL3D::CCluster> outer;
		outer.push_back(boxCluster(NLMISC::CVector(-10.f, -40.f, 0.f), NLMISC::CVector(10.f, -20.f, 20.f), false, false, "hall"));
		building = m_Renders.addBuilding(outer, std::vector<NL3D::CPortal>());
		std::vector<NL3D::CCluster> inner;
		inner.push_back(boxCluster(NLMISC::CVector(-3.f, -22.f, 5.f), NLMISC::CVector(3.f, -19.f, 15.f), false, true, "porch"));
		inner.push_back(boxCluster(NLMISC::CVector(-3.f, -19.f, 5.f), NLMISC::CVector(3.f, -15.f, 15.f), true, false, "exterior"));
		std::vector<NL3D::CPortal> innerPortals;
		innerPortals.push_back(yPortal(-19.f, -2.f, 2.f, 6.f, 9.f, c.Case == BackfaceFront, s_DoorName));
		NL3D::CInstanceGroup *porch = m_Renders.addBuilding(inner, innerPortals);
		EXPECT_TRUE(porch->linkToParent(building));
		seen = c.Case == BackfaceFront;
	}
	else
	{
		building = m_Renders.addBuilding(clusters, portals);
	}
	if (c.Case == ClosedPortal || c.Case == ClippedFromSceneRoot)
	{
		std::string door = s_DoorName;
		building->setDynamicPortal(door, false);
	}
	m_Renders.setCameraClusterSystem(c.Case == AutoClusterSystem ? (NL3D::CInstanceGroup *)-1 : building);

	if (c.Case == TwoOpenings || c.Case == TwoOpeningsSwapped)
	{
		// the small plane in the opening, the large one behind the wall (budget: one pass)
		ASSERT_TRUE(m_Renders.addWater(false, 3.f, NLMISC::CVector(0.f, 3.f, 0.f), error)) << error;
		ASSERT_TRUE(m_Renders.addWater(false, 8.5f, NLMISC::CVector(0.f, -11.5f, -2.f), error)) << error;
	}
	else if (c.Case == WaterInInterior)
	{
		ASSERT_TRUE(m_Renders.addWater(false, 1.f, NLMISC::CVector(0.f, -27.f, 7.f), error, building)) << error;
	}
	else
	{
		ASSERT_TRUE(m_Renders.addWater(false, s_OutsideHalfSide, s_OutsideWater, error, c.Case == OtherClusterSystemOutside ? building : nullptr)) << error;
		if (c.Case == DistMaxGuard)
			m_Renders.water(0).setDistMax(5.f);
		if (c.Case == ClippedFromSceneRoot)
			m_Renders.water(0).setForceClipRoot(true);
	}

	const NLMISC::CMatrix look = cameraLookingAt(camera, target);
	const NLMISC::CMatrix away = cameraLookingAt(camera, camera + s_AwayDirection);
	m_Renders.beginFrame(look);
	m_Renders.renderFrame();
	CReturnFrames frames(m_Renders, look, away);
	// looking at it, the water the camera does not see gets its pass from the main render's reports when that
	// render draws it
	frames.run(!c.EnvMap && (seen || c.Case == WaterInInterior) ? 1 : 0);

	// The plan of the frame the camera turns back, before the main render reports anything; its walk
	// through the portals leaves no cluster marked as holding the camera for the main render
	std::vector<NL3D::CCluster *> cameraClusters;
	m_Renders.getScene().getClipTrav().fullSearch(cameraClusters, camera);
	for (uint i = 0; i < cameraClusters.size(); ++i)
		EXPECT_FALSE(cameraClusters[i]->isCameraIn()) << cameraClusters[i]->Name << " still holds the camera after the plan";
	const NL3D::CWaterReflectionManager &manager = m_Renders.getScene().getWaterReflectionManager();
	if (c.EnvMap)
	{
		EXPECT_EQ(manager.needsSceneWaterEnvMap(), seen) << "the plan of the return frame";
		if (seen)
			frames.expectEnvMapRenderedNow();
		else
			EXPECT_EQ(frames.newFaces(), 0u) << "the scene water envmap is rendered for water behind the walls";
	}
	else
	{
		EXPECT_EQ(m_Renders.numPasses(), seen ? 1u : 0u) << "the reflection passes of the return frame";
	}
	m_Renders.renderFrame();
	if (!c.EnvMap && seen && (c.Case == TwoOpenings || c.Case == TwoOpeningsSwapped))
	{
		ASSERT_EQ(m_Renders.passPlanes().size(), 1u);
		EXPECT_FLOAT_EQ(m_Renders.passPlanes()[0], 0.f) << "the pass went to the plane behind the wall";
	}

	// The main render through the same building: the clusters it walks, and the water it draws
	std::string expectedClusters;
	if (c.Case == OpenPortal)
		expectedClusters = "exterior interior root";
	else if (c.Case == PortalsInRow)
		expectedClusters = "interior middle";
	else if (c.Case == OverlappingCameraClusters || c.Case == OverlappingCameraClustersSwapped)
		expectedClusters = "closed room exterior hall root";
	if (!expectedClusters.empty())
	{
		const NL3D::CClipTrav &clipTrav = m_Renders.getScene().getClipTrav();
		std::vector<std::string> names;
		const std::vector<NL3D::CCluster *> &visible = m_Renders.getScene().getClipTrav().getVisibleClusters();
		for (uint i = 0; i < visible.size(); ++i)
			names.push_back(visible[i] == clipTrav.RootCluster ? std::string("root") : visible[i]->Name);
		std::sort(names.begin(), names.end());
		std::string walked;
		for (uint i = 0; i < names.size(); ++i)
			walked += (i ? " " : "") + names[i];
		EXPECT_EQ(walked, expectedClusters) << "the clusters the main render walks";
		EXPECT_EQ(m_Renders.water(0).getObjectPtr()->isClipVisible(), c.Case != PortalsInRow) << "the main render's water";
	}
}

std::vector<CBuildingCase> allBuildingCases()
{
	std::vector<CBuildingCase> cases;
	for (uint d = 0; d < s_NumDrivers; ++d)
	{
		for (uint k = OpenPortal; k <= ClippedFromSceneRoot; ++k)
		{
			for (uint e = 0; e < 2; ++e)
			{
				CBuildingCase c;
				c.Driver = s_Drivers[d];
				c.Case = (TBuildingCase)k;
				c.EnvMap = e != 0;
				cases.push_back(c);
			}
		}
	}
	return cases;
}

std::string buildingTestName(const ::testing::TestParamInfo<CBuildingCase> &info)
{
	return std::string(driverName(info.param.Driver)) + "_" + buildingCaseName(info.param.Case) + (info.param.EnvMap ? "_EnvMap" : "_Planar");
}

INSTANTIATE_TEST_SUITE_P(Renders, CUT3DWaterReflectionBuilding, ::testing::ValuesIn(allBuildingCases()), buildingTestName);

// ***************************************************************************
/// A setting of the water reflections the application changes between updateWaterEnvMaps() and
/// beginWaterReflectionPasses(), after the frame is planned
enum TReflectionSetting
{
	MaxReflectionsSetting, // budget 1 -> 0: no pass
	EnabledSetting, // reflections off: no pass
	ForceReflectionsSetting, // a shape without the reflection flag, forced: its pass
	ReflectionShapesSetting, // a shape without the reflection flag, listed by name: its pass
	MaxTexturesSetting, // no render target texture: no pass
	HalfResSetting, // full resolution: a wider render target
	Pow2Setting, // no rounding to a power of two: another render target width
	FixedSizeSetting, // render targets at the size of the water on screen: a narrower one
	EnvMapFallbackSetting, // no fallback: the water no longer shows the scene water envmap
	WaterEnvMapSetting, // no scene water envmap: none to show
	ForceWaterEnvMapSetting, // every shape shows the scene water envmap
};

struct CSettingCase
{
	NL3D::UDriver::TDriver Driver;
	TReflectionSetting Setting;
};

const char *settingName(TReflectionSetting setting)
{
	switch (setting)
	{
	case MaxReflectionsSetting:
		return "MaxReflections";
	case EnabledSetting:
		return "Enabled";
	case ForceReflectionsSetting:
		return "ForceReflections";
	case ReflectionShapesSetting:
		return "ReflectionShapes";
	case MaxTexturesSetting:
		return "MaxTextures";
	case HalfResSetting:
		return "HalfRes";
	case Pow2Setting:
		return "Pow2";
	case FixedSizeSetting:
		return "FixedSize";
	case EnvMapFallbackSetting:
		return "EnvMapFallback";
	case WaterEnvMapSetting:
		return "WaterEnvMap";
	case ForceWaterEnvMapSetting:
		return "ForceWaterEnvMap";
	default:
		return "Other";
	}
}

class CUT3DWaterReflectionSetting : public CWaterRendersTest<CSettingCase>
{
};

TEST_P(CUT3DWaterReflectionSetting, aSettingChangedAfterThePlanIsNotLost)
{
	const CSettingCase c = GetParam();
	std::string error;
	const bool sceneEnvMap = c.Setting == EnvMapFallbackSetting || c.Setting == WaterEnvMapSetting || c.Setting == ForceWaterEnvMapSetting;
	if (!sceneEnvMap && !m_Renders.getDriver().supportVertexProgramClipPlanes())
		GTEST_SKIP() << noReflectionPasses(c.Driver);
	if ((c.Setting == EnvMapFallbackSetting || c.Setting == WaterEnvMapSetting) && !m_Renders.getDriver().supportWaterShader())
		GTEST_SKIP() << noWaterShader(c.Driver);
	m_Renders.setReflections(sceneEnvMap ? 0 : 1, c.Setting == EnvMapFallbackSetting || c.Setting == WaterEnvMapSetting);
	// the shape that shows the scene water envmap has no reflection flag
	const bool unflagged = c.Setting == ForceReflectionsSetting || c.Setting == ReflectionShapesSetting;
	// a small water, whose render target at its own size is narrower than the one from the window
	const float halfSide = c.Setting == FixedSizeSetting ? s_SmallHalfSide : s_HalfSide;
	ASSERT_TRUE(m_Renders.addWater(unflagged, halfSide, NLMISC::CVector::Null, error)) << error;

	const NLMISC::CMatrix look = waterCamera(true, false);
	for (uint f = 0; f < s_LookFrames; ++f)
	{
		m_Renders.beginFrame(look);
		m_Renders.renderFrame();
	}
	const NL3D::CWaterReflectionManager &manager = m_Renders.getScene().getWaterReflectionManager();
	const uint passesBefore = m_Renders.numPasses();
	const uint32 widthBefore = m_Renders.passTextureWidth();
	const bool envMapBefore = manager.needsSceneWaterEnvMap();

	// the envmap settings change after beginWaterReflectionPasses() planned the frame: updateWaterEnvMaps()
	// must plan it again; the others after updateWaterEnvMaps() planned it: beginWaterReflectionPasses() must
	if (sceneEnvMap)
	{
		m_Renders.startFrame(look);
		m_Renders.beginPasses();
	}
	else
	{
		m_Renders.updateEnvMaps(look);
	}
	const uint facesBefore = m_Renders.faceCounter().Faces;
	NL3D::UScene &scene = m_Renders.getUScene();
	switch (c.Setting)
	{
	case MaxReflectionsSetting:
		scene.setMaxRealtimeWaterReflections(0);
		break;
	case EnabledSetting:
		scene.setRealtimeWaterReflectionsEnabled(false);
		break;
	case ForceReflectionsSetting:
		scene.setForceRealtimeWaterReflections(true);
		break;
	case ReflectionShapesSetting:
		scene.setRealtimeWaterReflectionShapes(std::vector<std::string>(1, CWaterRenders::waterShapeName(0)));
		break;
	case MaxTexturesSetting:
		scene.setWaterReflectionMaxTextures(0);
		break;
	case HalfResSetting:
		scene.setWaterReflectionHalfRes(false);
		break;
	case Pow2Setting:
		scene.setWaterReflectionPow2(false);
		break;
	case FixedSizeSetting:
		scene.setWaterReflectionFixedSize(false);
		break;
	case EnvMapFallbackSetting:
		scene.setRealtimeWaterReflectionEnvMapFallback(false);
		break;
	case WaterEnvMapSetting:
		scene.setWaterEnvMap(nullptr);
		break;
	case ForceWaterEnvMapSetting:
		scene.setForceWaterEnvMap(true);
		break;
	}
	if (sceneEnvMap)
		m_Renders.renderEnvMaps();
	else
		m_Renders.beginPasses();
	const bool envMapWanted = manager.needsSceneWaterEnvMap();
	m_Renders.renderFrame();

	switch (c.Setting)
	{
	case MaxReflectionsSetting:
	case EnabledSetting:
	case MaxTexturesSetting:
		EXPECT_EQ(passesBefore, 1u) << "the pass before the change";
		EXPECT_EQ(m_Renders.numPasses(), 0u) << "the pass of the frame the setting turns it off";
		break;
	case ForceReflectionsSetting:
	case ReflectionShapesSetting:
		EXPECT_EQ(passesBefore, 0u) << "a pass for a shape without the reflection flag";
		EXPECT_EQ(m_Renders.numPasses(), 1u) << "no pass in the frame the setting makes the shape reflect";
		break;
	case HalfResSetting:
		EXPECT_GT(widthBefore, 0u) << "the pass before the change";
		EXPECT_EQ(m_Renders.passTextureWidth(), 2 * widthBefore) << "the render target of the frame full resolution is set";
		break;
	case Pow2Setting:
		EXPECT_GT(widthBefore, 0u) << "the pass before the change";
		EXPECT_GT(m_Renders.passTextureWidth(), widthBefore) << "the render target of the frame the rounding down to a power of two stops";
		break;
	case FixedSizeSetting:
		EXPECT_GT(widthBefore, 0u) << "the pass before the change";
		EXPECT_LT(m_Renders.passTextureWidth(), widthBefore) << "the render target of the frame it follows the water's size on screen";
		break;
	case EnvMapFallbackSetting:
		EXPECT_TRUE(envMapBefore) << "the water shows no scene water envmap before the change";
		EXPECT_FALSE(envMapWanted) << "the scene water envmap is still wanted in the frame the fallback is turned off";
		break;
	case WaterEnvMapSetting:
		EXPECT_TRUE(envMapBefore) << "the water shows no scene water envmap before the change";
		EXPECT_EQ(m_Renders.getScene().useWaterEnvMap(), nullptr) << "the water still shows a scene water envmap in the frame it is removed";
		break;
	case ForceWaterEnvMapSetting:
		EXPECT_FALSE(envMapBefore) << "the water shows the scene water envmap before it is forced";
		EXPECT_TRUE(envMapWanted) << "the forced scene water envmap is not wanted in the frame it is forced";
		EXPECT_GT(m_Renders.faceCounter().Faces, facesBefore) << "the scene water envmap is not rendered in the frame it is forced";
		EXPECT_EQ(m_Renders.faceCounter().Time, m_Renders.time()) << "the scene water envmap is not rendered for this frame";
		break;
	}
}

std::vector<CSettingCase> allSettingCases()
{
	std::vector<CSettingCase> cases;
	for (uint d = 0; d < s_NumDrivers; ++d)
	{
		for (uint s = MaxReflectionsSetting; s <= ForceWaterEnvMapSetting; ++s)
		{
			CSettingCase c;
			c.Driver = s_Drivers[d];
			c.Setting = (TReflectionSetting)s;
			cases.push_back(c);
		}
	}
	return cases;
}

std::string settingTestName(const ::testing::TestParamInfo<CSettingCase> &info)
{
	return std::string(driverName(info.param.Driver)) + "_" + settingName(info.param.Setting);
}

INSTANTIATE_TEST_SUITE_P(Renders, CUT3DWaterReflectionSetting, ::testing::ValuesIn(allSettingCases()), settingTestName);

// ***************************************************************************
/// The drivers the tests of one water model run with
std::vector<NL3D::UDriver::TDriver> allDrivers()
{
	return std::vector<NL3D::UDriver::TDriver>(s_Drivers, s_Drivers + s_NumDrivers);
}

std::string driverTestName(const ::testing::TestParamInfo<NL3D::UDriver::TDriver> &info)
{
	return driverName(info.param);
}

/// One reflecting water square at the origin of a scene with one pass and the envmap fallback
class CUT3DWaterModel : public CWaterRendersTest<NL3D::UDriver::TDriver>
{
protected:
	void SetUp() override
	{
		CWaterRendersTest<NL3D::UDriver::TDriver>::SetUp();
		if (IsSkipped() || HasFatalFailure())
			return;
		m_Renders.setReflections(1, true);
	}

	/// The water, a square of this size, after its first frame in front of the camera
	void addWater(float halfSide)
	{
		std::string error;
		ASSERT_TRUE(m_Renders.addWater(false, halfSide, NLMISC::CVector::Null, error)) << error;
		m_Renders.beginFrame(waterCamera(true, false));
		m_Renders.renderFrame();
	}

	const NL3D::CWaterModel &water() { return *static_cast<NL3D::CWaterModel *>(m_Renders.water(0).getObjectPtr()); }
};

TEST_P(CUT3DWaterModel, theSceneWaterEnvMapRuleFollowsEachInput)
{
	ASSERT_NO_FATAL_FAILURE(addWater(s_HalfSide));
	const NL3D::CWaterModel &water = this->water();
	const float above = 5.f;
	const float below = -5.f;
	EXPECT_TRUE(water.wantsSceneWaterEnvMap(true, above, false, true)) << "the fallback of a reflecting surface without a pass";
	EXPECT_FALSE(water.wantsSceneWaterEnvMap(true, above, false, false)) << "off the water shader the surface draws the envmap of its shape";
	EXPECT_FALSE(water.wantsSceneWaterEnvMap(false, above, false, true)) << "the simple render of an orthographic view draws no envmap";
	EXPECT_FALSE(water.wantsSceneWaterEnvMap(true, above, true, true)) << "a surface that takes its pass draws no envmap";
	EXPECT_TRUE(water.wantsSceneWaterEnvMap(true, below, true, true)) << "seen from below the pass is not drawn";
}

TEST_P(CUT3DWaterModel, waterTheRenderDoesNotDrawIsNotInView)
{
	ASSERT_NO_FATAL_FAILURE(addWater(s_HalfSide));
	const NL3D::CWaterModel &water = this->water();
	NL3D::CScene &scene = m_Renders.getScene();
	NLMISC::CPolygon poly;
	EXPECT_TRUE(water.isInView(scene.getClipTrav().WorldFrustumPyramid, poly));
	EXPECT_FALSE(poly.Vertices.empty()) << "no clipped polygon of the water in view";

	scene.enableElementRender(NL3D::UScene::FilterWater, false);
	EXPECT_FALSE(water.isInView(scene.getClipTrav().WorldFrustumPyramid, poly)) << "water filtered out of the render";
	scene.enableElementRender(NL3D::UScene::FilterWater, true);

	m_Renders.water(0).hide();
	m_Renders.beginFrame(waterCamera(true, false));
	m_Renders.renderFrame();
	EXPECT_FALSE(water.isInView(scene.getClipTrav().WorldFrustumPyramid, poly)) << "hidden water";

	m_Renders.water(0).show();
	m_Renders.beginFrame(waterCamera(false, false));
	m_Renders.renderFrame();
	EXPECT_FALSE(water.isInView(scene.getClipTrav().WorldFrustumPyramid, poly)) << "water out of the camera's frustum";
}

TEST_P(CUT3DWaterModel, aStereoFrameReflectsTheWholeView)
{
	if (!m_Renders.getDriver().supportVertexProgramClipPlanes())
		GTEST_SKIP() << noReflectionPasses(GetParam());
	// a small water: its pass needs only a part of the view
	ASSERT_NO_FATAL_FAILURE(addWater(s_SmallHalfSide));
	const NLMISC::CMatrix look = waterCamera(true, false);
	m_Renders.beginFrame(look);
	m_Renders.renderFrame();
	ASSERT_EQ(m_Renders.numPasses(), 1u);
	const float oneView = m_Renders.passFrustumWidth();
	const NL3D::CFrustum &frustum = m_Renders.getScene().getCam()->getFrustum();
	const float wholeView = frustum.Right - frustum.Left;
	EXPECT_LT(oneView, wholeView) << "the small water fills the view";

	// the main render as the second view of a stereo frame: each eye sees the water elsewhere in the view
	m_Renders.setMainView(1);
	m_Renders.beginFrame(look);
	m_Renders.renderFrame();
	m_Renders.setMainView(0);
	m_Renders.beginFrame(look);
	m_Renders.renderFrame();
	ASSERT_EQ(m_Renders.numPasses(), 1u);
	// the box is padded out to the snapped size of the render target region
	EXPECT_GE(m_Renders.passFrustumWidth(), wholeView) << "the pass after a stereo frame does not cover the whole view";
}

// The shadow map of a caster in view is made in the main render of each frame and ages in frames, whatever the number
// of water reflection renders in the frame. Those renders leave the maps alone: their mirrored camera, nearer to a
// caster below the water, would leave the caster the eye sees out of the casters kept around and fade its map out.
TEST_P(CUT3DWaterModel, aShadowMapAgesByFramesThroughTheReflectionRenders)
{
	if (!m_Renders.getDriver().supportVertexProgramClipPlanes())
		GTEST_SKIP() << noReflectionPasses(GetParam());
	ASSERT_NO_FATAL_FAILURE(addWater(s_HalfSide));
	NL3D::CScene &scene = m_Renders.getScene();
	scene.setShadowMapMaxCasterAround(1);
	const std::string casterShape = "ut_caster.shape";
	scene.getShapeBank()->add(casterShape, buildCasterShape());
	// the one the eye sees, near it above the water, and its mirror image below the water, near the mirrored camera
	const NLMISC::CVector seen(0.f, -22.f, 5.f);
	const NLMISC::CVector mirrored(seen.x, seen.y, -seen.z);
	NL3D::UInstance casters[2];
	for (uint i = 0; i < 2; ++i)
	{
		casters[i] = m_Renders.getUScene().createInstance(casterShape);
		ASSERT_FALSE(casters[i].empty());
		placeAt(casters[i], i == 0 ? seen : mirrored);
		casters[i].enableCastShadowMap(true);
		ASSERT_TRUE(casters[i].canCastShadowMap());
	}
	const NL3D::CShadowMap *shadowMap = casters[0].getObjectPtr()->getShadowMap();
	ASSERT_TRUE(shadowMap);

	// Every third frame without a reflection render. A reflection render that took the fade step from the main render
	// would raise the fade of the map the eye sees by a step in each of the other two frames, and the main render lower
	// it by one in the third: one cycle of three frames more than it takes to reach a full fade-out, for the frame
	// where the map is released.
	const uint cycle = 3;
	const uint frames = cycle * ((uint)(1.f / (NL3D_SMM_FADE_SPEED * (float)s_FrameTime)) + 1);
	const NLMISC::CMatrix look = waterCamera(true, false);
	for (uint frame = 0; frame < frames; ++frame)
	{
		const bool reflection = frame % cycle != cycle - 1;
		m_Renders.getUScene().setMaxRealtimeWaterReflections(reflection ? 1 : 0);
		m_Renders.beginFrame(look);
		m_Renders.renderFrame();
		ASSERT_EQ(m_Renders.numPasses(), reflection ? 1u : 0u);
		ASSERT_TRUE(shadowMap->getTexture()) << "frame " << frame << ": the shadow map of the caster the eye sees is released";
		ASSERT_EQ(shadowMap->LastGenerationFrame, scene.getFrameId()) << "frame " << frame << ": the map is not made in this frame, or its age counts renders";
	}
	EXPECT_GT(scene.getNumRender(), scene.getFrameId()) << "as many renders as frames: the test does not tell them apart";
}

// A surface that takes its pass draws the reflection, not the scene water envmap of the fallback: the envmap is not
// rendered for it while the pass runs.
TEST_P(CUT3DWaterModel, aSurfaceWithItsPassLeavesTheSceneWaterEnvMapUnrendered)
{
	if (!m_Renders.getDriver().supportVertexProgramClipPlanes())
		GTEST_SKIP() << noReflectionPasses(GetParam());
	ASSERT_NO_FATAL_FAILURE(addWater(s_HalfSide));
	const NLMISC::CMatrix look = waterCamera(true, false);
	for (uint f = 0; f < s_LookFrames; ++f)
	{
		m_Renders.beginFrame(look);
		m_Renders.renderFrame();
	}
	const uint facesBefore = m_Renders.faceCounter().Faces;
	// longer than the envmap keeps a render: a surface that used it would have it rendered again
	for (uint f = 0; f < s_AwayFrames; ++f)
	{
		m_Renders.beginFrame(look);
		ASSERT_EQ(m_Renders.numPasses(), 1u) << "frame " << f;
		m_Renders.renderFrame();
	}
	EXPECT_EQ(m_Renders.faceCounter().Faces, facesBefore) << "the scene water envmap is rendered for a surface that draws its pass";
}

// An orthographic view draws the simple render, which has no reflection: a reflecting surface gets no pass.
TEST_P(CUT3DWaterModel, anOrthographicViewGetsNoReflectionPass)
{
	if (!m_Renders.getDriver().supportVertexProgramClipPlanes())
		GTEST_SKIP() << noReflectionPasses(GetParam());
	m_Renders.setOrthographic();
	ASSERT_NO_FATAL_FAILURE(addWater(s_HalfSide));
	ASSERT_TRUE(water().isReflectionCapable());
	for (uint f = 0; f < s_LookFrames; ++f)
	{
		m_Renders.beginFrame(waterCamera(true, false));
		EXPECT_EQ(m_Renders.numPasses(), 0u) << "frame " << f << ": a pass for the orthographic view";
		m_Renders.renderFrame();
	}
}

// A plane the main render reports for a shape without the reflection flag gets its pass only when reflections are
// forced on every shape.
TEST_P(CUT3DWaterModel, aPlaneReportedWithoutTheShapeFlagReflectsOnlyWhenForced)
{
	if (!m_Renders.getDriver().supportVertexProgramClipPlanes())
		GTEST_SKIP() << noReflectionPasses(GetParam());
	NL3D::CWaterReflectionManager &manager = m_Renders.getScene().getWaterReflectionManager();
	const NLMISC::CMatrix look = waterCamera(true, false);
	const bool forced[] = { false, true };
	for (bool force : forced)
	{
		m_Renders.getUScene().setForceRealtimeWaterReflections(force);
		m_Renders.beginFrame(look);
		// a plane below the camera over the middle of the view, reported as the main render reports its water
		manager.reportVisibleSurface(-1.f, 0.25f, NLMISC::CVector2f(0.25f, 0.25f), NLMISC::CVector2f(0.75f, 0.75f), false);
		m_Renders.renderFrame();
		m_Renders.beginFrame(look);
		EXPECT_EQ(m_Renders.numPasses(), force ? 1u : 0u) << (force ? "no pass for the forced plane" : "a pass for a plane without the flag");
		m_Renders.renderFrame();
	}
}

INSTANTIATE_TEST_SUITE_P(Renders, CUT3DWaterModel, ::testing::ValuesIn(allDrivers()), driverTestName);

// Off the water shader, the simple render draws the scene water envmap on the side of a surface that asks for it and
// the envmap of its shape on the other: seen from above and from below. The scene envmap is red, the shape's grey.
TEST(CUT3DWaterSimpleRender, eachSideDrawsTheEnvMapItAsksFor)
{
#ifndef NL_OS_WINDOWS
	GTEST_SKIP() << s_WindowsOnly;
#else
	if (!driverBuilt(NL3D::UDriver::OpenGl))
		GTEST_SKIP() << notBuilt(NL3D::UDriver::OpenGl);
	struct CSide
	{
		bool Below;
		bool SceneEnvMap;
	};
	const CSide sides[] = { { false, true }, { false, false }, { true, true }, { true, false } };
	for (const CSide &side : sides)
	{
		SCOPED_TRACE(NLMISC::toString("seen from %s, the side asks for the %s envmap", side.Below ? "below" : "above",
		    side.SceneEnvMap ? "scene water" : "shape"));
		CHiddenWindow window(s_ViewSize, s_ViewSize);
		ASSERT_TRUE(window.isValid()) << window.error();
		CWaterRenders renders;
		std::string error;
		ASSERT_TRUE(renders.init(NL3D::UDriver::OpenGl, window.child(), error, false)) << error;
		ASSERT_FALSE(renders.getDriver().supportWaterShader()) << "the OpenGL driver keeps the water shader with its programs disabled";
		renders.faceCounter().Color = NLMISC::CRGBA(255, 0, 0, 255);
		ASSERT_TRUE(renders.addWater(false, s_HalfSide, NLMISC::CVector::Null, error)) << error;
		NL3D::CWaterShape *shape = NLMISC::safe_cast<NL3D::CWaterShape *>((NL3D::IShape *)renders.water(0).getObjectPtr()->Shape);
		shape->setUseSceneWaterEnvMap(side.Below ? 1 : 0, side.SceneEnvMap);
		shape->setUseSceneWaterEnvMap(side.Below ? 0 : 1, !side.SceneEnvMap);
		// The first frame renders the whole scene envmap at once, and its faces, cleared red, show in the frame
		// buffer behind the transparent water (measured: 164 37 37 where the water draws the grey envmap). The
		// frames after it render at most one face, and the water shows alone: read the pixel in the second frame.
		renders.beginFrame(waterCamera(true, side.Below));
		renders.renderFrame();
		ASSERT_EQ(renders.faceCounter().FaceBits, s_EnvMapFaces) << "the first frame does not render the whole scene envmap";
		renders.beginFrame(waterCamera(true, side.Below));
		renders.renderFrame();
		const NLMISC::CRGBA pixel = renders.centerPixel();
		const std::string color = NLMISC::toString("%u %u %u", (uint)pixel.R, (uint)pixel.G, (uint)pixel.B);
		if (side.SceneEnvMap)
		{
			EXPECT_GT(pixel.R, 0) << "the water does not draw the red scene envmap: " << color;
			EXPECT_EQ(pixel.G, 0) << "the water is not the red of the scene envmap: " << color;
			EXPECT_EQ(pixel.B, 0) << "the water is not the red of the scene envmap: " << color;
		}
		else
		{
			EXPECT_GT(pixel.G, 0) << "the water does not draw the grey envmap of its shape: " << color;
			EXPECT_EQ(pixel.R, pixel.G) << "the water is not the grey of the envmap of its shape: " << color;
			EXPECT_EQ(pixel.B, pixel.G) << "the water is not the grey of the envmap of its shape: " << color;
		}
	}
#endif
}

} // namespace
