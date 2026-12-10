// PvZ 1.5: Dino Marsh challenge (see DinoMarsh.h)
#include "DinoMarsh.h"
#include "Board.h"
#include "Plant.h"
#include "Zombie.h"
#include "Cheats.h"
#include "System/PlayerInfo.h"
#include "DinoMarshImage.h"
#include "FileSystem.h"
#include "../LawnApp.h"
#include "../Resources.h"
#include "../PvzpLib/PvzpFoley.h"
#include "System/ReanimationLawn.h"
#include "../GameConstants.h"
#include "../PvzpLib/PvzpFoley.h"
#include "../PvzpLib/PvzpCommon.h"
#include "../PvzpLib/PvzpParticle.h"
#include "graphics/Graphics.h"
#include "graphics/Font.h"
#include "graphics/GLImage.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <memory>
#include <vector>

using namespace Sexy;

// ---- The map ------------------------------------------------------------------------------
// tools/pvz15/gen_dinomarsh.py scales Danny's picture so its tiles are lawn tiles (80 x 100)
static const int DINO_IMAGE_X = -34;
static const int DINO_IMAGE_Y = -10;

static std::unique_ptr<Image> gDinoImage;
static bool gDinoImageTried = false;

static Image* DinoImage(LawnApp* theApp)
{
    if (!gDinoImageTried)
    {
        gDinoImageTried = true;
        MkDir(GetAppDataPath("userdata"));
        std::string aPath = GetAppDataPath("userdata/pvz15_dinomarsh.jpg");
        {
            std::ofstream aFile(aPath, std::ios::binary | std::ios::trunc);
            aFile.write(reinterpret_cast<const char*>(kDinoMarshJpg), static_cast<std::streamsize>(kDinoMarshJpgSize));
        }
        InvalidateFileCache();
        gDinoImage.reset(theApp->GetImage(aPath));
    }
    return gDinoImage.get();
}

// ---- The dinosaurs ------------------------------------------------------------------------
enum DinoType { DINO_RAPTOR, DINO_STEGO, DINO_PTERO, DINO_TREX, DINO_ANKY, NUM_DINO_TYPES };

static const int DINO_FIRST_WAVE = 3;        // the first herd comes with wave 3...
static const int DINO_WAVE_GAP = 4;          // ...then every 4 waves
static const int DINO_MAX_STAY = 4500;       // 45 seconds: whoever's still here then wanders off

// Jurassic Marsh 1 is the easy one: the herd comes with waves 4 and 10, does less and leaves sooner
static bool Easy() { return Cheats_JurassicLevel() == 1; }
// Jurassic Marsh levels 2-5 (PvZ 1.5): the herd comes sooner and more often each level
static int FirstWave() { int l = Cheats_JurassicLevel(); return Easy() ? 4 : l >= 4 ? 2 : DINO_FIRST_WAVE; }
static int WaveGap()   { int l = Cheats_JurassicLevel(); return Easy() ? 6 : l == 5 ? 2 : l >= 3 ? 3 : DINO_WAVE_GAP; }
static int MaxStay()   { int l = Cheats_JurassicLevel(); return Easy() ? 3000 : l >= 4 ? 6000 : DINO_MAX_STAY; }
static int Limit(int theNormal, int theEasy) { return Easy() ? theEasy : theNormal; }
static const int DINO_ARRIVE_TICKS = 50;
static const int DINO_LEAVE_TICKS = 80;

struct Dino
{
    DinoType    mType = DINO_RAPTOR;
    int         mRow = 0;
    float       mX = 0.0f;          // left edge of the tile it stands on (board pixels)
    float       mHomeX = 0.0f;
    float       mDir = -1.0f;       // Raptor: which way it's pacing
    int         mDone = 0;          // kicks, flings, carries, whacks
    int         mCooldown = 0;
    int         mAge = 0;
    int         mLeaving = 0;       // > 0: walking off, counting up
    int         mAction = 0;        // > 0: in the middle of an attack (for the drawing)
    ZombieID    mCarrying = ZombieID::ZOMBIEID_NULL;   // Pterodactyl
    bool        mHypno = false;     // PvZ 1.5 Perfume-shroom: stampedes up and down its lane, trampling zombies
    int         mHypnoTime = 0;     // ticks left on your side before it wanders off
};

struct Flight
{
    ZombieID    mZombie = ZombieID::ZOMBIEID_NULL;
    float       mFromX = 0, mFromY = 0, mToX = 0, mToY = 0;
    int         mToRow = 0;
    int         mHold = 0;          // ticks held in place first (Stegosaurus tail)
    int         mAge = 0;
    int         mTime = 30;
    float       mHeight = 60.0f;
    bool        mTurnAround = false;   // Pterodactyl: lands walking the wrong way
    int         mPushCol = -1;      // Ankylosaurus: plant column to shove back on landing
    int         mToCol = 0;
    bool        mBounced = false;   // PvZ 1.5: an Umbrella Leaf over the landing tile sent it back where it came from
};

static Board* gDinoBoard = nullptr;
static std::vector<Dino> gDinos;
static std::vector<Flight> gFlights;
static std::vector<ZombieID> gRoared;      // T-Rex: zombies running faster
static int gLastHerdWave = -1;
struct Footprint { int mCol = 0, mRow = 0, mTimer = 0; };   // PvZ 1.5: the Brontosaurus's footprints (center tile)
static void UpdateFootprints();
// Sandbox stomps: the foot comes down over a short time, then squashes
struct SandboxStomp { int mCol = 0, mRow = 0, mTimer = 0; };
static std::vector<SandboxStomp> gSandboxStomps;
static const int SANDBOX_STOMP_TICKS = 60;
static void UpdateSandboxStomps(Board* theBoard);
static std::vector<Footprint> gFootprints;
static const int FOOTPRINT_TICKS = 700;   // about 7 seconds

bool DinoMarsh_Active()
{
    return Cheats_IsDinoMarsh();
}

void DinoMarsh_Reset()
{
    gDinoBoard = nullptr;
    gDinos.clear();
    gFlights.clear();
    gRoared.clear();
    gLastHerdWave = -1;
    gFootprints.clear();
    gSandboxStomps.clear();
}

static float TileX(int theCol) { return 40.0f + theCol * 80.0f; }
static float TileY(int theRow) { return 80.0f + theRow * 100.0f; }
static int ZombieCol(Zombie* theZombie) { return std::clamp(static_cast<int>((theZombie->mPosX + 40.0f - 40.0f) / 80.0f), 0, 8); }
static float ZombieXForCol(int theCol) { return TileX(theCol) - 15.0f; }

static bool InFlight(Board* theBoard, Zombie* theZombie)
{
    ZombieID aID = theBoard->ZombieGetID(theZombie);
    for (const Flight& aFlight : gFlights)
    {
        if (aFlight.mZombie == aID)
            return true;
    }
    return false;
}

// a plain zombie walking on the lawn that a dinosaur can grab
static bool CanGrab(Board* theBoard, Zombie* theZombie)
{
    if (theZombie == nullptr || theZombie->mDead || theZombie->IsDeadOrDying() || theZombie->mMindControlled)
        return false;
    if (theZombie->mZombieHeight != ZombieHeight::HEIGHT_ZOMBIE_NORMAL || theZombie->IsFlying() || theZombie->mInPool)
        return false;
    switch (theZombie->mZombieType)
    {
    case ZombieType::ZOMBIE_BOSS:
    case ZombieType::ZOMBIE_BUNGEE:
    case ZombieType::ZOMBIE_ZAMBONI:
    case ZombieType::ZOMBIE_BOBSLED:
    case ZombieType::ZOMBIE_CATAPULT:
        return false;
    default:
        break;
    }
    if (theZombie->mSkyDragon || theZombie->mSkyCarrier || theZombie->mPosX > 760.0f || theZombie->mPosX < -20.0f)
        return false;
    return !InFlight(theBoard, theZombie);
}

