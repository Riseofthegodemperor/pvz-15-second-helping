#include <ctime>
#include <vector>
#include "Coin.h"
#include "Board.h"
#include "Plant.h"
#include "Zombie.h"
#include "GridItem.h"
#include "PlantFood.h"
#include "Families.h"
#include "MegaDoom.h"   // PvZ 1.5
#include "MegaGatling.h"
#include "Challenge.h"
#include "ZenGarden.h"
#include "Projectile.h"
#include "CursorObject.h"
#include "../LawnApp.h"
#include "../Resources.h"
#include "../GameConstants.h"
#include "System/PlayerInfo.h"
#include "../PvzpLib/PvzpFoley.h"
#include "../PvzpLib/PvzpCommon.h"
#include "../PvzpLib/PvzpDebug.h"
#include "../PvzpLib/Reanimator.h"
#include "../PvzpLib/PvzpParticle.h"
#include "graphics/Graphics.h"
#include "graphics/GLImage.h"
#include <algorithm>
#include <format>

using namespace Sexy;

// =====================================================================================
//  Tuning
// =====================================================================================

static const int PF_PICKUP_LIFETIME     = 1500;   // 15 seconds on the lawn
static const int PF_PICKUP_BLINK_START  = 1100;
static const int PF_PICKUP_COLLECT_TIME = 45;
static const int PF_PICKUP_RADIUS       = 32;
static const int PF_SLOT_SIZE           = 24;
static const int PF_GLOW_INSTANT        = 100;    // glow time for one-shot effects
static const int PF_MAX_VOLLEY_TARGETS  = 12;
static const int PF_GLOW_SPACING        = 1200;   // at least 12 seconds between glowing zombies
static const int PF_MAX_GLOW_QUEUE      = 4;
static const int PF_HINT_PURCHASE_INDEX = 47;     // mPurchases[47] remembers which tutorial hints were shown

// Test builds (-DPLANTFOOD_TEST_MODE): Plant Food is unlocked everywhere, every level starts with a full
// bank that refills itself, half of all wave zombies glow, and the Plant Food store items cost $10.
#ifdef PLANTFOOD_TEST_MODE
static const bool PF_TEST_MODE = true;
#else
static const bool PF_TEST_MODE = false;
#endif

// =====================================================================================
//  Images (optional PNGs shipped with the mod, with a fallback if they are missing)
// =====================================================================================

static Image*   gPlantFoodImage = nullptr;
static Image*   gPlantFoodFertilizerImage = nullptr;
static Image*   gPlantFoodArmorImage = nullptr;
static bool     gPlantFoodImagesLoaded = false;

static void LoadPlantFoodImages()
{
    if (gPlantFoodImagesLoaded)
        return;

    gPlantFoodImagesLoaded = true;
    gPlantFoodImage = gLawnApp->GetImage("images/plantfood");
    gPlantFoodFertilizerImage = gLawnApp->GetImage("images/plantfood_fertilizer");
    gPlantFoodArmorImage = gLawnApp->GetImage("images/plantfood_armor");
}

// Draws the Plant Food icon centered on (theX, theY). theSize is the icon width in pixels.
static void DrawPlantFoodIcon(Graphics* g, float theX, float theY, float theSize, int theAlpha = 255)
{
    LoadPlantFoodImages();

    bool aOldColorize = g->GetColorizeImages();
    Color aOldColor = g->GetColor();
    if (theAlpha < 255)
    {
        g->SetColorizeImages(true);
        g->SetColor(Color(255, 255, 255, theAlpha));
    }

    if (gPlantFoodImage)
    {
        float aScale = theSize / (float)gPlantFoodImage->GetWidth();
        PvzpDrawImageScaledF(g, gPlantFoodImage, theX - theSize / 2, theY - theSize / 2, aScale, aScale);
    }
    else
    {
        // Fallback: a green-tinted fertilizer "need" bubble icon from the base game.
        g->SetColorizeImages(true);
        g->SetColor(Color(90, 255, 70, theAlpha));
        float aScale = theSize / (float)IMAGE_ZEN_NEED_ICONS->GetCelWidth();
        PvzpDrawImageCelScaledF(g, IMAGE_ZEN_NEED_ICONS, theX - theSize / 2, theY - theSize / 2, 0, 0, aScale, aScale);
    }

    g->SetColorizeImages(aOldColorize);
    g->SetColor(aOldColor);
}

static void DrawFertilizerIcon(Graphics* g, float theX, float theY, float theSize)
{
    LoadPlantFoodImages();
    if (gPlantFoodFertilizerImage)
    {
        float aScale = theSize / (float)gPlantFoodFertilizerImage->GetWidth();
        PvzpDrawImageScaledF(g, gPlantFoodFertilizerImage, theX - theSize / 2, theY - theSize / 2, aScale, aScale);
    }
    else
    {
        bool aOldColorize = g->GetColorizeImages();
        g->SetColorizeImages(true);
        g->SetColor(Color(120, 255, 100));
        float aScale = theSize / (float)IMAGE_FERTILIZER->GetWidth();
        PvzpDrawImageScaledF(g, IMAGE_FERTILIZER, theX - theSize / 2, theY - theSize / 2, aScale, aScale);
        g->SetColorizeImages(aOldColorize);
    }
}

// =====================================================================================
//  Unlocks, slots, save data
// =====================================================================================

bool PlantFood_IsUnlocked(LawnApp* theApp)
{
    // Unlocked at the same time as the shovel (after Adventure 1-4).
    return PF_TEST_MODE || Cheats_IsSandbox() || theApp->HasFinishedAdventure() || theApp->mPlayerInfo->GetLevel() >= 5;
}

int PlantFood_GetMaxSlots(LawnApp* theApp)
{
    int aUpgrades = std::clamp((int)theApp->mPlayerInfo->mPurchases[STORE_ITEM_PLANT_FOOD_SLOT], 0, PLANTFOOD_MAX_SLOT_UPGRADES);
    return PLANTFOOD_BASE_SLOTS + aUpgrades;
}

int PlantFood_GetFertilizerCount(PlayerInfo* thePlayer)
{
    long aValue = thePlayer->mPurchases[STORE_ITEM_PLANT_FOOD_FERTILIZER];
    return aValue > PURCHASE_COUNT_OFFSET ? (int)(aValue - PURCHASE_COUNT_OFFSET) : 0;
}

bool PlantFood_IsActiveOnBoard(Board* theBoard)
{
    LawnApp* aApp = theBoard->mApp;
    if (aApp->mPlayerInfo == nullptr || !PlantFood_IsUnlocked(aApp))
        return false;
    if (!theBoard->mShowShovel && !PF_TEST_MODE)
        return false;

    GameMode aMode = aApp->mGameMode;
    if (aMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN || aMode == GameMode::GAMEMODE_TREE_OF_WISDOM ||
        aMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED || aMode == GameMode::GAMEMODE_CHALLENGE_BEGHOULED_TWIST ||
        aMode == GameMode::GAMEMODE_CHALLENGE_ZOMBIQUARIUM || aMode == GameMode::GAMEMODE_UPSELL || aMode == GameMode::GAMEMODE_INTRO)
        return false;
    if (aApp->IsWallnutBowlingLevel() || aApp->IsWhackAZombieLevel() || aApp->IsIZombieLevel())
        return false;

    return true;
}

static bool GetSoldSlot(SeedType theSeedType, int& theWord, int& theShift)
{
    int aIndex = (int)theSeedType;
    if (aIndex < 0 || aIndex > (int)SeedType::SEED_IMITATER)
        return false;

    theWord = PLANTFOOD_SOLD_PURCHASE_INDEX + aIndex / 8;
    theShift = (aIndex % 8) * 4;
    return true;
}

int PlantFood_GetSoldCount(PlayerInfo* thePlayer, SeedType theSeedType)
{
    int aWord, aShift;
    if (!GetSoldSlot(theSeedType, aWord, aShift))
        return 0;

    unsigned long aBits = (unsigned long)thePlayer->mPurchases[aWord];
    return (int)((aBits >> aShift) & 0xFUL);
}

static void SetSoldCount(PlayerInfo* thePlayer, SeedType theSeedType, int theCount)
{
    int aWord, aShift;
    if (!GetSoldSlot(theSeedType, aWord, aShift))
        return;

    unsigned long aBits = (unsigned long)thePlayer->mPurchases[aWord];
    aBits &= ~(0xFUL << aShift);
    aBits |= ((unsigned long)std::clamp(theCount, 0, 15) & 0xFUL) << aShift;
    thePlayer->mPurchases[aWord] = (long)aBits;
}

#define PLANTFOOD_BOOSTS_OFF_INDEX  49   // PlayerInfo::mPurchases slot: 1 = boosted plants switched off

bool PlantFood_BoostsEnabled(PlayerInfo* thePlayer)
{
    return thePlayer && thePlayer->mPurchases[PLANTFOOD_BOOSTS_OFF_INDEX] == 0;
}

void PlantFood_SetBoostsEnabled(PlayerInfo* thePlayer, bool theEnabled)
{
    if (thePlayer)
        thePlayer->mPurchases[PLANTFOOD_BOOSTS_OFF_INDEX] = theEnabled ? 0 : 1;
}

// Boosts only take effect when switched on, and never in challenges
static bool BoostsActiveNow(LawnApp* theApp)
{
    return PlantFood_BoostsEnabled(theApp->mPlayerInfo) && !Cheats_IsChallenge();
}

void PlantFood_SetSoldCount(PlayerInfo* thePlayer, SeedType theSeedType, int theCount)
{
    SetSoldCount(thePlayer, theSeedType, theCount);
}

bool PlantFood_IsBoosted(PlayerInfo* thePlayer, SeedType theSeedType)
{
    return thePlayer && PlantFood_GetSoldCount(thePlayer, theSeedType) >= PLANTFOOD_SALES_TO_BOOST;
}

// =====================================================================================
//  Small helpers
// =====================================================================================

static bool IsValidRow(Board* theBoard, int theRow)
{
    return theRow >= 0 && theRow < MAX_GRID_SIZE_Y && theBoard->RowCanHaveZombies(theRow);
}

static bool IsEnemyOnScreen(Zombie* theZombie)
{
    if (theZombie->mDead || theZombie->IsDeadOrDying() || theZombie->mMindControlled)
        return false;
    if (!theZombie->mHasHead)
        return false;

    Rect aRect = theZombie->GetZombieRect();
    return aRect.mX < BOARD_WIDTH && aRect.mX + aRect.mWidth > 0;
}

static bool IsGargantuarOrBoss(Zombie* theZombie)
{
    return theZombie->mZombieType == ZombieType::ZOMBIE_GARGANTUAR ||
        theZombie->mZombieType == ZombieType::ZOMBIE_REDEYE_GARGANTUAR ||
        theZombie->mZombieType == ZombieType::ZOMBIE_BOSS;
}

// Collects up to theMax enemy zombies on screen, leftmost (most dangerous) first.
static int GatherTargets(Board* theBoard, Zombie** theTargets, int theMax, unsigned int theDamageRangeFlags)
{
    int aCount = 0;
    for (Zombie* aZombie : theBoard->mZombies)
    {
        if (aZombie->mDead) continue;
        if (!IsEnemyOnScreen(aZombie) || !aZombie->EffectedByDamage(theDamageRangeFlags))
            continue;

        if (aCount < theMax)
        {
            theTargets[aCount++] = aZombie;
        }
        else
        {
            // Replace the rightmost target if this one is further left.
            int aWorst = 0;
            for (int i = 1; i < aCount; i++)
            {
                if (theTargets[i]->mPosX > theTargets[aWorst]->mPosX)
                    aWorst = i;
            }
            if (aZombie->mPosX < theTargets[aWorst]->mPosX)
                theTargets[aWorst] = aZombie;
        }
    }
    return aCount;
}

// Spawns a bonus plant without triggering boosts (avoids Plant Food chain reactions).
static Plant* SpawnBonusPlant(Board* theBoard, int theCol, int theRow, SeedType theSeedType)
{
    Plant* aPlant = theBoard->NewPlant(theCol, theRow, theSeedType, SeedType::SEED_NONE);
    theBoard->DoPlantingEffects(theCol, theRow, aPlant);
    theBoard->mApp->AddPvzpParticle(aPlant->mX + 40, aPlant->mY + 40, (int)RenderLayer::RENDER_LAYER_TOP, ParticleEffect::PARTICLE_PRESENT_PICKUP);
    return aPlant;
}

// Picks up to theCount free tiles for theSeedType, preferring rows near theRow and columns ahead of theCol.
static int PickFreeTiles(Board* theBoard, SeedType theSeedType, int theCol, int theRow, int theCount, int* theCols, int* theRows)
{
    int aNearCols[MAX_GRID_SIZE_X * MAX_GRID_SIZE_Y], aNearRows[MAX_GRID_SIZE_X * MAX_GRID_SIZE_Y];
    int aFarCols[MAX_GRID_SIZE_X * MAX_GRID_SIZE_Y], aFarRows[MAX_GRID_SIZE_X * MAX_GRID_SIZE_Y];
    int aNearCount = 0, aFarCount = 0;

    for (int aRow = 0; aRow < MAX_GRID_SIZE_Y; aRow++)
    {
        for (int aCol = 0; aCol < MAX_GRID_SIZE_X; aCol++)
        {
            if (theBoard->CanPlantAt(aCol, aRow, theSeedType) != PlantingReason::PLANTING_OK)
                continue;

            if (abs(aRow - theRow) <= 1 && aCol >= theCol)
            {
                aNearCols[aNearCount] = aCol;
                aNearRows[aNearCount++] = aRow;
            }
            else
            {
                aFarCols[aFarCount] = aCol;
                aFarRows[aFarCount++] = aRow;
            }
        }
    }

    int aPicked = 0;
    while (aPicked < theCount && (aNearCount > 0 || aFarCount > 0))
    {
        int* aCols = aNearCount > 0 ? aNearCols : aFarCols;
        int* aRows = aNearCount > 0 ? aNearRows : aFarRows;
        int& aListCount = aNearCount > 0 ? aNearCount : aFarCount;

        int aIndex = Rand(aListCount);
        theCols[aPicked] = aCols[aIndex];
        theRows[aPicked] = aRows[aIndex];
        aPicked++;

        aListCount--;
        aCols[aIndex] = aCols[aListCount];
        aRows[aIndex] = aRows[aListCount];
    }
    return aPicked;
}

