#pragma once

// =====================================================================================
//  PvZ 1.5 Sandbox tiles (Bubba): the TILES tab of the Sandbox seed bank paints the lawn
//  one tile at a time.
//   - Air:    open sky. Only flying plants (Skyshooter, Spinapple, Sky Pot, or anything in
//             a Sky Pot) go there, and zombies without a jetpack fall through it.
//   - Dirt:   bare dirt, nothing can be planted (like the unsodded rows of 1-1).
//   - Water:  a pool tile: Lily Pads, aquatic plants, swimming zombies.
//   - Fog:    a fog cloud over the tile (on top of whatever it is). Planterns and Torchwoods
//             clear it while they stand; a Blover blows placed fog away for good.
//   - Roof:   roof shingles: plants need a Flower Pot, no Spikeweeds.
//   - Grass:  plain lawn (v2.14). Plantable without a pot or Lily Pad, even on the Roof,
//             Sky or Wall maps, and zombies walk on it there instead of falling.
//   - Mining: a mining zone (on top of the tile). A zombie that walks in gets a 50/50 roll
//             and is moved 1 lane up or 1 lane down (2 lanes before v2.14). Top Mining always
//             moves it up, Bottom Mining always down (nothing happens if that lane isn't
//             there). On land it shows the Digger zombie digging; on water it shows Bubba's
//             frozen hand (mod-art/mine_water.png), pointing up, or flipped upside down for
//             down (Bottom Mining, or the 50/50 zone after sending a zombie down).
//   - Sand:   (v2.16) plantable. Dry sand (3+ tiles from any water) bakes in the sun (day maps)
//             and after 30 s turns hot: it hurts zombies walking on it like a Spikeweed.
//             Sand 2 tiles from water stays cool. Sand right next to water (1 tile) is Wet
//             Sand: zombies walking on it go half speed (v2.18; it crumbled into water before).
//   - Endangered: (v2.16) a marked tile. If the plant on it is eaten (or squashed), you lose
//             (in Sandbox it just flashes a warning), like the Endangered challenge.
//   - Ice:    (v2.33) plantable. Ground zombies on it are chilled (slow, icy blue) while they
//             stand there and a moment after; plants on it run at half speed, like snow.
//   - Lava:   (v2.33) like the Mega Doom-shroom's lava: only a Mega Doom-shroom can be planted.
//             Ground zombies on it burn (and thaw); peas and spores flying over become fireballs.
//   - Crater / Lava crater: (v2.34) the game's own crater GridItem, kept from fading while
//             it's placed. A crater blocks planting; a lava crater is the Mega Doom-shroom's lava
//             (only a Mega Doom-shroom, spores over it catch fire). Placing one kills the plants there.
//   - Stone path (v2.40): nothing can be planted; zombies walk 1.5x as fast on it.
//   - Mud (v2.40): plantable; zombies wade at about a third of their speed. Heavy zombies
//             (Gargantuars, Zomboni, Catapult) are stuck for 3 seconds when they first step in.
//   - Swamp (v2.40): a pool tile (swimming, Lily Pads) of murky water: zombies in it go half speed,
//             and for 2 seconds after they climb out. A Lily Pad on it sinks after 30 seconds,
//             taking whatever is on it.
//   - Tall grass (v2.40): plantable; ground zombies standing in it are hidden, plants won't aim at
//             them (a shot already flying can still hit). Blades are drawn over their legs.
//   - Trampoline (v2.40, on top of a tile): a walking zombie bounces 1.5 tiles ahead, over the
//             next plant, once per visit. A Tall-nut on the next tile stops it (bonk).
//   - Portal (v2.40, on top of a tile): placed in pairs (1st and 2nd, 3rd and 4th...). A walking
//             zombie that steps into one comes out of its partner. A lone portal does nothing.
//   - Circle / square portals (v2.43): a circle pairs with the next circle, a square with the next square.
//             Backwards portals pair the same way, but whatever goes through a pair with a backwards
//             portal comes out turned around (zombies walk the other way, shots fly back).
//   - House (v2.43): nothing can be planted. Crazy Dave lives in it and walks around on the Stone path
//             tiles that connect to it (side by side, not diagonal). Take the path away and he goes home.
//   - Delete: takes everything placed on the tile away again.
//  Changing the ground of a tile (air, dirt, water, roof, delete) removes the plants and
//  gravestones on it. Tiles are cleared when the Sandbox lawn is rebuilt (Shift+F5).
// =====================================================================================

#include "../ConstEnums.h"

class Board;
class Zombie;
namespace Sexy { class Graphics; }

