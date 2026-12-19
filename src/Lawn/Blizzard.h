#pragma once

// =====================================================================================
//  PvZ 1.5 Blizzard (Bubba, v2.20): the BLIZZARD weather of the Sandbox (and custom maps).
//   - Snow piles land on random tiles and grow (size 1 to 3). They melt when the weather
//     changes, and on a Torchwood's tile. Click a pile (empty hand) to shovel some away.
//   - A plant with snow on its tile is slowed: it only updates every other tick.
//   - A zombie walking over a pile picks up a snowball and throws it at the nearest plant
//     ahead of it in its lane (4 tiles). Where it lands, snow piles up on that plant.
//   - Plants can also be slowed for a while (icy blue): a hypnotized Snow Pea or Winter
//     Melon hitting a plant (Cheats_HitPlant) slows it like a zombie.
// =====================================================================================

class Board;
class Plant;
namespace Sexy { class Graphics; }

void    Blizzard_Reset();
void    Blizzard_Update(Board* theBoard);                     // every tick in Sandbox / custom maps
void    Blizzard_Draw(Board* theBoard, Sexy::Graphics* g);    // with the weather (over the zombies)
bool    Blizzard_MouseDown(Board* theBoard, int x, int y, int theClickCount);
bool    Blizzard_PlantSkipsTick(Plant* thePlant);             // Board::UpdateGameObjects: slowed plants skip every other tick
bool    Blizzard_PlantChilled(Plant* thePlant);               // icy blue tint
void    Blizzard_SlowPlant(Plant* thePlant, int theTicks);
void    Blizzard_PlantDied(Plant* thePlant);

// v2.21: snow layers (the TILES tab's SNOW tool) and the giant snowball
int     Blizzard_SnowAt(int theCol, int theRow);
bool    Blizzard_AddSnow(Board* theBoard, int theCol, int theRow, int theAmount, bool thePlaced);   // placed snow doesn't melt
void    Blizzard_ClearSnow(int theCol, int theRow);
void    Blizzard_MeltRow(Board* theBoard, int theRow);       // v2.35: a Jalapeno's fire melts all the snow in its lane
int     Blizzard_TakeSnow(Board* theBoard, int theCol, int theRow);   // scoops it all up, returns how much
class Reanimation;
// v2.22: Dr. Zomboss's own ice ball: becomes a giant snowball on snow, sprays snow at each plant it crushes. Returns the Y lift to draw it at.
float   Blizzard_BossIceBall(Board* theBoard, Reanimation* theBall, float theCenterX, int theCol, int theRow);
void    Blizzard_SnowSpray(Board* theBoard, float theX, float theY, int theCol, int theRow);   // 5 snowballs onto the tiles ahead
