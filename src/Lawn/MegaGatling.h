#ifndef __MEGAGATLING_H__
#define __MEGAGATLING_H__

// =====================================================================================
//  PvZ 1.5: Mega Gatling Pea (Bubba's idea)
//
//  Bought in Crazy Dave's shop once every Extra Level (all of Sky City) is beaten.
//  A Gatling Pea with a black helmet that can be planted on its own. Now and then it
//  uses Plant Food by itself. Plant one other peashooter on it to fuse with it (one
//  fusion at a time; a new one replaces the old):
//    Snow Pea     - frozen peas that slow zombies
//    Repeater     - 6 peas a volley instead of 4
//    Threepeater  - every volley also fires into the lanes above and below
//    Split Pea    - every volley also fires a pea backwards
//    Gatling Pea  - 8 peas a volley instead of 4
//    Skyshooter   - some peas knock zombies back
//  On the board it is a SEED_GATLINGPEA with mMegaGatling set (like the Sky Pot).
// =====================================================================================

#include "../ConstEnums.h"

enum PlantWeapon : int32_t;
class Board;
class Plant;
class Projectile;
class Reanimation;
namespace Sexy { class Graphics; class Color; }

bool            MegaGatling_CanFuse(SeedType theSeedType);
Plant*          MegaGatling_FusionTarget(Board* theBoard, int theGridX, int theGridY, SeedType theSeedType);
void            MegaGatling_Setup(Plant* thePlant);                    // black helmet (and the Almanac/board look)
void            MegaGatling_Fuse(Plant* thePlant, SeedType theSeedType);
void            MegaGatling_Update(Plant* thePlant);                   // now and then: Plant Food by itself
void            MegaGatling_VolleyTick(Plant* thePlant);               // extra shots from its fusion
ProjectileType  MegaGatling_ProjectileType(Plant* thePlant, ProjectileType theType);
void            MegaGatling_OnFire(Plant* thePlant, Projectile* theProjectile, int theRow, PlantWeapon theWeapon);
void            MegaGatling_DrawBadge(Plant* thePlant, Sexy::Graphics* g, float theX, float theY);
bool            MegaGatling_Tint(Plant* thePlant, Sexy::Color& theColor, Sexy::Color& theAdditive);   // Snow Pea fusion look
int             MegaGatling_Count(Board* theBoard);
void            MegaGatling_TintHelmet(Reanimation* theReanim);
extern bool     gMegaGatlingTintCachedFrame;                           // ReanimationLawn: tint the helmet in packet pictures

#endif
