// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2010-2021  Winch Gate Property Limited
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
#include "world_builder_brush.h"

#include <algorithm>
#include <cmath>

using namespace NLMISC;

const float CWorldBuilderBrush::MaxRise = 1.7320508f;

// The way is tried this often on the length of one spacing, so a row's gaps are up to an eighth longer than it. A
// circle wider than the spacing gets as many tries more as its width holds spacings, up to MaxTries.
static const uint TriesPerSpacing = 8;
static const uint MaxTries = 64;
// While the button is held this many shapes a second come, each with so many tries. After MaxMisses tries in a row
// without a place the circle counts as full.
static const float FillsPerSecond = 30.f;
static const uint TriesPerFill = 40;
static const uint MaxMisses = 1000;
// meters; the cells of the spacing get this small and still cover any continent (vertexCell)
static const float MinSpacing = 0.1f;
// every shape is walked to from the middle of the circle
static const float MaxWidth = 100.f;
static const float SmallestScale = 0.01f;
// meters a way on foot goes at once, and the way without ground that ends it
static const float WalkStep = 1.f;
// meters; a way that ends this near to the pointer's height ended on the pointer's floor
static const float SameFloor = 0.25f;

uint64 vertexCell(const CVector &pos, float size, sint dx, sint dy, sint dz)
{
	// 21 bits per axis
	uint64 x = (uint64)((sint64)floor(pos.x / size) + dx) & 0x1FFFFF;
	uint64 y = (uint64)((sint64)floor(pos.y / size) + dy) & 0x1FFFFF;
	uint64 z = (uint64)((sint64)floor(pos.z / size) + dz) & 0x1FFFFF;
	return (x << 42) | (y << 21) | z;
}

CWorldBuilderBrush::CWorldBuilderBrush() : _Room(0), _Placed(0), _OnGround(false), _FillDue(0.f), _Misses(0)
{
	_Settings.Spacing = MinSpacing;
	_Settings.Width = 0.f;
	_Settings.MinScale = _Settings.MaxScale = 1.f;
	_Settings.MinTurn = _Settings.MaxTurn = 0.f;
}

void CWorldBuilderBrush::setSettings(const CSettings &settings)
{
	const CSettings last = _Settings;
	_Settings = settings;
	_Settings.Spacing = std::max(settings.Spacing, MinSpacing);
	_Settings.Width = std::min(std::max(settings.Width, 0.f), MaxWidth);
	_Settings.MinScale = std::max(std::min(settings.MinScale, settings.MaxScale), SmallestScale);
	_Settings.MaxScale = std::max(std::max(settings.MinScale, settings.MaxScale), SmallestScale);
	_Settings.MinTurn = std::min(settings.MinTurn, settings.MaxTurn);
	_Settings.MaxTurn = std::max(settings.MinTurn, settings.MaxTurn);
	if (_Settings.Files != last.Files || _Settings.MinScale != last.MinScale || _Settings.MaxScale != last.MaxScale
		|| _Settings.MinTurn != last.MinTurn || _Settings.MaxTurn != last.MaxTurn)
		drawNext();
}

void CWorldBuilderBrush::start(uint room)
{
	_Room = room;
	_Placed = 0;
	_FillDue = 0.f;
	clearShapes();
	leaveGround();
}

void CWorldBuilderBrush::clearShapes()
{
	_Shapes[0].clear();
	_Shapes[1].clear();
}

void CWorldBuilderBrush::addShape(const CVector &pos, float gap, bool landOnly)
{
	_Shapes[landOnly ? 1 : 0][vertexCell(pos, _Settings.Spacing)].push_back(std::make_pair(pos, std::min(gap, _Settings.Spacing)));
}

void CWorldBuilderBrush::moveTo(const CGround &ground, IScene &scene, std::vector<CPlaced> &placed)
{
	// land and water are one way, floors another
	if (_OnGround && _Track.Last.Floor == ground.Floor)
	{
		const float step = _Settings.Spacing / TriesPerSpacing;
		const CVector from = _Track.Last.Pos;
		CVector dir(ground.Pos.x - from.x, ground.Pos.y - from.y, 0.f);
		const uint steps = (uint)(dir.norm() / step);
		dir.normalize();
		const uint tries = std::min(1 + (uint)(_Settings.Width / _Settings.Spacing), MaxTries);
		uint i = 0;
		while (i < steps && !isFull() && walk(scene, _Track, dir, step))
		{
			++i;
			_Misses = 0;
			for (uint t = 0; t < tries && !isFull(); ++t)
				placeAround(_Track.Last, ground, scene, placed);
		}
		// a way shorter than a step waits for the pointer to go on, unless it leads to another storey than the pointer's
		CGround end;
		if (i == steps && _Track.Missed == 0.f && walkTo(_Track.Last, ground.Pos, scene, end)
			&& fabsf(end.WalkZ - ground.WalkZ) <= SameFloor)
			return;
	}
	// the way there ended before: the stroke goes on right under the pointer
	_OnGround = true;
	_Track.Last = ground;
	_Track.Missed = 0.f;
	_Misses = 0;
	place(ground, placed);
}

