// PvZ 1.5: the Blizzard weather and plant slowing (see Blizzard.h)
#include "Blizzard.h"
#include "SandboxTiles.h"   // v2.33: ice tiles
#include "Board.h"
#include "Plant.h"
#include "Zombie.h"
#include "Cheats.h"
#include "CustomMaps.h"
#include "Badges.h"
#include "CursorObject.h"
#include "../LawnApp.h"
#include "../Resources.h"
#include "../GameConstants.h"
#include "../PvzpLib/PvzpFoley.h"
#include "graphics/Graphics.h"
#include "misc/Rect.h"
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <unordered_set>
#include "../PvzpLib/Reanimator.h"
#include <vector>

using namespace Sexy;

static const int MAX_PILE = 3;
static const int THROW_RANGE = 320;     // 4 tiles
static const int THROW_TICKS = 50;      // flight time
static const int THROW_COOLDOWN = 150;  // after picking up, before the throw

struct Snowball
{
    float   mFromX, mFromY, mToX, mToY;
    int     mAge;
    int     mCol, mRow;
};

static Board* gBoard = nullptr;
static std::unordered_set<int> gGiantBossBalls;   // v2.22: Dr. Zomboss's ice balls that turned giant (ReanimationIDs)
static std::unordered_set<Plant*> gSprayed;       // plants a giant boss ball already sprayed snow for
static int gPile[MAX_GRID_SIZE_X][MAX_GRID_SIZE_Y];
static bool gPlaced[MAX_GRID_SIZE_X][MAX_GRID_SIZE_Y];   // v2.21: put there with the SNOW tile, doesn't melt
static int gNextPile = 300;
static int gGrowTimer = 0;
static int gMeltTimer = 0;
static std::unordered_map<Zombie*, int> gCarrying;   // zombie -> ticks until it may throw
static std::vector<Snowball> gBalls;
static std::unordered_map<Plant*, int> gChill;       // plant -> ticks of slowing left (hypno snow peas)

void Blizzard_Reset()
{
    gBoard = nullptr;
    for (int x = 0; x < MAX_GRID_SIZE_X; x++)
        for (int y = 0; y < MAX_GRID_SIZE_Y; y++)
        {
            gPile[x][y] = 0;
            gPlaced[x][y] = false;
        }
    gNextPile = 300;
    gGrowTimer = gMeltTimer = 0;
    gCarrying.clear();
    gBalls.clear();
    gChill.clear();
    gGiantBossBalls.clear();
    gSprayed.clear();
}

static int NumRows(Board* theBoard)
{
    return theBoard->StageHas6Rows() ? 6 : 5;
}

static bool ValidTile(Board* theBoard, int theCol, int theRow)
{
    return theCol >= 0 && theCol < MAX_GRID_SIZE_X && theRow >= 0 && theRow < NumRows(theBoard) && theBoard->RowCanHaveZombies(theRow);
}

static bool HasTorchwood(Board* theBoard, int theCol, int theRow)
{
    for (Plant* aPlant : theBoard->mPlants)
        if (!aPlant->mDead && aPlant->mPlantCol == theCol && aPlant->mRow == theRow && aPlant->mSeedType == SeedType::SEED_TORCHWOOD)
            return true;
    return false;
}

// v2.35: a Torchwood within 1 tile (the 3x3 around it) melts snow, placed snow too
static bool TorchwoodNear(Board* theBoard, int theCol, int theRow)
{
    for (Plant* aPlant : theBoard->mPlants)
        if (!aPlant->mDead && aPlant->mSeedType == SeedType::SEED_TORCHWOOD &&
            std::abs(aPlant->mPlantCol - theCol) <= 1 && std::abs(aPlant->mRow - theRow) <= 1)
            return true;
    return false;
}

static Rect TileRect(Board* theBoard, int theCol, int theRow)
{
    int aHeight = theBoard->StageHas6Rows() ? 85 : 100;
    return Rect(theBoard->GridToPixelX(theCol, theRow), theBoard->GridToPixelY(theCol, theRow), 80, aHeight);
}

static bool PlantOnTile(Board* theBoard, int theCol, int theRow)
{
    for (Plant* aPlant : theBoard->mPlants)
        if (!aPlant->mDead && aPlant->mPlantCol == theCol && aPlant->mRow == theRow)
            return true;
    return false;
}

