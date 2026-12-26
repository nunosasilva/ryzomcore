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
#include "nel/gui/group_box.h"

#include "nel/gui/ctrl_scroll.h"
#include "nel/gui/view_renderer.h"
#include "nel/gui/widget_manager.h"
#include "nel/misc/xml_auto_ptr.h"

#ifdef DEBUG_NEW
#define new DEBUG_NEW
#endif

using namespace NLMISC;

NLMISC_REGISTER_OBJECT(CViewBase, CGroupVBox, std::string, "vbox");
NLMISC_REGISTER_OBJECT(CViewBase, CGroupHBox, std::string, "hbox");
NLMISC_REGISTER_OBJECT(CViewBase, CGroupGrid, std::string, "grid");

namespace NLGUI
{

	void force_link_group_box_cpp() {}

	static const char *const KindNames[] = { "vbox", "hbox", "grid" };

	static const char *const BoxAttributes[] = { "w", "h", "space", "margin", "columns", "expand", "align", "valign", "scroll",
		"separator", "skip_empty", "frame", "frame_color", "bgcolor" };

	static const sint32 LeastTrackSize = 16;

	// ***************************************************************************
	CGroupBox::CGroupBox(const TCtorParam &param, CBoxLayout::TKind kind)
		: CInterfaceGroup(param), _Layout(kind), _Bar(nullptr), _Scrolled(0), _Problem(nullptr)
	{
		_SeparatorTextures[0] = _SeparatorTextures[1] = -1;
	}

	// ***************************************************************************
	// Attributes
	// ***************************************************************************

	// ***************************************************************************
	bool CGroupBox::parse(xmlNodePtr cur, CInterfaceGroup *parentGroup)
	{
		if (!CInterfaceGroup::parse(cur, parentGroup))
			return false;

		// a box never takes the size of its parent as its own, nor the one of its children: see layOut
		_ResizeFromChildW = _ResizeFromChildH = false;
		if (!(_SizeRef & 1))
			_W = 0;
		if (!(_SizeRef & 2))
			_H = 0;
		if (!CXMLAutoPtr((const char *)xmlGetProp(cur, (const xmlChar *)"posref")))
			_PosRef = _ParentPosRef = Hotspot_TL;

		for (size_t i = 0; i < sizeof(BoxAttributes) / sizeof(BoxAttributes[0]); ++i)
		{
			// the parameters of a template can be empty
			CXMLAutoPtr value((const char *)xmlGetProp(cur, (const xmlChar *)BoxAttributes[i]));
			if (value && *value)
				setProperty(BoxAttributes[i], value.str());
		}
		return true;
	}

	// ***************************************************************************
	static bool readAlign(const std::string &value, const char *start, const char *middle, const char *end, CBoxLayout::TAlign &align)
	{
		const char *const names[] = { start, middle, end };
		for (uint i = 0; i < 3; ++i)
		{
			if (value == names[i])
			{
				align = (CBoxLayout::TAlign)i;
				return true;
			}
		}
		return false;
	}

