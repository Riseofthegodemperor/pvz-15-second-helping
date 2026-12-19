#pragma once

// =====================================================================================
//  PvZ 1.5: plant families, Power Mints and the two-page seed chooser
//
//  Families follow PvZ2's Power Mint families. Families with no PvZ1 plants (Conceal,
//  Fila) are left out. Planting a mint boosts its whole family for 20 seconds:
//  plants of that family act twice as fast and hit twice as hard (and walls heal).
// =====================================================================================

#include "../ConstEnums.h"
#include <cstdint>
#include <string>

class Board;
class Plant;
class Projectile;
class LawnApp;
namespace Sexy { class Graphics; class Color; }

enum PlantFamily
{
    FAMILY_NONE = 0,
    FAMILY_APPEASE,
    FAMILY_ENLIGHTEN,
    FAMILY_BOMBARD,
    FAMILY_REINFORCE,
    FAMILY_WINTER,
    FAMILY_ENFORCE,
    FAMILY_AIL,
    FAMILY_CONTAIN,
    FAMILY_ENCHANT,
    FAMILY_SPEAR,
    FAMILY_PEPPER,
    FAMILY_ARMA,
    NUM_FAMILIES
};

PlantFamily             Family_Of(SeedType theSeedType);
bool                    Family_IsMint(SeedType theSeedType);
PlantFamily             Family_OfMint(SeedType theMint);
const char*             Family_Name(PlantFamily theFamily);
Sexy::Color             Family_Color(PlantFamily theFamily);

// New plants: names, store items, availability
bool                    Family_IsNewPlant(SeedType theSeedType);
const char*             Family_NewPlantName(SeedType theSeedType);      // nullptr for original plants
StoreItem               Family_StoreItemForSeed(SeedType theSeedType);  // STORE_ITEM_INVALID if none
SeedType                Family_SeedForStoreItem(StoreItem theItem);     // SEED_NONE if none
std::string             Family_StoreDaveText(StoreItem theItem);
std::string             Family_AlmanacDescription(SeedType theSeedType);
bool                    Family_GetPlantTint(SeedType theSeedType, Sexy::Color& theColor);

// Seed chooser pages (only when the chooser shows all 6 rows)
constexpr int           CHOOSER_SLOTS_PER_PAGE = 48;
// theCompact: the 5-row early-game chooser (original 40 plants only, one page)
int                     Family_ChooserPageOf(SeedType theSeedType, bool theCompact);   // -1 if not in the chooser
int                     Family_ChooserSlotOf(SeedType theSeedType, bool theCompact);
SeedType                Family_SeedAtSlot(int thePage, int theSlot, bool theCompact);
int                     Family_ChooserPage();
void                    Family_SetChooserPage(int thePage, bool theCompact);
int                     Family_NumChooserPages(bool theCompact);
bool                    Family_OnChooserPage(SeedType theSeedType, bool theCompact);

// Mint gameplay
void                    Family_ResetBoard(Board* theBoard);
void                    Family_ExtendBoost(Board* theBoard, PlantFamily theFamily, int theTicks);
void                    Family_OnPlantAdded(Board* theBoard, Plant* thePlant);
void                    MoonBean_Pulse(Plant* thePlant, int theDamage);   // PvZ 1.5: hits the 3x3 around a Moon Bean
void                    GhostPepper_Blast(Plant* thePlant, int theDamage);   // PvZ 1.5 (v2.28): the 3x3 blast, then it's gone
void                    Family_UpdatePlant(Plant* thePlant);              // every tick, awake or not
bool                    Family_IsBoosted(Plant* thePlant);
void                    Family_OnFire(Plant* thePlant, Projectile* theProjectile);
bool                    Family_GetBoostGlow(Plant* thePlant, Sexy::Color& theColor);
