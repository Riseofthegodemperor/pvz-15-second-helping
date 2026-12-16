#pragma once

// =====================================================================================
//  PvZ 1.5 Cheats (requested by Bubba)
//
//  Options > Cheats (main menu only) opens two choices:
//   - Full Unlock: clones the current save as "<name> (full unlock)" and unlocks
//     everything on the clone. The clone shows a faint "full unlock on" note.
//   - Sandbox: a zombie-free test lawn. Mouse wheel scrolls the plants in the seed bank,
//     the bottom bar holds every zombie, Shift+F5 cycles the map, and two arrows choose
//     how things spawn: facing (forward/backward) and hypnotized (on/off).
// =====================================================================================

#include "../ConstEnums.h"
#include "../SexyAppFramework/misc/KeyCodes.h"
#include <cstdint>
#include <string>

enum PlantWeapon : int32_t;

class Board;
class Plant;
class Zombie;
class Projectile;
class LawnApp;
class PlayerInfo;
class SeedChooserScreen;
namespace Sexy { class Graphics; }

#define CHEATS_FULL_UNLOCK_INDEX        48           // PlayerInfo::mPurchases slot that marks a Full Unlock clone
#define CHEATS_FULL_UNLOCK_MARK         0x46554C4Cu  // "FULL"

// ---- Full Unlock ---------------------------------------------------------------------
bool                    Cheats_IsFullUnlockProfile(PlayerInfo* thePlayer);
bool                    Cheats_CanFullUnlock(LawnApp* theApp);
bool                    Cheats_ConfirmFullUnlock(LawnApp* theApp);
void                    Cheats_DoFullUnlock(LawnApp* theApp);
void                    Cheats_DrawFlexText(Sexy::Graphics* g, LawnApp* theApp, int theRightX, int theBaselineY);

// ---- More menu (main menu arrow, unlocked after Adventure) and Challenges --------------
enum CheatsChallenge
{
    CHALLENGE_NONE = 0,
    CHALLENGE_FRIENDLY_FIRE,   // your shots hit your own plants that are in the way
    CHALLENGE_AMBUSH,          // every wave attacks at once
    CHALLENGE_REBELLION,       // hypnotized plants instead of zombies; both sides have health
    CHALLENGE_SLEEP_DEPRIVED,  // every plant sleeps; only Coffee Beans wake them
    CHALLENGE_GIGA_GATHERING,  // every zombie has double health
    CHALLENGE_INFLATION,       // plants cost double
    CHALLENGE_GOOD_CHOICE,     // one attacker, one sun producer, one instant/support plant
    CHALLENGE_ENDANGERED,      // Puff-shrooms in column 6: lose if any of them dies
    CHALLENGE_MIRROR,          // every plant you plant sends a zombie worth the same
    CHALLENGE_SKY_CITY,        // defend the airship: only the deck can be planted on
    CHALLENGE_SKY_STORM,       // Extra Levels: a sky world, gChallenge.mExtraLevel picks which
    CHALLENGE_DINO_MARSH,      // PvZ 1.5: Danny's marsh map, dinosaurs help the zombies (DinoMarsh.cpp)
    CHALLENGE_GREAT_WALL,      // PvZ 1.5: the Great Wall Extra Levels (flat stone, pots everywhere), gChallenge.mExtraLevel picks which
    CHALLENGE_CUSTOM_MAP,      // PvZ 1.5: a map from the Map Editor, played from the MAP PLAYER (CustomMaps.cpp)
    NUM_CHALLENGES
};
bool                    Cheats_IsChallenge();
// PvZ 1.5 Great Wall (Extra Levels tab, opened from the Achievements screen's Chinese zombies)
int                     Cheats_GreatWallLevel();                       // 1..5 on a Great Wall level, else 0
bool                    Cheats_IsGreatWall();
bool                    Cheats_GreatWallOpen(LawnApp* theApp);
void                    Cheats_TravelToGreatWall(LawnApp* theApp);     // the Achievements screen button
bool                    Cheats_DrawGreatWallBackdrop(Board* theBoard, Sexy::Graphics* g);
void                    Cheats_GreatWallBossLook(Zombie* theBoss);     // the Ox-Demon King head on Dr. Zomboss
void                    Cheats_GreatWallBossDied(Board* theBoard);
void                    Cheats_SkinFlowerPot(Plant* thePlant);         // the Great Wall pot, on the wall or with the skin on
bool                    Cheats_PotSkinUnlocked(LawnApp* theApp);
bool                    Cheats_PotSkinOn(LawnApp* theApp);
void                    Cheats_TogglePotSkin(LawnApp* theApp);
int                     Cheats_PotSkinHint(LawnApp* theApp, bool theMark, int theHint);   // 1: look at the Flower Pot, 2: the arrow
int                     Cheats_ChallengeLevel();                       // adventure level being played, or 0
bool                    Cheats_RestartChallenge(LawnApp* theApp, GameMode theGameMode);   // PreNewGame hook
bool                    Cheats_FinishChallenge(LawnApp* theApp);       // CheckForGameEnd hook
void                    Cheats_LeaveChallenge(LawnApp* theApp);
void                    Cheats_DecorateLevelName(std::string& theLevelName);
void                    Cheats_DrawMenuArrow(Sexy::Graphics* g, LawnApp* theApp);
bool                    Cheats_MenuMouseDown(LawnApp* theApp, int x, int y);
void                    Cheats_CloseMoreMenu(LawnApp* theApp);
bool                    Cheats_BlocksZombieSpawning();                 // sandbox and Rebellion
bool                    Cheats_ForceSleep(Plant* thePlant);            // Sleep Deprived: new plants fall asleep
bool                    Cheats_NoPlantFoodWakeUp();                    // Sleep Deprived: Plant Food doesn't wake plants
void                    Cheats_ProjectileLeftLawn(Projectile* theProjectile);   // Rebellion: shots that get through hurt the other side
void                    Cheats_LobLanded(Projectile* theProjectile, Zombie* theZombie);
void                    Cheats_OnZombieInit(Zombie* theZombie);        // Giga Gathering: double health
int                     Cheats_AdjustPlantCost(int theCost);           // Inflation: double cost
int                     Cheats_SeedBankSizeOverride(Board* theBoard);  // Good Choice: 3 slots (+1 for a pot/lily pad), else 0
bool                    Cheats_GoodChoiceBlocks(SeedChooserScreen* theChooser, SeedType theSeedType);
bool                    Cheats_SkipDavePicks();

