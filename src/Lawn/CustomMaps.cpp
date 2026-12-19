// PvZ 1.5: Custom Maps, the Map Editor and Map Player (see CustomMaps.h)
#include "CustomMaps.h"
#include "Challenge.h"   // PvZ 1.5 (v2.69): IZombieSetupPlant
#include "Board.h"
#include "Plant.h"
#include "Zombie.h"
#include "GridItem.h"
#include "Projectile.h"
#include "Cheats.h"
#include "DinoMarsh.h"
#include "SandboxTiles.h"
#include "Badges.h"   // v2.24
#include "../LawnApp.h"
#include "../Resources.h"
#include "../GameConstants.h"
#include "../PvzpLib/PvzpCommon.h"
#include "../PvzpLib/PvzpFoley.h"
#include "../PvzpLib/Reanimator.h"
#include "System/ReanimationLawn.h"
#include "graphics/Graphics.h"
#include "graphics/Font.h"
#include "widget/WidgetManager.h"
#include "FileSystem.h"
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <format>
#include <sstream>
#include <unordered_set>

using namespace Sexy;

enum { PF_BACKWARD = 1, PF_HYPNO = 2, PF_CARDBOARD = 4 };
enum
{
    ZF_HYPNO = 1, ZF_FLIP = 2, ZF_JETPACK = 4, ZF_INVISIBLE = 8, ZF_PLANTFOOD = 16, ZF_TINY = 32,
    ZF_CLOAK = 64, ZF_ATTACKER = 128, ZF_CARRIER = 256, ZF_DRAGON = 512, ZF_BULLY = 1024
};

static const int MAP_COLS = MAX_GRID_SIZE_X;
static const int MAP_ROWS = MAX_GRID_SIZE_Y;
static const int MAX_MAP_WAVES = 50;
static const int MAX_WAVE_ZOMBIES = MAX_ZOMBIES_IN_WAVE;

static CustomMap gEdit;
static CustomMap gPlay;
static bool gEditor = false;
static bool gPlaying = false;
static Board* gPlayBoard = nullptr;
static bool gZombiesPlaced = false;
static std::unordered_set<void*> gUpdatedOnce;   // editor: each plant/zombie gets one update, then stands still

// ---- State ---------------------------------------------------------------------------------

bool CustomMaps_EditorActive()          { return gEditor && Cheats_IsSandbox(); }
bool CustomMaps_IsPlaying()             { return gPlaying; }
int  CustomMaps_PlayingLawn()           { return gPlay.mLawn; }
CustomMap& CustomMaps_EditMap()         { return gEdit; }
CustomMap& CustomMaps_PlayMap()         { return gPlay; }

static int gPanel = 0;
enum { PANEL_NONE, PANEL_WAVES, PANEL_SETTINGS, PANEL_BELT };
static int gWave = 0;
static int gWaveScroll = 0;
static bool gNameFocus = false;
static int gFlash = 0;
static std::string gFlashText;
static int gAutosave = 0;

void CustomMaps_SetEditor(bool theOn)
{
    gEditor = theOn;
    gUpdatedOnce.clear();
    gPanel = PANEL_NONE;
    gNameFocus = false;
    gFlash = 0;
    gAutosave = 0;
}

// v2.69: game modes a map can be played in. I, Zombie is played as the real I, Zombie 9 game mode (its seed bank,
// brains, no waves); the others keep the Adventure game mode and switch on the mini-game's own rules (CustomMaps_Rule).
struct MapModeDef { const char* mName; GameMode mGameMode; };
static const MapModeDef kMapModes[] = {
    { "NORMAL",                     GameMode::GAMEMODE_ADVENTURE },
    { "I, ZOMBIE",                  GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_9 },
    { "COLUMN LIKE YOU SEE 'EM",    GameMode::GAMEMODE_CHALLENGE_COLUMN },
    { "INVISI-GHOUL",               GameMode::GAMEMODE_CHALLENGE_INVISIGHOUL },
    { "ZOMBIE NIMBLE ZOMBIE QUICK", GameMode::GAMEMODE_CHALLENGE_SPEED },
    { "HIGH GRAVITY",               GameMode::GAMEMODE_CHALLENGE_HIGH_GRAVITY },
    { "BIG TIME",                   GameMode::GAMEMODE_CHALLENGE_BIG_TIME },
    { "SUNNY DAY",                  GameMode::GAMEMODE_CHALLENGE_SUNNY_DAY },
};
static const int NUM_MAP_MODES = static_cast<int>(std::size(kMapModes));

bool CustomMaps_Rule(int theGameMode)
{
    return gPlaying && theGameMode != GameMode::GAMEMODE_ADVENTURE && gPlay.mMode > 0 && gPlay.mMode < NUM_MAP_MODES &&
        kMapModes[gPlay.mMode].mGameMode == theGameMode;
}

int CustomMaps_PlayGameMode()
{
    return CustomMaps_Rule(GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_9) ? GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_9 : GameMode::GAMEMODE_ADVENTURE;
}

int CustomMaps_IZombieLine()
{
    if (!CustomMaps_Rule(GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_9))
        return 0;
    int aLast = -1;   // the line goes just right of the map's plants
    for (const CustomMapPlant& p : gPlay.mPlants)
        aLast = std::max(aLast, p.mCol);
    return aLast < 0 ? 6 : std::clamp(aLast + 1, 1, 8);
}

void CustomMaps_SetPlaying(bool theOn)
{
    gPlaying = theOn;
    gPlayBoard = nullptr;
    gZombiesPlaced = false;
}

int CustomMaps_LevelForLawn(int theLawn)
{
    // Adventure level the map is played on: a normal level of that world (no mini-game rules)
    static const int kLevels[] = { 4, 14, 24, 34, 44, 44, 4, 4, 4, 44 };   // v2.36: Snow Roof on a roof level
    return kLevels[std::clamp(theLawn, 0, static_cast<int>(std::size(kLevels)) - 1)];
}

CustomMap CustomMaps_NewMap()
{
    CustomMap aMap;
    aMap.mTiles.assign(MAP_COLS * MAP_ROWS, {});
    for (std::vector<int>& aTile : aMap.mTiles)
        aTile.push_back(TILE_TOOL_DIRT);   // a blank map is all dirt: paint the lawn with the TILES tab
    for (int w = 0; w < 10; w++)
    {
        std::vector<int> aWave;
        if (w == 9)
            aWave = { ZombieType::ZOMBIE_FLAG, ZombieType::ZOMBIE_NORMAL, ZombieType::ZOMBIE_NORMAL, ZombieType::ZOMBIE_NORMAL,
                      ZombieType::ZOMBIE_TRAFFIC_CONE, ZombieType::ZOMBIE_TRAFFIC_CONE, ZombieType::ZOMBIE_PAIL };
        else
        {
            for (int i = 0; i < 1 + w / 2; i++)
                aWave.push_back(ZombieType::ZOMBIE_NORMAL);
            if (w >= 4)
                aWave.push_back(ZombieType::ZOMBIE_TRAFFIC_CONE);
        }
        aMap.mWaves.push_back(aWave);
    }
    aMap.mBelt = { SeedType::SEED_PEASHOOTER, SeedType::SEED_WALLNUT, SeedType::SEED_CHERRYBOMB, SeedType::SEED_REPEATER };
    return aMap;
}

// ---- Files ---------------------------------------------------------------------------------

static std::filesystem::path ToPath(const std::string& theUtf8)
{
    return std::filesystem::path(std::u8string(theUtf8.begin(), theUtf8.end()));
}

static std::string MapsFolder()
{
    return GetAppDataPath("userdata/pvz15_maps");
}

static std::string SafeFileName(const std::string& theName)
{
    std::string aOut;
    for (char c : theName)
    {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' || c == '-' || c == '_')
            aOut += c;
        else
            aOut += '_';
    }
    while (!aOut.empty() && aOut.back() == ' ')
        aOut.pop_back();
    while (!aOut.empty() && aOut.front() == ' ')
        aOut.erase(aOut.begin());
    return aOut.empty() ? "map" : aOut;
}

