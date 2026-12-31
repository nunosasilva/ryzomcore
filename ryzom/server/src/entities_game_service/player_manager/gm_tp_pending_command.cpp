// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2010  Winch Gate Property Limited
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

// misc
#include "nel/misc/file.h"
#include "nel/misc/eid_translator.h"
#include "nel/net/service.h"
#include "game_share/backup_service_interface.h"

#include "player_manager/gm_tp_pending_command.h"
#include "player_manager/character.h"
#include "zone_manager.h"

CGmTpPendingCommand * CGmTpPendingCommand::_Instance = 0;

using namespace std;
using namespace NLMISC;
using namespace NLNET;

NL_INSTANCE_COUNTER_IMPL(CGmTpPendingCommand);

//-----------------------------------------------------------------------------
CGmTpPendingCommand::CGmTpPendingCommand() : _Unsaved(false)
{
	CIFile f;
	string fileName = Bsi.getLocalPath() + toString("gm_pending_tp.bin");
	bool open = f.open(fileName);
	if( open )
	{
		f.serialCont( _CharacterTpPending );
	}
	f.close();
}

//-----------------------------------------------------------------------------
CGmTpPendingCommand::~CGmTpPendingCommand()
{
	_CharacterTpPending.clear();
}

//-----------------------------------------------------------------------------
CGmTpPendingCommand * CGmTpPendingCommand::getInstance()
{ 
	if( _Instance == 0 )
	{
		_Instance = new CGmTpPendingCommand();
	}
	return _Instance;
}

//-----------------------------------------------------------------------------
void CGmTpPendingCommand::saveMap()
{
	CMemStream stream;
	string fileName = toString("gm_pending_tp.bin");
	
	stream.serialCont( _CharacterTpPending );

	CBackupMsgSaveFile msg( fileName, CBackupMsgSaveFile::SaveFile, Bsi );
	msg.DataMsg.serialBuffer((uint8*)stream.buffer(), stream.size());
	Bsi.sendFile( msg );
	_Unsaved = false;
}

//-----------------------------------------------------------------------------
static string getTpPendingKey( const CEntityId& characterId )
{
	return toString( characterId.getShortId() );
}

//-----------------------------------------------------------------------------
bool CGmTpPendingCommand::getTpPendingforCharacter( CCharacter& character, COfflineEntityState& state ) const
{
	TCharacterTpPending::const_iterator it = _CharacterTpPending.find( getTpPendingKey( character.getId() ) );
	if( it == _CharacterTpPending.end() )
		it = _CharacterTpPending.find( character.getName().toString() );
	if( it == _CharacterTpPending.end() )
	{
		return false;
	}
	else
	{
		state = (*it).second;
		if( character.getCurrentContinent() == CONTINENT::NEWBIELAND )
		{
			CContinent * cont = CZoneManager::getInstance().getContinent(state.X, state.Y);
			if(cont == 0)
				return false;
			if((CONTINENT::TContinent)cont->getId() != CONTINENT::NEWBIELAND )
				return false;
		}
		return true;
	}
}

//-----------------------------------------------------------------------------
void CGmTpPendingCommand::addTpPendingforCharacter( const CEntityId& characterId, const COfflineEntityState& state )
{
	_CharacterTpPending[ getTpPendingKey( characterId ) ] = state;
	saveMap();
}

//-----------------------------------------------------------------------------
void CGmTpPendingCommand::removeTpPendingforCharacter( const CCharacter& character )
{
	// a save can have the name without its shard
	ucstring shortName = character.getName();
	CEntityIdTranslator::removeShardFromName( shortName );

	size_t nbRemoved = _CharacterTpPending.erase( getTpPendingKey( character.getId() ) );
	nbRemoved += _CharacterTpPending.erase( character.getName().toString() );
	nbRemoved += _CharacterTpPending.erase( shortName.toString() );
	if( nbRemoved != 0 )
		_Unsaved = true;
	// without the backup service the file is written when the next character enters
	if( _Unsaved && Bsi.isConnected() )
		saveMap();
}
