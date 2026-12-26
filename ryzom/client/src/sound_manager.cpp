// Ryzom - MMORPG Framework <http://dev.ryzom.com/projects/ryzom/>
// Copyright (C) 2010  Winch Gate Property Limited
//
// This source file has been modified by the following contributors:
// Copyright (C) 2010  Matt RAYKOWSKI (sfb) <matt.raykowski@gmail.com>
// Copyright (C) 2012-2019  Jan BOON (Kaetemi) <jan.boon@kaetemi.be>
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


//////////////
// INCLUDES //
//////////////
// client
#include "sound_manager.h"
#include "pacs_client.h"
#include "light_cycle_manager.h"
#include "weather_manager_client.h"
#include "user_entity.h"
#include "entities.h"
#include "time_client.h"
#include "weather.h"
#include "global.h"
#include "continent_manager.h"
#include "world_database_manager.h"
#include "interface_v3/interface_manager.h"
// misc
#include "nel/misc/i18n.h"
#include "nel/misc/algo.h"
// sound
#include "nel/sound/driver/sound_driver.h"
// game share
#include "game_share/cst_loader.h"

// If you compile using the nel distrib and you don't have the source, you must undef this symbol
#if !FINAL_VERSION
# define DEBUG_SOUND_IN_GAME
#endif

#if defined(DEBUG_SOUND_IN_GAME)
//sound
# include "nel/sound/clustered_sound.h"
# include "nel/sound/audio_mixer_front.h"
// 3d
# include "nel/3d/cluster.h"
# include "nel/3d/portal.h"
# include "nel/3d/dru.h"
# include "nel/3d/material.h"
# include "nel/3d/driver.h"
# include "nel/3d/driver_user.h"
# include "view.h"
#endif

#ifdef DEBUG_NEW
#define new DEBUG_NEW
#endif

extern CLightCycleManager	LightCycleManager;
extern NL3D::UDriver		*Driver;
extern NL3D::UCamera		MainCam;
extern NLLIGO::CLigoConfig	LigoConfig;

//////////////
// USING    //
//////////////
using namespace NLMISC;
using namespace NLPACS;
using namespace NLSOUND;
using namespace std;
using namespace NL3D;

void updateDriversInUseConfigUI(); // from action_handler_game.cpp

// A device still opening after this long is told to the player as the sound being off
static const TTime SoundOpenTellTime = 15000;
// The ms a game fade may take longer than asked before the game goes on without its end
static const TTime SoundFadeOverrun = 100;


extern NL3D::UScene		*Scene;

// The interpolation distance for the portals : 1 m
const float PORTAL_INTERPOLATE = 1.0f;

// The value of 'SoundDevice' the player was last told is not a device of the sound driver (CSoundManager::init)
static std::string s_SoundDeviceNotFoundTold;

bool CSoundManager::DeviceChoiceLost= false;
bool CSoundManager::DeviceChoiceChanged= false;

// Filter mapping
enum TFilterMapping
{
	DAY = 0,
	NIGHT = 1,
	MORNING = 2,
	DUSK = 3,
	SPRING = 4,
	SUMMER = 5,
	AUTUMN = 6,
	WINTER = 7,
	MIST = 8,
	FAIR1 = 9,
	FAIR2 = 10,
	FAIR3 = 11,
	CLOUDS = 12,
	RAIN1 = 13,
	RAIN2 = 14,
	SNOW1 = 15,
	THUNDER1 = 16,
	THUNDERSEVE1 = 17,
	THUNDERSAND1 = 18,
	THUNDERSAND2 = 19,
	THUNDERSAND3 = 20,
	BAD = 21,
	GOOD = 22,
	QUICK_MUTE = 23
};

//-----------------------------------------------
void CSoundManager::keepDeviceChoiceLost()
{
	// a mixer that opened no device lost none; one whose thread hung tells what was in use before
	if (!DeviceChoiceChanged && _DeviceOpenedTime != 0)
		DeviceChoiceLost= DeviceChoiceLost || !_AudioMixer->isDeviceChosen();
}

//-----------------------------------------------
// constructor
//-----------------------------------------------
CSoundManager::CSoundManager(IProgressCallback * /* progressCallBack */)
:	_AudioMixer(nullptr)
    ,
	_GroupControllerEffects(nullptr)
    ,
	_GroupControllerEffectsGame(nullptr)
    ,
	_EnvSoundRoot(nullptr)
    ,
	_UserEntitySoundLevel(1.0f)
{
	_EnableBackgroundMusicAtTime= 0;
	_GameMusicVolume= 1.f;
	_UserMusicVolume= 1.f;
	_FadeGameMusicVolume= 1.f;
	_FadeSFXVolume= 1.f;
	_UserMusicLoop= false;
	_UserMusicPaused= false;
	_UserMusicActive= false;
	_UserMusicPosition= 0;
	_Starting= false;
	_StartingSince= 0;
	_StartingTold= false;
	_DeviceOpenedTime= 0;
	_BackgroundSoundPlaying= false;
	_ListenerPosSet= false;
	_ListenerOrientationSet= false;
	_EventMusicEnabled= true;
	_EventMusicLoop= false;
	_EventMusicFailed= false;
//	init(progressCallBack);
} // CSoundManager




//-----------------------------------------------
// Destructor
//-----------------------------------------------
CSoundManager::~CSoundManager()
{
	// detach the sound from the particule system
	NL3D::UParticleSystemSound::setPSSound(nullptr);

	_GroupControllerEffects = nullptr;
	_GroupControllerEffectsGame = nullptr;

	if (_AudioMixer)
		keepDeviceChoiceLost();

	// the sound animations stay loaded for the next sound manager
	if (CSoundAnimManager::instance())
		CSoundAnimManager::instance()->setMixer(nullptr);

	// free the audio mixer (and delete all sources)
	delete _AudioMixer;
	_AudioMixer = nullptr;

} // ~CSoundManager //