	// ***************************************************************************
	bool CGroupBox::setBoxProperty(const std::string &name, const std::string &value)
	{
		if (name == "w")
			return _Layout.GivenW.read(value.c_str());
		if (name == "h")
			return _Layout.GivenH.read(value.c_str());
		if (name == "space")
			return fromString(value, _Layout.Space);
		if (name == "margin")
			return fromString(value, _Layout.Margin);
		if (name == "columns")
			return fromString(value, _Layout.Columns);
		if (name == "align")
			return readAlign(value, "left", "center", "right", _Layout.Align);
		if (name == "valign")
			return readAlign(value, "top", "middle", "bottom", _Layout.VAlign);
		if (name == "skip_empty")
			return fromString(value, _Layout.SkipEmpty);
		if (name == "expand")
		{
			if (_Layout.Kind == CBoxLayout::Grid)
				return fromString(value, _Layout.ExpandColumn);
			_Expand = value;
		}
		else if (name == "scroll")
		{
			if (!fromString(value, _Layout.Scroll))
				return false;
			if (_Layout.Scroll && !_Bar)
				createBar();
		}
		else if (name == "separator")
		{
			CViewRenderer &rVR = *CViewRenderer::getInstance();
			_SeparatorTextures[0] = rVR.getTextureIdFromName("w_line_hor.tga");
			_SeparatorTextures[1] = rVR.getTextureIdFromName("w_line_ver.tga");
			return fromString(value, _Layout.Separator);
		}
		else if (name == "frame")
		{
			if (!_Frame.setName(value))
				return false;
			_Layout.BorderX = _Frame.getBorderX();
			_Layout.BorderY = _Frame.getBorderY();
		}
		else if (name == "frame_color")
			_FrameColor.readRGBA(value.c_str(), _Id + ":frame_color");
		else if (name == "bgcolor")
			_Background.readRGBA(value.c_str(), _Id + ":bgcolor");
		return true;
	}

	// ***************************************************************************
	void CGroupBox::setProperty(const std::string &name, const std::string &value)
	{
		const char *const *end = BoxAttributes + sizeof(BoxAttributes) / sizeof(BoxAttributes[0]);
		// the content of a window has its size by "sizeref", w and h are then those of any group
		const bool bySizeRef = (name == "w" && (_SizeRef & 1)) || (name == "h" && (_SizeRef & 2));
		if (bySizeRef || std::find(BoxAttributes, end, name) == end)
		{
			CInterfaceGroup::setProperty(name, value);
			return;
		}

		if (!setBoxProperty(name, value))
		{
			nlwarning("<CGroupBox::setProperty> %s: wrong value %s=\"%s\"", _Id.c_str(), name.c_str(), value.c_str());
			return;
		}
		_Attributes[name] = value;
		_Layout.Painted = _Layout.BorderX > 0 || _Layout.BorderY > 0 || _Background.hasValue();
		invalidateCoords();
	}

	// ***************************************************************************
	std::string CGroupBox::getProperty(const std::string &name) const
	{
		const std::map<std::string, std::string>::const_iterator found = _Attributes.find(name);
		return found == _Attributes.end() ? CInterfaceGroup::getProperty(name) : found->second;
	}

	// ***************************************************************************
	xmlNodePtr CGroupBox::serialize(xmlNodePtr parentNode, const char *type) const
	{
		xmlNodePtr node = CInterfaceGroup::serialize(parentNode, type);
		if (!node)
			return nullptr;

		xmlSetProp(node, BAD_CAST "type", BAD_CAST KindNames[_Layout.Kind]);
		for (std::map<std::string, std::string>::const_iterator it = _Attributes.begin(); it != _Attributes.end(); ++it)
			xmlSetProp(node, BAD_CAST it->first.c_str(), BAD_CAST it->second.c_str());
		return node;
	}

	// ***************************************************************************
	static CBoxLength readLength(const CInterfaceElement &child, xmlNodePtr cur, const char *name)
	{
		CBoxLength length;
		CXMLAutoPtr value((const char *)xmlGetProp(cur, (const xmlChar *)name));
		if (value && *value && !length.read(value))
			nlwarning("<CGroupBox::onChildParsed> %s: wrong value %s=\"%s\"", child.getId().c_str(), name, value.str().c_str());
		// the templates write 0 for nothing
		return length.Value > 0 ? length : CBoxLength();
	}

