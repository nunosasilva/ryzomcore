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
#include "nel/gui/box_layout.h"

#include <algorithm>
#include <cstdlib>

#ifdef DEBUG_NEW
#define new DEBUG_NEW
#endif

namespace NLGUI
{

	// ***************************************************************************
	bool CBoxLength::read(const char *text)
	{
		char *end;
		const double value = strtod(text, &end);
		const bool percent = *end == '%';
		if (end == text || end[percent ? 1 : 0] != '\0' || !(value >= 0))
			return false;

		Value = value;
		Percent = percent;
		return true;
	}

	// ***************************************************************************
	sint32 CBoxLength::resolve(sint32 whole) const
	{
		if (!isWritten() || (Percent && whole == BoxUnknown))
			return BoxUnknown;
		return (sint32)(Percent ? whole * Value / 100 : Value);
	}

	// ***************************************************************************
	CBoxLayout::CBoxLayout(TKind kind)
		: Kind(kind), Space(0), Margin(0), BorderX(0), BorderY(0), Columns(2), ExpandColumn(0), Align(Start), VAlign(Start),
		Scroll(false), Separator(false), SkipEmpty(false), Painted(false), Expand(nullptr),
		InsideX(0), InsideY(0), InsideW(0), InsideH(0), ContentH(0), HasBar(false), Problem(nullptr)
	{
	}

	// ***************************************************************************
	bool CBoxLayout::takesPlace() const
	{
		if ((Painted && !SkipEmpty) || GivenH.isWritten())
			return true;
		std::vector<TRow> rows;
		getRows(rows);
		return !rows.empty();
	}

	// ***************************************************************************
	void CBoxLayout::getRows(std::vector<TRow> &rows) const
	{
		const size_t length = Kind == VBox ? 1 : Kind == HBox ? Items.size() : std::max(1, (int)Columns);
		for (size_t begin = 0; begin < Items.size(); begin += length)
		{
			const size_t end = std::min(begin + length, Items.size());
			TRow row;
			size_t shown = 0;
			for (size_t i = begin; i < end; ++i)
			{
				CBoxItem *item = Items[i];
				// the child "expand" pushes the others away, even when it is empty
				if (item && item != Expand && !item->takesPlace())
					item = nullptr;
				if (item)
					++shown;
				if (item || Kind == Grid)
					row.push_back(item);
			}
			if (shown == row.size() ? shown > 0 : shown > 0 && !SkipEmpty)
				rows.push_back(row);
		}
	}

	// ***************************************************************************
	void CBoxLayout::getColumns(const std::vector<TRow> &rows, sint32 whole, std::vector<CColumn> &columns)
	{
		const CColumn none = { 0, 0 };
		for (size_t r = 0; r < rows.size(); ++r)
		{
			columns.resize(std::max(columns.size(), rows[r].size()), none);
			for (size_t i = 0; i < rows[r].size(); ++i)
			{
				if (!rows[r][i])
					continue;
				CColumn cell, &column = columns[i];
				rows[r][i]->getWidths(whole, cell.Least, cell.Own);
				column.Least = std::max(column.Least, cell.Least);
				column.Own = column.Own == BoxUnknown || cell.Own == BoxUnknown ? BoxUnknown : std::max(column.Own, cell.Own);
			}
		}
	}

	// ***************************************************************************
	sint32 CBoxLayout::getExpandColumn(const TRow &row) const
	{
		if (Kind == Grid)
			return ExpandColumn <= (sint32)row.size() ? ExpandColumn - 1 : -1;
		const TRow::const_iterator found = Expand ? std::find(row.begin(), row.end(), Expand) : row.end();
		return found == row.end() ? -1 : (sint32)(found - row.begin());
	}