// ***************************************************************************
void CSoundManager::drawSounds(float camHeight)
{
#if defined(DEBUG_SOUND_IN_GAME)
	CClusteredSound *cs = static_cast<CAudioMixerFront*>(_AudioMixer)->getClusteredSound();
	// no scene was given to the sound yet
	if (cs == nullptr)
		return;

	// prepare the cameras for cluster display
	// draw the cluster bounding box on screen

	CMatrix	newCam;

	// get the user pos
	CVector pos(View.viewPos());
	pos += CVector(0,0,camHeight);

	// get the view vector ?
	CVector lookAt(View.view());
	lookAt.z = 0;
	lookAt.normalize();


	if (lookAt.y <0)
		newCam.rotateZ(float(Pi+/*-Pi/2+*/asin(lookAt.x)));
	else
		newCam.rotateZ(float(Pi+/*-Pi/2+*/Pi-asin(lookAt.x)));

	newCam.rotateX(float(-Pi/2));


	newCam.setPos(pos);


	Driver->setMatrixMode3D(MainCam);
	Driver->setViewMatrix(newCam.inverted());
	Driver->clearZBuffer();

	CMatrix model;
	model.identity();
	model.translate(-pos);
//	model.rotateX(mapRX);
//	model.rotateY(mapRY);
	model.translate(pos);


	Driver->setModelMatrix(model);

//	UAudioMixer *amu = UAudioMixer::instance();

	IDriver *idriver = static_cast<CDriverUser*>(Driver)->getDriver();
	// Draw the audible clusters
	{
		CMaterial	mat;
		CMaterial	mat2;

		CClusteredSound::TClusterStatusMap::const_iterator first(cs->getAudibleClusters().begin()), last(cs->getAudibleClusters().end());
		for (; first != last; ++first)
		{
			NL3D::CCluster *cluster = first->first;

			const CAABBox &box = cluster->getBBox();
			CVector center(box.getCenter());
			CVector size(box.getHalfSize());

			CVector a(center+size), b(center-size);
			CVector s[8];
			s[0].set(a.x, a.y, a.z);
			s[1].set(a.x, b.y, a.z);
			s[2].set(b.x, b.y, a.z);
			s[3].set(b.x, a.y, a.z);
			s[4].set(a.x, a.y, b.z);
			s[5].set(a.x, b.y, b.z);
			s[6].set(b.x, b.y, b.z);
			s[7].set(b.x, a.y, b.z);

			CLine lines[12] =
			{
				CLine(s[0], s[1]),
				CLine(s[1], s[2]),
				CLine(s[2], s[3]),
				CLine(s[3], s[0]),
				CLine(s[4], s[5]),
				CLine(s[5], s[6]),
				CLine(s[6], s[7]),
				CLine(s[7], s[4]),
				CLine(s[0], s[4]),
				CLine(s[1], s[5]),
				CLine(s[2], s[6]),
				CLine(s[3], s[7]),
			};

			mat.setColor(CRGBA(255,0,0,255));
			mat.setZFunc(CMaterial::less);
			NL3D::CDRU::drawLinesUnlit(lines, 12, mat, *idriver);
			mat.setColor(CRGBA(80,0,0,255));
			mat.setZFunc(CMaterial::greater);
			NL3D::CDRU::drawLinesUnlit(lines, 12, mat, *idriver);


			mat2.setColor(CRGBA(0,0,255,50));
			mat2.setZFunc(CMaterial:: always);
			mat2.setSrcBlend(CMaterial::srcalpha);
			mat2.setDstBlend(CMaterial::one);
			mat2.setBlend(true);
			mat.setColor(CRGBA(0,0,255,255));
			mat.setZFunc(CMaterial::always);

			// draw the portals
			for (uint k = 0; k<cluster->getNbPortals(); ++k)
			{
				CPortal *portal = cluster->getPortal(k);
				std::vector<NLMISC::CVector> poly;
				portal->getPoly(poly);

				if (poly.size() > 2)
				{
					for (uint i=1; i<poly.size()-1; ++i)
					{
						CTriangleUV	tri;
						tri.V0 = poly[0];
						tri.V1 = poly[i];
						tri.V2 = poly[i+1];
						NL3D::CDRU::drawTrianglesUnlit(&tri, 1, mat2, *idriver);
						tri.V0 = poly[0];
						tri.V1 = poly[i+1];
						tri.V2 = poly[i];
						NL3D::CDRU::drawTrianglesUnlit(&tri, 1, mat2, *idriver);
					}
				}

				{
					for (uint i=0; i<poly.size(); ++i)
					{
						CLine line(poly[i], poly[(i+1)%poly.size()]);

						NL3D::CDRU::drawLinesUnlit(&line, 1, mat, *idriver);
					}
				}
			}
		}
	} // draw audible clusters

	CMaterial mat;
	mat.setColor(CRGBA(255,255,255,255));

/*	float d = float(Pi/10);
	for (float j=0; j<float(Pi*2); j+=d)
		NL3D::CDRU::drawLine(pos+CVector(LISTEN_DISTANCE*float(sin(j)), LISTEN_DISTANCE*float(cos(j)), 0), pos+CVector(LISTEN_DISTANCE*float(sin(j+d)), LISTEN_DISTANCE*float(cos(j+d)),0),  CRGBA(255,255,255,255), *idriver);

	for (j=0; j<float(Pi*2); j+=d)
		NL3D::CDRU::drawLine(pos+CVector(PORTAL_INTERPOLATE*float(sin(j)), PORTAL_INTERPOLATE*float(cos(j)), 0), pos+CVector(PORTAL_INTERPOLATE*float(sin(j+d)), PORTAL_INTERPOLATE*float(cos(j+d)),0),  CRGBA(255,255,255,255), *idriver);
*/
	mat.setColor(CRGBA(0,255,0,255));
	mat.setZFunc(CMaterial::always);
/*	for (uint k=0; k<debugLines.size(); ++k)
	{
//				CDRU::drawLinesUnlit(debugLines, mat, *idriver);
		NL3D::CDRU::drawLine(debugLines[k].V0, debugLines[k].V1, CRGBA(0,255,0,255), *idriver);
	}
*/	// Draw listener pos
	mat.setColor(CRGBA(0,255,0,255));
	{
		NL3D::CDRU::drawLine(pos+CVector(2,2,0), pos+CVector(-2,-2,0), CRGBA(255,255,0,255), *idriver);
		NL3D::CDRU::drawLine(pos+CVector(-2,2,0), pos+CVector(2,-2,0), CRGBA(255,255,0,255), *idriver);

//				CVector front = Camera->getMatrix().getI();
//		NL3D::CDRU::drawLine(pos, pos+front*4, CRGBA(255,255,0,255), *idriver);
	}
	// draw the virtual sound sound
	{
		CClusteredSound::TClusterStatusMap::const_iterator first(cs->getAudibleClusters().begin()), last(cs->getAudibleClusters().end());
		for (; first != last; ++first )
		{
			const CClusteredSound::CClusterSoundStatus &css = first->second;
			if (css.Direction != CVector::Null)
			{
				CVector dest = pos+css.Direction*css.Dist;

				NL3D::CDRU::drawLine(pos, dest, CRGBA(0,255,255,255), *idriver);
				NL3D::CDRU::drawLine(dest+CVector(0.5f,0.5f,0), dest+CVector(-0.5f,-0.5f,0), CRGBA(0, 255,255,255), *idriver);
				NL3D::CDRU::drawLine(dest+CVector(-0.5f,0.5f,0), dest+CVector(0.5f,-0.5f,0), CRGBA(0, 255,255,255), *idriver);
			}
		}
	}
	// draw the audio path
	{
		idriver->setupMaterial(mat);
		const std::vector<std::pair<NLMISC::CVector, NLMISC::CVector> > &lines = cs->getAudioPath();
		std::vector<std::pair<NLMISC::CVector, NLMISC::CVector> >::const_iterator first(lines.begin()), last(lines.end());
		for (; first != last; ++first)
		{
			NL3D::CDRU::drawLine(first->first, first->second, CRGBA(0,255,0,255), *idriver);
		}
	}
	// draw the sound source position
	{
		std::vector<std::pair<bool, CVector> > soundPos;
		_AudioMixer->getPlayingSoundsPos(true, soundPos);

		std::vector<std::pair<bool, CVector> >::iterator first(soundPos.begin()), last(soundPos.end());
		for (; first != last; ++first)
		{
			NL3D::CDRU::drawLine(first->second + CVector(0.5f,0.5f,0), first->second + CVector(-0.5f,-0.5f,0), CRGBA(255,0,255,255), *idriver);
			NL3D::CDRU::drawLine(first->second + CVector(0.5f,-0.5f,0), first->second + CVector(-0.5f,0.5f,0), CRGBA(255,0,255,255), *idriver);
		}
	}

#endif // DEBUG_SOUND_IN_GAME
}