static void Launch(Board* theBoard, Zombie* theZombie, int theToCol, int theToRow, int theTime, float theHeight, int theHold = 0)
{
    Flight aFlight;
    aFlight.mZombie = theBoard->ZombieGetID(theZombie);
    aFlight.mFromX = theZombie->mPosX;
    aFlight.mFromY = theZombie->mPosY;
    aFlight.mToX = ZombieXForCol(theToCol);
    aFlight.mToCol = theToCol;
    aFlight.mToRow = theToRow;
    aFlight.mToY = theZombie->GetPosYBasedOnRow(theToRow);
    aFlight.mTime = theTime;
    aFlight.mHeight = theHeight;
    aFlight.mHold = theHold;
    if (theZombie->mIsEating)
        theZombie->StopEating();
    gFlights.push_back(aFlight);
}

// ---- Pushing plants (Ankylosaurus) ---------------------------------------------------------
static bool TileHasPlant(Board* theBoard, int theCol, int theRow)
{
    for (Plant* aPlant : theBoard->mPlants)
    {
        if (!aPlant->mDead && aPlant->mRow == theRow && aPlant->mPlantCol == theCol)
            return true;
    }
    return false;
}

// Moves everything on this tile one tile toward the house, shoving whatever is there first.
// From the first column it goes off the lawn.
static void PushTile(Board* theBoard, int theCol, int theRow)
{
    if (!TileHasPlant(theBoard, theCol, theRow))
        return;
    if (theCol > 0)
        PushTile(theBoard, theCol - 1, theRow);
    for (Plant* aPlant : theBoard->mPlants)
    {
        if (aPlant->mDead || aPlant->mRow != theRow || aPlant->mPlantCol != theCol)
            continue;
        if (theCol == 0)
        {
            theBoard->mApp->AddPvzpParticle(aPlant->mX + 40, aPlant->mY + 60, static_cast<int>(RenderLayer::RENDER_LAYER_TOP), ParticleEffect::PARTICLE_PLANTING);
            aPlant->Die();
            continue;
        }
        aPlant->mPlantCol = theCol - 1;
        aPlant->mX -= 80;
        aPlant->mRenderOrder = aPlant->CalcRenderOrder();
    }
}

static int FirstPlantLeftOf(Board* theBoard, int theRow, int theCol)
{
    for (int c = std::min(theCol, 8); c >= 0; c--)
    {
        if (TileHasPlant(theBoard, c, theRow))
            return c;
    }
    return -1;
}

// ---- Herds ------------------------------------------------------------------------------
// mPurchases[71] (air zombies seen) also keeps which dinosaurs you've seen, from bit 16 up
static int SeenBit(int theKind) { return 16 << theKind; }

static void MarkSeen(LawnApp* theApp, int theKind)
{
    if (theApp == nullptr || theApp->mPlayerInfo == nullptr || Cheats_IsSandbox())
        return;
    uint32_t& aSeen = theApp->mPlayerInfo->mPurchases[PURCHASE_AIR_ZOMBIES_SEEN];
    if ((aSeen & SeenBit(theKind)) == 0)
    {
        aSeen |= SeenBit(theKind);
        theApp->mPlayerInfo->SaveDetails();
    }
}

bool DinoMarsh_Seen(LawnApp* theApp, int theKind)
{
    if (theApp == nullptr || theApp->mPlayerInfo == nullptr)
        return false;
    return (theApp->mPlayerInfo->mPurchases[PURCHASE_AIR_ZOMBIES_SEEN] & SeenBit(theKind)) != 0;
}

static void Leave(Dino& theDino)
{
    if (theDino.mLeaving == 0)
        theDino.mLeaving = 1;
}

static void SpawnHerd(Board* theBoard)
{
    std::vector<int> aRows;
    for (int r = 0; r < MAX_GRID_SIZE_Y; r++)
    {
        if (theBoard->RowCanHaveZombies(r))
            aRows.push_back(r);
    }
    int aTypes[NUM_DINO_TYPES] = { DINO_RAPTOR, DINO_STEGO, DINO_PTERO, DINO_TREX, DINO_ANKY };
    for (int i = NUM_DINO_TYPES - 1; i > 0; i--)
        std::swap(aTypes[i], aTypes[Sexy::Rand(i + 1)]);

    for (size_t i = 0; i < aRows.size(); i++)
    {
        Dino aDino;
        aDino.mType = static_cast<DinoType>(aTypes[i % NUM_DINO_TYPES]);
        aDino.mRow = aRows[i];
        int aCol = 6;
        switch (aDino.mType)
        {
        case DINO_RAPTOR: aCol = 5 + Sexy::Rand(3); break;
        case DINO_STEGO:  aCol = 6 + Sexy::Rand(2); break;
        case DINO_PTERO:  aCol = 6 + Sexy::Rand(3); break;
        case DINO_TREX:   aCol = 7; break;
        case DINO_ANKY:   aCol = 8; break;
        default: break;
        }
        aDino.mX = aDino.mHomeX = TileX(aCol);
        aDino.mDir = Sexy::Rand(2) ? 1.0f : -1.0f;
        aDino.mCooldown = 100 + Sexy::Rand(100);
        gDinos.push_back(aDino);
        MarkSeen(theBoard->mApp, aDino.mType);
    }
    theBoard->mApp->PlaySample(SOUND_GARGANTUAR_THUMP);
    theBoard->ShakeBoard(0, 4);
    theBoard->DisplayAdvice("The dinosaurs are here! They help the zombies...", MessageStyle::MESSAGE_STYLE_HINT_FAST, AdviceType::ADVICE_NONE);
}

// ---- What each one does -------------------------------------------------------------------
static void UpdateRaptor(Board* theBoard, Dino& theDino)
{
    // paces its lane between the 5th and 9th columns
    theDino.mX += theDino.mDir * 0.8f;
    if (theDino.mX < TileX(4)) theDino.mDir = 1.0f;
    if (theDino.mX > TileX(8)) theDino.mDir = -1.0f;
    if (theDino.mCooldown > 0)
        return;
    for (Zombie* aZombie : theBoard->mZombies)
    {
        if (aZombie->mRow != theDino.mRow || !CanGrab(theBoard, aZombie))
            continue;
        float aGap = std::fabs(aZombie->mPosX + 40.0f - (theDino.mX + 40.0f));
        if (aGap > 60.0f)
            continue;
        int aTo = std::max(ZombieCol(aZombie) - 2, 3);   // PvZ 1.5 (Danny: too strong): up to 2 tiles, never past the 4th column
        if (aTo >= ZombieCol(aZombie))
            continue;
        Launch(theBoard, aZombie, aTo, theDino.mRow, 35, 70.0f);
        theBoard->mApp->PlaySample(SOUND_BONK);
        theDino.mAction = 25;
        theDino.mCooldown = 120;
        if (++theDino.mDone >= Limit(5, 3))
            Leave(theDino);
        return;
    }
}