	// ***************************************************************************
	void CBoxLayout::share(const std::vector<CColumn> &columns, sint32 expand, sint32 available, std::vector<sint32> &widths)
	{
		// what is free goes to the column "expand", else to those that have no own width
		std::vector<size_t> takers;
		widths.resize(columns.size());
		sint32 free = available;
		for (size_t i = 0; i < columns.size(); ++i)
		{
			const bool expanded = (sint32)i == expand;
			if (expanded || (expand < 0 && columns[i].Own == BoxUnknown))
				takers.push_back(i);
			widths[i] = expanded ? 0 : columns[i].Own == BoxUnknown ? columns[i].Least : columns[i].Own;
			free -= widths[i];
		}
		for (size_t rank = 0; rank < takers.size() && free > 0; ++rank)
		{
			const sint32 part = free / (sint32)(takers.size() - rank);
			widths[takers[rank]] += part;
			free -= part;
		}
		if (free >= 0)
			return;

		// too narrow: down to the least widths, in proportion of what each column can lose...
		sint32 total = 0;
		for (size_t i = 0; i < columns.size(); ++i)
			if ((sint32)i != expand)
				total += std::max(0, (int)(widths[i] - columns[i].Least));
		const sint32 lack = std::min(-free, total);
		sint32 over = -available;
		for (size_t i = 0; i < columns.size(); ++i)
		{
			const sint32 spare = (sint32)i == expand ? 0 : std::max(0, (int)(widths[i] - columns[i].Least));
			if (spare)
				widths[i] -= std::min(spare, (sint32)(((sint64)lack * spare + total - 1) / total));
			over += widths[i];
		}
		// ...then the last columns are cut
		for (size_t i = columns.size(); i-- > 0 && over > 0;)
		{
			const sint32 cut = std::min(widths[i], over);
			widths[i] -= cut;
			over -= cut;
		}
	}

	// ***************************************************************************
	void CBoxLayout::getWidths(sint32 whole, sint32 &least, sint32 &own)
	{
		least = own = GivenW.resolve(whole);
		if (own != BoxUnknown)
			return;

		std::vector<TRow> rows;
		std::vector<CColumn> columns;
		getRows(rows);
		getColumns(rows, BoxUnknown, columns);
		least = 2 * getInsetX() + (Scroll ? BarWidth + BarGap : 0) + getGap() * std::max(0, (int)columns.size() - 1);
		own = least;
		for (size_t i = 0; i < columns.size(); ++i)
		{
			least += columns[i].Least;
			own = own == BoxUnknown || columns[i].Own == BoxUnknown ? BoxUnknown : own + columns[i].Own;
		}
	}

	// ***************************************************************************
	void CBoxLayout::setSize(const CBoxRoom &room)
	{
		Problem = nullptr;
		const sint32 insetX = getInsetX(), insetY = getInsetY();
		W = GivenW.resolve(room.WholeW);
		W = W == BoxUnknown ? room.W : std::min(room.W, W);

		sint32 h = room.Fill != BoxUnknown ? room.Fill : GivenH.resolve(room.WholeH);
		if (h == BoxUnknown && GivenH.isWritten())
			Problem = "a height in percents needs a parent whose height is known";
		if (h != BoxUnknown && room.Left != BoxUnknown)
			h = std::min(h, room.Left);

		InsideX = insetX;
		InsideY = insetY;
		InsideW = std::max(0, (int)(W - 2 * insetX));
		InsideH = h == BoxUnknown ? BoxUnknown : std::max(0, (int)(h - 2 * insetY));
		const sint32 most = InsideH != BoxUnknown || room.Left == BoxUnknown ? InsideH : std::max(0, (int)(room.Left - 2 * insetY));

		HasBar = false;
		ContentH = place(InsideW, InsideH, Scroll ? BoxUnknown : most);
		if (Scroll && most != BoxUnknown && ContentH > most)
		{
			HasBar = true;
			InsideX += BarWidth + BarGap;
			InsideW = std::max(0, (int)(InsideW - BarWidth - BarGap));
			ContentH = place(InsideW, InsideH, BoxUnknown);
		}
		else if (Scroll && Expand) // everything is seen: what is left goes to the child "expand"
			ContentH = place(InsideW, InsideH, most);
		if (InsideH == BoxUnknown)
			InsideH = most == BoxUnknown ? ContentH : std::min(ContentH, most);
		H = InsideH + 2 * insetY;

		const sint32 top = InsideY + (Kind == HBox ? 0 : std::max(0, (int)(InsideH - ContentH)) * VAlign / 2);
		for (size_t i = 0; i < Items.size(); ++i)
		{
			if (Items[i])
			{
				Items[i]->X += InsideX;
				Items[i]->Y += top;
			}
		}
		for (size_t i = 0; i < Separators.size(); ++i)
		{
			Separators[i].X += InsideX;
			Separators[i].Y += top;
		}
	}