static bool WalksOnGround(Zombie* theZombie)
{
    return !theZombie->mDead && !theZombie->IsDeadOrDying() && theZombie->IsOnBoard() && !theZombie->mMindControlled &&
        theZombie->mZombieHeight == ZombieHeight::HEIGHT_ZOMBIE_NORMAL && !theZombie->IsFlying() &&
        theZombie->mZombiePhase != ZombiePhase::PHASE_RISING_FROM_GRAVE && theZombie->mZombieType != ZombieType::ZOMBIE_BOSS &&
        !theZombie->mSkyDragon && !theZombie->mSkyCarrier && !theZombie->mSkyAttacker && !theZombie->mSandboxJetpack;
}

static int ZombieCol(Zombie* theZombie)
{
    int aCenter = static_cast<int>(theZombie->mPosX) + 40;
    if (aCenter < LAWN_XMIN || aCenter >= LAWN_XMIN + MAX_GRID_SIZE_X * 80)
        return -1;
    return (aCenter - LAWN_XMIN) / 80;
}

static Plant* ThrowTarget(Board* theBoard, Zombie* theZombie)
{
    Plant* aBest = nullptr;
    int aZombieX = static_cast<int>(theZombie->mPosX) + 30;
    for (Plant* aPlant : theBoard->mPlants)
    {
        if (aPlant->mDead || aPlant->mRow != theZombie->mRow || aPlant->mSandboxHypno || aPlant->NotOnGround())
            continue;
        int aPlantX = aPlant->mX + 40;
        if (aPlantX >= aZombieX || aZombieX - aPlantX > THROW_RANGE)
            continue;
        if (aBest == nullptr || aPlant->mX > aBest->mX)
            aBest = aPlant;   // the closest one ahead
    }
    return aBest;
}

static void UseBoard(Board* theBoard);