std::vector<std::string> CustomMaps_List()
{
    std::vector<std::string> aNames;
    std::error_code aError;
    std::filesystem::path aDir = ToPath(MapsFolder());
    if (!std::filesystem::is_directory(aDir, aError))
        return aNames;
    for (const auto& aEntry : std::filesystem::directory_iterator(aDir, aError))
    {
        if (!aEntry.is_regular_file(aError) || aEntry.path().extension() != ".txt")
            continue;
        std::u8string aStem = aEntry.path().stem().u8string();
        aNames.emplace_back(aStem.begin(), aStem.end());
    }
    std::sort(aNames.begin(), aNames.end(), [](const std::string& a, const std::string& b) {
        std::string aa = a, bb = b;
        std::transform(aa.begin(), aa.end(), aa.begin(), ::tolower);
        std::transform(bb.begin(), bb.end(), bb.begin(), ::tolower);
        return aa < bb;
    });
    return aNames;
}

bool CustomMaps_Load(const std::string& theName, CustomMap& theMap)
{
    std::string aFile = MapsFolder() + "/" + theName + ".txt";
    FILE* aFP = OpenDiskFile(ToPath(aFile), "rb");
    if (aFP == nullptr)
        return false;
    std::string aText;
    char aBuf[4096];
    size_t aRead;
    while ((aRead = fread(aBuf, 1, sizeof(aBuf), aFP)) > 0)
        aText.append(aBuf, aRead);
    fclose(aFP);

    CustomMap aMap;
    aMap.mTiles.assign(MAP_COLS * MAP_ROWS, {});
    aMap.mBelt.clear();
    aMap.mFile = theName;
    aMap.mName = theName;
    std::istringstream aLines(aText);
    std::string aLine;
    bool aValid = false;
    while (std::getline(aLines, aLine))
    {
        if (!aLine.empty() && aLine.back() == '\r')
            aLine.pop_back();
        std::istringstream aIn(aLine);
        std::string aKey;
        aIn >> aKey;
        if (aKey == "PVZ15MAP")
            aValid = true;
        else if (aKey == "NAME")
        {
            std::string aName;
            std::getline(aIn, aName);
            if (!aName.empty() && aName.front() == ' ')
                aName.erase(aName.begin());
            if (!aName.empty())
                aMap.mName = aName;
        }
        else if (aKey == "LAWN")      aIn >> aMap.mLawn;
        else if (aKey == "SUN")       aIn >> aMap.mSun;
        else if (aKey == "CONVEYOR")  { int v = 0; aIn >> v; aMap.mConveyor = v != 0; }
        else if (aKey == "SKYSUN")    { int v = 1; aIn >> v; aMap.mSkySun = v != 0; }
        else if (aKey == "MOWERS")    { int v = 1; aIn >> v; aMap.mMowers = v != 0; }
        else if (aKey == "SLOTS")     aIn >> aMap.mSlots;
        else if (aKey == "WEATHER")   aIn >> aMap.mWeather;
        else if (aKey == "MODE")      aIn >> aMap.mMode;   // v2.69
        else if (aKey == "BELT")      { int v; while (aIn >> v) if (v >= 0 && v < SeedType::NUM_SEED_TYPES) aMap.mBelt.push_back(v); }
        else if (aKey == "TILE")
        {
            int aCol = -1, aRow = -1, v;
            aIn >> aCol >> aRow;
            if (aCol < 0 || aCol >= MAP_COLS || aRow < 0 || aRow >= MAP_ROWS)
                continue;
            while (aIn >> v)
                if (v >= 0 && v < NUM_TILE_TOOLS)
                    aMap.mTiles[aCol * MAP_ROWS + aRow].push_back(v);
        }
        else if (aKey == "PLANT")
        {
            CustomMapPlant p;
            if (aIn >> p.mSeed >> p.mImitater >> p.mCol >> p.mRow >> p.mFusion >> p.mFlags)
                aMap.mPlants.push_back(p);
        }
        else if (aKey == "ZOMBIE")
        {
            CustomMapZombie z;
            if (aIn >> z.mType >> z.mRow >> z.mX >> z.mFlags)
                aMap.mZombies.push_back(z);
        }
        else if (aKey == "ITEM")
        {
            CustomMapItem i;
            if (aIn >> i.mType >> i.mCol >> i.mRow >> i.mState >> i.mPotType >> i.mSeed >> i.mZombie)
                aMap.mItems.push_back(i);
        }
        else if (aKey == "WAVE")
        {
            std::vector<int> aWave;
            int v;
            while (aIn >> v)
                if (v >= 0 && v < ZombieType::NUM_ZOMBIE_TYPES && static_cast<int>(aWave.size()) < MAX_WAVE_ZOMBIES)
                    aWave.push_back(v);
            if (static_cast<int>(aMap.mWaves.size()) < MAX_MAP_WAVES)
                aMap.mWaves.push_back(aWave);
        }
    }
    if (!aValid)
        return false;
    aMap.mLawn = std::clamp(aMap.mLawn, 0, 9);   // v2.69: 9 is the Snow Roof (was cut to 8)
    aMap.mMode = std::clamp(aMap.mMode, 0, NUM_MAP_MODES - 1);
    aMap.mSun = std::clamp(aMap.mSun, 0, 9990);
    aMap.mSlots = std::clamp(aMap.mSlots, 0, 10);
    aMap.mWeather = std::clamp(aMap.mWeather, 0, NUM_WEATHERS - 1);
    if (aMap.mWaves.empty())
        aMap.mWaves.push_back({ ZombieType::ZOMBIE_NORMAL });
    theMap = aMap;
    return true;
}

bool CustomMaps_Save(CustomMap& theMap)
{
    std::string aText = "PVZ15MAP 1\n";
    aText += "NAME " + theMap.mName + "\n";
    aText += std::format("LAWN {}\nSUN {}\nCONVEYOR {}\nSKYSUN {}\nMOWERS {}\nSLOTS {}\n", theMap.mLawn, theMap.mSun, theMap.mConveyor ? 1 : 0,
        theMap.mSkySun ? 1 : 0, theMap.mMowers ? 1 : 0, theMap.mSlots);
    aText += std::format("WEATHER {}\nMODE {}\n", theMap.mWeather, theMap.mMode);
    aText += "BELT";
    for (int aSeed : theMap.mBelt)
        aText += std::format(" {}", aSeed);
    aText += "\n";
    for (int c = 0; c < MAP_COLS; c++)
    {
        for (int r = 0; r < MAP_ROWS; r++)
        {
            size_t aIndex = c * MAP_ROWS + r;
            if (aIndex >= theMap.mTiles.size() || theMap.mTiles[aIndex].empty())
                continue;
            aText += std::format("TILE {} {}", c, r);
            for (int aTool : theMap.mTiles[aIndex])
                aText += std::format(" {}", aTool);
            aText += "\n";
        }
    }
    for (const CustomMapPlant& p : theMap.mPlants)
        aText += std::format("PLANT {} {} {} {} {} {}\n", p.mSeed, p.mImitater, p.mCol, p.mRow, p.mFusion, p.mFlags);
    for (const CustomMapZombie& z : theMap.mZombies)
        aText += std::format("ZOMBIE {} {} {} {}\n", z.mType, z.mRow, z.mX, z.mFlags);
    for (const CustomMapItem& i : theMap.mItems)
        aText += std::format("ITEM {} {} {} {} {} {} {}\n", i.mType, i.mCol, i.mRow, i.mState, i.mPotType, i.mSeed, i.mZombie);
    for (const std::vector<int>& aWave : theMap.mWaves)
    {
        aText += "WAVE";
        for (int aType : aWave)
            aText += std::format(" {}", aType);
        aText += "\n";
    }

    MkDir(GetAppDataPath("userdata"));
    MkDir(MapsFolder());
    std::string aName = SafeFileName(theMap.mName);
    if (!theMap.mFile.empty() && theMap.mFile != aName)
        EraseDiskFile(ToPath(MapsFolder() + "/" + theMap.mFile + ".txt"));   // renamed: don't leave the old one behind
    theMap.mFile = aName;
    bool aSaved = WriteDiskFile(ToPath(MapsFolder() + "/" + aName + ".txt"), aText.data(), aText.size());
    if (aSaved)
        Badges_Give(gLawnApp, BADGE_MAPMAKER);   // PvZ 1.5 (v2.24)
    return aSaved;
}

