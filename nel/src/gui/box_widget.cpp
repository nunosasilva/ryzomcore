// NeL - MMORPG Framework <http://dev.ryzom.com/projects/nel/>
// Copyright (C) 2026  Winch Gate Property Limited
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
#include "nel/gui/box_widget.h"

#include "nel/gui/ctrl_button.h"
#include "nel/gui/group_editbox.h"
#include "nel/gui/view_bitmap.h"
#include "nel/gui/view_text.h"

#ifdef DEBUG_NEW
#define new DEBUG_NEW
#endif

namespace NLGUI
{

	static const sint32 EditBoxLeastW = 48;

	// ***************************************************************************
	// CBoxWidget
	// ***************************************************************************

	// ***************************************************************************
	CBoxWidget *CBoxWidget::create(CViewBase *element, const CBoxLength &w, const CBoxLength &h)
	{
		if (element->isGroup())
			return new CBoxGroup(element, w, h);
		if (dynamic_cast<CViewText *>(element))
			return new CBoxText(element, w, h);
		return new CBoxWidget(element, w, h);
	}

	// ***************************************************************************
	CBoxWidget::CBoxWidget(CViewBase *element, const CBoxLength &w, const CBoxLength &h)
		: _Element(element), _GivenW(w), _GivenH(h), _Scaled(false)
	{
		move(*element, 0, 0);
	}

	// ***************************************************************************
	void CBoxWidget::move(CInterfaceElement &element, sint32 x, sint32 y)
	{
		element.setParentPos(nullptr);
		element.setParentSize(nullptr);
		element.setParentPosRef(Hotspot_TL);
		element.setPosRef(Hotspot_TL);
		element.setSizeRef(0);
		element.setX(x);
		element.setY(-y);
	}

	// ***************************************************************************
	void CBoxWidget::cut(sint32 w, sint32 h, const CBoxRoom &room)
	{
		if (room.Fill != BoxUnknown)
			h = room.Fill;
		W = std::max(0, (int)std::min(w, room.W));
		H = std::max(0, (int)(room.Left == BoxUnknown ? h : std::min(h, room.Left)));
	}

	// ***************************************************************************
	template<class T>
	static bool fitTexture(CInterfaceElement *element)
	{
		T *picture = dynamic_cast<T *>(element);
		if (!picture || !picture->getScale())
			return false;
		picture->fitTexture();
		return true;
	}

	// ***************************************************************************
	void CBoxWidget::updateOwnSize(sint32 wholeW, sint32 wholeH)
	{
		_Scaled = fitTexture<CViewBitmap>(_Element) || fitTexture<CCtrlButton>(_Element);
		const sint32 w = _GivenW.resolve(wholeW), h = _GivenH.resolve(wholeH);
		if (w != BoxUnknown)
			_Element->setW(w);
		if (h != BoxUnknown)
			_Element->setH(h);
		// a picture that is not scaled and a button with a text find their size there. The button measures its text after itself.
		_Element->updateCoords();
		_Element->updateCoords();
	}

	// ***************************************************************************
	void CBoxWidget::getWidths(sint32 whole, sint32 &least, sint32 &own)
	{
		updateOwnSize(whole, BoxUnknown);
		least = own = _Element->getW();
	}

	// ***************************************************************************
	void CBoxWidget::setSize(const CBoxRoom &room)
	{
		updateOwnSize(room.WholeW, room.WholeH);
		cut(_Element->getW(), _Element->getH(), room);
	}

	// ***************************************************************************
	void CBoxWidget::applySize()
	{
		if (_Scaled)
		{
			_Element->setW(W);
			_Element->setH(H);
		}
	}

	// ***************************************************************************
	// CBoxText
	// ***************************************************************************

	// ***************************************************************************
	CBoxText::CBoxText(CViewBase *element, const CBoxLength &w, const CBoxLength &h)
		: CBoxWidget(element, w, h), _Taken(false), _Clamped(false), _MaxW(0)
	{
	}

