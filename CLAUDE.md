# PvZ 1.5: Second Helping

A Plants vs. Zombies 1 mod built on **PvZ-Portable** (https://github.com/wszqkzqk/PvZ-Portable, a
C++ decompilation of PvZ GOTY). All mod work is on the `pvz-1.5` branch; `main` is the
upstream commit it started from (`2dcc011`), so `git diff main` shows the whole mod.

## Who's who

- **Danny** runs the builds and relays requests. He's the one talking to you.
- **Bubba** is Danny's son. He designs the mod, draws the art, playtests, and sends feedback
  through Danny ("he", "him" in requests usually means Bubba). The mod is credited to Bubba on
  the main menu.
- Requests are often short and loosely spelled. When one is truly ambiguous (which side of the
  board, which zombie), ask one short question rather than guess. When it's clear, just build it.
- Bubba's naming for the board: the **"back"** / **"last tile"** is the left end, by the airship;
  the **"first tiles"** are the right end, where zombies come in. **"Top"** has meant both the
  top lane and the zombie side; ask if it matters.

## Working rules

- **Every build gets a new version number.** Bump `PLANTFOOD_MOD_VERSION` in
  `src/Lawn/PlantFood.h` (currently `"1.77"`), and name the exe `PvZ-1.5-vX.YY.exe`.
- Hand Danny a Windows `.exe`. He can't test anything you can't build, so build before replying.
- Nobody here can see the game's data files (`main.pak` is Danny's), so positions of new
  drawings on top of the game's own art are guesses until Danny sends a screenshot. Say so.
- Danny avoids em dashes in anything he sends or posts.
- Tag mod code with a short `// PvZ 1.5:` comment where it touches upstream files, so it can
  be found and rebased later.

## Building

Upstream's own instructions (README.md, "Building") work. On Windows, MSYS2 **UCRT64**:

```bash
pacman -S --needed base-devel mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-gcc \
  mingw-w64-ucrt-x86_64-libjpeg-turbo mingw-w64-ucrt-x86_64-libopenmpt mingw-w64-ucrt-x86_64-libpng \
  mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-sdl3 mingw-w64-ucrt-x86_64-sdl3-mixer
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_STATIC=ON
cmake --build build
strip -o PvZ-1.5-v1.77.exe build/pvz-portable.exe
```