	// ***************************************************************************
	void CGroupBox::onChildParsed(CInterfaceElement *child, xmlNodePtr cur)
	{
		// what places an element in an ordinary group, with the neutral values that the templates write
		static const char *const ignored[][2] = { { "x", "0" }, { "y", "0" }, { "posref", "TL TL" }, { "posparent", "parent" },
			{ "sizeref", "" }, { "sizeparent", "parent" } };
		for (size_t i = 0; i < sizeof(ignored) / sizeof(ignored[0]); ++i)
		{
			CXMLAutoPtr value((const char *)xmlGetProp(cur, (const xmlChar *)ignored[i][0]));
			if (value && value.str() != ignored[i][1])
				nlwarning("<CGroupBox::onChildParsed> %s: %s=\"%s\" has no effect in a box", child->getId().c_str(), ignored[i][0], value.str().c_str());
		}

		CViewBase *element = dynamic_cast<CViewBase *>(child);
		if (!element || dynamic_cast<CGroupBox *>(child))
			return;
		const CBoxLength w = readLength(*child, cur, "w"), h = readLength(*child, cur, "h");
		// else it is the size of the parent
		if (!w.isWritten())
			element->setW(0);
		if (!h.isWritten())
			element->setH(0);
		_Widgets[element] = CBoxWidget::create(element, w, h);
	}

	// ***************************************************************************
	// Places
	// ***************************************************************************

	// ***************************************************************************
	void CGroupBox::updateCoords()
	{
		// a box in a box has got its place from its parent
		if (_Active && _Parent && !dynamic_cast<CGroupBox *>(_Parent))
			layOut();
		CInterfaceGroup::updateCoords();
	}

	// ***************************************************************************
	void CGroupBox::layOut()
	{
		// the widths that are tried invalidate the coordinates, but they are all up to date at the end
		CInterfaceGroup *window = getRootWindow();
		const uint8 invalidCoords = window->getInvalidCoords();

		collectItems();

		// a window gives the size of its content by "sizeref"
		const bool refW = (_SizeRef & 1) != 0, refH = (_SizeRef & 2) != 0;
		CInterfaceElement::updateCoords();
		sint32 w = _WReal, h = _HReal;
		if (!refW)
		{
			w = _Parent->getInnerWidth();
			if (_Parent->getResizeFromChildW())
			{
				sint32 least;
				_Layout.getWidths(BoxUnknown, least, w);
				if (w == BoxUnknown)
					w = least;
			}
		}
		if (!refH)
		{
			const bool parentFollows = _Parent->getResizeFromChildH() || _Parent->isGroupList() || _Parent->isGroupContainer();
			h = parentFollows ? BoxUnknown : std::min(_Parent->getHReal(), _Parent->getMaxHReal());
		}
		_Layout.setSize(CBoxRoom(std::max(0, (int)w), w, h, h, refH ? h : BoxUnknown));
		if (!refW)
			_W = _Layout.W;
		if (!refH)
			_H = _Layout.H;
		applyPlaces();

		window->resetInvalidCoords();
		if (invalidCoords)
			window->invalidateCoords(invalidCoords);
	}

	// ***************************************************************************
	void CGroupBox::collectItems()
	{
		// forget the deleted children
		for (TWidgets::iterator it = _Widgets.begin(); it != _Widgets.end();)
		{
			if (it->second->getElement())
				++it;
			else
				_Widgets.erase(it++);
		}

		_Layout.Items.clear();
		_Layout.Expand = nullptr;
		for (size_t i = 0; i < _EltOrder.size(); ++i)
		{
			CViewBase *child = _EltOrder[i];
			if (child == _Bar)
				continue;
			CBoxItem *item = nullptr;
			if (CGroupBox *box = child->getActive() ? dynamic_cast<CGroupBox *>(child) : nullptr)
			{
				box->collectItems();
				item = &box->_Layout;
			}
			else if (child->getActive())
			{
				CSmartPtr<CBoxWidget> &widget = _Widgets[child];
				if (!widget)
				{
					// it was not in the XML of the box: added by a script, with a size in pixels
					CBoxLength w, h;
					w.Value = child->getW() > 0 ? child->getW() : BoxUnknown;
					h.Value = child->getH() > 0 ? child->getH() : BoxUnknown;
					widget = CBoxWidget::create(child, w, h);
				}
				item = widget;
			}
			_Layout.Items.push_back(item);
			if (item && !_Expand.empty() && child->getShortId() == _Expand)
				_Layout.Expand = item;
		}
	}

