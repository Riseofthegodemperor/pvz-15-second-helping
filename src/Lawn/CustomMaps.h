#pragma once

// =====================================================================================
//  PvZ 1.5 Custom Maps (Bubba, v2.16): the CUSTOM MAPS button in the More menu.
//   - Map Editor: a Sandbox lawn that starts as all Dirt, with the Sandbox bar (facing,
//     hypno, Zombies/Hazards) and the Plants/Upgrades/Items/Tiles tabs. Everything placed
//     stays still. WAVES edits which zombies come in each wave; SETTINGS has the name, lawn,
//     starting sun, conveyor belt (and its plants), falling sun, lawn mowers and seed slots;
//     SAVE writes the map to <save folder>/userdata/pvz15_maps/<name>.txt.
//   - Map Player: pick a saved map and play it as a real level (a challenge,
//     CHALLENGE_CUSTOM_MAP, on Adventure level 4/14/24/34/44 depending on the lawn).
// =====================================================================================

#include "../ConstEnums.h"
#include "../SexyAppFramework/misc/KeyCodes.h"
#include <string>
#include <vector>

class Board;
class LawnApp;
struct PvzpWeightedArray;
namespace Sexy { class Graphics; }

struct CustomMapPlant
{
    int     mSeed = 0;          // what to plant (Mega Gatling, Sky Pot, Primal plants: their own seed type)
    int     mImitater = -1;
    int     mCol = 0, mRow = 0;
    int     mFusion = -1;       // Mega Gatling fusion
    int     mFlags = 0;         // PLANTFLAG_*
};

struct CustomMapZombie
{
    int     mType = 0;
    int     mRow = 0;
    int     mX = 0;
    int     mFlags = 0;         // ZOMBIEFLAG_*
};

struct CustomMapItem
{
    int     mType = 0;          // GridItemType
    int     mCol = 0, mRow = 0;
    int     mState = 0;
    int     mPotType = 0;
    int     mSeed = -1;
    int     mZombie = -1;
};

struct CustomMap
{
    std::string                     mName = "My Map";
    std::string                     mFile;              // file it was loaded from / saved to (empty: never saved)
    int                             mLawn = 0;          // Sandbox map number (Day, Night, Pool, Fog, Roof, Moon, Sky, Marsh, Wall)
    int                             mSun = 150;
    bool                            mConveyor = false;
    bool                            mSkySun = true;     // sun falls from the sky (day lawns)
    bool                            mMowers = true;
    int                             mSlots = 0;         // seed slots, 0 = the player's own
    int                             mWeather = 0;       // v2.19: WEATHER_* (Cheats.h)
    int                             mMode = 0;          // v2.69: MAP_MODE_* game mode (kMapModes in CustomMaps.cpp)
    std::vector<int>                mBelt;              // conveyor belt plants
    std::vector<std::vector<int>>   mTiles;             // per tile (col * 6 + row): the TILES tools to apply
    std::vector<CustomMapPlant>     mPlants;
    std::vector<CustomMapZombie>    mZombies;
    std::vector<CustomMapItem>      mItems;
    std::vector<std::vector<int>>   mWaves;             // zombie types per wave
};

// ---- State ----------------------------------------------------------------------------
bool                CustomMaps_EditorActive();          // the Sandbox is the Map Editor right now
bool                CustomMaps_IsPlaying();             // a custom map is being played
bool                CustomMaps_Rule(int theGameMode);   // v2.69: the map being played uses this mini-game's rules
int                 CustomMaps_PlayGameMode();          // v2.69: the GameMode a map is played in (I, Zombie needs its own)
int                 CustomMaps_IZombieLine();           // v2.69: the I, Zombie red line column on a map, 0 if not one
int                 CustomMaps_PlayingLawn();           // its Sandbox map number
CustomMap&          CustomMaps_EditMap();
CustomMap&          CustomMaps_PlayMap();
void                CustomMaps_SetEditor(bool theOn);
void                CustomMaps_SetPlaying(bool theOn);
CustomMap           CustomMaps_NewMap();
std::vector<std::string> CustomMaps_List();             // saved map names, A-Z
bool                CustomMaps_Load(const std::string& theName, CustomMap& theMap);
bool                CustomMaps_Save(CustomMap& theMap);
void                CustomMaps_Delete(const std::string& theName);
int                 CustomMaps_LevelForLawn(int theLawn);

// ---- Board ----------------------------------------------------------------------------
void                CustomMaps_Capture(Board* theBoard, CustomMap& theMap);             // the lawn -> the map
void                CustomMaps_ApplyLawn(Board* theBoard, const CustomMap& theMap);     // tiles, items, plants (not zombies)
void                CustomMaps_ApplyZombies(Board* theBoard, const CustomMap& theMap);
void                CustomMaps_OnInitLevel(Board* theBoard);                            // a custom map level was just set up
void                CustomMaps_UpdatePlaying(Board* theBoard);                          // its zombies arrive when play starts
void                CustomMaps_OverrideWaves(Board* theBoard);
bool                CustomMaps_EditorFrozen(void* theObject);                           // skip this plant/zombie/shot's update (editor or Shift+F6)
bool                CustomMaps_LawnStill();                                             // the editor, or the Sandbox frozen with Shift+F6
void                CustomMaps_PruneFrozen(Board* theBoard);                            // forget plants/zombies/shots that are gone
void                CustomMaps_ClearFrozen();
int                 CustomMaps_PlayingWeather();
bool                CustomMaps_HasConveyor();
int                 CustomMaps_ConveyorSeeds(PvzpWeightedArray* theArray, int theMax);
bool                CustomMaps_NoSkySun();
bool                CustomMaps_NoMowers();
int                 CustomMaps_SeedSlots();

// ---- Map Editor UI (drawn and clicked from the Sandbox, Cheats.cpp) -------------------
void                CustomMaps_DrawEditor(Board* theBoard, Sexy::Graphics* g);
bool                CustomMaps_EditorMouseDown(Board* theBoard, int x, int y, int theClickCount);
bool                CustomMaps_EditorWheel(Board* theBoard, int theDelta);
bool                CustomMaps_EditorKeyDown(Board* theBoard, Sexy::KeyCode theKey);
bool                CustomMaps_KeyChar(Board* theBoard, char theChar);
void                CustomMaps_UpdateEditor(Board* theBoard);
bool                CustomMaps_PanelOpen();                             // the WAVES or SETTINGS panel covers the lawn
void                CustomMaps_SaveOnLeave(Board* theBoard);            // a saved map keeps what was done since