The exe goes next to `main.pak` and `properties/` from a real copy of the game. Saves live in
`%APPDATA%\io.github.wszqkzqk\PvZPortable\`. The source list uses `GLOB CONFIGURE_DEPENDS`, so new
`.cpp` files are picked up automatically.

Until now the mod was cross-compiled on Linux with MinGW (`x86_64-w64-mingw32-g++-posix`,
static SDL3 / SDL3_mixer / libpng / libjpeg / libopenmpt / vorbis / zlib, `BUILD_STATIC=ON`).
That setup isn't needed on Windows.

## Mod art (`mod-art/`, `src/Lawn/ModArt*`)

- Bubba's pictures are the PNGs in `mod-art/`. They're packed into the exe as
  `src/Lawn/ModArtData.h`. **After changing or adding a PNG, run
  `python tools/pvz15/gen_modart.py`**, then rebuild. The file name (without `.png`) is the name
  the code asks for.
- At run time each picture is also written to `<save folder>/userdata/pvz15_art/<name>.png`. If
  Bubba edits that copy, the game uses his version instead. If a file can't be loaded, the
  embedded copy is decoded from memory, and a red note lists the failure at the top-left of the
  lawn (`ModArt_DrawProblems`).
- API: `ModArt_Get`, `ModArt_Known`, `ModArt_Draw(g, name, x, y)` (never tinted),
  `ModArt_DrawScaled(g, name, x, y, scale, crop)`.
- Gotcha that caused the "something.png couldn't be loaded" bug: the FileSystem keeps a snapshot
  of directories (`IsCachedMissing`). Call `InvalidateFileCache()` after writing files with
  `std::ofstream` and before loading them.
- `sky_dragon.png` is from a **fan mod team**, not Bubba or EA. It's fine at home, but the mod
  shouldn't be shared publicly with it unless that team gives permission (and gets credit).
- `bubba_games_logo.png` (800x600): Bubba's studio logo. Replaces the PopCap logo at startup, with
  the same fade in/out. Drawn with colorize so the alpha fade works correctly.
- `pvz15_title_logo.png` (540x269): the "PvZ 1.5: Second Helping" title logo (transparent PNG).
  Replaces IMAGE_PVZ_LOGO on the title screen, centered, using the same drop-in animation. When it
  loads successfully, PlantFood_DrawTitleBanner is skipped (the logo already says "Second Helping").
- `src/Lawn/SkyCityImage.h` is the Sky City board background, also embedded.
- `src/Lawn/DinoMarshImage.h` is Danny's Dino Marsh lawn, made by `tools/pvz15/gen_dinomarsh.py <picture>` (scales one tile to 80x100; the script prints where its top-left goes, which must match DINO_IMAGE_X/Y in DinoMarsh.cpp).

## Where things are

| File | What it holds |
|---|---|
| `src/Lawn/PlantFood.*` | The original Plant Food mod: PvZ2-style Plant Food for every plant, glowing zombies drop it, the bank and Crazy Dave slots, Zen Garden fertilizer, Boosted plants. Also `PLANTFOOD_MOD_VERSION`. |
| `src/Lawn/Families.*` | PvZ2 plant families and the 12 Power Mints, the two-page seed chooser, and the **new plants' names, shop items, Crazy Dave text and Almanac text**. |
| `src/Lawn/Cheats.*` | Options > Cheats: Full Unlock (clones the save) and Sandbox (zombie bar, spawn toggles, map cycling; tabs: Zombies/Hazards on the bar via `ZombieBarEntries`, Plants/Upgrades/Items on the seed bank via `PlantBankEntries`, items are `ITEM_ENTRY + OBJ_*`). The More menu challenges (Friendly Fire, Ambush, Rebellion, Sleep Deprived, Giga Gathering, Inflation, Good Choice, Endangered, Mirror), Sky City, and the Extra Levels (`gExtraLevels`). `gChallenge` holds per-board challenge state and is reset by `ResetChallengeBoardState()`. Challenges can also be played on an Extra Level (v1.98): the level picker has a row of SKY 1-5 and DINO 1-5 buttons (`WorldLevelButton`, open once that level is open in Extra Levels) that set `gChallenge.mWorld` (CHALLENGE_SKY_STORM / CHALLENGE_DINO_MARSH) next to `mType`; world checks go through `InWorld()`. Beating one gives no Extra Level rewards. **Great Wall** (v1.99, CHALLENGE_GREAT_WALL, all in `Cheats.cpp`): the third Extra Levels tab (PAGE_GREAT_WALL), opened by the TRAVEL TO GREAT WALL button on the Chinese zombies at the bottom of the Achievements screen (`Cheats_TravelToGreatWall`). mPurchases[78] bits: 1 open, 2 pot skin won, 4 skin on, 8/16 Almanac hints shown; [79] levels beaten. 5 levels on day Adventure levels 1-4, 1-6..1-9 (flat) with Danny's map (`tools/pvz15/great_wall_map.jpg` -> `gen_greatwall.py` -> `GreatWallImage.h`, drawn by `Cheats_DrawGreatWallBackdrop`), zombies per level in `Cheats_SkyPickZombies`. Everything needs a Flower Pot (`Board::CanPlantAt`, 3 columns of pots to start in `CutScene::AddFlowerPots`). Level 5: no waves, Dr. Zomboss spawns after 1000 ticks with the Ox-Demon King head (`Cheats_GreatWallBossLook`: image overrides on Boss_head etc. from `mod-art/gw_ox_head.png`, driver hidden); `Zombie::BossDie` -> `Cheats_GreatWallBossDied` ends the level. Level 1 gives the Flower Pot skin (`mod-art/gw_pot.png` on Pot_top, `Cheats_SkinFlowerPot`), always used on the Great Wall; the Almanac shows two one-time hints and a SKIN/NORMAL arrow on the Flower Pot. **Sandbox (v2.00):** a 9th map, Wall (SANDBOX_GREAT_WALL_MAP, open once traveled there; `Cheats_IsGreatWall()` is true on it, so pots are needed and look like the Great Wall ones), and OBJ_OX_ZOMBOSS on the Zombies tab (beat Great Wall 5): a Dr. Zomboss with `mJurassicBully` set, which on a ZOMBIE_BOSS means the Ox-Demon King look anywhere. |
| `src/Lawn/SkyCity.cpp` | Everything in the sky: jetpacks and falling, Cloak Zombies, Imp Attackers, Imp Carriers and their parachuting imps, the Dark Dragon boss, the Sky 5 storm. |
| `src/Lawn/DinoMarsh.*` | The Dino Marsh challenge (CHALLENGE_DINO_MARSH, its own card after Sky City, one set level played like 1-9): a herd of five dinosaurs (Raptor, Stegosaurus, Pterodactyl, T-Rex, Ankylosaurus), one per lane, with waves 3, 7, 11... Placeholder shapes until there's art. The JURASSIC MARSH tab of Extra Levels (PAGE_JURASSIC, next to the SKY CITY tab) plays the same challenge with `gChallenge.mExtraLevel` = level number (`Cheats_JurassicLevel()`); 5 levels (`kJurassicAdventure` = Adventure 1-4, 1-6, 1-7, 1-8, 1-9), opened in order. Level 1 is the easy one (herds at waves 4 and 10, lower limits); 2 is the normal herd every 4 waves; 3 every 3; 4 from wave 2, every 3, stays 60 s; 5 is a boss fight (v1.91): the Zombot Dinotronic Mechasaur (Danny's picture `mod-art/jurassic_zombot.png`, cut from an icon) is the Sky 5 dragon code (`mSkyDragon`, `SkyCity.cpp`, `IsMech()` = Jurassic level 5) standing at the right instead of flying, no waves (`Cheats_BlocksZombieSpawning`). Its attack calls a Brontosaurus foot onto the 3x3 with the most plants: every plant and zombie there dies and `DinoMarsh_AddFootprint` blocks planting there for 700 ticks (checked in `Board::CanPlantAt`). It also calls in zombies (half the plain ones Bullies) and sometimes a herd (`DinoMarsh_CallHerd`). **Bully Zombie** (`Zombie::mJurassicBully`, saved): a plain zombie with 1100 health, tan and a bit bigger, immune to knockback peas and Hurrikale; about 1 in 4 plain zombies in Dino Marsh except Jurassic level 1 (`DinoMarsh_OnZombieInit`). The Zombot is marked by `mJurassicBully` on the dragon zombie (`IsMech(z)`), so it also works in Sandbox (`SkyCity_MakeMechasaur`). **Sandbox (v1.92):** OBJ_BULLY (unlocks on meeting one, slot 71 bit 1024), OBJ_MECHASAUR (beat Jurassic 5) on the Zombies tab, OBJ_BRONTO_STOMP (seen once, bit 2048; `DinoMarsh_SandboxStomp`) on Hazards (Full Unlock sets the dino bits 16..256, 1024 and 2048 too); the Jurassic plants show in the Plants/Upgrades tabs only once `HasSeedType`. Rewards: Primal Sunflower, Primal Peashooter, Primal Potato Mine, Perfume-shroom, Mega Chomper in the shop. |
| `src/Lawn/SandboxTiles.*` | **Sandbox TILES tab (v2.13)**, the 4th seed bank tab (`PTAB_TILES`, entries `OBJ_TILE_FIRST + TILE_TOOL_*`). Click or drag to paint a tile: Air (only Skyshooter/Spinapple/Sky Pot or things in a Sky Pot; zombies without a jetpack fall, via `IsOverSky` in SkyCity.cpp), Dirt (`GRIDSQUARE_DIRT`), Grass (v2.14: Day lawn cut-out; `SandboxTiles_IsGrass` skips the roof/Great Wall pot rule, the stone Spikeweed rule and the Sky rule in `Board::CanPlantAt`, and zombies don't fall on it on the Sky map), Water (`GRIDSQUARE_POOL`, so lily pads and swimming come for free), Roof (needs a Flower Pot, no Spikeweed), plus two overlays: Fog (Plantern/Torchwood clear it while standing; Blover, normal or Plant Food, blows placed fog away for good via `SandboxTiles_BlowFog`) and Mining zone (a zombie walking in rolls 50/50 and is moved 1 lane up or down, the other way if that's off the lawn (2 lanes in v2.13); Top Mining / Bottom Mining (v2.14, `mMineDir` -1/+1) always move it 1 lane up / down and do nothing if that lane isn't there; land shows the Digger's `anim_dig`, water shows `mod-art/mine_water.png`, Bubba's frozen hand, flipped upside down after a zombie went down). Delete removes everything placed on a tile. v2.15: night maps (`StageIsNight`) use the Night lawn (`IMAGE_BACKGROUND2`), `IMAGE_POOL_NIGHT` and the Moon roof (`IMAGE_BACKGROUND6BOSS`), and darken the rest; on 6-lane maps (Pool, Fog) the 100-tall lane pictures are cut to 85 instead of squashed, the water is cut from the middle of the pool picture (no stone rim), and fog clouds stay inside their tile. Changing the ground kills plants and gravestones on it. Tile art is cut from other lawns (unsodded dirt, `IMAGE_POOL`, roof, the Sky City picture, `IMAGE_FOG`), so Sandbox loads those resource groups too (`Board::LoadBackgroundImages`). Placement and size of the cut-outs, the Digger and the hand are guesses until a screenshot. v2.16: **Sand** (`GROUND_SAND`, drawn as tan rectangles, no art): distance to the nearest `GRIDSQUARE_POOL` square, diagonals count. 1 = Wet Sand: it crumbles into a Water tile when a plant goes on it (`SandboxTiles_OnPlantAdded` from `Board::AddPlant`, then the plant sinks) or a ground zombie walks on it. 2 = safe. 3+ = bakes on day lawns for `SAND_HOT_TICKS` (3000), then hot sand does 20 damage every 100 ticks to ground zombies on it, like a Spikeweed (zombies only). **Endangered** overlay: if its plant is eaten or squashed (`SandboxTiles_PlantDied` from `Plant::Die`), a custom map is lost (`ZombiesWon`); in Sandbox it only flashes ENDANGERED PLANT LOST!. The tiles work in Sandbox and in custom maps (`SandboxTiles_Enabled`). |
| `src/Lawn/CustomMaps.*` | **Custom Maps (v2.16)**: CUSTOM MAPS on the More menu (4th main button), then MAP EDITOR / MAP PLAYER and a list of saved maps (editor: + NEW MAP, EDIT, X deletes). Maps are text files in `<save folder>/userdata/pvz15_maps/<name>.txt` (`CustomMaps_Save`/`Load`): name, lawn (Sandbox map 0..8), sun, conveyor + belt plants, sun from sky, mowers, seed slots, tiles (lists of `TILE_TOOL_*`), plants (with fusion and backward/hypno/cardboard flags), zombies (x, row, flags incl. cloak/attacker/carrier/dragon/bully), graves/vases/ladders, waves (exact zombie list each; flag every 10th). **Editor** = the Sandbox (`gSandbox`) with `CustomMaps_EditorActive()`: a new map is all Dirt; plants, zombies and shots get one update then freeze (`CustomMaps_EditorFrozen` in `Board::UpdateGameObjects`); mines and sand don't act. WAVES / SETTINGS / SAVE sit where the speed button was. Settings: name (typed via `Board::KeyChar`), lawn (`Cheats_EditorChangeLawn` captures the lawn and rebuilds; Shift+F5 does the same), sun, conveyor (PLANTS picks the belt), sun from sky, mowers, seed slots, fill all dirt/grass/no tiles. After the first SAVE it autosaves every 1500 ticks and when leaving (`CustomMaps_SaveOnLeave` in `LawnApp::ShowGameSelector`). Dinosaurs, balls and vans aren't saved. **Player** = challenge `CHALLENGE_CUSTOM_MAP` on Adventure 1-4/2-4/3-4/4-4/5-4 by lawn (`CustomMaps_LevelForLawn`); hooks: `Cheats_PickBackground`, the Sky/Marsh/Wall map checks, `CustomMaps_OverrideWaves` after `PickZombieWaves` (Snorkel/Dolphin become Ducky Tube without a pool), `CustomMaps_OnInitLevel` at the end of `Board::InitLevel` (level's own graves removed, then tiles, items, plants, sun), placed zombies when play starts, `InitLawnMowers`, `HasConveyorBeltSeedBank` + `Challenge::UpdateConveyorBelt`, `UpdateSunSpawning`, `GetNumSeedsInBank`; `CutScene::AddFlowerPots` adds none. Untested in game as of v2.16. |
| `src/Lawn/MegaGatling.*` | The Mega Gatling Pea and its fusions, and the Mega Threepeater. |
| `src/Lawn/MegaDoom.*` | The Mega Doom-shroom: growth stages, explosion, lava tiles. |
| `src/Lawn/ModArt.*`, `ModArtData.h` | Bubba's art (above). |
| `src/ConstEnums.h` | New `SeedType`s and `StoreItem`s. |

## Content reference

### Save slots (`PlayerInfo::mPurchases`)

| Slot | Meaning |
|---|---|
| 65 | Sky City beaten (unlocks the Extra Levels tab) |
| 66 | Skyshooter |
| 67 | How many Extra Levels are beaten (0 to 5) |
| 68 | Spinapple |
| 69 | Moon Bean |
| 70 | Sky Pot |
| 71 | Air zombies met, bit flags: 1 Cloak, 2 Imp Attacker, 4 Imp Carrier, 8 Dark Dragon (beat Sky 5). Dinosaurs seen in Dino Marsh: 16 << kind (Raptor, Stego, Ptero, T-Rex, Anky). These unlock them in Sandbox. |
| 75 | Dino Marsh beaten: opens the JURASSIC MARSH tab in Extra Levels and the Marsh map (8th) in Sandbox. |
| 72 | Mega Gatling Pea (bought in the shop) |
| 73 | Mega Doom-shroom (bought in the shop) |
| 74 | Mega Threepeater (bought in the shop) |
| 76 | How many Jurassic Marsh levels are beaten (0 to 5); levels 1-4 unlock the Primal plants (`Cheats_PrimalUnlocked`) |
| 77 | Mega Chomper (bought in the shop, sold once all 5 Jurassic Marsh levels are beaten) |

Full Unlock (`Cheats_DoFullUnlock`) has to set every new slot. Add new ones there.

### New plants (SeedType order after `SEED_HURRIKALE`)

`SKYSHOOTER, SPINAPPLE, MOON_BEAN, SKY_POT, MEGA_GATLING, MEGA_DOOM, MEGA_THREEPEATER, PRIMAL_SUNFLOWER, PRIMAL_PEASHOOTER, PRIMAL_POTATOMINE, PERFUME_SHROOM, MEGA_CHOMPER`, then `NUM_SEEDS_IN_CHOOSER = 76`.
The plant definition array in `Plant.cpp` **must follow the enum order**.

- **Jurassic Marsh plants** (v1.89, `Primal.*`). No art yet: each is its plain plant tinted (amber; Perfume-shroom pink; Mega Chomper dark purple). On the board each is the plain seed type with `mMegaFusion` = its own seed type, switched at the top of `Plant::PlantInitialize` (so the Almanac too). Primal Sunflower 100 sun, 50-sun suns. Primal Peashooter 175, double-damage peas that each push back only 10 px (`mShortKnockback`, v1.96; the Mega Threepeater's top lane likewise; Skyshooter peas push 30). Any knockback pea that hits an enemy plant in Sandbox/Rebellion (`Cheats_HitPlant` -> `KnockBackPlant`, v1.97) shoves its whole tile one column back; with no room (a plant, a gravestone or the lawn edge) the plant is knocked off the map (dies). Primal Potato Mine 75, arms in 5 s, blast 1.5x wide reaching the next lanes, then a plain Potato Mine pops up in its tile. Perfume-shroom (v1.90, replaced the Primal Wall-nut; a Hypno-shroom underneath) 150, slow recharge: goes off in `Board::AddPlant` (`Primal_Planted`), hypnotizes every zombie in its lane and, via `DinoMarsh_HypnoLane`, every dinosaur there (`Dino::mHypno`: purple, stampedes back and forth along its lane (x 60..720) at 2.5 px a tick doing 60 damage a tick to zombies it touches, for `mHypnoTime` 3000 ticks, then leaves; v1.94, before that it ran straight off the lawn), then it's used up. Mega Chomper 250, $30,000, digests in 1000 ticks, bites non-swallowable zombies for 400.
- **Iceberg Lettuce, Macadamia** (a tiny untinted Wall-nut, scale 0.55), **Hurrikale** (Bubba's
  head with 6 leaves spinning in a ring).
- **Skyshooter** (Sky 1 reward). 150 sun, launch rate 75, about 12% of peas knock back. It can fly:
  plantable on sky, on water without a Lily Pad, and on the roof without a pot. It has Bubba's
  scarf, and shows the propeller (stem plus 3 spin frames) only while flying, bobbing with no shadow.
- **Spinapple** (Sky 2). 150 sun, 4000 HP, can fly. Bubba's yellow faces (a hurt face below half
  health). It deflects Imp Attacker shots back as peas at 3x damage, and it's the only plant
  that blocks those shots.
- **Moon Bean** (Sky 3). 25 sun. Deals 20 damage in a 3x3 every 150 ticks, and drops 15 sun when
  eaten. Its Plant Food does 300 in the 3x3 and drops 2 suns.
- **Sky Pot** (Sky 4). 25 sun. A Flower Pot with Bubba's leaf wings; it goes anywhere (sky, water,
  roof) and anything can sit in it. On the board it's a `SEED_FLOWERPOT` with `mSkyPot = true`.
- **Mega Threepeater** (v1.81, shop, $30,000, after all 5 Extra Levels). 325 sun, slow recharge. Danny's
  picture `mod-art/mega_threepeater.png` (cut from a screenshot). Top lane: peas that knock back;
  middle: snow peas; bottom: fire peas (`ConvertToFireball`). On the board he's a `SEED_THREEPEATER`
  with `mMegaFusion = SEED_MEGA_THREEPEATER` (converted in `Board::AddPlant`); the Threepeater heads
  still run underneath to time the shots but aren't drawn.
- **Mega Doom-shroom** (v1.79, shop, $30,000 like the Mega Gatling, sold once all 5 Extra Levels
  are beaten). 250 sun, nocturnal (sleeps in the day). Bubba's 5 pictures `mod-art/mega_doom_1..5`:
  he grows one stage every 1000 ticks (`mLaunchCounter`, saved), so 40 s to full size (twice as
  fast with a Bombard-mint). At stage 5 he shakes for 200 ticks (`mStateCountdown`), then does a
  Doom-shroom blast (radius 250, 3 rows) without killing plants or himself, and goes back to
  stage 1. The blast leaves **lava**: a crater `GridItem` with `mSeedType = SEED_MEGA_DOOM` and
  36000 ticks (6 min, a crater is 3). Only Mega Doom-shrooms can be planted on lava
  (`Board::CanPlantAt`). Puff spores (Puff, Sea, Scaredy) flying over lava turn into fireballs
  (`Projectile::Update`). Plant Food grows him to full size at once.
- **Mega Gatling Pea** (shop, $30,000, the Imitater's price, sold once all 5 Extra Levels are
  beaten). Beating Sky 5 says "Something unlocked in the shop...". Same stats as a Gatling Pea
  (250 sun, slow recharge, 4 peas a burst) but planted on his own. He has a black helmet, and
  every so often (1 in 4000 ticks) he uses Plant Food on himself. On the board he's a
  `SEED_GATLINGPEA` with `mMegaGatling = true` (like the Sky Pot); the seed type converts in
  `Board::AddPlant`.
  - **Fusion:** plant one peashooter on him (`MegaGatling_CanFuse`). Allowed: Snow Pea, Repeater,
    Threepeater, Split Pea, Gatling Pea, Skyshooter. Not allowed: Peashooter, another Mega,
    Starfruit or Torchwood (Bubba was clear the Appease-mint family isn't the fusion list). Only one
    fusion at a time; a new one replaces the old. The result is stored in `mMegaFusion`.
    His Plant Food storm follows the fusion (`MegaGatling_PlantFoodTick`): Snow freezes the lane, Repeater 2x and Gatling 3x the peas, Threepeater adds the lanes above and below, Split Pea fires backwards too, Skyshooter knocks back more often.

    | Fusion | What it does | How he looks |
    |---|---|---|
    | Snow Pea | frozen peas | icy blue all over, like a Snow Pea |
    | Repeater | 6 peas a burst | 2 gold stars on his helmet |
    | Threepeater | also fires into the lanes above and below | three heads (copies of his own) |
    | Split Pea | also fires one pea backwards per shot | the Split Pea's back head, and 3 stars |
    | Gatling Pea | 8 peas a burst | tiny Gatling Pea picture by his shoulder |
    | Skyshooter | about 12% of peas knock back | wears the Skyshooter scarf |

    During his Plant Food only the Snow Pea fusion changes anything (frozen peas). The other
    fusions' extras pause.
  - The black helmet is found by name: tracks or images containing "helmet"
    (`MegaGatling_TintHelmet`). **Reanim images can be atlas-encoded:** a transform's `mImage`
    may be a small number (`<= 1000`), not a real pointer. Decode it with
    `ReanimAtlas::GetEncodedReanimAtlas` first. Not doing so crashed the shop in v1.68.

### Sky City and the Extra Levels

- **Sky City** (a More-menu challenge): defend an airship; only the deck can be planted on.
  Zombies that reach the deck edge park there and burn the ship. Beating it sets slot 65.
- **Extra Levels tab:** 5 sky levels that unlock in order (`CHALLENGE_SKY_STORM`,
  `gChallenge.mExtraLevel`): Takeoff, Cloud Cover, Headwind, Turbulence, Dark Dragon.
- **Sky zombies** wear Bubba's jetpack tank and flames.
  - **Cloak Zombie** (Sky 2+): the cloak is a 500 HP shield that also stops magnets taking the
    jetpack.
  - **Imp Attacker** (Sky 3+): an imp riding Bubba's gold ship. It hovers at x 600 and fires 6
    shots from the ship's nose cannon. The shots fly over plants (only a Spinapple stops them) and
    hit the airship for 15 each, at the spot where zombies burn it.
  - **Imp Carrier** (Sky 3 and 4): just Bubba's green cannon flying, with no zombie on it. It
    hovers above the top lane at the right edge, has its own health (1100, kept in `mDragonHP`)
    and fires 3 imps onto the back two tiles of any lane. Those imps turn and walk right, eating
    plants from behind. When they walk off the deck into open air they open a parachute and drift
    away (`mSkyParachute`).
- **Sky 5: Zombot Dark Dragon** (boss).
  - No waves at all. The dragon arrives after about 15 seconds and every zombie comes from it: it
    dives toward one lane over the first 3 tiles (the right side) and drops 2 zombies there, or 3
    when below half health.
  - 6000 HP and can be hit from every lane, but shots pass through it while a zombie is ahead in
    the lane, and plants aim at it last.
  - Lightning: it marks 2 tiles (3 when angry) for about 1.5 seconds, then strikes each for 300 to
    the top plant.
  - The whole level is a rainstorm (rain, darker sky, thunder flashes), and mushrooms stay awake.
  - Beating it knocks out every other zombie, wins the level, and unlocks the dragon in Sandbox.
- The Almanac has entries for Cloak Zombie, Imp Attacker and Imp Carrier.

## Known gaps and open items

- **Removed plants (v2.12):** Solar Pea, Lunar Shroom, Mirror Pea and Blackberry Cannon (v2.05 to v2.11) were taken out at Danny's request. The code, art and docs went back to v2.04 (`23f78f7`); `git show 1f4c2b3` has the last version of them if they come back.

- **Mid-level saves:** PvZ-Portable's `.v4` saves write objects field by field
  (`src/Lawn/System/SaveGame.cpp`). The newest mod fields (for example `mSkyPot`, `mMegaGatling`,
  `mMegaFusion`, the dragon and carrier fields on `Zombie`) are probably not saved, so
  quitting and resuming a level may lose them. Worth checking.
- **Positions to confirm from screenshots:** the helmet stars, the Split Pea back head, the
  Threepeater extra heads and the Skyshooter scarf on the Mega Gatling; the parachute; the Imp
  Carrier's height; the dragon's lightning and dive.
- Whether the Mega Gatling's helmet actually turns black depends on the Gatling Pea reanim's
  track or image names, which haven't been confirmed.
- Balance numbers (dragon HP, lightning, Imp Attacker ship damage, Mega's self Plant Food rate)
  are first guesses.
