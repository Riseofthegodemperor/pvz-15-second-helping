// PvZ 1.5: Sandbox tiles (see SandboxTiles.h)
#include "SandboxTiles.h"
#include "Board.h"
#include "Plant.h"
#include "Zombie.h"
#include "Projectile.h"   // v2.42: shots go through portals
#include "GridItem.h"
#include "Coin.h"           // v2.53: a Dave drops his plant as a seed packet
#include "CursorObject.h"
#include "System/ReanimationLawn.h"   // v2.53: the carried plant picture
#include "Cheats.h"
#include "ModArt.h"
#include "CustomMaps.h"
#include "Blizzard.h"   // v2.21: snow layers
#include "MegaDoom.h"   // v2.35: lava craters melt ice
#include "../LawnApp.h"
#include "../Resources.h"
#include "../GameConstants.h"
#include "../PvzpLib/PvzpFoley.h"
#include "../PvzpLib/PvzpCommon.h"
#include "../PvzpLib/PvzpParticle.h"
#include "../PvzpLib/Reanimator.h"
#include "graphics/Graphics.h"
#include "widget/WidgetManager.h"   // v2.51: hover a Dave
#include <format>
#include <string>
#include "misc/SexyMatrix.h"
#include <algorithm>
#include <cmath>
#include <unordered_map>

using namespace Sexy;

Image* SkyCity_GetSkyImage(LawnApp* theApp, int& theImageX, int& theImageY);   // SkyCity.cpp

enum TileGround : uint8_t { GROUND_NONE, GROUND_AIR, GROUND_DIRT, GROUND_WATER, GROUND_ROOF, GROUND_GRASS, GROUND_SAND, GROUND_ICE, GROUND_LAVA,
    GROUND_STONE, GROUND_MUD, GROUND_SWAMP, GROUND_TALLGRASS,   // v2.40
    GROUND_HOUSE,   // v2.43
    GROUND_WORK,    // v2.51
    GROUND_SHOP };  // v2.53   // v2.33: ice and lava

struct SandboxTile
{
    TileGround      mGround = GROUND_NONE;
    GridSquareType  mOriginal = GridSquareType::GRIDSQUARE_GRASS;   // what the lawn had before
    bool            mFog = false;
    int             mFogAlpha = 0;
    int             mFogBlow = 0;          // > 0: being blown away by a Blover (frames so far)
    bool            mMine = false;
    int             mMineDir = 0;          // 0: 50/50 roll, -1: Top Mining (always up), +1: Bottom Mining (always down)
    bool            mMineDown = false;     // the last move sent a zombie down
    int             mMineFlash = 0;        // counts down after a zombie is moved
    int             mSandHeat = 0;         // v2.16 dry sand: ticks in the sun (hot at SAND_HOT_TICKS)
    int             mSandBurn = 0;         // hot sand (and lava, v2.33): ticks until it hurts the zombies on it again
    bool            mEndangered = false;   // v2.16: lose if the plant here is eaten
    int             mIceMelt = 0;          // v2.35 ice next to lava: ticks of melting so far (water at ICE_MELT_TICKS)
    bool            mTrampoline = false;   // v2.40
    int             mPortal = 0;           // v2.40: pair number (two tiles share it), 0 none
    int             mPortalKind = 1;       // v2.43: 1 circle, 2 square (pairs only form within a kind)
    bool            mPortalBack = false;   // v2.43: a backwards portal turns things around
    // v2.43: Crazy Dave of a House tile
    bool            mDaveOut = false;
    bool            mDaveHoming = false;
    bool            mDaveLeft = false;
    float           mDaveX = 0.0f, mDaveY = 0.0f;
    int             mDaveCol = -1, mDaveRow = -1, mDavePrevCol = -1, mDavePrevRow = -1, mDaveToCol = -1, mDaveToRow = -1;
    int             mDaveWait = 100;
    int             mDaveScared = 0;       // v2.46: ticks left of the startled "?" before he runs
    bool            mDaveFleeing = false;  // v2.46: sprinting home from a zombie
    ReanimationID   mDaveReanim = ReanimationID::REANIMATIONID_NULL;
    int             mDaveMoney = 0;        // v2.51: what he earned at work (hover him or his house to see it)
    int             mDaveInside = 0;       // v2.51: ticks left inside work (v2.53: or the shop)
    int             mDaveErrand = 0;       // v2.53: ERRAND_*: off to work, the shop, or to plant
    int             mDaveGoCol = -1, mDaveGoRow = -1;
    int             mDavePlantCol = -1, mDavePlantRow = -1;
    int             mDaveWant = -1;        // v2.53: the plant he's saving for
    int             mDaveCarry = -1;       // v2.53: the plant he bought
    int             mCrater = 0;           // v2.34: 1 a placed crater, 2 a placed lava crater (kept from fading)
    ReanimationID   mDigReanim = ReanimationID::REANIMATIONID_NULL;
    ReanimationID   mPortalReanim = ReanimationID::REANIMATIONID_NULL;   // v2.41: the Portal Combat portal
};

static SandboxTile gTiles[MAX_GRID_SIZE_X][MAX_GRID_SIZE_Y];
static Board* gTileBoard = nullptr;
static std::unordered_map<unsigned int, int> gLastMine;   // zombie ID -> the mining zone it was last moved by (col * 10 + row)

static const int FOG_BLOW_FRAMES = 60;
static const int MINE_FLASH_FRAMES = 50;
static const int MINE_JUMP = 1;   // lanes (2 before v2.14)
static const int SAND_HOT_TICKS = 3000;    // 30 seconds in the sun
static const int SAND_BURN_RATE = 100;     // hot sand hurts like a Spikeweed: every second
static const int SAND_BURN_DAMAGE = 20;
static const int LAVA_BURN_RATE = 50;      // v2.33: lava burns twice as often as hot sand
static const int LAVA_BURN_DAMAGE = 30;    // so about 60 a second
static const int CRATER_KEEP_TICKS = 18000;   // v2.34: placed craters are held at a fresh Doom-shroom crater's time
static const int ICE_MELT_TICKS = 300;    // v2.35: ice next to lava turns to water after 3 seconds
static const int ICE_CHILL_TICKS = 150;    // v2.33: a zombie stays chilled this long after leaving the ice
static bool gQuiet = false;
static bool gNewStroke = true;   // v2.21: snow adds a layer once per click / per tile dragged over
void SandboxTiles_NewStroke() { gNewStroke = true; }
static std::unordered_map<Zombie*, float> gWetSandLastX;   // v2.18: where each zombie on wet sand stood last tick
static int gEndangeredFlash = 0;           // Sandbox: ticks the "plant lost" warning still shows

bool SandboxTiles_Enabled()
{
    return Cheats_IsSandbox() || CustomMaps_IsPlaying();
}

static bool Active(Board* theBoard)
{
    return SandboxTiles_Enabled() && theBoard != nullptr && theBoard == gTileBoard;
}

static bool OnGrid(int theCol, int theRow)
{
    return theCol >= 0 && theCol < MAX_GRID_SIZE_X && theRow >= 0 && theRow < MAX_GRID_SIZE_Y;
}

static int NumRows(Board* theBoard)
{
    return theBoard->StageHas6Rows() ? 6 : 5;
}

static Rect TileRect(Board* theBoard, int theCol, int theRow)
{
    int aHeight = (theBoard->StageHasPool() || theBoard->StageHasRoof()) ? 85 : 100;
    return Rect(theBoard->GridToPixelX(theCol, theRow), theBoard->GridToPixelY(theCol, theRow), 80, aHeight);
}

static void KillDigReanim(Board* theBoard, SandboxTile& theTile)
{
    if (theBoard)
    {
        if (Reanimation* aReanim = theBoard->mApp->ReanimationTryToGet(theTile.mDigReanim))
            aReanim->ReanimationDie();
    }
    theTile.mDigReanim = ReanimationID::REANIMATIONID_NULL;
    if (theBoard)
    {
        if (Reanimation* aReanim = theBoard->mApp->ReanimationTryToGet(theTile.mPortalReanim))
            aReanim->ReanimationDie();
    }
    theTile.mPortalReanim = ReanimationID::REANIMATIONID_NULL;   // v2.41 (made again next update if it's still a portal)
    if (theBoard)
    {
        if (Reanimation* aReanim = theBoard->mApp->ReanimationTryToGet(theTile.mDaveReanim))
            aReanim->ReanimationDie();
    }
    theTile.mDaveReanim = ReanimationID::REANIMATIONID_NULL;     // v2.43
}

// v2.41: where Portal Combat puts its portals (GridItem::OpenPortal), the square one a bit lower
static float PortalX(Board* theBoard, int theCol, bool theSquare)
{
    return theBoard->GridToPixelX(theCol, 0) - LAWN_XMIN - 6.0f - (theSquare ? 4.0f : 0.0f);
}
static float PortalY(Board* theBoard, int theCol, int theRow, bool theSquare)
{
    return theBoard->GridToPixelY(theCol, theRow) - 65.0f + (theSquare ? 25.0f : 0.0f);
}

static void ClearNewGroundState();   // v2.40 (below)
static void UpdateDaves(Board* theBoard);   // v2.43 (below)

void SandboxTiles_Reset()
{
    for (int x = 0; x < MAX_GRID_SIZE_X; x++)
        for (int y = 0; y < MAX_GRID_SIZE_Y; y++)
            gTiles[x][y] = SandboxTile();   // the old board's reanimations go with the old board
    gTileBoard = nullptr;
    gLastMine.clear();
    gEndangeredFlash = 0;
    gWetSandLastX.clear();
    ClearNewGroundState();   // v2.40
}

// Changing the ground clears what stood there (a plant on water without a Lily Pad, a
// gravestone in the sky, ...)
static void ClearTileContents(Board* theBoard, int theCol, int theRow)
{
    for (Plant* aPlant : theBoard->mPlants)
    {
        if (!aPlant->mDead && aPlant->mPlantCol == theCol && aPlant->mRow == theRow)
            aPlant->Die();
    }
    for (GridItem* aItem : theBoard->mGridItems)
    {
        if (aItem->mDead || aItem->mGridX != theCol || aItem->mGridY != theRow)
            continue;
        if (aItem->mGridItemType == GridItemType::GRIDITEM_GRAVESTONE || aItem->mGridItemType == GridItemType::GRIDITEM_CRATER ||
            aItem->mGridItemType == GridItemType::GRIDITEM_LADDER)
            aItem->GridItemDie();
    }
}

static void SetGround(Board* theBoard, int theCol, int theRow, TileGround theGround)
{
    SandboxTile& aTile = gTiles[theCol][theRow];
    if (aTile.mGround == GROUND_NONE)
        aTile.mOriginal = theBoard->mGridSquareType[theCol][theRow];
    aTile.mGround = theGround;
    switch (theGround)
    {
    case GROUND_NONE:  theBoard->mGridSquareType[theCol][theRow] = aTile.mOriginal;                      break;
    case GROUND_DIRT:  theBoard->mGridSquareType[theCol][theRow] = GridSquareType::GRIDSQUARE_DIRT;      break;
    case GROUND_WATER:
    case GROUND_SWAMP: theBoard->mGridSquareType[theCol][theRow] = GridSquareType::GRIDSQUARE_POOL;      break;
    case GROUND_GRASS:
    case GROUND_SAND:
    case GROUND_ICE:
    case GROUND_LAVA:
    case GROUND_STONE:
    case GROUND_MUD:
    case GROUND_TALLGRASS:
    case GROUND_HOUSE:
    case GROUND_WORK:
    case GROUND_SHOP:
    case GROUND_AIR:
    case GROUND_ROOF:  theBoard->mGridSquareType[theCol][theRow] = GridSquareType::GRIDSQUARE_GRASS;     break;   // their rules are in SandboxTiles_PlantingRule
    }
    ClearTileContents(theBoard, theCol, theRow);
}

static void TileFoley(LawnApp* theApp, FoleyType theFoley)
{
    if (!gQuiet)
        theApp->PlayFoley(theFoley);
}

void SandboxTiles_SetQuiet(bool theQuiet)
{
    gQuiet = theQuiet;
}

bool SandboxTiles_Apply(Board* theBoard, int theCol, int theRow, int theTool)
{
    if (!SandboxTiles_Enabled() || theBoard == nullptr || !OnGrid(theCol, theRow) || theRow >= NumRows(theBoard))
        return false;
    if (gTileBoard != theBoard)
    {
        SandboxTiles_Reset();
        gTileBoard = theBoard;
    }

    SandboxTile& aTile = gTiles[theCol][theRow];
    LawnApp* aApp = theBoard->mApp;
    switch (theTool)
    {
    case TILE_TOOL_AIR:
    case TILE_TOOL_DIRT:
    case TILE_TOOL_GRASS:
    case TILE_TOOL_SAND:
    case TILE_TOOL_ICE:
    case TILE_TOOL_LAVA:
    case TILE_TOOL_STONE:
    case TILE_TOOL_MUD:
    case TILE_TOOL_SWAMP:
    case TILE_TOOL_TALL_GRASS:
    case TILE_TOOL_HOUSE:
    case TILE_TOOL_WORK:
    case TILE_TOOL_SHOP:
    case TILE_TOOL_WATER:
    case TILE_TOOL_ROOF:
    {
        TileGround aGround = theTool == TILE_TOOL_AIR ? GROUND_AIR : theTool == TILE_TOOL_DIRT ? GROUND_DIRT :
            theTool == TILE_TOOL_GRASS ? GROUND_GRASS : theTool == TILE_TOOL_SAND ? GROUND_SAND :
            theTool == TILE_TOOL_ICE ? GROUND_ICE : theTool == TILE_TOOL_LAVA ? GROUND_LAVA :
            theTool == TILE_TOOL_STONE ? GROUND_STONE : theTool == TILE_TOOL_MUD ? GROUND_MUD :
            theTool == TILE_TOOL_SWAMP ? GROUND_SWAMP : theTool == TILE_TOOL_TALL_GRASS ? GROUND_TALLGRASS :
            theTool == TILE_TOOL_HOUSE ? GROUND_HOUSE : theTool == TILE_TOOL_WORK ? GROUND_WORK : theTool == TILE_TOOL_SHOP ? GROUND_SHOP :
            theTool == TILE_TOOL_WATER ? GROUND_WATER : GROUND_ROOF;
        if (aTile.mGround == aGround)
            return false;
        SetGround(theBoard, theCol, theRow, aGround);
        aTile.mSandHeat = 0;
        aTile.mSandBurn = 0;
        if (aGround == GROUND_LAVA)
            Blizzard_ClearSnow(theCol, theRow);   // v2.33: lava melts the snow on it
        if (aGround == GROUND_WATER || aGround == GROUND_SWAMP)
            TileFoley(aApp, FoleyType::FOLEY_PLANT_WATER);
        else
            TileFoley(aApp, FoleyType::FOLEY_PLANT);
        return true;
    }
    case TILE_TOOL_FOG:
        if (aTile.mFog)
            return false;
        aTile.mFog = true;
        aTile.mFogAlpha = 255;
        aTile.mFogBlow = 0;
        TileFoley(aApp, FoleyType::FOLEY_PLANT);
        return true;
    case TILE_TOOL_MINE:
    case TILE_TOOL_MINE_UP:
    case TILE_TOOL_MINE_DOWN:
    {
        int aDir = theTool == TILE_TOOL_MINE_UP ? -1 : theTool == TILE_TOOL_MINE_DOWN ? 1 : 0;
        if (aTile.mMine && aTile.mMineDir == aDir)
            return false;
        aTile.mMine = true;
        aTile.mMineDir = aDir;
        aTile.mMineDown = aDir > 0;
        aTile.mMineFlash = 0;
        TileFoley(aApp, FoleyType::FOLEY_DIRT_RISE);
        return true;
    }
    case TILE_TOOL_ENDANGERED:
        if (aTile.mEndangered)
            return false;
        aTile.mEndangered = true;
        TileFoley(aApp, FoleyType::FOLEY_PLANT);
        return true;
    case TILE_TOOL_SNOW:
    {
        // v2.21: one layer a click; a drag adds one layer to each tile it passes
        static int sLastCol = -1, sLastRow = -1;
        if (!gQuiet && theCol == sLastCol && theRow == sLastRow && !gNewStroke)
            return false;
        gNewStroke = false;
        sLastCol = theCol;
        sLastRow = theRow;
        if (!Blizzard_AddSnow(theBoard, theCol, theRow, 1, true))
            return false;
        if (!gQuiet)
            theBoard->mApp->PlaySample(SOUND_SHOVEL);
        return true;
    }
    case TILE_TOOL_TRAMPOLINE:
        if (aTile.mTrampoline)
            return false;
        aTile.mTrampoline = true;
        if (!gQuiet)
            aApp->PlaySample(SOUND_BOING);
        return true;
    case TILE_TOOL_PORTAL:
    case TILE_TOOL_PORTAL_SQUARE:
    case TILE_TOOL_PORTAL_BACK:
    case TILE_TOOL_PORTAL_SQUARE_BACK:
    {
        // v2.40: joins the portal of its kind still waiting for a partner, or starts a new pair
        // (v2.43: circles pair with circles, squares with squares; backwards ones too)
        if (aTile.mPortal != 0)
            return false;
        int aKind = theTool == TILE_TOOL_PORTAL_SQUARE || theTool == TILE_TOOL_PORTAL_SQUARE_BACK ? 2 : 1;
        int aCount[64] = {};
        int aPairKind[64] = {};
        int aMax = 0;
        for (int x = 0; x < MAX_GRID_SIZE_X; x++)
            for (int y = 0; y < MAX_GRID_SIZE_Y; y++)
                if (gTiles[x][y].mPortal > 0 && gTiles[x][y].mPortal < 64)
                {
                    aCount[gTiles[x][y].mPortal]++;
                    aPairKind[gTiles[x][y].mPortal] = gTiles[x][y].mPortalKind;
                    aMax = std::max(aMax, gTiles[x][y].mPortal);
                }
        int aPair = 0;
        for (int p = 1; p <= aMax && aPair == 0; p++)
            if (aCount[p] == 1 && aPairKind[p] == aKind)
                aPair = p;
        aTile.mPortalKind = aKind;
        aTile.mPortalBack = theTool == TILE_TOOL_PORTAL_BACK || theTool == TILE_TOOL_PORTAL_SQUARE_BACK;
        if (aPair == 0)
            aPair = std::min(aMax + 1, 63);
        aTile.mPortal = aPair;
        if (!gQuiet)
            aApp->PlaySample(SOUND_PORTAL);
        return true;
    }
    case TILE_TOOL_CRATER:
    case TILE_TOOL_LAVA_CRATER:
    {
        int aKind = theTool == TILE_TOOL_LAVA_CRATER ? 2 : 1;
        GridItem* aOld = theBoard->GetCraterAt(theCol, theRow);
        if (aTile.mCrater == aKind && aOld != nullptr)
            return false;
        if (aOld != nullptr)
            aOld->GridItemDie();
        for (Plant* aPlant : theBoard->mPlants)
        {
            if (aPlant->mDead || aPlant->mPlantCol != theCol || aPlant->mRow != theRow)
                continue;
            if (aKind == 2 && aPlant->mSeedType == SeedType::SEED_MEGA_DOOM)
                continue;   // it can stand in lava
            aPlant->Die();
        }
        GridItem* aCrater = theBoard->AddACrater(theCol, theRow);
        aCrater->mGridItemCounter = CRATER_KEEP_TICKS;
        if (aKind == 2)
            aCrater->mSeedType = SeedType::SEED_MEGA_DOOM;   // marks it as lava (MegaDoom.cpp)
        aTile.mCrater = aKind;
        TileFoley(aApp, FoleyType::FOLEY_DIRT_RISE);
        return true;
    }
    case TILE_TOOL_DELETE:
    {
        if (aTile.mCrater != 0)
        {
            if (GridItem* aCrater = theBoard->GetCraterAt(theCol, theRow))
                aCrater->GridItemDie();
        }
        bool aHadSnow = Blizzard_SnowAt(theCol, theRow) > 0;
        Blizzard_ClearSnow(theCol, theRow);
        if (aTile.mGround == GROUND_NONE && !aTile.mFog && !aTile.mMine && !aTile.mEndangered && aTile.mCrater == 0 && !aTile.mTrampoline && aTile.mPortal == 0)
        {
            if (aHadSnow)
                TileFoley(aApp, FoleyType::FOLEY_USE_SHOVEL);
            return aHadSnow;
        }        if (aTile.mGround != GROUND_NONE)
            SetGround(theBoard, theCol, theRow, GROUND_NONE);
        KillDigReanim(theBoard, aTile);
        bool aBlowing = aTile.mFogBlow > 0;
        int aBlowFrames = aTile.mFogBlow, aBlowAlpha = aTile.mFogAlpha;
        aTile = SandboxTile();
        aTile.mOriginal = theBoard->mGridSquareType[theCol][theRow];
        if (aBlowing)   // let a fog cloud that's already blowing away finish
        {
            aTile.mFogBlow = aBlowFrames;
            aTile.mFogAlpha = aBlowAlpha;
        }
        TileFoley(aApp, FoleyType::FOLEY_USE_SHOVEL);
        return true;
    }
    default:
        return false;
    }
}