void CustomMaps_Delete(const std::string& theName)
{
    EraseDiskFile(ToPath(MapsFolder() + "/" + theName + ".txt"));
}

// ---- Lawn <-> map --------------------------------------------------------------------------

static bool IsBasePlant(SeedType theSeed)
{
    return theSeed == SeedType::SEED_LILYPAD || theSeed == SeedType::SEED_FLOWERPOT || theSeed == SeedType::SEED_SKY_POT;
}

void CustomMaps_Capture(Board* theBoard, CustomMap& theMap)
{
    theMap.mWeather = Cheats_SandboxWeather();   // v2.19: the weather set in the editor
    theMap.mTiles.assign(MAP_COLS * MAP_ROWS, {});
    for (int c = 0; c < MAP_COLS; c++)
        for (int r = 0; r < MAP_ROWS; r++)
            SandboxTiles_ToolsAt(c, r, theMap.mTiles[c * MAP_ROWS + r]);

    // pots and lily pads first, pumpkins last, so they stack the same way again
    theMap.mPlants.clear();
    for (int aPass = 0; aPass < 3; aPass++)
    {
        for (Plant* aPlant : theBoard->mPlants)
        {
            if (aPlant->mDead || aPlant->mSquished || aPlant->mPlantCol < 0 || aPlant->mRow < 0)
                continue;
            CustomMapPlant p;
            SeedType aSeed = aPlant->mSeedType;
            if (aPlant->mSkyPot)
                aSeed = SeedType::SEED_SKY_POT;
            else if (aPlant->mMegaGatling)
            {
                aSeed = SeedType::SEED_MEGA_GATLING;
                p.mFusion = static_cast<int>(aPlant->mMegaFusion);
            }
            else if (aPlant->mMegaFusion != SeedType::SEED_NONE && aPlant->mMegaFusion >= SeedType::SEED_SKYSHOOTER)
                aSeed = aPlant->mMegaFusion;   // Mega Threepeater, the Primal plants, Perfume-shroom, Mega Chomper
            int aWantPass = IsBasePlant(aSeed) ? 0 : aSeed == SeedType::SEED_PUMPKINSHELL ? 2 : 1;
            if (aWantPass != aPass)
                continue;
            p.mSeed = static_cast<int>(aSeed);
            p.mImitater = static_cast<int>(aPlant->mImitaterType);
            p.mCol = aPlant->mPlantCol;
            p.mRow = aPlant->mRow;
            p.mFlags = (aPlant->mSandboxBackward ? PF_BACKWARD : 0) | (aPlant->mSandboxHypno ? PF_HYPNO : 0) | (aPlant->mSandboxCardboard ? PF_CARDBOARD : 0);
            theMap.mPlants.push_back(p);
        }
    }

    theMap.mZombies.clear();
    for (Zombie* aZombie : theBoard->mZombies)
    {
        if (aZombie->mDead || aZombie->IsDeadOrDying() || aZombie->mSkyCarrierImp || aZombie->mRow < 0)
            continue;
        CustomMapZombie z;
        z.mType = static_cast<int>(aZombie->mZombieType);
        z.mRow = aZombie->mRow;
        z.mX = static_cast<int>(aZombie->mPosX) + 60;   // spawning takes the mouse x and steps back 60
        z.mFlags =
            (aZombie->mMindControlled ? ZF_HYPNO : 0) | (aZombie->mSandboxFlip ? ZF_FLIP : 0) |
            (aZombie->mSandboxJetpack && !aZombie->mSkyCarrier ? ZF_JETPACK : 0) | (aZombie->mSandboxInvisible ? ZF_INVISIBLE : 0) |
            (aZombie->mHasPlantFood ? ZF_PLANTFOOD : 0) | (aZombie->mScaleZombie < 1.0f ? ZF_TINY : 0) |
            (aZombie->mSkyCloakHP > 0 ? ZF_CLOAK : 0) | (aZombie->mSkyAttacker ? ZF_ATTACKER : 0) |
            (aZombie->mSkyCarrier ? ZF_CARRIER : 0) | (aZombie->mSkyDragon ? ZF_DRAGON : 0) | (aZombie->mJurassicBully ? ZF_BULLY : 0);
        theMap.mZombies.push_back(z);
    }

    theMap.mItems.clear();
    for (GridItem* aItem : theBoard->mGridItems)
    {
        if (aItem->mDead)
            continue;
        if (aItem->mGridItemType != GridItemType::GRIDITEM_GRAVESTONE && aItem->mGridItemType != GridItemType::GRIDITEM_SCARY_POT &&
            aItem->mGridItemType != GridItemType::GRIDITEM_LADDER)
            continue;
        CustomMapItem i;
        i.mType = static_cast<int>(aItem->mGridItemType);
        i.mCol = aItem->mGridX;
        i.mRow = aItem->mGridY;
        i.mState = static_cast<int>(aItem->mGridItemState);
        i.mPotType = static_cast<int>(aItem->mScaryPotType);
        i.mSeed = static_cast<int>(aItem->mSeedType);
        i.mZombie = static_cast<int>(aItem->mZombieType);
        theMap.mItems.push_back(i);
    }
}

void CustomMaps_ApplyLawn(Board* theBoard, const CustomMap& theMap)
{
    SandboxTiles_Reset();
    SandboxTiles_SetQuiet(true);
    for (int c = 0; c < MAP_COLS; c++)
    {
        for (int r = 0; r < MAP_ROWS; r++)
        {
            size_t aIndex = c * MAP_ROWS + r;
            if (aIndex < theMap.mTiles.size())
                for (int aTool : theMap.mTiles[aIndex])
                    SandboxTiles_Apply(theBoard, c, r, aTool);
        }
    }
    SandboxTiles_SetQuiet(false);

    for (const CustomMapItem& i : theMap.mItems)
    {
        if (i.mCol < 0 || i.mCol >= MAP_COLS || i.mRow < 0 || i.mRow >= MAP_ROWS || !theBoard->RowCanHaveZombies(i.mRow))
            continue;
        if (i.mType == GridItemType::GRIDITEM_GRAVESTONE)
        {
            if (!theBoard->GetGraveStoneAt(i.mCol, i.mRow))
                theBoard->AddAGraveStone(i.mCol, i.mRow);
        }
        else if (i.mType == GridItemType::GRIDITEM_LADDER)
        {
            if (!theBoard->GetLadderAt(i.mCol, i.mRow))
                theBoard->AddALadder(i.mCol, i.mRow);
        }
        else if (i.mType == GridItemType::GRIDITEM_SCARY_POT)
        {
            if (theBoard->GetScaryPotAt(i.mCol, i.mRow))
                continue;
            if (theBoard->IsPoolSquare(i.mCol, i.mRow))
                ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_TANGLEKELP, true);
            GridItem* aVase = theBoard->mGridItems.DataArrayAlloc();
            aVase->mGridItemType = GridItemType::GRIDITEM_SCARY_POT;
            aVase->mGridItemState = static_cast<GridItemState>(i.mState);
            aVase->mGridX = i.mCol;
            aVase->mGridY = i.mRow;
            aVase->mRenderOrder = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PLANT, i.mRow, 0);
            aVase->mScaryPotType = static_cast<ScaryPotType>(i.mPotType);
            aVase->mSeedType = static_cast<SeedType>(i.mSeed);
            aVase->mZombieType = static_cast<ZombieType>(i.mZombie);
        }
    }

    for (const CustomMapPlant& p : theMap.mPlants)
    {
        if (p.mCol < 0 || p.mCol >= MAP_COLS || p.mRow < 0 || p.mRow >= MAP_ROWS || p.mSeed < 0 || p.mSeed >= SeedType::NUM_SEED_TYPES)
            continue;
        SeedType aSeed = static_cast<SeedType>(p.mSeed);
        if (theBoard->CanPlantAt(p.mCol, p.mRow, aSeed) != PlantingReason::PLANTING_OK)
            continue;
        Plant* aPlant = theBoard->AddPlant(p.mCol, p.mRow, aSeed, static_cast<SeedType>(p.mImitater));
        if (aPlant == nullptr)
            continue;
        if (aPlant->mMegaGatling && p.mFusion >= 0)
            aPlant->mMegaFusion = static_cast<SeedType>(p.mFusion);
        aPlant->mSandboxBackward = (p.mFlags & PF_BACKWARD) != 0;
        aPlant->mSandboxHypno = (p.mFlags & PF_HYPNO) != 0;
        aPlant->mSandboxCardboard = (p.mFlags & PF_CARDBOARD) != 0;
    }
}