static void UpdateStego(Board* theBoard, Dino& theDino)
{
    if (theDino.mCooldown > 0)
        return;
    std::vector<Zombie*> aCaught;
    for (Zombie* aZombie : theBoard->mZombies)
    {
        if (aCaught.size() >= 2)   // PvZ 1.5: 2 at a time (was 3)
            break;
        if (aZombie->mRow != theDino.mRow || !CanGrab(theBoard, aZombie))
            continue;
        float aGap = aZombie->mPosX + 40.0f - (theDino.mX + 40.0f);
        if (aGap < -50.0f || aGap > 110.0f)
            continue;   // its tail reaches its own tile and the next one
        aCaught.push_back(aZombie);
    }
    if (aCaught.empty())
        return;

    std::vector<int> aRows;
    for (int r = 0; r < MAX_GRID_SIZE_Y; r++)
    {
        if (theBoard->RowCanHaveZombies(r))
            aRows.push_back(r);
    }
    int aDinoCol = static_cast<int>((theDino.mX - 40.0f) / 80.0f);
    for (Zombie* aZombie : aCaught)
    {
        int aToRow = aRows[Sexy::Rand(static_cast<int>(aRows.size()))];
        int aToCol = 4 + Sexy::Rand(std::max(1, aDinoCol - 4));   // the 5th column at the closest (PvZ 1.5: was the 4th)
        Launch(theBoard, aZombie, aToCol, aToRow, 45, 110.0f, 40);   // snared for a moment, then flung
    }
    theBoard->mApp->PlaySample(SOUND_SWING);
    theDino.mAction = 80;
    theDino.mCooldown = 220;
    if (++theDino.mDone >= Limit(3, 2))
        Leave(theDino);
}

static bool PteroCanCarry(Zombie* theZombie)
{
    return theZombie->mZombieType != ZombieType::ZOMBIE_IMP && theZombie->mZombieType != ZombieType::ZOMBIE_GARGANTUAR &&
        theZombie->mZombieType != ZombieType::ZOMBIE_REDEYE_GARGANTUAR;
}

static void UpdatePtero(Board* theBoard, Dino& theDino)
{
    // carrying: it flies along with the zombie
    if (theDino.mCarrying != ZombieID::ZOMBIEID_NULL)
    {
        Zombie* aZombie = theBoard->ZombieTryToGet(theDino.mCarrying);
        if (aZombie && !aZombie->mDead && InFlight(theBoard, aZombie))
        {
            theDino.mX = aZombie->mPosX + 10.0f;
            theDino.mAction = 10;
            return;
        }
        theDino.mCarrying = ZombieID::ZOMBIEID_NULL;
        theDino.mCooldown = 200;
        if (theDino.mDone >= Limit(3, 2))
            Leave(theDino);
        return;
    }
    // fly back home
    if (std::fabs(theDino.mX - theDino.mHomeX) > 2.0f)
    {
        theDino.mX += (theDino.mHomeX > theDino.mX ? 1.0f : -1.0f) * 4.0f;
        return;
    }
    if (theDino.mCooldown > 0)
        return;
    Zombie* aBest = nullptr;
    for (Zombie* aZombie : theBoard->mZombies)
    {
        if (aZombie->mRow != theDino.mRow || !CanGrab(theBoard, aZombie) || !PteroCanCarry(aZombie) || aZombie->IsWalkingBackwards())
            continue;
        if (ZombieCol(aZombie) < 1)
            continue;
        if (aBest == nullptr || aZombie->mPosX > aBest->mPosX)
            aBest = aZombie;
    }
    if (aBest == nullptr)
        return;
    Launch(theBoard, aBest, 2, theDino.mRow, 110, 140.0f);
    gFlights.back().mTurnAround = true;   // dropped on the 3rd tile (PvZ 1.5: was the 1st), facing the wrong way
    theDino.mCarrying = theBoard->ZombieGetID(aBest);
    theBoard->mApp->PlaySample(SOUND_BOING);
    theDino.mDone++;
}

static void UpdateTRex(Board* theBoard, Dino& theDino)
{
    if (theDino.mAge < 150)
        return;   // settles in first
    bool aTarget = false;
    for (Zombie* aZombie : theBoard->mZombies)
    {
        if (aZombie->mDead || aZombie->IsDeadOrDying() || aZombie->mMindControlled)
            continue;
        if ((aZombie->mRow == theDino.mRow && aZombie->mPosX < 760.0f) || aZombie->mSandboxFlip)
        {
            aTarget = true;
            break;
        }
    }
    if (!aTarget && theDino.mAge < 1500)
        return;   // waits a while for someone to roar at

    theBoard->mApp->PlaySample(SOUND_LOWGROAN);
    theBoard->mApp->PlaySample(SOUND_HUGE_WAVE);
    theBoard->ShakeBoard(4, -4);
    theDino.mAction = 90;
    for (Zombie* aZombie : theBoard->mZombies)
    {
        if (aZombie->mDead || aZombie->IsDeadOrDying() || aZombie->mMindControlled)
            continue;
        if (aZombie->mSandboxFlip)
            aZombie->mSandboxFlip = false;   // backward zombies turn around
        if (aZombie->mRow == theDino.mRow && aZombie->mPosX < 800.0f && !aZombie->mIsEating)
        {
            ZombieID aID = theBoard->ZombieGetID(aZombie);
            if (std::find(gRoared.begin(), gRoared.end(), aID) == gRoared.end())
                gRoared.push_back(aID);
        }
    }
    theDino.mDone = 1;
    Leave(theDino);
}

static void UpdateAnky(Board* theBoard, Dino& theDino)
{
    if (theDino.mCooldown > 0)
        return;

    // zombies that walk up to it get whacked forward
    for (Zombie* aZombie : theBoard->mZombies)
    {
        if (aZombie->mRow != theDino.mRow || !CanGrab(theBoard, aZombie) || aZombie->IsWalkingBackwards())
            continue;
        float aGap = aZombie->mPosX + 40.0f - (theDino.mX + 40.0f);
        if (aGap < -60.0f || aGap > 70.0f)
            continue;
        int aCol = ZombieCol(aZombie);
        int aPlantCol = FirstPlantLeftOf(theBoard, theDino.mRow, aCol);
        if (aPlantCol >= 0)
        {
            Launch(theBoard, aZombie, aPlantCol, theDino.mRow, 30, 30.0f);   // lands where the plant was...
            gFlights.back().mPushCol = aPlantCol;                            // ...shoving it back a tile
        }
        else
            Launch(theBoard, aZombie, 3, theDino.mRow, 35, 30.0f);           // nothing in the way: the 4th column (PvZ 1.5: was the 2nd)
        theBoard->mApp->PlaySample(SOUND_SWING);
        theDino.mAction = 30;
        theDino.mCooldown = 90;
        if (++theDino.mDone >= Limit(6, 4))
            Leave(theDino);
        return;
    }

    // plants on the 9th column get shoved toward the house, zombies or not
    for (int aCol = 8; aCol >= 8; aCol--)   // PvZ 1.5: only the 9th column now
    {
        if (TileHasPlant(theBoard, aCol, theDino.mRow))
        {
            PushTile(theBoard, aCol, theDino.mRow);
            theBoard->mApp->PlaySample(SOUND_SWING);
            theDino.mAction = 30;
            theDino.mCooldown = 150;
            return;
        }
    }
}