void SandboxTiles_ToolsAt(int theCol, int theRow, std::vector<int>& theTools)
{
    theTools.clear();
    if (!OnGrid(theCol, theRow))
        return;
    const SandboxTile& aTile = gTiles[theCol][theRow];
    switch (aTile.mGround)
    {
    case GROUND_AIR:   theTools.push_back(TILE_TOOL_AIR);   break;
    case GROUND_DIRT:  theTools.push_back(TILE_TOOL_DIRT);  break;
    case GROUND_GRASS: theTools.push_back(TILE_TOOL_GRASS); break;
    case GROUND_SAND:  theTools.push_back(TILE_TOOL_SAND);  break;
    case GROUND_ICE:   theTools.push_back(TILE_TOOL_ICE);   break;
    case GROUND_LAVA:  theTools.push_back(TILE_TOOL_LAVA);  break;
    case GROUND_STONE: theTools.push_back(TILE_TOOL_STONE); break;
    case GROUND_MUD:   theTools.push_back(TILE_TOOL_MUD);   break;
    case GROUND_SWAMP: theTools.push_back(TILE_TOOL_SWAMP); break;
    case GROUND_TALLGRASS: theTools.push_back(TILE_TOOL_TALL_GRASS); break;
    case GROUND_HOUSE: theTools.push_back(TILE_TOOL_HOUSE); break;
    case GROUND_WORK:  theTools.push_back(TILE_TOOL_WORK);  break;   // v2.51
    case GROUND_SHOP:  theTools.push_back(TILE_TOOL_SHOP);  break;   // v2.53
    case GROUND_WATER: theTools.push_back(TILE_TOOL_WATER); break;
    case GROUND_ROOF:  theTools.push_back(TILE_TOOL_ROOF);  break;
    default: break;
    }
    if (aTile.mFog)
        theTools.push_back(TILE_TOOL_FOG);
    if (aTile.mMine)
        theTools.push_back(aTile.mMineDir < 0 ? TILE_TOOL_MINE_UP : aTile.mMineDir > 0 ? TILE_TOOL_MINE_DOWN : TILE_TOOL_MINE);
    if (aTile.mEndangered)
        theTools.push_back(TILE_TOOL_ENDANGERED);
    if (aTile.mTrampoline)
        theTools.push_back(TILE_TOOL_TRAMPOLINE);   // v2.40
    if (aTile.mPortal != 0)
        theTools.push_back(aTile.mPortalKind == 2 ? (aTile.mPortalBack ? TILE_TOOL_PORTAL_SQUARE_BACK : TILE_TOOL_PORTAL_SQUARE) :
            (aTile.mPortalBack ? TILE_TOOL_PORTAL_BACK : TILE_TOOL_PORTAL));   // v2.40 (pairs form again in tile order when a map loads)
    if (aTile.mCrater != 0)
        theTools.push_back(aTile.mCrater == 2 ? TILE_TOOL_LAVA_CRATER : TILE_TOOL_CRATER);   // v2.34
    for (int i = Blizzard_SnowAt(theCol, theRow); i > 0; i--)
        theTools.push_back(TILE_TOOL_SNOW);   // v2.21: one entry per snow layer
}

void SandboxTiles_FillAll(Board* theBoard, int theTool)
{
    bool aWasQuiet = gQuiet;
    gQuiet = true;
    for (int y = 0; y < NumRows(theBoard); y++)
        for (int x = 0; x < MAX_GRID_SIZE_X; x++)
            SandboxTiles_Apply(theBoard, x, y, theTool);
    gQuiet = aWasQuiet;
    theBoard->mApp->PlayFoley(FoleyType::FOLEY_PLANT);
}
// ---- Rules ------------------------------------------------------------------------------

int SandboxTiles_PlantingRule(Board* theBoard, int theGridX, int theGridY, SeedType theSeedType, bool theHasSkyPot, bool theHasFlowerPot)
{
    if (!Active(theBoard) || !OnGrid(theGridX, theGridY))
        return -1;
    bool aFlies = theSeedType == SeedType::SEED_SKYSHOOTER || theSeedType == SeedType::SEED_SPINAPPLE || theSeedType == SeedType::SEED_SKY_POT;
    switch (gTiles[theGridX][theGridY].mGround)
    {
    case GROUND_AIR:
        if (aFlies || theHasSkyPot)
            return -1;
        return PlantingReason::PLANTING_NOT_HERE;             // nothing else grows on air, not even in a normal pot
    case GROUND_ROOF:
        if (theSeedType == SeedType::SEED_SPIKEWEED || theSeedType == SeedType::SEED_SPIKEROCK)
            return PlantingReason::PLANTING_NEEDS_GROUND;
        if (aFlies || theHasFlowerPot || theSeedType == SeedType::SEED_FLOWERPOT || Plant::IsFlying(theSeedType) ||
            theSeedType == SeedType::SEED_GHOST_PEPPER)   // v2.28: floats over the roof
            return -1;
        return PlantingReason::PLANTING_NEEDS_POT;
    case GROUND_HOUSE:  // v2.43: Crazy Dave's house
    case GROUND_WORK:   // v2.51: Crazy Dave's work
    case GROUND_SHOP:   // v2.53: the shop
    case GROUND_STONE:  // v2.40: a stone path
        return PlantingReason::PLANTING_NOT_HERE;
    case GROUND_LAVA:   // v2.33: like the Mega Doom-shroom's lava
        return theSeedType == SeedType::SEED_MEGA_DOOM ? -1 : PlantingReason::PLANTING_NOT_HERE;
    default:
        return -1;
    }
}

static int ZombieCenterX(Zombie* theZombie)
{
    return static_cast<int>(theZombie->mPosX + theZombie->mZombieRect.mX + theZombie->mZombieRect.mWidth / 2.0f);
}

static TileGround GroundUnderZombie(Zombie* theZombie)
{
    Board* aBoard = theZombie->mBoard;
    if (!Active(aBoard) || theZombie->mRow < 0 || theZombie->mRow >= MAX_GRID_SIZE_Y)
        return GROUND_NONE;
    int aCenter = ZombieCenterX(theZombie);
    if (aCenter < LAWN_XMIN || aCenter >= LAWN_XMIN + MAX_GRID_SIZE_X * 80)
        return GROUND_NONE;
    return gTiles[(aCenter - LAWN_XMIN) / 80][theZombie->mRow].mGround;
}

bool SandboxTiles_ZombieOverAir(Zombie* theZombie)
{
    return GroundUnderZombie(theZombie) == GROUND_AIR;
}

bool SandboxTiles_ZombieOverGrass(Zombie* theZombie)
{
    TileGround aGround = GroundUnderZombie(theZombie);
    return aGround == GROUND_GRASS || aGround == GROUND_STONE || aGround == GROUND_MUD || aGround == GROUND_TALLGRASS ||
        aGround == GROUND_HOUSE || aGround == GROUND_WORK || aGround == GROUND_SHOP;   // v2.40: solid ground too
}

bool SandboxTiles_IsIce(Board* theBoard, int theGridX, int theGridY)
{
    return Active(theBoard) && OnGrid(theGridX, theGridY) && gTiles[theGridX][theGridY].mGround == GROUND_ICE;
}

bool SandboxTiles_IsLava(Board* theBoard, int theGridX, int theGridY)
{
    return Active(theBoard) && OnGrid(theGridX, theGridY) && gTiles[theGridX][theGridY].mGround == GROUND_LAVA;
}

bool SandboxTiles_IsGrass(Board* theBoard, int theGridX, int theGridY)
{
    if (!Active(theBoard) || !OnGrid(theGridX, theGridY))
        return false;
    TileGround aGround = gTiles[theGridX][theGridY].mGround;
    return aGround == GROUND_GRASS || aGround == GROUND_MUD || aGround == GROUND_TALLGRASS;   // v2.40: mud and tall grass are plain ground too
}

// ---- Mining zones -------------------------------------------------------------------------

static bool CanBeMined(Zombie* theZombie)
{
    if (theZombie->mDead || theZombie->IsDeadOrDying() || !theZombie->IsOnBoard())
        return false;
    if (theZombie->mZombiePhase != ZombiePhase::PHASE_ZOMBIE_NORMAL && theZombie->mZombiePhase != ZombiePhase::PHASE_DOLPHIN_RIDING &&
        theZombie->mZombiePhase != ZombiePhase::PHASE_SNORKEL_WALKING_IN_POOL)
        return false;
    if (theZombie->mZombieHeight != ZombieHeight::HEIGHT_ZOMBIE_NORMAL || theZombie->IsFlying())
        return false;
    ZombieType aType = theZombie->mZombieType;
    if (aType == ZombieType::ZOMBIE_BOSS || aType == ZombieType::ZOMBIE_BUNGEE)
        return false;
    if (theZombie->mSkyDragon || theZombie->mSkyCarrier || theZombie->mSkyAttacker || theZombie->mSkyFall > 0 || theZombie->mSkyParachute)
        return false;
    return true;
}

static bool LaneOpen(Board* theBoard, Zombie* theZombie, int theRow)
{
    if (theRow < 0 || theRow >= NumRows(theBoard) || !theBoard->RowCanHaveZombies(theRow))
        return false;
    // a zombie that can't swim isn't sent into a pool lane
    if (theBoard->mPlantRow[theRow] == PlantRowType::PLANTROW_POOL && !Zombie::ZombieTypeCanGoInPool(theZombie->mZombieType))
        return false;
    return true;
}

static void MineEffect(Board* theBoard, int theCol, int theRow)
{
    Rect aRect = TileRect(theBoard, theCol, theRow);
    float aX = aRect.mX + 40.0f, aY = aRect.mY + aRect.mHeight - 20.0f;
    int aOrder = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, theRow, 0);
    if (theBoard->IsPoolSquare(theCol, theRow))
        theBoard->mApp->AddPvzpParticle(aX, aY, aOrder, ParticleEffect::PARTICLE_PLANTING_POOL);
    else
        theBoard->mApp->AddPvzpParticle(aX, aY, aOrder, ParticleEffect::PARTICLE_DIGGER_RISE);
}

static void MoveZombie(Board* theBoard, Zombie* theZombie, int theCol, int theFromRow, int theToRow)
{
    theZombie->SetRow(theToRow);
    theZombie->mPosY = theZombie->GetPosYBasedOnRow(theToRow);
    theZombie->mY = static_cast<int>(theZombie->mPosY);
    theZombie->mIsEating = false;
    MineEffect(theBoard, theCol, theFromRow);
    if (OnGrid(theCol, theToRow))
        MineEffect(theBoard, theCol, theToRow);
}

static void UpdateMines(Board* theBoard)
{
    bool aAnyMine = false;
    for (int x = 0; x < MAX_GRID_SIZE_X; x++)
        for (int y = 0; y < MAX_GRID_SIZE_Y; y++)
        {
            if (gTiles[x][y].mMineFlash > 0)
                gTiles[x][y].mMineFlash--;
            aAnyMine |= gTiles[x][y].mMine;
        }
    if (!aAnyMine)
    {
        gLastMine.clear();
        return;
    }

    std::unordered_map<unsigned int, int> aStillOnMine;
    for (Zombie* aZombie : theBoard->mZombies)
    {
        if (!CanBeMined(aZombie))
            continue;
        int aCenter = ZombieCenterX(aZombie);
        if (aCenter < LAWN_XMIN || aCenter >= LAWN_XMIN + MAX_GRID_SIZE_X * 80)
            continue;
        int aCol = (aCenter - LAWN_XMIN) / 80;
        int aRow = aZombie->mRow;
        if (!OnGrid(aCol, aRow) || !gTiles[aCol][aRow].mMine)
            continue;

        unsigned int aID = static_cast<unsigned int>(theBoard->ZombieGetID(aZombie));
        int aKey = aCol * 10 + aRow;
        auto aIt = gLastMine.find(aID);
        if (aIt != gLastMine.end() && aIt->second == aKey)
        {
            aStillOnMine[aID] = aKey;   // already moved here: it has to leave the zone first
            continue;
        }

        SandboxTile& aZone = gTiles[aCol][aRow];
        // Top/Bottom Mining always go their way (nothing happens if that lane isn't there);
        // the 50/50 roll goes the other way if its pick is off the lawn (or a lane it can't use)
        bool aDown = aZone.mMineDir != 0 ? aZone.mMineDir > 0 : Rand(2) == 0;
        int aTarget = aRow + (aDown ? MINE_JUMP : -MINE_JUMP);
        if (!LaneOpen(theBoard, aZombie, aTarget))
        {
            if (aZone.mMineDir != 0)
            {
                aStillOnMine[aID] = aKey;   // don't keep trying every tick
                continue;
            }
            aDown = !aDown;
            aTarget = aRow + (aDown ? MINE_JUMP : -MINE_JUMP);
            if (!LaneOpen(theBoard, aZombie, aTarget))
                continue;   // nowhere to go
        }

        SandboxTile& aTile = gTiles[aCol][aRow];
        aTile.mMineDown = aDown;
        aTile.mMineFlash = MINE_FLASH_FRAMES;
        MoveZombie(theBoard, aZombie, aCol, aRow, aTarget);
        theBoard->mApp->PlayFoley(theBoard->IsPoolSquare(aCol, aRow) ? FoleyType::FOLEY_ZOMBIE_ENTERING_WATER : FoleyType::FOLEY_DIRT_RISE);
        aStillOnMine[aID] = aCol * 10 + aTarget;   // a zone where it lands doesn't throw it straight back
    }
    gLastMine.swap(aStillOnMine);
}

// ---- Sand (v2.16) --------------------------------------------------------------------------

// How far the nearest water is (1 = right next to it, counting diagonals), or 99 for none
static int WaterDistance(Board* theBoard, int theCol, int theRow)
{
    int aBest = 99;
    for (int y = 0; y < NumRows(theBoard); y++)
        for (int x = 0; x < MAX_GRID_SIZE_X; x++)
            if (theBoard->mGridSquareType[x][y] == GridSquareType::GRIDSQUARE_POOL)
                aBest = std::min(aBest, std::max(std::abs(x - theCol), std::abs(y - theRow)));
    return aBest;
}

static bool IsWetSand(Board* theBoard, int theCol, int theRow)
{
    return gTiles[theCol][theRow].mGround == GROUND_SAND && WaterDistance(theBoard, theCol, theRow) <= 1;
}

static bool IsHotSand(int theCol, int theRow)
{
    return gTiles[theCol][theRow].mGround == GROUND_SAND && gTiles[theCol][theRow].mSandHeat >= SAND_HOT_TICKS;
}

static bool WalksOnGround(Zombie* theZombie)
{
    if (theZombie->mDead || theZombie->IsDeadOrDying() || !theZombie->IsOnBoard())
        return false;
    if (theZombie->mZombieHeight != ZombieHeight::HEIGHT_ZOMBIE_NORMAL || theZombie->IsFlying() || theZombie->mZombiePhase == ZombiePhase::PHASE_RISING_FROM_GRAVE)
        return false;
    return !(theZombie->mSkyDragon || theZombie->mSkyCarrier || theZombie->mSkyAttacker || theZombie->mSkyFall > 0 || theZombie->mSkyParachute ||
        theZombie->mSandboxJetpack);
}

// v2.18: Wet Sand is sticky: a zombie walking on it only gets this much of each step (it no longer turns into water)
static const float WET_SAND_SLOW = 0.5f;

void SandboxTiles_OnPlantAdded(Board* theBoard, Plant* thePlant)
{
    (void)theBoard;
    (void)thePlant;   // (v2.16-2.17: Wet Sand crumbled into water when planted on)
}

static void UpdateSand(Board* theBoard)
{
    bool aSun = !theBoard->StageIsNight() && !CustomMaps_LawnStill();   // no sun at night, nothing bakes in the editor
    bool aAnySand = false;
    for (int y = 0; y < NumRows(theBoard); y++)
    {
        for (int x = 0; x < MAX_GRID_SIZE_X; x++)
        {
            SandboxTile& aTile = gTiles[x][y];

            if (aTile.mGround != GROUND_SAND)
                continue;
            aAnySand = true;
            if (aSun && WaterDistance(theBoard, x, y) >= 3)
                aTile.mSandHeat = std::min(aTile.mSandHeat + 1, SAND_HOT_TICKS);
            else
                aTile.mSandHeat = std::max(aTile.mSandHeat - 10, 0);   // water close by cools it off
        }
    }
    if (!aAnySand || CustomMaps_LawnStill())
    {
        gWetSandLastX.clear();
        return;
    }

    // wet sand slows the zombies walking on it: take back part of each step they took since last tick
    std::unordered_map<Zombie*, float> aOnWetSand;
    for (Zombie* aZombie : theBoard->mZombies)
    {
        if (!WalksOnGround(aZombie))
            continue;
        int aCenter = ZombieCenterX(aZombie);
        if (aCenter < LAWN_XMIN || aCenter >= LAWN_XMIN + MAX_GRID_SIZE_X * 80)
            continue;
        int aCol = (aCenter - LAWN_XMIN) / 80, aRow = aZombie->mRow;
        if (!OnGrid(aCol, aRow) || aRow >= NumRows(theBoard) || !IsWetSand(theBoard, aCol, aRow))
            continue;
        auto aLast = gWetSandLastX.find(aZombie);
        if (aLast != gWetSandLastX.end() && !aZombie->mIsEating)
        {
            float aStep = aZombie->mPosX - aLast->second;
            if (std::fabs(aStep) < 8.0f)   // a normal step, not a jump or a knockback
                aZombie->mPosX = aLast->second + aStep * WET_SAND_SLOW;
        }
        aOnWetSand[aZombie] = aZombie->mPosX;
    }
    gWetSandLastX.swap(aOnWetSand);

    // hot sand burns the zombies on it, like a Spikeweed
    for (int y = 0; y < NumRows(theBoard); y++)
    {
        for (int x = 0; x < MAX_GRID_SIZE_X; x++)
        {
            SandboxTile& aTile = gTiles[x][y];
            if (!IsHotSand(x, y))
            {
                aTile.mSandBurn = 0;
                continue;
            }
            if (aTile.mSandBurn > 0)
            {
                aTile.mSandBurn--;
                continue;
            }
            bool aHit = false;
            for (Zombie* aZombie : theBoard->mZombies)
            {
                if (!WalksOnGround(aZombie) || aZombie->mRow != y)
                    continue;
                int aCenter = ZombieCenterX(aZombie);
                if (aCenter < LAWN_XMIN + x * 80 || aCenter >= LAWN_XMIN + (x + 1) * 80)
                    continue;
                aZombie->TakeDamage(SAND_BURN_DAMAGE, 0U);
                aHit = true;
            }
            if (aHit)
            {
                aTile.mSandBurn = SAND_BURN_RATE;
                Rect aRect = TileRect(theBoard, x, y);
                theBoard->mApp->AddPvzpParticle(aRect.mX + 40.0f, aRect.mY + aRect.mHeight - 25.0f,
                    Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, y, 0), ParticleEffect::PARTICLE_POTATO_MINE_RISE);
            }
        }
    }
}