static void ShowHintOnce(Board* theBoard, int theHintLevel, const std::string& theText)
{
    PlayerInfo* aPlayer = theBoard->mApp->mPlayerInfo;
    if (aPlayer == nullptr || aPlayer->mPurchases[PF_HINT_PURCHASE_INDEX] >= theHintLevel)
        return;

    aPlayer->mPurchases[PF_HINT_PURCHASE_INDEX] = theHintLevel;
    theBoard->DisplayAdvice(theText, MessageStyle::MESSAGE_STYLE_HINT_LONG, AdviceType::ADVICE_NONE);
}

// =====================================================================================
//  Bank layout
// =====================================================================================

static Rect GetBankRect(Board* theBoard)
{
    int aSlots = PlantFood_GetMaxSlots(theBoard->mApp);
    int aWidth = 12 + aSlots * PF_SLOT_SIZE;
    return Rect(BOARD_WIDTH - aWidth - 8, 40, aWidth, 34);
}

static void GetSlotCenter(Board* theBoard, int theSlot, float& theX, float& theY)
{
    Rect aRect = GetBankRect(theBoard);
    theX = aRect.mX + 6 + theSlot * PF_SLOT_SIZE + PF_SLOT_SIZE / 2.0f;
    theY = aRect.mY + aRect.mHeight / 2.0f;
}

static Rect GetZenButtonRect()
{
    return Rect(722, 505, 70, 80);
}

static bool ZenButtonVisible(Board* theBoard)
{
    return theBoard->mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN &&
        theBoard->mApp->mPlayerInfo->mPurchases[STORE_ITEM_PLANT_FOOD_FERTILIZER] > 0;
}

// =====================================================================================
//  Board lifecycle
// =====================================================================================

void PlantFood_ResetBoard(Board* theBoard)
{
    PlantFoodBoardState& aState = theBoard->mPlantFood;
    aState.mCount = 0;
    aState.mBankFlashCounter = 0;
    aState.mDeniedFlashCounter = 0;
    aState.mTestRefillTimer = 0;
    aState.mGlowQueue = 0;
    aState.mGlowCooldown = 0;
    aState.mLastGlowRow = -1;
    for (int i = 0; i < PLANTFOOD_MAX_PICKUPS; i++)
    {
        aState.mPickups[i].mActive = false;
    }
}

static int CountCollecting(Board* theBoard)
{
    int aCount = 0;
    for (int i = 0; i < PLANTFOOD_MAX_PICKUPS; i++)
    {
        const PlantFoodPickup& aPickup = theBoard->mPlantFood.mPickups[i];
        if (aPickup.mActive && aPickup.mCollecting)
            aCount++;
    }
    return aCount;
}

static void SpawnPickup(Board* theBoard, float theX, float theY)
{
    PlantFoodBoardState& aState = theBoard->mPlantFood;
    for (int i = 0; i < PLANTFOOD_MAX_PICKUPS; i++)
    {
        PlantFoodPickup& aPickup = aState.mPickups[i];
        if (aPickup.mActive)
            continue;

        aPickup.mActive = true;
        aPickup.mCollecting = false;
        aPickup.mPosX = std::clamp(theX, 40.0f, BOARD_WIDTH - 40.0f);
        aPickup.mPosY = theY;
        aPickup.mGroundY = std::clamp(theY + 45.0f, 120.0f, BOARD_HEIGHT - 50.0f);
        aPickup.mVelX = RandRangeFloat(-1.2f, 0.4f);
        aPickup.mVelY = -5.0f;
        aPickup.mAge = 0;
        aPickup.mCollectCounter = 0;

        theBoard->mApp->PlayFoley(FoleyType::FOLEY_SPAWN_SUN);
        theBoard->mApp->AddPvzpParticle(aPickup.mPosX, aPickup.mPosY, (int)RenderLayer::RENDER_LAYER_TOP, ParticleEffect::PARTICLE_PRESENT_PICKUP);
        ShowHintOnce(theBoard, 1, "A glowing zombie dropped PLANT FOOD! Click it to collect it.");
        return;
    }
}

static void UpdateGlowQueue(Board* theBoard);

static void StartCollect(Board* theBoard, PlantFoodPickup& thePickup)
{
    thePickup.mCollecting = true;
    thePickup.mCollectCounter = 0;
    thePickup.mStartX = thePickup.mPosX;
    thePickup.mStartY = thePickup.mPosY;
    theBoard->mApp->PlayFoley(FoleyType::FOLEY_PRIZE);
}

void PlantFood_UpdateBoard(Board* theBoard)
{
    PlantFoodBoardState& aState = theBoard->mPlantFood;
    if (aState.mBankFlashCounter > 0)
        aState.mBankFlashCounter--;
    if (aState.mDeniedFlashCounter > 0)
        aState.mDeniedFlashCounter--;

    int aMaxSlots = PlantFood_GetMaxSlots(theBoard->mApp);
    if (aState.mCount > aMaxSlots)
        aState.mCount = aMaxSlots;

    if (PlantFood_IsActiveOnBoard(theBoard))
        UpdateGlowQueue(theBoard);

    if (PF_TEST_MODE && PlantFood_IsActiveOnBoard(theBoard))
    {
        // Test mode: start full, and refill 3 seconds after the bank runs dry.
        if (theBoard->mMainCounter == 1)
            aState.mCount = aMaxSlots;
        if (aState.mCount == 0 && theBoard->mCursorObject->mCursorType != CursorType::CURSOR_TYPE_PLANT_FOOD)
        {
            if (++aState.mTestRefillTimer >= 300)
            {
                aState.mCount = aMaxSlots;
                aState.mTestRefillTimer = 0;
                aState.mBankFlashCounter = 60;
            }
        }
    }

    // Drop the cursor if Plant Food stopped being usable (e.g. bank emptied or mode change).
    if (theBoard->mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FOOD && (aState.mCount <= 0 || !PlantFood_IsActiveOnBoard(theBoard)))
    {
        theBoard->ClearCursor();
    }

    for (int i = 0; i < PLANTFOOD_MAX_PICKUPS; i++)
    {
        PlantFoodPickup& aPickup = aState.mPickups[i];
        if (!aPickup.mActive)
            continue;

        if (aPickup.mCollecting)
        {
            aPickup.mCollectCounter++;
            int aTargetSlot = std::clamp(aState.mCount, 0, aMaxSlots - 1);
            float aTargetX, aTargetY;
            GetSlotCenter(theBoard, aTargetSlot, aTargetX, aTargetY);
            aPickup.mPosX = PvzpAnimateCurveFloat(0, PF_PICKUP_COLLECT_TIME, aPickup.mCollectCounter, aPickup.mStartX, aTargetX, PvzpCurves::CURVE_EASE_IN_OUT);
            aPickup.mPosY = PvzpAnimateCurveFloat(0, PF_PICKUP_COLLECT_TIME, aPickup.mCollectCounter, aPickup.mStartY, aTargetY, PvzpCurves::CURVE_EASE_IN_OUT);

            if (aPickup.mCollectCounter >= PF_PICKUP_COLLECT_TIME)
            {
                aPickup.mActive = false;
                if (aState.mCount < aMaxSlots)
                {
                    aState.mCount++;
                }
                aState.mBankFlashCounter = 60;
                theBoard->mApp->PlaySample(SOUND_SEEDLIFT);
                ShowHintOnce(theBoard, 2, "Click the PLANT FOOD bank in the top right, then click a plant to power it up!");
            }
            continue;
        }

        aPickup.mAge++;
        if (aPickup.mPosY < aPickup.mGroundY || aPickup.mVelY < 0.0f)
        {
            aPickup.mVelY += 0.25f;
            aPickup.mPosY += aPickup.mVelY;
            aPickup.mPosX += aPickup.mVelX;
            if (aPickup.mPosY >= aPickup.mGroundY && aPickup.mVelY > 0.0f)
            {
                aPickup.mPosY = aPickup.mGroundY;
                aPickup.mVelY = 0.0f;
                aPickup.mVelX = 0.0f;
            }
        }

        if (aPickup.mAge >= PF_PICKUP_LIFETIME)
        {
            aPickup.mActive = false;
        }
        else if (theBoard->HasLevelAwardDropped() && aState.mCount + CountCollecting(theBoard) < aMaxSlots)
        {
            // Auto-collect leftovers once the level is won, like coins.
            StartCollect(theBoard, aPickup);
        }
    }
}

// =====================================================================================
//  Drawing
// =====================================================================================

void PlantFood_DrawBank(Board* theBoard, Graphics* g)
{
    if (!PlantFood_IsActiveOnBoard(theBoard))
        return;

    PlantFoodBoardState& aState = theBoard->mPlantFood;
    Rect aRect = GetBankRect(theBoard);
    int aSlots = PlantFood_GetMaxSlots(theBoard->mApp);
    bool aHolding = theBoard->mCursorObject->mCursorType == CursorType::CURSOR_TYPE_PLANT_FOOD;

    // Panel
    Color aPanelColor(20, 45, 15, 190);
    if (aState.mDeniedFlashCounter > 0 && (aState.mDeniedFlashCounter / 8) % 2 == 0)
        aPanelColor = Color(120, 20, 20, 200);
    else if (aState.mBankFlashCounter > 0)
        aPanelColor = Color(40, 40 + aState.mBankFlashCounter * 2, 20, 200);
    g->SetColor(aPanelColor);
    g->FillRect(aRect.mX + 2, aRect.mY, aRect.mWidth - 4, aRect.mHeight);
    g->FillRect(aRect.mX, aRect.mY + 2, aRect.mWidth, aRect.mHeight - 4);
    g->SetColor(Color(140, 220, 90, 230));
    g->DrawRect(aRect.mX, aRect.mY, aRect.mWidth - 1, aRect.mHeight - 1);

    for (int i = 0; i < aSlots; i++)
    {
        float aX, aY;
        GetSlotCenter(theBoard, i, aX, aY);

        g->SetColor(Color(0, 0, 0, 110));
        g->FillRect((int)aX - 10, (int)aY - 10, 20, 20);

        bool aFilled = i < aState.mCount;
        if (aHolding && i == aState.mCount - 1)
            aFilled = false;  // the one in your hand

        if (aFilled)
        {
            float aPulse = 1.0f;
            if (aState.mBankFlashCounter > 0 && i == aState.mCount - 1)
                aPulse = PvzpAnimateCurveFloat(60, 0, aState.mBankFlashCounter, 1.6f, 1.0f, PvzpCurves::CURVE_EASE_OUT);
            DrawPlantFoodIcon(g, aX, aY, 26.0f * aPulse);
        }
        else
        {
            DrawPlantFoodIcon(g, aX, aY, 22.0f, 55);
        }
    }
}

void PlantFood_DrawPickups(Board* theBoard, Graphics* g)
{
    PlantFoodBoardState& aState = theBoard->mPlantFood;
    for (int i = 0; i < PLANTFOOD_MAX_PICKUPS; i++)
    {
        PlantFoodPickup& aPickup = aState.mPickups[i];
        if (!aPickup.mActive)
            continue;

        if (!aPickup.mCollecting && aPickup.mAge > PF_PICKUP_BLINK_START && (aPickup.mAge / 12) % 2 == 0)
            continue;

        float aBob = aPickup.mCollecting ? 0.0f : 3.0f * sinf(aPickup.mAge * 0.08f);
        float aSize = aPickup.mCollecting ?
            PvzpAnimateCurveFloat(0, PF_PICKUP_COLLECT_TIME, aPickup.mCollectCounter, 48.0f, 26.0f, PvzpCurves::CURVE_LINEAR) :
            48.0f + 4.0f * sinf(aPickup.mAge * 0.15f);
        DrawPlantFoodIcon(g, aPickup.mPosX, aPickup.mPosY + aBob, aSize);
    }
}

void PlantFood_DrawZenButton(Board* theBoard, Graphics* g)
{
    if (!ZenButtonVisible(theBoard))
        return;

    Rect aRect = GetZenButtonRect();
    g->DrawImage(IMAGE_SHOVELBANK, aRect.mX, aRect.mY);
    if (theBoard->mCursorObject->mCursorType != CursorType::CURSOR_TYPE_PLANT_FOOD_FERTILIZER)
    {
        DrawFertilizerIcon(g, aRect.mX + aRect.mWidth / 2.0f, aRect.mY + 38.0f, 56.0f);
    }

    int aCount = PlantFood_GetFertilizerCount(theBoard->mApp->mPlayerInfo);
    std::string aText = std::format("x{}", aCount);
    PvzpDrawString(g, aText, aRect.mX + 64, aRect.mY + 75, FONT_HOUSEOFTERROR16, Color::White, DS_ALIGN_RIGHT);
}

