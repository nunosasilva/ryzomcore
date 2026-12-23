// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2010-2017  Winch Gate Property Limited
//
// This source file has been modified by the following contributors:
// Copyright (C) 2012  Matt RAYKOWSKI (sfb) <matt.raykowski@gmail.com>
// Copyright (C) 2013  Laszlo KIS-ADAM (dfighter) <dfighter1985@gmail.com>
// Copyright (C) 2020  Jan BOON (Kaetemi) <jan.boon@kaetemi.be>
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



#include "stdpch.h"
//
#include "nel/misc/xml_auto_ptr.h"
//
#include "group_compas.h"
#include "interface_3d_scene.h"
#include "../entities.h"
#include "nel/gui/action_handler.h"
#include "nel/gui/view_bitmap.h"
#include "nel/gui/view_text.h"
#include "nel/gui/ctrl_button.h"

#include <cmath>
#include <limits>
#include "group_map.h"
#include "../continent.h"
#include "../continent_manager.h"
#include "interface_manager.h"
#include "../time_client.h"
#include "people_interraction.h"
#include "../net_manager.h"
#include "../string_manager_client.h"
#include "view_radar.h"
#include "../client_cfg.h"
// Game share
#include "game_share/mission_desc.h"
#include "game_share/inventories.h"
#include "game_share/animal_type.h"

extern NL3D::UCamera MainCam;
extern CEntityManager EntitiesMngr;
extern CContinentManager ContinentMngr;
CCompassDialogsManager * CCompassDialogsManager::_Instance = nullptr;

using namespace std;
using namespace NLMISC;
using namespace STRING_MANAGER;

// ***************************************************************************
CCompassTarget::CCompassTarget()
{
	_Type = North;
	Name = CI18N::get("uiNorth");
}


// ***************************************************************************
void CCompassTarget::serial(NLMISC::IStream &f)
{
	if (!f.isReading())
	{
		// some position state may not support 'serial'
		if (_PositionState && !_PositionState->canSave())
		{
			CCompassTarget defaultCompassTarget;
			f.serial(defaultCompassTarget);
			return;
		}
	}
	f.serialCheck(NELID("CTAR"));
	sint version = f.serialVersion(1);
	f.serial(Pos);
	// for the name, try to save a string identifier if possible, because language may be changed between
	// save & reload
	if (version < 1)
	{
		ucstring name; // Serial old version
		f.serial(name);
		Name = name.toUtf8();
	}
	else
	{
		f.serial(Name);
	}
	std::string language = toLowerAscii(ClientCfg.LanguageCode);
	f.serial(language);
	f.serialEnum(_Type);
	if (_Type == PosTracker)
	{
		CPositionState *ps = _PositionState;
		if (ps)
		{
			nlwarning("ClassName = %s", ps->getClassName().c_str());
		}
		nlwarning("%s poly ptr", f.isReading() ? "reading" : "writing");
		f.serialPolyPtr(ps);
		_PositionState = ps;
	}
	else
	{
		if (f.isReading())
		{
			_PositionState = nullptr;
		}
	}
	f.serialCheck(NELID("_END"));
	// if language has been modified, then we are not able to display correctly the name, so just
	// reset the compass to north to avoid incoherency
	if (f.isReading())
	{
		if (toLowerAscii(ClientCfg.LanguageCode) != language)
		{
			*this = CCompassTarget();
		}
	}
}


// ***************************************************************************
NLMISC_REGISTER_OBJECT(CViewBase, CGroupCompas, std::string, "compas");

CGroupCompas::CGroupCompas(const TCtorParam &param)
:	CGroupContainer(param)
{
	_ArrowShape = nullptr;
	std::fill(_TargetTypeColor, _TargetTypeColor + CCompassTarget::NumTypes, CRGBA::White);
	_Target.setType(CCompassTarget::North);
	_Target.Name = CI18N::get("uiNorth");
	_StartBlinkTime = 0;
	_Blinking = false;
	_NewTargetSelectedColor = CRGBA(255, 127, 0);
	_DistView = nullptr;
	_RadarView = nullptr;
	_RadarRangeView = nullptr;
	_RadarPos = 1; // 50 m
	_DynamicTargetPos = nullptr;
	_LastDynamicTargetPos = 0xFFFFFFFF;
	_SavedTargetValid = false;
	_TargetSetOnce = false;
	_BaseLayoutWidth = 0;
	_BaseLayoutHeight = 0;
	_LayoutScreenWidth = 0;
	_LayoutScreenHeight = 0;
	_LayoutScale = 0.f;
	_BaseLayoutCaptured = false;
	_PositionAlreadyScaled = false;

	CCDBNodeLeaf *pRC = CDBManager::getInstance()->getDbProp("UI:SAVE:RADAR:USE_CAMERA");
	if (pRC)
	{
		ICDBNode::CTextId textId;
		pRC->addObserver( &_UseCameraObs, textId);
	}
}

// ***************************************************************************
CGroupCompas::~CGroupCompas()
{
	CCDBNodeLeaf *pRC = CDBManager::getInstance()->getDbProp("UI:SAVE:RADAR:USE_CAMERA");
	if (pRC)
	{
		ICDBNode::CTextId textId;
		pRC->removeObserver( &_UseCameraObs, textId);
	}
}


// ***************************************************************************
bool CGroupCompas::wantSerialConfig() const
{
	// NB when the user first start the game, the target will befirst set to 'chiang the strong' when
	// missions are being received for the first time. If his fail to occur, we just don't
	// save anything
	return _TargetSetOnce;
}

// ***************************************************************************
void CGroupCompas::serialConfig(NLMISC::IStream &f)
{
	f.serialVersion(0);
	if(!f.isReading())
	{
		_SavedTarget = _Target;
	}
	f.serial(_SavedTarget);
	_SavedTargetValid = true;
}


// ***************************************************************************
void CGroupCompas::updateCoords()
{
	if (!_BaseLayoutCaptured)
	{
		// Let the fixed-size bitmaps take their size from their textures before
		// storing the authored layout.
		CGroupContainer::updateCoords();
		_BaseLayoutWidth = getW(false);
		_BaseLayoutHeight = getH(false);
		captureBaseLayout(this);
		_BaseLayoutCaptured = true;
	}

	updateLayoutScale();
	if (_LayoutScreenWidth > 0 && _LayoutScreenHeight > 0)
		clampWindowToScreen(_LayoutScreenWidth, _LayoutScreenHeight);
	CGroupContainer::updateCoords();
	fixContainerScaledLayout();

	// Set the compas
	if (_ArrowShape == nullptr)
	{
		CInterfaceElement *element = getElement (_Id+":arrow3d");
		if (element)
		{
			// 3d scene
			CInterface3DScene *scene = dynamic_cast<CInterface3DScene *>(element);
			if (scene)
			{
				element = scene->getElement (scene->getId()+":arrow");
				if (element)
				{
					// Shape
					_ArrowShape = dynamic_cast<CInterface3DShape *>(element);
				}
			}
		}
	}

	// Get a pointer on the dist view
	if (_DistView == nullptr)
	{
		CInterfaceElement *element = getElement(_Id+":dist");
		if (element)
			_DistView = dynamic_cast<CViewText*>(element);
	}

	if (_RadarView == nullptr)
	{
		CInterfaceElement *element = getElement(_Id+":visuel:radar");
		if (element)
			_RadarView = dynamic_cast<CViewRadar*>(element);
	}

	if (_RadarRangeView == nullptr)
	{
		CInterfaceElement *element = getElement(_Id+":visuel:range");
		if (element)
			_RadarRangeView = dynamic_cast<CViewText*>(element);
	}
}

