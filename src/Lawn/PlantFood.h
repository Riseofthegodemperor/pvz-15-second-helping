#pragma once

// =====================================================================================
//  Plant Food mod for re-plants-vs-zombies
//
//  - Plant Food bank (3 slots, +2 more from Crazy Dave) unlocks together with the shovel.
//  - Glowing green zombies drop Plant Food; click it to collect, drag it onto a plant.
//  - Every plant has a Plant Food ability (PvZ2 ones where the plant exists in PvZ2,
//    custom ones otherwise).
//  - Crazy Dave sells Plant Food Fertilizer for the Zen Garden: it instantly grows a
//    potted plant to full size and raises its sell price.
//  - Selling 3 Plant Food fertilized plants of a species makes that species Boosted:
//    it is always planted already Plant Fooded, like PvZ2 boosted plants.
// =====================================================================================

#include "../ConstEnums.h"
#include "../SexyAppFramework/Common.h"
#include <string>

class Board;
class Plant;
class Zombie;
class Projectile;
class LawnApp;
class PlayerInfo;
class PottedPlant;
namespace Sexy { class Graphics; class Color; }

#define PLANTFOOD_MOD_NAME              "PvZ 1.5: Second Helping"
#define PLANTFOOD_MOD_VERSION           "2.70"
#define PLANTFOOD_MOD_AUTHOR            "Bubba"

#define PLANTFOOD_BASE_SLOTS            3
#define PLANTFOOD_MAX_SLOT_UPGRADES     2
#define PLANTFOOD_MAX_PICKUPS           12
#define PLANTFOOD_SALES_TO_BOOST        3
#define PLANTFOOD_MAX_FERTILIZER        10
#define PLANTFOOD_FERTILIZED_MARK       0x50464650   // stored in PottedPlant::mFutureAttribute[0]
#define PLANTFOOD_SOLD_PURCHASE_INDEX   40           // PlayerInfo::mPurchases[40..46] hold packed sale counters

struct PlantFoodPickup
{
    bool                mActive;
    bool                mCollecting;
    float               mPosX;
    float               mPosY;
    float               mVelX;
    float               mVelY;
    float               mGroundY;
    float               mStartX;
    float               mStartY;
    int                 mAge;
    int                 mCollectCounter;
};

struct PlantFoodBoardState
{
    int                 mCount;
    int                 mBankFlashCounter;
    int                 mDeniedFlashCounter;
    int                 mTestRefillTimer;     // test builds only
    int                 mGlowQueue;           // glowing zombies earned by waves, not handed out yet
    int                 mGlowCooldown;        // ticks until the next glowing zombie may appear
    int                 mLastGlowRow;         // lane of the last glowing zombie
    PlantFoodPickup     mPickups[PLANTFOOD_MAX_PICKUPS];
};

// ---- Unlocks, slots, save data -------------------------------------------------------
bool                    PlantFood_IsUnlocked(LawnApp* theApp);
int                     PlantFood_GetMaxSlots(LawnApp* theApp);
bool                    PlantFood_IsActiveOnBoard(Board* theBoard);
int                     PlantFood_GetSoldCount(PlayerInfo* thePlayer, SeedType theSeedType);
bool                    PlantFood_IsBoosted(PlayerInfo* thePlayer, SeedType theSeedType);
void                    PlantFood_SetSoldCount(PlayerInfo* thePlayer, SeedType theSeedType, int theCount);
bool                    PlantFood_BoostsEnabled(PlayerInfo* thePlayer);
void                    PlantFood_SetBoostsEnabled(PlayerInfo* thePlayer, bool theEnabled);
int                     PlantFood_GetFertilizerCount(PlayerInfo* thePlayer);

// ---- Board lifecycle -----------------------------------------------------------------
void                    PlantFood_ResetBoard(Board* theBoard);
void                    PlantFood_UpdateBoard(Board* theBoard);
void                    PlantFood_DrawBank(Board* theBoard, Sexy::Graphics* g);
void                    PlantFood_DrawPickups(Board* theBoard, Sexy::Graphics* g);
void                    PlantFood_DrawZenButton(Board* theBoard, Sexy::Graphics* g);
void                    PlantFood_DrawCursor(Sexy::Graphics* g, CursorType theCursorType);
void                    PlantFood_DrawPacketBoost(Board* theBoard, Sexy::Graphics* g, float theOffsetX, SeedType theSeedType);
bool                    PlantFood_MouseDown(Board* theBoard, int x, int y, int theClickCount);
bool                    PlantFood_IsMouseOverClickable(Board* theBoard, int x, int y);
bool                    PlantFood_HotKey(Board* theBoard);   // F: pick up Plant Food

// ---- Zombies -------------------------------------------------------------------------
void                    PlantFood_OnWaveSpawned(Board* theBoard);
void                    PlantFood_OnZombieDropLoot(Zombie* theZombie);
bool                    PlantFood_GetZombieGlow(Zombie* theZombie, Sexy::Color& theColor);
void                    PlantFood_OnHypnoEaten(Zombie* theEater, bool thePowered);

// ---- Plants --------------------------------------------------------------------------
bool                    PlantFood_CanApply(Plant* thePlant);
bool                    PlantFood_Apply(Plant* thePlant, bool theFromBoost);
void                    PlantFood_UpdatePlant(Plant* thePlant);
bool                    PlantFood_GetPlantGlow(Plant* thePlant, Sexy::Color& theColor);
void                    PlantFood_AfterSpecial(Plant* thePlant);
void                    PlantFood_OnPlantAdded(Board* theBoard, Plant* thePlant, SeedType theSeedType, SeedType theImitaterType);
void                    PlantFood_OnImitaterMorph(Plant* theImitater, Plant* theNewPlant);
void                    PlantFood_OnTanglekelpFinish(Plant* thePlant);
void                    PlantFood_OnGraveBusterFinish(Plant* thePlant);
void                    PlantFood_OnSquashDamage(Plant* thePlant);
void                    PlantFood_OnFire(Plant* thePlant, Projectile* theProjectile);
int                     PlantFood_UmbrellaRange(Plant* theUmbrella);
bool                    PlantFood_HasArmor(Plant* thePlant);
void                    PlantFood_DrawArmor(Plant* thePlant, Sexy::Graphics* g, float theOffsetX, float theOffsetY);

// ---- Zen Garden ----------------------------------------------------------------------
bool                    PlantFood_IsPottedPlantFertilized(PottedPlant* thePottedPlant);
int                     PlantFood_GetSellBonus(PottedPlant* thePottedPlant);
bool                    PlantFood_OnPottedPlantSold(LawnApp* theApp, PottedPlant* thePottedPlant);
void                    PlantFood_DrawPottedPlantBadge(Sexy::Graphics* g, PottedPlant* thePottedPlant);

// ---- Main menu ------------------------------------------------------------------------
void                    PlantFood_DrawMenuBadge(Sexy::Graphics* g);
void                    PlantFood_DrawTitleBanner(Sexy::Graphics* g, int theCenterX, int theTopY);

// ---- Crazy Dave's store --------------------------------------------------------------
void                    PlantFood_DrawStoreIcon(LawnApp* theApp, Sexy::Graphics* g, StoreItem theItem, int theX, int theY);
std::string              PlantFood_GetStoreDaveText(LawnApp* theApp, StoreItem theItem);

const char*             PlantFood_AlmanacText(SeedType theSeedType);   // what Plant Food does, for the Almanac
#include "Cheats.h"
#include "Families.h"