static void SpawnMapZombie(Board* theBoard, const CustomMapZombie& z)
{
    if (z.mType < 0 || z.mType >= ZombieType::NUM_ZOMBIE_TYPES || z.mRow < 0 || z.mRow >= MAP_ROWS)
        return;
    if (z.mFlags & ZF_DRAGON)
    {
        for (Zombie* aOther : theBoard->mZombies)
            if (!aOther->mDead && aOther->mSkyDragon)
                return;   // one at a time
        if (Zombie* aDragon = theBoard->AddZombieInRow(ZombieType::ZOMBIE_NORMAL, 2, Zombie::ZOMBIE_WAVE_DEBUG))
        {
            if (z.mFlags & ZF_BULLY)
                SkyCity_MakeMechasaur(aDragon);
            else
                SkyCity_MakeDragon(aDragon);
        }
        return;
    }
    ZombieType aType = static_cast<ZombieType>(z.mType);
    int aRow = z.mRow;
    if (aType == ZombieType::ZOMBIE_BOSS)
    {
        for (Zombie* aOther : theBoard->mZombies)
            if (!aOther->mDead && aOther->mZombieType == ZombieType::ZOMBIE_BOSS)
                return;
        aRow = 0;
    }
    if (!theBoard->RowCanHaveZombies(aRow))
        return;
    Zombie* aZombie = theBoard->AddZombieInRow(aType, aRow, Zombie::ZOMBIE_WAVE_DEBUG);
    if (aZombie == nullptr)
        return;
    if (aType != ZombieType::ZOMBIE_BOSS && aType != ZombieType::ZOMBIE_BUNGEE && aType != ZombieType::ZOMBIE_BOBSLED)
    {
        aZombie->mPosX = std::clamp(static_cast<float>(z.mX - 60), -40.0f, 760.0f);
        aZombie->mX = static_cast<int>(aZombie->mPosX);
    }
    if (z.mFlags & ZF_CARRIER)
    {
        aZombie->mSandboxJetpack = true;
        SkyCity_MakeCarrier(aZombie);
    }
    else if (z.mFlags & ZF_ATTACKER)
        SkyCity_MakeAttacker(aZombie);
    else if (z.mFlags & ZF_CLOAK)
    {
        aZombie->mSkyCloakHP = 0;
        SkyCity_MakeCloak(aZombie);
    }
    if (z.mFlags & ZF_BULLY)
    {
        if (aType == ZombieType::ZOMBIE_BOSS)
        {
            aZombie->mJurassicBully = true;   // the Ox-Demon King
            Cheats_GreatWallBossLook(aZombie);
        }
        else
            DinoMarsh_MakeBully(aZombie);
    }
    if (aType == ZombieType::ZOMBIE_BOSS)
        return;
    if ((z.mFlags & ZF_TINY) && aZombie->mScaleZombie >= 1.0f)
    {
        aZombie->mScaleZombie = 0.5f;
        aZombie->mBodyHealth /= 4;    aZombie->mBodyMaxHealth /= 4;
        aZombie->mHelmHealth /= 4;    aZombie->mHelmMaxHealth /= 4;
        aZombie->mShieldHealth /= 4;  aZombie->mShieldMaxHealth /= 4;
        aZombie->mFlyingHealth /= 4;  aZombie->mFlyingMaxHealth /= 4;
    }
    if ((z.mFlags & ZF_JETPACK) && !aZombie->mSandboxJetpack)
    {
        aZombie->mSandboxJetpack = true;
        if (!aZombie->mIsEating && aZombie->mZombiePhase == ZombiePhase::PHASE_ZOMBIE_NORMAL)
            aZombie->StartWalkAnim(0);
    }
    if ((z.mFlags & (ZF_CARRIER | ZF_ATTACKER | ZF_CLOAK)) && !aZombie->mIsEating && aZombie->mZombiePhase == ZombiePhase::PHASE_ZOMBIE_NORMAL)
        aZombie->StartWalkAnim(0);
    if (z.mFlags & ZF_INVISIBLE)
        aZombie->mSandboxInvisible = true;
    if (z.mFlags & ZF_PLANTFOOD)
        aZombie->mHasPlantFood = true;
    if (z.mFlags & ZF_FLIP)
        aZombie->mSandboxFlip = true;
    if (z.mFlags & ZF_HYPNO)
        aZombie->StartMindControlled();
}

void CustomMaps_ApplyZombies(Board* theBoard, const CustomMap& theMap)
{
    for (const CustomMapZombie& z : theMap.mZombies)
        SpawnMapZombie(theBoard, z);
}

// ---- Playing a map -------------------------------------------------------------------------

void CustomMaps_OnInitLevel(Board* theBoard)
{
    if (!gPlaying)
        return;
    gPlayBoard = theBoard;
    gZombiesPlaced = false;
    // the level's own gravestones (night) go; the map has its own
    for (GridItem* aItem : theBoard->mGridItems)
        if (!aItem->mDead && aItem->mGridItemType == GridItemType::GRIDITEM_GRAVESTONE)
            aItem->GridItemDie();
    CustomMaps_ApplyLawn(theBoard, gPlay);
    theBoard->mSunMoney = gPlay.mSun;
    if (theBoard->mApp->IsIZombieLevel())
    {
        // v2.69: the map's plants are the I, Zombie plants: they stand still until a zombie comes
        for (Plant* aPlant : theBoard->mPlants)
            if (!aPlant->mDead)
                theBoard->mChallenge->IZombieSetupPlant(aPlant);
    }
}

void CustomMaps_UpdatePlaying(Board* theBoard)
{
    if (!gPlaying || theBoard != gPlayBoard || gZombiesPlaced || theBoard->mApp->mGameScene != GameScenes::SCENE_PLAYING)
        return;
    gZombiesPlaced = true;   // the zombies placed on the map show up when the level starts
    CustomMaps_ApplyZombies(theBoard, gPlay);
}

void CustomMaps_OverrideWaves(Board* theBoard)
{
    if (!gPlaying || CustomMaps_Rule(GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_9))
        return;   // v2.69: I, Zombie has no waves
    int aNumWaves = std::clamp(static_cast<int>(gPlay.mWaves.size()), 1, std::min(MAX_MAP_WAVES, MAX_ZOMBIE_WAVES));
    theBoard->mNumWaves = aNumWaves;
    for (int w = 0; w < aNumWaves; w++)
    {
        std::vector<int> aWave = w < static_cast<int>(gPlay.mWaves.size()) ? gPlay.mWaves[w] : std::vector<int>();
        if (aWave.empty())
            aWave.push_back(ZombieType::ZOMBIE_NORMAL);   // a wave needs someone in it
        for (int& aType : aWave)
        {
            bool aPoolOnly = aType == ZombieType::ZOMBIE_SNORKEL || aType == ZombieType::ZOMBIE_DOLPHIN_RIDER;
            if (aPoolOnly && !theBoard->StageHasPool())
                aType = ZombieType::ZOMBIE_DUCKY_TUBE;   // no pool lanes for them to come down: a zombie in a ducky tube instead
            if (aType == ZombieType::ZOMBIE_BOSS || aType == ZombieType::ZOMBIE_BACKUP_DANCER)
                aType = ZombieType::ZOMBIE_NORMAL;
        }
        if (theBoard->IsFlagWave(w) && std::find(aWave.begin(), aWave.end(), static_cast<int>(ZombieType::ZOMBIE_FLAG)) == aWave.end())
            aWave.insert(aWave.begin(), ZombieType::ZOMBIE_FLAG);   // a flag wave is led by a Flag Zombie
        int aCount = std::min(static_cast<int>(aWave.size()), MAX_ZOMBIES_IN_WAVE);
        for (int i = 0; i < MAX_ZOMBIES_IN_WAVE; i++)
            theBoard->mZombiesInWave[w][i] = i < aCount ? static_cast<ZombieType>(aWave[i]) : ZombieType::ZOMBIE_INVALID;
        for (int i = 0; i < aCount; i++)
            theBoard->mZombieAllowed[aWave[i]] = true;
    }
}