// ---- Last loadout per Adventure level --------------------------------------------------
void                    Cheats_SaveLoadout(SeedChooserScreen* theChooser);
void                    Cheats_SetupLoadoutButton(SeedChooserScreen* theChooser);
bool                    Cheats_ApplyLoadout(SeedChooserScreen* theChooser);

// ---- Sandbox: app flow ---------------------------------------------------------------
bool                    Cheats_IsSandbox();
std::string             Cheats_SpawnNote();   // "HYPNOTIZED" / "BACKWARD" for the sandbox spawn arrows
void                    Cheats_RequestSandbox(LawnApp* theApp);
void                    Cheats_UpdateApp(LawnApp* theApp);
int                     Cheats_GameSpeed(LawnApp* theApp);   // PvZ 1.5 speed button: game updates per frame
void                    Cheats_LeaveSandbox(LawnApp* theApp);
void                    Cheats_EditorChangeLawn(LawnApp* theApp, int theDir);   // PvZ 1.5: the Map Editor's lawn, rebuilt next frame

// ---- Sandbox: board ------------------------------------------------------------------
void                    Cheats_PickBackground(Board* theBoard);
void                    Cheats_UpdateBoard(Board* theBoard);
void                    Cheats_DrawBoard(Board* theBoard, Sexy::Graphics* g);
bool                    Cheats_BoardMouseDown(Board* theBoard, int x, int y, int theClickCount);
void                    Cheats_BoardMouseWheel(Board* theBoard, int theDelta);
bool                    Cheats_BoardKeyDown(Board* theBoard, Sexy::KeyCode theKey);