// ***************************************************************************
static sint32 scaledLayoutValue(sint32 value, float scale)
{
	return (sint32)floorf(value * scale + 0.5f);
}

// ***************************************************************************
bool CGroupCompas::isContainerOwnedElement(CInterfaceElement *element) const
{
	if (element == nullptr)
		return false;
	return element == _Mover || element == _TitleOpened || element == _TitleClosed ||
		element == _HeaderClosed || element == _HeaderOpened || element == _Content ||
		element == _List || element == _ScrollBar || element == _ViewOpenState ||
		element == _RightButton || element == _HelpButton;
}

// ***************************************************************************
void CGroupCompas::captureBaseLayout(CInterfaceGroup *group)
{
	const std::vector<CInterfaceGroup*> &groups = group->getGroups();
	for (uint i = 0; i < groups.size(); ++i)
	{
		captureBaseLayoutElement(groups[i]);
		captureBaseLayout(groups[i]);
	}

	const std::vector<CCtrlBase*> &controls = group->getControls();
	for (uint i = 0; i < controls.size(); ++i)
		captureBaseLayoutElement(controls[i]);

	const std::vector<CViewBase*> &views = group->getViews();
	for (uint i = 0; i < views.size(); ++i)
		captureBaseLayoutElement(views[i]);
}

// ***************************************************************************
void CGroupCompas::captureBaseLayoutElement(CInterfaceElement *element)
{
	if (element == nullptr)
		return;
	SBaseLayoutElement base;
	// Store the element id, not a raw pointer: container-managed children
	// can be recreated by setup()/updateMover() while the layout is live.
	base.Id = element->getId();
	if (base.Id.empty())
		return;
	base.X = element->getX();
	base.Y = element->getY();
	// Use the non-active-gated sizes: authored inactive elements (dyne,
	// whatsup, container internals) must keep their real size when shown.
	base.W = element->getW(false);
	base.H = element->getH(false);
	base.FontSize = -1;
	base.LineMaxW = -1;
	base.EnableBitmapScale = false;
	base.ContainerOwned = isContainerOwnedElement(element);

	CViewText *text = dynamic_cast<CViewText*>(element);
	if (text)
	{
		base.FontSize = text->getFontSize();
		if (text->getLineMaxW() > 0 && text->getLineMaxW() != std::numeric_limits<sint32>::max())
			base.LineMaxW = text->getLineMaxW();
	}

	CViewBitmap *bitmap = dynamic_cast<CViewBitmap*>(element);
	if (bitmap && !bitmap->getScale())
		base.EnableBitmapScale = true;
	CCtrlButton *button = dynamic_cast<CCtrlButton*>(element);
	if (button && !button->getScale())
		base.EnableBitmapScale = true;

	_BaseLayoutElements.push_back(base);
}

// ***************************************************************************
void CGroupCompas::applyScaledElement(const SBaseLayoutElement &base, CInterfaceElement *element, float scale)
{
	const sint32 x = scaledLayoutValue(base.X, scale);
	const sint32 y = scaledLayoutValue(base.Y, scale);
	const sint32 w = scaledLayoutValue(base.W, scale);
	const sint32 h = scaledLayoutValue(base.H, scale);
	if (element->getX() != x) element->setX(x);
	if (element->getY() != y) element->setY(y);
	if (element->getW(false) != w) element->setW(w);
	if (element->getH(false) != h) element->setH(h);

	if (base.EnableBitmapScale)
	{
		CViewBitmap *bitmap = dynamic_cast<CViewBitmap*>(element);
		if (bitmap && !bitmap->getScale())
			bitmap->setScale(true);
		CCtrlButton *button = dynamic_cast<CCtrlButton*>(element);
		if (button && !button->getScale())
			button->setScale(true);
	}

	if (base.FontSize > 0)
	{
		CViewText *text = dynamic_cast<CViewText*>(element);
		if (text)
		{
			const sint32 fontSize = scaledLayoutValue(base.FontSize, scale);
			if (text->getFontSize() != fontSize)
				text->setFontSize(fontSize, true);
		}
	}

	if (base.LineMaxW > 0)
	{
		CViewText *text = dynamic_cast<CViewText*>(element);
		if (text)
		{
			const sint32 lineMaxW = scaledLayoutValue(base.LineMaxW, scale);
			if (text->getLineMaxW() != lineMaxW)
				text->setLineMaxW(lineMaxW);
		}
	}

	if (CViewRadar *radar = dynamic_cast<CViewRadar*>(element))
	{
		if (fabsf(radar->getSpotScale() - scale) >= 0.001f)
			radar->setSpotScale(scale);
	}
}

// ***************************************************************************
void CGroupCompas::applyLayoutScale()
{
	const float scale = _LayoutScale;

	setW(scaledLayoutValue(_BaseLayoutWidth, scale));
	setH(scaledLayoutValue(_BaseLayoutHeight, scale));

	for (uint i = 0; i < _BaseLayoutElements.size(); ++i)
	{
		const SBaseLayoutElement &base = _BaseLayoutElements[i];
		CInterfaceElement *element = getElement(base.Id);
		if (element != nullptr)
			applyScaledElement(base, element, scale);
	}
}

// ***************************************************************************
void CGroupCompas::fixContainerScaledLayout()
{
	if (!_BaseLayoutCaptured || _LayoutScale <= 0.f)
		return;

	const float scale = _LayoutScale;
	// CGroupContainer::updateCoords() recomputes its own children with the
	// unscaled margins, title width and mover delta. Restore the authored
	// layout for those elements after it has run.
	if (getW(false) != scaledLayoutValue(_BaseLayoutWidth, scale))
		setW(scaledLayoutValue(_BaseLayoutWidth, scale));
	if (getH(false) != scaledLayoutValue(_BaseLayoutHeight, scale))
		setH(scaledLayoutValue(_BaseLayoutHeight, scale));

	for (uint i = 0; i < _BaseLayoutElements.size(); ++i)
	{
		const SBaseLayoutElement &base = _BaseLayoutElements[i];
		if (!base.ContainerOwned)
			continue;
		CInterfaceElement *element = getElement(base.Id);
		if (element == nullptr)
			continue;
		applyScaledElement(base, element, scale);
	}
	// Re-run the base group layout against the final root size so bottom and
	// centre anchored (non-owned) children refresh their real coordinates.
	CInterfaceGroup::updateCoords();
}