static void UpdateFlights(Board* theBoard)
{
    for (size_t i = 0; i < gFlights.size();)
    {
        Flight& aFlight = gFlights[i];
        Zombie* aZombie = theBoard->ZombieTryToGet(aFlight.mZombie);
        if (aZombie == nullptr || aZombie->mDead || aZombie->IsDeadOrDying())
        {
            gFlights.erase(gFlights.begin() + i);
            continue;
        }
        if (aZombie->mIsEating)
            aZombie->StopEating();
        if (aFlight.mHold > 0)
        {
            aFlight.mHold--;
            aZombie->mPosX = aFlight.mFromX;
            aZombie->mPosY = aFlight.mFromY;
            aZombie->mAltitude = 20.0f;   // dangling from the tail
            i++;
            continue;
        }
        aFlight.mAge++;
        float t = std::min(1.0f, static_cast<float>(aFlight.mAge) / aFlight.mTime);
        aZombie->mPosX = aFlight.mFromX + (aFlight.mToX - aFlight.mFromX) * t;
        aZombie->mPosY = aFlight.mFromY + (aFlight.mToY - aFlight.mFromY) * t;
        aZombie->mAltitude = aFlight.mHeight * 4.0f * t * (1.0f - t);
        if (t >= 1.0f && !aFlight.mBounced)
        {
            // PvZ 1.5 (Danny): an Umbrella Leaf covering the landing tile bounces a thrown or shoved zombie
            // straight back where it came from (it doesn't turn around or shove any plant)
            if (Plant* aUmbrella = theBoard->FindUmbrellaPlant(std::clamp(aFlight.mToCol, 0, 8), aFlight.mToRow))
            {
                theBoard->mApp->PlaySample(SOUND_BOING);
                theBoard->mApp->PlayFoley(FoleyType::FOLEY_UMBRELLA);
                aUmbrella->DoSpecial();
                std::swap(aFlight.mFromX, aFlight.mToX);
                std::swap(aFlight.mFromY, aFlight.mToY);
                aFlight.mToRow = aZombie->mRow;   // (its row only changes when it lands)
                aFlight.mAge = 0;
                aFlight.mBounced = true;
                aFlight.mTurnAround = false;
                aFlight.mPushCol = -1;
                i++;
                continue;
            }
        }
        if (t >= 1.0f)
        {
            aZombie->mAltitude = 0.0f;
            if (aZombie->mRow != aFlight.mToRow)
                aZombie->SetRow(aFlight.mToRow);
            aZombie->mPosY = aZombie->GetPosYBasedOnRow(aFlight.mToRow);
            if (aFlight.mTurnAround)
                aZombie->mSandboxFlip = !aZombie->IsWalkingBackwardsBase();   // walks the wrong way now
            if (aFlight.mPushCol >= 0)
                PushTile(theBoard, aFlight.mPushCol, aFlight.mToRow);
            theBoard->mApp->AddPvzpParticle(aZombie->mPosX + 60, aZombie->mPosY + 110, static_cast<int>(RenderLayer::RENDER_LAYER_TOP), ParticleEffect::PARTICLE_PLANTING);
            theBoard->mApp->PlayFoley(FoleyType::FOLEY_SPLAT);
            gFlights.erase(gFlights.begin() + i);
            continue;
        }
        i++;
    }
}

static void UpdateRoared(Board* theBoard)
{
    for (size_t i = 0; i < gRoared.size();)
    {
        Zombie* aZombie = theBoard->ZombieTryToGet(gRoared[i]);
        if (aZombie == nullptr || aZombie->mDead || aZombie->IsDeadOrDying() || aZombie->mIsEating || aZombie->mMindControlled)
        {
            gRoared.erase(gRoared.begin() + i);   // a plant stopped it: the roar wears off
            continue;
        }
        bool aSlowed = aZombie->mChilledCounter > 0 || aZombie->mIceTrapCounter > 0 || aZombie->mButteredCounter > 0;
        if (!aSlowed && !InFlight(theBoard, aZombie) && aZombie->mZombieHeight == ZombieHeight::HEIGHT_ZOMBIE_NORMAL)
            aZombie->mPosX += aZombie->IsWalkingBackwards() ? 0.18f : -0.18f;   // about 1.5 times as fast (PvZ 1.5: was twice)
        i++;
    }
}

// Sandbox: a dinosaur placed by hand, standing on the tile clicked
void DinoMarsh_SandboxSpawn(Board* theBoard, int theKind, int theRow, int theX)
{
    if (theKind < 0 || theKind >= NUM_DINO_TYPES)
        return;
    if (gDinoBoard != theBoard)
    {
        DinoMarsh_Reset();
        gDinoBoard = theBoard;
    }
    Dino aDino;
    aDino.mType = static_cast<DinoType>(theKind);
    aDino.mRow = theRow;
    int aCol = std::clamp((theX - 40) / 80, 0, 8);
    aDino.mX = aDino.mHomeX = TileX(aCol);
    aDino.mDir = -1.0f;
    aDino.mCooldown = 60;
    gDinos.push_back(aDino);
    theBoard->mApp->PlaySample(SOUND_GARGANTUAR_THUMP);
}

void DinoMarsh_Update(Board* theBoard)
{
    bool aSandbox = Cheats_IsSandbox();
    if (!DinoMarsh_Active() && !aSandbox)
        return;
    if (aSandbox && gDinoBoard != theBoard)
    {
        DinoMarsh_Reset();
        gDinoBoard = theBoard;
    }
    if (gDinoBoard != theBoard)
    {
        DinoMarsh_Reset();
        gDinoBoard = theBoard;
        theBoard->DisplayAdvice("Welcome to the Dino Marsh! Every few waves, dinosaurs show up to help the zombies.",
            MessageStyle::MESSAGE_STYLE_HINT_LONG, AdviceType::ADVICE_NONE);
    }

    // a new herd with wave 3, 7, 11... once the last one has gone
    int aWave = theBoard->mCurrentWave;
    if (!aSandbox && gDinos.empty() && aWave != gLastHerdWave && aWave >= FirstWave() && (aWave - FirstWave()) % WaveGap() == 0)
    {
        gLastHerdWave = aWave;
        SpawnHerd(theBoard);
    }

    for (size_t i = 0; i < gDinos.size();)
    {
        Dino& aDino = gDinos[i];
        aDino.mAge++;
        if (aDino.mCooldown > 0) aDino.mCooldown--;
        if (aDino.mAction > 0) aDino.mAction--;
        if (aDino.mLeaving > 0)
        {
            aDino.mLeaving++;
            aDino.mX += aDino.mType == DINO_PTERO ? 5.0f : 3.0f;   // off to the right
            if (aDino.mLeaving >= DINO_LEAVE_TICKS)
            {
                gDinos.erase(gDinos.begin() + i);
                continue;
            }
            i++;
            continue;
        }
        if (aDino.mHypno)
        {
            // PvZ 1.5: a hypnotized dinosaur stays on your lawn, stampeding back and forth along its lane
            // and trampling every zombie it runs into, until the perfume wears off
            aDino.mX += 2.5f * aDino.mDir;
            if (aDino.mX > 720.0f) aDino.mDir = -1.0f;
            if (aDino.mX < 60.0f) aDino.mDir = 1.0f;
            aDino.mAction = 10;
            for (Zombie* aZombie : theBoard->mZombies)
            {
                if (aZombie->mDead || aZombie->IsDeadOrDying() || aZombie->mMindControlled || aZombie->mRow != aDino.mRow)
                    continue;
                if (aZombie->mZombieType == ZombieType::ZOMBIE_BOSS || aZombie->IsFlying())
                    continue;
                if (std::fabs(aZombie->mPosX + 40.0f - (aDino.mX + 40.0f)) < 50.0f)
                    aZombie->TakeDamage(60, 0U);
            }
            if (--aDino.mHypnoTime <= 0)
            {
                aDino.mHypno = false;   // the perfume wore off: it heads home
                aDino.mLeaving = 1;
            }
            i++;
            continue;
        }
        if (aDino.mAge > DINO_ARRIVE_TICKS)
        {
            switch (aDino.mType)
            {
            case DINO_RAPTOR: UpdateRaptor(theBoard, aDino); break;
            case DINO_STEGO:  UpdateStego(theBoard, aDino);  break;
            case DINO_PTERO:  UpdatePtero(theBoard, aDino);  break;
            case DINO_TREX:   UpdateTRex(theBoard, aDino);   break;
            case DINO_ANKY:   UpdateAnky(theBoard, aDino);   break;
            default: break;
            }
        }
        if (aDino.mAge > MaxStay() && aDino.mCarrying == ZombieID::ZOMBIEID_NULL)
            Leave(aDino);
        i++;
    }
    UpdateFlights(theBoard);
    UpdateRoared(theBoard);
    UpdateFootprints();
    UpdateSandboxStomps(theBoard);
}