// ---- Ice and lava (v2.33) -----------------------------------------------------------------

static bool LavaAt(Board* theBoard, int theCol, int theRow)
{
    if (theCol < 0 || theCol >= MAX_GRID_SIZE_X || theRow < 0 || theRow >= NumRows(theBoard))
        return false;
    return gTiles[theCol][theRow].mGround == GROUND_LAVA || MegaDoom_IsLavaAt(theBoard, theCol, theRow);
}

static void UpdateIceAndLava(Board* theBoard)
{
    if (CustomMaps_LawnStill())
        return;
    // v2.35: ice right next to lava (or a lava crater) melts into water
    for (int y = 0; y < NumRows(theBoard); y++)
        for (int x = 0; x < MAX_GRID_SIZE_X; x++)
        {
            SandboxTile& aTile = gTiles[x][y];
            if (aTile.mGround != GROUND_ICE)
            {
                aTile.mIceMelt = 0;
                continue;
            }
            if (!LavaAt(theBoard, x - 1, y) && !LavaAt(theBoard, x + 1, y) && !LavaAt(theBoard, x, y - 1) && !LavaAt(theBoard, x, y + 1))
            {
                aTile.mIceMelt = 0;
                continue;
            }
            if (++aTile.mIceMelt < ICE_MELT_TICKS)
                continue;
            Rect aRect = TileRect(theBoard, x, y);
            SandboxTiles_Apply(theBoard, x, y, TILE_TOOL_WATER);   // plants on it fall in
            theBoard->mApp->AddPvzpParticle(aRect.mX + 40.0f, aRect.mY + aRect.mHeight / 2.0f,
                Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, y, 0), ParticleEffect::PARTICLE_ICE_TRAP_RELEASE);
        }
    // ice: ground zombies on it are chilled, and stay chilled a moment after they step off
    for (Zombie* aZombie : theBoard->mZombies)
    {
        if (!WalksOnGround(aZombie) || aZombie->mRow < 0 || aZombie->mRow >= NumRows(theBoard))
            continue;
        int aCenter = ZombieCenterX(aZombie);
        if (aCenter < LAWN_XMIN || aCenter >= LAWN_XMIN + MAX_GRID_SIZE_X * 80)
            continue;
        if (gTiles[(aCenter - LAWN_XMIN) / 80][aZombie->mRow].mGround != GROUND_ICE || !aZombie->CanBeChilled())
            continue;
        if (aZombie->mChilledCounter == 0)
        {
            aZombie->ApplyChill(false);               // the frozen sound and the slow walk
            aZombie->mChilledCounter = ICE_CHILL_TICKS;
        }
        else if (aZombie->mChilledCounter < ICE_CHILL_TICKS)
            aZombie->mChilledCounter = ICE_CHILL_TICKS;   // (a Snow Pea's longer chill is left alone)
    }

    // lava: burns the ground zombies on it, and thaws them
    for (int y = 0; y < NumRows(theBoard); y++)
    {
        for (int x = 0; x < MAX_GRID_SIZE_X; x++)
        {
            SandboxTile& aTile = gTiles[x][y];
            if (aTile.mGround != GROUND_LAVA)
                continue;
            if (aTile.mSandBurn > 0)
            {
                aTile.mSandBurn--;
                continue;
            }
            bool aHit = false;
            for (Zombie* aZombie : theBoard->mZombies)
            {
                if (!WalksOnGround(aZombie) || aZombie->mRow != y)
                    continue;
                int aCenter = ZombieCenterX(aZombie);
                if (aCenter < LAWN_XMIN + x * 80 || aCenter >= LAWN_XMIN + (x + 1) * 80)
                    continue;
                if (aZombie->mChilledCounter > 0)
                {
                    aZombie->mChilledCounter = 0;
                    aZombie->UpdateAnimSpeed();
                }
                aZombie->TakeDamage(LAVA_BURN_DAMAGE, 0U);
                aHit = true;
            }
            if (aHit)
            {
                aTile.mSandBurn = LAVA_BURN_RATE;
                Rect aRect = TileRect(theBoard, x, y);
                theBoard->mApp->AddPvzpParticle(aRect.mX + 40.0f, aRect.mY + aRect.mHeight - 30.0f,
                    Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, y, 0), ParticleEffect::PARTICLE_FIREBALL_DEATH);
            }
        }
    }
}

// v2.34: placed craters don't fade; one that's gone (Shift+F5, a ground change) is forgotten
static void KeepCraters(Board* theBoard)
{
    for (int y = 0; y < MAX_GRID_SIZE_Y; y++)
        for (int x = 0; x < MAX_GRID_SIZE_X; x++)
        {
            SandboxTile& aTile = gTiles[x][y];
            if (aTile.mCrater == 0)
                continue;
            GridItem* aCrater = theBoard->GetCraterAt(x, y);
            if (aCrater == nullptr)
            {
                aTile.mCrater = 0;
                continue;
            }
            aCrater->mGridItemCounter = std::max(aCrater->mGridItemCounter, CRATER_KEEP_TICKS);
        }
}

// ---- Stone, mud, swamp, tall grass, trampolines and portals (v2.40) ------------------------

static const float STONE_SPEED = 1.5f;
static const float MUD_SPEED = 0.35f;
static const float SWAMP_SPEED = 0.5f;
static const int MUD_STUCK_TICKS = 300;
static const int SWAMP_LINGER_TICKS = 200;
static const int SWAMP_SINK_TICKS = 3000;
static const int JUMP_TICKS = 60;
static const float JUMP_DIST = 120.0f;
static const float JUMP_HEIGHT = 70.0f;

struct TrampolineJump { int mTicks = 0; float mLift = 0.0f; float mDir = -1.0f; };
static std::unordered_map<Zombie*, float> gGroundLastX;
static std::unordered_map<Zombie*, int> gSwampLinger;
static std::unordered_map<Zombie*, int> gMudStuck;
static std::unordered_map<Zombie*, TrampolineJump> gJumps;
static std::unordered_map<unsigned int, int> gLastTrampoline;   // zombie ID -> the trampoline tile it bounced on
static std::unordered_map<unsigned int, int> gLastPortal;       // zombie ID -> the portal tile it came out of

static void ClearNewGroundState()
{
    gGroundLastX.clear();
    gSwampLinger.clear();
    gMudStuck.clear();
    gJumps.clear();
    gLastTrampoline.clear();
    gLastPortal.clear();
}

bool SandboxTiles_ZombieHidden(Zombie* theZombie)
{
    return theZombie != nullptr && WalksOnGround(theZombie) && GroundUnderZombie(theZombie) == GROUND_TALLGRASS;
}

static int ZombieCol(Zombie* theZombie)
{
    int aCenter = ZombieCenterX(theZombie);
    if (aCenter < LAWN_XMIN || aCenter >= LAWN_XMIN + MAX_GRID_SIZE_X * 80)
        return -1;
    return (aCenter - LAWN_XMIN) / 80;
}

static bool IsHeavyZombie(Zombie* theZombie)
{
    ZombieType aType = theZombie->mZombieType;
    return aType == ZombieType::ZOMBIE_GARGANTUAR || aType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR ||
        aType == ZombieType::ZOMBIE_ZAMBONI || aType == ZombieType::ZOMBIE_CATAPULT;
}

static void UpdateGroundSpeed(Board* theBoard)
{
    std::unordered_map<Zombie*, float> aLast;
    std::unordered_map<Zombie*, int> aLinger, aStuck;
    for (Zombie* aZombie : theBoard->mZombies)
    {
        if (!WalksOnGround(aZombie) || gJumps.count(aZombie) || aZombie->mRow < 0 || aZombie->mRow >= NumRows(theBoard))
            continue;
        int aCol = ZombieCol(aZombie);
        TileGround aGround = aCol >= 0 ? gTiles[aCol][aZombie->mRow].mGround : GROUND_NONE;
        float aFactor = 1.0f;
        if (aGround == GROUND_STONE)
            aFactor = STONE_SPEED;
        else if (aGround == GROUND_MUD)
        {
            int aTicks = gMudStuck.count(aZombie) ? gMudStuck[aZombie] + 1 : 1;
            aStuck[aZombie] = aTicks;
            aFactor = IsHeavyZombie(aZombie) && aTicks <= MUD_STUCK_TICKS ? 0.0f : MUD_SPEED;
        }
        if (aGround == GROUND_SWAMP)
        {
            aFactor = SWAMP_SPEED;
            aLinger[aZombie] = SWAMP_LINGER_TICKS;
        }
        else if (gSwampLinger.count(aZombie) && gSwampLinger[aZombie] > 0)
        {
            aFactor = std::min(aFactor, SWAMP_SPEED);   // still dripping with swamp muck
            aLinger[aZombie] = gSwampLinger[aZombie] - 1;
        }
        auto aIt = gGroundLastX.find(aZombie);
        if (aFactor != 1.0f && aIt != gGroundLastX.end() && !aZombie->mIsEating)
        {
            float aStep = aZombie->mPosX - aIt->second;
            if (std::fabs(aStep) < 8.0f)   // a normal step, not a jump or a knockback
                aZombie->mPosX = aIt->second + aStep * aFactor;
        }
        aLast[aZombie] = aZombie->mPosX;
    }
    gGroundLastX.swap(aLast);
    gSwampLinger.swap(aLinger);
    gMudStuck.swap(aStuck);

    // a Lily Pad on swamp water slowly sinks, with whatever is on it (mSandBurn counts the ticks)
    for (int y = 0; y < NumRows(theBoard); y++)
        for (int x = 0; x < MAX_GRID_SIZE_X; x++)
        {
            SandboxTile& aTile = gTiles[x][y];
            if (aTile.mGround != GROUND_SWAMP)
                continue;
            Plant* aPad = nullptr;
            for (Plant* aPlant : theBoard->mPlants)
                if (!aPlant->mDead && aPlant->mPlantCol == x && aPlant->mRow == y && aPlant->mSeedType == SeedType::SEED_LILYPAD)
                    aPad = aPlant;
            if (aPad == nullptr)
            {
                aTile.mSandBurn = 0;
                continue;
            }
            if (++aTile.mSandBurn < SWAMP_SINK_TICKS)
                continue;
            aTile.mSandBurn = 0;
            for (Plant* aPlant : theBoard->mPlants)
                if (!aPlant->mDead && aPlant->mPlantCol == x && aPlant->mRow == y)
                    aPlant->Die();
            Rect aRect = TileRect(theBoard, x, y);
            theBoard->mApp->AddPvzpParticle(aRect.mX + 40.0f, aRect.mY + aRect.mHeight - 25.0f,
                Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, y, 0), ParticleEffect::PARTICLE_PLANTING_POOL);
            theBoard->mApp->PlaySample(SOUND_ZOMBIESPLASH);
        }
}

static bool TallNutAt(Board* theBoard, int theCol, int theRow)
{
    if (theCol < 0 || theCol >= MAX_GRID_SIZE_X)
        return false;
    for (Plant* aPlant : theBoard->mPlants)
        if (!aPlant->mDead && aPlant->mPlantCol == theCol && aPlant->mRow == theRow && aPlant->mSeedType == SeedType::SEED_TALLNUT)
            return true;
    return false;
}

static void UpdateTrampolines(Board* theBoard)
{
    // zombies in the air: lifted on top of their own height, which is given back as they land
    for (auto aIt = gJumps.begin(); aIt != gJumps.end();)
    {
        Zombie* aZombie = aIt->first;
        TrampolineJump& aJump = aIt->second;
        if (aZombie->mDead || aZombie->IsDeadOrDying() || !aZombie->IsOnBoard())
        {
            aIt = gJumps.erase(aIt);
            continue;
        }
        aJump.mTicks++;
        float aLift = sinf(3.14159f * std::min(aJump.mTicks, JUMP_TICKS) / JUMP_TICKS) * JUMP_HEIGHT;
        aZombie->mAltitude += aLift - aJump.mLift;
        aJump.mLift = aLift;
        aZombie->mPosX += aJump.mDir * JUMP_DIST / JUMP_TICKS;
        if (aZombie->mIsEating)
            aZombie->StopEating();
        if (aJump.mTicks >= JUMP_TICKS)
        {
            aZombie->mAltitude -= aJump.mLift;
            aIt = gJumps.erase(aIt);
        }
        else
            ++aIt;
    }

    std::unordered_map<unsigned int, int> aStill;
    for (Zombie* aZombie : theBoard->mZombies)
    {
        if (!CanBeMined(aZombie) || gJumps.count(aZombie) || aZombie->mRow < 0 || aZombie->mRow >= NumRows(theBoard))
            continue;
        int aCol = ZombieCol(aZombie), aRow = aZombie->mRow;
        if (aCol < 0 || !gTiles[aCol][aRow].mTrampoline)
            continue;
        unsigned int aID = static_cast<unsigned int>(theBoard->ZombieGetID(aZombie));
        int aKey = aCol * 10 + aRow;
        aStill[aID] = aKey;
        auto aLast = gLastTrampoline.find(aID);
        if (aLast != gLastTrampoline.end() && aLast->second == aKey)
            continue;   // once per visit
        float aDir = aZombie->mMindControlled ? 1.0f : -1.0f;
        if (TallNutAt(theBoard, aCol + static_cast<int>(aDir), aRow))
        {
            theBoard->mApp->PlaySample(SOUND_BONK);   // too tall to bounce over
            continue;
        }
        TrampolineJump aJump;
        aJump.mDir = aDir;
        gJumps[aZombie] = aJump;
        theBoard->mApp->PlaySample(SOUND_BOING);
    }
    gLastTrampoline.swap(aStill);
}

static void UpdatePortals(Board* theBoard)
{
    std::unordered_map<unsigned int, int> aStill;
    for (Zombie* aZombie : theBoard->mZombies)
    {
        if (!CanBeMined(aZombie) || gJumps.count(aZombie) || aZombie->mRow < 0 || aZombie->mRow >= NumRows(theBoard))
            continue;
        int aCol = ZombieCol(aZombie), aRow = aZombie->mRow;
        if (aCol < 0 || gTiles[aCol][aRow].mPortal == 0)
            continue;
        unsigned int aID = static_cast<unsigned int>(theBoard->ZombieGetID(aZombie));
        int aKey = aCol * 10 + aRow;
        auto aLast = gLastPortal.find(aID);
        if (aLast != gLastPortal.end() && aLast->second == aKey)
        {
            aStill[aID] = aKey;   // just came out here: it has to walk off first
            continue;
        }
        int aPair = gTiles[aCol][aRow].mPortal, aToCol = -1, aToRow = -1;
        for (int y = 0; y < NumRows(theBoard); y++)
            for (int x = 0; x < MAX_GRID_SIZE_X; x++)
                if (gTiles[x][y].mPortal == aPair && (x != aCol || y != aRow))
                {
                    aToCol = x;
                    aToRow = y;
                }
        if (aToCol < 0 || (aToRow != aRow && !LaneOpen(theBoard, aZombie, aToRow)))
            continue;   // a lone portal, or a lane it can't use
        if (aZombie->mIsEating)
            aZombie->StopEating();
        aZombie->mPosX += (aToCol - aCol) * 80.0f;
        if (aToRow != aRow)
        {
            aZombie->SetRow(aToRow);
            aZombie->mPosY = aZombie->GetPosYBasedOnRow(aToRow);
            aZombie->mY = static_cast<int>(aZombie->mPosY);
        }
        aZombie->mX = static_cast<int>(aZombie->mPosX);
        if (gTiles[aCol][aRow].mPortalBack || gTiles[aToCol][aToRow].mPortalBack)
            aZombie->mSandboxFlip = !aZombie->mSandboxFlip;   // v2.43: a backwards portal turns it around
        gGroundLastX.erase(aZombie);
        aStill[aID] = aToCol * 10 + aToRow;
        Rect aRect = TileRect(theBoard, aToCol, aToRow);
        theBoard->mApp->AddPvzpParticle(aRect.mX + 40.0f, aRect.mY + aRect.mHeight / 2.0f,
            Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, aToRow, 0),
            gTiles[aToCol][aToRow].mPortalKind == 2 ? ParticleEffect::PARTICLE_PORTAL_SQUARE : ParticleEffect::PARTICLE_PORTAL_CIRCLE);
        theBoard->mApp->PlaySample(SOUND_PORTAL);
    }
    gLastPortal.swap(aStill);

    // v2.42: shots flying straight (or backwards) through a portal come out of its partner, like Portal Combat.
    // mLastPortalX holds the tile it came out of (+1000), so it doesn't bounce straight back.
    for (Projectile* aShot : theBoard->mProjectiles)
    {
        if (aShot->mDead || (aShot->mMotionType != ProjectileMotion::MOTION_STRAIGHT && aShot->mMotionType != ProjectileMotion::MOTION_BACKWARDS))
            continue;
        int aRow = aShot->mRow;
        if (aRow < 0 || aRow >= NumRows(theBoard))
            continue;
        Rect aShotRect = aShot->GetProjectileRect();
        int aShotX = aShotRect.mX + aShotRect.mWidth / 2;
        if (aShotX < LAWN_XMIN || aShotX >= LAWN_XMIN + MAX_GRID_SIZE_X * 80)
            continue;
        int aCol = (aShotX - LAWN_XMIN) / 80;
        int aPair = gTiles[aCol][aRow].mPortal;
        if (aPair == 0 || aShot->mLastPortalX == 1000 + aCol * 10 + aRow)
            continue;
        if (std::abs(aShotX - (theBoard->GridToPixelX(aCol, aRow) + 40)) > 30)
            continue;   // wait until it's in the middle of the portal
        int aToCol = -1, aToRow = -1;
        for (int y = 0; y < NumRows(theBoard); y++)
            for (int x = 0; x < MAX_GRID_SIZE_X; x++)
                if (gTiles[x][y].mPortal == aPair && (x != aCol || y != aRow))
                {
                    aToCol = x;
                    aToRow = y;
                }
        if (aToCol < 0)
            continue;   // a lone portal
        float aDX = static_cast<float>(theBoard->GridToPixelX(aToCol, aToRow) + 40 - aShotX);
        float aDY = static_cast<float>(theBoard->GridToPixelY(aToCol, aToRow) - theBoard->GridToPixelY(aCol, aRow));
        aShot->mPosX += aDX;
        aShot->mX = static_cast<int>(aShot->mPosX);
        aShot->mPosY += aDY;
        aShot->mY = static_cast<int>(aShot->mPosY);
        aShot->mShadowY += aDY;
        aShot->mRow = aToRow;
        aShot->mLastPortalX = 1000 + aToCol * 10 + aToRow;
        if (gTiles[aCol][aRow].mPortalBack || gTiles[aToCol][aToRow].mPortalBack)   // v2.43: flies back the way it came
            aShot->mMotionType = aShot->mMotionType == ProjectileMotion::MOTION_STRAIGHT ? ProjectileMotion::MOTION_BACKWARDS : ProjectileMotion::MOTION_STRAIGHT;
        aShot->mRenderOrder = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PROJECTILE, aToRow, 0);
    }
}