// ***************************************************************************
void CGroupCompas::getScaledSizeForBase(sint32 baseW, sint32 baseH, sint32 &scaledW, sint32 &scaledH) const
{
	float scale = 1.f;
	uint32 screenW = 0, screenH = 0;
	CViewRenderer::getInstance()->getScreenSize(screenW, screenH);
	if (baseW > 0 && screenW > 0 && screenH > 0)
	{
		float ratio = ClientCfg.RadarWidthRatio;
		if (ratio < 0.f) ratio = 0.f;
		if (ratio > 1.f) ratio = 1.f;
		float targetWidth = (float)baseW;
		const float ratioWidth = (float)screenW * ratio;
		if (ratioWidth > targetWidth)
			targetWidth = ratioWidth;
		scale = targetWidth / (float)baseW;
		if (scale < 1.f)
			scale = 1.f;
	}
	scaledW = scaledLayoutValue(baseW, scale);
	scaledH = scaledLayoutValue(baseH, scale);
}

// ***************************************************************************
void CGroupCompas::setPositionFromBaseRect(sint32 baseX, sint32 baseY, sint32 baseW, sint32 baseH)
{
	sint32 actualW = baseW, actualH = baseH;
	getScaledSizeForBase(baseW, baseH, actualW, actualH);
	uint32 screenW = 0, screenH = 0;
	CViewRenderer::getInstance()->getScreenSize(screenW, screenH);
	sint32 x = baseX, y = baseY;
	if (screenW > 0 && screenH > 0)
	{
		const sint32 sw = (sint32)screenW, sh = (sint32)screenH;
		const sint32 posXToLeft = baseX;
		const sint32 posXToMiddle = baseX + baseW / 2 - sw / 2;
		const sint32 posXToRight = sw - (baseX + baseW);
		sint32 bestXVal = posXToLeft, bestX = 0;
		if (abs(posXToMiddle) < bestXVal) { bestXVal = abs(posXToMiddle); bestX = 1; }
		if (posXToRight < bestXVal) { bestXVal = posXToRight; bestX = 2; }
		if (bestX == 1) x = sw / 2 + posXToMiddle - actualW / 2;
		else if (bestX == 2) x = sw - posXToRight - actualW;
		else x = baseX;

		const sint32 posYToBottom = baseY - baseH;
		const sint32 posYToMiddle = baseY - baseH / 2 - sh / 2;
		const sint32 posYToTop = sh - baseY;
		sint32 bestYVal = posYToBottom, bestY = 0;
		if (abs(posYToMiddle) * 6 < bestYVal) { bestYVal = abs(posYToMiddle) * 6; bestY = 1; }
		if (posYToTop < bestYVal) bestY = 2;
		if (bestY == 1) y = sh / 2 + posYToMiddle + actualH / 2;
		else if (bestY == 2) y = sh - posYToTop;
		else y = posYToBottom + actualH;
	}
	setXAndInvalidateCoords(x);
	setYAndInvalidateCoords(y);
	_PositionAlreadyScaled = (_LayoutScale <= 0.f);
}

// ***************************************************************************
void CGroupCompas::updateLayoutScale()
{
	uint32 screenW, screenH;
	CViewRenderer::getInstance()->getScreenSize(screenW, screenH);
	if (screenW == 0 || screenH == 0 || _BaseLayoutWidth <= 0)
		return;

	if ((sint32)screenW == _LayoutScreenWidth && _LayoutScale > 0.f)
	{
		_LayoutScreenHeight = (sint32)screenH;
		return;
	}

	const sint32 oldW = _LayoutScale > 0.f ? scaledLayoutValue(_BaseLayoutWidth, _LayoutScale) : _BaseLayoutWidth;
	const sint32 oldH = _LayoutScale > 0.f ? scaledLayoutValue(_BaseLayoutHeight, _LayoutScale) : _BaseLayoutHeight;
	const sint32 currentX = getX();
	const sint32 currentY = getY();
	_LayoutScreenWidth = (sint32)screenW;
	_LayoutScreenHeight = (sint32)screenH;

	float ratio = ClientCfg.RadarWidthRatio;
	if (ratio < 0.f) ratio = 0.f;
	if (ratio > 1.f) ratio = 1.f;

	float targetWidth = (float)_BaseLayoutWidth;
	float ratioWidth = (float)screenW * ratio;
	if (ratioWidth > targetWidth)
		targetWidth = ratioWidth;

	float scale = targetWidth / (float)_BaseLayoutWidth;
	if (scale < 1.f)
		scale = 1.f;

	if (_LayoutScale > 0.f && fabsf(scale - _LayoutScale) < 0.001f)
		return;

	_LayoutScale = scale;
	applyLayoutScale();
	if (!_PositionAlreadyScaled)
	{
		// Keep the same screen anchor when the visible layout size changes.
		const sint32 sw = (sint32)screenW, sh = (sint32)screenH;
		const sint32 newW = getW(false), newH = getH(false);
		const sint32 posXToLeft = currentX;
		const sint32 posXToMiddle = currentX + oldW / 2 - sw / 2;
		const sint32 posXToRight = sw - (currentX + oldW);
		sint32 bestXVal = posXToLeft, bestX = 0;
		if (abs(posXToMiddle) < bestXVal) { bestXVal = abs(posXToMiddle); bestX = 1; }
		if (posXToRight < bestXVal) { bestXVal = posXToRight; bestX = 2; }
		sint32 newX = currentX;
		if (bestX == 1) newX = sw / 2 + posXToMiddle - newW / 2;
		else if (bestX == 2) newX = sw - posXToRight - newW;
		if (newX != getX())
			setX(newX);

		const sint32 posYToBottom = currentY - oldH;
		const sint32 posYToMiddle = currentY - oldH / 2 - sh / 2;
		const sint32 posYToTop = sh - currentY;
		sint32 bestYVal = posYToBottom, bestY = 0;
		if (abs(posYToMiddle) * 6 < bestYVal) { bestYVal = abs(posYToMiddle) * 6; bestY = 1; }
		if (posYToTop < bestYVal) bestY = 2;
		sint32 newY = currentY;
		if (bestY == 1) newY = sh / 2 + posYToMiddle + newH / 2;
		else if (bestY == 2) newY = sh - posYToTop;
		else newY = posYToBottom + newH;
		if (newY != getY())
			setY(newY);
	}
	_PositionAlreadyScaled = false;

	nlinfo("COMPASS layout: screen %ux%u, base %dx%d, width %d, scale %.3f",
		screenW, screenH, _BaseLayoutWidth, _BaseLayoutHeight, getW(false), scale);
}

