#ifndef __MEGADOOM_H__
#define __MEGADOOM_H__

// =====================================================================================
//  PvZ 1.5: Mega Doom-shroom (Bubba's idea and art)
//
//  Bought in Crazy Dave's shop once every Extra Level is beaten (same price as the Mega
//  Gatling Pea). He starts out small and grows through Bubba's 5 pictures. At the last
//  one (the cracked, glowing one) he explodes like a Doom-shroom, but he doesn't die: he
//  shrinks back to small and starts growing again. Each blast leaves a lava tile under him.
//    - Lava lasts twice as long as a crater, and only Mega Doom-shrooms can be planted on it.
//    - Puff-shroom spores (Puff, Sea and Scaredy-shroom) catch fire flying over lava.
//    - Plant Food grows him to full size at once.
//  He's a mushroom, so he sleeps in the day like a Doom-shroom (Coffee Bean wakes him).
//  Lava is a crater GridItem with mSeedType = SEED_MEGA_DOOM, so it's saved with the level.
// =====================================================================================

#include "../ConstEnums.h"

class Board;
class Plant;
class GridItem;
namespace Sexy { class Graphics; }

void        MegaDoom_Init(Plant* thePlant);                       // when planted
void        MegaDoom_Update(Plant* thePlant);                     // every tick while awake
void        MegaDoom_GrowNow(Plant* thePlant);                    // Plant Food
int         MegaDoom_Stage(Plant* thePlant);                      // 1 (small) to 5 (about to blow)
bool        MegaDoom_DrawArt(Plant* thePlant, Sexy::Graphics* g, float theX, float theY);
bool        MegaDoom_DrawStage(Sexy::Graphics* g, float theX, float theY, int theStage);   // seed packet, Almanac
bool        MegaDoom_IsLava(GridItem* theGridItem);
bool        MegaDoom_IsLavaAt(Board* theBoard, int theGridX, int theGridY);

#endif