// ---- PvZ 1.5: Bully Zombies -------------------------------------------------------------
static const int BULLY_HP = 1100;

// mPurchases[71] bits for the Sandbox: Bully Zombie met, Brontosaurus stomp seen
static const uint32_t SEEN_BULLY = 1u << 10, SEEN_STOMP = 1u << 11;
static void MarkSeenBit(LawnApp* theApp, uint32_t theBit)
{
    if (theApp == nullptr || theApp->mPlayerInfo == nullptr || Cheats_IsSandbox())
        return;
    uint32_t& aSeen = theApp->mPlayerInfo->mPurchases[PURCHASE_AIR_ZOMBIES_SEEN];
    if ((aSeen & theBit) == 0)
    {
        aSeen |= theBit;
        theApp->mPlayerInfo->SaveDetails();
    }
}
bool DinoMarsh_BullySeen(LawnApp* theApp)
{
    return theApp && theApp->mPlayerInfo && (theApp->mPlayerInfo->mPurchases[PURCHASE_AIR_ZOMBIES_SEEN] & SEEN_BULLY) != 0;
}
bool DinoMarsh_StompSeen(LawnApp* theApp)
{
    return theApp && theApp->mPlayerInfo && (theApp->mPlayerInfo->mPurchases[PURCHASE_AIR_ZOMBIES_SEEN] & SEEN_STOMP) != 0;
}

void DinoMarsh_MakeBully(Zombie* theZombie)
{
    MarkSeenBit(theZombie->mApp, SEEN_BULLY);   // unlocks him in Sandbox
    theZombie->mJurassicBully = true;
    theZombie->mBodyHealth = BULLY_HP;
    theZombie->mBodyMaxHealth = BULLY_HP;
    theZombie->mScaleZombie *= 1.12f;   // a bit bigger than the others
}

void DinoMarsh_OnZombieInit(Zombie* theZombie)
{
    // In Dino Marsh (not the easy first Jurassic level) about a quarter of the plain zombies are Bullies
    if (!Cheats_IsDinoMarsh() || Cheats_JurassicLevel() == 1 || theZombie->mBoard == nullptr ||
        theZombie->mFromWave == Zombie::ZOMBIE_WAVE_UI || theZombie->mZombieType != ZombieType::ZOMBIE_NORMAL)
        return;
    if (Sexy::Rand(100) < 25)
        DinoMarsh_MakeBully(theZombie);
}

void DinoMarsh_CallHerd(Board* theBoard)
{
    if (gDinos.empty() && theBoard)
    {
        gDinoBoard = theBoard;
        SpawnHerd(theBoard);
    }
}

// ---- PvZ 1.5: the Brontosaurus's footprint (Jurassic Marsh 5) ------------------------------
void DinoMarsh_AddFootprint(Board* theBoard, int theCol, int theRow)
{
    (void)theBoard;
    Footprint aPrint;
    aPrint.mCol = theCol;
    aPrint.mRow = theRow;
    aPrint.mTimer = FOOTPRINT_TICKS;
    gFootprints.push_back(aPrint);
}

void DinoMarsh_StompSquash(Board* theBoard, int theCol, int theRow)
{
    MarkSeenBit(theBoard->mApp, SEEN_STOMP);   // unlocks it in Sandbox
    theBoard->mApp->PlayFoley(FoleyType::FOLEY_THUMP);
    theBoard->mApp->PlayFoley(FoleyType::FOLEY_EXPLOSION);
    theBoard->ShakeBoard(6, 6);
    for (Plant* aPlant : theBoard->mPlants)
    {
        if (!aPlant->mDead && std::abs(aPlant->mPlantCol - theCol) <= 1 && std::abs(aPlant->mRow - theRow) <= 1)
            aPlant->Die();
    }
    float aLeft = static_cast<float>(theBoard->GridToPixelX(std::max(theCol - 1, 0), theRow)) - (theCol == 0 ? 80.0f : 0.0f);
    float aRight = static_cast<float>(theBoard->GridToPixelX(std::min(theCol + 1, 8), theRow)) + (theCol >= 8 ? 160.0f : 80.0f);
    for (Zombie* aZombie : theBoard->mZombies)
    {
        if (aZombie->mDead || aZombie->IsDeadOrDying() || aZombie->mSkyDragon || aZombie->mZombieType == ZombieType::ZOMBIE_BOSS)
            continue;
        float aMid = aZombie->mPosX + 60.0f;
        if (std::abs(aZombie->mRow - theRow) <= 1 && aMid >= aLeft && aMid <= aRight)
        {
            if (Cheats_IsSandbox())
                aZombie->DieNoLoot();
            else
                aZombie->DieWithLoot();
        }
    }
    DinoMarsh_AddFootprint(theBoard, theCol, theRow);
}


void DinoMarsh_SandboxStomp(Board* theBoard, int theCol, int theRow)
{
    gDinoBoard = theBoard;
    SandboxStomp aStomp;
    aStomp.mCol = theCol;
    aStomp.mRow = theRow;
    aStomp.mTimer = SANDBOX_STOMP_TICKS;
    gSandboxStomps.push_back(aStomp);
    theBoard->mApp->PlaySample(SOUND_LOWGROAN);
}

static void UpdateSandboxStomps(Board* theBoard)
{
    for (size_t i = 0; i < gSandboxStomps.size();)
    {
        if (--gSandboxStomps[i].mTimer == 8)
            DinoMarsh_StompSquash(theBoard, gSandboxStomps[i].mCol, gSandboxStomps[i].mRow);
        if (gSandboxStomps[i].mTimer <= 0)
            gSandboxStomps.erase(gSandboxStomps.begin() + i);
        else
            i++;
    }
}

bool DinoMarsh_Footprint(int theCol, int theRow)
{
    for (const Footprint& aPrint : gFootprints)
    {
        if (std::abs(aPrint.mCol - theCol) <= 1 && std::abs(aPrint.mRow - theRow) <= 1)
            return true;
    }
    return false;
}