// ***************************************************************************
void CGroupCompas::clampWindowToScreen(sint32 screenW, sint32 screenH)
{
	// Windows are positioned from the bottom-left corner: Y is the top edge.
	// Only move the window when the new size actually pushes it off-screen, so
	// a window the user placed at an edge keeps its position across sessions.
	sint32 x = getX();
	sint32 y = getY();
	sint32 w = getW(false);
	sint32 h = getH(false);

	if (x + w > screenW)
		x = screenW - w;
	if (x < 0)
		x = 0;
	if (y - h < 0)
		y = h;
	if (y > screenH)
		y = screenH;

	if (x != getX())
		setX(x);
	if (y != getY())
		setY(y);
}

// ***************************************************************************
void CGroupCompas::blink()
{
	_Blinking = true;
	_StartBlinkTime = TimeInSec;
}

// ***************************************************************************
NLMISC::CVector2f CGroupCompas::getNorthPos(const NLMISC::CVector2f &userPos) const
{
	return NLMISC::CVector2f(userPos.x, userPos.y + 1.f);
}

// ***************************************************************************
void CGroupCompas::draw()
{
	if ((uint) _Target.getType() >= CCompassTarget::NumTypes) return;
	CInterfaceManager *im = CInterfaceManager::getInstance();

	if (_RadarView && _UseCameraObs._changed)
	{
		_UseCameraObs._changed = false;
		_RadarView->setUseCamera(_UseCameraObs._useCamera);
	}

	//
	const NLMISC::CVectorD &userPosD = UserEntity->pos();
	NLMISC::CVector userPos((float) userPosD.x, (float) userPosD.y, (float) userPosD.z);
	NLMISC::CVector2f targetPos(0.f, 0.f);
	// if a position tracker is provided, use it
	CCompassTarget displayedTarget = _Target;
	float myAngle;

	if (_UseCameraObs._useCamera)
	{
		CVector projectedFront = MainCam.getMatrix().getJ();
		if (projectedFront.norm() <= 0.01f)
		{
			projectedFront = MainCam.getMatrix().getK();
			projectedFront.z = 0.f;
		}
		CVector cam = projectedFront.normed();
		myAngle = (float)atan2(cam.y, cam.x);
	}
	else
	{
		const CVector &front = UserEntity->front();
		myAngle = (float)atan2 (front.y, front.x);
	}

	switch(_Target.getType())
	{
		case CCompassTarget::North:
			targetPos.set(userPos.x, userPos.y + 1.f);
		break;
		case CCompassTarget::PosTracker:
		{
			sint32 x = 0, y = 0;
			if (_Target.getPositionState())
			{
				if (_Target.getPositionState()->getPos(x, y))
				{
					targetPos.set(x * 0.001f, y * 0.001f);
				}
			}
			if (x == 0 && y == 0)
			{
				displayedTarget = CCompassTarget();
				targetPos = getNorthPos(userPos);
			}
		}
		break;
		case CCompassTarget::Selection:
		{
			if (UserEntity->selection() != CLFECOMMON::INVALID_SLOT && UserEntity->selection() != 0)
			{
				CEntityCL *sel = EntitiesMngr.entity(UserEntity->selection());
				if (sel != nullptr)
				{
					_Target.Name = sel->removeTitleAndShardFromName(sel->getEntityName());
					if (_Target.Name.empty())
					{
						_Target.Name = sel->getTitle();
					}
					targetPos.set((float)sel->pos().x, (float)sel->pos().y);
				}
			}
			else
			{
				displayedTarget = CCompassTarget();
				targetPos = getNorthPos(userPos);
			}
		}
		break;
		case CCompassTarget::Home:
		{
			// get pos
			CCDBNodeLeaf *pos = NLGUI::CDBManager::getInstance()->getDbProp(COMPASS_DB_PATH ":HOME_POINT");
			sint32 px = (sint32) (pos->getValue64() >> 32);
			sint32 py = pos->getValue32();
			if (px != 0 || py != 0)
			{
				targetPos.set(px * 0.001f, py * 0.001f);
			}
			else
			{
				displayedTarget = CCompassTarget();
				targetPos = getNorthPos(userPos);
			}
		}
		break;
		default:
			targetPos = _Target.Pos;
		break;
	}

	CRGBA color = _TargetTypeColor[displayedTarget.getType()];

	// apply blinking color if there's one
	if (_Blinking)
	{
		float dt = (float) (TimeInSec - _StartBlinkTime);
		if (dt >= COMPASS_BLINK_TIME)
		{
			_Blinking = false;
		}
		else
		{
			float blinkAmount;
			if (dt > COMPASS_BLINK_TIME * 0.5f)
			{
				blinkAmount = 2.f * (COMPASS_BLINK_TIME - dt);
			}
			else
			{
				blinkAmount = 2.f * dt;
			}
			color.blendFromui(color, _NewTargetSelectedColor, (uint8) (blinkAmount * 255.f));
		}
	}

	// todo hulud add here guild and bots locations

	if (_ArrowShape)
	{
		// Set the color
		if (_ArrowShape->getShape().getNumMaterials()>0)
			_ArrowShape->getShape().getMaterial(0).setDiffuse(color);

		// Set angle
		float deltaX = targetPos.x - userPos.x;
		float deltaY = targetPos.y - userPos.y;
		float targetAngle = (float)atan2 (deltaY, deltaX);
		_ArrowShape->setRotZ ((float)(targetAngle - myAngle)*180.f/(float)Pi);

		// Set the distance text
		if (_DistView)
		{
			bool active = (ContinentMngr.cur() && !ContinentMngr.cur()->Indoor);
			if (_DistView->getActive() != active)
				_DistView->setActive (active);

			if (active)
			{
				float dist = (float)sqrt(deltaX*deltaX+deltaY*deltaY);

				// The text
				char message[50];
				string  distText;
				if (displayedTarget.getType() != CCompassTarget::North)
				{
					if (dist > 999.0f)
					{
						smprintf (message, 50, "%.1f ", dist/1000.0f);
						distText = message + CI18N::get("uiKilometerUnit");
					}
					else
					{
						smprintf (message, 50, "%.0f ", dist);
						distText = message + CI18N::get("uiMeterUnit");
					}
					distText = distText + " - " + displayedTarget.Name;
				}
				else
				{
					distText = displayedTarget.Name;
				}
				if (_DistViewText != distText)
				{
					_DistView->setText(distText);
					_DistViewText = distText;
				}
			}
		}
	}

	CCtrlBase *toolTip = getCtrl("open_menu");
	if (toolTip)
	{
		if (displayedTarget.getType() != CCompassTarget::North)
			toolTip->setDefaultContextHelp(displayedTarget.Name);
		else
			toolTip->setDefaultContextHelp(std::string());
	}

	if (displayedTarget.Name != _CurrTargetName)
	{
		_CurrTargetName = displayedTarget.Name;
	}
	CGroupContainer::draw ();
}