UAudioMixer *CSoundManager::getMixer()
{
	return _AudioMixer;
}


void CSoundManager::loadContinent(const string &name, const NLMISC::CVector& pos)
{
	if (!_AudioMixer)
		return;

	// load already stop all sound and unload them before loading new one
	_AudioMixer->loadBackgroundSound (name, LigoConfig);
	_AudioMixer->setListenerPos(pos);
}


void CSoundManager::reset ()
{
	if (!_AudioMixer)
		return;

	// the user song goes on in the new mixer where it is, an ended one is not played again: the player takes its end
	// the position first: a song that ends between the two reads is then not played again from its end. A mixer that
	// still opens its device plays nothing: the song waits where it was.
	if (!_Starting)
	{
		_UserMusicPosition= _UserMusicActive ? _AudioMixer->getUserMusicPosition() : 0;
		_UserMusicActive= _UserMusicActive && !_AudioMixer->isUserMusicEnded();
	}

	NL3D::UParticleSystemSound::setPSSound(nullptr);

	_GroupControllerEffects = nullptr;
	_GroupControllerEffectsGame = nullptr;

	keepDeviceChoiceLost();

	// the old device closes beside the game, the new mixer opens its own after it
	_AudioMixer->setCloseInBackground(true);
	if (CSoundAnimManager::instance())
		CSoundAnimManager::instance()->setMixer(nullptr);
	delete _AudioMixer;
	_AudioMixer = nullptr;

	// a device can take seconds to open: the game does not wait for it
	init(nullptr, true);

//	_AudioMixer->reset ();
}

//-----------------------------------------------
void CSoundManager::replayMusic()
{
	if (_UserMusicActive)
		playUserMusic(_UserMusicFile, _UserMusicLoop, _UserMusicPosition, _UserMusicPaused);
	// a looping event music (the death music) is asked for once only: it plays on too
	// a mixer without driver plays nothing, also while a hung sound thread keeps the sound off: that is no failure of
	// the music, which comes back with the next mixer
	if (!_EventMusicPlayed.empty() && _EventMusicLoop && !_EventMusicFailed)
		_EventMusicFailed= !_AudioMixer->playEventMusic(_EventMusicPlayed, 0, true, true) && _AudioMixer->getCurrentDriver() != UAudioMixer::NumDrivers;
}

//-----------------------------------------------
void CSoundManager::reloadGameSounds()
{
	// the interface loads its sample bank once, at its init: the one of the game, or of the character selection
	_AudioMixer->loadSampleBank(true, UserEntity ? "ui_ingame" : "ui_outgame");
	// the background sounds, their filters and the listener come back as at the arrival on the continent
	if (ContinentMngr.cur() && !ContinentMngr.cur()->Indoor && UserEntity)
		loadContinent(ContinentMngr.getCurrentContinentSelectName(), UserEntity->pos());
	// a new engine plays no background sound until asked, which the game does once at the end of a load
	if (_BackgroundSoundPlaying)
		_AudioMixer->playBackgroundSound();
}


//---------------------------------------------------
// init :
// Initialize the audio mixer, load the sound banks
//---------------------------------------------------
void CSoundManager::init(IProgressCallback *progressCallBack, bool openInBackground)
{
	_EnvSoundRoot = nullptr;

	_UserEntitySoundLevel = ClientCfg.UserEntitySoundLevel;

	const std::string &packedSheetPath = ClientCfg.SoundPackedSheetPath;
	const std::string &samplePath = ClientCfg.SampleBankDir;
//	try
//	{
		// reset particle sound
		NL3D::UParticleSystemSound::setPSSound(nullptr);
		/*
		 * Create the audio mixer object and init it.
		 * If the sound driver cannot be loaded, an exception is thrown.
		 */
		_AudioMixer = UAudioMixer::createAudioMixer();

		if (!_AudioMixer)
			return;

		// Set the path to the sample directory
		_AudioMixer->setSamplePath(samplePath);
		// Set the path to the packed sheets

		if (ClientCfg.UpdatePackedSheet)
			_AudioMixer->setPackedSheetOption(packedSheetPath, true);
		else
			_AudioMixer->setPackedSheetOption("", false);

		// The driver, by the name the mixer knows it by
		const char	*driverName= "Auto";
		if(ClientCfg.DriverSound==CClientConfig::SoundDrvFMod)
			driverName= "FMod";
		else if(ClientCfg.DriverSound==CClientConfig::SoundDrvOpenAL)
			driverName= "OpenAL";
		else if(ClientCfg.DriverSound==CClientConfig::SoundDrvDirectSound)
			driverName= "DSound";
		else if(ClientCfg.DriverSound==CClientConfig::SoundDrvXAudio2)
			driverName= "XAudio2";

		// Open the device: the default one when SoundDevice is empty, or when the device it names was not there
		// once. Then the output follows the default device until another device is chosen in the options.
		const string &deviceName= DeviceChoiceLost ? string() : ClientCfg.SoundDevice;
		UAudioMixer::CInitInfo	initInfo;
		initInfo.MaxTrack= ClientCfg.MaxTrack;
		initInfo.EnableReverb= ClientCfg.UseEax;
		initInfo.EnableOcclusionObstruction= ClientCfg.UseEax;
		initInfo.UseADPCM= ClientCfg.UseADPCM;
		initInfo.ForceSoftware= ClientCfg.SoundForceSoftwareBuffer;
		initInfo.ManualRolloff= true;
		initInfo.Hrtf= ClientCfg.UseHrtf;
		initInfo.AutoLoadSample= false;
		if(openInBackground)
		{
			_DeviceOpenedTime= 0;
			_AudioMixer->startInit(driverName, deviceName, initInfo);
			_Starting= true;
			_StartingSince= CTime::getLocalTime();
			_StartingTold= false;
			return;
		}
		_AudioMixer->initDriver(driverName);
		logDevices();
		_AudioMixer->initDevice(deviceName, initInfo, progressCallBack);
		finishInit(deviceName);
/*	}
	catch(const Exception &e)
	{
		nlwarning( "Error: %s", e.what() );
	}
*/
} // init //

