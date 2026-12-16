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
//             Sand: it crumbles into a Water tile when something is planted on it (the plant
//             sinks) or a zombie walks onto it.
//   - Endangered: (v2.16) a marked tile. If the plant on it is eaten (or squashed), you lose
//             (in Sandbox it just flashes a warning), like the Endangered challenge.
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
    TILE_TOOL_DELETE,
    NUM_TILE_TOOLS
};

#include <vector>
class Plant;

bool            SandboxTiles_Enabled();   // Sandbox (and the Map Editor), or a custom map being played
void            SandboxTiles_Reset();
void            SandboxTiles_SetQuiet(bool theQuiet);   // no sounds while a saved map is loaded
void            SandboxTiles_ToolsAt(int theCol, int theRow, std::vector<int>& theTools);   // what to Apply to rebuild this tile
void            SandboxTiles_FillAll(Board* theBoard, int theTool);
void            SandboxTiles_OnPlantAdded(Board* theBoard, Plant* thePlant);   // Wet Sand crumbles
void            SandboxTiles_PlantDied(Plant* thePlant);                       // Endangered tiles
void            SandboxTiles_DrawOverlay(Board* theBoard, Sexy::Graphics* g);  // the Endangered warning
bool            SandboxTiles_Apply(Board* theBoard, int theCol, int theRow, int theTool);   // true if the tile changed
void            SandboxTiles_Update(Board* theBoard);
void            SandboxTiles_DrawGround(Board* theBoard, Sexy::Graphics* g);   // the painted ground and mining zones (under plants)
bool            SandboxTiles_HasFog(Board* theBoard);
void            SandboxTiles_DrawFog(Board* theBoard, Sexy::Graphics* g);      // on the fog layer, over plants and zombies
void            SandboxTiles_BlowFog(Board* theBoard);                         // a Blover went off
int             SandboxTiles_PlantingRule(Board* theBoard, int theGridX, int theGridY, SeedType theSeedType, bool theHasSkyPot, bool theHasFlowerPot);   // -1 = no rule
bool            SandboxTiles_ZombieOverAir(Zombie* theZombie);
bool            SandboxTiles_IsGrass(Board* theBoard, int theGridX, int theGridY);   // a placed Grass tile: the map's roof/sky/stone rules don't apply
bool            SandboxTiles_ZombieOverGrass(Zombie* theZombie);                     // solid ground, even on the Sky map
void            SandboxTiles_DrawToolIcon(Sexy::Graphics* g, int theTool, float x, float y, float theSize);
const char*     SandboxTiles_ToolLabel(int theTool);   // short, for the packet
const char*     SandboxTiles_ToolName(int theTool);    // tooltip title
const char*     SandboxTiles_ToolNote(int theTool);    // tooltip note