bool CustomMaps_LawnStill()
{
    return CustomMaps_EditorActive() || Cheats_SandboxFrozen();
}

void CustomMaps_ClearFrozen()
{
    gUpdatedOnce.clear();
}

void CustomMaps_PruneFrozen(Board* theBoard)
{
    if (!CustomMaps_LawnStill())
        return;
    // forget things that are gone, so a new one made in the same spot gets its first update
    std::unordered_set<void*> aLive;
    for (Plant* aPlant : theBoard->mPlants)
        if (!aPlant->mDead && gUpdatedOnce.count(aPlant))
            aLive.insert(aPlant);
    for (Zombie* aZombie : theBoard->mZombies)
        if (!aZombie->mDead && gUpdatedOnce.count(aZombie))
            aLive.insert(aZombie);
    for (Projectile* aProjectile : theBoard->mProjectiles)
        if (!aProjectile->mDead && gUpdatedOnce.count(aProjectile))
            aLive.insert(aProjectile);
    gUpdatedOnce.swap(aLive);}

int CustomMaps_PlayingWeather()
{
    return gPlaying ? gPlay.mWeather : 0;
}

bool CustomMaps_EditorFrozen(void* theObject)
{
    if (!CustomMaps_LawnStill())
        return false;
    return !gUpdatedOnce.insert(theObject).second;   // one update to settle in, then it stands still
}

bool CustomMaps_HasConveyor()
{
    return gPlaying && gPlay.mConveyor && !CustomMaps_Rule(GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_9);   // v2.69: I, Zombie has its zombie packets
}

int CustomMaps_ConveyorSeeds(PvzpWeightedArray* theArray, int theMax)
{
    if (!CustomMaps_HasConveyor())
        return 0;
    std::vector<int> aBelt = gPlay.mBelt;
    if (aBelt.empty())
        aBelt = { SeedType::SEED_PEASHOOTER, SeedType::SEED_WALLNUT, SeedType::SEED_CHERRYBOMB };
    // more than fit: a random handful each time
    for (int i = static_cast<int>(aBelt.size()) - 1; i > 0; i--)
        std::swap(aBelt[i], aBelt[Rand(i + 1)]);
    int aCount = std::min(static_cast<int>(aBelt.size()), theMax);
    for (int i = 0; i < aCount; i++)
    {
        theArray[i].mItem = aBelt[i];
        theArray[i].mWeight = 10;
    }
    return aCount;
}

bool CustomMaps_NoSkySun()
{
    return gPlaying && !gPlay.mSkySun;
}

bool CustomMaps_NoMowers()
{
    return gPlaying && !gPlay.mMowers;
}

int CustomMaps_SeedSlots()
{
    if (CustomMaps_Rule(GameMode::GAMEMODE_PUZZLE_I_ZOMBIE_9))
        return 0;   // v2.69: I, Zombie's own 8 zombie packets
    return gPlaying && !gPlay.mConveyor ? gPlay.mSlots : 0;
}

// ---- Map Editor UI -------------------------------------------------------------------------

static const Rect kWavesButton(700, 42, 92, 22);
static const Rect kSettingsButton(700, 66, 92, 22);
static const Rect kSaveButton(700, 90, 92, 22);
static const Rect kPanel(50, 66, 700, 476);
static const Rect kClose(640, 504, 100, 30);

static const ZombieType kWaveZombies[] = {
    ZombieType::ZOMBIE_NORMAL, ZombieType::ZOMBIE_FLAG, ZombieType::ZOMBIE_TRAFFIC_CONE, ZombieType::ZOMBIE_POLEVAULTER,
    ZombieType::ZOMBIE_PAIL, ZombieType::ZOMBIE_NEWSPAPER, ZombieType::ZOMBIE_DOOR, ZombieType::ZOMBIE_FOOTBALL,
    ZombieType::ZOMBIE_DANCER, ZombieType::ZOMBIE_DUCKY_TUBE, ZombieType::ZOMBIE_SNORKEL, ZombieType::ZOMBIE_ZAMBONI,
    ZombieType::ZOMBIE_BOBSLED, ZombieType::ZOMBIE_DOLPHIN_RIDER, ZombieType::ZOMBIE_JACK_IN_THE_BOX, ZombieType::ZOMBIE_BALLOON,
    ZombieType::ZOMBIE_DIGGER, ZombieType::ZOMBIE_POGO, ZombieType::ZOMBIE_YETI, ZombieType::ZOMBIE_BUNGEE,
    ZombieType::ZOMBIE_LADDER, ZombieType::ZOMBIE_CATAPULT, ZombieType::ZOMBIE_GARGANTUAR, ZombieType::ZOMBIE_REDEYE_GARGANTUAR,
    ZombieType::ZOMBIE_IMP, ZombieType::ZOMBIE_PEA_HEAD, ZombieType::ZOMBIE_WALLNUT_HEAD, ZombieType::ZOMBIE_JALAPENO_HEAD,
    ZombieType::ZOMBIE_GATLING_HEAD, ZombieType::ZOMBIE_SQUASH_HEAD, ZombieType::ZOMBIE_TALLNUT_HEAD,
};
static const int NUM_WAVE_ZOMBIES = static_cast<int>(std::size(kWaveZombies));
static const int WAVE_GRID_COLS = 8;
static Rect WaveCell(int i) { return Rect(208 + (i % WAVE_GRID_COLS) * 66, 128 + (i / WAVE_GRID_COLS) * 88, 62, 84); }
static const int WAVE_LIST_ROWS = 14;
static Rect WaveRow(int i) { return Rect(62, 104 + i * 26, 132, 24); }
static const Rect kAddWave(62, 474, 64, 26);
static const Rect kRemoveWave(130, 474, 64, 26);
static const Rect kClearWave(208, 504, 100, 30);

static int NumBeltPlants() { return static_cast<int>(SeedType::NUM_SEEDS_IN_CHOOSER) - 1; }   // every plant but the Imitater
static SeedType BeltPlant(int i) { return static_cast<SeedType>(i < static_cast<int>(SeedType::SEED_IMITATER) ? i : i + 1); }
static const int BELT_COLS = 12;
static Rect BeltCell(int i) { return Rect(62 + (i % BELT_COLS) * 56, 104 + (i / BELT_COLS) * 56, 54, 54); }

static Rect SettingsRow(int i) { return Rect(80, 106 + i * 40, 640, 36); }   // v2.69: 40 apart (was 44) to fit GAME MODE
enum { SROW_NAME, SROW_LAWN, SROW_SUN, SROW_CONVEYOR, SROW_SKYSUN, SROW_MOWERS, SROW_SLOTS, SROW_MODE, SROW_FILL, NUM_SROWS };
static Rect SetButton(int theRow, int theIndex, int theWidth = 44)   // buttons along a settings row, from x 330
{
    Rect aRow = SettingsRow(theRow);
    int aX = 330;
    static const int kWidths[3] = { 44, 44, 44 };
    (void)kWidths;
    return Rect(aX + theIndex * (theWidth + 8), aRow.mY + 4, theWidth, aRow.mHeight - 8);
}

static void DrawBox(Graphics* g, const Rect& theRect, bool theLit, const Color& theEdge)
{
    g->SetColor(theLit ? Color(60, 70, 40, 235) : Color(30, 35, 25, 220));
    g->FillRect(theRect);
    g->SetColor(theEdge);
    g->DrawRect(theRect.mX, theRect.mY, theRect.mWidth - 1, theRect.mHeight - 1);
}