//---------------------------------------------------
void CSoundManager::logDevices()
{
	std::vector<std::string>	devices;
	_AudioMixer->getDevices(devices);
	uint	numNamedDevices= 0;
	for(uint i=0; i<devices.size(); i++)
	{
		if(!devices[i].empty())
		{
			nlinfo("SND: sound device '%s'", devices[i].c_str());
			numNamedDevices++;
		}
	}
	if(numNamedDevices==0)
		nlinfo("SND: the sound driver lists no device by name, it only opens its default device ('SoundDevice' must be empty)");
	if(!ClientCfg.SoundDevice.empty())
		nlinfo("SND: the sound device asked by 'SoundDevice' is '%s'", ClientCfg.SoundDevice.c_str());
}

//---------------------------------------------------
void CSoundManager::finishInit(const std::string &deviceName)
{
	// get the controller group for effects, first: a volume change needs them also when the rest throws
	_GroupControllerEffects = _AudioMixer->getGroupController("sound:effects");
	_GroupControllerEffectsGame = _AudioMixer->getGroupController("sound:effects:game");

	DeviceChoiceChanged= false;
	_DeviceOpenedTime= _AudioMixer->getCurrentDriver() != UAudioMixer::NumDrivers ? CTime::getLocalTime() : 0;
	// a device that did not open in the background left no driver: it was not replaced by the default one
	if(!deviceName.empty() && _AudioMixer->getCurrentDriver() != UAudioMixer::NumDrivers && !_AudioMixer->isDeviceChosen())
	{
		DeviceChoiceLost= true;
		// the player is told once for a name that the default device plays in its place. The start of the client tries twice.
		if(s_SoundDeviceNotFoundTold!=deviceName)
		{
			s_SoundDeviceNotFoundTold= deviceName;
			string	text= CI18N::get("uiSoundDeviceDefaultUsed");
			strFindReplace(text, "%device", deviceName);
			// the system info window shows it, at once in game and else when the game interface starts
			CInterfaceManager::getInstance()->displaySystemInfo(text, "SYS");
		}
	}
	else if(!deviceName.empty())
	{
		// the device is open: a later failure with the same name is told again
		s_SoundDeviceNotFoundTold.clear();
	}
/*	int nbVoice = _AudioMixer->getPolyphony();
	_AudioMixer->setPriorityReserve(HighPri, max(1, nbVoice /2));
	nbVoice -= nbVoice /2;
	_AudioMixer->setPriorityReserve(MidPri, max(1, nbVoice /2));
	nbVoice -= nbVoice /2;
	_AudioMixer->setPriorityReserve(LowPri, max(1, nbVoice /2));
*/
	// when they are only 1 track available, enter in limiting mode.
	_AudioMixer->setLowWaterMark(1);

	// the sound animations play with this mixer; before the first load of the game there are none
	if (CSoundAnimManager::instance())
		CSoundAnimManager::instance()->setMixer(_AudioMixer);

	// restore the volume
	SoundMngr->setSFXVolume(ClientCfg.SoundSFXVolume);
	SoundMngr->setGameMusicVolume(ClientCfg.SoundGameMusicVolume);
	// a new mixer starts unfaded: give it the fade the game is in
	_AudioMixer->fadeGameSound(_FadeGameMusicVolume, _GroupControllerEffectsGame, _FadeSFXVolume, 0);

	// Init clustered sound system
	_AudioMixer->initClusteredSound(Scene, 0.01f, 100.0f, PORTAL_INTERPOLATE);

	// Init the background flags;
	for (uint i=0; i<NLSOUND::UAudioMixer::TBackgroundFlags::NB_BACKGROUND_FLAGS; ++i)
		_BackgroundFlags.Flags[i] = false;
	_AudioMixer->setBackgroundFlags(_BackgroundFlags);

	/*
	 * Initialize listener's position
	 */
	CVector initpos ( 0.0f, 0.0f, 0.0f );
	//_AudioMixer->getListener()->setPos( initpos );
	_AudioMixer->setListenerPos(initpos);
	// the next listener update is given to the new mixer, also one dropped while its device opened
	_ListenerPosSet = false;
	_ListenerOrientationSet = false;

	/*
	 * Init the particule sound system
	 */
	// attach the sound from the particule system
	NL3D::UParticleSystemSound::setPSSound(_AudioMixer);

	//loadPositionedSounds();

	// Special option for DEV (easier to test when disabled)
	_AudioMixer->enableBackgroundMusicTimeConstraint(ClientCfg.EnableBackgroundMusicTimeConstraint);
}

//---------------------------------------------------
// getSoundName:
//---------------------------------------------------
/*bool CSoundManager::getSoundName( TSound sound, std::string &name, const CVector& pos ) const
{
	/// \todo Malkav: take ground type into account, and all the different sounds
	switch (sound)
	{
		case WALK:
		{
			//name = "walk";
			UGlobalPosition globalPos = GR->retrievePosition( pos );
			uint32 material = GR->getMaterial( globalPos );

		}
		break;

		case RUN:
			name = "run";
			break;

		case USER_WALK:
			name = "user_walk";
			break;

		case USER_RUN:
			name = "user_run";
			break;

		default:
			return false;
	}

	return true;

} // getSoundName //
*/



//---------------------------------------------------
// addSource :
// add a new source to the world, attached to the specified entity
// return 0 if creation failed, sound id if creation was successful
//---------------------------------------------------
/*uint32 CSoundManager::addSource( TSound sound, const NLMISC::CVector &position, bool play, bool loop, const CEntityId &parentId )
{
	static std::string name;
	static TSource source;

	uint32	retValue = 0;

	if ( ! getSoundName ( sound, name, position ) )
		return 0;

	USource *pSource = _AudioMixer->createSource( name );

	if ( pSource  != NULL )
	{
		pSource ->setPos( position );

		pSource ->setLooping( loop );

		if (play)
			pSource ->play();

		//create the TSource object
		source.sound = sound;
		source.pSource = pSource;

		// attach the source to the entity, if specified
		if (parentId != CEntityId::Unknown)
			_AttachedSources.insert( TMultiMapEntityToSource::value_type( parentId, source ) );

		// set source id
		retValue = _NextId;
		_Sources.insert( TMapIdToSource::value_type( _NextId, source ) );
		++_NextId;
	}
	else
	{
		nlwarning( "Sound '%s' not found", name );
	}

	return retValue;
} // addSource //
*/