void Blizzard_Update(Board* theBoard)
{
    UseBoard(theBoard);
    for (auto aIt = gChill.begin(); aIt != gChill.end();)
        aIt = aIt->first->mDead || aIt->second <= 0 ? gChill.erase(aIt) : std::next(aIt);
    if (theBoard->mApp->mGameScene != GameScenes::SCENE_PLAYING || theBoard->mPaused || CustomMaps_LawnStill())
        return;

    bool aBlizzard = Cheats_SandboxWeather() == WEATHER_BLIZZARD;
    int aRows = NumRows(theBoard);

    if (aBlizzard)
    {
        // new snow lands on a random tile (not on water)
        if (--gNextPile <= 0)
        {
            gNextPile = 250 + Rand(300);
            int aCol = Rand(MAX_GRID_SIZE_X), aRow = Rand(aRows);
            if (ValidTile(theBoard, aCol, aRow) && !theBoard->IsPoolSquare(aCol, aRow))
                gPile[aCol][aRow] = std::min(gPile[aCol][aRow] + 1, MAX_PILE);
        }
        // and the piles keep growing
        if (++gGrowTimer >= 1200)
        {
            gGrowTimer = 0;
            for (int y = 0; y < aRows; y++)
                for (int x = 0; x < MAX_GRID_SIZE_X; x++)
                    if (gPile[x][y] > 0 && Rand(3) == 0)
                        gPile[x][y] = std::min(gPile[x][y] + 1, MAX_PILE);
        }
    }
    else if (++gMeltTimer >= 400)
    {
        gMeltTimer = 0;   // no blizzard: the snow melts away
        for (int y = 0; y < MAX_GRID_SIZE_Y; y++)
            for (int x = 0; x < MAX_GRID_SIZE_X; x++)
                if (gPile[x][y] > 0 && !gPlaced[x][y])
                    gPile[x][y]--;
    }
    // v2.35: a Torchwood melts the snow around it, one layer every 2 seconds
    static int sTorchMelt = 0;
    if (++sTorchMelt >= 200)
    {
        sTorchMelt = 0;
        for (int y = 0; y < aRows; y++)
            for (int x = 0; x < MAX_GRID_SIZE_X; x++)
                if (gPile[x][y] > 0 && !HasTorchwood(theBoard, x, y) && TorchwoodNear(theBoard, x, y))
                    gPile[x][y]--;
    }
    for (int y = 0; y < aRows; y++)
        for (int x = 0; x < MAX_GRID_SIZE_X; x++)
            if (gPile[x][y] > 0 && (HasTorchwood(theBoard, x, y) || theBoard->IsPoolSquare(x, y)))
                Blizzard_ClearSnow(x, y);
            else if (gPile[x][y] <= 0)
                gPlaced[x][y] = false;   // a Torchwood melts it, water swallows it

    // zombies pick snow up and throw it at plants
    for (auto aIt = gCarrying.begin(); aIt != gCarrying.end();)
        aIt = aIt->first->mDead || aIt->first->IsDeadOrDying() || aIt->first->mMindControlled ? gCarrying.erase(aIt) : std::next(aIt);
    for (Zombie* aZombie : theBoard->mZombies)
    {
        if (!WalksOnGround(aZombie))
            continue;
        auto aCarry = gCarrying.find(aZombie);
        if (aCarry == gCarrying.end())
        {
            int aCol = ZombieCol(aZombie);
            if (aCol >= 0 && aZombie->mRow >= 0 && aZombie->mRow < aRows && gPile[aCol][aZombie->mRow] > 0 && !aZombie->mIsEating)
            {
                gPile[aCol][aZombie->mRow]--;
                gCarrying[aZombie] = THROW_COOLDOWN;
            }
            continue;
        }
        if (aCarry->second > 0)
        {
            aCarry->second--;
            continue;
        }
        Plant* aTarget = ThrowTarget(theBoard, aZombie);
        if (aTarget == nullptr)
            continue;
        Snowball aBall;
        aBall.mFromX = aZombie->mPosX + 20.0f;
        aBall.mFromY = aZombie->mPosY + 50.0f;
        aBall.mToX = aTarget->mX + 40.0f;
        aBall.mToY = aTarget->mY + 30.0f;
        aBall.mAge = 0;
        aBall.mCol = aTarget->mPlantCol;
        aBall.mRow = aTarget->mRow;
        gBalls.push_back(aBall);
        gCarrying.erase(aCarry);
        theBoard->mApp->PlaySample(SOUND_THROW);
    }

    for (size_t i = 0; i < gBalls.size();)
    {
        Snowball& aBall = gBalls[i];
        if (++aBall.mAge < THROW_TICKS)   // (a negative age: not thrown yet)
        {
            i++;
            continue;
        }
        if (ValidTile(theBoard, aBall.mCol, aBall.mRow) && !theBoard->IsPoolSquare(aBall.mCol, aBall.mRow))
            gPile[aBall.mCol][aBall.mRow] = std::min(gPile[aBall.mCol][aBall.mRow] + 1, MAX_PILE);   // snow on the plant
        theBoard->mApp->PlaySample(SOUND_SPLAT);
        gBalls.erase(gBalls.begin() + i);
    }
}

// ---- v2.21: snow layers and the giant snowball ----

int Blizzard_SnowAt(int theCol, int theRow)
{
    if (theCol < 0 || theCol >= MAX_GRID_SIZE_X || theRow < 0 || theRow >= MAX_GRID_SIZE_Y)
        return 0;
    return gPile[theCol][theRow];
}

static void UseBoard(Board* theBoard)
{
    if (gBoard != theBoard)
    {
        Blizzard_Reset();
        gBoard = theBoard;
    }
}

bool Blizzard_AddSnow(Board* theBoard, int theCol, int theRow, int theAmount, bool thePlaced)
{
    UseBoard(theBoard);
    if (!ValidTile(theBoard, theCol, theRow) || theBoard->IsPoolSquare(theCol, theRow) || gPile[theCol][theRow] >= MAX_PILE)
        return false;
    gPile[theCol][theRow] = std::min(gPile[theCol][theRow] + theAmount, MAX_PILE);
    if (thePlaced)
        gPlaced[theCol][theRow] = true;
    return true;
}

void Blizzard_MeltRow(Board* theBoard, int theRow)
{
    if (theBoard == nullptr || theRow < 0 || theRow >= MAX_GRID_SIZE_Y)
        return;
    for (int x = 0; x < MAX_GRID_SIZE_X; x++)
        Blizzard_ClearSnow(x, theRow);   // placed snow too
}