static void UpdateNewGrounds(Board* theBoard)
{
    if (CustomMaps_LawnStill())
    {
        gGroundLastX.clear();
        return;
    }
    UpdateTrampolines(theBoard);
    UpdatePortals(theBoard);
    UpdateGroundSpeed(theBoard);
}

// ---- Endangered tiles (v2.16) ---------------------------------------------------------------

static bool gEndangeredLost = false;

void SandboxTiles_PlantDied(Plant* thePlant)
{
    Board* aBoard = thePlant->mBoard;
    if (thePlant->mDead || !Active(aBoard) || CustomMaps_LawnStill() || !OnGrid(thePlant->mPlantCol, thePlant->mRow))
        return;
    if (!gTiles[thePlant->mPlantCol][thePlant->mRow].mEndangered || aBoard->mApp->mGameScene != GameScenes::SCENE_PLAYING)
        return;
    if (thePlant->mPlantHealth <= 0 || thePlant->mSquished)
        gEndangeredLost = true;   // eaten or squashed (not dug up with the shovel)
}

static void UpdateEndangered(Board* theBoard)
{
    if (gEndangeredFlash > 0)
        gEndangeredFlash--;
    if (!gEndangeredLost)
        return;
    gEndangeredLost = false;
    if (CustomMaps_IsPlaying())
        theBoard->ZombiesWon(nullptr);   // like the Endangered challenge: the level is lost
    else
    {
        gEndangeredFlash = 300;          // Sandbox can't be lost: just say so
        theBoard->mApp->PlaySample(SOUND_BUZZER);
    }
}

void SandboxTiles_DrawOverlay(Board* theBoard, Graphics* g)
{
    if (!Active(theBoard) || gEndangeredFlash <= 0)
        return;
    int aAlpha = std::min(255, gEndangeredFlash * 6);
    g->SetColor(Color(0, 0, 0, aAlpha / 2));
    g->FillRect(200, 250, 400, 60);
    PvzpDrawString(g, "ENDANGERED PLANT LOST!", 400, 290, FONT_HOUSEOFTERROR28, Color(255, 90, 70, aAlpha), DS_ALIGN_CENTER);
}

// ---- Fog ----------------------------------------------------------------------------------

static bool FogClearedByPlant(Board* theBoard, int theCol, int theRow)
{
    for (Plant* aPlant : theBoard->mPlants)
    {
        if (aPlant->mDead || aPlant->NotOnGround())
            continue;
        int aDistX = std::abs(aPlant->mPlantCol - theCol);
        int aDistY = std::abs(aPlant->mRow - theRow);
        if (aPlant->mSeedType == SeedType::SEED_PLANTERN && aDistX <= 3 && aDistY <= 2 && aDistX + aDistY != 5)
            return true;   // the same shape the Plantern lights up in real fog
        if (aPlant->mSeedType == SeedType::SEED_TORCHWOOD && aDistX + aDistY <= 1)
            return true;
    }
    return false;
}

static void UpdateFog(Board* theBoard)
{
    for (int x = 0; x < MAX_GRID_SIZE_X; x++)
    {
        for (int y = 0; y < MAX_GRID_SIZE_Y; y++)
        {
            SandboxTile& aTile = gTiles[x][y];
            if (aTile.mFogBlow > 0)
            {
                if (++aTile.mFogBlow >= FOG_BLOW_FRAMES)
                {
                    aTile.mFogBlow = 0;
                    aTile.mFogAlpha = 0;
                }
                continue;
            }
            if (!aTile.mFog)
                continue;
            if (FogClearedByPlant(theBoard, x, y))
                aTile.mFogAlpha = std::max(aTile.mFogAlpha - 6, 0);
            else
                aTile.mFogAlpha = std::min(aTile.mFogAlpha + 3, 255);
        }
    }
}

void SandboxTiles_BlowFog(Board* theBoard)
{
    if (!Active(theBoard))
        return;
    for (int x = 0; x < MAX_GRID_SIZE_X; x++)
    {
        for (int y = 0; y < MAX_GRID_SIZE_Y; y++)
        {
            SandboxTile& aTile = gTiles[x][y];
            if (!aTile.mFog)
                continue;
            aTile.mFog = false;   // gone for good
            aTile.mFogBlow = 1;   // drifts off to the right as it fades
        }
    }
}

bool SandboxTiles_HasFog(Board* theBoard)
{
    if (!Active(theBoard))
        return false;
    for (int x = 0; x < MAX_GRID_SIZE_X; x++)
        for (int y = 0; y < MAX_GRID_SIZE_Y; y++)
            if (gTiles[x][y].mFog || gTiles[x][y].mFogBlow > 0 || gTiles[x][y].mGround == GROUND_TALLGRASS)
                return true;   // v2.40: tall grass draws its front blades on the fog layer too
    return false;
}

void SandboxTiles_Update(Board* theBoard)
{
    if (!Active(theBoard))
        return;
    UpdateFog(theBoard);
    if (theBoard->mApp->mGameScene == GameScenes::SCENE_PLAYING)
    {
        if (!CustomMaps_LawnStill())   // the Map Editor keeps everything still
            UpdateMines(theBoard);
        UpdateSand(theBoard);         // v2.16
        UpdateIceAndLava(theBoard);   // v2.33
        KeepCraters(theBoard);        // v2.34
        UpdateNewGrounds(theBoard);   // v2.40: stone, mud, swamp, trampolines, portals
        UpdateEndangered(theBoard);
    }

    UpdateDaves(theBoard);   // v2.43: Crazy Dave's houses

    // the Digger zombies digging away in land mining zones
    for (int x = 0; x < MAX_GRID_SIZE_X; x++)
    {
        for (int y = 0; y < MAX_GRID_SIZE_Y; y++)
        {
            SandboxTile& aTile = gTiles[x][y];
            // v2.41: a portal tile keeps a Portal Combat portal: it appears, then pulses
            Reanimation* aPortal = theBoard->mApp->ReanimationTryToGet(aTile.mPortalReanim);
            if (aTile.mPortal == 0)
            {
                if (aPortal)
                    aPortal->ReanimationDie();
                aTile.mPortalReanim = ReanimationID::REANIMATIONID_NULL;
            }
            else
            {
                ReanimationType aType = aTile.mPortalKind == 2 ? ReanimationType::REANIM_PORTAL_SQUARE : ReanimationType::REANIM_PORTAL_CIRCLE;
                if (aPortal == nullptr)
                {
                    ReanimatorEnsureDefinitionLoaded(aType, true);
                    aPortal = theBoard->mApp->AddReanimation(PortalX(theBoard, x, aTile.mPortalKind == 2), PortalY(theBoard, x, y, aTile.mPortalKind == 2), 0, aType);
                    if (aPortal)
                    {
                        aPortal->mIsAttachment = true;   // drawn and updated here
                        aPortal->PlayReanim("anim_appear", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 12.0f);
                        aTile.mPortalReanim = theBoard->mApp->ReanimationGetID(aPortal);
                    }
                }
                if (aPortal)
                {
                    if (aPortal->mLoopType == ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD && aPortal->mLoopCount > 0)
                        aPortal->PlayReanim("anim_pulse", ReanimLoopType::REANIM_LOOP, 0, 12.0f);
                    aPortal->Update();
                }
            }
            bool aWantDigger = aTile.mMine && !theBoard->IsPoolSquare(x, y);
            Reanimation* aReanim = theBoard->mApp->ReanimationTryToGet(aTile.mDigReanim);
            if (!aWantDigger)
            {
                if (aReanim)
                    KillDigReanim(theBoard, aTile);
                continue;
            }
            if (aReanim == nullptr)
            {
                ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_DIGGER, true);
                aReanim = theBoard->mApp->AddReanimation(0.0f, 0.0f, 0, ReanimationType::REANIM_DIGGER);
                if (aReanim == nullptr)
                    continue;
                aReanim->mIsAttachment = true;   // drawn and updated here, under the plants
                aReanim->PlayReanim("anim_dig", ReanimLoopType::REANIM_LOOP, 0, 12.0f);
                aReanim->mAnimTime = static_cast<float>((x * 3 + y * 5) % 10) / 10.0f;   // not all in step
                aTile.mDigReanim = theBoard->mApp->ReanimationGetID(aReanim);
            }
            aReanim->Update();
        }
    }
}

// ---- Crazy Dave's houses (v2.43) ---------------------------------------------------------------

static const float DAVE_SPEED = 0.7f;
static const float DAVE_SPRINT = 3.0f;       // v2.46: running home from a zombie
static const int DAVE_SCARED_TICKS = 70;     // v2.46: how long he stands there with the "?"
static const float DAVE_SCALE = 0.12f;   // v2.44: was 0.2, too big
// where Dave's feet are in his reanimation at full size (he's drawn at 0,0 on the screen normally): a guess
static const float DAVE_FEET_X = 120.0f;
static const float DAVE_FEET_Y = 875.0f;   // v2.45: 560 put him about 38 px too low (screenshot)

static void DaveSpot(Board* theBoard, int theCol, int theRow, float& theX, float& theY)
{
    Rect aRect = TileRect(theBoard, theCol, theRow);
    theX = aRect.mX + 40.0f;
    theY = aRect.mY + aRect.mHeight - 12.0f;
}

// the Stone path tiles joined to a house, side by side
static void DavePaths(Board* theBoard, int theHouseCol, int theHouseRow, bool thePath[MAX_GRID_SIZE_X][MAX_GRID_SIZE_Y])
{
    for (int x = 0; x < MAX_GRID_SIZE_X; x++)
        for (int y = 0; y < MAX_GRID_SIZE_Y; y++)
            thePath[x][y] = false;
    int aQueue[MAX_GRID_SIZE_X * MAX_GRID_SIZE_Y + 1];
    int aHead = 0, aTail = 0;
    aQueue[aTail++] = theHouseCol * 10 + theHouseRow;
    static const int kDX[4] = { 1, -1, 0, 0 }, kDY[4] = { 0, 0, 1, -1 };
    while (aHead < aTail)
    {
        int aCol = aQueue[aHead] / 10, aRow = aQueue[aHead] % 10;
        aHead++;
        for (int d = 0; d < 4; d++)
        {
            int x = aCol + kDX[d], y = aRow + kDY[d];
            if (x < 0 || x >= MAX_GRID_SIZE_X || y < 0 || y >= NumRows(theBoard) || thePath[x][y] || gTiles[x][y].mGround != GROUND_STONE)
                continue;
            thePath[x][y] = true;
            aQueue[aTail++] = x * 10 + y;
        }
    }
}

// v2.46: an enemy zombie close to a spot (same height on the lawn, within theRange across)
static bool ZombieNearSpot(Board* theBoard, float theX, float theY, float theRange)
{
    for (Zombie* aZombie : theBoard->mZombies)
    {
        if (aZombie->mDead || aZombie->IsDeadOrDying() || !aZombie->IsOnBoard() || aZombie->mMindControlled)
            continue;
        if (aZombie->mRow < 0 || aZombie->mRow >= NumRows(theBoard))
            continue;
        float aZX, aZY;
        Rect aRect = TileRect(theBoard, 0, aZombie->mRow);
        aZX = static_cast<float>(ZombieCenterX(aZombie));
        aZY = aRect.mY + aRect.mHeight - 12.0f;
        if (std::fabs(aZX - theX) < theRange && std::fabs(aZY - theY) < 60.0f)
            return true;
    }
    return false;
}

// v2.47: an enemy zombie anywhere on the lawn
static bool AnyEnemyZombie(Board* theBoard)
{
    for (Zombie* aZombie : theBoard->mZombies)
        if (!aZombie->mDead && !aZombie->IsDeadOrDying() && aZombie->IsOnBoard() && !aZombie->mMindControlled)
            return true;
    return false;
}

// ---- v2.51: Crazy Dave's work; v2.52 (Sandbox v2.53): he saves for a plant, buys it at the shop, plants it ----
static const int DAVE_WORK_TICKS = 1500;   // 15 seconds inside
static const int DAVE_PAY_TICKS = 15;      // $1 each, so $100 a visit
static const int DAVE_SHOP_TICKS = 300;    // v2.53: 3 seconds in the shop
enum { ERRAND_NONE, ERRAND_WORK, ERRAND_SHOP, ERRAND_PLANT };

static bool IsGroundAt(Board* theBoard, int theCol, int theRow, TileGround theGround)
{
    return theCol >= 0 && theCol < MAX_GRID_SIZE_X && theRow >= 0 && theRow < NumRows(theBoard) && gTiles[theCol][theRow].mGround == theGround;
}

static bool IsBuilding(Board* theBoard, int theCol, int theRow)
{
    return IsGroundAt(theBoard, theCol, theRow, GROUND_WORK) || IsGroundAt(theBoard, theCol, theRow, GROUND_SHOP);
}

// a Dave can walk on his paths and his own house
static bool DaveCanWalk(Board* theBoard, int theCol, int theRow, int theHouseCol, int theHouseRow, bool thePath[MAX_GRID_SIZE_X][MAX_GRID_SIZE_Y])
{
    if (theCol < 0 || theCol >= MAX_GRID_SIZE_X || theRow < 0 || theRow >= NumRows(theBoard))
        return false;
    return thePath[theCol][theRow] || (theCol == theHouseCol && theRow == theHouseRow);
}

static int DavePrice(int theSeed)
{
    return std::max(25, Plant::GetCost(static_cast<SeedType>(theSeed), SeedType::SEED_NONE));
}

static int DaveRandomPlant()
{
    std::vector<int> aSeeds;   // one of the 40 plants of the normal game, not the water ones
    for (int s = SeedType::SEED_PEASHOOTER; s <= SeedType::SEED_MELONPULT; s++)
        if (!Plant::IsAquatic(static_cast<SeedType>(s)))
            aSeeds.push_back(s);
    return aSeeds[Rand(static_cast<int>(aSeeds.size()))];
}

// the next tile on the shortest walk from (theCol, theRow) to a tile, over his paths
static bool DaveStepTo(Board* theBoard, int theHouseCol, int theHouseRow, bool thePath[MAX_GRID_SIZE_X][MAX_GRID_SIZE_Y],
    int theGoCol, int theGoRow, int theCol, int theRow, int& theToCol, int& theToRow)
{
    int aDist[MAX_GRID_SIZE_X][MAX_GRID_SIZE_Y];
    for (int x = 0; x < MAX_GRID_SIZE_X; x++)
        for (int y = 0; y < MAX_GRID_SIZE_Y; y++)
            aDist[x][y] = -1;
    int aQueue[MAX_GRID_SIZE_X * MAX_GRID_SIZE_Y + 1];
    int aHead = 0, aTail = 0;
    aDist[theGoCol][theGoRow] = 0;
    aQueue[aTail++] = theGoCol * 10 + theGoRow;
    static const int kDX[4] = { 1, -1, 0, 0 }, kDY[4] = { 0, 0, 1, -1 };
    while (aHead < aTail)
    {
        int aCol = aQueue[aHead] / 10, aRow = aQueue[aHead] % 10;
        aHead++;
        for (int d = 0; d < 4; d++)
        {
            int x = aCol + kDX[d], y = aRow + kDY[d];
            if (!DaveCanWalk(theBoard, x, y, theHouseCol, theHouseRow, thePath) || aDist[x][y] >= 0)
                continue;
            aDist[x][y] = aDist[aCol][aRow] + 1;
            aQueue[aTail++] = x * 10 + y;
        }
    }
    if (aDist[theCol][theRow] <= 0)
        return false;
    for (int d = 0; d < 4; d++)
    {
        int x = theCol + kDX[d], y = theRow + kDY[d];
        if (x >= 0 && x < MAX_GRID_SIZE_X && y >= 0 && y < NumRows(theBoard) && aDist[x][y] == aDist[theCol][theRow] - 1)
        {
            theToCol = x;
            theToRow = y;
            return true;
        }
    }
    return false;
}

// a work or shop tile touching his house or one of his paths
static bool DavePickBuilding(Board* theBoard, int theHouseCol, int theHouseRow, bool thePath[MAX_GRID_SIZE_X][MAX_GRID_SIZE_Y],
    TileGround theKind, int& theCol, int& theRow)
{
    int aCols[MAX_GRID_SIZE_X * MAX_GRID_SIZE_Y], aRows[MAX_GRID_SIZE_X * MAX_GRID_SIZE_Y], aNum = 0;
    static const int kDX[4] = { 1, -1, 0, 0 }, kDY[4] = { 0, 0, 1, -1 };
    for (int x = 0; x < MAX_GRID_SIZE_X; x++)
        for (int y = 0; y < NumRows(theBoard); y++)
        {
            if (gTiles[x][y].mGround != theKind)
                continue;
            for (int d = 0; d < 4; d++)
                if (DaveCanWalk(theBoard, x + kDX[d], y + kDY[d], theHouseCol, theHouseRow, thePath))
                {
                    aCols[aNum] = x;
                    aRows[aNum] = y;
                    aNum++;
                    break;
                }
        }
    if (aNum == 0)
        return false;
    int k = Rand(aNum);
    theCol = aCols[k];
    theRow = aRows[k];
    return true;
}

static bool DaveCanPlantAt(Board* theBoard, int theCol, int theRow, int theSeed)
{
    if (theCol < 0 || theCol >= MAX_GRID_SIZE_X || theRow < 0 || theRow >= NumRows(theBoard))
        return false;
    return theBoard->CanPlantAt(theCol, theRow, static_cast<SeedType>(theSeed)) == PlantingReason::PLANTING_OK;
}

// a random tile next to his paths where his plant can go, and the tile he stands on to plant it
static bool DavePickPlantSpot(Board* theBoard, int theHouseCol, int theHouseRow, bool thePath[MAX_GRID_SIZE_X][MAX_GRID_SIZE_Y],
    int theSeed, int& theSpotCol, int& theSpotRow, int& theStandCol, int& theStandRow)
{
    int aFound[MAX_GRID_SIZE_X * MAX_GRID_SIZE_Y * 4][4], aNum = 0;
    static const int kDX[4] = { 1, -1, 0, 0 }, kDY[4] = { 0, 0, 1, -1 };
    for (int x = 0; x < MAX_GRID_SIZE_X; x++)
        for (int y = 0; y < NumRows(theBoard); y++)
        {
            if (!DaveCanWalk(theBoard, x, y, theHouseCol, theHouseRow, thePath))
                continue;
            for (int d = 0; d < 4; d++)
                if (DaveCanPlantAt(theBoard, x + kDX[d], y + kDY[d], theSeed))
                {
                    aFound[aNum][0] = x + kDX[d];
                    aFound[aNum][1] = y + kDY[d];
                    aFound[aNum][2] = x;
                    aFound[aNum][3] = y;
                    aNum++;
                }
        }
    if (aNum == 0)
        return false;
    int k = Rand(aNum);
    theSpotCol = aFound[k][0];
    theSpotRow = aFound[k][1];
    theStandCol = aFound[k][2];
    theStandRow = aFound[k][3];
    return true;
}

