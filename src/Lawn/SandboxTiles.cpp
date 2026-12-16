// PvZ 1.5: Sandbox tiles (see SandboxTiles.h)
#include "SandboxTiles.h"
#include "Board.h"
#include "Plant.h"
#include "Zombie.h"
#include "GridItem.h"
#include "Cheats.h"
#include "ModArt.h"
#include "../LawnApp.h"
#include "../Resources.h"
#include "../GameConstants.h"
#include "../PvzpLib/PvzpFoley.h"
#include "../PvzpLib/PvzpCommon.h"
#include "../PvzpLib/PvzpParticle.h"
#include "../PvzpLib/Reanimator.h"
#include "graphics/Graphics.h"
#include "misc/SexyMatrix.h"
#include <algorithm>
#include <cmath>
#include <unordered_map>

using namespace Sexy;

Image* SkyCity_GetSkyImage(LawnApp* theApp, int& theImageX, int& theImageY);   // SkyCity.cpp

enum TileGround : uint8_t { GROUND_NONE, GROUND_AIR, GROUND_DIRT, GROUND_WATER, GROUND_ROOF, GROUND_GRASS };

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
    ReanimationID   mDigReanim = ReanimationID::REANIMATIONID_NULL;
};

static SandboxTile gTiles[MAX_GRID_SIZE_X][MAX_GRID_SIZE_Y];
static Board* gTileBoard = nullptr;
static std::unordered_map<unsigned int, int> gLastMine;   // zombie ID -> the mining zone it was last moved by (col * 10 + row)

static const int FOG_BLOW_FRAMES = 60;
static const int MINE_FLASH_FRAMES = 50;
static const int MINE_JUMP = 1;   // lanes (2 before v2.14)

static bool Active(Board* theBoard)
{
    return Cheats_IsSandbox() && theBoard != nullptr && theBoard == gTileBoard;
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
}

void SandboxTiles_Reset()
{
    for (int x = 0; x < MAX_GRID_SIZE_X; x++)
        for (int y = 0; y < MAX_GRID_SIZE_Y; y++)
            gTiles[x][y] = SandboxTile();   // the old board's reanimations go with the old board
    gTileBoard = nullptr;
    gLastMine.clear();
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
    case GROUND_WATER: theBoard->mGridSquareType[theCol][theRow] = GridSquareType::GRIDSQUARE_POOL;      break;
    case GROUND_GRASS:
    case GROUND_AIR:
    case GROUND_ROOF:  theBoard->mGridSquareType[theCol][theRow] = GridSquareType::GRIDSQUARE_GRASS;     break;   // their rules are in SandboxTiles_PlantingRule
    }
    ClearTileContents(theBoard, theCol, theRow);
}

bool SandboxTiles_Apply(Board* theBoard, int theCol, int theRow, int theTool)
{
    if (!Cheats_IsSandbox() || theBoard == nullptr || !OnGrid(theCol, theRow) || theRow >= NumRows(theBoard))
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
    case TILE_TOOL_WATER:
    case TILE_TOOL_ROOF:
    {
        TileGround aGround = theTool == TILE_TOOL_AIR ? GROUND_AIR : theTool == TILE_TOOL_DIRT ? GROUND_DIRT :
            theTool == TILE_TOOL_GRASS ? GROUND_GRASS : theTool == TILE_TOOL_WATER ? GROUND_WATER : GROUND_ROOF;
        if (aTile.mGround == aGround)
            return false;
        SetGround(theBoard, theCol, theRow, aGround);
        if (aGround == GROUND_WATER)
            aApp->PlayFoley(FoleyType::FOLEY_PLANT_WATER);
        else
            aApp->PlayFoley(FoleyType::FOLEY_PLANT);
        return true;
    }
    case TILE_TOOL_FOG:
        if (aTile.mFog)
            return false;
        aTile.mFog = true;
        aTile.mFogAlpha = 255;
        aTile.mFogBlow = 0;
        aApp->PlayFoley(FoleyType::FOLEY_PLANT);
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
        aApp->PlayFoley(FoleyType::FOLEY_DIRT_RISE);
        return true;
    }
    case TILE_TOOL_DELETE:
    {
        if (aTile.mGround == GROUND_NONE && !aTile.mFog && !aTile.mMine)
            return false;
        if (aTile.mGround != GROUND_NONE)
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
        aApp->PlayFoley(FoleyType::FOLEY_USE_SHOVEL);
        return true;
    }
    default:
        return false;
    }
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
        if (aFlies || theHasFlowerPot || theSeedType == SeedType::SEED_FLOWERPOT || Plant::IsFlying(theSeedType))
            return -1;
        return PlantingReason::PLANTING_NEEDS_POT;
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
    return GroundUnderZombie(theZombie) == GROUND_GRASS;
}

bool SandboxTiles_IsGrass(Board* theBoard, int theGridX, int theGridY)
{
    return Active(theBoard) && OnGrid(theGridX, theGridY) && gTiles[theGridX][theGridY].mGround == GROUND_GRASS;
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
            if (gTiles[x][y].mFog || gTiles[x][y].mFogBlow > 0)
                return true;
    return false;
}

void SandboxTiles_Update(Board* theBoard)
{
    if (!Active(theBoard))
        return;
    UpdateFog(theBoard);
    if (theBoard->mApp->mGameScene == GameScenes::SCENE_PLAYING)
        UpdateMines(theBoard);

    // the Digger zombies digging away in land mining zones
    for (int x = 0; x < MAX_GRID_SIZE_X; x++)
    {
        for (int y = 0; y < MAX_GRID_SIZE_Y; y++)
        {
            SandboxTile& aTile = gTiles[x][y];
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
    case GROUND_DIRT:
        // the bare lawn of level 1-1, same tile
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
}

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
    case TILE_TOOL_DELETE:
        g->SetColor(Color(90, 30, 30));     aBox(4, 6, 38, 32);
        g->SetColor(Color(255, 90, 80));
        for (int i = 0; i < 24; i++) { aBox(11 + i, 10 + i, 3, 3); aBox(35 - i, 10 + i, 3, 3); }
        break;
    default:
        break;
    }
}

const char* SandboxTiles_ToolLabel(int theTool)
{
    static const char* kLabels[NUM_TILE_TOOLS] = { "AIR", "DIRT", "GRASS", "WATER", "FOG", "ROOF", "MINING", "TOP MINE", "BOT MINE", "DELETE" };
    return theTool >= 0 && theTool < NUM_TILE_TOOLS ? kLabels[theTool] : "";
}

const char* SandboxTiles_ToolName(int theTool)
{
    static const char* kNames[NUM_TILE_TOOLS] = {
        "Air tile (only flying plants; zombies fall)", "Dirt tile (nothing grows)", "Grass tile (plant anything, no pot needed)",
        "Water tile", "Fog tile", "Roof tile (needs a Flower Pot)", "Mining zone (moves zombies 1 lane)",
        "Top Mining (moves zombies 1 lane up)", "Bottom Mining (moves zombies 1 lane down)", "Delete tiles"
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
    case TILE_TOOL_DELETE: return "REMOVES PLACED TILES";
    default:               return "CLICK OR DRAG ON THE LAWN";
    }
}