//-----------------------------------------------
// spawn a new source to the world
// return false if creation failed, true if creation was successful
//-----------------------------------------------
bool CSoundManager::spawnSource(const NLMISC::TStringId &soundName, const NLMISC::CVector &position)
{
	// Create a source
	USource *pSource = _AudioMixer->createSource( soundName, true);

	// If the source is valid.
	if(pSource == nullptr)
	{
		nlwarning("Sound '%s' not found !", CStringMapper::unmap(soundName).c_str ());
		return false;
	}

	// Set the source position.
	pSource->setPos (position);
	pSource->play();

////nlinfo ("%.3f spawn source %p", (float)ryzomGetLocalTime ()/1000.0f, pSource);

	return true;

} // addSource //





//---------------------------------------------------
// getSounds :
//
//---------------------------------------------------
/*bool CSoundManager::getSounds( uint32 material, TMoveType moveType, bool soft, std::vector<string>& sounds )
{
	return _StepSounds.getSounds( material, moveType, soft, sounds );

} // getSounds //*/








//---------------------------------------------------
// setSoundForSource :
// set the sound associated to the specified source
//---------------------------------------------------
/*
bool CSoundManager::setSoundForSource( uint32 sourceId, TSound sound, const CVector& pos )
{
	// find the sound name
	static std::string soundName;
	soundName.clear();
	if ( ! getSoundName( sound , soundName, pos) )
		return false;

	TMapIdToSource::iterator it = _Sources.find( sourceId );
	if (it != _Sources.end() )
	{
		nlassert( (*it).second.pSource );

		// get the sound
		TSoundId soundId = _AudioMixer->getSoundId( soundName.c_str() );

		if (soundId != NULL)
		{
			(*it).second.pSource->setSound( soundId );
			(*it).second.sound = sound;
			nlinfo("sound has been set to %d",sound);
			return true;
		}
	}
	return false;
} // setSoundForSource //
*/



//---------------------------------------------------
// getSoundFromSource :
// get the sound type currently associated to a source
//---------------------------------------------------
/*CSoundManager::TSound	CSoundManager::getSoundFromSource( uint32 sourceId ) const
{
	TMapIdToSource::const_iterator it = _Sources.find( sourceId );
	if (it != _Sources.end() )
	{
		nlassert( (*it).second.pSource );

		return ( (*it).second.sound );
	}

	return NONE;
} // getSoundFromSource //
*/





//---------------------------------------------------
// loadPositionedSounds :
//
//---------------------------------------------------
/*void CSoundManager::loadPositionedSounds()
{
	nlstopex(("class CStepSounds is not used anymore"));
	// cst loader
	CSTLoader cstl;

	// build file format
	map<string,CSTLoader::TDataType> fileFormat;
	fileFormat.insert( make_pair( string( "sound name" ) , CSTLoader::STRING ));
	fileFormat.insert( make_pair( string( "x" ) , CSTLoader::FLOAT ));
	fileFormat.insert( make_pair( string( "y" ) , CSTLoader::FLOAT ));
	fileFormat.insert( make_pair( string( "z" ) , CSTLoader::FLOAT ));
	fileFormat.insert( make_pair( string( "loop" ) , CSTLoader::BOOL ));


	string str = CPath::lookup("positioned_sounds.txt", false);
	if(str.empty())
	{
		nlwarning ("cant load positioned_sounds");
		return;
	}

	// init loader
	cstl.init( str, fileFormat );

	// read the file
	while( cstl.readLine() )
	{
		string soundName;
		cstl.getStringValue( "sound name", soundName );

		CVector sourcePos;
		cstl.getValue( "x", sourcePos.x );
		cstl.getValue( "y", sourcePos.y );
		cstl.getValue( "z", sourcePos.z );

		bool loop;
		cstl.getBoolValue( "loop", loop );

		uint32 sourceId = addSource( soundName, sourcePos, false , loop );

		if(sourceId != 0)
		{
			_PositionedSounds.push_back( sourceId );
		}
		else
		{
			nlwarning ("positioned sound: can't find sound: '%s'", soundName.c_str());
		}
	}

	cstl.close();

} // chooseSoundOnMaterial //
*/



void CSoundManager::setFilterState(uint filterId, bool state)
{
	nlassert(filterId < NLSOUND::UAudioMixer::TBackgroundFlags::NB_BACKGROUND_FLAGS);
	_BackgroundFlags.Flags[filterId] = state;

	_AudioMixer->setBackgroundFlags(_BackgroundFlags);
}