// ***************************************************************************

bool CGroupCompas::handleEvent (const NLGUI::CEventDescriptor &event)
{
	if (event.getType() == NLGUI::CEventDescriptor::mouse)
	{
		const NLGUI::CEventDescriptorMouse &eventDesc = (const NLGUI::CEventDescriptorMouse &)event;
		//
		if ((_RadarView != nullptr) && (_RadarRangeView != nullptr))
		{
			if (eventDesc.getEventTypeExtended() == NLGUI::CEventDescriptorMouse::mousewheel)
			{
				CInterfaceManager *pIM = CInterfaceManager::getInstance();
				_RadarPos = NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:RADARZOOM")->getValue32();
				if (eventDesc.getWheel() > 0)
				{
					// Zoom out
					if (_RadarPos > 0) _RadarPos--;
				}
				else
				{
					// Zoom in
					if (_RadarPos < 3) _RadarPos++;
				}

				NLGUI::CDBManager::getInstance()->getDbProp("UI:SAVE:RADARZOOM")->setValue32(_RadarPos);
			}
		}
	}

	return CGroupContainer::handleEvent(event);
}


// ***************************************************************************

void CGroupCompas::setTarget(const CCompassTarget &target)
{
	if (_LastDynamicTargetPos != 0xFFFFFFFF)
	{
		_LastDynamicTargetPos = 0xFFFFFFFF;
		// ask server for no dynamic target update
		CBitMemStream out;
		if (GenericMsgHeaderMngr.pushNameToStream("TARGET:COMPASS_NOT_DYNAMIC", out))
		{
			NetMngr.push(out);
			//nlinfo("impulseCallBack : TARGET:COMPASS_NOT_DYNAMIC sent");
		}
		else
			nlwarning(" unknown message name 'TARGET:COMPASS_NOT_DYNAMIC");
	}

	_Target = target;
	_TargetSetOnce = true;
}


// ***************************************************************************

bool CGroupCompas::parse (xmlNodePtr cur, CInterfaceGroup *parentGroup)
{
	// Call parent
	CGroupContainer::parse (cur, parentGroup);

	// The children have been rebuilt; the authored layout must be captured again.
	_BaseLayoutElements.clear();
	_BaseLayoutWidth = 0;
	_BaseLayoutHeight = 0;
	_LayoutScreenWidth = 0;
	_LayoutScreenHeight = 0;
	_LayoutScale = 0.f;
	_BaseLayoutCaptured = false;
	_PositionAlreadyScaled = false;

	// Look for the arrow shape
	_ArrowShape = nullptr;
	//
	CXMLAutoPtr ptr;
	ptr = xmlGetProp (cur, (xmlChar*)"north_color");
	if (ptr) _TargetTypeColor[CCompassTarget::North] = convertColor(ptr);
	//
	ptr = xmlGetProp (cur, (xmlChar*)"selection_color");
	if (ptr) _TargetTypeColor[CCompassTarget::Selection] = convertColor(ptr);
	//
	ptr = xmlGetProp (cur, (xmlChar*)"home_color");
	if (ptr) _TargetTypeColor[CCompassTarget::Home] = convertColor(ptr);
	//
	ptr = xmlGetProp (cur, (xmlChar*)"respawn_color");
	if (ptr) _TargetTypeColor[CCompassTarget::Respawn] = convertColor(ptr);
	//
	ptr = xmlGetProp (cur, (xmlChar*)"continent_landmark_color");
	if (ptr) _TargetTypeColor[CCompassTarget::ContinentLandMark] = convertColor(ptr);
	//
	ptr = xmlGetProp (cur, (xmlChar*)"mission_landmark_color");
	if (ptr) _TargetTypeColor[CCompassTarget::PosTracker] = convertColor(ptr); // TODO : see if more colors are needed for animal, mission target, etc.
	                                                                           // for now same color for dyanmic tracking of position
	//
	ptr = xmlGetProp (cur, (xmlChar*)"user_landmark_color");
	if (ptr) _TargetTypeColor[CCompassTarget::UserLandMark] = convertColor(ptr);
	//
	ptr = xmlGetProp (cur, (xmlChar*)"new_target_selected_color");
	if (ptr) _NewTargetSelectedColor = convertColor(ptr);
	//

	_DynamicTargetPos = NLGUI::CDBManager::getInstance()->getDbProp(COMPASS_DB_PATH ":TARGET");

	return true;
}

// ***************************************************************************
void CGroupCompas::CDBUseCameraObs::update( NLMISC::ICDBNode *node)
{
	_changed = true;
	_useCamera = ((CCDBNodeLeaf*)node)->getValueBool();
}

// ***************************************************************************
bool	buildCompassTargetFromTeamMember(CCompassTarget &ct, uint teamMemberId)
{
	CInterfaceManager	*pIM= CInterfaceManager::getInstance();

	CCDBNodeLeaf	*entityNode = NLGUI::CDBManager::getInstance()->getDbProp(toString(TEAM_DB_PATH ":%d:UID", teamMemberId), false);
	CCDBNodeLeaf	*nameNode = NLGUI::CDBManager::getInstance()->getDbProp(toString(TEAM_DB_PATH ":%d:NAME", teamMemberId), false);
	if (nameNode && nameNode->getValueBool() && entityNode && entityNode->getValue32()!=0 && nameNode)
	{
		CSmartPtr<CTeammatePositionState> tracker = new CTeammatePositionState;
		tracker->build(toString(TEAM_DB_PATH ":%d", teamMemberId));
		ct.setPositionState(tracker);

		CStringManagerClient *pSMC = CStringManagerClient::instance();
		string name;
		if (pSMC->getString(nameNode->getValue32(), name))
			ct.Name = CEntityCL::removeTitleAndShardFromName(name); // TODO : dynamic support for name
		else
			ct.Name = CI18N::get("uiNotReceived");
		return true;
	}

	return false;
}


