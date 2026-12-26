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

#include <gtest/gtest.h>

#include <nel/misc/types_nl.h>

#include <nel/3d/texture_blend.h>

using namespace NLMISC;
using namespace NL3D;

namespace {

class CColorTexture : public ITexture
{
public:
	CColorTexture(uint32 width, uint32 height, CRGBA color)
	    : m_Width(width), m_Height(height), m_Color(color)
	{
	}

	void doGenerate(bool async) override
	{
		nlunreferenced(async);
		resize(m_Width, m_Height, RGBA);
		for (uint i = 0; i < m_Width * m_Height; ++i)
			((CRGBA *)&getPixels(0)[0])[i] = m_Color;
	}
	std::string getClassName() override { return "CColorTexture"; }
	void serial(IStream &f) override { nlunreferenced(f); }

private:
	uint32 m_Width, m_Height;
	CRGBA m_Color;
};

CRGBA lastPixel(CBitmap &bitmap)
{
	return ((const CRGBA *)&bitmap.getPixels(0)[0])[bitmap.getWidth() * bitmap.getHeight() - 1];
}

}

TEST(CUTTextureBlend, differentSizesBlendInTheLargerOne)
{
	const CRGBA dark(0, 0, 0, 255), bright(200, 200, 200, 255);
	for (uint larger = 0; larger < 2; ++larger)
	{
		CSmartPtr<CTextureBlend> blend = new CTextureBlend;
		blend->setBlendTexture(larger, new CColorTexture(32, 16, larger ? bright : dark));
		blend->setBlendTexture(1 - larger, new CColorTexture(8, 8, larger ? dark : bright));
		blend->setBlendFactor(128);
		blend->generate();
		EXPECT_EQ(32u, blend->getWidth());
		EXPECT_EQ(16u, blend->getHeight());
		EXPECT_NEAR(100, lastPixel(*blend).R, 2);
	}
}

TEST(CUTTextureBlend, factorGoesFromTheFirstToTheSecond)
{
	CSmartPtr<CTextureBlend> blend = new CTextureBlend;
	blend->setBlendTexture(0, new CColorTexture(8, 8, CRGBA(10, 10, 10, 255)));
	blend->setBlendTexture(1, new CColorTexture(8, 8, CRGBA(200, 200, 200, 255)));
	blend->setBlendFactor(0);
	blend->generate();
	EXPECT_NEAR(10, lastPixel(*blend).R, 1);
	blend->setBlendFactor(256);
	blend->generate();
	EXPECT_NEAR(200, lastPixel(*blend).R, 1);
}

TEST(CUTTextureBlend, emptyTextureGivesTheDummy)
{
	CSmartPtr<CTextureBlend> blend = new CTextureBlend;
	blend->setBlendTexture(0, new CColorTexture(8, 8, CRGBA::White));
	blend->setBlendTexture(1, new CColorTexture(0, 0, CRGBA::White));
	blend->generate();
	EXPECT_GT(blend->getWidth(), 0u);
	EXPECT_GT(blend->getHeight(), 0u);
}
