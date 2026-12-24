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

#ifndef NL_GROUP_BOX_H
#define NL_GROUP_BOX_H

#include <map>
#include <string>

#include "nel/gui/box_frame.h"
#include "nel/gui/box_layout.h"
#include "nel/gui/box_widget.h"
#include "nel/gui/interface_group.h"
#include "nel/gui/interface_property.h"

namespace NLGUI
{
	class CCtrlScroll;

	/** Groups that place their children: one below the other ("vbox"), side by side ("hbox"), or in columns ("grid"). No
	  * position is ever written. The layout is in CBoxLayout, what it knows about the children in CBoxWidget.
	  *
	  * Attributes: w h (pixels, or percents of the parent) space margin expand align valign scroll separator frame
	  * frame_color bgcolor, and for a grid columns skip_empty.
	  */
	class CGroupBox : public CInterfaceGroup
	{
	public:
		bool parse(xmlNodePtr cur, CInterfaceGroup *parentGroup) NL_OVERRIDE;
		std::string getProperty(const std::string &name) const NL_OVERRIDE;
		void setProperty(const std::string &name, const std::string &value) NL_OVERRIDE;
		xmlNodePtr serialize(xmlNodePtr parentNode, const char *type) const NL_OVERRIDE;

		void onChildParsed(CInterfaceElement *child, xmlNodePtr cur) NL_OVERRIDE;
		void checkCoords() NL_OVERRIDE;
		void updateCoords() NL_OVERRIDE;
		void draw() NL_OVERRIDE;
		bool handleEvent(const NLGUI::CEventDescriptor &event) NL_OVERRIDE;

	protected:
		CGroupBox(const TCtorParam &param, CBoxLayout::TKind kind);

		/// The children are cut by the inside of the box
		void computeCurrentClipContribution(sint32 prevX, sint32 prevY, sint32 prevW, sint32 prevH,
			sint32 &newX, sint32 &newY, sint32 &newW, sint32 &newH) const NL_OVERRIDE;

	private:
		bool setBoxProperty(const std::string &name, const std::string &value);
		void createBar();

		/// Done by the outer box, for all the boxes in it
		void layOut();
		void collectItems();
		void applyPlaces();
		void updateBar();
		void report(const char *problem);

		CBoxLayout							_Layout;
		std::string							_Expand;		// id of a child
		std::map<std::string, std::string>	_Attributes;	// as they are written

		typedef std::map<CViewBase *, NLMISC::CSmartPtr<CBoxWidget> > TWidgets;
		TWidgets							_Widgets;		// the children that are not boxes

		CBoxFrame							_Frame;
		CInterfaceProperty					_FrameColor, _Background;
		sint32								_SeparatorTextures[2];	// horizontal, vertical

		CCtrlScroll							*_Bar;			// NULL without "scroll"
		sint32								_Scrolled;		// pixels of the content hidden above
		const char							*_Problem;		// the last one written in the log
	};

	class CGroupVBox : public CGroupBox
	{
	public:
		DECLARE_UI_CLASS(CGroupVBox)
		CGroupVBox(const TCtorParam &param) : CGroupBox(param, CBoxLayout::VBox) {}
	};

	class CGroupHBox : public CGroupBox
	{
	public:
		DECLARE_UI_CLASS(CGroupHBox)
		CGroupHBox(const TCtorParam &param) : CGroupBox(param, CBoxLayout::HBox) {}
	};

	class CGroupGrid : public CGroupBox
	{
	public:
		DECLARE_UI_CLASS(CGroupGrid)
		CGroupGrid(const TCtorParam &param) : CGroupBox(param, CBoxLayout::Grid) {}
	};
}

#endif // NL_GROUP_BOX_H