static void UpdateFootprints()
{
    for (size_t i = 0; i < gFootprints.size();)
    {
        if (--gFootprints[i].mTimer <= 0)
            gFootprints.erase(gFootprints.begin() + i);
        else
            i++;
    }
}

int DinoMarsh_HypnoLane(Board* theBoard, int theRow)
{
    int aCount = 0;
    for (Dino& aDino : gDinos)
    {
        if (aDino.mRow != theRow || aDino.mHypno)
            continue;
        aDino.mHypno = true;
        aDino.mHypnoTime = 3000;   // 30 seconds
        aDino.mDir = 1.0f;         // charges at the zombies first
        aDino.mLeaving = 0;
        aDino.mCarrying = ZombieID::ZOMBIEID_NULL;
        aCount++;
    }
    if (aCount > 0 && theBoard)
        theBoard->mApp->PlaySample(SOUND_LOWGROAN);
    return aCount;
}

// ---- Drawing (placeholder shapes until there's art) ---------------------------------------
static bool gDrawHypno = false;   // the next dinosaur drawn is hypnotized: purple

static void FillEllipse(Graphics* g, float theCX, float theCY, float theRX, float theRY, const Color& theColor);
// a giant sunken footprint over the 3x3 tiles around its center, fading out at the end
static void DrawFootprints(Board* theBoard, Graphics* g)
{
    for (const Footprint& aPrint : gFootprints)
    {
        int aAlpha = std::min(255, aPrint.mTimer * 4);
        float cx = static_cast<float>(theBoard->GridToPixelX(aPrint.mCol, aPrint.mRow)) + 40.0f;
        float cy = static_cast<float>(theBoard->GridToPixelY(aPrint.mCol, aPrint.mRow)) + 55.0f;
        Color aDeep(60, 40, 20, aAlpha * 3 / 4);
        Color aRim(110, 80, 45, aAlpha * 2 / 3);
        FillEllipse(g, cx + 10.0f, cy + 10.0f, 112.0f, 135.0f, aRim);
        FillEllipse(g, cx + 10.0f, cy + 20.0f, 100.0f, 118.0f, aDeep);    // the sole
        for (int t = 0; t < 4; t++)                                       // four big toes along the front
            FillEllipse(g, cx - 75.0f + t * 50.0f, cy - 105.0f + (t == 0 || t == 3 ? 18.0f : 0.0f), 22.0f, 26.0f, aDeep);
    }
}
static void FillEllipse(Graphics* g, float theCX, float theCY, float theRX, float theRY, const Color& theColor)
{
    g->SetColor(theColor);
    int aTop = static_cast<int>(theCY - theRY), aBottom = static_cast<int>(theCY + theRY);
    for (int y = aTop; y <= aBottom; y++)
    {
        float dy = (y + 0.5f - theCY) / theRY;
        if (dy * dy > 1.0f)
            continue;
        float aHalf = theRX * sqrtf(1.0f - dy * dy);
        g->FillRect(static_cast<int>(theCX - aHalf), y, std::max(1, static_cast<int>(aHalf * 2.0f)), 1);
    }
}

static const char* DinoName(DinoType theType)
{
    switch (theType)
    {
    case DINO_RAPTOR: return "Raptor";
    case DINO_STEGO:  return "Stegosaurus";
    case DINO_PTERO:  return "Pterodactyl";
    case DINO_TREX:   return "T-Rex";
    case DINO_ANKY:   return "Ankylosaurus";
    default:          return "";
    }
}

static Color DinoColor(DinoType theType, int theAlpha)
{
    if (gDrawHypno)
        return Color(215, 110, 235, theAlpha);   // hypnotized, like a hypnotized zombie
    switch (theType)
    {
    case DINO_RAPTOR: return Color(70, 160, 110, theAlpha);
    case DINO_STEGO:  return Color(220, 130, 50, theAlpha);
    case DINO_PTERO:  return Color(150, 90, 190, theAlpha);
    case DINO_TREX:   return Color(190, 50, 40, theAlpha);
    case DINO_ANKY:   return Color(140, 105, 60, theAlpha);
    default:          return Color(128, 128, 128, theAlpha);
    }
}