// ***************************************************************************
void CSoundManager::update ()
{
	if (_Starting)
	{
		if (_AudioMixer->isStarting())
		{
			// a device that does not open keeps the sound off without a stall: the player is told once
			if (!_StartingTold && CTime::getLocalTime() - _StartingSince >= SoundOpenTellTime)
			{
				_StartingTold= true;
				nlwarning("SND: the sound device did not open within %u ms", (uint32)SoundOpenTellTime);
				CInterfaceManager::getInstance()->displaySystemInfo(CI18N::get("uiSoundDeviceNotResponding"), "SYS");
			}
			return;
		}
		_Starting= false;
		// the setup of a mixer made in reset(), which caught what it throws
		try
		{
			finishInit(DeviceChoiceLost ? string() : ClientCfg.SoundDevice);
			logDevices();
			// a MaxTrack changed while the device opened did not reach the mixer
			_AudioMixer->changeMaxTrack(ClientCfg.MaxTrack);
			// a mixer given up at the open is made again in the next frame: nothing loads into it
			if (_AudioMixer->getCurrentDriver() != UAudioMixer::NumDrivers)
			{
				reloadGameSounds();
				replayMusic();
			}
		}
		catch(const std::exception &e)
		{
			nlwarning("SND: the sound did not start: %s", e.what());
		}
		// the configuration window told no driver while the device opened
		updateDriversInUseConfigUI();
	}

	// Filters : day = 0, night = 1, morning = 2, Dusk = 3
	// update the filter state for day/night management.
	switch(LightCycleManager.getState())
	{
	case CLightCycleManager::Day:
		_BackgroundFlags.Flags[DAY] = true;
		_BackgroundFlags.Flags[NIGHT] = false;
		_BackgroundFlags.Flags[MORNING] = false;
		_BackgroundFlags.Flags[DUSK] = false;
		break;
	case CLightCycleManager::Night:
		_BackgroundFlags.Flags[DAY] = false;
		_BackgroundFlags.Flags[NIGHT] = true;
		_BackgroundFlags.Flags[MORNING] = false;
		_BackgroundFlags.Flags[DUSK] = false;
		break;
	case CLightCycleManager::DayToNight:
		_BackgroundFlags.Flags[DAY] = true;
		_BackgroundFlags.Flags[NIGHT] = false;
		_BackgroundFlags.Flags[MORNING] = true;
		_BackgroundFlags.Flags[DUSK] = false;
		break;
	case CLightCycleManager::NightToDay:
		_BackgroundFlags.Flags[DAY] = false;
		_BackgroundFlags.Flags[NIGHT] = false;
		_BackgroundFlags.Flags[MORNING] = false;
		_BackgroundFlags.Flags[DUSK] = true;
		break;
	case CLightCycleManager::StateUnknown:
		//nlwarning("Unknown light cycle state reached.");
		break;
	}

	// update the filter for season.
	EGSPD::CSeason::TSeason season = CurrSeason;
	switch(season)
	{
	case EGSPD::CSeason::Spring:
		_BackgroundFlags.Flags[SPRING] = true;
		_BackgroundFlags.Flags[SUMMER] = false;
		_BackgroundFlags.Flags[AUTUMN] = false;
		_BackgroundFlags.Flags[WINTER] = false;
		break;
	case EGSPD::CSeason::Summer:
		_BackgroundFlags.Flags[SPRING] = false;
		_BackgroundFlags.Flags[SUMMER] = true;
		_BackgroundFlags.Flags[AUTUMN] = false;
		_BackgroundFlags.Flags[WINTER] = false;
		break;
	case EGSPD::CSeason::Autumn:
		_BackgroundFlags.Flags[SPRING] = false;
		_BackgroundFlags.Flags[SUMMER] = false;
		_BackgroundFlags.Flags[AUTUMN] = true;
		_BackgroundFlags.Flags[WINTER] = false;
		break;
	case EGSPD::CSeason::Winter:
		_BackgroundFlags.Flags[SPRING] = false;
		_BackgroundFlags.Flags[SUMMER] = false;
		_BackgroundFlags.Flags[AUTUMN] = false;
		_BackgroundFlags.Flags[WINTER] = true;
		break;
	default:
		//nlwarning("Updating unknown season.");
		break;
	}
	// TODO : update the filter state for weather effet
	CWeatherState weatherState = WeatherManager.getCurrWeatherState();



	enum TWeatherSoundEnv
	{
		WSEMist = 0, // not used
		WSEFair1,
		WSEFair2,
		WSEFair3,
		WSEClouds,
		WSERain1,
		WSERain2,
		WSESnow1,
		WSEThunder1,
		WSEThunderSeve,
		WSEThunderSand1, // not used
		WSEThunderSand2, // not used
		WSEThunderSand3, // not used
		WSECount
	};

	// For each weather setup, gives the matching weather sound env to used, when there are precipitation or not
	class CWeatherSetupSoundEnv
	{
	public:
		NLMISC::TStringId		SetupName; // setup nem as found is the .weather_setup sheets
		TWeatherSoundEnv		Sound;
		CWeatherSetupSoundEnv(const char *setupName, TWeatherSoundEnv sound)
		{
			SetupName = NLMISC::CStringMapper::map(setupName);
			Sound = sound;
		}
	};

	// association between weather setup names & sound env
	static const CWeatherSetupSoundEnv weatherSoundLUT[] =
	{
		CWeatherSetupSoundEnv("fair1", WSEFair1),
		CWeatherSetupSoundEnv("fair2", WSEFair2),
		CWeatherSetupSoundEnv("fair3", WSEFair3),
		CWeatherSetupSoundEnv("wind1", WSEClouds),
		CWeatherSetupSoundEnv("humidity1", WSERain1),
		CWeatherSetupSoundEnv("humidity2", WSERain2),
		CWeatherSetupSoundEnv("clouds1", WSERain1),
		CWeatherSetupSoundEnv("clouds2", WSERain2),
		CWeatherSetupSoundEnv("thunderseve", WSEThunderSeve),
		CWeatherSetupSoundEnv("storm", WSEThunder1),
		CWeatherSetupSoundEnv("snow", WSESnow1),
	};

	const CWeatherSetupSoundEnv *weatherSetupSoundEnv = nullptr;
	for(uint k = 0; k < sizeof(weatherSoundLUT) / sizeof(weatherSoundLUT[0]); ++k)
	{
		if (weatherSoundLUT[k].SetupName == weatherState.BestSetupName)
		{
			weatherSetupSoundEnv = &weatherSoundLUT[k];
			break;
		}
	}

	// disable all weather setup sound flags except the current one
	for(uint k = 0; k < WSECount; ++k)
	{
		_BackgroundFlags.Flags[MIST+k] = false;
	}
	if (weatherSetupSoundEnv)
	{
		_BackgroundFlags.Flags[MIST + weatherSetupSoundEnv->Sound]  = true;
	}
	else
	{
		static bool bDisplayOnce = false;
		if (!bDisplayOnce)
		{
			nlinfo("The current weather setup '%s' is unknown !", CStringMapper::unmap(weatherState.BestSetupName).c_str());
			bDisplayOnce = true;
		}
	}

	// update the background flags in the mixer.
	_AudioMixer->setBackgroundFlags(_BackgroundFlags);

	// update background music enabling
	if(_EnableBackgroundMusicAtTime && CTime::getLocalTime()>_EnableBackgroundMusicAtTime)
	{
		setGameMusicMode(true);
	}

	// Special option for DEV (easier to test when disabled)
	_AudioMixer->enableBackgroundMusicTimeConstraint(ClientCfg.EnableBackgroundMusicTimeConstraint);

	// update game music volume because of event played or not
	updateEventAndGameMusicVolume();

	// update audio mixer
	_AudioMixer->update ();
}

// ***************************************************************************
void CSoundManager::updateAudioMixerOnly()
{
	if(!_AudioMixer)
		return;
	_AudioMixer->update ();
}

// ***************************************************************************
void CSoundManager::playBackgroundSound()
{
	_BackgroundSoundPlaying= true;
	_AudioMixer->playBackgroundSound();
}

// ***************************************************************************
void CSoundManager::stopBackgroundSound()
{
	_BackgroundSoundPlaying= false;
	_AudioMixer->stopBackgroundSound();
}

// ***************************************************************************
void		CSoundManager::playMusic(const string &fileName, uint xFadeTime, bool async, bool loop)
{
	if(fileName.empty())
	{
		stopMusic(xFadeTime);
	}
	else
	{
		if(_AudioMixer)
		{
			// disable before the background music (before is important else may have bug)
			setGameMusicMode(false);
			// play
			_AudioMixer->playMusic(fileName, xFadeTime, async, loop);
		}
	}
}