// what he sets out to do next
static bool DaveChooseErrand(Board* theBoard, SandboxTile& theDave, int hx, int hy, bool thePath[MAX_GRID_SIZE_X][MAX_GRID_SIZE_Y])
{
    if (theDave.mDaveWant < 0 && theDave.mDaveCarry < 0)
        theDave.mDaveWant = DaveRandomPlant();
    theDave.mDaveErrand = ERRAND_NONE;
    int c = -1, r = -1;
    if (theDave.mDaveCarry >= 0)
    {
        int sc, sr;
        if (DavePickPlantSpot(theBoard, hx, hy, thePath, theDave.mDaveCarry, sc, sr, c, r))
        {
            theDave.mDaveErrand = ERRAND_PLANT;
            theDave.mDavePlantCol = sc;
            theDave.mDavePlantRow = sr;
        }
    }
    else if (theDave.mDaveMoney >= DavePrice(theDave.mDaveWant))
    {
        if (DavePickBuilding(theBoard, hx, hy, thePath, GROUND_SHOP, c, r))
            theDave.mDaveErrand = ERRAND_SHOP;
    }
    else if (DavePickBuilding(theBoard, hx, hy, thePath, GROUND_WORK, c, r))
        theDave.mDaveErrand = ERRAND_WORK;
    if (theDave.mDaveErrand != ERRAND_NONE)
    {
        theDave.mDaveGoCol = c;
        theDave.mDaveGoRow = r;
    }
    return theDave.mDaveErrand != ERRAND_NONE;
}

static bool DaveErrandOk(Board* theBoard, SandboxTile& theDave, int hx, int hy, bool thePath[MAX_GRID_SIZE_X][MAX_GRID_SIZE_Y])
{
    switch (theDave.mDaveErrand)
    {
    case ERRAND_WORK:  return IsGroundAt(theBoard, theDave.mDaveGoCol, theDave.mDaveGoRow, GROUND_WORK);
    case ERRAND_SHOP:  return IsGroundAt(theBoard, theDave.mDaveGoCol, theDave.mDaveGoRow, GROUND_SHOP);
    case ERRAND_PLANT: return theDave.mDaveCarry >= 0 && DaveCanWalk(theBoard, theDave.mDaveGoCol, theDave.mDaveGoRow, hx, hy, thePath) &&
        DaveCanPlantAt(theBoard, theDave.mDavePlantCol, theDave.mDavePlantRow, theDave.mDaveCarry);
    default:           return false;
    }
}

static void DavePlant(Board* theBoard, SandboxTile& theDave)
{
    if (theDave.mDaveCarry >= 0 && DaveCanPlantAt(theBoard, theDave.mDavePlantCol, theDave.mDavePlantRow, theDave.mDaveCarry))
    {
        theBoard->AddPlant(theDave.mDavePlantCol, theDave.mDavePlantRow, static_cast<SeedType>(theDave.mDaveCarry));
        theBoard->mApp->PlayFoley(FoleyType::FOLEY_PLANT);
        theDave.mDaveCarry = -1;
        theDave.mDaveWait = 80;
    }
    theDave.mDaveErrand = ERRAND_NONE;
}

// picks an errand and his first step toward it; false if there's none he can do from here
static bool DaveStartErrand(Board* theBoard, SandboxTile& theDave, int hx, int hy, bool thePath[MAX_GRID_SIZE_X][MAX_GRID_SIZE_Y])
{
    if (!DaveChooseErrand(theBoard, theDave, hx, hy, thePath))
        return false;
    if (theDave.mDaveCol == theDave.mDaveGoCol && theDave.mDaveRow == theDave.mDaveGoRow)
    {
        if (theDave.mDaveErrand == ERRAND_PLANT)
            DavePlant(theBoard, theDave);   // already standing next to the spot
        theDave.mDaveErrand = ERRAND_NONE;
        return false;
    }
    int c, r;
    if (!DaveStepTo(theBoard, hx, hy, thePath, theDave.mDaveGoCol, theDave.mDaveGoRow, theDave.mDaveCol, theDave.mDaveRow, c, r))
    {
        theDave.mDaveErrand = ERRAND_NONE;
        return false;
    }
    theDave.mDaveToCol = c;
    theDave.mDaveToRow = r;
    return true;
}

static void UpdateDaves(Board* theBoard)
{
    bool aStill = CustomMaps_LawnStill();
    for (int hx = 0; hx < MAX_GRID_SIZE_X; hx++)
        for (int hy = 0; hy < MAX_GRID_SIZE_Y; hy++)
        {
            SandboxTile& aHouse = gTiles[hx][hy];
            Reanimation* aReanim = theBoard->mApp->ReanimationTryToGet(aHouse.mDaveReanim);
            if (aHouse.mGround != GROUND_HOUSE || hy >= NumRows(theBoard))
            {
                if (aReanim)
                    aReanim->ReanimationDie();
                aHouse.mDaveReanim = ReanimationID::REANIMATIONID_NULL;
                aHouse.mDaveOut = false;
                aHouse.mDaveWait = 100;
                aHouse.mDaveMoney = 0;   // v2.51
                aHouse.mDaveInside = 0;
                aHouse.mDaveErrand = ERRAND_NONE;
                aHouse.mDaveWant = aHouse.mDaveCarry = -1;
                continue;
            }
            if (aReanim == nullptr)
            {
                ReanimatorEnsureDefinitionLoaded(ReanimationType::REANIM_CRAZY_DAVE, true);
                aReanim = theBoard->mApp->AddReanimation(0.0f, 0.0f, 0, ReanimationType::REANIM_CRAZY_DAVE);
                if (aReanim == nullptr)
                    continue;
                aReanim->mIsAttachment = true;   // drawn and updated here
                aReanim->PlayReanim("anim_idle", ReanimLoopType::REANIM_LOOP, 0, 12.0f);
                aHouse.mDaveReanim = theBoard->mApp->ReanimationGetID(aReanim);
            }
            aReanim->Update();
            if (aStill)
                continue;

            bool aPath[MAX_GRID_SIZE_X][MAX_GRID_SIZE_Y];
            DavePaths(theBoard, hx, hy, aPath);
            static const int kDX[4] = { 1, -1, 0, 0 }, kDY[4] = { 0, 0, 1, -1 };
            auto aNextFrom = [&](int theCol, int theRow, int& theToCol, int& theToRow) -> bool {
                int aCols[5], aRows[5], aNum = 0, aBack = -1;
                for (int d = 0; d < 4; d++)
                {
                    int x = theCol + kDX[d], y = theRow + kDY[d];
                    if (!DaveCanWalk(theBoard, x, y, hx, hy, aPath))
                        continue;
                    if (x == aHouse.mDavePrevCol && y == aHouse.mDavePrevRow)
                        aBack = aNum;
                    aCols[aNum] = x;
                    aRows[aNum] = y;
                    aNum++;
                }
                if (aNum == 0)
                    return false;
                int aPick = Rand(aNum);
                if (aNum > 1 && aPick == aBack)   // don't turn back unless it's a dead end
                    aPick = (aPick + 1 + Rand(aNum - 1)) % aNum;
                theToCol = aCols[aPick];
                theToRow = aRows[aPick];
                return true;
            };

            if (aHouse.mDaveOut && aHouse.mDaveInside > 0)
            {
                // inside work (earning money) or the shop; zombies can't get him there
                TileGround aKind = aHouse.mDaveErrand == ERRAND_SHOP ? GROUND_SHOP : GROUND_WORK;
                if (!IsGroundAt(theBoard, aHouse.mDaveCol, aHouse.mDaveRow, aKind))
                    aHouse.mDaveInside = 1;   // the building was deleted: out he comes
                else if (aHouse.mDaveErrand == ERRAND_WORK && aHouse.mDaveInside % DAVE_PAY_TICKS == 0)
                    aHouse.mDaveMoney++;
                if (--aHouse.mDaveInside > 0)
                    continue;
                if (aHouse.mDaveErrand == ERRAND_SHOP && IsGroundAt(theBoard, aHouse.mDaveCol, aHouse.mDaveRow, GROUND_SHOP) &&
                    aHouse.mDaveWant >= 0 && aHouse.mDaveMoney >= DavePrice(aHouse.mDaveWant))
                {
                    aHouse.mDaveMoney -= DavePrice(aHouse.mDaveWant);   // v2.53: he buys his plant
                    aHouse.mDaveCarry = aHouse.mDaveWant;
                    aHouse.mDaveWant = -1;
                    theBoard->mApp->PlayFoley(FoleyType::FOLEY_COIN);
                }
                aHouse.mDaveErrand = ERRAND_NONE;
                aHouse.mDavePrevCol = aHouse.mDavePrevRow = -1;
                if (!AnyEnemyZombie(theBoard) && DaveStartErrand(theBoard, aHouse, hx, hy, aPath))
                    continue;
                int aToCol, aToRow;
                if (aNextFrom(aHouse.mDaveCol, aHouse.mDaveRow, aToCol, aToRow))
                {
                    aHouse.mDaveToCol = aToCol;
                    aHouse.mDaveToRow = aToRow;
                }
                else
                {
                    aHouse.mDaveHoming = true;
                    aHouse.mDaveToCol = hx;
                    aHouse.mDaveToRow = hy;
                }
                theBoard->mApp->PlayFoley(FoleyType::FOLEY_CRAZY_DAVE_SHORT);
                continue;
            }
            if (!aHouse.mDaveOut)
            {
                if (aHouse.mDaveWait > 0)
                {
                    aHouse.mDaveWait--;
                    continue;
                }
                if (AnyEnemyZombie(theBoard))
                {
                    aHouse.mDaveWait = 100;   // v2.47: every Dave stays in until no zombie is left on the lawn
                    continue;
                }
                int aToCol, aToRow;
                aHouse.mDavePrevCol = aHouse.mDavePrevRow = -1;
                aHouse.mDaveCol = hx;
                aHouse.mDaveRow = hy;
                if (DaveStartErrand(theBoard, aHouse, hx, hy, aPath))   // he always sets out on an errand if he has one
                {
                    aToCol = aHouse.mDaveToCol;
                    aToRow = aHouse.mDaveToRow;
                }
                else if (!aNextFrom(hx, hy, aToCol, aToRow) || (aToCol == hx && aToRow == hy))
                {
                    aHouse.mDaveWait = 100;
                    continue;   // no path: he stays in
                }
                aHouse.mDaveOut = true;
                aHouse.mDaveHoming = false;
                aHouse.mDaveToCol = aToCol;
                aHouse.mDaveToRow = aToRow;
                DaveSpot(theBoard, hx, hy, aHouse.mDaveX, aHouse.mDaveY);
                theBoard->mApp->PlayFoley(FoleyType::FOLEY_CRAZY_DAVE_SHORT);
                continue;
            }

            // v2.46: a zombie comes: he stops with a "?" like a Newspaper Zombie losing his paper, then sprints home.
            // Zombies don't go after him.
            if (aHouse.mDaveScared > 0)
            {
                if (--aHouse.mDaveScared == 0)
                {
                    aHouse.mDaveErrand = ERRAND_NONE;
                    aHouse.mDaveFleeing = true;
                    aHouse.mDaveHoming = true;
                    aHouse.mDaveToCol = hx;
                    aHouse.mDaveToRow = hy;
                }
                continue;
            }
            if (!aHouse.mDaveFleeing && ZombieNearSpot(theBoard, aHouse.mDaveX, aHouse.mDaveY, 160.0f))
            {
                aHouse.mDaveScared = DAVE_SCARED_TICKS;
                aHouse.mDaveWait = 0;
                theBoard->mApp->PlayFoley(FoleyType::FOLEY_CRAZY_DAVE_SHORT);
                continue;
            }
            if (!aHouse.mDaveHoming && AnyEnemyZombie(theBoard))
            {
                aHouse.mDaveHoming = true;   // v2.47: a zombie somewhere on the lawn: he walks home and stays in
                aHouse.mDaveErrand = ERRAND_NONE;
                aHouse.mDaveToCol = hx;
                aHouse.mDaveToRow = hy;
                aHouse.mDaveWait = 0;
            }
            if (aHouse.mDaveWait > 0 && !aHouse.mDaveFleeing)
            {
                aHouse.mDaveWait--;
                continue;
            }
            bool aToHouse = aHouse.mDaveToCol == hx && aHouse.mDaveToRow == hy;
            if (aHouse.mDaveErrand != ERRAND_NONE && !DaveErrandOk(theBoard, aHouse, hx, hy, aPath))
                aHouse.mDaveErrand = ERRAND_NONE;   // the building or the spot is gone
            // the path he's on or walking to was taken away: straight home
            if (!aHouse.mDaveHoming && ((!aToHouse && !aPath[aHouse.mDaveToCol][aHouse.mDaveToRow] && !IsBuilding(theBoard, aHouse.mDaveToCol, aHouse.mDaveToRow)) ||
                (!(aHouse.mDaveCol == hx && aHouse.mDaveRow == hy) && !aPath[aHouse.mDaveCol][aHouse.mDaveRow] && !IsBuilding(theBoard, aHouse.mDaveCol, aHouse.mDaveRow))))
            {
                aHouse.mDaveHoming = true;
                aHouse.mDaveErrand = ERRAND_NONE;
                aHouse.mDaveToCol = hx;
                aHouse.mDaveToRow = hy;
                aToHouse = true;
            }
            float aDestX, aDestY;
            DaveSpot(theBoard, aHouse.mDaveToCol, aHouse.mDaveToRow, aDestX, aDestY);
            float aDX = aDestX - aHouse.mDaveX, aDY = aDestY - aHouse.mDaveY;
            float aDist = sqrtf(aDX * aDX + aDY * aDY);
            float aSpeed = aHouse.mDaveFleeing ? DAVE_SPRINT : DAVE_SPEED;
            if (aDist > aSpeed)
            {
                aHouse.mDaveX += aDX / aDist * aSpeed;
                aHouse.mDaveY += aDY / aDist * aSpeed;
                if (std::fabs(aDX) > 0.5f)
                    aHouse.mDaveLeft = aDX < 0.0f;
                continue;
            }
            // arrived at the next tile
            aHouse.mDaveX = aDestX;
            aHouse.mDaveY = aDestY;
            aHouse.mDavePrevCol = aHouse.mDaveCol;
            aHouse.mDavePrevRow = aHouse.mDaveRow;
            aHouse.mDaveCol = aHouse.mDaveToCol;
            aHouse.mDaveRow = aHouse.mDaveToRow;
            if (aHouse.mDaveErrand != ERRAND_NONE && !aHouse.mDaveHoming && aHouse.mDaveCol == aHouse.mDaveGoCol && aHouse.mDaveRow == aHouse.mDaveGoRow)
            {
                if (aHouse.mDaveErrand == ERRAND_PLANT)
                    DavePlant(theBoard, aHouse);
                else
                {
                    aHouse.mDaveInside = aHouse.mDaveErrand == ERRAND_WORK ? DAVE_WORK_TICKS : DAVE_SHOP_TICKS;   // in he goes
                    aHouse.mDaveWait = 0;
                    continue;
                }
            }
            int aToCol, aToRow;
            bool aCanGo = false;
            if (aHouse.mDaveErrand != ERRAND_NONE && !aHouse.mDaveHoming)
            {
                aCanGo = DaveStepTo(theBoard, hx, hy, aPath, aHouse.mDaveGoCol, aHouse.mDaveGoRow, aHouse.mDaveCol, aHouse.mDaveRow, aToCol, aToRow);
                if (!aCanGo)
                    aHouse.mDaveErrand = ERRAND_NONE;   // can't get there any more
            }
            else if (!aHouse.mDaveHoming && aHouse.mDaveWait == 0 && Rand(3) == 0 && DaveStartErrand(theBoard, aHouse, hx, hy, aPath))
            {
                aCanGo = true;   // while wandering he remembers his errand
                aToCol = aHouse.mDaveToCol;
                aToRow = aHouse.mDaveToRow;
            }
            if (!aCanGo)
                aCanGo = aNextFrom(aHouse.mDaveCol, aHouse.mDaveRow, aToCol, aToRow);
            if (aToHouse && (aHouse.mDaveHoming || !aCanGo || (aHouse.mDaveErrand == ERRAND_NONE && Rand(3) == 0)))
            {
                aHouse.mDaveWait = aHouse.mDaveFleeing ? 600 : RandRangeInt(300, 900);
                aHouse.mDaveOut = false;   // back in the house for a while
                aHouse.mDaveHoming = false;
                aHouse.mDaveFleeing = false;
                aHouse.mDaveErrand = ERRAND_NONE;
                continue;
            }
            if (!aCanGo)
            {
                aHouse.mDaveHoming = true;
                aToCol = hx;
                aToRow = hy;
            }
            aHouse.mDaveToCol = aToCol;
            aHouse.mDaveToRow = aToRow;
            if (aHouse.mDaveErrand == ERRAND_NONE && Rand(4) == 0)
                aHouse.mDaveWait = RandRangeInt(60, 200);   // stops to look around
        }
}

// v2.53: the mouse is on a Dave who's out walking
static bool MouseOnDave(SandboxTile& theHouse, int theX, int theY)
{
    if (!theHouse.mDaveOut || theHouse.mDaveInside > 0)
        return false;
    return std::fabs(theX - theHouse.mDaveX) < 16.0f && theY > theHouse.mDaveY - 75.0f && theY < theHouse.mDaveY + 5.0f;
}

// v2.53: clicking a Dave who's carrying his plant: he RARRGHs and drops it as a seed packet for you
bool SandboxTiles_MouseDown(Board* theBoard, int x, int y, int theClickCount)
{
    if (!Active(theBoard) || theClickCount <= 0 || theBoard->mCursorObject->mCursorType != CursorType::CURSOR_TYPE_NORMAL)
        return false;
    for (int hx = 0; hx < MAX_GRID_SIZE_X; hx++)
        for (int hy = 0; hy < NumRows(theBoard); hy++)
        {
            SandboxTile& aHouse = gTiles[hx][hy];
            if (aHouse.mGround != GROUND_HOUSE || aHouse.mDaveCarry < 0 || !MouseOnDave(aHouse, x, y))
                continue;
            theBoard->mApp->PlaySample(Rand(2) ? SOUND_NEWSPAPER_RARRGH : SOUND_NEWSPAPER_RARRGH2);
            theBoard->AddCoin(static_cast<int>(aHouse.mDaveX) - 20, static_cast<int>(aHouse.mDaveY) - 60, CoinType::COIN_USABLE_SEED_PACKET,
                CoinMotion::COIN_MOTION_FROM_PLANT)->mUsableSeedType = static_cast<SeedType>(aHouse.mDaveCarry);
            aHouse.mDaveCarry = -1;
            aHouse.mDaveErrand = ERRAND_NONE;
            aHouse.mDaveWait = 100;
            return true;
        }
    return false;
}