void PlantFood_DrawCursor(Graphics* g, CursorType theCursorType)
{
    if (theCursorType == CursorType::CURSOR_TYPE_PLANT_FOOD)
    {
        DrawPlantFoodIcon(g, 25.0f, 35.0f, 50.0f);
    }
    else if (theCursorType == CursorType::CURSOR_TYPE_PLANT_FOOD_FERTILIZER)
    {
        DrawFertilizerIcon(g, 25.0f, 35.0f, 56.0f);
    }
}

void PlantFood_DrawPacketBoost(Board* theBoard, Graphics* g, float theOffsetX, SeedType theSeedType)
{
    if (!PlantFood_IsActiveOnBoard(theBoard) || !BoostsActiveNow(theBoard->mApp) || !PlantFood_IsBoosted(theBoard->mApp->mPlayerInfo, theSeedType))
        return;

    // Small Plant Food badge in the corner of the packet.
    DrawPlantFoodIcon(g, theOffsetX + 40.0f, 12.0f, 20.0f);
}

void PlantFood_DrawPottedPlantBadge(Graphics* g, PottedPlant* thePottedPlant)
{
    if (!PlantFood_IsPottedPlantFertilized(thePottedPlant))
        return;

    DrawPlantFoodIcon(g, 12.0f, 10.0f, 22.0f);
}

// =====================================================================================
//  Mouse
// =====================================================================================

static bool HitPickup(Board* theBoard, int x, int y, int& theIndex)
{
    PlantFoodBoardState& aState = theBoard->mPlantFood;
    for (int i = PLANTFOOD_MAX_PICKUPS - 1; i >= 0; i--)
    {
        PlantFoodPickup& aPickup = aState.mPickups[i];
        if (aPickup.mActive && !aPickup.mCollecting && Distance2D(x, y, aPickup.mPosX, aPickup.mPosY) < PF_PICKUP_RADIUS)
        {
            theIndex = i;
            return true;
        }
    }
    return false;
}

static void DenyPlantFood(Board* theBoard)
{
    theBoard->mPlantFood.mDeniedFlashCounter = 48;
    theBoard->mApp->PlaySample(SOUND_BUZZER);
}

static bool ZenMouseDown(Board* theBoard, int x, int y, int theClickCount)
{
    LawnApp* aApp = theBoard->mApp;
    CursorObject* aCursor = theBoard->mCursorObject.get();

    if (aCursor->mCursorType == CursorType::CURSOR_TYPE_PLANT_FOOD_FERTILIZER)
    {
        if (theClickCount < 0)
        {
            theBoard->ClearCursor();
            aApp->PlayFoley(FoleyType::FOLEY_DROP);
            return true;
        }

        Plant* aPlant = theBoard->ToolHitTest(x, y);
        PottedPlant* aPottedPlant = (aPlant && aPlant->mPottedPlantIndex != -1) ? aApp->mZenGarden->PottedPlantFromIndex(aPlant->mPottedPlantIndex) : nullptr;
        if (aPottedPlant == nullptr || PlantFood_IsPottedPlantFertilized(aPottedPlant) || PlantFood_GetFertilizerCount(aApp->mPlayerInfo) <= 0)
        {
            aApp->PlayFoley(FoleyType::FOLEY_DROP);
            theBoard->ClearCursor();
            return true;
        }

        aApp->mPlayerInfo->mPurchases[STORE_ITEM_PLANT_FOOD_FERTILIZER]--;
        aPottedPlant->mPlantAge = PottedPlantAge::PLANTAGE_FULL;
        aPottedPlant->mFutureAttribute[0] = PLANTFOOD_FERTILIZED_MARK;
        aPottedPlant->mLastFertilizedTime = static_cast<int64_t>(aApp->mZenGarden->mNowTime);
        aPottedPlant->mPlantNeed = PottedPlantNeed::PLANTNEED_NONE;
        aPottedPlant->mTimesFed = 0;

        intptr_t aIndex = aPlant->mPottedPlantIndex;
        aApp->mZenGarden->RemovePottedPlant(aPlant);
        Plant* aNewPlant = aApp->mZenGarden->PlacePottedPlant(aIndex);
        if (aNewPlant)
        {
            aApp->AddPvzpParticle(aNewPlant->mX + 40, aNewPlant->mY + 40, (int)RenderLayer::RENDER_LAYER_TOP, ParticleEffect::PARTICLE_PRESENT_PICKUP);
        }
        aApp->PlayFoley(FoleyType::FOLEY_PLANTGROW);
        aApp->PlayFoley(FoleyType::FOLEY_PRIZE);

        theBoard->ClearCursor();
        aApp->WriteCurrentUserConfig();
        return true;
    }

    if (aCursor->mCursorType == CursorType::CURSOR_TYPE_NORMAL && theClickCount > 0 && ZenButtonVisible(theBoard) &&
        GetZenButtonRect().Contains(x, y) && theBoard->CanInteractWithBoardButtons())
    {
        if (PlantFood_GetFertilizerCount(aApp->mPlayerInfo) > 0)
        {
            theBoard->ClearCursor();
            aCursor->mCursorType = CursorType::CURSOR_TYPE_PLANT_FOOD_FERTILIZER;
            aApp->PlayFoley(FoleyType::FOLEY_DROP);
        }
        else
        {
            aApp->PlaySample(SOUND_BUZZER);
        }
        return true;
    }

    return false;
}