	// ***************************************************************************
	CViewText *CBoxText::takeText()
	{
		CViewText *text = static_cast<CViewText *>(getElement());
		if (!_Taken)
		{
			_Taken = true;
			_MaxW = text->getLineMaxW() > 0 ? text->getLineMaxW() : std::numeric_limits<sint32>::max();
			NLMISC::fromString(text->getProperty("auto_clamp"), _Clamped);
			// no more limit found in the parents
			text->setProperty("auto_clamp", "false");
			text->setMultiLineMaxWOnly(true);
			if (!_Clamped && !text->getMultiLine())
				text->setOverflowText("");
		}
		return text;
	}

	// ***************************************************************************
	void CBoxText::getWidths(sint32 /* whole */, sint32 &least, sint32 &own)
	{
		const CViewText *text = takeText();
		const bool multiLine = text->getMultiLine();
		own = std::min(_MaxW, multiLine ? text->getMaxUsedW() : text->getStringWidth(text->getText()));
		if (multiLine)
			least = std::min(own, std::max((sint32)text->getFontHeight(), text->getMinUsedW()));
		else
			least = _Clamped ? std::min(own, text->getStringWidth("...")) : own;
	}

	// ***************************************************************************
	void CBoxText::setSize(const CBoxRoom &room)
	{
		sint32 least, own;
		getWidths(room.WholeW, least, own);
		CViewText *text = takeText();
		const sint32 limit = own <= room.W ? _MaxW : std::max(1, (int)room.W);
		if (text->getLineMaxW() != limit)
		{
			// updated here rather than invalidated: the layout may try several widths each time
			text->setLineMaxW(limit, false);
			text->updateTextContext();
		}
		text->updateCoords();
		cut(text->getW(), text->getH(), room);
	}

	// ***************************************************************************
	// CBoxGroup
	// ***************************************************************************

	// ***************************************************************************
	CBoxGroup::CBoxGroup(CViewBase *element, const CBoxLength &w, const CBoxLength &h)
		: CBoxWidget(element, w, h), _ContentW(BoxUnknown)
	{
	}

	// ***************************************************************************
	CInterfaceGroup *CBoxGroup::getGroup() const
	{
		return static_cast<CInterfaceGroup *>(getElement());
	}

	// ***************************************************************************
	void CBoxGroup::getWidths(sint32 whole, sint32 &least, sint32 &own)
	{
		least = own = _GivenW.resolve(whole);
		if (own != BoxUnknown)
			return;
		// alone, or in its template (widgets.xml)
		const CInterfaceGroup *group = getGroup();
		const bool editBox = dynamic_cast<const CGroupEditBox *>(group) || dynamic_cast<const CGroupEditBox *>(group->getGroup("eb"));
		least = editBox ? EditBoxLeastW : 0;
	}

	// ***************************************************************************
	void CBoxGroup::setSize(const CBoxRoom &room)
	{
		sint32 w = _GivenW.resolve(room.WholeW);
		w = w == BoxUnknown ? room.W : std::min(w, room.W);
		sint32 h = room.Fill != BoxUnknown ? room.Fill : _GivenH.resolve(room.WholeH);
		if (h == BoxUnknown)
			h = getContentHeight(w);
		cut(w, h, room);
	}

	// ***************************************************************************
	/// The texts and the HTML are cut in lines again
	class CContentInvalidator : public CInterfaceElementVisitor
	{
	public:
		void visit(CInterfaceElement *element) NL_OVERRIDE { element->onInvalidateContent(); }
	};

	// ***************************************************************************
	sint32 CBoxGroup::getContentHeight(sint32 w)
	{
		CInterfaceGroup *group = getGroup();
		group->setW(w);
		group->setResizeFromChildW(false);
		group->setResizeFromChildH(true);
		group->updateCoords();
		if (_ContentW != w)
		{
			// the width of a line depends on the places, which are now known
			_ContentW = w;
			CContentInvalidator invalidator;
			group->visit(&invalidator);
			group->updateCoords();
		}
		group->updateCoords();
		return group->getH();
	}

	// ***************************************************************************
	void CBoxGroup::applySize()
	{
		CInterfaceGroup *group = getGroup();
		group->setResizeFromChildW(false);
		group->setResizeFromChildH(false);
		group->setW(W);
		group->setH(H);
	}

}