// ***************************************************************************
// 0..MAX_INVENTORY_ANIMAL
 bool	buildCompassTargetFromAnimalMember(CCompassTarget &ct, uint animalMemberId)
{
	CInterfaceManager	*pIM= CInterfaceManager::getInstance();

	string			dbBase;
	if(animalMemberId<MAX_INVENTORY_ANIMAL+1)
	{
		ANIMAL_TYPE::EAnimalType at;
		at = (ANIMAL_TYPE::EAnimalType)NLGUI::CDBManager::getInstance()->getDbProp("SERVER:PACK_ANIMAL:BEAST"+toString(animalMemberId-1)+":TYPE")->getValue32();
		string sPrefix;
		switch(at)
		{
			default:
			case ANIMAL_TYPE::All:	  sPrefix = "uiPATitleMount";  break;
			case ANIMAL_TYPE::Mount:  sPrefix = "uiPATitleMount";  break;
			case ANIMAL_TYPE::Packer: sPrefix = "uiPATitlePacker"; break;
			case ANIMAL_TYPE::Demon:  sPrefix = "uiPATitleDemon";  break;
		}

		dbBase= toString("SERVER:PACK_ANIMAL:BEAST%d", animalMemberId-1);
		// +1, its normal, see en.uxt
		ct.Name= CI18N::get(sPrefix+toString(animalMemberId));
	}
	else
		return false;

	// get if present or not
	CCDBNodeLeaf	*statusNode = NLGUI::CDBManager::getInstance()->getDbProp(dbBase + ":STATUS", false);
	if (statusNode && ANIMAL_STATUS::isSpawned((ANIMAL_STATUS::EAnimalStatus)statusNode->getValue32()) )
	{
		CSmartPtr<CAnimalPositionState> tracker = new CAnimalPositionState;
		tracker->build(dbBase);
		ct.setPositionState(tracker);
		return true;
	}

	return false;
}


// ***************************************************************************
NLMISC_REGISTER_OBJECT(CViewBase, CGroupCompasMenu, std::string, "menu_compas");

CGroupCompasMenu::CGroupCompasMenu(const TCtorParam &param)
:	CGroupMenu(param)
{
}

// ***************************************************************************

CGroupCompasMenu::~CGroupCompasMenu()
{
}

// ***************************************************************************
bool CGroupCompasMenu::parse(xmlNodePtr cur, CInterfaceGroup *parent /*=NULL*/)
{
	if (!CGroupMenu::parse(cur, parent)) return false;
	CXMLAutoPtr compass((const char*) xmlGetProp (cur,  (xmlChar*)"compass"));
	if (compass) _TargetCompass = (const char *) compass;
	return true;
}

// Helper for sorting landmarks
static inline bool UserLandMarksSortPredicate(const CUserLandMark& lm1, const CUserLandMark& lm2)
{
	return toLower(lm1.Title) < toLower(lm2.Title);
}