bool PlantFood_MouseDown(Board* theBoard, int x, int y, int theClickCount)
{
    LawnApp* aApp = theBoard->mApp;
    if (aApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
        return ZenMouseDown(theBoard, x, y, theClickCount);

    if (!PlantFood_IsActiveOnBoard(theBoard))
        return false;

    PlantFoodBoardState& aState = theBoard->mPlantFood;
    CursorObject* aCursor = theBoard->mCursorObject.get();

    if (aCursor->mCursorType == CursorType::CURSOR_TYPE_PLANT_FOOD)
    {
        if (theClickCount < 0 || GetBankRect(theBoard).Contains(x, y))
        {
            theBoard->ClearCursor();
            aApp->PlayFoley(FoleyType::FOLEY_DROP);
            return true;
        }

        HitResult aHitResult;
        Plant* aPlant = nullptr;
        if (theBoard->MouseHitTestPlant(x, y, &aHitResult) && aHitResult.mObjectType == GameObjectType::OBJECT_TYPE_PLANT)
        {
            aPlant = (Plant*)aHitResult.mObject;
        }

        if (aPlant && aState.mCount > 0 && PlantFood_CanApply(aPlant))
        {
            aState.mCount--;
            PlantFood_Apply(aPlant, false);
        }
        else
        {
            aApp->PlayFoley(FoleyType::FOLEY_DROP);
        }
        theBoard->ClearCursor();
        return true;
    }

    if (aCursor->mCursorType != CursorType::CURSOR_TYPE_NORMAL || theClickCount <= 0)
        return false;
    if (theBoard->mPaused || aApp->mGameScene != GameScenes::SCENE_PLAYING)
        return false;

    int aPickupIndex;
    if (HitPickup(theBoard, x, y, aPickupIndex))
    {
        if (aState.mCount + CountCollecting(theBoard) < PlantFood_GetMaxSlots(aApp))
        {
            StartCollect(theBoard, aState.mPickups[aPickupIndex]);
        }
        else
        {
            DenyPlantFood(theBoard);
        }
        return true;
    }

    if (GetBankRect(theBoard).Contains(x, y) && theBoard->CanInteractWithBoardButtons())
    {
        if (aState.mCount > 0)
        {
            aCursor->mCursorType = CursorType::CURSOR_TYPE_PLANT_FOOD;
            aApp->PlaySample(SOUND_SEEDLIFT);
        }
        else
        {
            DenyPlantFood(theBoard);
        }
        return true;
    }

    return false;
}

bool PlantFood_IsMouseOverClickable(Board* theBoard, int x, int y)
{
    if (theBoard->mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
        return ZenButtonVisible(theBoard) && GetZenButtonRect().Contains(x, y) && theBoard->mCursorObject->mCursorType == CursorType::CURSOR_TYPE_NORMAL;

    if (!PlantFood_IsActiveOnBoard(theBoard) || theBoard->mCursorObject->mCursorType != CursorType::CURSOR_TYPE_NORMAL)
        return false;

    int aIndex;
    if (HitPickup(theBoard, x, y, aIndex))
        return true;

    return theBoard->mPlantFood.mCount > 0 && GetBankRect(theBoard).Contains(x, y);
}

// =====================================================================================
//  Zombies
// =====================================================================================

static bool CanCarryPlantFood(Zombie* theZombie)
{
    if (theZombie->mDead || theZombie->IsDeadOrDying() || theZombie->mMindControlled || theZombie->mHasPlantFood)
        return false;

    ZombieType aType = theZombie->mZombieType;
    return aType != ZombieType::ZOMBIE_BOSS && aType != ZombieType::ZOMBIE_BUNGEE && aType != ZombieType::ZOMBIE_IMP;
}

void PlantFood_OnWaveSpawned(Board* theBoard)
{
    if (!PlantFood_IsActiveOnBoard(theBoard))
        return;

    if (PF_TEST_MODE)
    {
        for (Zombie* aZombie : theBoard->mZombies)
        {
            if (!aZombie->mDead && aZombie->mFromWave == theBoard->mCurrentWave && CanCarryPlantFood(aZombie) && Rand(100) < 50)
                aZombie->mHasPlantFood = true;
        }
        return;
    }

    int aGlowing = 0;
    if (theBoard->IsFlagWave(theBoard->mCurrentWave) || theBoard->mCurrentWave == theBoard->mNumWaves - 1)
    {
        aGlowing = 1 + (Rand(100) < 50 ? 1 : 0);
    }
    else if (Rand(100) < 40)
    {
        aGlowing = 1;
    }

    // Same number of glowing zombies as before, but handed out one at a time and spaced apart
    // (see UpdateGlowQueue) instead of all at once when the wave arrives.
    PlantFoodBoardState& aState = theBoard->mPlantFood;
    aState.mGlowQueue = std::min(aState.mGlowQueue + aGlowing, PF_MAX_GLOW_QUEUE);
}

static void UpdateGlowQueue(Board* theBoard)
{
    PlantFoodBoardState& aState = theBoard->mPlantFood;
    if (aState.mGlowCooldown > 0)
    {
        aState.mGlowCooldown--;
        return;
    }
    if (aState.mGlowQueue <= 0)
        return;

    // Pick a zombie that has walked onto the lawn, preferring a different lane from the last one.
    static Zombie* aOtherLane[1024];
    static Zombie* aSameLane[1024];
    int aOtherCount = 0, aSameCount = 0;
    for (Zombie* aZombie : theBoard->mZombies)
    {
        if (aZombie->mDead || !CanCarryPlantFood(aZombie) || !IsEnemyOnScreen(aZombie))
            continue;
        if (aZombie->mPosX > BOARD_WIDTH - 100.0f)
            continue;   // still at the edge of the screen

        if (aZombie->mRow != aState.mLastGlowRow)
        {
            if (aOtherCount < 1024)
                aOtherLane[aOtherCount++] = aZombie;
        }
        else if (aSameCount < 1024)
        {
            aSameLane[aSameCount++] = aZombie;
        }
    }

    Zombie* aPick = nullptr;
    if (aOtherCount > 0)
        aPick = aOtherLane[Rand(aOtherCount)];
    else if (aSameCount > 0)
        aPick = aSameLane[Rand(aSameCount)];
    if (aPick == nullptr)
        return;

    aPick->mHasPlantFood = true;
    aState.mGlowQueue--;
    aState.mGlowCooldown = PF_GLOW_SPACING;
    aState.mLastGlowRow = aPick->mRow;
}

void PlantFood_OnZombieDropLoot(Zombie* theZombie)
{
    if (!theZombie->mHasPlantFood)
        return;

    theZombie->mHasPlantFood = false;
    Board* aBoard = theZombie->mBoard;
    if (aBoard == nullptr || !PlantFood_IsActiveOnBoard(aBoard))
        return;

    Rect aRect = theZombie->GetZombieRect();
    SpawnPickup(aBoard, aRect.mX + aRect.mWidth / 2.0f, aRect.mY + aRect.mHeight / 3.0f);
}

bool PlantFood_GetZombieGlow(Zombie* theZombie, Color& theColor)
{
    if (!theZombie->mHasPlantFood || theZombie->mBoard == nullptr)
        return false;

    // Strong pulsing green so glowing zombies stand out clearly (paired with a green body tint in Zombie::DrawReanim).
    int aGreen = PvzpAnimateCurve(0, 49, theZombie->mBoard->mMainCounter % 50, 120, 255, PvzpCurves::CURVE_BOUNCE);
    theColor = Color(aGreen / 3, aGreen, aGreen / 5, 255);
    return true;
}

void PlantFood_OnHypnoEaten(Zombie* theEater, bool thePowered)
{
    Board* aBoard = theEater->mBoard;
    if (aBoard == nullptr)
        return;

    // Hypnotizing a glowing zombie releases its Plant Food right away.
    PlantFood_OnZombieDropLoot(theEater);

    if (!thePowered)
        return;
    if (theEater->mRow < 0 || theEater->mRow >= MAX_GRID_SIZE_Y || aBoard->mPlantRow[theEater->mRow] == PlantRowType::PLANTROW_POOL)
        return;  // Gargantuars can't swim

    Zombie* aGargantuar = aBoard->AddZombieInRow(ZombieType::ZOMBIE_GARGANTUAR, theEater->mRow, theEater->mFromWave);
    if (aGargantuar)
    {
        aGargantuar->mPosX = theEater->mPosX - 20.0f;
        aGargantuar->StartMindControlled();
        aBoard->mApp->AddPvzpParticle(aGargantuar->mPosX + 60.0f, aGargantuar->mPosY + 40.0f, aGargantuar->mRenderOrder + 1, ParticleEffect::PARTICLE_MIND_CONTROL);
    }
}

// =====================================================================================
//  Plants: applying Plant Food
// =====================================================================================

static bool HasPlantFoodAbility(SeedType theSeedType)
{
    switch (theSeedType)
    {
    case SeedType::SEED_EXPLODE_O_NUT:
    case SeedType::SEED_GIANT_WALLNUT:
    case SeedType::SEED_SPROUT:
        return false;
    default:
        return theSeedType >= 0 && theSeedType < SeedType::NUM_SEED_TYPES;
    }
}

bool PlantFood_CanApply(Plant* thePlant)
{
    if (!thePlant->IsInPlay() || thePlant->mDead || thePlant->mSquished || thePlant->NotOnGround())
        return false;
    if (thePlant->mOnBungeeState != PlantOnBungeeState::NOT_ON_BUNGEE)
        return false;
    if (!HasPlantFoodAbility(thePlant->mSeedType))
        return false;

    // No stacking, same as PvZ2.
    return thePlant->mPlantFoodCountdown <= 0 && !thePlant->mPlantFoodPowered && !thePlant->mPlantFoodPending;
}

static void HealToFull(Plant* thePlant)
{
    if (thePlant->mPlantHealth < thePlant->mPlantMaxHealth)
        thePlant->mPlantHealth = thePlant->mPlantMaxHealth;
}

static void SpawnSun(Plant* thePlant, CoinType theCoinType, int theCount)
{
    int aEach = theCoinType == CoinType::COIN_LARGESUN ? 50 : theCoinType == CoinType::COIN_SMALLSUN ? 15 : 25;
    if (Cheats_RebelTakesSun(thePlant, aEach * theCount))
    {
        thePlant->mApp->PlayFoley(FoleyType::FOLEY_SPAWN_SUN);
        return;   // Rebellion: a rebel's Plant Food sun goes to the rebels
    }
    for (int i = 0; i < theCount; i++)
    {
        thePlant->mBoard->AddCoin(thePlant->mX + RandRangeInt(-10, 10), thePlant->mY, theCoinType, CoinMotion::COIN_MOTION_FROM_PLANT);
    }
    thePlant->mApp->PlayFoley(FoleyType::FOLEY_SPAWN_SUN);
}

static void FreezeRow(Plant* thePlant, int theRow)
{
    for (Zombie* aZombie : thePlant->mBoard->mZombies)
    {
        if (aZombie->mDead) continue;
        if (aZombie->mRow == theRow && IsEnemyOnScreen(aZombie) && aZombie->mZombieType != ZombieType::ZOMBIE_BOSS)
        {
            aZombie->HitIceTrap();
        }
    }
    thePlant->mApp->PlayFoley(FoleyType::FOLEY_FROZEN);
}

static void ChompAhead(Plant* thePlant)
{
    // PvZ2: pulls in the three closest zombies on the lawn and eats them
    unsigned int aRangeFlags = thePlant->GetDamageRangeFlags(PlantWeapon::WEAPON_PRIMARY);
    Zombie* aPicks[3] = { nullptr, nullptr, nullptr };
    float aDists[3] = { 0.0f, 0.0f, 0.0f };
    float aPlantX = thePlant->mX + 40.0f, aPlantY = thePlant->mY + 40.0f;
    for (Zombie* aZombie : thePlant->mBoard->mZombies)
    {
        if (aZombie->mDead) continue;
        if (!IsEnemyOnScreen(aZombie) || !aZombie->EffectedByDamage(aRangeFlags))
            continue;

        Rect aRect = aZombie->GetZombieRect();
        float aDX = aRect.mX + aRect.mWidth / 2.0f - aPlantX;
        float aDY = aRect.mY + aRect.mHeight / 2.0f - aPlantY;
        float aDist = aDX * aDX + aDY * aDY;
        for (int i = 0; i < 3; i++)
        {
            if (aPicks[i] == nullptr || aDist < aDists[i])
            {
                for (int j = 2; j > i; j--)
                {
                    aPicks[j] = aPicks[j - 1];
                    aDists[j] = aDists[j - 1];
                }
                aPicks[i] = aZombie;
                aDists[i] = aDist;
                break;
            }
        }
    }

    for (Zombie* aZombie : aPicks)
    {
        if (aZombie == nullptr)
            continue;
        thePlant->mApp->AddPvzpParticle(aZombie->mX + 60, aZombie->mY + 60, (int)RenderLayer::RENDER_LAYER_TOP, ParticleEffect::PARTICLE_PRESENT_PICKUP);
        if (IsGargantuarOrBoss(aZombie))
            aZombie->TakeDamage(1800, 0U);
        else
            aZombie->DieWithLoot();
    }

    thePlant->mApp->PlayFoley(FoleyType::FOLEY_BIGCHOMP);
    if (thePlant->mState == PlantState::STATE_READY)
    {
        thePlant->PlayBodyReanim("anim_bite", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 20, 24.0f);
        thePlant->mState = PlantState::STATE_CHOMPER_BITING_MISSED;
    }
    else if (thePlant->mState == PlantState::STATE_CHOMPER_DIGESTING)
    {
        thePlant->mStateCountdown = 0;  // finish digesting right away
    }
}

static void SpikeRow(Plant* thePlant, int theRow, int theDamage)
{
    unsigned int aRangeFlags = thePlant->GetDamageRangeFlags(PlantWeapon::WEAPON_PRIMARY);
    for (Zombie* aZombie : thePlant->mBoard->mZombies)
    {
        if (aZombie->mDead) continue;
        if (aZombie->mRow != theRow || !IsEnemyOnScreen(aZombie) || aZombie->IsFlying() || !aZombie->EffectedByDamage(aRangeFlags))
            continue;

        bool aVehicle = aZombie->mZombieType == ZombieType::ZOMBIE_ZAMBONI || aZombie->mZombieType == ZombieType::ZOMBIE_CATAPULT;
        aZombie->TakeDamage(aVehicle ? 1800 : theDamage, 32U);
    }
    thePlant->mApp->PlayFoley(FoleyType::FOLEY_SPLAT);
}

static void StripAllMetal(Plant* thePlant)
{
    for (Zombie* aZombie : thePlant->mBoard->mZombies)
    {
        if (aZombie->mDead) continue;
        if (!IsEnemyOnScreen(aZombie))
            continue;
        if (aZombie->mZombieHeight != ZombieHeight::HEIGHT_ZOMBIE_NORMAL || aZombie->mZombiePhase == ZombiePhase::PHASE_RISING_FROM_GRAVE)
            continue;

        bool aHasMetal;
        if (aZombie->mZombiePhase == ZombiePhase::PHASE_DIGGER_TUNNELING || aZombie->mZombiePhase == ZombiePhase::PHASE_DIGGER_STUNNED ||
            aZombie->mZombiePhase == ZombiePhase::PHASE_DIGGER_WALKING || aZombie->mZombieType == ZombieType::ZOMBIE_POGO)
        {
            aHasMetal = aZombie->mHasObject;
        }
        else
        {
            aHasMetal = aZombie->mHelmType == HelmType::HELMTYPE_PAIL || aZombie->mHelmType == HelmType::HELMTYPE_FOOTBALL ||
                aZombie->mShieldType == ShieldType::SHIELDTYPE_DOOR || aZombie->mShieldType == ShieldType::SHIELDTYPE_LADDER ||
                aZombie->mZombiePhase == ZombiePhase::PHASE_JACK_IN_THE_BOX_RUNNING;
        }

        if (aHasMetal)
        {
            thePlant->MagnetShroomAttactItem(aZombie);
        }
    }
    // Short recharge as a bonus.
    if (thePlant->mState == PlantState::STATE_MAGNETSHROOM_SUCKING || thePlant->mState == PlantState::STATE_MAGNETSHROOM_CHARGING)
    {
        thePlant->mStateCountdown = std::min(thePlant->mStateCountdown, 500);
    }
}

static void CollectAllCoins(Plant* thePlant)
{
    for (Coin* aCoin : thePlant->mBoard->mCoins)
    {
        if (aCoin->mDead) continue;
        if (!aCoin->mDead && !aCoin->mIsBeingCollected && aCoin->IsMoney())
        {
            aCoin->Collect();
        }
    }
    thePlant->mBoard->AddCoin(thePlant->mX + 20, thePlant->mY, CoinType::COIN_GOLD, CoinMotion::COIN_MOTION_COIN);
    thePlant->mBoard->AddCoin(thePlant->mX + 50, thePlant->mY, CoinType::COIN_GOLD, CoinMotion::COIN_MOTION_COIN);
    thePlant->mApp->PlayFoley(FoleyType::FOLEY_MAGNETSHROOM);
}

static void SpawnBonusPlants(Plant* thePlant, SeedType theSeedType, int theCount, bool theArmPotatoes)
{
    int aCols[MAX_GRID_SIZE_X * MAX_GRID_SIZE_Y], aRows[MAX_GRID_SIZE_X * MAX_GRID_SIZE_Y];
    int aFound = PickFreeTiles(thePlant->mBoard, theSeedType, thePlant->mPlantCol, thePlant->mRow, theCount, aCols, aRows);
    for (int i = 0; i < aFound; i++)
    {
        Plant* aPlant = SpawnBonusPlant(thePlant->mBoard, aCols[i], aRows[i], theSeedType);
        if (aPlant->mIsAsleep && !Cheats_NoPlantFoodWakeUp())
        {
            aPlant->SetSleeping(false);
        }
        if (theArmPotatoes && aPlant->mSeedType == SeedType::SEED_POTATOMINE)
        {
            aPlant->mStateCountdown = 1;
        }
    }
}

static void HealAround(Plant* thePlant)
{
    for (Plant* aPlant : thePlant->mBoard->mPlants)
    {
        if (aPlant->mDead) continue;
        if (abs(aPlant->mPlantCol - thePlant->mPlantCol) <= 1 && abs(aPlant->mRow - thePlant->mRow) <= 1)
        {
            HealToFull(aPlant);
        }
    }
}

static int ZombieTotalHealth(Zombie* theZombie)
{
    return theZombie->mBodyHealth + theZombie->mHelmHealth + theZombie->mShieldHealth + theZombie->mFlyingHealth;
}

// PvZ2 Garlic: gas stuns the zombies in front of it, pushes them back and sends them to another lane
static void GarlicGas(Plant* thePlant)
{
    for (Zombie* aZombie : thePlant->mBoard->mZombies)
    {
        if (aZombie->mDead) continue;
        if (!IsEnemyOnScreen(aZombie) || aZombie->mRow != thePlant->mRow || aZombie->IsFlying() || IsGargantuarOrBoss(aZombie))
            continue;
        if (aZombie->mZombieHeight != ZombieHeight::HEIGHT_ZOMBIE_NORMAL)
            continue;

        Rect aRect = aZombie->GetZombieRect();
        if (aRect.mX + aRect.mWidth < thePlant->mX || aRect.mX > thePlant->mX + 300)
            continue;

        aZombie->mPosX = std::min(aZombie->mPosX + 60.0f, (float)BOARD_WIDTH - 20.0f);
        aZombie->mButteredCounter = std::max(aZombie->mButteredCounter, 200);
        if (!aZombie->mYuckyFace)
        {
            aZombie->mYuckyFace = true;          // the normal Garlic "yuck" walks it into another lane
            aZombie->mYuckyFaceCounter = 0;
            aZombie->UpdateAnimSpeed();
        }
    }
    int aRenderPosition = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, thePlant->mRow, 0);
    for (int aX = thePlant->mX + 60; aX < thePlant->mX + 340 && aX < BOARD_WIDTH; aX += 90)
        thePlant->mApp->AddPvzpParticle(aX, thePlant->mY + 40, aRenderPosition, ParticleEffect::PARTICLE_GLOOMCLOUD);
    thePlant->mApp->PlayFoley(FoleyType::FOLEY_YUCK);
}

// PvZ2 Lily Pad: new pads in a cross around it (also used for Flower Pot)
static void SpawnCross(Plant* thePlant, SeedType theSeedType)
{
    static const int kOffsets[4][2] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };
    for (const auto& aOffset : kOffsets)
    {
        int aCol = thePlant->mPlantCol + aOffset[0];
        int aRow = thePlant->mRow + aOffset[1];
        if (aCol < 0 || aCol >= MAX_GRID_SIZE_X || aRow < 0 || aRow >= MAX_GRID_SIZE_Y)
            continue;
        if (thePlant->mBoard->CanPlantAt(aCol, aRow, theSeedType) != PlantingReason::PLANTING_OK)
            continue;
        SpawnBonusPlant(thePlant->mBoard, aCol, aRow, theSeedType);
    }
}

