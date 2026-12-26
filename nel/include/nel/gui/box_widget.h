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

#ifndef NL_BOX_WIDGET_H
#define NL_BOX_WIDGET_H

#include "nel/gui/box_layout.h"
#include "nel/gui/interface_element.h"
#include "nel/misc/smart_ptr.h"

namespace NLGUI
{
	class CInterfaceGroup;
	class CViewBase;
	class CViewText;

	/// Child of a box: what the layout needs to know about it. This class serves the pictures, the buttons and all that has
	/// its own size.
	class CBoxWidget : public CBoxItem, public NLMISC::CRefCount
	{
	public:
		/// The one that suits the element, with the size written in the XML
		static CBoxWidget *create(CViewBase *element, const CBoxLength &w, const CBoxLength &h);

		/// The place in the parent, from its top left corner, replaces what the XML says
		static void move(CInterfaceElement &element, sint32 x, sint32 y);

		/// NULL once it is deleted
		CInterfaceElement *getElement() const { return _Element; }

		void getWidths(sint32 whole, sint32 &least, sint32 &own) NL_OVERRIDE;
		void setSize(const CBoxRoom &room) NL_OVERRIDE;

		/// Give its size to the element, once the layout is done
		virtual void applySize();

	protected:
		CBoxWidget(CViewBase *element, const CBoxLength &w, const CBoxLength &h);

		/// The size that the element would take, cut to the room
		void cut(sint32 w, sint32 h, const CBoxRoom &room);

		NLMISC::CRefPtr<CInterfaceElement>	_Element;
		const CBoxLength					_GivenW, _GivenH;

	private:
		void updateOwnSize(sint32 wholeW, sint32 wholeH);

		bool	_Scaled;	// a picture drawn at the size it is given
	};

	/// Its own size, or cut in lines, or clamped
	class CBoxText : public CBoxWidget
	{
	public:
		CBoxText(CViewBase *element, const CBoxLength &w, const CBoxLength &h);

		void getWidths(sint32 whole, sint32 &least, sint32 &own) NL_OVERRIDE;
		void setSize(const CBoxRoom &room) NL_OVERRIDE;
		void applySize() NL_OVERRIDE {}

	private:
		/// From now on the box gives its width to the text, which must have read its attributes
		CViewText *takeText();

		bool	_Taken;
		bool	_Clamped;	// auto_clamp
		sint32	_MaxW;		// line_maxw
	};

	/// A group that is not a box, an edit box, an HTML block: the width of its slot, and the height of its content
	class CBoxGroup : public CBoxWidget
	{
	public:
		CBoxGroup(CViewBase *element, const CBoxLength &w, const CBoxLength &h);

		void getWidths(sint32 whole, sint32 &least, sint32 &own) NL_OVERRIDE;
		void setSize(const CBoxRoom &room) NL_OVERRIDE;
		void applySize() NL_OVERRIDE;

	private:
		CInterfaceGroup *getGroup() const;
		sint32 getContentHeight(sint32 w);

		sint32	_ContentW;	// width for which the content has been cut in lines
	};
}

#endif // NL_BOX_WIDGET_H