enum SandboxTileTool
{
    TILE_TOOL_AIR,
    TILE_TOOL_DIRT,
    TILE_TOOL_GRASS,       // v2.14: plain lawn, plantable without a pot or Lily Pad on any map
    TILE_TOOL_SAND,        // v2.16: bakes in the sun away from water; wet next to water
    TILE_TOOL_WATER,
    TILE_TOOL_FOG,
    TILE_TOOL_ROOF,
    TILE_TOOL_MINE,        // 50/50: one lane up or down
    TILE_TOOL_MINE_UP,     // v2.14: always one lane up
    TILE_TOOL_MINE_DOWN,   // v2.14: always one lane down
    TILE_TOOL_ENDANGERED,  // v2.16: lose if the plant on it is eaten
    TILE_TOOL_SNOW,        // v2.21: one snow layer a click (up to 3), Blizzard.cpp
    TILE_TOOL_ICE,         // v2.33: zombies and plants on it are slowed (after SNOW, so saved maps keep their numbers)
    TILE_TOOL_LAVA,        // v2.33: burns zombies, peas and spores turn to fire over it, only a Mega Doom-shroom can be planted
    TILE_TOOL_CRATER,      // v2.34: a Doom-shroom crater that stays (nothing can be planted)
    TILE_TOOL_LAVA_CRATER, // v2.34: a Mega Doom-shroom lava crater that stays (only a Mega Doom-shroom)
    TILE_TOOL_STONE,       // v2.40: stone path: nothing grows, zombies walk faster
    TILE_TOOL_MUD,         // v2.40: zombies wade slowly; heavy ones get stuck first
    TILE_TOOL_SWAMP,       // v2.40: murky water: swimmers come out slowed, Lily Pads sink
    TILE_TOOL_TALL_GRASS,  // v2.40: zombies in it are hidden from plants
    TILE_TOOL_TRAMPOLINE,  // v2.40: zombies bounce over the next plant (not a Tall-nut)
    TILE_TOOL_PORTAL,      // v2.40: placed in pairs; a zombie walking into one comes out of the other
    TILE_TOOL_PORTAL_SQUARE,      // v2.43: square portals pair with square ones (TILE_TOOL_PORTAL is the circle)
    TILE_TOOL_PORTAL_BACK,        // v2.43: backwards circle portal: what goes through turns around
    TILE_TOOL_PORTAL_SQUARE_BACK, // v2.43: backwards square portal
    TILE_TOOL_HOUSE,              // v2.43: Crazy Dave's house; he walks the stone paths touching it
    TILE_TOOL_WORK,               // v2.51: Crazy Dave's work: Daves on joined paths go in and earn money
    TILE_TOOL_SHOP,               // v2.53: Crazy Dave's shop: Daves buy the plant they saved for, then plant it
    TILE_TOOL_DELETE,
    NUM_TILE_TOOLS
};

#include <vector>
class Plant;

bool            SandboxTiles_Enabled();
void            SandboxTiles_NewStroke();   // v2.21: a new click; a held drag adds snow only once per tile   // Sandbox (and the Map Editor), or a custom map being played
void            SandboxTiles_Reset();
void            SandboxTiles_SetQuiet(bool theQuiet);   // no sounds while a saved map is loaded
void            SandboxTiles_ToolsAt(int theCol, int theRow, std::vector<int>& theTools);   // what to Apply to rebuild this tile
void            SandboxTiles_FillAll(Board* theBoard, int theTool);
void            SandboxTiles_OnPlantAdded(Board* theBoard, Plant* thePlant);   // (nothing since v2.18)
void            SandboxTiles_PlantDied(Plant* thePlant);                       // Endangered tiles
void            SandboxTiles_DrawOverlay(Board* theBoard, Sexy::Graphics* g);  // the Endangered warning
bool            SandboxTiles_Apply(Board* theBoard, int theCol, int theRow, int theTool);   // true if the tile changed
void            SandboxTiles_Update(Board* theBoard);
bool            SandboxTiles_MouseDown(Board* theBoard, int x, int y, int theClickCount);   // v2.53: take a Dave's plant
void            SandboxTiles_DrawGround(Board* theBoard, Sexy::Graphics* g);   // the painted ground and mining zones (under plants)
bool            SandboxTiles_HasFog(Board* theBoard);
void            SandboxTiles_DrawFog(Board* theBoard, Sexy::Graphics* g);      // on the fog layer, over plants and zombies
void            SandboxTiles_BlowFog(Board* theBoard);                         // a Blover went off
int             SandboxTiles_PlantingRule(Board* theBoard, int theGridX, int theGridY, SeedType theSeedType, bool theHasSkyPot, bool theHasFlowerPot);   // -1 = no rule
bool            SandboxTiles_ZombieOverAir(Zombie* theZombie);
bool            SandboxTiles_IsGrass(Board* theBoard, int theGridX, int theGridY);   // a placed Grass tile: the map's roof/sky/stone rules don't apply
bool            SandboxTiles_ZombieOverGrass(Zombie* theZombie);                     // solid ground, even on the Sky map
bool            SandboxTiles_IsIce(Board* theBoard, int theGridX, int theGridY);     // v2.33
bool            SandboxTiles_IsLava(Board* theBoard, int theGridX, int theGridY);    // v2.33
bool            SandboxTiles_ZombieHidden(Zombie* theZombie);                        // v2.40: in tall grass, plants don't aim at it
void            SandboxTiles_DrawToolIcon(Sexy::Graphics* g, int theTool, float x, float y, float theSize);
const char*     SandboxTiles_ToolLabel(int theTool);   // short, for the packet
const char*     SandboxTiles_ToolName(int theTool);    // tooltip title
const char*     SandboxTiles_ToolNote(int theTool);    // tooltip note