// ***************************************************************************
// Called when we activate the compass menu
void CGroupCompasMenu::setActive (bool state)
{
	if (state && getRootMenu())
	{
		CInterfaceManager *im = CInterfaceManager::getInstance();
		uint	k;


		// **** First clear entries
		// get first SubMenu.
		uint numLines = getRootMenu()->getNumLines();
		uint firstSubMenu = numLines;
		for(k = 0; k < numLines; ++k)
		{
			if (getRootMenu()->getSubMenu(k))
			{
				firstSubMenu = k;
				break;
			}
		}
		// remove lines until first sub menu
		for(k = 0; k < firstSubMenu; ++k)
		{
			getRootMenu()->removeLine(0);
		}

		// clear all possible targets
		Targets.clear();

		// Get the 3 sub menus now (since not so many lines)
		CGroupSubMenu	*missionSubMenu = nullptr;
		CGroupSubMenu	*landMarkSubMenu = nullptr;
		CGroupSubMenu	*teamSubMenu = nullptr;
		CGroupSubMenu	*animalSubMenu = nullptr;
		CGroupSubMenu	*dialogsSubMenu = nullptr;
		sint			missionLineIndex= 0;
		sint			landMarkLineIndex= 0;
		sint			teamLineIndex= 0;
		sint			animalLineIndex= 0;
		sint			dialogLineIndex= 0;
		numLines = getRootMenu()->getNumLines();
		for(k=0;k<numLines;k++)
		{
			CGroupSubMenu	*subMenu= getRootMenu()->getSubMenu(k);
			if(subMenu)
			{
				if(getRootMenu()->getLineId(k)=="mission")
					missionLineIndex= k, missionSubMenu= subMenu;
				else if(getRootMenu()->getLineId(k)=="land_mark")
					landMarkLineIndex= k, landMarkSubMenu= subMenu;
				else if(getRootMenu()->getLineId(k)=="team")
					teamLineIndex= k, teamSubMenu= subMenu;
				else if(getRootMenu()->getLineId(k)=="animal")
					animalLineIndex= k, animalSubMenu= subMenu;
				else if(getRootMenu()->getLineId(k)=="dialogs")
					dialogLineIndex= k, dialogsSubMenu= subMenu;
			}
		}


		// **** append North/Target etc...
		{
			uint lineIndex = 0;
			CCompassTarget ct;
			// North
			ct.setType(CCompassTarget::North);
			ct.Name = CI18N::get("uiNorth");
			Targets.push_back(ct);
			getRootMenu()->addLineAtIndex(lineIndex ++, ct.Name, "set_compas", toString ("compass=%s|id=%d|menu=%s", _TargetCompass.c_str(), (int) Targets.size() - 1, _Id.c_str()));
			// Home
			CCDBNodeLeaf *pos = NLGUI::CDBManager::getInstance()->getDbProp(COMPASS_DB_PATH ":HOME_POINT");
			sint32 px = (sint32) (pos->getValue64() >> 32);
			sint32 py = pos->getValue32();
			if (px != 0 || py != 0)
			{
				ct.setType(CCompassTarget::Home);
				ct.Name = CI18N::get("uiHome");
				Targets.push_back(ct);
				getRootMenu()->addLineAtIndex(lineIndex ++,  ct.Name, "set_compas", toString ("compass=%s|id=%d|menu=%s", _TargetCompass.c_str(), (int) Targets.size() - 1, _Id.c_str()));
			}
			// Respawn
			pos = NLGUI::CDBManager::getInstance()->getDbProp(COMPASS_DB_PATH ":BIND_POINT");
			px = (sint32) (pos->getValue64() >> 32);
			py = pos->getValue32();
			if (px != 0 || py != 0)
			{
				ct.setType(CCompassTarget::Respawn);
				ct.Name = CI18N::get("uiRespawn");
				Targets.push_back(ct);
				getRootMenu()->addLineAtIndex(lineIndex ++,  ct.Name, "set_compas", toString ("compass=%s|id=%d|menu=%s", _TargetCompass.c_str(), (int) Targets.size() - 1, _Id.c_str()));
			}

			// As of 6/5/2007 : The option to point the selection is always proposed even if no slot is currently targeted
			//if (UserEntity->selection() != CLFECOMMON::INVALID_SLOT && UserEntity->selection() != 0)
			//{
				/*CEntityCL *entity = EntitiesMngr.entity(UserEntity->selection());
				if (entity != NULL)
				{*/
					//string targetName = CI18N::get("uiTargetTwoPoint") + entity->removeTitleAndShardFromName(entity->getEntityName());
					string targetName = CI18N::get("uiTarget");
					ct.setType(CCompassTarget::Selection);
					ct.Name = targetName;
					Targets.push_back(ct);
					getRootMenu()->addLineAtIndex(lineIndex ++, targetName, "set_compas", toString ("compass=%s|id=%d|menu=%s", _TargetCompass.c_str(), (int) Targets.size() - 1, _Id.c_str()));
				/*}
			}*/

			// increment Menu line indexes.
			missionLineIndex+= lineIndex;
			landMarkLineIndex+= lineIndex;
			teamLineIndex+= lineIndex;
			animalLineIndex+= lineIndex;
			dialogLineIndex+= lineIndex;
		}

		// **** Append Mission in a SubMenu
		// Mission landmarks
		if(missionSubMenu)
		{
			// clear this sub menu
			missionSubMenu->reset();

			// and add each entry
			bool	selectable= false;
			for(uint m = 0; m < 2; ++m) // deals with solo & group missions
			{
				std::string baseDbPath = m == 0 ? MISSIONS_DB_PATH : GROUP_MISSIONS_DB_PATH;
				for(k = 0; k < MAX_NUM_MISSIONS; ++k)
				{
					for(uint l = 0; l <MAX_NUM_MISSION_TARGETS; ++l)
					{
						CCDBNodeLeaf *textIDLeaf = NLGUI::CDBManager::getInstance()->getDbProp(baseDbPath + toString(":%d:TARGET%d:TITLE", (int) k, (int) l), false);
						if (textIDLeaf)
						{
							string name;
							if (CStringManagerClient::instance()->getDynString(textIDLeaf->getValue32(), name))
							{
								CCDBNodeLeaf *leafPosX= NLGUI::CDBManager::getInstance()->getDbProp(baseDbPath +  toString(":%d:TARGET%d:X", (int) k, (int) l), false);
								CCDBNodeLeaf *leafPosY = NLGUI::CDBManager::getInstance()->getDbProp(baseDbPath +  toString(":%d:TARGET%d:Y", (int) k, (int) l), false);
								if (leafPosX && leafPosY)
								{
									CCompassTarget ct;
									CSmartPtr<CNamedEntityPositionState> tracker = new CNamedEntityPositionState;
									tracker->build(textIDLeaf, leafPosX, leafPosY);
									ct.setPositionState(tracker);
									ct.Name = name;
									Targets.push_back(ct);
									missionSubMenu->addLine(ct.Name, "set_compas", toString("compass=%s|id=%d|menu=%s", _TargetCompass.c_str(), (int) Targets.size() - 1, _Id.c_str()));
									selectable= true;
								}
							}
						}
					}
				}
			}
			// Not Empty?
			getRootMenu()->setSelectable(missionLineIndex, selectable);
			getRootMenu()->setGrayedLine(missionLineIndex, !selectable);
		}

		// **** Append LandMarks in a SubMenu
		if(landMarkSubMenu)
		{
			uint numLMLines = landMarkSubMenu->getNumLines();
			uint firstLMSubMenu = numLMLines;
			for(k = 0; k < numLMLines; ++k)
			{
				if (landMarkSubMenu->getSubMenu(k))
				{
					firstLMSubMenu = k;
					break;
				}
			}
			// remove lines until first sub menu
			for(k = 0; k < firstLMSubMenu; ++k)
			{
				landMarkSubMenu->removeLine(0);
			}

			// Get the userlm sub menus now (before adding the continent lm)
			std::vector<CGroupSubMenu*>	landMarkSubMenus;
			landMarkSubMenus.resize(CUserLandMark::UserLandMarkTypeCount);

			for(k=0;k<landMarkSubMenus.size();k++)
			{
				landMarkSubMenus[k] = landMarkSubMenu->getSubMenu(k);
				landMarkSubMenus[k]->reset();
			}

			CContinent *currCont = ContinentMngr.cur();
			bool	selectable= false;
			if (currCont)
			{
				uint contLandMarkIndex = 0;
				// Continent landmarks
				for(k = 0; k < currCont->ContLandMarks.size(); ++k)
				if ((currCont->ContLandMarks[k].Type == CContLandMark::Capital) ||
					(currCont->ContLandMarks[k].Type == CContLandMark::Village))
				{
					CCompassTarget ct;
					ct.setType(CCompassTarget::ContinentLandMark);
					ct.Pos = currCont->ContLandMarks[k].Pos;
					ct.Name = CStringManagerClient::getPlaceLocalizedName(currCont->ContLandMarks[k].TitleTextID);
					Targets.push_back(ct);
					landMarkSubMenu->addLineAtIndex(contLandMarkIndex++, ct.Name, "set_compas", toString("compass=%s|id=%d|menu=%s", _TargetCompass.c_str(), (int) Targets.size() - 1, _Id.c_str()));
					selectable= true;
				}
				// separator?
				if (currCont->ContLandMarks.size() != 0 && currCont->UserLandMarks.size() != 0)
				{
					landMarkSubMenu->addSeparatorAtIndex(contLandMarkIndex++);
				}

				// User landmarks
				// Sort the landmarks
				std::vector<CUserLandMark> sortedLandmarks(currCont->UserLandMarks);
				std::sort(sortedLandmarks.begin(), sortedLandmarks.end(), UserLandMarksSortPredicate);

				for(k = 0; k < sortedLandmarks.size(); ++k)
				{
					if (sortedLandmarks[k].Type < CUserLandMark::UserLandMarkTypeCount)
					{
						CCompassTarget ct;
						ct.setType(CCompassTarget::UserLandMark);
						ct.Pos = sortedLandmarks[k].Pos;
						ct.Name = sortedLandmarks[k].Title.toUtf8();
						Targets.push_back(ct);
						landMarkSubMenus[sortedLandmarks[k].Type]->addLine(ct.Name, "set_compas", toString("compass=%s|id=%d|menu=%s", _TargetCompass.c_str(), (int) Targets.size() - 1, _Id.c_str()));
						selectable= true;
					}
				}

				// Not Empty?
				for(k=0;k<landMarkSubMenus.size();k++)
				{
					landMarkSubMenu->setHiddenLine(k + contLandMarkIndex, landMarkSubMenus[k]->getNumLines() <= 0);
				}

			}

			// Not Empty?
			getRootMenu()->setSelectable(landMarkLineIndex, selectable);
			getRootMenu()->setGrayedLine(landMarkLineIndex, !selectable);
		}

		// **** Append Team Members in a SubMenu
		if(teamSubMenu)
		{
			// clear this sub menu
			teamSubMenu->reset();

			bool	selectable= false;
			for (k = 0; k < MaxNumPeopleInTeam; k++)
			{
				CCompassTarget ct;
				if (buildCompassTargetFromTeamMember(ct, k))
				{
					Targets.push_back(ct);
					teamSubMenu->addLine(ct.Name, "set_compas", toString("compass=%s|id=%d|menu=%s", _TargetCompass.c_str(), (int) Targets.size() - 1, _Id.c_str()));
					selectable= true;
				}
			}

			// Not Empty?
			getRootMenu()->setSelectable(teamLineIndex, selectable);
			getRootMenu()->setGrayedLine(teamLineIndex, !selectable);
		}

		// **** Append Animal Members in a SubMenu
		if(animalSubMenu)
		{
			// clear this sub menu
			animalSubMenu->reset();

			bool	selectable= false;
			for (k = 0; k < 1 + MAX_INVENTORY_ANIMAL+1; k++)
			{
				CCompassTarget ct;
				if (buildCompassTargetFromAnimalMember(ct, k))
				{
					Targets.push_back(ct);
					animalSubMenu->addLine(ct.Name, "set_compas", toString("compass=%s|id=%d|menu=%s", _TargetCompass.c_str(), (int) Targets.size() - 1, _Id.c_str()));
					selectable= true;
				}
			}

			// Not Empty?
			getRootMenu()->setSelectable(animalLineIndex, selectable);
			getRootMenu()->setGrayedLine(animalLineIndex, !selectable);
		}

		// **** Append Dialogs Members in a SubMenu
		if(dialogsSubMenu)
		{
			// clear this sub menu
			dialogsSubMenu->reset();
			bool	selectable= false;

			// and add each entry
			const std::vector<CCompassDialogsManager::CCompassDialogsEntry> & entries = CCompassDialogsManager::getInstance().getEntries();
			const uint size = (uint)entries.size();
			for( uint i = 0; i < size; ++i)
			{
				CCompassTarget ct;
				if (CStringManagerClient::instance()->getDynString(entries[i].Text, ct.Name))
				{
					CSmartPtr<CDialogEntityPositionState> tracker = new CDialogEntityPositionState( i );
					ct.setPositionState(tracker);
					Targets.push_back(ct);
					dialogsSubMenu->addLine(ct.Name, "set_compas", toString("compass=%s|id=%d|menu=%s", _TargetCompass.c_str(), (int) Targets.size() - 1, _Id.c_str()));
					selectable= true;
				}
			}
			// Not Empty?
			getRootMenu()->setSelectable(dialogLineIndex, selectable);
			getRootMenu()->setGrayedLine(dialogLineIndex, !selectable);
		}
	}

	CGroupMenu::setActive (state);
}

