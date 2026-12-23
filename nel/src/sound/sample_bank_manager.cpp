// NeL - MMORPG Framework <http://dev.ryzom.com/projects/nel/>
// Copyright (C) 2010-2019  Winch Gate Property Limited
//
// This source file has been modified by the following contributors:
// Copyright (C) 2010  Matt RAYKOWSKI (sfb) <matt.raykowski@gmail.com>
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

#include "stdsound.h"
#include "nel/sound/sample_bank_manager.h"

// STL includes

// NeL includes
#include "nel/misc/path.h"
#include "nel/misc/file.h"

// Project includes
#include "nel/sound/driver/sound_driver.h"
#include "nel/sound/driver/buffer.h"
#include "nel/sound/sample_bank.h"
#include "nel/sound/background_sound_manager.h"
#include "nel/sound/sound_bank.h"

using namespace std;
using namespace NLMISC;

namespace NLSOUND {

/// Time the asynchronous bank loads take from each mixer update together, in ms: the sound thread passes every 10 ms
/// and feeds the streams in the same pass
const TTime SampleBankSliceTime = 2;

CSampleBankManager::CSampleBankManager(CAudioMixerUser *audioMixer) : m_AudioMixer(audioMixer), m_LoadedSize(0), m_LoadSliceEnd(0)
{
	
}

CSampleBankManager::~CSampleBankManager()
{
	releaseAll();
}


void CSampleBankManager::releaseAll()
{
	// nldebug("SampleBanks: Releasing...");
	while (!m_Banks.empty())
	{
		delete m_Banks.begin()->second;
	}
	// nldebug("SampleBanks: Released");
}

CSampleBank *CSampleBankManager::findSampleBank(const NLMISC::TStringId &filename)
{
	TSampleBankContainer::iterator it(m_Banks.find(CStringMapper::map(toLowerAscii(CStringMapper::unmap(filename)))));

	if (it != m_Banks.end())
		return it->second;

	return nullptr;
}

IBuffer *CSampleBankManager::get(const NLMISC::TStringId &name)
{
	IBuffer* buffer;
	TSampleBankContainer::iterator iter;

	for (iter = m_Banks.begin(); iter != m_Banks.end(); ++iter)
	{
		buffer = iter->second->getSample(name);
		if (buffer != nullptr)
		{
			return buffer;
		}
	}

	//nlwarning ("Try to get an unknown sample '%s'", name);
	return nullptr;
}

void CSampleBankManager::reload(bool async)
{
	TSampleBankContainer::iterator first(m_Banks.begin()), last(m_Banks.end());

	for (; first != last; ++first)
	{
		first->second->unload();
		first->second->load(async);
	}
}

void CSampleBankManager::endLoads()
{
	for (TSampleBankContainer::const_iterator it(m_Banks.begin()); it != m_Banks.end(); ++it)
	{
		if (it->second->isLoading())
			it->second->endLoad();
	}
}


void CSampleBankManager::findSampleBanks()
{
	m_SampleBankPaths.clear();
	std::vector<std::string> files;
	CPath::getFileList("sample_bank", files);
	for (uint i = 0; i < files.size(); ++i)
		m_SampleBankPaths[CStringMapper::map(toLowerAscii(CFile::getFilenameWithoutExtension(files[i])))] = CPath::lookup(files[i]);
}

std::string CSampleBankManager::getSampleBankPath(const NLMISC::TStringId &name) const
{
	// file names are found without their case, as CPath::lookup does
	TSampleBankPaths::const_iterator it(m_SampleBankPaths.find(CStringMapper::map(toLowerAscii(CStringMapper::unmap(name)))));
	return it == m_SampleBankPaths.end() ? std::string() : it->second;
}

bool CSampleBankManager::setSampleBankPath(const std::string &name, const std::string &path)
{
	NLMISC::TStringId id = CStringMapper::map(toLowerAscii(name));
	TSampleBankPaths::iterator it(m_SampleBankPaths.find(id));
	if (path.empty())
	{
		if (it == m_SampleBankPaths.end())
			return false;
		m_SampleBankPaths.erase(it);
		return true;
	}
	if (it != m_SampleBankPaths.end() && it->second == path)
		return false;
	m_SampleBankPaths[id] = path;
	return true;
}

void CSampleBankManager::startLoadSlice()
{
	m_LoadSliceEnd = CTime::getLocalTime() + SampleBankSliceTime;
}

void CSampleBankManager::indexSampleBanks()
{
	m_SampleIndex.clear();
	for (TSampleBankPaths::const_iterator it(m_SampleBankPaths.begin()); it != m_SampleBankPaths.end(); ++it)
	{
		CAudioMixerUser::TSampleBankHeader header;
		try
		{
			// only the header: a bnp member is otherwise read whole at open
			CIFile file;
			file.allowBNPCacheFileOnOpen(false);
			if (!file.open(it->second))
				continue;
			file.serial(header);
		}
		catch (const Exception &e)
		{
			// the load reads the same header, so the bank can not be loaded either
			nlwarning("AM: The samples of sample bank %s are not known: %s", it->second.c_str(), e.what());
			continue;
		}
		for (uint j = 0; j < header.Name.size(); ++j)
			m_SampleIndex[CStringMapper::map(CFile::getFilenameWithoutExtension(header.Name[j]))].push_back(it->first);
	}
}

bool CSampleBankManager::isSampleInBank(const NLMISC::TStringId &sample) const
{
	return m_SampleIndex.find(sample) != m_SampleIndex.end();
}

CAudioMixerUser::TSampleState CSampleBankManager::getSampleState(const NLMISC::TStringId &sample)
{
	TSampleIndex::const_iterator it(m_SampleIndex.find(sample));
	if (it == m_SampleIndex.end())
		return CAudioMixerUser::SampleNever;
	for (uint i = 0; i < it->second.size(); ++i)
	{
		CSampleBank *bank = findSampleBank(it->second[i]);
		if (bank != nullptr && bank->isLoading())
			return CAudioMixerUser::SampleComing;
	}
	return CAudioMixerUser::SampleNotComing;
}

void CSampleBankManager::getLoadedSampleBankInfo(std::vector<std::pair<std::string, uint> > &result)
{
	result.clear();

	TSampleBankContainer::iterator first(m_Banks.begin()), last(m_Banks.end());
	for (; first != last; ++first)
	{
		std::pair<std::string, uint> p;
		if (first->second->isLoaded())
		{
			// the key has no case, the bank keeps the name it was loaded by
			p.first = NLMISC::CStringMapper::unmap(first->second->getName());
			p.second = first->second->getSize();
			result.push_back(p);
		}
	}
}

} /* namespace NLSOUND */

/* end of file */
