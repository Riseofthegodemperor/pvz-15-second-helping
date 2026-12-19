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
bool            MegaGatling_PlantFoodTick(Plant* thePlant, int theTick); // his Plant Food storm, changed by the fusion
ProjectileType  MegaGatling_ProjectileType(Plant* thePlant, ProjectileType theType);
void            MegaGatling_OnFire(Plant* thePlant, Projectile* theProjectile, int theRow, PlantWeapon theWeapon);
void            MegaGatling_DrawBadge(Plant* thePlant, Sexy::Graphics* g, float theX, float theY);
bool            MegaGatling_Tint(Plant* thePlant, Sexy::Color& theColor, Sexy::Color& theAdditive);   // Snow Pea fusion look
int             MegaGatling_Count(Board* theBoard);
void            MegaGatling_TintHelmet(Reanimation* theReanim);
extern bool     gMegaGatlingTintCachedFrame;                           // ReanimationLawn: tint the helmet in packet pictures

// =====================================================================================
//  PvZ 1.5: Mega Threepeater (Danny's idea and picture)
//  Bought in the shop once every Extra Level is beaten, like the Mega Gatling. A Threepeater
//  whose top head shoots peas that knock zombies back, middle head shoots snow peas and
//  bottom head shoots fire peas. On the board it is a SEED_THREEPEATER with mMegaFusion set
//  to SEED_MEGA_THREEPEATER (so old saves still load). It's drawn with Danny's picture; the
//  Threepeater heads still run underneath to time the shots.
// =====================================================================================
bool            MegaThreepeater_Is(Plant* thePlant);
void            MegaThreepeater_Setup(Plant* thePlant);
ProjectileType  MegaThreepeater_ProjectileType(Plant* thePlant, ProjectileType theType, int theRow);
void            MegaThreepeater_OnFire(Plant* thePlant, Projectile* theProjectile, int theRow);
bool            MegaGatling_DrawPlantPicture(Plant* thePlant, Sexy::Graphics* g, float theX, float theY, const char* theArt);   // v2.26: a plant drawn as a still picture
bool            MegaThreepeater_DrawArt(Plant* thePlant, Sexy::Graphics* g, float theX, float theY);
bool            MegaThreepeater_DrawPicture(Sexy::Graphics* g, float theX, float theY);   // seed packet

#endif