// theX, theY: top-left of the 80 x 100 tile it stands on. Faces left, toward the house.
static void DrawDinoShape(Graphics* g, DinoType theType, float theX, float theY, int theAlpha, int theAction, int theCounter, bool theLabel)
{
    Color aBody = DinoColor(theType, theAlpha);
    Color aDark(aBody.mRed * 6 / 10, aBody.mGreen * 6 / 10, aBody.mBlue * 6 / 10, theAlpha);
    Color aEye(255, 240, 120, theAlpha);
    float aBob = sinf(theCounter * 0.08f) * 1.5f;
    float cx = theX + 40.0f, gy = theY + 92.0f;   // middle of the tile, ground line

    if (theType != DINO_PTERO)
        FillEllipse(g, cx, gy, 40.0f, 8.0f, Color(0, 0, 0, theAlpha * 70 / 255));   // shadow

    switch (theType)
    {
    case DINO_RAPTOR:
    {
        float aKick = theAction > 0 ? -10.0f : 0.0f;
        FillEllipse(g, cx + 18.0f, gy - 40.0f + aBob, 26.0f, 6.0f, aDark);          // tail
        FillEllipse(g, cx, gy - 38.0f + aBob, 22.0f, 14.0f, aBody);                 // body
        g->SetColor(aDark);
        g->FillRect(static_cast<int>(cx - 8 + aKick), static_cast<int>(gy - 28), 6, 28);   // legs
        g->FillRect(static_cast<int>(cx + 6), static_cast<int>(gy - 28), 6, 28);
        FillEllipse(g, cx - 22.0f, gy - 58.0f + aBob, 13.0f, 9.0f, aBody);          // head
        FillEllipse(g, cx - 26.0f, gy - 60.0f + aBob, 2.5f, 2.5f, aEye);
        break;
    }
    case DINO_STEGO:
    {
        float aSwish = theAction > 0 ? sinf(theAction * 0.5f) * 12.0f : 0.0f;
        for (int i = 0; i < 4; i++)                                                 // back plates
            FillEllipse(g, cx - 18.0f + i * 13.0f, gy - 62.0f + aBob, 6.0f, 10.0f, Color(240, 200, 60, theAlpha));
        FillEllipse(g, cx + 36.0f, gy - 34.0f + aSwish, 18.0f, 6.0f, aDark);       // tail (it snares with this)
        FillEllipse(g, cx, gy - 38.0f + aBob, 34.0f, 20.0f, aBody);
        g->SetColor(aDark);
        for (int i = 0; i < 4; i++)
            g->FillRect(static_cast<int>(cx - 24 + i * 15), static_cast<int>(gy - 22), 8, 22);
        FillEllipse(g, cx - 36.0f, gy - 32.0f + aBob, 10.0f, 7.0f, aBody);
        FillEllipse(g, cx - 40.0f, gy - 34.0f + aBob, 2.0f, 2.0f, aEye);
        break;
    }
    case DINO_PTERO:
    {
        float aFlap = sinf(theCounter * 0.25f) * 14.0f;
        float y = theY + 10.0f + aBob * 3.0f;
        FillEllipse(g, cx - 26.0f, y + aFlap * 0.5f, 26.0f, 7.0f, aDark);           // wings
        FillEllipse(g, cx + 26.0f, y + aFlap * 0.5f, 26.0f, 7.0f, aDark);
        FillEllipse(g, cx, y + 4.0f, 14.0f, 10.0f, aBody);
        FillEllipse(g, cx - 18.0f, y - 4.0f, 10.0f, 6.0f, aBody);                    // head and crest
        FillEllipse(g, cx - 8.0f, y - 9.0f, 8.0f, 3.0f, aDark);
        FillEllipse(g, cx - 21.0f, y - 6.0f, 2.0f, 2.0f, aEye);
        break;
    }
    case DINO_TREX:
    {
        float aRoar = theAction > 0 ? 6.0f : 0.0f;
        FillEllipse(g, cx + 30.0f, gy - 40.0f, 28.0f, 9.0f, aDark);                 // tail
        FillEllipse(g, cx, gy - 52.0f + aBob, 26.0f, 26.0f, aBody);                 // body
        g->SetColor(aDark);
        g->FillRect(static_cast<int>(cx - 14), static_cast<int>(gy - 30), 10, 30);
        g->FillRect(static_cast<int>(cx + 6), static_cast<int>(gy - 30), 10, 30);
        FillEllipse(g, cx - 26.0f, gy - 86.0f + aBob - aRoar, 22.0f, 14.0f, aBody);  // big head
        if (aRoar > 0)
            FillEllipse(g, cx - 38.0f, gy - 76.0f + aBob, 12.0f, 7.0f, Color(90, 10, 10, theAlpha));   // open mouth
        FillEllipse(g, cx - 30.0f, gy - 92.0f + aBob - aRoar, 3.0f, 3.0f, aEye);
        break;
    }
    case DINO_ANKY:
    {
        float aSwing = theAction > 0 ? sinf(theAction * 0.4f) * 14.0f : 0.0f;
        FillEllipse(g, cx + 34.0f, gy - 26.0f, 18.0f, 5.0f, aDark);                 // tail
        FillEllipse(g, cx + 52.0f, gy - 26.0f + aSwing, 9.0f, 9.0f, Color(90, 70, 40, theAlpha));   // club
        FillEllipse(g, cx, gy - 30.0f + aBob, 36.0f, 18.0f, aBody);                 // armored body
        g->SetColor(aDark);
        for (int i = 0; i < 5; i++)
            g->FillRect(static_cast<int>(cx - 26 + i * 12), static_cast<int>(gy - 44 + aBob), 4, 4);   // spikes
        for (int i = 0; i < 4; i++)
            g->FillRect(static_cast<int>(cx - 24 + i * 15), static_cast<int>(gy - 16), 8, 16);
        FillEllipse(g, cx - 38.0f, gy - 26.0f + aBob, 9.0f, 7.0f, aBody);
        FillEllipse(g, cx - 42.0f, gy - 28.0f + aBob, 2.0f, 2.0f, aEye);
        break;
    }
    default:
        break;
    }

    if (theLabel)
        PvzpDrawString(g, DinoName(theType), static_cast<int>(cx), static_cast<int>(theY + (theType == DINO_PTERO ? -4 : 0)),
            FONT_BRIANNETOD12, Color(255, 255, 230, theAlpha), DS_ALIGN_CENTER);
}

static int DinoAlpha(const Dino& theDino)
{
    int aAlpha = 255;
    if (theDino.mAge < DINO_ARRIVE_TICKS)
        aAlpha = theDino.mAge * 255 / DINO_ARRIVE_TICKS;
    if (theDino.mLeaving > 0)
        aAlpha = std::max(0, 255 - theDino.mLeaving * 255 / DINO_LEAVE_TICKS);
    return aAlpha;
}

bool DinoMarsh_DrawBackdrop(Board* theBoard, Graphics* g)
{
    if (!Cheats_IsMarshMap())
        return false;
    g->SetColor(Color(40, 70, 40));
    g->FillRect(-BOARD_OFFSET, 0, 1400 + BOARD_OFFSET, 600);
    if (Image* aImage = DinoImage(theBoard->mApp))
        g->DrawImage(aImage, DINO_IMAGE_X, DINO_IMAGE_Y);
    else
    {
        g->SetColor(Color(200, 140, 60));
        g->FillRect(40, 80, 720, 500);
    }

    DrawFootprints(theBoard, g);   // PvZ 1.5: under the plants and zombies
    if (gDinoBoard == theBoard)
    {
        for (const Dino& aDino : gDinos)
        {
            if (aDino.mType != DINO_PTERO)
            {
                gDrawHypno = aDino.mHypno;
                DrawDinoShape(g, aDino.mType, aDino.mX, TileY(aDino.mRow), aDino.mHypno ? 255 : DinoAlpha(aDino), aDino.mAction, aDino.mAge, true);
                gDrawHypno = false;
            }
        }
    }
    return true;
}

void DinoMarsh_DrawGround(Board* theBoard, Graphics* g)
{
    if (Cheats_IsMarshMap() || !Cheats_IsSandbox())
        return;   // (the marsh draws its own with the picture)
    DrawFootprints(theBoard, g);   // PvZ 1.5
    if (gDinoBoard != theBoard)
        return;
    for (const Dino& aDino : gDinos)
    {
        if (aDino.mType != DINO_PTERO)
            DrawDinoShape(g, aDino.mType, aDino.mX, TileY(aDino.mRow), DinoAlpha(aDino), aDino.mAction, aDino.mAge, true);
    }
}

const char* DinoMarsh_KindName(int theKind)
{
    return DinoName(static_cast<DinoType>(theKind));
}

const char* DinoMarsh_KindLabel(int theKind)
{
    switch (theKind)
    {
    case DINO_RAPTOR: return "RAPTOR";
    case DINO_STEGO:  return "STEGO";
    case DINO_PTERO:  return "PTERO";
    case DINO_TREX:   return "T-REX";
    case DINO_ANKY:   return "ANKY";
    default:          return "";
    }
}