// Every plant of this kind on the lawn starts its Plant Food barrage (PvZ2 Puff-shroom / Sea-shroom)
static void BarrageAll(Plant* thePlant, SeedType theSeedType, int theTicks)
{
    for (Plant* aPlant : thePlant->mBoard->mPlants)
    {
        if (aPlant->mDead || aPlant->mSeedType != theSeedType)
            continue;
        if (aPlant->mIsAsleep && !Cheats_NoPlantFoodWakeUp())
            aPlant->SetSleeping(false);
        aPlant->mPlantFoodTimer = 0;
        aPlant->mPlantFoodCountdown = std::max(aPlant->mPlantFoodCountdown, theTicks);
    }
}

// PvZ2 Ice-shroom: icicles land on four random zombies
static void IcicleVolley(Plant* thePlant)
{
    Zombie* aCandidates[200];
    int aCount = 0;
    for (Zombie* aZombie : thePlant->mBoard->mZombies)
    {
        if (aZombie->mDead) continue;
        if (IsEnemyOnScreen(aZombie) && aCount < 200)
            aCandidates[aCount++] = aZombie;
    }
    for (int i = 0; i < 4 && aCount > 0; i++)
    {
        int aIndex = Rand(aCount);
        Zombie* aZombie = aCandidates[aIndex];
        aCandidates[aIndex] = aCandidates[--aCount];

        aZombie->HitIceTrap();
        aZombie->TakeDamage(300, 0U);
        thePlant->mApp->AddPvzpParticle(aZombie->mX + 60, aZombie->mY + 40, (int)RenderLayer::RENDER_LAYER_TOP, ParticleEffect::PARTICLE_ICE_SPARKLE);
    }
    thePlant->mApp->PlayFoley(FoleyType::FOLEY_FROZEN);
}

// PvZ2 Squash: smashes the two strongest zombies on screen
static void SquashStrongest(Plant* thePlant)
{
    for (int aSmash = 0; aSmash < 2; aSmash++)
    {
        Zombie* aBest = nullptr;
        for (Zombie* aZombie : thePlant->mBoard->mZombies)
        {
            if (aZombie->mDead) continue;
            if (!IsEnemyOnScreen(aZombie) || aZombie->IsDeadOrDying() || aZombie->mZombieType == ZombieType::ZOMBIE_BOSS)
                continue;
            if (aBest == nullptr || ZombieTotalHealth(aZombie) > ZombieTotalHealth(aBest))
                aBest = aZombie;
        }
        if (aBest == nullptr)
            break;
        aBest->TakeDamage(1800, 18U);
        thePlant->mApp->AddPvzpParticle(aBest->mX + 60, aBest->mY + 100, (int)RenderLayer::RENDER_LAYER_TOP, ParticleEffect::PARTICLE_DUST_SQUASH);
    }
    thePlant->mApp->PlayFoley(FoleyType::FOLEY_THUMP);
}

// PvZ2 Tangle Kelp: drags up to four random zombies underwater
static void KelpPullRandom(Plant* thePlant)
{
    Zombie* aCandidates[200];
    int aCount = 0;
    for (Zombie* aZombie : thePlant->mBoard->mZombies)
    {
        if (aZombie->mDead) continue;
        if (IsEnemyOnScreen(aZombie) && aZombie->mInPool && !aZombie->IsFlying() && aCount < 200)
            aCandidates[aCount++] = aZombie;
    }
    for (int i = 0; i < 4 && aCount > 0; i++)
    {
        int aIndex = Rand(aCount);
        Zombie* aZombie = aCandidates[aIndex];
        aCandidates[aIndex] = aCandidates[--aCount];

        thePlant->mApp->AddPvzpParticle(aZombie->mX + 60, aZombie->mY + 100, (int)RenderLayer::RENDER_LAYER_TOP, ParticleEffect::PARTICLE_PLANTING_POOL);
        if (IsGargantuarOrBoss(aZombie))
            aZombie->TakeDamage(1800, 0U);
        else
            aZombie->DieWithLoot();
    }
    thePlant->mApp->PlayFoley(FoleyType::FOLEY_ZOMBIESPLASH);
}

// PvZ2 (China) Plantern: bright light stuns zombies in a 5x5 area
static void PlanternFlash(Plant* thePlant)
{
    for (Zombie* aZombie : thePlant->mBoard->mZombies)
    {
        if (aZombie->mDead) continue;
        if (!IsEnemyOnScreen(aZombie) || abs(aZombie->mRow - thePlant->mRow) > 2)
            continue;
        Rect aRect = aZombie->GetZombieRect();
        if (abs(aRect.mX + aRect.mWidth / 2 - (thePlant->mX + 40)) > 200)
            continue;
        aZombie->ApplyButter();
    }
}

// PvZ2 Spikeweed / Spikerock: zombies in the lane are dragged onto the spikes
static void PullOntoSpikes(Plant* thePlant)
{
    float aTargetX = thePlant->mX + 40.0f;
    for (Zombie* aZombie : thePlant->mBoard->mZombies)
    {
        if (aZombie->mDead) continue;
        if (!IsEnemyOnScreen(aZombie) || aZombie->mRow != thePlant->mRow || aZombie->IsFlying() || IsGargantuarOrBoss(aZombie))
            continue;
        if (aZombie->mZombieHeight != ZombieHeight::HEIGHT_ZOMBIE_NORMAL)
            continue;
        Rect aRect = aZombie->GetZombieRect();
        float aCenter = aRect.mX + aRect.mWidth / 2.0f;
        if (aCenter > aTargetX + 15.0f)
            aZombie->mPosX -= 2.0f;
        else if (aCenter < aTargetX - 15.0f)
            aZombie->mPosX += 2.0f;
    }
}

static void PushZombiesBack(Plant* thePlant)
{
    for (Zombie* aZombie : thePlant->mBoard->mZombies)
    {
        if (aZombie->mDead) continue;
        if (!IsEnemyOnScreen(aZombie) || aZombie->IsFlying() || IsGargantuarOrBoss(aZombie))
            continue;
        if (aZombie->mZombieType == ZombieType::ZOMBIE_BUNGEE || aZombie->mZombieType == ZombieType::ZOMBIE_DIGGER)
            continue;
        if (aZombie->mZombieHeight != ZombieHeight::HEIGHT_ZOMBIE_NORMAL)
            continue;

        aZombie->mPosX = std::min(aZombie->mPosX + 90.0f, (float)BOARD_WIDTH - 20.0f);
    }
}

const char* PlantFood_AlmanacText(SeedType theSeedType)
{
    switch (theSeedType)
    {
    case SeedType::SEED_PEASHOOTER:     return "rapid-fires peas";
    case SeedType::SEED_SUNFLOWER:      return "makes 150 sun";
    case SeedType::SEED_CHERRYBOMB:     return "a giant 5x5 explosion";
    case SeedType::SEED_WALLNUT:        return "armor that doubles its health";
    case SeedType::SEED_POTATOMINE:     return "arms at once, plants 2 more armed mines, bigger blast";
    case SeedType::SEED_SNOWPEA:        return "freezes its lane and rapid-fires";
    case SeedType::SEED_CHOMPER:        return "swallows the 3 closest zombies";
    case SeedType::SEED_REPEATER:       return "rapid-fires two streams of peas";
    case SeedType::SEED_PUFFSHROOM:     return "every Puff-shroom sprays spores";
    case SeedType::SEED_SUNSHROOM:      return "grows up and makes 225 sun";
    case SeedType::SEED_FUMESHROOM:     return "huge fume blasts";
    case SeedType::SEED_GRAVEBUSTER:    return "eats every grave in its lane";
    case SeedType::SEED_HYPNOSHROOM:    return "the zombie that eats it becomes a hypnotized Gargantuar";
    case SeedType::SEED_SCAREDYSHROOM:  return "rapid-fires spores";
    case SeedType::SEED_ICESHROOM:      return "icicles freeze 4 zombies, then a deep freeze";
    case SeedType::SEED_DOOMSHROOM:     return "blasts the whole lawn with no crater";
    case SeedType::SEED_LILYPAD:        return "four new Lily Pads in a cross";
    case SeedType::SEED_SQUASH:         return "smashes the two strongest zombies";
    case SeedType::SEED_THREEPEATER:    return "rapid-fires in three lanes";
    case SeedType::SEED_TANGLEKELP:     return "drags 4 random zombies under";
    case SeedType::SEED_JALAPENO:       return "burns three lanes";
    case SeedType::SEED_SPIKEWEED:      return "pulls zombies in and spikes them";
    case SeedType::SEED_TORCHWOOD:      return "blue fire: triple damage for the rest of its life";
    case SeedType::SEED_TALLNUT:        return "armor that doubles its health";
    case SeedType::SEED_SEASHROOM:      return "copies itself and every Sea-shroom fires";
    case SeedType::SEED_PLANTERN:       return "stuns zombies around it and clears the fog";
    case SeedType::SEED_CACTUS:         return "electric spikes: double damage for good";
    case SeedType::SEED_BLOVER:         return "a hurricane";
    case SeedType::SEED_SPLITPEA:       return "rapid-fires both ways";
    case SeedType::SEED_STARFRUIT:      return "rapid-fires stars";
    case SeedType::SEED_PUMPKINSHELL:   return "armor, and the plant inside gets Plant Food too";
    case SeedType::SEED_MAGNETSHROOM:   return "pulls the metal off every zombie";
    case SeedType::SEED_CABBAGEPULT:    return "lobs at every zombie on screen";
    case SeedType::SEED_FLOWERPOT:
    case SeedType::SEED_SKY_POT:        return "four new Flower Pots in a cross";
    case SeedType::SEED_KERNELPULT:     return "butters every zombie, then lobs at all of them";
    case SeedType::SEED_INSTANT_COFFEE: return "wakes up every mushroom";
    case SeedType::SEED_GARLIC:         return "gas that stuns and pushes zombies into other lanes";
    case SeedType::SEED_UMBRELLA:       return "heals the plants around it";
    case SeedType::SEED_MARIGOLD:       return "drops 3 gold coins";
    case SeedType::SEED_MELONPULT:      return "lobs at every zombie on screen";
    case SeedType::SEED_GATLINGPEA:
    case SeedType::SEED_MEGA_GATLING:   return "a storm of peas that changes with his fusion";
    case SeedType::SEED_TWINSUNFLOWER:  return "makes 250 sun";
    case SeedType::SEED_GLOOMSHROOM:    return "huge fume blasts";
    case SeedType::SEED_CATTAIL:        return "spikes every zombie on screen";
    case SeedType::SEED_WINTERMELON:    return "chills every zombie and lobs at all of them";
    case SeedType::SEED_GOLD_MAGNET:    return "collects every coin on the lawn";
    case SeedType::SEED_SPIKEROCK:      return "pulls zombies in and spikes them";
    case SeedType::SEED_COBCANNON:      return "reloads at once and fires three cobs";
    case SeedType::SEED_IMITATER:       return "the plant it turns into gets Plant Food";
    case SeedType::SEED_MACADAMIA:      return "a huge health shield";
    case SeedType::SEED_HURRIKALE:      return "blows back every lane";
    case SeedType::SEED_SKYSHOOTER:     return "rapid-fires peas";
    case SeedType::SEED_SPINAPPLE:      return "armor that doubles its health";
    case SeedType::SEED_MOON_BEAN:      return "a moonburst that hits hard and drops sun";
    case SeedType::SEED_MEGA_DOOM:      return "grows him to full size at once";
    case SeedType::SEED_MEGA_THREEPEATER: return "rapid-fires in three lanes";
    case SeedType::SEED_PRIMAL_SUNFLOWER: return "makes 150 sun";
    case SeedType::SEED_PRIMAL_PEASHOOTER: return "rapid-fires heavy peas that knock zombies back";
    case SeedType::SEED_PRIMAL_POTATOMINE: return "arms at once, plants 2 more armed mines, bigger blast";
    case SeedType::SEED_PERFUME_SHROOM: return "goes off as soon as it is planted";
    case SeedType::SEED_MEGA_CHOMPER: return "swallows the 3 closest zombies";
    case SeedType::SEED_SOLAR_PEA:          return "6000 damage to all zombies; five plants get fire patches";  // PvZ 1.5
    case SeedType::SEED_LUNAR_SHROOM:       return "mini moon crashes for 3350 damage, leaves a crater";        // PvZ 1.5
    case SeedType::SEED_MIRROR_PEA:         return "fills every lane with glass shards";                        // PvZ 1.5
    case SeedType::SEED_BLACKBERRY_CANNON:  return "fires a huge volley of berries at all zombies";             // PvZ 1.5
    default:                            return nullptr;
    }
}