// ***************************************************************************
// Called from a compass menu
class CHandlerSetCompas : public IActionHandler
{
	void execute (CCtrlBase * /* pCaller */, const std::string &sParams) NL_OVERRIDE
	{
		std::string compassID = getParam(sParams, "compass");
		std::string menuID = getParam(sParams, "menu");
		CInterfaceManager *im = CInterfaceManager::getInstance();
		CGroupCompas *gc = dynamic_cast<CGroupCompas *>(CWidgetManager::getInstance()->getElementFromId(compassID));
		if (!gc) return;
		CGroupCompasMenu *gcm = dynamic_cast<CGroupCompasMenu *>(CWidgetManager::getInstance()->getElementFromId(menuID));
		if (!gcm) return;
		int index;
		std::string id = getParam(sParams, "id");
		if (!fromString(id, index)) return;
		if ((uint) index < (uint) gcm->Targets.size())
		{
			gc->setTarget(gcm->Targets[index]);
			gc->setActive(true);
			gc->blink();
			CWidgetManager::getInstance()->setTopWindow(gc);
		}
	}
};
REGISTER_ACTION_HANDLER( CHandlerSetCompas, "set_compas");


// ***************************************************************************
// Called from a Team member menu
class CHandlerSetTeamCompas : public IActionHandler
{
	void execute (CCtrlBase * /* pCaller */, const std::string &sParams) NL_OVERRIDE
	{
		CInterfaceManager	*pIM= CInterfaceManager::getInstance();

		// get the compass window
		std::string compassID = getParam(sParams, "compass");

		// Get the team member index
		CPeopleList *list;
		uint	peopleIndex;
		if (PeopleInterraction.getPeopleFromCurrentMenu(list, peopleIndex))
		{
			if (list == &PeopleInterraction.TeamList) // check for good list
			{
				// If can CompassTarget this team member
				CCompassTarget	ct;
				if(buildCompassTargetFromTeamMember(ct, peopleIndex))
				{
					CGroupCompas	*gc= dynamic_cast<CGroupCompas*>(CWidgetManager::getInstance()->getElementFromId(compassID));
					if(gc)
					{
						gc->setTarget(ct);
						gc->setActive(true);
						gc->blink();
						CWidgetManager::getInstance()->setTopWindow(gc);
					}
				}
			}
		}
	}
};
REGISTER_ACTION_HANDLER( CHandlerSetTeamCompas, "set_team_compas");

// ***************************************************************************
class CHandlerSetCompassNorth : public IActionHandler
{
	void execute (CCtrlBase * /* pCaller */, const std::string &sParams) NL_OVERRIDE
	{
		std::string compassID = getParam(sParams, "compass");
		CInterfaceManager *im = CInterfaceManager::getInstance();
		CGroupCompas *gc = dynamic_cast<CGroupCompas *>(CWidgetManager::getInstance()->getElementFromId(compassID));
		if (!gc) return;
		gc->setTarget(CCompassTarget());
	}
};
REGISTER_ACTION_HANDLER( CHandlerSetCompassNorth, "set_compass_north");


class CCompassDialogsStringCallback : public IStringWaitCallback
{
	virtual void onDynStringAvailable(uint /* stringId */, const std::string &value) NL_OVERRIDE
	{
		uint size = (uint)CCompassDialogsManager::getInstance()._Entries.size();
		for ( uint i = 0; i < size; i++)
		{
			std::string name;
			if ( CStringManagerClient::instance()->getDynString(CCompassDialogsManager::getInstance()._Entries[i].Text, name) )
			{
				if ( value == name )
				{
					CCompassDialogsManager::getInstance()._Entries[i] = CCompassDialogsManager::getInstance()._Entries.back();
					CCompassDialogsManager::getInstance()._Entries.pop_back();
					break;
				}
			}
		}

	}
};

void CCompassDialogsManager::removeEntry(uint32 text)
{
	CCompassDialogsStringCallback * callback = new CCompassDialogsStringCallback;
	CStringManagerClient::instance()->waitDynString( text,callback );
}
