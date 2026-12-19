#ifndef __PRIMAL_H__
#define __PRIMAL_H__

// =====================================================================================
//  PvZ 1.5: the Jurassic Marsh plants (Danny's idea)
//
//  Won by beating the Jurassic Marsh levels in Extra Levels:
//    Level 1  Primal Sunflower    - makes big 50-sun suns
//    Level 2  Primal Peashooter   - heavy peas (double damage) that always knock zombies back
//    Level 3  Primal Potato Mine  - arms 3 times as fast, bigger blast, and a new Potato Mine
//                                   pops up where it blew
//    Level 4  Perfume-shroom      - when planted, hypnotizes every zombie and dinosaur in its lane
//                                   (hypnotized dinosaurs stampede down the lane, trampling zombies)
//    Level 5  Mega Chomper goes on sale in Crazy Dave's shop: chews 4 times as fast, and
//             bites the zombies he can't swallow (like Gargantuars) for 10 times the damage
//
//  On the board each one is its plain plant (Sunflower, Peashooter, ...) with mMegaFusion
//  set to its own seed type (like the Mega Threepeater), so saves keep it. The switch
//  happens at the top of Plant::PlantInitialize, so the Almanac shows it the same way.
// =====================================================================================

#include "../ConstEnums.h"

class Plant;
class Projectile;
namespace Sexy { class Color; }

SeedType        Primal_BaseSeed(SeedType theSeedType);              // SEED_NONE if it isn't one of them
bool            Primal_Is(const Plant* thePlant, SeedType theSpecial);
void            Primal_Setup(Plant* thePlant);                      // arming time
void            Primal_Planted(Plant* thePlant);                    // Board::AddPlant: the Perfume-shroom goes off
bool            Primal_Tint(const Plant* thePlant, Sexy::Color& theColor);
bool            Primal_SeedTint(SeedType theSeedType, Sexy::Color& theColor);
void            Primal_OnFire(Plant* thePlant, Projectile* theProjectile);
bool            Primal_BigSun(const Plant* thePlant);
int             Primal_ChomperDigestTime(const Plant* thePlant, int theNormal);
int             Primal_ChomperBiteDamage(const Plant* thePlant, int theNormal);
int             Primal_PotatoRadius(const Plant* thePlant, int theNormal);
void            Primal_PotatoBlown(Plant* thePlant);                // after it blew: a new Potato Mine
const char*     Primal_ToolTip(SeedType theSeedType);
ProjectileType  Cornucopia_PickShot(bool& theLettuce);              // v2.32: one random food for the Cornucopia-pult

#endif