// A small picture of one kind in a theSize box whose top-left is (x, y)
void DinoMarsh_DrawKindIcon(Graphics* g, int theKind, float x, float y, float theSize)
{
    float s = theSize / 46.0f;
    DinoType aType = static_cast<DinoType>(theKind);
    Color aBody = DinoColor(aType, 255);
    Color aDark(aBody.mRed * 6 / 10, aBody.mGreen * 6 / 10, aBody.mBlue * 6 / 10);
    Color aEye(255, 240, 120);
    float cx = x + 25 * s, cy = y + 22 * s;
    switch (aType)
    {
    case DINO_PTERO:
        FillEllipse(g, cx - 9 * s, cy - 2 * s, 11 * s, 4 * s, aDark);
        FillEllipse(g, cx + 9 * s, cy - 2 * s, 11 * s, 4 * s, aDark);
        FillEllipse(g, cx, cy, 6 * s, 5 * s, aBody);
        FillEllipse(g, cx - 9 * s, cy - 6 * s, 5 * s, 3 * s, aBody);
        break;
    case DINO_STEGO:
        for (int i = 0; i < 3; i++)
            FillEllipse(g, cx - 6 * s + i * 6 * s, cy - 9 * s, 3 * s, 5 * s, Color(240, 200, 60));
        FillEllipse(g, cx + 14 * s, cy + 2 * s, 7 * s, 3 * s, aDark);
        FillEllipse(g, cx, cy, 14 * s, 8 * s, aBody);
        FillEllipse(g, cx - 15 * s, cy + 2 * s, 5 * s, 4 * s, aBody);
        break;
    case DINO_ANKY:
        FillEllipse(g, cx + 15 * s, cy + 3 * s, 7 * s, 2 * s, aDark);
        FillEllipse(g, cx + 22 * s, cy + 3 * s, 4 * s, 4 * s, Color(90, 70, 40));
        FillEllipse(g, cx, cy + 2 * s, 15 * s, 8 * s, aBody);
        FillEllipse(g, cx - 16 * s, cy + 3 * s, 5 * s, 4 * s, aBody);
        break;
    case DINO_TREX:
        FillEllipse(g, cx + 13 * s, cy + 4 * s, 10 * s, 4 * s, aDark);
        FillEllipse(g, cx + 2 * s, cy + 4 * s, 10 * s, 10 * s, aBody);
        FillEllipse(g, cx - 9 * s, cy - 8 * s, 10 * s, 6 * s, aBody);
        FillEllipse(g, cx - 14 * s, cy - 4 * s, 5 * s, 3 * s, Color(90, 10, 10));
        break;
    default:   // Raptor
        FillEllipse(g, cx + 10 * s, cy, 11 * s, 3 * s, aDark);
        FillEllipse(g, cx, cy + 1 * s, 10 * s, 6 * s, aBody);
        g->SetColor(aDark);
        g->FillRect(static_cast<int>(cx - 4 * s), static_cast<int>(cy + 5 * s), static_cast<int>(3 * s) + 1, static_cast<int>(9 * s));
        g->FillRect(static_cast<int>(cx + 2 * s), static_cast<int>(cy + 5 * s), static_cast<int>(3 * s) + 1, static_cast<int>(9 * s));
        FillEllipse(g, cx - 11 * s, cy - 7 * s, 6 * s, 4 * s, aBody);
        break;
    }
    FillEllipse(g, cx - 12 * s, cy - (aType == DINO_TREX ? 10 : aType == DINO_PTERO ? 7 : aType == DINO_RAPTOR ? 8 : -2) * s, 1.5f * s, 1.5f * s, aEye);
}

static void DrawFoot(Graphics* g, float cx, float theSoleY)
{
    Color aSkin(120, 140, 105), aShade(85, 100, 75), aNail(230, 220, 190);
    int aLegH = static_cast<int>(theSoleY - 30.0f + 60.0f);
    if (aLegH > 0)
    {
        g->SetColor(aShade);
        g->FillRect(static_cast<int>(cx - 60), -60, 150, aLegH);
        g->SetColor(aSkin);
        g->FillRect(static_cast<int>(cx - 50), -60, 130, aLegH);
    }
    FillEllipse(g, cx + 10.0f, theSoleY - 30.0f, 110.0f, 50.0f, aSkin);
    for (int t = 0; t < 4; t++)
        FillEllipse(g, cx - 75.0f + t * 50.0f, theSoleY - 5.0f, 16.0f, 10.0f, aNail);
}

void DinoMarsh_DrawStompIcon(Graphics* g, float x, float y, float theSize)
{
    float s = theSize / 46.0f;
    FillEllipse(g, x + 23 * s, y + 24 * s, 17 * s, 13 * s, Color(120, 140, 105));
    for (int t = 0; t < 4; t++)
        FillEllipse(g, x + (9 + t * 9.5f) * s, y + 34 * s, 3.5f * s, 3 * s, Color(230, 220, 190));
    g->SetColor(Color(85, 100, 75));
    g->FillRect(static_cast<int>(x + 14 * s), static_cast<int>(y), static_cast<int>(18 * s), static_cast<int>(14 * s));
}

void DinoMarsh_DrawBullyIcon(Graphics* g, LawnApp* theApp, float x, float y, float theSize)
{
    float s = theSize / 46.0f;
    Graphics aG(*g);
    aG.ClipRect(static_cast<int>(x), static_cast<int>(y), static_cast<int>(theSize), static_cast<int>(theSize));
    aG.mScaleX = 0.36f * s;
    aG.mScaleY = 0.36f * s;
    aG.SetColorizeImages(true);
    aG.SetColor(Color(225, 170, 120));
    theApp->mReanimatorCache->DrawCachedZombie(&aG, x - 4 * s, y + 2 * s, ZombieType::ZOMBIE_NORMAL);
}

void DinoMarsh_DrawOverlay(Board* theBoard, Graphics* g)
{
    for (const SandboxStomp& aStomp : gSandboxStomps)
    {
        float cx = static_cast<float>(theBoard->GridToPixelX(std::clamp(aStomp.mCol, 0, 8), aStomp.mRow)) + 40.0f;
        float cy = static_cast<float>(theBoard->GridToPixelY(std::clamp(aStomp.mCol, 0, 8), aStomp.mRow)) + 55.0f;
        float aFall = std::min(1.0f, static_cast<float>(SANDBOX_STOMP_TICKS - aStomp.mTimer) / (SANDBOX_STOMP_TICKS - 8));
        FillEllipse(g, cx + 10.0f, cy + 15.0f, 40.0f + 75.0f * aFall, 50.0f + 90.0f * aFall, Color(0, 0, 0, 110));
        DrawFoot(g, cx, -200.0f + (cy + 20.0f + 200.0f) * aFall * aFall);
    }
    if ((!DinoMarsh_Active() && !Cheats_IsSandbox()) || gDinoBoard != theBoard)
        return;
    for (const Dino& aDino : gDinos)
    {
        if (aDino.mType != DINO_PTERO)
            continue;
        float aY = TileY(aDino.mRow) - 10.0f;
        if (aDino.mCarrying != ZombieID::ZOMBIEID_NULL)
        {
            if (Zombie* aZombie = theBoard->ZombieTryToGet(aDino.mCarrying))
                aY = aZombie->mPosY - aZombie->mAltitude - 20.0f;
        }
        gDrawHypno = aDino.mHypno;
        DrawDinoShape(g, aDino.mType, aDino.mX, aY, aDino.mHypno ? 255 : DinoAlpha(aDino), aDino.mAction, aDino.mAge, true);
        gDrawHypno = false;
    }
}

void DinoMarsh_DrawIcon(Graphics* g, int x, int y)
{
    // the marsh's stone tiles and a little T-Rex head roaring
    g->SetColor(Color(200, 140, 60));
    g->FillRect(x + 2, y + 2, 52, 54);
    g->SetColor(Color(170, 110, 45));
    for (int i = 1; i < 3; i++)
    {
        g->FillRect(x + 2 + i * 18, y + 2, 1, 54);
        g->FillRect(x + 2, y + 2 + i * 18, 52, 1);
    }
    Color aBody(190, 50, 40), aDark(115, 30, 24);
    FillEllipse(g, x + 36.0f, y + 40.0f, 14.0f, 14.0f, aBody);      // body
    g->SetColor(aDark);
    g->FillRect(x + 30, y + 48, 5, 8);                               // legs
    g->FillRect(x + 39, y + 48, 5, 8);
    FillEllipse(g, x + 20.0f, y + 22.0f, 14.0f, 9.0f, aBody);       // head
    FillEllipse(g, x + 12.0f, y + 28.0f, 8.0f, 4.0f, Color(90, 10, 10));   // open mouth
    FillEllipse(g, x + 18.0f, y + 18.0f, 2.0f, 2.0f, Color(255, 240, 120));
}