// ***************************************************************************
void		CSoundManager::stopMusic(uint xFadeTime)
{
	if(_AudioMixer)
	{
		// stop the music
		_AudioMixer->stopMusic(xFadeTime);
		// and reenable the background music system. after a delay if xFadeTime
		if(xFadeTime>0)
		{
			// enable background music later
			_EnableBackgroundMusicAtTime= CTime::getLocalTime()+xFadeTime;
		}
		else
		{
			// else enable now
			setGameMusicMode(true);
		}
	}
}

// ***************************************************************************
void		CSoundManager::playEventMusic(const string &fileName, uint xFadeTime, bool loop)
{
	// if event music not enabled (mp3 player), abort
	if(!_EventMusicEnabled)
		return;

	if(fileName.empty())
	{
		stopEventMusic("", xFadeTime);
	}
	else
	{
		if(_AudioMixer)
		{
			// if the music is not already currently playing (with same loop state), or could not be played
			if(_EventMusicPlayed.empty() || nlstricmp(fileName, _EventMusicPlayed)!=0 || loop!=_EventMusicLoop || _EventMusicFailed)
			{
				// play
				// a file that cannot be found fails at once, one that cannot be decoded once the fade out is over
				// a looping one waits for the mixer that opens its device
				// a mixer whose sound thread hung plays nothing: that is no failure of the music, the next one plays it
				_EventMusicFailed= !_Starting && !_AudioMixer->playEventMusic(fileName, xFadeTime, true, loop) && _AudioMixer->getCurrentDriver() != UAudioMixer::NumDrivers;
				_EventMusicPlayed= fileName;
				_EventMusicLoop= loop;
			}
		}
	}
}

// ***************************************************************************
void		CSoundManager::stopEventMusic(const string &fileName, uint xFadeTime)
{
	if(_AudioMixer)
	{
		// if the event music is the one currently played, or if empty fileName
		if(fileName.empty() || nlstricmp(_EventMusicPlayed,fileName)==0)
		{
			// stop the music
			_AudioMixer->stopEventMusic(xFadeTime);
			// music no more played
			_EventMusicPlayed.clear();
			_EventMusicFailed= false;
		}
	}
}

// ***************************************************************************
bool		CSoundManager::playUserMusic(const string &fileName, bool loop, uint32 startPosition, bool paused)
{
	if(!_AudioMixer)
		return false;
	_UserMusicFile= fileName;
	_UserMusicLoop= loop;
	_UserMusicPaused= paused;
	// the mixer that opens its device plays it once the device is open
	if(_Starting)
	{
		_UserMusicPosition= startPosition;
		_UserMusicActive= true;
		return true;
	}
	_UserMusicActive= _AudioMixer->playUserMusic(fileName, loop, startPosition, paused);
	return _UserMusicActive;
}

// ***************************************************************************
void		CSoundManager::stopUserMusic()
{
	_UserMusicActive= false;
	if(_AudioMixer)
		_AudioMixer->stopUserMusic();
}

// ***************************************************************************
void		CSoundManager::pauseUserMusic()
{
	_UserMusicPaused= true;
	if(_AudioMixer)
		_AudioMixer->pauseUserMusic();
}

// ***************************************************************************
void		CSoundManager::resumeUserMusic()
{
	_UserMusicPaused= false;
	if(_AudioMixer)
		_AudioMixer->resumeUserMusic();
}

// ***************************************************************************
bool		CSoundManager::hasUserMusicPlayed()
{
	// a song that ended before the mixer was made again had played
	return _AudioMixer && (_Starting || _AudioMixer->hasUserMusicPlayed());
}

// ***************************************************************************
bool		CSoundManager::getUserMusicPosition(uint32 &position)
{
	if (!_AudioMixer || !_UserMusicActive)
		return false;
	if (_Starting)
	{
		position= _UserMusicPosition;
		return true;
	}
	// the position first: its query brings the end of a song that ended meanwhile
	position= _AudioMixer->getUserMusicPosition();
	return !_AudioMixer->isUserMusicEnded();
}

// ***************************************************************************
bool		CSoundManager::isUserMusicEnded()
{
	if(_Starting)
		return !_UserMusicActive;
	if(_AudioMixer)
		return _AudioMixer->isUserMusicEnded();
	return true;
}

// ***************************************************************************
void		CSoundManager::setGameMusicVolume(float val)
{
	clamp(val,0.f,1.f);
	_GameMusicVolume= val;
	updateVolume();
}

// ***************************************************************************
void		CSoundManager::setUserMusicVolume(float val)
{
	clamp(val,0.f,1.f);
	_UserMusicVolume= val;
	updateVolume();
}

// ***************************************************************************
void		CSoundManager::setSFXVolume(float val)
{
	clamp(val,0.f,1.f);
	_SFXVolume= val;
	updateVolume();
}

// ***************************************************************************
void		CSoundManager::setGameMusicMode(bool enableBackground)
{
	// update background music state
	_EnableBackgroundMusicAtTime= 0;
	_AudioMixer->enableBackgroundMusic(enableBackground);
	// event music enabled if the background music is also enabled
	_EventMusicEnabled= enableBackground;
	// stop any event music if disabled
	if(!_EventMusicEnabled)
		stopEventMusic("", 500);
	// update music volume state
	updateVolume();
}

// ***************************************************************************
void		CSoundManager::updateVolume()
{
	// a mixer that opens its device has no group controllers yet: the init gives it the volumes
	if(_AudioMixer && !_Starting)
	{
		// The mixer applies the game fade and the ducks on top of these volumes
		_AudioMixer->setMusicVolume(_GameMusicVolume);
		// User music volume (mp3 player) is not affected by fadein/fadeout
		_AudioMixer->setUserMusicVolume(_UserMusicVolume);

		// The event music volume get the game music volume, but is not faded (want music during teleport)
		_AudioMixer->setEventMusicVolume(_GameMusicVolume);

		// update sfx volume; the game fade of "sound:effects:game" is the mixer's
		_GroupControllerEffects->setGain(_SFXVolume);
	}
}

// ***************************************************************************
void		CSoundManager::fadeInGameSound(sint32 timeFadeMs)
{
	// if already at max, noop
	if(_FadeGameMusicVolume==1.f && _FadeSFXVolume==1.f)
		return;

	fadeGameSound(true, timeFadeMs);
}

// ***************************************************************************
void		CSoundManager::fadeOutGameSound(sint32 timeFadeMs)
{
	// if already at 0, noop
	if(_FadeGameMusicVolume==0.f && _FadeSFXVolume==0.f)
		return;

	fadeGameSound(false, timeFadeMs);
}