// v2.43: Dave outside his house, small
static void DrawDave(Board* theBoard, Graphics* g, SandboxTile& theHouse)
{
    if (!theHouse.mDaveOut || theHouse.mDaveInside > 0)   // v2.51: not while he's inside
        return;
    Reanimation* aReanim = theBoard->mApp->ReanimationTryToGet(theHouse.mDaveReanim);
    if (aReanim == nullptr)
        return;
    float aBob = theHouse.mDaveWait > 0 || theHouse.mDaveScared > 0 ? 0.0f :
        std::fabs(sinf(theBoard->mMainCounter * (theHouse.mDaveFleeing ? 0.6f : 0.25f))) * 3.0f;
    float aShake = theHouse.mDaveScared > 0 ? static_cast<float>((theBoard->mMainCounter / 2) % 3 - 1) : 0.0f;
    float aSX = theHouse.mDaveLeft ? -DAVE_SCALE : DAVE_SCALE;
    aReanim->OverrideScale(aSX, DAVE_SCALE);
    aReanim->SetPosition(theHouse.mDaveX + aShake - DAVE_FEET_X * aSX, theHouse.mDaveY - aBob - DAVE_FEET_Y * DAVE_SCALE);
    aReanim->Draw(g);
    if (theHouse.mDaveCarry >= 0 && theBoard->mApp->mReanimatorCache)   // v2.53: the plant he bought, over his head (spot a guess)
    {
        Graphics aPG(*g);
        aPG.mScaleX = aPG.mScaleY = 0.4f;
        theBoard->mApp->mReanimatorCache->DrawCachedPlant(&aPG, theHouse.mDaveX + aShake - 16.0f, theHouse.mDaveY - aBob - 80.0f - 32.0f,
            static_cast<SeedType>(theHouse.mDaveCarry), DrawVariation::VARIATION_NORMAL);
    }
    if (theHouse.mDaveScared > 0)   // v2.46: the startled "?" over his head (spot a guess)
        PvzpDrawString(g, "?", static_cast<int>(theHouse.mDaveX), static_cast<int>(theHouse.mDaveY) - 100, FONT_HOUSEOFTERROR28, Color(255, 230, 60), DS_ALIGN_CENTER);
}

// v2.51: hovering a Dave, his house, or the building he's in shows his money (v2.53: and what he's up to)
static void DrawDaveMoney(Board* theBoard, Graphics* g)
{
    int aMouseX = theBoard->mApp->mWidgetManager->mLastMouseX - theBoard->mX;
    int aMouseY = theBoard->mApp->mWidgetManager->mLastMouseY - theBoard->mY;
    for (int hx = 0; hx < MAX_GRID_SIZE_X; hx++)
        for (int hy = 0; hy < NumRows(theBoard); hy++)
        {
            SandboxTile& aHouse = gTiles[hx][hy];
            if (aHouse.mGround != GROUND_HOUSE)
                continue;
            bool aWalking = aHouse.mDaveOut && aHouse.mDaveInside == 0;
            bool aOver = TileRect(theBoard, hx, hy).Contains(aMouseX, aMouseY);
            if (aHouse.mDaveOut && aHouse.mDaveInside > 0)
                aOver |= TileRect(theBoard, aHouse.mDaveCol, aHouse.mDaveRow).Contains(aMouseX, aMouseY);
            else if (aWalking)
                aOver |= MouseOnDave(aHouse, aMouseX, aMouseY);
            if (!aOver)
                continue;
            float aX, aY;
            if (aWalking)
            {
                aX = aHouse.mDaveX;
                aY = aHouse.mDaveY - 82.0f - (aHouse.mDaveCarry >= 0 ? 34.0f : 0.0f);
            }
            else
            {
                Rect r = TileRect(theBoard, aHouse.mDaveOut ? aHouse.mDaveCol : hx, aHouse.mDaveOut ? aHouse.mDaveRow : hy);
                aX = r.mX + r.mWidth / 2.0f;
                aY = r.mY + 4.0f;
            }
            std::string aMoney = std::format("${}", aHouse.mDaveMoney);
            std::string aDoing;
            if (aHouse.mDaveCarry >= 0)
                aDoing = std::format("Has a {}! Click him to take it!", Plant::GetNameString(static_cast<SeedType>(aHouse.mDaveCarry), SeedType::SEED_NONE));
            else if (aHouse.mDaveWant >= 0)
                aDoing = std::format("Saving for a {} (${})", Plant::GetNameString(static_cast<SeedType>(aHouse.mDaveWant), SeedType::SEED_NONE), DavePrice(aHouse.mDaveWant));
            if (aHouse.mDaveInside > 0)
                aDoing += aHouse.mDaveErrand == ERRAND_SHOP ? " - shopping" : " - at work";
            int aWidth = std::max(18 + static_cast<int>(aMoney.size()) * 10, 10 + static_cast<int>(aDoing.size()) * 6);
            int aTall = aDoing.empty() ? 26 : 42;
            int aLeft = std::clamp(static_cast<int>(aX) - aWidth / 2, -60, 860 - aWidth);
            g->SetColor(Color(0, 0, 0, 170));
            g->FillRect(aLeft, static_cast<int>(aY) - 20, aWidth, aTall);
            PvzpDrawString(g, aMoney, aLeft + aWidth / 2, static_cast<int>(aY), FONT_HOUSEOFTERROR16, Color(140, 255, 120), DS_ALIGN_CENTER);
            if (!aDoing.empty())
                PvzpDrawString(g, aDoing, aLeft + aWidth / 2, static_cast<int>(aY) + 16, FONT_BRIANNETOD12,
                    aHouse.mDaveCarry >= 0 ? Color(255, 230, 120) : Color(230, 230, 230), DS_ALIGN_CENTER);
        }
}

// v2.51: Crazy Dave's work, a grey office with a $ sign; lit windows while someone's working
static void DrawWork(Graphics* g, const Rect& theDest, bool theBusy)
{
    int x = theDest.mX, y = theDest.mY, h = theDest.mHeight;
    int aTop = y + h * 15 / 100, aBottom = y + h - 10;
    g->SetColor(Color(120, 125, 135));
    g->FillRect(x + 14, aTop, 52, aBottom - aTop);
    g->SetColor(Color(80, 85, 95));
    g->FillRect(x + 12, aTop - 4, 56, 5);
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++)
        {
            g->SetColor(theBusy && (r + c) % 2 == 0 ? Color(255, 230, 120) : Color(150, 200, 240));
            g->FillRect(x + 19 + c * 16, aTop + 6 + r * (aBottom - aTop - 30) / 3, 10, 8);
        }
    g->SetColor(Color(60, 45, 35));
    g->FillRect(x + 34, aBottom - 18, 12, 18);
    PvzpDrawString(g, "$", x + 40, aTop + 2, FONT_HOUSEOFTERROR16, Color(90, 230, 90), DS_ALIGN_CENTER);
}

// v2.53: the shop, a little store with a striped awning and a plant sign
static void DrawShop(Graphics* g, const Rect& theDest, bool theBusy)
{
    int x = theDest.mX, y = theDest.mY, h = theDest.mHeight;
    int aTop = y + h * 30 / 100, aBottom = y + h - 10;
    g->SetColor(Color(225, 200, 150));
    g->FillRect(x + 12, aTop, 56, aBottom - aTop);
    g->SetColor(Color(150, 90, 50));
    g->FillRect(x + 10, aTop - 6, 60, 7);
    for (int i = 0; i < 6; i++)
    {
        g->SetColor(i % 2 ? Color(255, 255, 255) : Color(210, 50, 50));
        g->FillRect(x + 10 + i * 10, aTop + 6, 10, 9);
    }
    g->SetColor(theBusy ? Color(255, 230, 120) : Color(150, 200, 240));
    g->FillRect(x + 16, aBottom - 26, 22, 16);
    g->SetColor(Color(110, 70, 35));
    g->FillRect(x + 46, aBottom - 26, 14, 26);
    g->SetColor(Color(60, 160, 50));
    g->FillRect(x + 36, aTop - 22, 8, 16);
    g->FillRect(x + 28, aTop - 18, 8, 5);
    g->FillRect(x + 44, aTop - 20, 8, 5);
}

static bool DaveInsideHere(int theCol, int theRow)
{
    for (int x = 0; x < MAX_GRID_SIZE_X; x++)
        for (int y = 0; y < MAX_GRID_SIZE_Y; y++)
            if (gTiles[x][y].mGround == GROUND_HOUSE && gTiles[x][y].mDaveOut && gTiles[x][y].mDaveInside > 0 &&
                gTiles[x][y].mDaveCol == theCol && gTiles[x][y].mDaveRow == theRow)
                return true;
    return false;
}

// v2.43: a little house in the tile (door open while Dave is out)
static void DrawHouse(Graphics* g, const Rect& theDest, bool theOpen)
{
    int x = theDest.mX, y = theDest.mY, h = theDest.mHeight;
    int aRoofTop = y + h * 12 / 100, aWallTop = y + h * 45 / 100, aBottom = y + h - 10;
    g->SetColor(Color(150, 60, 50));
    g->FillRect(x + 52, y + h * 18 / 100, 7, aWallTop - y - h * 18 / 100);   // chimney
    g->SetColor(Color(230, 210, 170));
    g->FillRect(x + 14, aWallTop, 52, aBottom - aWallTop);                     // walls
    g->SetColor(Color(170, 50, 40));
    for (int yy = aRoofTop; yy < aWallTop; yy++)                                 // roof
    {
        int aHalf = 4 + (yy - aRoofTop) * 30 / std::max(1, aWallTop - aRoofTop);
        g->FillRect(x + 40 - aHalf, yy, aHalf * 2, 1);
    }
    g->SetColor(theOpen ? Color(40, 25, 15) : Color(110, 70, 35));
    g->FillRect(x + 33, aBottom - 22, 14, 22);                                 // door
    if (!theOpen)
    {
        g->SetColor(Color(230, 200, 60));
        g->FillRect(x + 43, aBottom - 12, 2, 2);
    }
    g->SetColor(Color(150, 200, 240));
    g->FillRect(x + 18, aWallTop + 8, 11, 10);                                 // windows
    g->FillRect(x + 51, aWallTop + 8, 11, 10);
    g->SetColor(Color(90, 70, 50));
    g->FillRect(x + 23, aWallTop + 8, 1, 10);
    g->FillRect(x + 18, aWallTop + 12, 11, 1);
    g->FillRect(x + 56, aWallTop + 8, 1, 10);
    g->FillRect(x + 51, aWallTop + 12, 11, 1);
}

// ---- Drawing ------------------------------------------------------------------------------

// A piece of another lawn's picture, stretched over the tile
static void DrawPiece(Graphics* g, Image* theImage, const Rect& theDest, int theSrcX, int theSrcY, int theSrcW, int theSrcH)
{
    if (theImage == nullptr || theImage->mWidth <= 0 || theImage->mHeight <= 0)
        return;
    theSrcX = std::clamp(theSrcX, 0, std::max(theImage->mWidth - theSrcW, 0));
    theSrcY = std::clamp(theSrcY, 0, std::max(theImage->mHeight - theSrcH, 0));
    g->DrawImage(theImage, theDest, Rect(theSrcX, theSrcY, std::min(theSrcW, theImage->mWidth), std::min(theSrcH, theImage->mHeight)));
}

// A lane of a 5-lane lawn picture (Day, Night, unsodded, Sky City): lanes are 100 tall from
// theLane0Y in the picture. On 6-lane and roof lawns the tiles are 85 tall, so the middle 85 is
// cut out (nothing squashed), and the 6-lane maps only use lanes 0-3 (the 5th lane's bottom has
// the edge of the lawn in it).
static void DrawLawnPiece(Board* theBoard, Graphics* g, Image* theImage, const Rect& theDest, int theSrcX, int theLane0Y, int theRow)
{
    int aLane = theBoard->StageHas6Rows() ? theRow % 4 : std::min(theRow, 4);
    if (theDest.mHeight < 100)
        DrawPiece(g, theImage, theDest, theSrcX, theLane0Y + aLane * 100 + 7, 80, 85);
    else
        DrawPiece(g, theImage, theDest, theSrcX, theLane0Y + aLane * 100, 80, 100);
}

static void DrawNightShade(Graphics* g, const Rect& theDest)
{
    g->SetColor(Color(10, 20, 60, 120));   // pictures with no night version get darkened
    g->FillRect(theDest);
}

static void DrawGroundTile(Board* theBoard, Graphics* g, int theCol, int theRow, TileGround theGround)
{
    Rect aDest = TileRect(theBoard, theCol, theRow);
    bool aNight = theBoard->StageIsNight();   // Night, Fog and Moon maps: night versions
    int aSrcX = LAWN_XMIN + theCol * 80 + BOARD_OFFSET;
    switch (theGround)
    {
    case GROUND_GRASS:
    {
        // the Day (or Night) lawn, same tile, so it keeps the light/dark checker pattern
        Image* aLawn = aNight ? IMAGE_BACKGROUND2 : IMAGE_BACKGROUND1;
        if (aLawn)
            DrawLawnPiece(theBoard, g, aLawn, aDest, aSrcX, LAWN_YMIN, theRow);
        else
        {
            g->SetColor((theCol + theRow) % 2 ? Color(90, 170, 50) : Color(110, 190, 60));
            g->FillRect(aDest);
            if (aNight)
                DrawNightShade(g, aDest);
        }
        break;
    }
    case GROUND_SAND:
    {
        // no sand picture in the game: tan with darker grains, darker when wet, red-hot in the sun
        bool aWet = WaterDistance(theBoard, theCol, theRow) <= 1;
        g->SetColor(aWet ? Color(165, 135, 90) : Color(228, 203, 142));
        g->FillRect(aDest);
        g->SetColor(aWet ? Color(130, 105, 65) : Color(200, 172, 112));
        for (int i = 0; i < 22; i++)
        {
            int aSeed = (theCol * 7919 + theRow * 104729 + i * 31337) & 0xFFFF;
            g->FillRect(aDest.mX + 3 + aSeed % 72, aDest.mY + 3 + (aSeed / 73) % (aDest.mHeight - 8), 3, 2);
        }
        if (aWet)
        {
            g->SetColor(Color(90, 140, 190, 60));   // a little shine of water
            g->FillRect(aDest.mX + 8, aDest.mY + aDest.mHeight - 14, aDest.mWidth - 16, 3);
        }
        int aHeat = gTiles[theCol][theRow].mSandHeat;
        if (!aWet && aHeat > 0)
        {
            int aAlpha = aHeat * 110 / SAND_HOT_TICKS;
            g->SetColor(Color(255, 110, 40, aAlpha));
            g->FillRect(aDest);
            if (aHeat >= SAND_HOT_TICKS)
            {
                // heat shimmer rising off it
                float aT = static_cast<float>(theBoard->mMainCounter % 120) / 120.0f;
                g->SetColor(Color(255, 220, 120, 120));
                for (int i = 0; i < 3; i++)
                {
                    int aY = aDest.mY + aDest.mHeight - 10 - static_cast<int>(fmodf(aT + i / 3.0f, 1.0f) * (aDest.mHeight - 20));
                    g->FillRect(aDest.mX + 12 + i * 20, aY, 14, 2);
                }
            }
        }
        if (aNight)
            DrawNightShade(g, aDest);
        break;
    }
    case GROUND_ICE:
    {
        // v2.33: no ice picture in the game: pale blue with cracks and a shine
        g->SetColor(Color(175, 215, 240));
        g->FillRect(aDest);
        g->SetColor(Color(140, 190, 225));
        for (int i = 0; i < 5; i++)
        {
            int aSeed = (theCol * 7919 + theRow * 104729 + i * 31337) & 0xFFFF;
            int aX = aDest.mX + 6 + aSeed % 60, aY = aDest.mY + 8 + (aSeed / 61) % (aDest.mHeight - 20);
            for (int k = 0; k < 12; k++)
                g->FillRect(aX + k, aY + ((k * 3 + aSeed) % 5) - 2, 2, 1);   // a thin crack
        }
        g->SetColor(Color(235, 248, 255, 200));
        g->FillRect(aDest.mX + 10, aDest.mY + 10, 26, 3);
        g->FillRect(aDest.mX + 14, aDest.mY + 16, 12, 2);
        g->SetColor(Color(255, 255, 255, 90));
        g->FillRect(aDest.mX, aDest.mY, aDest.mWidth, 2);
        if (int aMelt = gTiles[theCol][theRow].mIceMelt)   // v2.35: melting next to lava: water spreads over it
        {
            g->SetColor(Color(40, 110, 200, std::min(200, aMelt * 200 / ICE_MELT_TICKS)));
            g->FillRect(aDest);
        }
        if (aNight)
            DrawNightShade(g, aDest);
        break;
    }
    case GROUND_LAVA:
    {
        // v2.33: glowing lava with dark crust that drifts and pulses (it lights itself up, so no night shade)
        float aPulse = 0.5f + 0.5f * sinf((theBoard->mMainCounter + theCol * 17 + theRow * 29) * 0.05f);
        g->SetColor(Color(220, 70 + static_cast<int>(aPulse * 40), 20));
        g->FillRect(aDest);
        g->SetColor(Color(255, 170 + static_cast<int>(aPulse * 60), 40, 180));
        g->FillRect(aDest.mX + 6, aDest.mY + 6, aDest.mWidth - 12, aDest.mHeight - 12);
        g->SetColor(Color(70, 30, 20));
        for (int i = 0; i < 6; i++)
        {
            int aSeed = (theCol * 7919 + theRow * 104729 + i * 31337) & 0xFFFF;
            int aDrift = (theBoard->mMainCounter / 12 + aSeed) % 6;
            g->FillRect(aDest.mX + 4 + aSeed % 62 + aDrift / 2, aDest.mY + 6 + (aSeed / 63) % (aDest.mHeight - 18), 10 + aSeed % 6, 5);
        }
        g->SetColor(Color(255, 240, 150, static_cast<int>(80 + aPulse * 100)));
        int aBubble = (theBoard->mMainCounter / 4 + theCol * 13 + theRow * 7) % 40;
        g->FillRect(aDest.mX + 20 + (theCol * 11 + theRow * 5) % 40, aDest.mY + aDest.mHeight - 20 - aBubble, 4, 4);
        break;
    }
    case GROUND_STONE:
    {
        // v2.40: a stone path: gray cobbles with dark gaps
        g->SetColor(Color(85, 82, 78));
        g->FillRect(aDest);
        int aRowH = aDest.mHeight / 5;
        for (int r = 0; r < 5; r++)
            for (int c = 0; c < 4; c++)
            {
                int aSeed = (theCol * 31 + theRow * 17 + r * 7 + c * 13) % 9;
                int aX = std::max(aDest.mX + 1, aDest.mX + 2 + c * 20 + (r % 2) * 8 - 4), aY = aDest.mY + 2 + r * aRowH;
                int aW = std::min(16 + aSeed % 4, aDest.mX + aDest.mWidth - 1 - aX), aH = aRowH - 4;
                if (aW <= 2)
                    continue;
                g->SetColor(Color(150 + aSeed * 3, 147 + aSeed * 3, 140 + aSeed * 3));
                g->FillRect(aX, aY, aW, aH);
                g->SetColor(Color(185, 182, 175));
                g->FillRect(aX + 2, aY + 1, std::max(1, aW - 6), 2);
            }
        if (aNight)
            DrawNightShade(g, aDest);
        break;
    }
    case GROUND_MUD:
    {
        // v2.40: wet brown mud with darker puddles
        g->SetColor(Color(105, 72, 40));
        g->FillRect(aDest);
        for (int i = 0; i < 6; i++)
        {
            int aSeed = (theCol * 7919 + theRow * 104729 + i * 31337) & 0xFFFF;
            g->SetColor(i % 2 ? Color(80, 52, 28) : Color(125, 90, 55));
            g->FillRect(aDest.mX + 4 + aSeed % 56, aDest.mY + 6 + (aSeed / 57) % std::max(1, aDest.mHeight - 20), 14 + aSeed % 8, 7);
        }
        g->SetColor(Color(200, 170, 130, 70));
        g->FillRect(aDest.mX + 12, aDest.mY + 14, 10, 2);
        g->FillRect(aDest.mX + 48, aDest.mY + aDest.mHeight - 24, 12, 2);
        if (aNight)
            DrawNightShade(g, aDest);
        break;
    }
    case GROUND_SWAMP:
    {
        // v2.40: murky green-brown water, drifting ripples and a bubble
        g->SetColor(Color(62, 82, 45));
        g->FillRect(aDest);
        g->SetColor(Color(48, 66, 35));
        for (int i = 0; i < 4; i++)
        {
            int aShift = (theBoard->mMainCounter / 10 + i * 9 + theCol * 5) % 20;
            g->FillRect(aDest.mX + 6 + aShift, aDest.mY + 12 + i * (aDest.mHeight / 4), 40, 3);
        }
        g->SetColor(Color(95, 120, 60));
        g->FillRect(aDest.mX + 52, aDest.mY + 20, 8, 3);
        g->FillRect(aDest.mX + 14, aDest.mY + aDest.mHeight - 22, 10, 3);
        int aBubble = (theBoard->mMainCounter / 3 + theCol * 13 + theRow * 7) % 60;
        if (aBubble < 20)
        {
            g->SetColor(Color(130, 150, 90, 200 - aBubble * 10));
            g->FillRect(aDest.mX + 30 + (theCol * 11) % 20, aDest.mY + aDest.mHeight / 2, 4 + aBubble / 5, 4 + aBubble / 5);
        }
        if (aNight)
            DrawNightShade(g, aDest);
        break;
    }
    case GROUND_HOUSE:
    {
        // v2.43: a grass patch with Crazy Dave's house on it
        g->SetColor(Color(75, 140, 45));
        g->FillRect(aDest);
        DrawHouse(g, aDest, gTiles[theCol][theRow].mDaveOut);
        if (aNight)
            DrawNightShade(g, aDest);
        break;
    }
    case GROUND_WORK:
    {
        // v2.51: a grass patch with Crazy Dave's work on it
        g->SetColor(Color(75, 140, 45));
        g->FillRect(aDest);
        DrawWork(g, aDest, DaveInsideHere(theCol, theRow));
        if (aNight)
            DrawNightShade(g, aDest);
        break;
    }
    case GROUND_SHOP:
    {
        // v2.53: a grass patch with the shop on it
        g->SetColor(Color(75, 140, 45));
        g->FillRect(aDest);
        DrawShop(g, aDest, DaveInsideHere(theCol, theRow));
        if (aNight)
            DrawNightShade(g, aDest);
        break;
    }
    case GROUND_TALLGRASS:
    {
        // v2.40: dark green with tall blades (more blades are drawn over the zombies, SandboxTiles_DrawFog)
        g->SetColor(Color(50, 115, 35));
        g->FillRect(aDest);
        for (int i = 0; i < 16; i++)
        {
            int aSeed = (theCol * 131 + theRow * 71 + i * 37) % 97;
            g->SetColor(aSeed % 2 ? Color(70, 150, 45) : Color(40, 100, 30));
            int aH = std::min(25 + aSeed % 30, aDest.mHeight);
            g->FillRect(aDest.mX + 2 + i * 5, aDest.mY + aDest.mHeight - aH, 2, aH);
        }
        if (aNight)
            DrawNightShade(g, aDest);
        break;
    }
    case GROUND_DIRT:        // the bare lawn of level 1-1, same tile
        if (IMAGE_BACKGROUND1UNSODDED)
            DrawLawnPiece(theBoard, g, IMAGE_BACKGROUND1UNSODDED, aDest, aSrcX, LAWN_YMIN, theRow);
        else
        {
            g->SetColor(Color(120, 80, 45));
            g->FillRect(aDest);
        }
        if (aNight)
            DrawNightShade(g, aDest);
        break;
    case GROUND_ROOF:
    {
        // the flat part of the roof (columns 5-8): the Moon lawn's roof at night
        Image* aRoof = aNight && IMAGE_BACKGROUND6BOSS ? IMAGE_BACKGROUND6BOSS : IMAGE_BACKGROUND5;
        int aLane = theBoard->StageHas6Rows() ? theRow % 4 : std::min(theRow, 4);
        if (aRoof)
            DrawPiece(g, aRoof, aDest, LAWN_XMIN + (5 + theCol % 4) * 80 + BOARD_OFFSET, LAWN_YMIN - 10 + aLane * 85, 80, 85);
        else
        {
            g->SetColor(Color(150, 60, 45));
            g->FillRect(aDest);
        }
        if (aNight && aRoof != IMAGE_BACKGROUND6BOSS)
            DrawNightShade(g, aDest);
        break;
    }
    case GROUND_WATER:
    {
        // the middle of the pool's water picture (its top and bottom have the stone rim)
        Image* aPool = aNight && IMAGE_POOL_NIGHT ? IMAGE_POOL_NIGHT : IMAGE_POOL;
        if (aPool)
            DrawPiece(g, aPool, aDest, LAWN_XMIN + theCol * 80 - 34, std::max(0, (aPool->mHeight - 85) / 2), 80, 85);
        else
        {
            g->SetColor(aNight ? Color(25, 60, 110) : Color(50, 120, 200));
            g->FillRect(aDest);
        }
        // a slow shimmer so it reads as water
        float aT = static_cast<float>(theBoard->mMainCounter % 400) / 400.0f * 6.2832f;
        int aShine = static_cast<int>((18 + 14 * sinf(aT + theCol * 0.9f + theRow * 1.7f)) * (aNight ? 0.6f : 1.0f));
        g->SetColor(Color(200, 235, 255, aShine));
        g->FillRect(aDest.mX + 6, aDest.mY + aDest.mHeight / 3 + static_cast<int>(4 * sinf(aT + theCol)), aDest.mWidth - 12, 3);
        g->FillRect(aDest.mX + 14, aDest.mY + aDest.mHeight * 2 / 3 + static_cast<int>(4 * cosf(aT + theRow)), aDest.mWidth - 28, 2);
        break;
    }
    case GROUND_AIR:
    {
        int aImageX = 0, aImageY = 0;
        Image* aSky = SkyCity_GetSkyImage(theBoard->mApp, aImageX, aImageY);
        if (aSky)
        {
            // open sky from the far side of the Sky City picture (past the airship deck)
            int aSrcCol = 4 + theCol % 5;
            DrawLawnPiece(theBoard, g, aSky, aDest, LAWN_XMIN + aSrcCol * 80 - aImageX, LAWN_YMIN - aImageY, theRow);
        }
        else
        {
            g->SetColor(Color(110, 195, 240));
            g->FillRect(aDest);
            g->SetColor(Color(255, 255, 255, 170));
            g->FillRect(aDest.mX + 12, aDest.mY + 30, 40, 12);
            g->FillRect(aDest.mX + 22, aDest.mY + 22, 22, 10);
        }
        if (aNight)
            DrawNightShade(g, aDest);
        break;
    }
    default:
        break;
    }
}