	// ***************************************************************************
	void CGroupBox::applyPlaces()
	{
		updateBar();
		bool expandExists = _Layout.Kind == CBoxLayout::Grid ? _Layout.ExpandColumn >= 0 && _Layout.ExpandColumn <= _Layout.Columns : _Expand.empty();
		size_t rank = 0;
		for (size_t i = 0; i < _EltOrder.size(); ++i)
		{
			CViewBase *child = _EltOrder[i];
			if (child == _Bar)
				continue;
			if (!expandExists && child->getShortId() == _Expand)
				expandExists = true;
			CBoxItem *item = _Layout.Items[rank++];
			if (!item)
				continue;

			// what has no place (a line of a grid with "skip_empty"...) is put out of sight
			const bool seen = item->W > 0 && item->H > 0;
			CBoxWidget::move(*child, item->X, seen ? item->Y - _Scrolled : 1 << 14);
			if (CGroupBox *box = dynamic_cast<CGroupBox *>(child))
			{
				box->_W = item->W;
				box->_H = item->H;
				box->applyPlaces();
			}
			else
				static_cast<CBoxWidget *>(item)->applySize();
		}
		report(expandExists || rank == 0 ? _Layout.Problem : "\"expand\" needs the id of a child, or the number of a column of the grid");
	}

	// ***************************************************************************
	void CGroupBox::report(const char *problem)
	{
		if (problem && problem != _Problem)
			nlwarning("<CGroupBox::report> %s: %s", _Id.c_str(), problem);
		_Problem = problem;
	}

	// ***************************************************************************
	// Scroll bar
	// ***************************************************************************

	// ***************************************************************************
	void CGroupBox::createBar()
	{
		_Bar = new CCtrlScroll(TCtorParam());
		_Bar->setId(_Id + ":scroll_bar");
		_Bar->setParent(this);
		_Bar->setSerializable(false);
		_Bar->setTextureTopOrRight("skin_scroll_t.tga");
		_Bar->setTextureMiddle("skin_scroll_m.tga");
		_Bar->setTextureBottomOrLeft("skin_scroll_b.tga");
		_Bar->setAlign(0); // the value 0 is at the top
		_Bar->setInverted(true);
		_Bar->setW(CBoxLayout::BarWidth);
		addCtrl(_Bar);
	}

	// ***************************************************************************
	void CGroupBox::updateBar()
	{
		const sint32 hidden = _Layout.HasBar ? _Layout.ContentH - _Layout.InsideH : 0;
		_Scrolled = 0;
		if (!_Bar)
			return;

		_Scrolled = _Bar->getValue();
		clamp(_Scrolled, 0, hidden);
		if (_Bar->getValue() != _Scrolled)
			_Bar->setValue(_Scrolled);
		if (_Bar->getActive() != _Layout.HasBar)
			_Bar->setActive(_Layout.HasBar);
		if (!_Layout.HasBar)
			return;

		CBoxWidget::move(*_Bar, _Layout.InsideX - CBoxLayout::BarGap - CBoxLayout::BarWidth, _Layout.InsideY);
		_Bar->setH(_Layout.InsideH);
		_Bar->setMinMax(0, hidden);
		_Bar->setProperty("tracksize", toString(std::max(LeastTrackSize, _Layout.InsideH * _Layout.InsideH / _Layout.ContentH)));
	}

	// ***************************************************************************
	void CGroupBox::checkCoords()
	{
		if (_Bar && _Bar->getValue() != _Scrolled)
			invalidateCoords();
		CInterfaceGroup::checkCoords();
	}