bool PlantFood_Apply(Plant* thePlant, bool theFromBoost)
{
    if (!PlantFood_CanApply(thePlant))
        return false;

    LawnApp* aApp = thePlant->mApp;
    Board* aBoard = thePlant->mBoard;

    if (thePlant->mIsAsleep && !Cheats_NoPlantFoodWakeUp())   // except in the Sleep Deprived challenge
    {
        // Plant Food is a better cup of coffee.
        thePlant->SetSleeping(false);
        thePlant->mWakeUpCounter = 0;
    }

    HealToFull(thePlant);
    thePlant->mPlantFoodTimer = 0;
    thePlant->mPlantFoodCountdown = PF_GLOW_INSTANT;

    aApp->PlaySample(SOUND_PLANTGROW);
    aApp->AddPvzpParticle(thePlant->mX + 40, thePlant->mY + 40, (int)RenderLayer::RENDER_LAYER_TOP, ParticleEffect::PARTICLE_PRESENT_PICKUP);
    (void)theFromBoost;

    switch (thePlant->mSeedType)
    {
    // ---- Rapid fire shooters (PvZ2) --------------------------------------------------
    case SeedType::SEED_PEASHOOTER:
    case SeedType::SEED_SKYSHOOTER:
    case SeedType::SEED_LEFTPEATER:
    case SeedType::SEED_REPEATER:
    case SeedType::SEED_THREEPEATER:
    case SeedType::SEED_SPLITPEA:
    case SeedType::SEED_GATLINGPEA:
    case SeedType::SEED_SCAREDYSHROOM:
    case SeedType::SEED_STARFRUIT:
        thePlant->mPlantFoodCountdown = 300;
        if (thePlant->mMegaGatling && thePlant->mMegaFusion == SeedType::SEED_SNOWPEA)
            FreezeRow(thePlant, thePlant->mRow);   // PvZ 1.5: a Snow Pea fusion freezes his lane first
        break;

    case SeedType::SEED_SEASHROOM:
        // PvZ2: clones itself onto nearby water and every Sea-shroom fires
        SpawnBonusPlants(thePlant, SeedType::SEED_SEASHROOM, 1, false);
        BarrageAll(thePlant, SeedType::SEED_SEASHROOM, 300);
        break;

    case SeedType::SEED_CACTUS:
        // PvZ2: electrified spikes (double damage) for the rest of the level
        thePlant->mPlantFoodPowered = true;
        break;

    case SeedType::SEED_SNOWPEA:
        FreezeRow(thePlant, thePlant->mRow);
        thePlant->mPlantFoodCountdown = 300;
        break;

    case SeedType::SEED_PUFFSHROOM:
        // PvZ2: every Puff-shroom on the lawn lets loose a stream of spores
        BarrageAll(thePlant, SeedType::SEED_PUFFSHROOM, 300);
        break;

    case SeedType::SEED_FUMESHROOM:
    case SeedType::SEED_GLOOMSHROOM:
        thePlant->mPlantFoodCountdown = 300;
        break;

    case SeedType::SEED_CATTAIL:
        thePlant->mPlantFoodCountdown = 200;
        break;

    // ---- Lobbers (PvZ2: hit every zombie on screen) ----------------------------------
    case SeedType::SEED_CABBAGEPULT:
    case SeedType::SEED_KERNELPULT:
    case SeedType::SEED_MELONPULT:
        thePlant->mPlantFoodCountdown = 150;
        break;

    // ---- PvZ 1.5 plants -----------------------------------------------------------------
    case SeedType::SEED_ICEBERG_LETTUCE:
    {
        // PvZ2 Iceberg Lettuce: freezes every zombie on screen, then the lettuce barrage
        Zombie* aTargets[PF_MAX_VOLLEY_TARGETS];
        int aCount = GatherTargets(aBoard, aTargets, PF_MAX_VOLLEY_TARGETS, thePlant->GetDamageRangeFlags(PlantWeapon::WEAPON_PRIMARY));
        for (int i = 0; i < aCount; i++)
            aTargets[i]->HitIceTrap();
        aApp->PlayFoley(FoleyType::FOLEY_FROZEN);
        thePlant->mPlantFoodCountdown = 150;
        break;
    }

    case SeedType::SEED_MINT_APPEASE: case SeedType::SEED_MINT_ENLIGHTEN: case SeedType::SEED_MINT_BOMBARD:
    case SeedType::SEED_MINT_REINFORCE: case SeedType::SEED_MINT_WINTER: case SeedType::SEED_MINT_ENFORCE:
    case SeedType::SEED_MINT_AIL: case SeedType::SEED_MINT_CONTAIN: case SeedType::SEED_MINT_ENCHANT:
    case SeedType::SEED_MINT_SPEAR: case SeedType::SEED_MINT_PEPPER: case SeedType::SEED_MINT_ARMA:
    {
        // Power Mint + Plant Food: every plant of its family gets Plant Food too, and the boost lasts twice as long
        PlantFamily aFamily = Family_OfMint(thePlant->mSeedType);
        Family_ExtendBoost(aBoard, aFamily, 4000);
        std::vector<Plant*> aFamilyPlants;
        for (Plant* aPlant : aBoard->mPlants)
        {
            if (aPlant != thePlant && !aPlant->mDead && Family_Of(aPlant->mSeedType) == aFamily)
                aFamilyPlants.push_back(aPlant);
        }
        for (Plant* aPlant : aFamilyPlants)
            PlantFood_Apply(aPlant, true);
        break;
    }

    case SeedType::SEED_WINTERMELON:
    {
        for (Zombie* aZombie : aBoard->mZombies)
        {
            if (aZombie->mDead) continue;
            if (IsEnemyOnScreen(aZombie))
                aZombie->ApplyChill(false);
        }
        thePlant->mPlantFoodCountdown = 150;
        break;
    }

    // ---- Sun & money ------------------------------------------------------------------
    case SeedType::SEED_SUNFLOWER:
        SpawnSun(thePlant, CoinType::COIN_LARGESUN, 3);       // 150 sun
        break;

    case SeedType::SEED_TWINSUNFLOWER:
        SpawnSun(thePlant, CoinType::COIN_LARGESUN, 5);       // 250 sun
        break;

    case SeedType::SEED_SUNSHROOM:
        if (thePlant->mState == PlantState::STATE_SUNSHROOM_SMALL)
            thePlant->mStateCountdown = 0;                     // grow up now
        SpawnSun(thePlant, CoinType::COIN_LARGESUN, 4);        // 225 sun, like PvZ2
        SpawnSun(thePlant, CoinType::COIN_SUN, 1);
        break;

    case SeedType::SEED_MARIGOLD:                              // custom: Golden Bloom
        for (int i = 0; i < 3; i++)
            aBoard->AddCoin(thePlant->mX + 10 + i * 20, thePlant->mY, CoinType::COIN_GOLD, CoinMotion::COIN_MOTION_COIN);
        aApp->PlayFoley(FoleyType::FOLEY_COIN);
        break;

    case SeedType::SEED_GOLD_MAGNET:                           // custom: Jackpot Pull
        CollectAllCoins(thePlant);
        break;

    // ---- Defense ----------------------------------------------------------------------
    case SeedType::SEED_WALLNUT:
    case SeedType::SEED_TALLNUT:
    case SeedType::SEED_SPINAPPLE:
        thePlant->mPlantHealth = thePlant->mPlantMaxHealth * 2;  // PvZ2 armor plating
        break;
    case SeedType::SEED_MACADAMIA:
        thePlant->mPlantHealth = thePlant->mPlantMaxHealth + 12000;   // PvZ 1.5: a HUGE health shield
        break;
    case SeedType::SEED_HURRIKALE:
        thePlant->mPlantFoodPowered = true;    // blows back every lane
        break;
    case SeedType::SEED_MEGA_DOOM:
        MegaDoom_GrowNow(thePlant);   // PvZ 1.5: full size at once (then he blows)
        break;
    case SeedType::SEED_MOON_BEAN:
        // PvZ 1.5: a big moonburst over the 3x3, and a little sun
        MoonBean_Pulse(thePlant, 300);
        thePlant->mLaunchCounter = MOON_BEAN_PULSE_TICKS;   // glows
        for (int i = 0; i < 2; i++)
            thePlant->mBoard->AddCoin(thePlant->mX, thePlant->mY, CoinType::COIN_SUN, CoinMotion::COIN_MOTION_FROM_PLANT);
        break;

    case SeedType::SEED_PUMPKINSHELL:
    {
        thePlant->mPlantHealth = thePlant->mPlantMaxHealth * 2;  // PvZ2 armor shell...
        for (Plant* aInside : aBoard->mPlants)                   // ...and the plant inside gets Plant Food too
        {
            if (aInside->mDead || aInside == thePlant || aInside->mPlantCol != thePlant->mPlantCol || aInside->mRow != thePlant->mRow)
                continue;
            if (aInside->mSeedType == SeedType::SEED_LILYPAD || aInside->mSeedType == SeedType::SEED_FLOWERPOT || aInside->mSeedType == SeedType::SEED_PUMPKINSHELL)
                continue;
            PlantFood_Apply(aInside, false);
        }
        break;
    }

    case SeedType::SEED_GARLIC:
        GarlicGas(thePlant);                                    // PvZ2: stun, push back, change lanes
        break;

    case SeedType::SEED_UMBRELLA:                               // custom: Big Top
        HealAround(thePlant);
        thePlant->mPlantFoodCountdown = 1500;
        break;

    case SeedType::SEED_SPIKEWEED:
    case SeedType::SEED_SPIKEROCK:
        thePlant->mPlantFoodCountdown = 450;   // PvZ2: 4.5 seconds of spikes, pulling the lane in
        break;

    // ---- Attack specials --------------------------------------------------------------
    case SeedType::SEED_CHOMPER:
        ChompAhead(thePlant);
        break;

    case SeedType::SEED_POTATOMINE:
        if (thePlant->mState == PlantState::STATE_NOTREADY)
            thePlant->mStateCountdown = 1;
        SpawnBonusPlants(thePlant, SeedType::SEED_POTATOMINE, 2, true);
        thePlant->mPlantFoodPowered = true;     // and its own blast is bigger
        break;

    case SeedType::SEED_TORCHWOOD:
        thePlant->mPlantFoodPowered = true;    // PvZ2: blue fire, triple damage peas, until it's eaten
        break;

    case SeedType::SEED_MAGNETSHROOM:
        StripAllMetal(thePlant);
        break;

    case SeedType::SEED_PLANTERN:
        if (aBoard->StageHasFog())
            aBoard->mFogBlownCountDown = std::max(aBoard->mFogBlownCountDown, 6000);
        PlanternFlash(thePlant);               // PvZ2 (China): stuns zombies in a 5x5 area
        break;

    case SeedType::SEED_FLOWERPOT:
        SpawnCross(thePlant, SeedType::SEED_FLOWERPOT);
        break;

    case SeedType::SEED_LILYPAD:
        SpawnCross(thePlant, SeedType::SEED_LILYPAD);   // PvZ2: four new Lily Pads in a cross
        break;

    case SeedType::SEED_GRAVEBUSTER:
        thePlant->mPlantFoodPowered = true;
        if (thePlant->mState == PlantState::STATE_GRAVEBUSTER_EATING)
            thePlant->mStateCountdown = std::min(thePlant->mStateCountdown, 30);
        break;

    case SeedType::SEED_COBCANNON:                              // custom: Triple Cob
        if (thePlant->mState == PlantState::STATE_COBCANNON_ARMING || thePlant->mState == PlantState::STATE_COBCANNON_LOADING)
        {
            thePlant->mState = PlantState::STATE_COBCANNON_READY;
            thePlant->PlayIdleAnim(12.0f);
        }
        thePlant->mPlantFoodPowered = true;
        break;

    // ---- Instant-use plants: Plant Food powers up their blast -------------------------
    case SeedType::SEED_ICESHROOM:
        IcicleVolley(thePlant);                // PvZ2: icicles hit four random zombies
        thePlant->mPlantFoodCountdown = 3000;
        break;

    case SeedType::SEED_SQUASH:
        SquashStrongest(thePlant);             // PvZ2: smashes the two strongest zombies first
        thePlant->mPlantFoodCountdown = 3000;
        break;

    case SeedType::SEED_TANGLEKELP:
        KelpPullRandom(thePlant);              // PvZ2: drags four random zombies under
        thePlant->mPlantFoodCountdown = 3000;
        break;

    case SeedType::SEED_CHERRYBOMB:
    case SeedType::SEED_JALAPENO:
    case SeedType::SEED_DOOMSHROOM:
    case SeedType::SEED_BLOVER:
    case SeedType::SEED_INSTANT_COFFEE:
    case SeedType::SEED_HYPNOSHROOM:
        thePlant->mPlantFoodPowered = true;
        thePlant->mPlantFoodCountdown = 3000;  // keep glowing until it goes off
        break;

    case SeedType::SEED_IMITATER:
        thePlant->mPlantFoodPending = true;    // handed to the plant it turns into
        thePlant->mPlantFoodCountdown = 3000;
        break;

    // PvZ 1.5: new plants
    case SeedType::SEED_SOLAR_PEA:          // 6000 damage to all zombies; 5 random plants get fire patches
    {
        unsigned int aRangeFlags = thePlant->GetDamageRangeFlags(PlantWeapon::WEAPON_PRIMARY);
        for (Zombie* aZombie : aBoard->mZombies)
        {
            if (!aZombie->mDead && IsEnemyOnScreen(aZombie) && aZombie->EffectedByDamage(aRangeFlags))
                aZombie->TakeDamage(6000, 0U);
        }
        // give 5 random plants a fire patch (mPlantFoodCountdown keeps the fire going)
        std::vector<Plant*> aCandidates;
        for (Plant* aP : aBoard->mPlants)
            if (!aP->mDead && aP != thePlant)
                aCandidates.push_back(aP);
        for (int i = 0; i < 5 && !aCandidates.empty(); i++)
        {
            int aIdx = Rand((int)aCandidates.size());
            Plant* aTarget = aCandidates[aIdx];
            aCandidates.erase(aCandidates.begin() + aIdx);
            GridItem* aCrater = aBoard->AddACrater(aTarget->mPlantCol, aTarget->mRow);
            aCrater->mGridItemCounter = 600;   // fire patch lasts 12 seconds
            aCrater->mSeedType = SeedType::SEED_SOLAR_PEA;
        }
        break;
    }

    case SeedType::SEED_LUNAR_SHROOM:       // mini moon crashes for 3350 damage, leaves a plus-shaped crater
    {
        unsigned int aRangeFlags = thePlant->GetDamageRangeFlags(PlantWeapon::WEAPON_PRIMARY);
        int aLunarX = thePlant->mX + thePlant->mWidth / 2;
        int aLunarY = thePlant->mY + thePlant->mHeight / 2;
        aBoard->KillAllZombiesInRadius(thePlant->mRow, aLunarX, aLunarY, 300, 3, true, aRangeFlags);
        // plus-shaped craters: center + 4 arms
        int aCol = thePlant->mPlantCol;
        int aRow = thePlant->mRow;
        int aCols[] = { aCol, aCol-1, aCol+1, aCol, aCol };
        int aRows[] = { aRow, aRow, aRow, aRow-1, aRow+1 };
        for (int i = 0; i < 5; i++)
        {
            if (aCols[i] >= 0 && aCols[i] < MAX_GRID_SIZE_X && aRows[i] >= 0 && aRows[i] < MAX_GRID_SIZE_Y)
                aBoard->AddACrater(aCols[i], aRows[i])->mGridItemCounter = 18000;
        }
        break;
    }

    case SeedType::SEED_MIRROR_PEA:         // fills every lane with glass shards
        for (int aRow = 0; aRow < MAX_GRID_SIZE_Y; aRow++)
            if (IsValidRow(aBoard, aRow))
                thePlant->Fire(nullptr, aRow, PlantWeapon::WEAPON_PRIMARY);
        break;

    case SeedType::SEED_BLACKBERRY_CANNON:  // huge volley of berries at all zombies
        thePlant->mPlantFoodCountdown = 300;
        break;

    default:
        break;
    }

    return true;
}