void Blizzard_ClearSnow(int theCol, int theRow)
{
    if (theCol < 0 || theCol >= MAX_GRID_SIZE_X || theRow < 0 || theRow >= MAX_GRID_SIZE_Y)
        return;
    gPile[theCol][theRow] = 0;
    gPlaced[theCol][theRow] = false;
}

int Blizzard_TakeSnow(Board* theBoard, int theCol, int theRow)
{
    if (theBoard != gBoard)
        return 0;
    int aSnow = Blizzard_SnowAt(theCol, theRow);
    Blizzard_ClearSnow(theCol, theRow);
    return aSnow;
}

void Blizzard_SnowSpray(Board* theBoard, float theX, float theY, int theCol, int theRow)
{
    UseBoard(theBoard);
    for (int k = 1; k <= 5; k++)
    {
        int aCol = theCol - k;   // ahead of it: toward the house
        if (aCol < 0)
            break;
        Rect aTile = TileRect(theBoard, aCol, theRow);
        Snowball aBall;
        aBall.mFromX = theX;
        aBall.mFromY = theY;
        aBall.mToX = aTile.mX + 40.0f;
        aBall.mToY = aTile.mY + aTile.mHeight - 30.0f;
        aBall.mAge = -k * 4;   // not all at once
        aBall.mCol = aCol;
        aBall.mRow = theRow;
        gBalls.push_back(aBall);
    }
    theBoard->mApp->PlaySample(SOUND_THROW);
}

// ---- v2.22: Dr. Zomboss's ice ball ----

float Blizzard_BossIceBall(Board* theBoard, Reanimation* theBall, float theCenterX, int theCol, int theRow)
{
    UseBoard(theBoard);
    int aID = static_cast<int>(theBoard->mApp->ReanimationGetID(theBall));
    bool aGiant = gGiantBossBalls.count(aID) != 0;
    if (theCol >= 0 && Blizzard_TakeSnow(theBoard, theCol, theRow) > 0 && !aGiant)
    {
        aGiant = true;
        gGiantBossBalls.insert(aID);
        if (!Cheats_IsSandbox())
            Badges_Give(theBoard->mApp, BADGE_SNOWBALL);   // v2.24
        theBall->OverrideScale(1.5f, 1.5f);
        theBall->mExtraAdditiveColor = Color(110, 110, 110);   // whiter
        theBall->mEnableExtraAdditiveDraw = true;
        theBoard->mApp->PlaySample(SOUND_FROZEN);
    }
    if (!aGiant)
        return 0.0f;
    if (theCol >= 0)
    {
        for (Plant* aPlant : theBoard->mPlants)
        {
            if (aPlant->mDead || aPlant->mSquished || aPlant->mPlantCol != theCol || aPlant->mRow != theRow || gSprayed.count(aPlant))
                continue;
            gSprayed.insert(aPlant);   // it's about to be crushed: 5 snowballs fly out ahead
            Blizzard_SnowSpray(theBoard, theCenterX, theBoard->GetPosYBasedOnRow(theCenterX, theRow) - 30.0f, theCol, theRow);
            break;
        }
    }
    return 50.0f;
}

bool Blizzard_PlantChilled(Plant* thePlant)
{
    if (thePlant->IsOnBoard() && SandboxTiles_IsIce(thePlant->mBoard, thePlant->mPlantCol, thePlant->mRow))
        return true;   // v2.33: icy blue on an ice tile
    auto aIt = gChill.find(thePlant);
    return aIt != gChill.end() && aIt->second > 0;
}

bool Blizzard_PlantSkipsTick(Plant* thePlant)
{
    bool aSlow = false;
    auto aIt = gChill.find(thePlant);
    if (aIt != gChill.end() && aIt->second > 0)
    {
        aIt->second--;
        aSlow = true;
    }
    if (thePlant->mBoard == gBoard && gBoard != nullptr && thePlant->mPlantCol >= 0 && thePlant->mPlantCol < MAX_GRID_SIZE_X &&
        thePlant->mRow >= 0 && thePlant->mRow < MAX_GRID_SIZE_Y && gPile[thePlant->mPlantCol][thePlant->mRow] > 0)
        aSlow = true;   // snow on it
    if (SandboxTiles_IsIce(thePlant->mBoard, thePlant->mPlantCol, thePlant->mRow))
        aSlow = true;   // v2.33: an ice tile
    if (!aSlow)
        return false;
    return (thePlant->mBoard->mMainCounter & 1) != 0;   // half speed
}