static void DrawTextButton(Graphics* g, const Rect& theRect, const std::string& theText, bool theHover, bool theOn = false)
{
    DrawBox(g, theRect, theHover || theOn, theOn ? Color(255, 230, 110) : theHover ? Color(200, 240, 160) : Color(120, 170, 90));
    PvzpDrawString(g, theText, theRect.mX + theRect.mWidth / 2, theRect.mY + theRect.mHeight / 2 + 5, FONT_BRIANNETOD12,
        theOn ? Color(255, 240, 150) : Color(235, 240, 220), DS_ALIGN_CENTER);
}

static int CountOf(const std::vector<int>& theWave, int theType)
{
    return static_cast<int>(std::count(theWave.begin(), theWave.end(), theType));
}

static std::string LawnName(int theLawn)
{
    static const char* kNames[] = { "Day", "Night", "Pool", "Fog", "Roof", "Moon", "Sky", "Marsh", "Wall", "Snow Roof" };
    return kNames[std::clamp(theLawn, 0, 9)];
}

static void Flash(const std::string& theText)
{
    gFlashText = theText;
    gFlash = 200;
}

static void DrawWavesPanel(Board* theBoard, Graphics* g, int theMouseX, int theMouseY)
{
    LawnApp* aApp = theBoard->mApp;
    std::vector<std::vector<int>>& aWaves = gEdit.mWaves;
    if (aWaves.empty())
        aWaves.push_back({});
    gWave = std::clamp(gWave, 0, static_cast<int>(aWaves.size()) - 1);
    gWaveScroll = std::clamp(gWaveScroll, 0, std::max(0, static_cast<int>(aWaves.size()) - WAVE_LIST_ROWS));

    PvzpDrawString(g, std::format("WAVES ({})", aWaves.size()), 128, 94, FONT_BRIANNETOD16, Color(255, 230, 120), DS_ALIGN_CENTER);
    for (int i = 0; i < WAVE_LIST_ROWS; i++)
    {
        int w = gWaveScroll + i;
        if (w >= static_cast<int>(aWaves.size()))
            break;
        Rect aRow = WaveRow(i);
        bool aFlag = w % 10 == 9;
        DrawBox(g, aRow, w == gWave || aRow.Contains(theMouseX, theMouseY), w == gWave ? Color(255, 230, 110) : Color(110, 150, 90));
        PvzpDrawString(g, std::format("{}WAVE {}", aFlag ? "FLAG " : "", w + 1), aRow.mX + 6, aRow.mY + 17, FONT_BRIANNETOD12,
            aFlag ? Color(255, 170, 140) : Color(230, 235, 220), DS_ALIGN_LEFT);
        PvzpDrawString(g, std::to_string(aWaves[w].size()), aRow.mX + aRow.mWidth - 6, aRow.mY + 17, FONT_BRIANNETOD12, Color(200, 220, 255), DS_ALIGN_RIGHT);
    }
    DrawTextButton(g, kAddWave, "+ ADD", kAddWave.Contains(theMouseX, theMouseY));
    DrawTextButton(g, kRemoveWave, "- DEL", kRemoveWave.Contains(theMouseX, theMouseY));

    const std::vector<int>& aWave = aWaves[gWave];
    PvzpDrawString(g, std::format("WAVE {}{}: {} zombies (max {})", gWave + 1, gWave % 10 == 9 ? " (flag wave)" : "", aWave.size(), MAX_WAVE_ZOMBIES),
        470, 94, FONT_BRIANNETOD16, Color(255, 230, 120), DS_ALIGN_CENTER);
    PvzpDrawString(g, "Left click: add one.  Right click: take one away.", 470, 116, FONT_BRIANNETOD12, Color(200, 230, 180), DS_ALIGN_CENTER);
    for (int i = 0; i < NUM_WAVE_ZOMBIES; i++)
    {
        Rect aCell = WaveCell(i);
        int aCount = CountOf(aWave, kWaveZombies[i]);
        DrawBox(g, aCell, aCount > 0 || aCell.Contains(theMouseX, theMouseY), aCount > 0 ? Color(255, 230, 110) : Color(90, 120, 80));
        Graphics aCellG(*g);
        aCellG.ClipRect(aCell.mX + 1, aCell.mY + 1, aCell.mWidth - 2, aCell.mHeight - 2);
        ZombieType aType = kWaveZombies[i];
        float aScale = (aType == ZombieType::ZOMBIE_GARGANTUAR || aType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR || aType == ZombieType::ZOMBIE_ZAMBONI ||
            aType == ZombieType::ZOMBIE_CATAPULT) ? 0.26f : 0.36f;
        aCellG.mScaleX = aCellG.mScaleY = aScale;
        aApp->mReanimatorCache->DrawCachedZombie(&aCellG, aCell.mX - 8.0f, aCell.mY - 10.0f, aType);
        if (aCount > 0)
        {
            g->SetColor(Color(0, 0, 0, 170));
            g->FillRect(aCell.mX + aCell.mWidth - 26, aCell.mY + aCell.mHeight - 20, 24, 18);
            PvzpDrawString(g, std::to_string(aCount), aCell.mX + aCell.mWidth - 14, aCell.mY + aCell.mHeight - 6, FONT_BRIANNETOD12, Color(255, 240, 140), DS_ALIGN_CENTER);
        }
    }
    DrawTextButton(g, kClearWave, "CLEAR WAVE", kClearWave.Contains(theMouseX, theMouseY));
}

static void DrawSettingsPanel(Board* theBoard, Graphics* g, int theMouseX, int theMouseY)
{
    (void)theBoard;
    PvzpDrawString(g, "MAP SETTINGS", 400, 94, FONT_HOUSEOFTERROR20, Color(255, 230, 120), DS_ALIGN_CENTER);
    static const char* kLabels[NUM_SROWS] = { "NAME", "LAWN", "STARTING SUN", "CONVEYOR BELT", "SUN FROM THE SKY", "LAWN MOWERS", "SEED SLOTS", "GAME MODE", "FILL THE LAWN" };
    for (int i = 0; i < NUM_SROWS; i++)
    {
        Rect aRow = SettingsRow(i);
        g->SetColor(Color(255, 255, 255, 18));
        g->FillRect(aRow);
        PvzpDrawString(g, kLabels[i], aRow.mX + 10, aRow.mY + 25, FONT_BRIANNETOD16, Color(235, 235, 210), DS_ALIGN_LEFT);
    }
    // name box
    {
        Rect aBox(330, SettingsRow(SROW_NAME).mY + 4, 300, 30);
        DrawBox(g, aBox, gNameFocus, gNameFocus ? Color(255, 230, 110) : Color(140, 170, 120));
        bool aCaret = gNameFocus && (theBoard->mMainCounter / 30) % 2 == 0;
        PvzpDrawString(g, gEdit.mName + (aCaret ? "_" : ""), aBox.mX + 8, aBox.mY + 21, FONT_BRIANNETOD16, Color(255, 255, 255), DS_ALIGN_LEFT);
        if (!gNameFocus)
            PvzpDrawString(g, "click to type", aBox.mX + aBox.mWidth + 8, aBox.mY + 20, FONT_BRIANNETOD12, Color(170, 180, 160), DS_ALIGN_LEFT);
    }
    auto aArrows = [&](int theRow, const std::string& theValue) {
        Rect aLeft = SetButton(theRow, 0), aRight(SetButton(theRow, 0).mX + 220, SetButton(theRow, 0).mY, 44, SetButton(theRow, 0).mHeight);
        DrawTextButton(g, aLeft, "<", aLeft.Contains(theMouseX, theMouseY));
        DrawTextButton(g, aRight, ">", aRight.Contains(theMouseX, theMouseY));
        PvzpDrawString(g, theValue, aLeft.mX + 132, aLeft.mY + 21, FONT_BRIANNETOD16, Color(255, 240, 160), DS_ALIGN_CENTER);
    };
    aArrows(SROW_LAWN, LawnName(gEdit.mLawn));
    aArrows(SROW_SUN, std::to_string(gEdit.mSun));
    aArrows(SROW_SLOTS, gEdit.mSlots == 0 ? std::string("YOUR OWN") : std::to_string(gEdit.mSlots));
    aArrows(SROW_MODE, kMapModes[std::clamp(gEdit.mMode, 0, NUM_MAP_MODES - 1)].mName);   // v2.69
    auto aToggle = [&](int theRow, bool theOn) {
        Rect aButton = SetButton(theRow, 0, 80);
        DrawTextButton(g, aButton, theOn ? "ON" : "OFF", aButton.Contains(theMouseX, theMouseY), theOn);
    };
    aToggle(SROW_CONVEYOR, gEdit.mConveyor);
    {
        Rect aPick = SetButton(SROW_CONVEYOR, 1, 160);
        aPick.mX = 330 + 88;
        DrawTextButton(g, aPick, std::format("PLANTS ({})", gEdit.mBelt.size()), aPick.Contains(theMouseX, theMouseY));
    }
    aToggle(SROW_SKYSUN, gEdit.mSkySun);
    aToggle(SROW_MOWERS, gEdit.mMowers);
    static const char* kFill[3] = { "ALL DIRT", "ALL GRASS", "NO TILES" };
    for (int i = 0; i < 3; i++)
    {
        Rect aButton = SetButton(SROW_FILL, i, 110);
        DrawTextButton(g, aButton, kFill[i], aButton.Contains(theMouseX, theMouseY));
    }
    if (gEdit.mMode == 1)
        PvzpDrawString(g, "I, Zombie: your plants are the defenders, the red line goes right of them, eat 5 brains.", 400, 462,
            FONT_BRIANNETOD12, Color(255, 220, 160), DS_ALIGN_CENTER);
    PvzpDrawString(g, "Changing the lawn keeps everything you placed. Seed slots: only without the conveyor belt.", 400, 480,
        FONT_BRIANNETOD12, Color(200, 230, 180), DS_ALIGN_CENTER);
}