	// ***************************************************************************
	bool CGroupBox::handleEvent(const NLGUI::CEventDescriptor &event)
	{
		if (_Layout.HasBar && event.getType() == NLGUI::CEventDescriptor::mouse)
		{
			const NLGUI::CEventDescriptorMouse &mouse = (const NLGUI::CEventDescriptorMouse &)event;
			if (mouse.getEventTypeExtended() == NLGUI::CEventDescriptorMouse::mousewheel && isIn(mouse.getX(), mouse.getY()))
			{
				// the children first, except the bar, which has no target to move
				if (_Bar->isIn(mouse.getX(), mouse.getY()) || !CInterfaceGroup::handleEvent(event))
				{
					sint32 value = _Bar->getValue() - mouse.getWheel() * std::min(100, (int)_Layout.InsideH / 2);
					clamp(value, 0, _Bar->getMax());
					_Bar->setValue(value);
				}
				return true;
			}
		}
		return CInterfaceGroup::handleEvent(event);
	}

	// ***************************************************************************
	// Drawing
	// ***************************************************************************

	// ***************************************************************************
	void CGroupBox::computeCurrentClipContribution(sint32 prevX, sint32 prevY, sint32 prevW, sint32 prevH,
		sint32 &newX, sint32 &newY, sint32 &newW, sint32 &newH) const
	{
		CInterfaceGroup::computeCurrentClipContribution(prevX, prevY, prevW, prevH, newX, newY, newW, newH);

		// the bar is on the left of the inside
		const sint32 bar = _Layout.HasBar ? CBoxLayout::BarWidth + CBoxLayout::BarGap : 0;
		const sint32 left = _XReal + _Layout.InsideX - bar, right = left + bar + _Layout.InsideW;
		const sint32 top = _YReal + _HReal - _Layout.InsideY, bottom = top - _Layout.InsideH;
		const sint32 newRight = std::min(newX + newW, right), newTop = std::min(newY + newH, top);
		newX = std::max(newX, left);
		newY = std::max(newY, bottom);
		newW = newRight - newX;
		newH = newTop - newY;
	}

	// ***************************************************************************
	/// The windows have a transparency of their own
	static CRGBA fade(CRGBA color)
	{
		color.A = (uint8)((color.A * (CWidgetManager::getInstance()->getGlobalColorForContent().A + 1)) >> 8);
		return color;
	}

	// ***************************************************************************
	void CGroupBox::draw()
	{
		CViewRenderer &rVR = *CViewRenderer::getInstance();
		const CRGBA color = _FrameColor.hasValue() ? fade(_FrameColor.getRGBA()) : CWidgetManager::getInstance()->getGlobalColorForContent();
		if (_Background.hasValue())
			rVR.drawRotFlipBitmap(_RenderLayer, _XReal, _YReal, _WReal, _HReal, 0, false, rVR.getBlankTextureId(), fade(_Background.getRGBA()));
		_Frame.draw(_RenderLayer, _XReal, _YReal, _WReal, _HReal, color, !_Background.hasValue());

		if (!_Layout.Separators.empty())
		{
			sint32 oldClipX, oldClipY, oldClipW, oldClipH;
			makeNewClip(oldClipX, oldClipY, oldClipW, oldClipH);
			for (size_t i = 0; i < _Layout.Separators.size(); ++i)
			{
				const CBoxLayout::CLine &line = _Layout.Separators[i];
				const sint32 w = line.Vertical ? CBoxLayout::SeparatorSize : line.Length;
				const sint32 h = line.Vertical ? line.Length : CBoxLayout::SeparatorSize;
				rVR.drawRotFlipBitmap(_RenderLayer, _XReal + line.X, _YReal + _HReal - (line.Y - _Scrolled) - h, w, h, 0, false,
					_SeparatorTextures[line.Vertical], color);
			}
			restoreClip(oldClipX, oldClipY, oldClipW, oldClipH);
		}

		CInterfaceGroup::draw();
	}

}