static void DrawFlipped(Graphics* g, Image* theImage, float theCenterX, float theCenterY, float theScale, bool theUpsideDown)
{
    SexyMatrix3 aMatrix;
    aMatrix.LoadIdentity();
    aMatrix.m00 = theScale;
    aMatrix.m11 = theUpsideDown ? -theScale : theScale;
    g->DrawImageMatrix(theImage, aMatrix, theCenterX, theCenterY);   // drawn centered on the point
}

static void DrawMine(Board* theBoard, Graphics* g, int theCol, int theRow)
{
    SandboxTile& aTile = gTiles[theCol][theRow];
    Rect aDest = TileRect(theBoard, theCol, theRow);
    float aPop = aTile.mMineFlash > 0 ? 1.0f + 0.15f * sinf(aTile.mMineFlash / static_cast<float>(MINE_FLASH_FRAMES) * 3.1416f) : 1.0f;

    if (theBoard->IsPoolSquare(theCol, theRow))
    {
        // Bubba's frozen hand: points up, or upside down after sending a zombie down
        Image* aHand = ModArt_Get("mine_water");
        if (aHand && aHand->mHeight > 0)
        {
            float aScale = (aDest.mHeight - 8) / static_cast<float>(aHand->mHeight) * aPop;
            Graphics aG(*g);
            aG.SetLinearBlend(true);
            DrawFlipped(&aG, aHand, aDest.mX + aDest.mWidth / 2.0f, aDest.mY + aDest.mHeight / 2.0f, aScale,
                aTile.mMineDir != 0 ? aTile.mMineDir > 0 : aTile.mMineDown);
        }
        return;
    }

    // land: a dirt hole with the Digger zombie digging in it
    g->SetColor(Color(90, 60, 30, 200));
    for (int dy = -7; dy <= 7; dy++)
    {
        float aHalf = 30.0f * sqrtf(1.0f - (dy * dy) / 49.0f);
        g->FillRect(static_cast<int>(aDest.mX + 40 - aHalf), aDest.mY + aDest.mHeight - 18 + dy, static_cast<int>(aHalf * 2), 1);
    }
    if (Reanimation* aReanim = theBoard->mApp->ReanimationTryToGet(aTile.mDigReanim))
    {
        float aScale = 0.62f * aPop;
        aReanim->OverrideScale(aScale, aScale);
        aReanim->SetPosition(aDest.mX + 40.0f - 60.0f * aScale, aDest.mY + aDest.mHeight - 18.0f - 125.0f * aScale);
        Graphics aG(*g);
        aG.ClipRect(aDest.mX, aDest.mY - 20, aDest.mWidth, aDest.mHeight + 6);   // stays in its tile
        aReanim->Draw(&aG);
    }
    if (aTile.mMineFlash > 0 || aTile.mMineDir != 0)
    {
        // Top/Bottom Mining always show their arrow; the 50/50 zone flashes which way the last zombie went
        int aAlpha = aTile.mMineDir != 0 ? 255 : std::min(255, aTile.mMineFlash * 10);
        g->SetColor(Color(255, 230, 90, aAlpha));
        int aCX = aDest.mX + 66, aCY = aDest.mY + 18;
        for (int i = 0; i < 10; i++)
        {
            int aW = aTile.mMineDown ? 10 - i : i + 1;
            g->FillRect(aCX - aW, aCY - 5 + i, aW * 2, 1);
        }
        g->FillRect(aCX - 3, aTile.mMineDown ? aCY - 13 : aCY + 5, 6, 8);
    }
}

// v2.40: a trampoline (a black mat on a blue frame) and a portal (a glowing ring in its pair's color)
static void DrawTrampolineAndPortal(Board* theBoard, Graphics* g, int theCol, int theRow)
{
    const SandboxTile& aTile = gTiles[theCol][theRow];
    if (!aTile.mTrampoline && aTile.mPortal == 0)
        return;
    Rect aRect = TileRect(theBoard, theCol, theRow);
    int aCX = aRect.mX + 40, aBottom = aRect.mY + aRect.mHeight - 14;
    if (aTile.mTrampoline)
    {
        g->SetColor(Color(40, 90, 200));
        g->FillRect(aCX - 32, aBottom - 2, 64, 5);   // frame
        g->FillRect(aCX - 30, aBottom + 3, 4, 8);    // legs
        g->FillRect(aCX + 26, aBottom + 3, 4, 8);
        g->SetColor(Color(25, 25, 30));
        for (int dy = 0; dy < 8; dy++)                // the mat, an oval
        {
            float aT = (dy - 3.5f) / 4.0f;
            int aHalf = static_cast<int>(28.0f * sqrtf(std::max(0.0f, 1.0f - aT * aT)));
            g->FillRect(aCX - aHalf, aBottom - 10 + dy, aHalf * 2, 1);
        }
        g->SetColor(Color(240, 240, 255, 120));
        g->FillRect(aCX - 16, aBottom - 9, 14, 1);
    }
    if (aTile.mPortal != 0)
    {
        // v2.41: the Portal Combat portals: odd pairs are round, even pairs square; pairs 3 and up are tinted.
        // A portal still waiting for its partner is faint.
        if (Reanimation* aReanim = theBoard->mApp->ReanimationTryToGet(aTile.mPortalReanim))
        {
            static const Color kTints[4] = { Color(255, 255, 255), Color(140, 255, 140), Color(255, 140, 230), Color(255, 240, 120) };
            bool aPaired = false;
            bool aEarlier[64] = {};   // v2.43: pairs of the same kind with a lower number decide the tint
            int aRank = 0;
            for (int y = 0; y < NumRows(theBoard); y++)
                for (int x = 0; x < MAX_GRID_SIZE_X; x++)
                {
                    const SandboxTile& aOther = gTiles[x][y];
                    if (aOther.mPortal == aTile.mPortal && (x != theCol || y != theRow))
                        aPaired = true;
                    if (aOther.mPortal > 0 && aOther.mPortal < aTile.mPortal && aOther.mPortal < 64 &&
                        aOther.mPortalKind == aTile.mPortalKind && !aEarlier[aOther.mPortal])
                    {
                        aEarlier[aOther.mPortal] = true;
                        aRank++;
                    }
                }
            Color aTint = kTints[aRank % 4];
            aTint.mAlpha = aPaired ? 255 : 110;
            aReanim->mColorOverride = aTint;
            bool aSquare = aTile.mPortalKind == 2;
            aReanim->SetPosition(PortalX(theBoard, theCol, aSquare), PortalY(theBoard, theCol, theRow, aSquare));
            aReanim->Draw(g);
        }
        if (aTile.mPortalBack)
        {
            // v2.43: a red U-turn arrow over a backwards portal
            int aAX = aRect.mX + 40, aAY = aRect.mY + 8;
            g->SetColor(Color(220, 40, 40));
            g->FillRect(aAX - 12, aAY, 24, 4);       // top bar
            g->FillRect(aAX + 9, aAY, 4, 12);        // down the right side
            g->FillRect(aAX - 13, aAY, 4, 12);       // down the left side
            for (int i = 0; i < 5; i++)              // arrow head on the left, pointing down
                g->FillRect(aAX - 11 - (5 - i), aAY + 11 + i, (5 - i) * 2, 1);
        }
    }
}

void SandboxTiles_DrawGround(Board* theBoard, Graphics* g)
{
    if (!Active(theBoard))
        return;
    Graphics aG(*g);
    aG.SetColorizeImages(false);
    for (int y = 0; y < NumRows(theBoard); y++)
        for (int x = 0; x < MAX_GRID_SIZE_X; x++)
            if (gTiles[x][y].mGround != GROUND_NONE)
                DrawGroundTile(theBoard, &aG, x, y, gTiles[x][y].mGround);
    for (int y = 0; y < NumRows(theBoard); y++)
        for (int x = 0; x < MAX_GRID_SIZE_X; x++)
            if (gTiles[x][y].mMine)
                DrawMine(theBoard, &aG, x, y);
    for (int y = 0; y < NumRows(theBoard); y++)
        for (int x = 0; x < MAX_GRID_SIZE_X; x++)
            DrawTrampolineAndPortal(theBoard, &aG, x, y);   // v2.40
    for (int y = 0; y < NumRows(theBoard); y++)
        for (int x = 0; x < MAX_GRID_SIZE_X; x++)
            if (gTiles[x][y].mGround == GROUND_HOUSE)
                DrawDave(theBoard, &aG, gTiles[x][y]);   // v2.43
    DrawDaveMoney(theBoard, &aG);   // v2.51
    // v2.16 Endangered tiles: red corner marks and a warning sign
    for (int y = 0; y < NumRows(theBoard); y++)
    {
        for (int x = 0; x < MAX_GRID_SIZE_X; x++)
        {
            if (!gTiles[x][y].mEndangered)
                continue;
            Rect aR = TileRect(theBoard, x, y);
            int aPulse = 160 + static_cast<int>(60 * sinf(theBoard->mMainCounter * 0.08f));
            aG.SetColor(Color(255, 70, 50, aPulse));
            int aL = 16, aW = 4;
            aG.FillRect(aR.mX + 2, aR.mY + 2, aL, aW);                         aG.FillRect(aR.mX + 2, aR.mY + 2, aW, aL);
            aG.FillRect(aR.mX + aR.mWidth - 2 - aL, aR.mY + 2, aL, aW);         aG.FillRect(aR.mX + aR.mWidth - 2 - aW, aR.mY + 2, aW, aL);
            aG.FillRect(aR.mX + 2, aR.mY + aR.mHeight - 2 - aW, aL, aW);        aG.FillRect(aR.mX + 2, aR.mY + aR.mHeight - 2 - aL, aW, aL);
            aG.FillRect(aR.mX + aR.mWidth - 2 - aL, aR.mY + aR.mHeight - 2 - aW, aL, aW);
            aG.FillRect(aR.mX + aR.mWidth - 2 - aW, aR.mY + aR.mHeight - 2 - aL, aW, aL);
            PvzpDrawString(&aG, "!", aR.mX + 12, aR.mY + 30, FONT_HOUSEOFTERROR20, Color(255, 80, 60), DS_ALIGN_CENTER);
        }
    }}

static void DrawFogCloud(Board* theBoard, Graphics* g, int theCol, int theRow, int theAlpha, float theOffsetX)
{
    Rect aDest = TileRect(theBoard, theCol, theRow);
    Image* aFog = theBoard->mApp->Is3DAccelerated() ? IMAGE_FOG : IMAGE_FOG_SOFTWARE;
    if (aFog && aFog->mNumCols > 0)
    {
        // the real fog clouds, drawn the way Board::DrawFog does, one per tile
        float aTime = static_cast<float>(theBoard->mMainCounter % 4500) * 6.2832f;
        float aMotion = 13 + 4 * sinf(aTime / 900 + theRow) + 8 * sinf(aTime / 500 + theCol);
        int aLook = (theCol * 3 + theRow * 5) % 20;
        int aShade = std::clamp(static_cast<int>(255 - aLook * 1.5f - aMotion * 1.5f), 0, 255);
        int aLight = std::clamp(static_cast<int>(255 - aLook - aMotion), 0, 255);
        // one cloud is about two tiles wide: center it on the tile and keep it from covering the next one
        int aCelW = aFog->GetCelWidth(), aCelH = aFog->GetCelHeight();
        Graphics aG(*g);
        aG.ClipRect(static_cast<int>(aDest.mX - 10 + theOffsetX), aDest.mY - 12, aDest.mWidth + 20, aDest.mHeight + 24);
        aG.SetColorizeImages(true);
        aG.SetColor(Color(aShade, aShade, aLight, theAlpha));
        aG.DrawImageCel(aFog, static_cast<int>(aDest.mX + 40 - aCelW / 2 + theOffsetX), aDest.mY + aDest.mHeight / 2 - aCelH / 2, aLook % aFog->mNumCols, 0);
        aG.SetColorizeImages(false);
    }
    else
    {
        g->SetColor(Color(200, 200, 220, theAlpha * 3 / 4));
        g->FillRect(static_cast<int>(aDest.mX + theOffsetX), aDest.mY, aDest.mWidth, aDest.mHeight);
    }
}