static void DrawBeltPanel(Graphics* g, int theMouseX, int theMouseY)
{
    PvzpDrawString(g, std::format("CONVEYOR BELT PLANTS ({} picked)", gEdit.mBelt.size()), 400, 94, FONT_BRIANNETOD16, Color(255, 230, 120), DS_ALIGN_CENTER);
    for (int i = 0; i < NumBeltPlants(); i++)
    {
        Rect aCell = BeltCell(i);
        SeedType aSeed = BeltPlant(i);
        bool aOn = std::find(gEdit.mBelt.begin(), gEdit.mBelt.end(), static_cast<int>(aSeed)) != gEdit.mBelt.end();
        DrawBox(g, aCell, aOn || aCell.Contains(theMouseX, theMouseY), aOn ? Color(120, 255, 110) : Color(80, 110, 70));
        Graphics aCellG(*g);
        aCellG.ClipRect(aCell.mX + 1, aCell.mY + 1, aCell.mWidth - 2, aCell.mHeight - 2);
        aCellG.mScaleX = aCellG.mScaleY = 0.55f;
        if (!aOn)
        {
            aCellG.SetColorizeImages(true);
            aCellG.SetColor(Color(150, 150, 150, 200));
        }
        Plant::DrawSeedType(&aCellG, aSeed, SeedType::SEED_NONE, DrawVariation::VARIATION_NORMAL, aCell.mX + 5.0f, aCell.mY + 4.0f);
    }
    PvzpDrawString(g, "Click plants to put them on the belt (or take them off).", 400, 500, FONT_BRIANNETOD12, Color(200, 230, 180), DS_ALIGN_CENTER);
}

void CustomMaps_DrawEditor(Board* theBoard, Graphics* g)
{
    if (!CustomMaps_EditorActive())
        return;
    LawnApp* aApp = theBoard->mApp;
    int aMouseX = aApp->mWidgetManager->mLastMouseX - theBoard->mX;
    int aMouseY = aApp->mWidgetManager->mLastMouseY - theBoard->mY;
    Graphics aG(*g);
    aG.SetColorizeImages(false);

    DrawTextButton(&aG, kWavesButton, "WAVES", kWavesButton.Contains(aMouseX, aMouseY), gPanel == PANEL_WAVES);
    DrawTextButton(&aG, kSettingsButton, "SETTINGS", kSettingsButton.Contains(aMouseX, aMouseY), gPanel == PANEL_SETTINGS || gPanel == PANEL_BELT);
    DrawTextButton(&aG, kSaveButton, "SAVE", kSaveButton.Contains(aMouseX, aMouseY));

    if (gPanel != PANEL_NONE)
    {
        aG.SetColor(Color(0, 0, 0, 120));
        aG.FillRect(0, 0, BOARD_WIDTH, BOARD_HEIGHT);
        aG.SetColor(Color(25, 32, 22, 245));
        aG.FillRect(kPanel);
        aG.SetColor(Color(140, 230, 90));
        aG.DrawRect(kPanel.mX, kPanel.mY, kPanel.mWidth - 1, kPanel.mHeight - 1);
        aG.DrawRect(kPanel.mX + 2, kPanel.mY + 2, kPanel.mWidth - 5, kPanel.mHeight - 5);
        if (gPanel == PANEL_WAVES)
            DrawWavesPanel(theBoard, &aG, aMouseX, aMouseY);
        else if (gPanel == PANEL_SETTINGS)
            DrawSettingsPanel(theBoard, &aG, aMouseX, aMouseY);
        else
            DrawBeltPanel(&aG, aMouseX, aMouseY);
        DrawTextButton(&aG, kClose, gPanel == PANEL_BELT ? "BACK" : "CLOSE", kClose.Contains(aMouseX, aMouseY));
    }

    if (gFlash > 0)
    {
        int aAlpha = std::min(255, gFlash * 5);
        aG.SetColor(Color(0, 0, 0, aAlpha / 2));
        aG.FillRect(200, 260, 400, 44);
        PvzpDrawString(&aG, gFlashText, 400, 290, FONT_BRIANNETOD16, Color(255, 240, 140, aAlpha), DS_ALIGN_CENTER);
    }
}

static void SaveNow(Board* theBoard, bool theQuiet)
{
    CustomMaps_Capture(theBoard, gEdit);
    if (gEdit.mName.empty())
        gEdit.mName = "My Map";
    bool aOk = CustomMaps_Save(gEdit);
    if (!theQuiet)
    {
        Flash(aOk ? std::format("SAVED \"{}\"", gEdit.mName) : std::string("COULD NOT SAVE THE MAP"));
        theBoard->mApp->PlaySample(aOk ? SOUND_GRAVEBUTTON : SOUND_BUZZER);
    }
}

void CustomMaps_UpdateEditor(Board* theBoard)
{
    if (!CustomMaps_EditorActive())
        return;
    if (gFlash > 0)
        gFlash--;
    CustomMaps_PruneFrozen(theBoard);
    // a map that was saved once keeps saving itself every 15 seconds
    if (!gEdit.mFile.empty() && ++gAutosave >= 1500)
    {
        gAutosave = 0;
        SaveNow(theBoard, true);
    }
}

static void ChangeLawn(Board* theBoard, int theDir)
{
    CustomMaps_Capture(theBoard, gEdit);   // keep what's on the lawn
    Cheats_EditorChangeLawn(theBoard->mApp, theDir);
}