	// ***************************************************************************
	sint32 CBoxLayout::place(sint32 w, sint32 wholeH, sint32 limit)
	{
		Separators.clear();
		for (size_t i = 0; i < Items.size(); ++i)
			if (Items[i])
				Items[i]->X = Items[i]->Y = Items[i]->W = Items[i]->H = 0;

		std::vector<TRow> rows;
		getRows(rows);
		if (rows.empty())
			return 0;

		const sint32 gap = getGap();
		const bool upright = Kind == VBox;
		std::vector<sint32> widths(1, w);
		if (!upright)
		{
			std::vector<CColumn> columns;
			getColumns(rows, w, columns);
			share(columns, getExpandColumn(rows[0]), std::max(0, (int)(w - gap * ((sint32)columns.size() - 1))), widths);
		}

		sint32 left = limit == BoxUnknown ? BoxUnknown : std::max(0, (int)(limit - gap * ((sint32)rows.size() - 1)));
		size_t expand = rows.size();
		if (upright && Expand)
			while (expand > 0 && rows[expand - 1][0] != Expand)
				--expand;
		expand = upright && Expand && expand > 0 ? expand - 1 : rows.size();
		if (expand < rows.size() && wholeH == BoxUnknown)
			Problem = "\"expand\" needs a box whose height is known";
		if (wholeH == BoxUnknown || limit == BoxUnknown)
			expand = rows.size();

		// the line "expand" is the last one to be sized: it takes what the others leave
		std::vector<sint32> heights(rows.size(), 0);
		for (size_t pass = 0; pass < 2; ++pass)
		{
			for (size_t r = 0; r < rows.size(); ++r)
			{
				if ((r == expand) != (pass == 1))
					continue;
				for (size_t i = 0; i < rows[r].size(); ++i)
				{
					if (!rows[r][i])
						continue;
					rows[r][i]->setSize(CBoxRoom(widths[i], w, wholeH, left, r == expand ? left : BoxUnknown));
					heights[r] = std::max(heights[r], rows[r][i]->H);
				}
				if (left != BoxUnknown)
					left = std::max(0, (int)(left - heights[r]));
			}
		}
		if (Kind == HBox && wholeH != BoxUnknown)
			heights[0] = std::max(heights[0], wholeH);

		sint32 used = gap * ((sint32)widths.size() - 1);
		for (size_t i = 0; i < widths.size(); ++i)
			used += widths[i];
		const sint32 begin = upright ? 0 : std::max(0, (int)(w - used)) * Align / 2;

		sint32 y = 0;
		for (size_t r = 0; r < rows.size(); ++r)
		{
			sint32 x = begin;
			for (size_t i = 0; i < rows[r].size(); ++i)
			{
				if (CBoxItem *cell = rows[r][i])
				{
					cell->X = x + (Kind == HBox ? 0 : (widths[i] - cell->W) * Align / 2);
					cell->Y = y + (upright ? 0 : (heights[r] - cell->H) * VAlign / 2);
				}
				x += widths[i] + gap;
			}
			y += heights[r];
			if (r + 1 < rows.size())
			{
				if (Separator)
				{
					const CLine line = { 0, y + Space, w, false };
					Separators.push_back(line);
				}
				y += gap;
			}
		}
		if (Separator && !upright)
		{
			sint32 x = 0;
			for (size_t i = 0; i + 1 < widths.size(); ++i)
			{
				x += widths[i] + gap;
				const CLine line = { x - Space - SeparatorSize, 0, y, true };
				Separators.push_back(line);
			}
		}
		return y;
	}

}