// ---- Sandbox: plants vs. plants ------------------------------------------------------
void                    Cheats_OnPlantAdded(Board* theBoard, Plant* thePlant);
bool                    Cheats_PlantColumn();
bool                    Cheats_IsSkyCity();
bool                    Cheats_IsDinoMarsh();
bool                    Cheats_IsMarshMap();      // PvZ 1.5: Dino Marsh, or Sandbox on the Marsh map
int                     Cheats_JurassicLevel();   // PvZ 1.5: 1.. on a Jurassic Marsh level, 0 on the Dino Marsh challenge or anything else
int                     Cheats_SkyNumWaves(int theNumWaves);
int                     Cheats_ExtraLevel();
void                    SkyCity_MakeCarrier(Zombie* theZombie);
void                    SkyCity_MakeDragon(Zombie* theZombie);
void                    SkyCity_MakeMechasaur(Zombie* theZombie);   // PvZ 1.5: the Jurassic Marsh 5 Zombot (Sandbox)
void                    SkyCity_DragonTakeDamage(Zombie* theZombie, int theDamage);
void                    SkyCity_DrawDragon(Zombie* theZombie, Sexy::Graphics* g);
void                    SkyCity_CarrierTakeDamage(Zombie* theZombie, int theDamage);
void                    SkyCity_DrawCarrier(Zombie* theZombie, Sexy::Graphics* g);
void                    SkyCity_DrawBossOverlay(Board* theBoard, Sexy::Graphics* g);
// PvZ 1.5: mPurchases slot remembering which air zombies you've met (they unlock in Sandbox)
constexpr int           PURCHASE_AIR_ZOMBIES_SEEN = 71;
constexpr int           AIR_SEEN_CLOAK = 1, AIR_SEEN_ATTACKER = 2, AIR_SEEN_CARRIER = 4, AIR_SEEN_DRAGON = 8;   // dragon: beat Sky 5
void                    SkyCity_MarkSeen(LawnApp* theApp, int theBit);
void                    SkyCity_MakeCloak(Zombie* theZombie);
void                    SkyCity_MakeAttacker(Zombie* theZombie);
bool                    Cheats_SkyShipActive(Board* theBoard);
void                    Cheats_SkyShotHitShip(Board* theBoard, int theDamage);
constexpr int           SKY_SHIP_HIT_X = 40 + 3 * 80 + 4;   // where zombies park and burn the ship (SkyCity.cpp: SKY_DECK_RIGHT + SKY_PARK_GAP)
constexpr int           SKY_IMP_SHOT_SHIP_DAMAGE = 15;
bool                    Cheats_SkyStorm();                              // Sky 5: rain storm
bool                    Cheats_MushroomsAwake();                        // dark stormy sky: mushrooms don't sleep
void                    SkyCity_ResetStorm();
void                    SkyCity_UpdateStorm(Board* theBoard);
void                    SkyCity_DrawStorm(Board* theBoard, Sexy::Graphics* g);
bool                    Cheats_DragonDefeated();
void                    Cheats_SetDragonDefeated();
void                    Cheats_ResetChallengeBoard();
int                     Cheats_ExtraLevelsBeaten(LawnApp* theApp);
int                     Cheats_JurassicBeaten(LawnApp* theApp);                 // PvZ 1.5: Jurassic Marsh levels beaten (0-5)
bool                    Cheats_PrimalUnlocked(LawnApp* theApp, SeedType theSeedType);   // PvZ 1.5: won in Jurassic Marsh
void                    SkyCity_DrawAlmanacExtras(Sexy::Graphics* g, Zombie* theZombie, int theKind);   // 1 cloak, 2 imp attacker
void                    SkyCity_DrawAlmanacIcon(Sexy::Graphics* g, int theX, int theY, int theKind);                       // 1..5 while playing an Extra Level, else 0
int                     SkyCity_CloakDamage(Zombie* theZombie, int theDamage);   // returns the damage left over
bool                    SkyCity_MagnetCanSteal(Zombie* theZombie);
int                     Cheats_SkyZombiePoints(int thePoints);
int                     Cheats_SkyPlantingRule(Board* theBoard, int theGridX, int theGridY, SeedType theSeedType, bool theHasPot);  // -1 = no rule
bool                    Cheats_SkyZombieReachedShip(Board* theBoard, Zombie* theZombie);   // true = handled, the ship took the hit
void                    Cheats_SkyPickZombies(Board* theBoard);
bool                    SkyCity_DrawBackdrop(Board* theBoard, Sexy::Graphics* g);
bool                    SkyCity_HasJetpack(Zombie* theZombie);
bool                    SkyCity_IsFlaming(Zombie* theZombie);   // parked at the deck: its flamethrower hits the ship
void                    SkyCity_StopAtShip(Zombie* theZombie);
void                    SkyCity_OnZombieInit(Zombie* theZombie);
bool                    SkyCity_UpdateZombie(Zombie* theZombie);   // true = confused or falling, skip the normal update
bool                    SkyCity_StealJetpack(Zombie* theZombie);   // Magnet-shroom
bool                    Cheats_IsSkyMap();                         // Sky City, or the Sandbox Sky map
void                    SkyCity_DrawJetpack(Zombie* theZombie, Sexy::Graphics* g, float theX, float theY);
void                    SkyCity_DrawFlame(Zombie* theZombie, Sexy::Graphics* g, float theX, float theY);
void                    Cheats_MirrorPlant(Board* theBoard, SeedType theSeedType, SeedType theImitaterType, int theRow);   // Mirror challenge   // sandbox plant modifier: plant the whole column
bool                    Cheats_HasEnemyPlantTarget(Plant* thePlant, int theRow, PlantWeapon thePlantWeapon);
void                    Cheats_OnFire(Plant* thePlant, Projectile* theProjectile);
Plant*                  Cheats_ProjectileEnemyPlant(Projectile* theProjectile);
void                    Cheats_HitPlant(Projectile* theProjectile, Plant* thePlant);
void                    Cheats_AfterSpecial(Plant* thePlant);
Plant*                  Cheats_ChomperEnemyPlant(Plant* theChomper);
bool                    Cheats_RebelTakesSun(Plant* thePlant, int theAmount);   // Rebellion: rebel sun plants fill the rebels' bank
bool                    Cheats_ShovelGridItem(Board* theBoard, int x, int y);