void CWorldBuilderBrush::fill(float seconds, const CGround &middle, IScene &scene, std::vector<CPlaced> &placed)
{
	// a row has the one place under the pointer
	if (!_OnGround || _Settings.Width == 0.f)
		return;
	for (_FillDue += seconds * FillsPerSecond; _FillDue >= 1.f; _FillDue -= 1.f)
	{
		bool found = false;
		for (uint t = 0; t < TriesPerFill && !found && !isFull() && _Misses < MaxMisses; ++t)
		{
			found = placeAround(middle, middle, scene, placed);
			_Misses = found ? 0 : _Misses + 1;
		}
	}
}

bool CWorldBuilderBrush::walk(IScene &scene, CWalk &walk, const CVector &dir, float way) const
{
	while (way > 0.f)
	{
		const float part = std::min(way, WalkStep - walk.Missed);
		way -= part;
		walk.Missed += part;
		CVector pos = walk.Last.Pos + dir * walk.Missed;
		pos.z = walk.Last.WalkZ;
		CGround ground;
		if (scene.getGround(pos, walk.Missed * MaxRise, walk.Last.Floor, ground))
		{
			walk.Last = ground;
			walk.Missed = 0.f;
		}
		else if (walk.Missed >= WalkStep)
			return false;
	}
	return true;
}

bool CWorldBuilderBrush::walkTo(const CGround &from, const CVector &pos, IScene &scene, CGround &ground) const
{
	CWalk way;
	way.Last = from;
	way.Missed = 0.f;
	CVector dir(pos.x - from.Pos.x, pos.y - from.Pos.y, 0.f);
	const float length = dir.norm();
	dir.normalize();
	if (!walk(scene, way, dir, length) || way.Missed != 0.f)
		return false;
	ground = way.Last;
	return true;
}

bool CWorldBuilderBrush::placeAround(const CGround &middle, const CGround &pointer, IScene &scene, std::vector<CPlaced> &placed)
{
	// the root spreads them evenly over the circle
	const float way = _Settings.Width / 2 * sqrtf(_Random.frand());
	const float turn = _Random.frand(2 * Pi);
	CVector pos = middle.Pos + CVector(cosf(turn), sinf(turn), 0.f) * way;
	pos.z = middle.WalkZ;
	CGround ground;
	// no way there for a place that is taken
	if (scene.getGround(pos, way * MaxRise, middle.Floor, ground) && !isFree(ground.Pos, ground.Floor))
		return false;
	if (!walkTo(middle, pos, scene, ground))
		return false;
	// the land goes on into a house and under a bridge, but nothing comes there while the pointer is beside them or a
	// wall stands between
	if (!ground.Floor && scene.isShut(pointer, ground))
		return false;
	return place(ground, placed);
}

bool CWorldBuilderBrush::isFree(const CVector &pos, bool floor) const
{
	const float spacing = _Settings.Spacing;
	for (uint s = 0; s < (floor ? 1u : 2u); ++s)
	for (sint dx = -1; dx <= 1; ++dx)
	for (sint dy = -1; dy <= 1; ++dy)
	for (sint dz = -1; dz <= 1; ++dz)
	{
		std::map<uint64, std::vector<std::pair<CVector, float> > >::const_iterator it = _Shapes[s].find(vertexCell(pos, spacing, dx, dy, dz));
		if (it == _Shapes[s].end())
			continue;
		for (uint i = 0; i < it->second.size(); ++i)
		{
			if ((it->second[i].first - pos).norm() < it->second[i].second)
				return false;
		}
	}
	return true;
}

void CWorldBuilderBrush::drawNext()
{
	const std::vector<std::string> &files = _Settings.Files;
	uint last = (uint)(std::find(files.begin(), files.end(), _LastFile) - files.begin());
	bool skipLast = last < files.size() && files.size() > 1;
	uint next = (uint)_Random.rand((uint16)(files.size() - (skipLast ? 2 : 1)));
	if (skipLast && next >= last)
		++next;
	_Next.File = files[next];
	_Next.Turn = _Settings.MinTurn + _Random.frand(_Settings.MaxTurn - _Settings.MinTurn);
	_Next.Scale = _Settings.MinScale + _Random.frand(_Settings.MaxScale - _Settings.MinScale);
}

bool CWorldBuilderBrush::place(const CGround &ground, std::vector<CPlaced> &placed)
{
	if (isFull() || !isFree(ground.Pos, ground.Floor))
		return false;
	addShape(ground.Pos, _Settings.Spacing, false);
	++_Placed;
	placed.push_back(_Next);
	placed.back().Ground = ground;
	_LastFile = _Next.File;
	drawNext();
	return true;
}