// =====================================================================================
//  Plants: timed effects
// =====================================================================================

static Projectile* gLastPlantFoodShot = nullptr;

static void FireAtAllZombies(Plant* thePlant, PlantWeapon theWeapon)
{
    Zombie* aTargets[PF_MAX_VOLLEY_TARGETS];
    int aCount = GatherTargets(thePlant->mBoard, aTargets, PF_MAX_VOLLEY_TARGETS, thePlant->GetDamageRangeFlags(theWeapon));
    for (int i = 0; i < aCount; i++)
    {
        gLastPlantFoodShot = nullptr;
        thePlant->Fire(aTargets[i], aTargets[i]->mRow, theWeapon);

        Projectile* aShot = gLastPlantFoodShot;
        if (aShot && aShot->mMotionType == ProjectileMotion::MOTION_LOBBED && aTargets[i]->mRow != thePlant->mRow)
        {
            // Plant::Fire aims a lob by height only, which overshoots zombies in higher lanes.
            // Move the shot across lanes instead, so it lands like a same-lane lob.
            float aLaneOffset = (float)(thePlant->mBoard->GridToPixelY(thePlant->mPlantCol, aTargets[i]->mRow) -
                thePlant->mBoard->GridToPixelY(thePlant->mPlantCol, thePlant->mRow));
            aShot->mVelY = aLaneOffset / 120.0f;
            aShot->mVelZ -= aLaneOffset / 120.0f;
            aShot->mShadowY += aLaneOffset;
        }
    }
    gLastPlantFoodShot = nullptr;
}

static void FumeBlast(Plant* thePlant)
{
    unsigned int aRangeFlags = thePlant->GetDamageRangeFlags(PlantWeapon::WEAPON_PRIMARY);
    bool aGloom = thePlant->mSeedType == SeedType::SEED_GLOOMSHROOM;
    for (Zombie* aZombie : thePlant->mBoard->mZombies)
    {
        if (aZombie->mDead) continue;
        if (!IsEnemyOnScreen(aZombie) || !aZombie->EffectedByDamage(aRangeFlags))
            continue;

        Rect aRect = aZombie->GetZombieRect();
        if (aGloom)
        {
            // Gloom: 5x5 around itself
            if (abs(aZombie->mRow - thePlant->mRow) > 2 || abs(aRect.mX + aRect.mWidth / 2 - (thePlant->mX + 40)) > 200)
                continue;
        }
        else
        {
            // Fume: the entire lane ahead
            if (aZombie->mRow != thePlant->mRow || aRect.mX + aRect.mWidth < thePlant->mX)
                continue;
        }
        aZombie->TakeDamage(40, 2U);
    }

    int aRenderPosition = Board::MakeRenderOrder(RenderLayer::RENDER_LAYER_PARTICLE, thePlant->mRow, 0);
    if (aGloom)
    {
        thePlant->mApp->AddPvzpParticle(thePlant->mX + 40, thePlant->mY + 40, aRenderPosition, ParticleEffect::PARTICLE_GLOOMCLOUD);
    }
    else
    {
        for (int aX = thePlant->mX + 85; aX < BOARD_WIDTH; aX += 240)
        {
            thePlant->mApp->AddPvzpParticle(aX, thePlant->mY + 31, aRenderPosition, ParticleEffect::PARTICLE_FUMECLOUD);
        }
        thePlant->mApp->PlayFoley(FoleyType::FOLEY_FUME);
    }
}

void PlantFood_UpdatePlant(Plant* thePlant)
{
    if (thePlant->mPlantFoodCountdown <= 0)
        return;

    thePlant->mPlantFoodCountdown--;
    int aTick = thePlant->mPlantFoodTimer++;

    switch (thePlant->mSeedType)
    {
    case SeedType::SEED_PEASHOOTER:
    case SeedType::SEED_SKYSHOOTER:
    case SeedType::SEED_LEFTPEATER:
    case SeedType::SEED_SNOWPEA:
        if (aTick % 5 == 0)
            thePlant->Fire(nullptr, thePlant->mRow, PlantWeapon::WEAPON_PRIMARY);
        break;

    case SeedType::SEED_REPEATER:
        if (aTick % 5 == 0)
            thePlant->Fire(nullptr, thePlant->mRow, PlantWeapon::WEAPON_PRIMARY);
        if (aTick % 5 == 2)
            thePlant->Fire(nullptr, thePlant->mRow, PlantWeapon::WEAPON_PRIMARY);
        break;

    case SeedType::SEED_GATLINGPEA:
        if (MegaGatling_PlantFoodTick(thePlant, aTick))
            break;   // PvZ 1.5: a Mega Gatling's storm follows his fusion
        if (aTick % 3 == 0)
            thePlant->Fire(nullptr, thePlant->mRow, PlantWeapon::WEAPON_PRIMARY);
        break;

    case SeedType::SEED_THREEPEATER:
        if (aTick % 6 == 0)
        {
            for (int aRow = thePlant->mRow - 1; aRow <= thePlant->mRow + 1; aRow++)
            {
                if (IsValidRow(thePlant->mBoard, aRow))
                    thePlant->Fire(nullptr, aRow, PlantWeapon::WEAPON_PRIMARY);
            }
        }
        break;

    case SeedType::SEED_SPLITPEA:
        if (aTick % 5 == 0)
        {
            thePlant->Fire(nullptr, thePlant->mRow, PlantWeapon::WEAPON_PRIMARY);
            thePlant->Fire(nullptr, thePlant->mRow, PlantWeapon::WEAPON_SECONDARY);
        }
        break;

    case SeedType::SEED_PUFFSHROOM:
    case SeedType::SEED_SEASHROOM:
    case SeedType::SEED_SCAREDYSHROOM:
        if (aTick % 6 == 0)
            thePlant->Fire(nullptr, thePlant->mRow, PlantWeapon::WEAPON_PRIMARY);
        break;

    case SeedType::SEED_STARFRUIT:
        if (aTick % 10 == 0)
            thePlant->StarFruitFire();
        break;

    case SeedType::SEED_FUMESHROOM:
    case SeedType::SEED_GLOOMSHROOM:
        if (aTick % 20 == 0)
            FumeBlast(thePlant);
        break;

    case SeedType::SEED_CATTAIL:
        if (aTick % 25 == 0)
            FireAtAllZombies(thePlant, PlantWeapon::WEAPON_PRIMARY);
        break;

    case SeedType::SEED_CABBAGEPULT:
    case SeedType::SEED_ICEBERG_LETTUCE:
    case SeedType::SEED_MELONPULT:
    case SeedType::SEED_WINTERMELON:
        if (aTick == 0 || aTick == 50 || (aTick == 100 && (thePlant->mSeedType == SeedType::SEED_CABBAGEPULT || thePlant->mSeedType == SeedType::SEED_ICEBERG_LETTUCE)))
            FireAtAllZombies(thePlant, PlantWeapon::WEAPON_PRIMARY);
        break;

    case SeedType::SEED_KERNELPULT:
        if (aTick == 0)
            FireAtAllZombies(thePlant, PlantWeapon::WEAPON_SECONDARY);   // butter everyone
        else if (aTick == 50 || aTick == 100)
            FireAtAllZombies(thePlant, PlantWeapon::WEAPON_PRIMARY);
        break;

    case SeedType::SEED_SPIKEWEED:
    case SeedType::SEED_SPIKEROCK:
        PullOntoSpikes(thePlant);
        if (aTick % 25 == 0)
            SpikeRow(thePlant, thePlant->mRow, 40);
        break;

    // PvZ 1.5: new plants
    case SeedType::SEED_BLACKBERRY_CANNON:  // huge volley: fire at all zombies every 15 ticks for 300 ticks
        if (aTick % 15 == 0)
            FireAtAllZombies(thePlant, PlantWeapon::WEAPON_PRIMARY);
        break;

    default:
        break;
    }
}

bool PlantFood_GetPlantGlow(Plant* thePlant, Color& theColor)
{
    if (thePlant->mApp->mGameMode == GameMode::GAMEMODE_CHALLENGE_ZEN_GARDEN)
    {
        if (thePlant->mPottedPlantIndex == -1)
            return false;

        PottedPlant* aPottedPlant = thePlant->mApp->mZenGarden->PottedPlantFromIndex(thePlant->mPottedPlantIndex);
        if (!PlantFood_IsPottedPlantFertilized(aPottedPlant))
            return false;

        int aGreen = PvzpAnimateCurve(0, 99, thePlant->mBoard->mMainCounter % 100, 20, 70, PvzpCurves::CURVE_BOUNCE);
        theColor = Color(0, aGreen, 0, 255);
        return true;
    }

    if (thePlant->mPlantFoodCountdown <= 0 || thePlant->mBoard == nullptr)
        return false;

    int aGreen = PvzpAnimateCurve(0, 29, thePlant->mBoard->mMainCounter % 30, 90, 200, PvzpCurves::CURVE_BOUNCE);
    theColor = Color(aGreen / 3, aGreen, aGreen / 5, 255);
    return true;
}

// =====================================================================================
//  Plants: powered instant effects
// =====================================================================================

void PlantFood_AfterSpecial(Plant* thePlant)
{
    if (!thePlant->mPlantFoodPowered)
        return;

    Board* aBoard = thePlant->mBoard;
    LawnApp* aApp = thePlant->mApp;
    int aPosX = thePlant->mX + thePlant->mWidth / 2;
    int aPosY = thePlant->mY + thePlant->mHeight / 2;
    int aRangeFlags = thePlant->GetDamageRangeFlags(PlantWeapon::WEAPON_PRIMARY);
    bool aConsumed = true;

    switch (thePlant->mSeedType)
    {
    case SeedType::SEED_CHERRYBOMB:                 // 5x5 Mega Blast
        aBoard->KillAllZombiesInRadius(thePlant->mRow, aPosX, aPosY, 200, 2, true, aRangeFlags);
        aApp->AddPvzpParticle(aPosX - 60, aPosY - 40, (int)RenderLayer::RENDER_LAYER_TOP, ParticleEffect::PARTICLE_POWIE);
        aApp->AddPvzpParticle(aPosX + 60, aPosY + 40, (int)RenderLayer::RENDER_LAYER_TOP, ParticleEffect::PARTICLE_POWIE);
        aBoard->ShakeBoard(5, -6);
        break;

    case SeedType::SEED_JALAPENO:                   // burns three lanes
        for (int aRow = thePlant->mRow - 1; aRow <= thePlant->mRow + 1; aRow += 2)
        {
            if (IsValidRow(aBoard, aRow))
            {
                aBoard->DoFwoosh(aRow);
                thePlant->BurnRow(aRow);
                aBoard->mIceTimer[aRow] = 20;
            }
        }
        break;

    case SeedType::SEED_ICESHROOM:                  // Deep Freeze
    {
        for (Zombie* aZombie : aBoard->mZombies)
        {
            if (aZombie->mDead) continue;
            if (!IsEnemyOnScreen(aZombie))
                continue;
            if (aZombie->mIceTrapCounter > 0)
                aZombie->mIceTrapCounter *= 2;
            aZombie->TakeDamage(80, 0U);
        }
        aBoard->mIceTrapCounter *= 2;
        break;
    }

    case SeedType::SEED_DOOMSHROOM:                 // whole-lawn blast, no crater
    {
        aBoard->KillAllZombiesInRadius(thePlant->mRow, aPosX, aPosY, 500, 5, true, aRangeFlags);
        for (GridItem* aGridItem : aBoard->mGridItems)
        {
            if (aGridItem->mDead) continue;
            if (aGridItem->mGridItemType == GridItemType::GRIDITEM_CRATER && aGridItem->mGridX == thePlant->mPlantCol && aGridItem->mGridY == thePlant->mRow)
            {
                aGridItem->GridItemDie();
            }
        }
        break;
    }

    case SeedType::SEED_POTATOMINE:                 // bigger kaboom
        aBoard->KillAllZombiesInRadius(thePlant->mRow, aPosX, aPosY, 130, 0, false, aRangeFlags);
        break;

    case SeedType::SEED_BLOVER:                     // Hurricane
        PushZombiesBack(thePlant);
        if (aBoard->StageHasFog())
            aBoard->mFogBlownCountDown = std::max(aBoard->mFogBlownCountDown, 6000);
        break;

    case SeedType::SEED_INSTANT_COFFEE:             // Espresso: wakes every mushroom
    {
        for (Plant* aPlant : aBoard->mPlants)
        {
            if (aPlant->mDead) continue;
            if (aPlant->mIsAsleep && aPlant->mWakeUpCounter == 0)
                aPlant->mWakeUpCounter = 100;
        }
        break;
    }

    default:
        aConsumed = false;   // powered effect is used elsewhere (squash, tangle kelp, ...)
        break;
    }

    if (aConsumed)
    {
        // One blast per Plant Food: some specials (Blover) can be triggered more than once.
        thePlant->mPlantFoodPowered = false;
        thePlant->mPlantFoodCountdown = std::min(thePlant->mPlantFoodCountdown, PF_GLOW_INSTANT);
    }
}

