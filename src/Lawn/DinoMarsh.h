#pragma once

// =====================================================================================
//  PvZ 1.5: Dino Marsh (Danny's challenge and lawn picture)
//
//  A More menu challenge on its own map, played like level 1-9. Every few waves a herd of
//  dinosaurs shows up: all at once, one in each lane, one of each kind. They stand still
//  (only the Raptor paces its lane) and mess with the zombies, not your plants... mostly:
//    Raptor        kicks a zombie up to 4 tiles forward (never past the 3rd column). Leaves after 5 kicks.
//    Stegosaurus   snares up to 3 zombies with its tail and flings them onto random tiles,
//                  any lane, no closer than the 4th column. Leaves after 3 flings.
//    Pterodactyl   carries a zombie (not Imps or Gargantuars) to the first tile, where it turns
//                  around and walks back to the right. Leaves after 3 carries.
//    T-Rex         roars once: zombies in its lane speed up until a plant stops them (slowing
//                  pauses it), and every backward zombie turns around. Then it leaves.
//    Ankylosaurus  whacks zombies forward into your first plant, pushing that plant and the ones
//                  behind it back a tile (off the lawn from the first column). With no plant in
//                  the way the zombie lands on the 2nd column. It also shoves plants off the 8th
//                  and 9th columns. Leaves after 6 whacks.
//  The dinosaurs are drawn as simple placeholder shapes until there's art for them.
// =====================================================================================

class Board;
class Zombie;
class LawnApp;
namespace Sexy { class Graphics; }

bool    DinoMarsh_Active();
void    DinoMarsh_Reset();
void    DinoMarsh_Update(Board* theBoard);
int     DinoMarsh_HypnoLane(Board* theBoard, int theRow);
void    DinoMarsh_OnZombieInit(Zombie* theZombie);            // some plain zombies in Dino Marsh come as Bully Zombies
void    DinoMarsh_MakeBully(Zombie* theZombie);
void    DinoMarsh_CallHerd(Board* theBoard);                  // Jurassic Marsh 5 boss: a herd right now (if none is here)
void    DinoMarsh_AddFootprint(Board* theBoard, int theCol, int theRow);   // Brontosaurus stomp: 3x3 around it, no planting for 7 s
bool    DinoMarsh_Footprint(int theCol, int theRow);
void    DinoMarsh_StompSquash(Board* theBoard, int theCol, int theRow);   // the foot lands: every plant and zombie in the 3x3 dies
void    DinoMarsh_SandboxStomp(Board* theBoard, int theCol, int theRow);  // Sandbox: a Brontosaurus foot comes down there
bool    DinoMarsh_BullySeen(LawnApp* theApp);
bool    DinoMarsh_StompSeen(LawnApp* theApp);
void    DinoMarsh_DrawBullyIcon(Sexy::Graphics* g, LawnApp* theApp, float x, float y, float theSize);
void    DinoMarsh_DrawStompIcon(Sexy::Graphics* g, float x, float y, float theSize);
   // PvZ 1.5 Perfume-shroom: dinosaurs in the lane turn on the zombies
bool    DinoMarsh_DrawBackdrop(Board* theBoard, Sexy::Graphics* g);   // the marsh picture and the dinosaurs on the ground
void    DinoMarsh_DrawOverlay(Board* theBoard, Sexy::Graphics* g);    // flying Pterodactyls
void    DinoMarsh_DrawIcon(Sexy::Graphics* g, int x, int y);          // More menu card
void    DinoMarsh_DrawGround(Board* theBoard, Sexy::Graphics* g);     // dinosaurs on other maps (Sandbox)

// Sandbox: the Hazards tab has one entry per dinosaur, unlocked once you've seen it in Dino Marsh
constexpr int DINO_NUM_KINDS = 5;                 // Raptor, Stegosaurus, Pterodactyl, T-Rex, Ankylosaurus
class LawnApp;
bool        DinoMarsh_Seen(LawnApp* theApp, int theKind);
const char* DinoMarsh_KindName(int theKind);
const char* DinoMarsh_KindLabel(int theKind);
void        DinoMarsh_SandboxSpawn(Board* theBoard, int theKind, int theRow, int theX);
void        DinoMarsh_DrawKindIcon(Sexy::Graphics* g, int theKind, float x, float y, float theSize);