void SandboxTiles_DrawFog(Board* theBoard, Graphics* g)
{
    if (!Active(theBoard))
        return;
    Graphics aG(*g);
    // v2.40: tall grass blades in front of whatever stands in it (zombies' legs, the bottom of plants)
    for (int y = 0; y < NumRows(theBoard); y++)
        for (int x = 0; x < MAX_GRID_SIZE_X; x++)
        {
            if (gTiles[x][y].mGround != GROUND_TALLGRASS)
                continue;
            Rect aRect = TileRect(theBoard, x, y);
            for (int i = 0; i < 20; i++)
            {
                int aSeed = (x * 131 + y * 71 + i * 53) % 101;
                int aH = std::min(30 + aSeed % 25, aRect.mHeight);
                int aSway = static_cast<int>(2.0f * sinf(theBoard->mMainCounter * 0.04f + i + x));
                aG.SetColor(aSeed % 3 == 0 ? Color(85, 165, 55) : aSeed % 3 == 1 ? Color(55, 130, 38) : Color(40, 105, 30));
                aG.FillRect(aRect.mX + 1 + i * 4, aRect.mY + aRect.mHeight - aH + 6, 2, aH - 8);
                aG.FillRect(aRect.mX + 1 + i * 4 + aSway, aRect.mY + aRect.mHeight - aH, 2, 8);   // the tip, swaying
            }
        }
    for (int y = 0; y < NumRows(theBoard); y++)
    {
        for (int x = 0; x < MAX_GRID_SIZE_X; x++)
        {
            SandboxTile& aTile = gTiles[x][y];
            if (aTile.mFogBlow > 0)
            {
                float t = aTile.mFogBlow / static_cast<float>(FOG_BLOW_FRAMES);
                DrawFogCloud(theBoard, &aG, x, y, static_cast<int>(aTile.mFogAlpha * (1.0f - t)), t * 160.0f);
            }
            else if (aTile.mFog && aTile.mFogAlpha > 0)
                DrawFogCloud(theBoard, &aG, x, y, aTile.mFogAlpha, 0.0f);
        }
    }
}

// ---- The TILES tab --------------------------------------------------------------------------

void SandboxTiles_DrawToolIcon(Graphics* g, int theTool, float x, float y, float theSize)
{
    float s = theSize / 46.0f;
    auto aBox = [&](float theX, float theY, float theW, float theH) {
        g->FillRect(static_cast<int>(x + theX * s), static_cast<int>(y + theY * s), static_cast<int>(theW * s) + 1, static_cast<int>(theH * s) + 1);
    };
    switch (theTool)
    {
    case TILE_TOOL_AIR:
        g->SetColor(Color(110, 195, 240));  aBox(4, 6, 38, 32);
        g->SetColor(Color(255, 255, 255));  aBox(9, 22, 22, 7); aBox(15, 17, 12, 6); aBox(24, 12, 14, 6);
        break;
    case TILE_TOOL_DIRT:
        g->SetColor(Color(125, 85, 45));    aBox(4, 6, 38, 32);
        g->SetColor(Color(95, 62, 30));     aBox(8, 12, 6, 4); aBox(26, 20, 8, 4); aBox(14, 30, 7, 4);
        break;
    case TILE_TOOL_WATER:
        g->SetColor(Color(45, 120, 205));   aBox(4, 6, 38, 32);
        g->SetColor(Color(190, 230, 255));  aBox(9, 15, 16, 3); aBox(20, 26, 18, 3);
        break;
    case TILE_TOOL_FOG:
        g->SetColor(Color(70, 90, 80));     aBox(4, 6, 38, 32);
        g->SetColor(Color(215, 215, 235, 220)); aBox(6, 18, 34, 12); aBox(12, 12, 20, 8); aBox(10, 28, 24, 6);
        break;
    case TILE_TOOL_ROOF:
        for (int r = 0; r < 4; r++)
        {
            g->SetColor(r % 2 ? Color(150, 55, 40) : Color(175, 70, 50));
            aBox(4, 6 + r * 8, 38, 8);
            g->SetColor(Color(110, 40, 30));
            for (int c = 0; c < 4; c++)
                aBox(4 + c * 10 + (r % 2) * 5, 6 + r * 8, 1, 8);
        }
        break;
    case TILE_TOOL_MINE:
    case TILE_TOOL_MINE_UP:
    case TILE_TOOL_MINE_DOWN:
    {
        g->SetColor(Color(125, 85, 45));    aBox(4, 26, 38, 12);
        g->SetColor(Color(80, 55, 25));     aBox(10, 28, 26, 6);
        if (Image* aHand = ModArt_Get("mine_water"))
        {
            float aScale = 26.0f * s / static_cast<float>(std::max(aHand->mHeight, 1));
            Graphics aG(*g);
            aG.SetLinearBlend(true);
            DrawFlipped(&aG, aHand, x + 23 * s, y + 18 * s, aScale, theTool == TILE_TOOL_MINE_DOWN);
        }
        g->SetColor(Color(255, 230, 90));   // arrows: up (left), down (right)
        for (int i = 0; i < 5; i++)
        {
            if (theTool != TILE_TOOL_MINE_DOWN)
                aBox(7 - i * 0.5f, 4 + i, 1 + i, 1);
            if (theTool != TILE_TOOL_MINE_UP)
                aBox(37 - i * 0.5f, 34 - i, 1 + i, 1);
        }
        break;
    }
    case TILE_TOOL_GRASS:
        for (int r = 0; r < 2; r++)
            for (int c = 0; c < 2; c++)
            {
                g->SetColor((r + c) % 2 ? Color(85, 160, 45) : Color(115, 195, 65));
                aBox(4 + c * 19, 6 + r * 16, 19, 16);
            }
        g->SetColor(Color(60, 130, 30));
        for (int i = 0; i < 6; i++)
            aBox(7 + i * 6, 34, 2, 4);
        break;
    case TILE_TOOL_SAND:
        g->SetColor(Color(228, 203, 142));  aBox(4, 6, 38, 32);
        g->SetColor(Color(195, 165, 105));  aBox(9, 12, 4, 3); aBox(28, 17, 4, 3); aBox(16, 27, 4, 3); aBox(33, 31, 4, 3);
        g->SetColor(Color(255, 150, 60));   aBox(10, 20, 12, 2); aBox(24, 10, 10, 2);   // heat
        break;
    case TILE_TOOL_ENDANGERED:
        g->SetColor(Color(60, 110, 40));    aBox(4, 6, 38, 32);
        g->SetColor(Color(255, 70, 50));
        aBox(4, 6, 10, 3); aBox(4, 6, 3, 10); aBox(32, 6, 10, 3); aBox(39, 6, 3, 10);
        aBox(4, 35, 10, 3); aBox(4, 28, 3, 10); aBox(32, 35, 10, 3); aBox(39, 28, 3, 10);
        aBox(21, 11, 4, 15); aBox(21, 29, 4, 4);   // "!"
        break;
    case TILE_TOOL_SNOW:
        g->SetColor(Color(60, 110, 40));    aBox(4, 6, 38, 32);
        g->SetColor(Color(200, 220, 245));  aBox(6, 22, 34, 14);
        g->SetColor(Color(245, 250, 255));  aBox(8, 18, 30, 14); aBox(14, 12, 18, 8);
        g->SetColor(Color(255, 255, 255));  aBox(16, 14, 6, 3);
        break;
    case TILE_TOOL_ICE:
        g->SetColor(Color(175, 215, 240));  aBox(4, 6, 38, 32);
        g->SetColor(Color(130, 180, 220));  aBox(10, 20, 14, 1); aBox(24, 21, 10, 1); aBox(14, 30, 18, 1);
        g->SetColor(Color(245, 252, 255));  aBox(9, 10, 18, 3); aBox(12, 15, 8, 2);
        break;
    case TILE_TOOL_LAVA:
        g->SetColor(Color(215, 75, 20));    aBox(4, 6, 38, 32);
        g->SetColor(Color(255, 190, 50));   aBox(8, 10, 30, 24);
        g->SetColor(Color(70, 30, 20));     aBox(10, 13, 9, 4); aBox(25, 20, 10, 4); aBox(13, 27, 8, 4);
        g->SetColor(Color(255, 245, 170));  aBox(30, 11, 3, 3); aBox(22, 30, 3, 3);
        break;
    case TILE_TOOL_STONE:
        g->SetColor(Color(85, 82, 78));     aBox(4, 6, 38, 32);
        g->SetColor(Color(165, 162, 155));  aBox(6, 8, 15, 9); aBox(23, 8, 17, 9); aBox(10, 19, 16, 8); aBox(28, 19, 12, 8); aBox(6, 29, 18, 7); aBox(26, 29, 14, 7);
        break;
    case TILE_TOOL_MUD:
        g->SetColor(Color(105, 72, 40));    aBox(4, 6, 38, 32);
        g->SetColor(Color(75, 48, 25));     aBox(8, 12, 16, 6); aBox(22, 26, 16, 6);
        g->SetColor(Color(140, 105, 65));   aBox(28, 12, 8, 3); aBox(9, 30, 8, 3);
        break;
    case TILE_TOOL_SWAMP:
        g->SetColor(Color(62, 82, 45));     aBox(4, 6, 38, 32);
        g->SetColor(Color(45, 62, 32));     aBox(8, 12, 22, 3); aBox(16, 22, 22, 3); aBox(8, 31, 20, 3);
        g->SetColor(Color(120, 150, 80));   aBox(30, 10, 6, 6);
        break;
    case TILE_TOOL_TALL_GRASS:
        g->SetColor(Color(50, 115, 35));    aBox(4, 6, 38, 32);
        for (int i = 0; i < 9; i++)
        {
            g->SetColor(i % 2 ? Color(85, 165, 55) : Color(40, 100, 30));
            aBox(5 + i * 4, 8 + (i * 5) % 9, 2, 30 - (i * 5) % 9);
        }
        break;
    case TILE_TOOL_TRAMPOLINE:
        g->SetColor(Color(60, 110, 40));    aBox(4, 6, 38, 32);
        g->SetColor(Color(25, 25, 30));     aBox(8, 20, 30, 6);
        g->SetColor(Color(40, 90, 200));    aBox(6, 26, 34, 3); aBox(8, 29, 3, 7); aBox(35, 29, 3, 7);
        g->SetColor(Color(255, 255, 255));  aBox(21, 8, 4, 4); aBox(19, 13, 8, 2);
        break;
    case TILE_TOOL_PORTAL:
    case TILE_TOOL_PORTAL_BACK:
        g->SetColor(Color(30, 30, 45));     aBox(4, 6, 38, 32);
        g->SetColor(Color(255, 150, 40));   // v2.43: a round ring
        aBox(17, 8, 12, 3); aBox(17, 33, 12, 3); aBox(10, 14, 3, 16); aBox(33, 14, 3, 16);
        aBox(13, 10, 4, 4); aBox(29, 10, 4, 4); aBox(13, 30, 4, 4); aBox(29, 30, 4, 4);
        if (theTool == TILE_TOOL_PORTAL_BACK)
        {
            g->SetColor(Color(220, 40, 40)); aBox(16, 18, 14, 3); aBox(16, 18, 3, 9); aBox(13, 25, 9, 3);
        }
        break;
    case TILE_TOOL_PORTAL_SQUARE:
    case TILE_TOOL_PORTAL_SQUARE_BACK:
        g->SetColor(Color(30, 30, 45));     aBox(4, 6, 38, 32);
        g->SetColor(Color(60, 160, 255));   aBox(10, 9, 26, 3); aBox(10, 32, 26, 3); aBox(10, 9, 3, 26); aBox(33, 9, 3, 26);
        if (theTool == TILE_TOOL_PORTAL_SQUARE_BACK)
        {
            g->SetColor(Color(220, 40, 40)); aBox(16, 18, 14, 3); aBox(16, 18, 3, 9); aBox(13, 25, 9, 3);
        }
        break;
    case TILE_TOOL_HOUSE:
        g->SetColor(Color(75, 140, 45));    aBox(4, 6, 38, 32);
        g->SetColor(Color(230, 210, 170));  aBox(11, 21, 24, 15);
        g->SetColor(Color(170, 50, 40));    aBox(9, 18, 28, 4); aBox(13, 14, 20, 4); aBox(18, 10, 10, 4);
        g->SetColor(Color(110, 70, 35));    aBox(20, 27, 6, 9);
        g->SetColor(Color(150, 200, 240));  aBox(13, 24, 5, 4); aBox(28, 24, 5, 4);
        break;
    case TILE_TOOL_WORK:   // v2.51
        g->SetColor(Color(75, 140, 45));    aBox(4, 6, 38, 32);
        g->SetColor(Color(120, 125, 135));  aBox(12, 10, 22, 26);
        g->SetColor(Color(150, 200, 240));  aBox(15, 13, 5, 4); aBox(26, 13, 5, 4); aBox(15, 21, 5, 4); aBox(26, 21, 5, 4);
        g->SetColor(Color(90, 230, 90));    aBox(21, 28, 4, 8);
        break;
    case TILE_TOOL_SHOP:   // v2.53
        g->SetColor(Color(75, 140, 45));    aBox(4, 6, 38, 32);
        g->SetColor(Color(225, 200, 150));  aBox(10, 16, 26, 20);
        g->SetColor(Color(210, 50, 50));    aBox(8, 18, 6, 5); aBox(20, 18, 6, 5); aBox(32, 18, 6, 5);
        g->SetColor(Color(255, 255, 255));  aBox(14, 18, 6, 5); aBox(26, 18, 6, 5);
        g->SetColor(Color(60, 160, 50));    aBox(20, 8, 6, 8);
        break;
    case TILE_TOOL_CRATER:
    case TILE_TOOL_LAVA_CRATER:
        g->SetColor(Color(60, 110, 40));    aBox(4, 6, 38, 32);
        g->SetColor(Color(110, 75, 40));    aBox(7, 15, 32, 18);
        g->SetColor(Color(70, 45, 25));     aBox(10, 18, 26, 12);
        if (theTool == TILE_TOOL_LAVA_CRATER)
        {
            g->SetColor(Color(235, 90, 20));    aBox(12, 20, 22, 8);
            g->SetColor(Color(255, 210, 70));   aBox(15, 22, 8, 3); aBox(26, 24, 5, 2);
        }
        else
        {
            g->SetColor(Color(45, 28, 15));     aBox(14, 21, 18, 6);
        }
        break;
    case TILE_TOOL_DELETE:        g->SetColor(Color(90, 30, 30));     aBox(4, 6, 38, 32);
        g->SetColor(Color(255, 90, 80));
        for (int i = 0; i < 24; i++) { aBox(11 + i, 10 + i, 3, 3); aBox(35 - i, 10 + i, 3, 3); }
        break;
    default:
        break;
    }
}

const char* SandboxTiles_ToolLabel(int theTool)
{
    static const char* kLabels[NUM_TILE_TOOLS] = { "AIR", "DIRT", "GRASS", "SAND", "WATER", "FOG", "ROOF", "MINING", "TOP MINE", "BOT MINE", "ENDANGER", "SNOW", "ICE", "LAVA", "CRATER", "LAVA PIT", "STONE", "MUD", "SWAMP", "TALLGRASS", "BOUNCE", "PORTAL O", "PORTAL []", "BACK O", "BACK []", "HOUSE", "WORK", "SHOP", "DELETE" };
    return theTool >= 0 && theTool < NUM_TILE_TOOLS ? kLabels[theTool] : "";
}

const char* SandboxTiles_ToolName(int theTool)
{
    static const char* kNames[NUM_TILE_TOOLS] = {
        "Air tile (only flying plants; zombies fall)", "Dirt tile (nothing grows)", "Grass tile (plant anything, no pot needed)", "Sand tile (bakes in the sun away from water)",
        "Water tile", "Fog tile", "Roof tile (needs a Flower Pot)", "Mining zone (moves zombies 1 lane)",
        "Top Mining (moves zombies 1 lane up)", "Bottom Mining (moves zombies 1 lane down)", "Endangered tile (lose if its plant is eaten)", "Snow (click again for a thicker layer)",
        "Ice tile (slows zombies and plants on it)", "Lava tile (burns zombies, nothing grows)",
        "Crater (nothing can be planted)", "Lava crater (only a Mega Doom-shroom)",
        "Stone path (nothing grows, zombies walk faster)", "Mud (zombies wade slowly)", "Swamp (murky water)",
        "Tall grass (hides zombies from plants)", "Trampoline (zombies bounce over a plant)", "Circle portal (pairs with the next circle)",
        "Square portal (pairs with the next square)", "Backwards circle portal (turns things around)",
        "Backwards square portal (turns things around)", "Crazy Dave's house (he walks on stone paths)", "Crazy Dave's work (he earns money there)", "Crazy Dave's shop (he buys plants there)", "Delete tiles"
    };
    return theTool >= 0 && theTool < NUM_TILE_TOOLS ? kNames[theTool] : "";
}

const char* SandboxTiles_ToolNote(int theTool)
{
    switch (theTool)
    {
    case TILE_TOOL_FOG:    return "BLOVER BLOWS IT AWAY FOR GOOD";
    case TILE_TOOL_MINE:   return "50/50: 1 LANE UP OR DOWN";
    case TILE_TOOL_MINE_UP:   return "ALWAYS 1 LANE UP";
    case TILE_TOOL_MINE_DOWN: return "ALWAYS 1 LANE DOWN";
    case TILE_TOOL_SAND:   return "HOT AWAY FROM WATER, WET (SLOW) NEXT TO IT";
    case TILE_TOOL_ENDANGERED: return "PROTECT THE PLANT YOU PUT HERE";
    case TILE_TOOL_SNOW:   return "SLOWS PLANTS, ICE BALLS MAKE IT A GIANT SNOWBALL";
    case TILE_TOOL_ICE:    return "CHILLS ZOMBIES, PLANTS ON IT GO HALF SPEED";
    case TILE_TOOL_LAVA:   return "ONLY A MEGA DOOM-SHROOM GROWS, PEAS CATCH FIRE";
    case TILE_TOOL_CRATER: return "A DOOM-SHROOM CRATER THAT STAYS";
    case TILE_TOOL_LAVA_CRATER: return "MEGA DOOM LAVA: SPORES OVER IT CATCH FIRE";
    case TILE_TOOL_STONE:  return "NO PLANTS, ZOMBIES GO 1.5X SPEED";
    case TILE_TOOL_MUD:    return "SLOW ZOMBIES, BIG ONES GET STUCK";
    case TILE_TOOL_SWAMP:  return "SLOWS SWIMMERS, LILY PADS SINK";
    case TILE_TOOL_TALL_GRASS: return "PLANTS CAN'T SEE ZOMBIES IN IT";
    case TILE_TOOL_TRAMPOLINE: return "BOUNCES ZOMBIES OVER A PLANT";
    case TILE_TOOL_PORTAL: return "CONNECTS TO THE NEXT CIRCLE PORTAL";
    case TILE_TOOL_PORTAL_SQUARE: return "CONNECTS TO THE NEXT SQUARE PORTAL";
    case TILE_TOOL_PORTAL_BACK: return "A CIRCLE PORTAL THAT TURNS THINGS AROUND";
    case TILE_TOOL_PORTAL_SQUARE_BACK: return "A SQUARE PORTAL THAT TURNS THINGS AROUND";
    case TILE_TOOL_HOUSE:  return "DAVE WALKS THE STONE PATHS TOUCHING IT";
    case TILE_TOOL_WORK:   return "PUT IT NEXT TO A PATH: DAVES EARN $ HERE";
    case TILE_TOOL_SHOP:   return "DAVES BUY THEIR PLANTS HERE, THEN PLANT THEM";
    case TILE_TOOL_DELETE: return "REMOVES PLACED TILES";
    default:               return "CLICK OR DRAG ON THE LAWN";
    }
}
