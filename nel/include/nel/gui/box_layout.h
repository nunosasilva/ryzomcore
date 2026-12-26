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

#ifndef NL_BOX_LAYOUT_H
#define NL_BOX_LAYOUT_H

#include <vector>

#include "nel/misc/types_nl.h"

namespace NLGUI
{
	// Places of the elements in the boxes of the interface: the groups "vbox", "hbox" and "grid". No dependency on the
	// widgets nor on the renderer. pynel/interface/boxes.py gives the same places for the same window: a rule changed in
	// one is changed in the other. All sizes are in pixels, from the top left corner.

	/// A size that nobody knows: nothing is written, a parent as high as its content...
	const sint32 BoxUnknown = -1;

	/// Size written in the XML: pixels, or percents of the inside of the parent box
	struct CBoxLength
	{
		CBoxLength() : Value(BoxUnknown), Percent(false) {}

		/// False when the text is neither pixels nor percents: nothing is changed
		bool read(const char *text);

		/// Pixels. BoxUnknown when nothing is written, or for the percents of an unknown size.
		sint32 resolve(sint32 whole) const;

		bool isWritten() const { return Value >= 0; }

		double	Value;
		bool	Percent;
	};

	/// What a box gives to one of its children
	struct CBoxRoom
	{
		CBoxRoom(sint32 w, sint32 wholeW, sint32 wholeH, sint32 left, sint32 fill)
			: W(w), WholeW(wholeW), WholeH(wholeH), Left(left), Fill(fill) {}

		sint32	W;		// width of the slot
		sint32	WholeW;	// inside of the box: what the percents are taken from
		sint32	WholeH;	// can be unknown, as the next ones
		sint32	Left;	// height still free. Unknown: no limit, the box scrolls
		sint32	Fill;	// height to take, for the child "expand"
	};

	/// What has a place in a box
	class CBoxItem
	{
	public:
		CBoxItem() : X(0), Y(0), W(0), H(0) {}
		virtual ~CBoxItem() {}

		/// False for a box that has nothing to show
		virtual bool takesPlace() const { return true; }

		/// Least width, and own width: BoxUnknown for an item that takes the width it is given.
		/// "whole" is the inside of the box, it can be unknown.
		virtual void getWidths(sint32 whole, sint32 &least, sint32 &own) = 0;

		/// Set W and H
		virtual void setSize(const CBoxRoom &room) = 0;

		/// Place in the box, from its top left corner
		sint32	X, Y, W, H;
	};

	class CBoxLayout : public CBoxItem
	{
	public:
		enum TKind { VBox, HBox, Grid };

		/// Where the content is put, in halves of the free space: left center right, top middle bottom
		enum TAlign { Start = 0, Middle, End };

		struct CLine
		{
			sint32	X, Y, Length;
			bool	Vertical;
		};

		// the bar is on the left of the content
		static const sint32 BarWidth = 8;
		static const sint32 BarGap = 4;
		static const sint32 SeparatorSize = 2;

		explicit CBoxLayout(TKind kind);

		bool takesPlace() const NL_OVERRIDE;
		void getWidths(sint32 whole, sint32 &least, sint32 &own) NL_OVERRIDE;
		void setSize(const CBoxRoom &room) NL_OVERRIDE;

		// Attributes of the XML
		const TKind	Kind;
		CBoxLength	GivenW, GivenH;
		sint32		Space;
		sint32		Margin;
		sint32		BorderX, BorderY;	// pixels of the frame: on the left and on the right, at the top and at the bottom
		sint32		Columns;
		sint32		ExpandColumn;	// grid: number of the column, from 1. 0: none.
		TAlign		Align, VAlign;
		bool		Scroll;
		bool		Separator;
		bool		SkipEmpty;
		bool		Painted;		// it has a frame or a background: without "skip_empty" it takes some place even without any child

		/// Children in their order, NULL for a hidden one
		std::vector<CBoxItem *>	Items;
		CBoxItem				*Expand;	// vbox, hbox: the one that takes what is left

		// Set by setSize: the place of the children, from the corner of the box
		sint32				InsideX, InsideY, InsideW, InsideH;
		sint32				ContentH;		// higher than InsideH when the box has its bar
		bool				HasBar;
		std::vector<CLine>	Separators;
		const char			*Problem;		// what is wrong in the attributes, or NULL

	private:
		typedef std::vector<CBoxItem *> TRow;

		struct CColumn
		{
			sint32	Least, Own;
		};

		sint32 getInsetX() const { return Margin + BorderX; }
		sint32 getInsetY() const { return Margin + BorderY; }
		sint32 getGap() const { return Separator ? 2 * Space + SeparatorSize : Space; }

		/// Lines of the box without the hidden children. In a grid a hidden cell is NULL.
		void getRows(std::vector<TRow> &rows) const;
		static void getColumns(const std::vector<TRow> &rows, sint32 whole, std::vector<CColumn> &columns);

		/// Rank of the child "expand" in the first line, -1 without any
		sint32 getExpandColumn(const TRow &row) const;

		/// Widths of the columns
		static void share(const std::vector<CColumn> &columns, sint32 expand, sint32 available, std::vector<sint32> &widths);

		/// Place the children from the corner of the inside, and return the height of the content. "limit" is the height that
		/// it may take, unknown in a box that scrolls.
		sint32 place(sint32 w, sint32 wholeH, sint32 limit);
	};

}

#endif // NL_BOX_LAYOUT_H