void PlantFood_OnPlantAdded(Board* theBoard, Plant* thePlant, SeedType theSeedType, SeedType theImitaterType)
{
    if (thePlant == nullptr || !PlantFood_IsActiveOnBoard(theBoard) || !BoostsActiveNow(theBoard->mApp))
        return;
    if (theImitaterType == SeedType::SEED_IMITATER)
        return;  // an Imitater finishing its morph; handled in PlantFood_OnImitaterMorph

    PlayerInfo* aPlayer = theBoard->mApp->mPlayerInfo;
    if (theSeedType == SeedType::SEED_IMITATER)
    {
        if (PlantFood_IsBoosted(aPlayer, theImitaterType) || PlantFood_IsBoosted(aPlayer, SeedType::SEED_IMITATER))
        {
            thePlant->mPlantFoodPending = true;
            thePlant->mPlantFoodCountdown = 3000;
        }
        return;
    }

    if (PlantFood_IsBoosted(aPlayer, theSeedType))
    {
        PlantFood_Apply(thePlant, true);
    }
}

void PlantFood_OnImitaterMorph(Plant* theImitater, Plant* theNewPlant)
{
    if (theNewPlant == nullptr || !(theImitater->mPlantFoodPending || theImitater->mPlantFoodPowered))
        return;

    PlantFood_Apply(theNewPlant, true);
}

void PlantFood_OnTanglekelpFinish(Plant* thePlant)
{
    if (!thePlant->mPlantFoodPowered)
        return;

    // Grabs everything near it, not just one zombie.
    for (Zombie* aZombie : thePlant->mBoard->mZombies)
    {
        if (aZombie->mDead) continue;
        if (aZombie->mRow != thePlant->mRow || !IsEnemyOnScreen(aZombie) || aZombie->IsFlying())
            continue;

        Rect aRect = aZombie->GetZombieRect();
        if (abs(aRect.mX + aRect.mWidth / 2 - (thePlant->mX + 40)) > 170)
            continue;

        if (IsGargantuarOrBoss(aZombie))
            aZombie->TakeDamage(1800, 0U);
        else
            aZombie->DieWithLoot();
    }
}

void PlantFood_OnGraveBusterFinish(Plant* thePlant)
{
    if (!thePlant->mPlantFoodPowered)
        return;

    // Eats every grave in its lane.
    for (GridItem* aGridItem : thePlant->mBoard->mGridItems)
    {
        if (aGridItem->mDead) continue;
        if (aGridItem->mGridItemType == GridItemType::GRIDITEM_GRAVESTONE && aGridItem->mGridY == thePlant->mRow)
        {
            int aX = thePlant->mBoard->GridToPixelX(aGridItem->mGridX, aGridItem->mGridY);
            int aY = thePlant->mBoard->GridToPixelY(aGridItem->mGridX, aGridItem->mGridY);
            thePlant->mApp->AddPvzpParticle(aX + 40, aY + 40, (int)RenderLayer::RENDER_LAYER_TOP, ParticleEffect::PARTICLE_GRAVE_BUSTER_DIE);
            aGridItem->GridItemDie();
            thePlant->mBoard->mGravesCleared++;
            thePlant->mBoard->DropLootPiece(aX + 40, aY, 12);
        }
    }
}

void PlantFood_OnSquashDamage(Plant* thePlant)
{
    if (!thePlant->mPlantFoodPowered)
        return;

    // Shockwave: crushes everything within a tile and a half either way.
    unsigned int aRangeFlags = thePlant->GetDamageRangeFlags(PlantWeapon::WEAPON_PRIMARY);
    for (Zombie* aZombie : thePlant->mBoard->mZombies)
    {
        if (aZombie->mDead) continue;
        if (aZombie->mRow != thePlant->mRow || !IsEnemyOnScreen(aZombie) || !aZombie->EffectedByDamage(aRangeFlags))
            continue;

        Rect aRect = aZombie->GetZombieRect();
        if (abs(aRect.mX + aRect.mWidth / 2 - (thePlant->mX + 40)) < 130)
        {
            aZombie->TakeDamage(1800, 18U);
        }
    }
    thePlant->mBoard->ShakeBoard(2, -3);
    thePlant->mPlantFoodPowered = false;
}

void PlantFood_OnFire(Plant* thePlant, Projectile* theProjectile)
{
    gLastPlantFoodShot = theProjectile;
    if (thePlant->mSeedType == SeedType::SEED_CACTUS && thePlant->mPlantFoodPowered && theProjectile)
        theProjectile->mDamageMult = 2;   // electrified spikes
    if (thePlant->mSeedType != SeedType::SEED_COBCANNON || !thePlant->mPlantFoodPowered || theProjectile == nullptr)
        return;

    thePlant->mPlantFoodPowered = false;
    for (int aOffset = -1; aOffset <= 1; aOffset += 2)
    {
        int aRow = theProjectile->mCobTargetRow + aOffset;
        if (!IsValidRow(thePlant->mBoard, aRow))
            continue;

        Projectile* aCob = thePlant->mBoard->AddProjectile(theProjectile->mPosX, theProjectile->mPosY, theProjectile->mRenderOrder, theProjectile->mRow, ProjectileType::PROJECTILE_COBBIG);
        aCob->mDamageRangeFlags = theProjectile->mDamageRangeFlags;
        aCob->mMotionType = ProjectileMotion::MOTION_LOBBED;
        aCob->mVelX = 0.001f;
        aCob->mVelY = 0.0f;
        aCob->mAccZ = 0.0f;
        aCob->mVelZ = -8.0f;
        aCob->mCobTargetX = theProjectile->mCobTargetX;
        aCob->mCobTargetRow = aRow;
    }
}

int PlantFood_UmbrellaRange(Plant* theUmbrella)
{
    return theUmbrella->mPlantFoodCountdown > 0 ? 2 : 1;
}

bool PlantFood_HasArmor(Plant* thePlant)
{
    SeedType aType = thePlant->mSeedType;
    return (aType == SeedType::SEED_WALLNUT || aType == SeedType::SEED_TALLNUT || aType == SeedType::SEED_PUMPKINSHELL || aType == SeedType::SEED_MACADAMIA ||
        aType == SeedType::SEED_SPINAPPLE) &&
        thePlant->IsInPlay() && thePlant->mPlantHealth > thePlant->mPlantMaxHealth;
}

void PlantFood_DrawArmor(Plant* thePlant, Graphics* g, float theOffsetX, float theOffsetY)
{
    if (!PlantFood_HasArmor(thePlant) || thePlant->mSeedType == SeedType::SEED_PUMPKINSHELL)
        return;   // Pumpkins only get the steel tint; a helmet would sit on the plant inside

    LoadPlantFoodImages();
    if (gPlantFoodArmorImage == nullptr)
        return;

    if (thePlant->mSeedType == SeedType::SEED_TALLNUT)
    {
        // Tall-nut is taller and a bit wider: same helmet, raised and stretched.
        PvzpDrawImageScaledF(g, gPlantFoodArmorImage, theOffsetX - 2.0f, theOffsetY - 44.0f, 1.05f, 1.15f);
    }
    else
    {
        PvzpDrawImageScaledF(g, gPlantFoodArmorImage, theOffsetX, theOffsetY - 2.0f, 1.0f, 1.0f);
    }
}

// =====================================================================================
//  Zen Garden
// =====================================================================================

bool PlantFood_IsPottedPlantFertilized(PottedPlant* thePottedPlant)
{
    return thePottedPlant && thePottedPlant->mFutureAttribute[0] == PLANTFOOD_FERTILIZED_MARK;
}

int PlantFood_GetSellBonus(PottedPlant* thePottedPlant)
{
    // +$5,000 on top of the normal full-size price.
    return PlantFood_IsPottedPlantFertilized(thePottedPlant) ? 500 : 0;
}

bool PlantFood_OnPottedPlantSold(LawnApp* theApp, PottedPlant* thePottedPlant)
{
    if (!PlantFood_IsPottedPlantFertilized(thePottedPlant))
        return false;

    PlayerInfo* aPlayer = theApp->mPlayerInfo;
    SeedType aSeedType = thePottedPlant->mSeedType;
    int aSold = PlantFood_GetSoldCount(aPlayer, aSeedType) + 1;
    SetSoldCount(aPlayer, aSeedType, aSold);
    return aSold == PLANTFOOD_SALES_TO_BOOST;
}

// =====================================================================================
//  Crazy Dave's store
// =====================================================================================

void PlantFood_DrawStoreIcon(LawnApp* theApp, Graphics* g, StoreItem theItem, int theX, int theY)
{
    if (theItem == STORE_ITEM_PLANT_FOOD_SLOT)
    {
        DrawPlantFoodIcon(g, theX + 25.0f, theY + 30.0f, 54.0f);
        int aNextSlots = std::min(PlantFood_GetMaxSlots(theApp) + 1, PLANTFOOD_BASE_SLOTS + PLANTFOOD_MAX_SLOT_UPGRADES);
        PvzpDrawString(g, std::format("{} SLOTS", aNextSlots), theX + 25, theY + 66, FONT_HOUSEOFTERROR16, Color::White, DS_ALIGN_CENTER);
    }
    else if (theItem == STORE_ITEM_PLANT_FOOD_FERTILIZER)
    {
        DrawFertilizerIcon(g, theX + 22.0f, theY + 30.0f, 64.0f);
        PvzpDrawString(g, "x1", theX + 56, theY + 62, FONT_HOUSEOFTERROR16, Color::White, DS_ALIGN_RIGHT);
    }
}

std::string PlantFood_GetStoreDaveText(LawnApp* theApp, StoreItem theItem)
{
    if (theItem == STORE_ITEM_PLANT_FOOD_SLOT)
    {
        return std::format("An extra PLANT FOOD slot! Right now you can only hold {} at a time. More slots means more POWER!",
            PlantFood_GetMaxSlots(theApp));
    }
    if (theItem == STORE_ITEM_PLANT_FOOD_FERTILIZER)
    {
        return "PLANT FOOD FERTILIZER! Use it in your Zen Garden to grow a plant to full size INSTANTLY. It sells for more, and if you sell 3 of the same kind, that plant gets BOOSTED!";
    }
    return "";
}

// =====================================================================================
//  Main menu badge
// =====================================================================================

void PlantFood_DrawMenuBadge(Graphics* g)
{
    // Main menu, in the sky at the top right above the tombstone: "PvZ 1.5: Second Helping / v1.x - made by Bubba"
    const int aX = 542, aY = 3, aW = 252, aH = 42;
    g->SetColor(Color(15, 40, 10, 200));
    g->FillRect(aX + 3, aY, aW - 6, aH);
    g->FillRect(aX, aY + 3, aW, aH - 6);
    g->SetColor(Color(140, 230, 90, 255));
    g->DrawRect(aX, aY, aW - 1, aH - 1);

    DrawPlantFoodIcon(g, aX + 24.0f, aY + aH / 2.0f, 36.0f);
    PvzpDrawString(g, PLANTFOOD_MOD_NAME, aX + 48, aY + 19, FONT_HOUSEOFTERROR16, Color(170, 255, 110), DS_ALIGN_LEFT);
    PvzpDrawString(g, std::format("v{} - made by {}", PLANTFOOD_MOD_VERSION, PLANTFOOD_MOD_AUTHOR), aX + 48, aY + 36, FONT_BRIANNETOD16, Color(255, 245, 200), DS_ALIGN_LEFT);
}

// Title screen: "1.5 / SECOND HELPING" banner hanging under the game logo.
void PlantFood_DrawTitleBanner(Graphics* g, int theCenterX, int theTopY)
{
    static Image* sBanner = nullptr;
    static bool sTried = false;
    if (!sTried)
    {
        sTried = true;
        sBanner = gLawnApp->GetImage("images/pvz15_banner");
    }

    if (sBanner)
    {
        g->DrawImage(sBanner, theCenterX - sBanner->GetWidth() / 2, theTopY);
    }
    else if (FONT_BRIANNETOD16)
    {
        // Fallback if the banner image is missing (only this font is loaded this early)
        PvzpDrawString(g, "1.5: SECOND HELPING", theCenterX, theTopY + 24, FONT_BRIANNETOD16, Color(255, 236, 90), DS_ALIGN_CENTER);
    }
}
