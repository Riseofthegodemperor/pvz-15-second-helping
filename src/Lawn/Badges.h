#pragma once

// =====================================================================================
//  PvZ 1.5 badges (v2.24): the mod's own achievements, listed under the vanilla ones on
//  the Achievements screen. Kept as bits 13.. of mPurchases[71] (every save slot is used;
//  the low bits of 71 are the air zombie / dinosaur / holiday flags).
// =====================================================================================

#include <cstdint>
#include <string>

class LawnApp;
namespace Sexy { class Graphics; }

enum BadgeId
{
    BADGE_SKY_HIGH,         // beat Sky City
    BADGE_DRAGON_SLAYER,    // beat Sky 5
    BADGE_SKY_GARDENER,     // the four sky plants
    BADGE_EXTINCTION,       // beat Dino Marsh
    BADGE_PRIMAL,           // beat all 5 Jurassic Marsh levels
    BADGE_WALL_WALKER,      // travel to the Great Wall
    BADGE_OX_TAMER,         // beat Great Wall 5
    BADGE_MEGA_COLLECTOR,   // all four Mega plants
    BADGE_SNOW_DAY,         // beat the Blizzard holiday special
    BADGE_HOLIDAY_SPIRIT,   // play in December
    BADGE_SNOWBALL,         // make a giant snowball (not in Sandbox)
    BADGE_MAPMAKER,         // save a custom map
    BADGE_ROAD_TESTED,      // beat a custom map
    BADGE_CHALLENGER,       // beat a More menu challenge
    BADGE_REBEL,            // beat Rebellion
    BADGE_POWER_SNACK,      // use Plant Food on a plant (not in Sandbox)
    BADGE_FUSION,           // fuse a peashooter onto the Mega Gatling Pea (not in Sandbox)
    NUM_BADGES
};

bool        Badges_Has(LawnApp* theApp, int theBadge);
// Earns a badge (saved at once). Unless quiet, a board being played shows "<name> Badge!".
bool        Badges_Give(LawnApp* theApp, int theBadge, bool theQuiet = false);
void        Badges_GiveAll(uint32_t& theSlot);                     // Full Unlock
void        Badges_Check(LawnApp* theApp);                         // badges that follow from the save (beaten levels, plants)
std::string Badges_OnChallengeWon(LawnApp* theApp, int theChallengeType);   // " New badge: X!" for the win dialog
void        Badges_Draw(Sexy::Graphics* g, LawnApp* theApp, int theTopY);   // the list on the Achievements screen
int         Badges_ListHeight();