void Blizzard_SlowPlant(Plant* thePlant, int theTicks)
{
    int& aTicks = gChill[thePlant];
    aTicks = std::max(aTicks, theTicks);
}

void Blizzard_PlantDied(Plant* thePlant)
{
    gChill.erase(thePlant);
}

bool Blizzard_MouseDown(Board* theBoard, int x, int y, int theClickCount)
{
    if (theBoard != gBoard || theClickCount <= 0 || theBoard->mCursorObject->mCursorType != CursorType::CURSOR_TYPE_NORMAL ||
        theBoard->mApp->mGameScene != GameScenes::SCENE_PLAYING)
        return false;
    int aCol = theBoard->PixelToGridX(x, y), aRow = theBoard->PixelToGridY(x, y);
    if (aCol < 0 || aRow < 0 || aCol >= MAX_GRID_SIZE_X || aRow >= MAX_GRID_SIZE_Y || gPile[aCol][aRow] <= 0)
        return false;
    HitResult aHit;
    theBoard->MouseHitTest(x, y, &aHit);
    if (aHit.mObjectType == GameObjectType::OBJECT_TYPE_COIN)
        return false;   // collecting sun comes first
    gPile[aCol][aRow]--;   // shovel some snow away by hand
    theBoard->mApp->PlaySample(SOUND_SHOVEL);
    return true;
}

static void DrawBall(Graphics* g, float theX, float theY, int theSize)
{
    g->SetColor(Color(235, 245, 255));
    g->FillRect(static_cast<int>(theX) - theSize / 2, static_cast<int>(theY) - theSize / 2 + 2, theSize, theSize - 4);
    g->FillRect(static_cast<int>(theX) - theSize / 2 + 2, static_cast<int>(theY) - theSize / 2, theSize - 4, theSize);
    g->SetColor(Color(170, 200, 235));
    g->FillRect(static_cast<int>(theX) - theSize / 2 + 2, static_cast<int>(theY) + theSize / 2 - 3, theSize - 4, 2);
}

void Blizzard_Draw(Board* theBoard, Graphics* g)
{
    if (theBoard != gBoard)
        return;
    int aRows = NumRows(theBoard);
    for (int y = 0; y < aRows; y++)
    {
        for (int x = 0; x < MAX_GRID_SIZE_X; x++)
        {
            int aSize = gPile[x][y];
            if (aSize <= 0)
                continue;
            Rect aTile = TileRect(theBoard, x, y);
            int aW = 34 + aSize * 12, aH = 8 + aSize * 7;
            int aX = aTile.mX + (80 - aW) / 2;
            // on a plant: a snow cap over it; on bare ground: a mound at the bottom of the tile
            int aY = PlantOnTile(theBoard, x, y) ? aTile.mY + 18 : aTile.mY + aTile.mHeight - 12 - aH;
            g->SetColor(Color(200, 220, 245));
            g->FillRect(aX, aY + aH - 4, aW, 4);
            g->SetColor(Color(245, 250, 255));
            g->FillRect(aX + 4, aY + aH / 3, aW - 8, aH - aH / 3 - 4);
            g->FillRect(aX + aW / 5, aY, aW - aW * 2 / 5, aH / 3 + 2);
            g->SetColor(Color(255, 255, 255));
            g->FillRect(aX + aW / 4, aY + 2, aW / 5, 3);
        }
    }
    for (const auto& aCarry : gCarrying)
    {
        Zombie* aZombie = aCarry.first;
        if (!aZombie->mDead)
            DrawBall(g, aZombie->mPosX + 18.0f, aZombie->mPosY + 70.0f, 14);   // held up in its hand
    }
    for (const Snowball& aBall : gBalls)
    {
        if (aBall.mAge < 0)
            continue;
        float t = static_cast<float>(aBall.mAge) / THROW_TICKS;
        float aX = aBall.mFromX + (aBall.mToX - aBall.mFromX) * t;
        float aY = aBall.mFromY + (aBall.mToY - aBall.mFromY) * t - 90.0f * 4.0f * t * (1.0f - t);   // an arc
        DrawBall(g, aX, aY, 14);
    }
}