// ***************************************************************************
void		CSoundManager::fadeGameSound(bool fadeIn, sint32 timeFadeMs)
{
	// The mixer ramps the fade; the callers rely on it being done when this returns
	float target= fadeIn ? 1.f : 0.f;
	if(timeFadeMs < 0)
		timeFadeMs= 0;
	uint32 fadeId= _AudioMixer->fadeGameSound(target, _GroupControllerEffectsGame, target, (uint)timeFadeMs);
	_FadeGameMusicVolume= target;
	_FadeSFXVolume= target;
	if(timeFadeMs == 0)
		return;

	// Bounded: a mixer that stopped ramping must not hold the caller
	TTime	startTime= CTime::getLocalTime();
	for(;;)
	{
		update();
		float music, sfx;
		// a mixer that opened its device meanwhile got the fade again, under a later id
		if(_AudioMixer->getGameFade(music, sfx) >= fadeId && music == target && sfx == target)
			break;
		// also a clock that went back ends the wait, as timeGetTime does once it wraps
		TTime	now= CTime::getLocalTime();
		if(now < startTime || now - startTime >= timeFadeMs + SoundFadeOverrun)
		{
			nlwarning("The game sound fade did not end in %d ms", timeFadeMs + (sint32)SoundFadeOverrun);
			break;
		}
		nlSleep(1);
	}
}

// ***************************************************************************
void		CSoundManager::setupFadeSound(float sfxFade, float musicFade)
{
	clamp(sfxFade, 0.f, 1.f);
	clamp(musicFade, 0.f, 1.f);
	_FadeGameMusicVolume= musicFade;
	_FadeSFXVolume= sfxFade;
	if(_AudioMixer)
		_AudioMixer->fadeGameSound(musicFade, _GroupControllerEffectsGame, sfxFade, 0);
}

// ***************************************************************************
void		CSoundManager::updateEventAndGameMusicVolume()
{
	// a looping event music only ends when it could not be played (missing or broken file)
	if(!_EventMusicPlayed.empty() && _EventMusicLoop && !_EventMusicFailed && _AudioMixer && _AudioMixer->isEventMusicEnded()
		&& _AudioMixer->getCurrentDriver() != UAudioMixer::NumDrivers)
		_EventMusicFailed= true;

	// update event music played state if not looping
	if(!_EventMusicPlayed.empty() && !_EventMusicLoop)
	{
		if(!_AudioMixer)
			_EventMusicPlayed.clear();
		else
		{
			if(_AudioMixer->isEventMusicEnded())
				_EventMusicPlayed.clear();
		}
	}
}


//---------------------------------------------------
// CStepSounds :
//
//---------------------------------------------------
/*CStepSounds::CStepSounds()
{
	nlstopex(("class CStepSounds is not used anymore"));
	//init( CPath::lookup("materials_for_step_sounds.txt", false).c_str() );

} // CStepSounds //
*/

//---------------------------------------------------
// init :
//
//---------------------------------------------------
/*void CStepSounds::init( const char * fileName )
{
	nlstopex(("class CStepSounds is not used anymore"));
	if(fileName==NULL || strlen(fileName)==0 || fileName[0]=='\0')
	{
		nlwarning ("can't load step sound because no material step file");
		return;
	}

	// get all the materials used for step sounds
	list<uint32> materials;
	try
	{
		CConfigFile cf;
		cf.load( fileName );

		CConfigFile::CVar &cvMaterials = cf.getVar("Materials");
		for(sint i = 0; i < cvMaterials.size(); i++)
		{
			materials.push_back( cvMaterials.asInt(i) );
		}
	}
	catch (const EConfigFile &e)
	{
		nlerror("Problem in the file %s : %s", fileName,e.what ());
	}

	// load all sounds for each of these material
	list<uint32>::const_iterator itMaterials;
	for( itMaterials = materials.begin(); itMaterials != materials.end(); ++itMaterials )
	{
		CMaterialStepSounds materialStepSounds;
		materialStepSounds.load( CPath::lookup(string("sndmat_") + toString(*itMaterials) + string(".txt")) );
		_StepSoundsByMaterial.insert( make_pair(*itMaterials,materialStepSounds) );
	}

} // init //*/



//---------------------------------------------------
// getSounds :
//
//---------------------------------------------------
/*bool CStepSounds::getSounds( uint32 material, TMoveType moveType, bool soft, std::vector<string>& sounds )
{
	nlstopex(("class CStepSounds is not used anymore"));
	map<uint32,CMaterialStepSounds>::iterator itMatSounds = _StepSoundsByMaterial.find( material );
	if( itMatSounds == _StepSoundsByMaterial.end() )
	{
		return false;
	}
	else
	{
		return (*itMatSounds).second.getSounds( moveType, soft, sounds );
	}

} // getSounds //*/


//---------------------------------------------------
// readVar :
//
//---------------------------------------------------
/*void CMaterialStepSounds::readVar( CConfigFile& cf, TMoveType moveType, bool soft, char * varName )
{
	try
	{
		vector<string> sounds;
		CConfigFile::CVar &cvSounds = cf.getVar( varName );
		for(sint i = 0; i < cvSounds.size(); i++)
		{
			sounds.push_back( cvSounds.asString(i) );
		}
		_Sounds.insert( make_pair( make_pair(moveType,soft), sounds) );
	}
	catch (const EConfigFile &e)
	{
		nlwarning("Problem in the sounds by material config file : %s", e.what ());
	}

} // readVar //
*/


//---------------------------------------------------
// load :
//
//---------------------------------------------------
/*void CMaterialStepSounds::load( string fileName )
{
	CConfigFile cf;
	cf.load(CPath::lookup(fileName.c_str()));

	// walk soft sounds
	readVar(cf,WALK,true,"walk_sounds_soft");
	// walk hard sounds
	readVar(cf,WALK,false,"walk_sounds_hard");
	// run soft sounds
	readVar(cf,RUN,true,"run_sounds_soft");
	// run hard sounds
	readVar(cf,RUN,false,"run_sounds_hard");


	// user walk soft sounds
	readVar(cf,USER_WALK,true,"user_walk_sounds_soft");
	// user walk hard sounds
	readVar(cf,USER_WALK,false,"user_walk_sounds_hard");
	// user run soft sounds
	readVar(cf,USER_RUN,true,"user_run_sounds_soft");
	// user run hard sounds
	readVar(cf,USER_RUN,false,"user_run_sounds_hard");

} // load //
*/

/*//---------------------------------------------------
// getSounds :
//
//---------------------------------------------------
bool CMaterialStepSounds::getSounds( TMoveType moveType, bool soft, vector<string>& sounds )
{
	map<pair<TMoveType,bool>,vector<string> >::iterator itSounds = _Sounds.find( make_pair(moveType,soft) );
	if( itSounds == _Sounds.end() )
	{
		return false;
	}

	uint i;
	uint sz = (*itSounds).second.size();
	sounds.clear();
	sounds.resize( sz );
	for( i=0; i < sz; i++ )
	{
		sounds[i] = (*itSounds).second[i];
	}

	return true;

} // getSounds //*/