bool CustomMaps_EditorMouseDown(Board* theBoard, int x, int y, int theClickCount)
{
    if (!CustomMaps_EditorActive())
        return false;
    LawnApp* aApp = theBoard->mApp;
    bool aRight = theClickCount < 0;

    if (gPanel == PANEL_NONE)
    {
        if (aRight)
            return false;
        if (kWavesButton.Contains(x, y)) { gPanel = PANEL_WAVES; aApp->PlaySample(SOUND_TAP); return true; }
        if (kSettingsButton.Contains(x, y)) { gPanel = PANEL_SETTINGS; aApp->PlaySample(SOUND_TAP); return true; }
        if (kSaveButton.Contains(x, y)) { SaveNow(theBoard, false); return true; }
        return false;
    }

    // a panel is open: it gets every click
    if (!aRight && kClose.Contains(x, y))
    {
        gPanel = gPanel == PANEL_BELT ? PANEL_SETTINGS : PANEL_NONE;
        gNameFocus = false;
        aApp->PlaySample(SOUND_TAP);
        return true;
    }
    if (!aRight && (kWavesButton.Contains(x, y) || kSettingsButton.Contains(x, y)))
    {
        gPanel = kWavesButton.Contains(x, y) ? PANEL_WAVES : PANEL_SETTINGS;
        gNameFocus = false;
        aApp->PlaySample(SOUND_TAP);
        return true;
    }

    if (gPanel == PANEL_WAVES)
    {
        std::vector<std::vector<int>>& aWaves = gEdit.mWaves;
        for (int i = 0; i < WAVE_LIST_ROWS; i++)
        {
            int w = gWaveScroll + i;
            if (w < static_cast<int>(aWaves.size()) && WaveRow(i).Contains(x, y))
            {
                gWave = w;
                aApp->PlaySample(SOUND_TAP);
                return true;
            }
        }
        if (!aRight && kAddWave.Contains(x, y))
        {
            if (static_cast<int>(aWaves.size()) >= MAX_MAP_WAVES)
                aApp->PlaySample(SOUND_BUZZER);
            else
            {
                aWaves.insert(aWaves.begin() + gWave + 1, aWaves[gWave]);   // a copy of this wave, right after it
                gWave++;
                if (gWave >= gWaveScroll + WAVE_LIST_ROWS)
                    gWaveScroll = gWave - WAVE_LIST_ROWS + 1;
                aApp->PlaySample(SOUND_TAP);
            }
            return true;
        }
        if (!aRight && kRemoveWave.Contains(x, y))
        {
            if (aWaves.size() <= 1)
                aApp->PlaySample(SOUND_BUZZER);
            else
            {
                aWaves.erase(aWaves.begin() + gWave);
                gWave = std::min(gWave, static_cast<int>(aWaves.size()) - 1);
                aApp->PlaySample(SOUND_TAP);
            }
            return true;
        }
        if (!aRight && kClearWave.Contains(x, y))
        {
            aWaves[gWave].clear();
            aApp->PlaySample(SOUND_TAP);
            return true;
        }
        for (int i = 0; i < NUM_WAVE_ZOMBIES; i++)
        {
            if (!WaveCell(i).Contains(x, y))
                continue;
            std::vector<int>& aWave = aWaves[gWave];
            int aType = kWaveZombies[i];
            if (aRight)
            {
                auto aIt = std::find(aWave.rbegin(), aWave.rend(), aType);
                if (aIt != aWave.rend())
                    aWave.erase(std::next(aIt).base());
                aApp->PlaySample(SOUND_TAP);
            }
            else if (static_cast<int>(aWave.size()) >= MAX_WAVE_ZOMBIES)
                aApp->PlaySample(SOUND_BUZZER);
            else
            {
                aWave.push_back(aType);
                aApp->PlaySample(SOUND_TAP);
            }
            return true;
        }
        return true;
    }

    if (gPanel == PANEL_BELT)
    {
        if (aRight)
            return true;
        for (int i = 0; i < NumBeltPlants(); i++)
        {
            if (!BeltCell(i).Contains(x, y))
                continue;
            int aSeed = static_cast<int>(BeltPlant(i));
            auto aIt = std::find(gEdit.mBelt.begin(), gEdit.mBelt.end(), aSeed);
            if (aIt != gEdit.mBelt.end())
                gEdit.mBelt.erase(aIt);
            else
                gEdit.mBelt.push_back(aSeed);
            aApp->PlaySample(SOUND_TAP);
            return true;
        }
        return true;
    }

    // settings
    if (aRight)
        return true;
    Rect aNameBox(330, SettingsRow(SROW_NAME).mY + 4, 300, 30);
    gNameFocus = aNameBox.Contains(x, y);
    if (gNameFocus)
    {
        aApp->PlaySample(SOUND_TAP);
        return true;
    }
    auto aArrow = [&](int theRow) -> int {
        Rect aLeft = SetButton(theRow, 0), aRight2(aLeft.mX + 220, aLeft.mY, 44, aLeft.mHeight);
        return aLeft.Contains(x, y) ? -1 : aRight2.Contains(x, y) ? 1 : 0;
    };
    if (int d = aArrow(SROW_LAWN))
    {
        aApp->PlaySample(SOUND_TAP);
        ChangeLawn(theBoard, d);
        return true;
    }
    if (int d = aArrow(SROW_MODE))
    {
        gEdit.mMode = (std::clamp(gEdit.mMode, 0, NUM_MAP_MODES - 1) + d + NUM_MAP_MODES) % NUM_MAP_MODES;   // v2.69
        aApp->PlaySample(SOUND_TAP);
        return true;
    }
    if (int d = aArrow(SROW_SUN))
    {
        gEdit.mSun = std::clamp(gEdit.mSun + d * 25, 0, 9975);
        aApp->PlaySample(SOUND_TAP);
        return true;
    }
    if (int d = aArrow(SROW_SLOTS))
    {
        int aSlots = gEdit.mSlots == 0 ? (d > 0 ? 1 : 0) : gEdit.mSlots + d;
        gEdit.mSlots = std::clamp(aSlots, 0, 10);
        aApp->PlaySample(SOUND_TAP);
        return true;
    }
    if (SetButton(SROW_CONVEYOR, 0, 80).Contains(x, y)) { gEdit.mConveyor = !gEdit.mConveyor; aApp->PlaySample(SOUND_TAP); return true; }
    {
        Rect aPick = SetButton(SROW_CONVEYOR, 1, 160);
        aPick.mX = 330 + 88;
        if (aPick.Contains(x, y)) { gPanel = PANEL_BELT; aApp->PlaySample(SOUND_TAP); return true; }
    }
    if (SetButton(SROW_SKYSUN, 0, 80).Contains(x, y)) { gEdit.mSkySun = !gEdit.mSkySun; aApp->PlaySample(SOUND_TAP); return true; }
    if (SetButton(SROW_MOWERS, 0, 80).Contains(x, y)) { gEdit.mMowers = !gEdit.mMowers; aApp->PlaySample(SOUND_TAP); return true; }
    for (int i = 0; i < 3; i++)
    {
        if (!SetButton(SROW_FILL, i, 110).Contains(x, y))
            continue;
        SandboxTiles_FillAll(theBoard, i == 0 ? TILE_TOOL_DIRT : i == 1 ? TILE_TOOL_GRASS : TILE_TOOL_DELETE);
        return true;
    }
    return true;
}

bool CustomMaps_EditorWheel(Board* theBoard, int theDelta)
{
    (void)theBoard;
    if (!CustomMaps_EditorActive() || gPanel == PANEL_NONE)
        return false;
    if (gPanel == PANEL_WAVES)
        gWaveScroll = std::clamp(gWaveScroll + (theDelta > 0 ? -1 : 1), 0, std::max(0, static_cast<int>(gEdit.mWaves.size()) - WAVE_LIST_ROWS));
    return true;
}

bool CustomMaps_EditorKeyDown(Board* theBoard, KeyCode theKey)
{
    (void)theBoard;
    if (!CustomMaps_EditorActive() || gPanel == PANEL_NONE)
        return false;
    if (gNameFocus)
    {
        if (theKey == KeyCode::KEYCODE_BACK && !gEdit.mName.empty())
            gEdit.mName.pop_back();
        else if (theKey == KeyCode::KEYCODE_RETURN || theKey == KeyCode::KEYCODE_ESCAPE)
            gNameFocus = false;
        return true;
    }
    if (theKey == KeyCode::KEYCODE_ESCAPE)
    {
        gPanel = gPanel == PANEL_BELT ? PANEL_SETTINGS : PANEL_NONE;
        return true;
    }
    return true;   // nothing else while a panel is open
}

bool CustomMaps_KeyChar(Board* theBoard, char theChar)
{
    (void)theBoard;
    if (!CustomMaps_EditorActive() || gPanel != PANEL_SETTINGS || !gNameFocus)
        return false;
    if (theChar >= 32 && theChar < 127 && gEdit.mName.size() < 24)
        gEdit.mName += theChar;
    return true;
}

bool CustomMaps_PanelOpen()
{
    return CustomMaps_EditorActive() && gPanel != PANEL_NONE;
}

void CustomMaps_SaveOnLeave(Board* theBoard)
{
    if (CustomMaps_EditorActive() && theBoard != nullptr && !gEdit.mFile.empty())
        SaveNow(theBoard, true);
}