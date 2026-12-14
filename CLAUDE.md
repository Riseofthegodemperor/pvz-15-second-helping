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
  `src/Lawn/PlantFood.h` (currently `"2.10"`), and name the exe `PvZ-1.5-vX.YY.exe`.
- **Every commit that changes the mod must also update this file in the same commit:** what
  changed, where the code lives, and any values that were guessed rather than specified by Bubba.
  Never push code changes without the matching CLAUDE.md update.
- Hand Danny a Windows `.exe`. He can't test anything you can't build, so build before replying.
- Nobody here can see the game's data files (`main.pak` is Danny's), so positions of new
  drawings on top of the game's own art are guesses until Danny sends a screenshot. Say so.
- Danny avoids em dashes in anything he sends or posts.
- Tag mod code with a short `// PvZ 1.5:` comment where it touches upstream files, so it can
  be found and rebased later.

## Building

On Windows, MSYS2 **UCRT64** (the PATH must include `C:\msys64\ucrt64\bin` so that cc1plus.exe
can find `libz-1.dll`; without it the build fails silently with exit code 1 and no output):

```bat
set PATH=C:\msys64\ucrt64\bin;%PATH%
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_STATIC=ON
cmake --build build
strip -o PvZ-1.5-v2.10.exe build\pvz-portable.exe
copy PvZ-1.5-v2.10.exe "C:\Program Files (x86)\Steam\steamapps\common\Plants Vs Zombies\"
```

Use a `.bat` file (not a `.ps1`) because PowerShell's execution policy blocks unsigned scripts.
The bat files live in the scratchpad; example: `tools/pvz15/build_template.bat`.

The exe goes next to `main.pak` and `properties/` from a real copy of the game. Saves live in
`%APPDATA%\io.github.wszqkzqk\PvZPortable\`. The source list uses `GLOB CONFIGURE_DEPENDS`, so new
`.cpp` files are picked up automatically.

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

### Plant art auto-sizing (`PLANT_ART_VARIANTS` in `tools/pvz15/gen_modart.py`)

For the 4 new plants, `gen_modart.py` auto-generates three sized variants from the full-size
source PNG using Pillow. The source file is NOT packed directly; only the variants are:

| Variant suffix | Packed name | Target width | Used for |
|---|---|---|---|
| (none) | `solar_pea`, etc. | **70 px** | Lawn display (actual plant on board) |
| `_sm` | `solar_pea_sm`, etc. | **42 px** | Seed packet thumbnail in chooser/bank |
| `_al` | `solar_pea_al`, etc. | **100 px** | Almanac portrait |

Heights are computed by preserving the source image's aspect ratio. The `PLANT_ART_VARIANTS`
dict in gen_modart.py lists the 4 source names; images not in that dict are packed at their
saved size (e.g. `solar_beam.png` at 800x40).

### Key art files

| File | Size packed | Notes |
|---|---|---|
| `solar_pea.png` | 70/42/100 px wide (3 variants) | Bubba's Solar Pea full-size source |
| `lunar_shroom.png` | 70/42/100 px wide (3 variants) | Bubba's Lunar Shroom source |
| `mirror_pea.png` | 70/42/100 px wide (3 variants) | Bubba's Mirror Pea source |
| `blackberry_cannon.png` | 70/42/100 px wide (3 variants) | Bubba's Blackberry Cannon source |
| `solar_beam.png` | 800x40 px | Bubba's solar beam art (tapered ends); used by CHAIN_BEAM draw |
| `bubba_games_logo.png` | 800x600 | Studio logo; replaces PopCap logo at startup |
| `pvz15_title_logo.png` | 540x269 | Title screen logo; replaces IMAGE_PVZ_LOGO |
| `sky_dragon.png` | as-is | From a fan mod team -- do not share publicly without permission |
| `mega_doom_1..5.png` | as-is | Mega Doom-shroom growth stages |
| `mega_threepeater.png` | as-is | Danny's picture (cut from screenshot) |
| `jurassic_zombot.png` | as-is | Danny's Mechasaur picture |
| `gw_ox_head.png` | as-is | Great Wall boss head override |
| `gw_pot.png` | as-is | Great Wall Flower Pot skin |

`src/Lawn/SkyCityImage.h` -- Sky City board background (embedded separately, not via ModArt).
`src/Lawn/DinoMarshImage.h` -- Dino Marsh lawn, made by `tools/pvz15/gen_dinomarsh.py <picture>`
(scales one tile to 80x100; the script prints where the top-left goes, which must match
`DINO_IMAGE_X/Y` in `DinoMarsh.cpp`).

## Where things are

| File | What it holds |
|---|---|
| `src/Lawn/PlantFood.*` | The original Plant Food mod: PvZ2-style Plant Food for every plant, glowing zombies drop it, the bank and Crazy Dave slots, Zen Garden fertilizer, Boosted plants. Also `PLANTFOOD_MOD_VERSION`. |
| `src/Lawn/Families.*` | PvZ2 plant families and the 12 Power Mints, the two-page seed chooser, almanac listing logic, and the **new plants' names, shop items, Crazy Dave text and almanac text**. `Family_IsNewPlant` controls what goes on almanac page 2. |
| `src/Lawn/Cheats.*` | Options > Cheats: Full Unlock (clones the save) and Sandbox (zombie bar, spawn toggles, map cycling; tabs: Zombies/Hazards on the bar via `ZombieBarEntries`, Plants/Upgrades/Items on the seed bank via `PlantBankEntries`, items are `ITEM_ENTRY + OBJ_*`). The More menu challenges (Friendly Fire, Ambush, Rebellion, Sleep Deprived, Giga Gathering, Inflation, Good Choice, Endangered, Mirror), Sky City, and the Extra Levels (`gExtraLevels`). `gChallenge` holds per-board challenge state and is reset by `ResetChallengeBoardState()`. Challenges can also be played on an Extra Level (v1.98): the level picker has a row of SKY 1-5 and DINO 1-5 buttons (`WorldLevelButton`, open once that level is open in Extra Levels) that set `gChallenge.mWorld` (CHALLENGE_SKY_STORM / CHALLENGE_DINO_MARSH) next to `mType`; world checks go through `InWorld()`. Beating one gives no Extra Level rewards. **Great Wall** (v1.99, CHALLENGE_GREAT_WALL, all in `Cheats.cpp`): the third Extra Levels tab (PAGE_GREAT_WALL), opened by the TRAVEL TO GREAT WALL button on the Chinese zombies at the bottom of the Achievements screen (`Cheats_TravelToGreatWall`). mPurchases[78] bits: 1 open, 2 pot skin won, 4 skin on, 8/16 Almanac hints shown; [79] levels beaten. 5 levels on day Adventure levels 1-4, 1-6..1-9 (flat) with Danny's map (`tools/pvz15/great_wall_map.jpg` -> `gen_greatwall.py` -> `GreatWallImage.h`, drawn by `Cheats_DrawGreatWallBackdrop`), zombies per level in `Cheats_SkyPickZombies`. Everything needs a Flower Pot (`Board::CanPlantAt`, 3 columns of pots to start in `CutScene::AddFlowerPots`). Level 5: no waves, Dr. Zomboss spawns after 1000 ticks with the Ox-Demon King head (`Cheats_GreatWallBossLook`: image overrides on Boss_head etc. from `mod-art/gw_ox_head.png`, driver hidden); `Zombie::BossDie` -> `Cheats_GreatWallBossDied` ends the level. Level 1 gives the Flower Pot skin (`mod-art/gw_pot.png` on Pot_top, `Cheats_SkinFlowerPot`), always used on the Great Wall; the Almanac shows two one-time hints and a SKIN/NORMAL arrow on the Flower Pot. **Sandbox (v2.00):** a 9th map, Wall (SANDBOX_GREAT_WALL_MAP, open once traveled there; `Cheats_IsGreatWall()` is true on it, so pots are needed and look like the Great Wall ones), and OBJ_OX_ZOMBOSS on the Zombies tab (beat Great Wall 5): a Dr. Zomboss with `mJurassicBully` set, which on a ZOMBIE_BOSS means the Ox-Demon King look anywhere. |
| `src/Lawn/SkyCity.cpp` | Everything in the sky: jetpacks and falling, Cloak Zombies, Imp Attackers, Imp Carriers and their parachuting imps, the Dark Dragon boss, the Sky 5 storm. |
| `src/Lawn/DinoMarsh.*` | The Dino Marsh challenge (CHALLENGE_DINO_MARSH, its own card after Sky City, one set level played like 1-9): a herd of five dinosaurs (Raptor, Stegosaurus, Pterodactyl, T-Rex, Ankylosaurus), one per lane, with waves 3, 7, 11... Placeholder shapes until there's art. The JURASSIC MARSH tab of Extra Levels (PAGE_JURASSIC, next to the SKY CITY tab) plays the same challenge with `gChallenge.mExtraLevel` = level number (`Cheats_JurassicLevel()`); 5 levels (`kJurassicAdventure` = Adventure 1-4, 1-6, 1-7, 1-8, 1-9), opened in order. Level 1 is the easy one (herds at waves 4 and 10, lower limits); 2 is the normal herd every 4 waves; 3 every 3; 4 from wave 2, every 3, stays 60 s; 5 is a boss fight (v1.91): the Zombot Dinotronic Mechasaur (Danny's picture `mod-art/jurassic_zombot.png`, cut from an icon) is the Sky 5 dragon code (`mSkyDragon`, `SkyCity.cpp`, `IsMech()` = Jurassic level 5) standing at the right instead of flying, no waves (`Cheats_BlocksZombieSpawning`). Its attack calls a Brontosaurus foot onto the 3x3 with the most plants: every plant and zombie there dies and `DinoMarsh_AddFootprint` blocks planting there for 700 ticks (checked in `Board::CanPlantAt`). It also calls in zombies (half the plain ones Bullies) and sometimes a herd (`DinoMarsh_CallHerd`). **Bully Zombie** (`Zombie::mJurassicBully`, saved): a plain zombie with 1100 health, tan and a bit bigger, immune to knockback peas and Hurrikale; about 1 in 4 plain zombies in Dino Marsh except Jurassic level 1 (`DinoMarsh_OnZombieInit`). The Zombot is marked by `mJurassicBully` on the dragon zombie (`IsMech(z)`), so it also works in Sandbox (`SkyCity_MakeMechasaur`). **Sandbox (v1.92):** OBJ_BULLY (unlocks on meeting one, slot 71 bit 1024), OBJ_MECHASAUR (beat Jurassic 5) on the Zombies tab, OBJ_BRONTO_STOMP (seen once, bit 2048; `DinoMarsh_SandboxStomp`) on Hazards (Full Unlock sets the dino bits 16..256, 1024 and 2048 too); the Jurassic plants show in the Plants/Upgrades tabs only once `HasSeedType`. Rewards: Primal Sunflower, Primal Peashooter, Primal Potato Mine, Perfume-shroom, Mega Chomper in the shop. |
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
| 72 | Mega Gatling Pea (bought in the shop) |
| 73 | Mega Doom-shroom (bought in the shop) |
| 74 | Mega Threepeater (bought in the shop) |
| 75 | Dino Marsh beaten: opens the JURASSIC MARSH tab in Extra Levels and the Marsh map (8th) in Sandbox. |
| 76 | How many Jurassic Marsh levels are beaten (0 to 5); levels 1-4 unlock the Primal plants (`Cheats_PrimalUnlocked`) |
| 77 | Mega Chomper (bought in the shop, sold once all 5 Jurassic Marsh levels are beaten) |
| 78 | Great Wall bits: 1 open, 2 pot skin won, 4 skin on, 8/16 Almanac hints shown |
| 79 | Great Wall levels beaten (0-5) |

Full Unlock (`Cheats_DoFullUnlock`) has to set every new slot. Add new ones there.

### New plants (SeedType order after `SEED_HURRIKALE`)

`SKYSHOOTER, SPINAPPLE, MOON_BEAN, SKY_POT, MEGA_GATLING, MEGA_DOOM, MEGA_THREEPEATER,
PRIMAL_SUNFLOWER, PRIMAL_PEASHOOTER, PRIMAL_POTATOMINE, PERFUME_SHROOM, MEGA_CHOMPER,
SEED_SOLAR_PEA, SEED_LUNAR_SHROOM, SEED_MIRROR_PEA, SEED_BLACKBERRY_CANNON`

then `NUM_SEEDS_IN_CHOOSER = 80` (was 76 before the 4 new plants).
The plant definition array in `Plant.cpp` **must follow the enum order**.

#### The 4 new Bubba plants (v2.06+)

All 4 live in the Bubba-designed section of Plant.cpp (definitions at lines 293-296), with
projectile type assignment in `Plant::GetProjectileType` (~line 5100) and lobbing logic in
`Plant::Fire` (~line 5041). Their almanac text and Crazy Dave dialogue are in `Families.cpp`
(lines ~329-370 and ~184-191). Almanac page 2 lists them via `Family_IsNewPlant`.

**Solar Pea** (`SEED_SOLAR_PEA`)
- 500 sun, 5000-tick refresh (*guessed*), launch rate 150 (*guessed*)
- Reanim: `REANIM_PEASHOOTER` (uses the peashooter animation; art tinted by modart)
- Art: `mod-art/solar_pea.png` -- packed at 70/42/100px by gen_modart.py
- Primary: `PROJECTILE_CHAIN_BEAM` -- a golden beam that pierces every zombie in the lane
  - In `Projectile::FindCollisionTarget`: skips zombies where `mJustGotShotCounter > 0` so the
    beam doesn't re-hit a zombie it already passed through
  - In `Projectile::DoImpact`: does not call `Die()` for CHAIN_BEAM; the projectile travels to
    the right edge naturally
  - Splits to adjacent rows: in `DoImpact` (~line 1052), spawns a new CHAIN_BEAM in row above
    and/or below, but only if a zombie exists in that adjacent row (zombie-presence check added
    to prevent spurious splits). Check radius: `aZombie->mPosX > mPosX - 120.0f` (*guessed*).
  - Draw: in `Projectile::Draw`, special-cased after the lettuce check. Uses `ModArt_Get("solar_beam")`
    (Bubba's 800x40 beam art with tapered ends). Draws from plant origin to leading edge:
    `aBeamWidth = mProjectileAge * mVelX`; `Rect aDst(-aBeamWidth, centered, aBeamWidth, aBH)`.
    This stretches the image to fill the traveled distance, like Pokemon's Hyper Beam.
  - `ModArt.h` must be `#include`d in `Projectile.cpp` (added in v2.09).
- Secondary: lobbed sun-bomb (`WEAPON_SECONDARY`), `PROJECTILE_CHAIN_BEAM` lobbed
- Lore: Solar Pea and Fire Pea are in love; Solar Pea and Lunar Shroom hate each other
  (rivalry lore only, no gameplay effect)

**Lunar Shroom** (`SEED_LUNAR_SHROOM`)
- 300 sun, 3000-tick refresh (*guessed*), launch rate 100 (*guessed*)
- Nocturnal mushroom (sleeps in daytime unless a Coffee Bean is used)
- Reanim: `REANIM_PUFFSHROOM`; mPacketIndex = 20 (puffshroom packet)
- Art: `mod-art/lunar_shroom.png` -- packed at 70/42/100px
- Primary: `PROJECTILE_PUFF` type, `MOTION_STRAIGHT` (not MOTION_PUFF -- that was removed in
  v2.07 because MOTION_PUFF kills the projectile after 75 ticks/~250px range; now full lane)
  - Projectile should visually be a mini puffshroom, not a plain pea -- **not yet implemented**
- Secondary: lobbed puff (`WEAPON_SECONDARY`)
- Lore: hates Solar Pea (jealous because Solar Pea and Fire Pea are together)

**Mirror Pea** (`SEED_MIRROR_PEA`)
- 225 sun, 750-tick refresh (*guessed*), launch rate 150 (*guessed*)
- Reanim: `REANIM_PEASHOOTER`; mPacketIndex = 0
- Art: `mod-art/mirror_pea.png` -- packed at 70/42/100px
- Primary: `PROJECTILE_GLASS_SHARD`, `mGlass = true` -- fires glass shards forward only
- Note: a backward shot was added in v2.07 and removed again (Bubba wanted forward only)

**Blackberry Cannon** (`SEED_BLACKBERRY_CANNON`)
- 125 sun, 2000-tick refresh (*guessed*), launch rate 200 (*guessed*)
- Reanim: `REANIM_CABBAGEPULT`; mPacketIndex = 11
- Art: `mod-art/blackberry_cannon.png` -- packed at 70/42/100px
- Primary: `PROJECTILE_BLACKBERRY`, lobbed (`MOTION_LOBBED`), `aMinCollisionZ = -30.0f`
  (matches cabbage/kernel, set in the aMinCollisionZ block in `Projectile.cpp` ~line 637)
- Fires a 3x3 berry splash on impact (*guessed -- exact AoE radius unconfirmed*)

#### Existing new plants (Sky City and earlier)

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
    Starfruit or Torchwood. Only one fusion at a time; a new one replaces the old. The result is
    stored in `mMegaFusion`. His Plant Food storm follows the fusion (`MegaGatling_PlantFoodTick`):
    Snow freezes the lane, Repeater 2x and Gatling 3x the peas, Threepeater adds the lanes above
    and below, Split Pea fires backwards too, Skyshooter knocks back more often.

    | Fusion | What it does | How he looks |
    |---|---|---|
    | Snow Pea | frozen peas | icy blue all over, like a Snow Pea |
    | Repeater | 6 peas a burst | 2 gold stars on his helmet |
    | Threepeater | also fires into the lanes above and below | three heads (copies of his own) |
    | Split Pea | also fires one pea backwards per shot | the Split Pea's back head, and 3 stars |
    | Gatling Pea | 8 peas a burst | tiny Gatling Pea picture by his shoulder |
    | Skyshooter | about 12% of peas knock back | wears the Skyshooter scarf |

  - The black helmet is found by name: tracks or images containing "helmet"
    (`MegaGatling_TintHelmet`). **Reanim images can be atlas-encoded:** a transform's `mImage`
    may be a small number (`<= 1000`), not a real pointer. Decode it with
    `ReanimAtlas::GetEncodedReanimAtlas` first. Not doing so crashed the shop in v1.68.
- **Jurassic Marsh plants** (v1.89, `Primal.*`). No art yet: each is its plain plant tinted (amber;
  Perfume-shroom pink; Mega Chomper dark purple). On the board each is the plain seed type with
  `mMegaFusion` = its own seed type, switched at the top of `Plant::PlantInitialize` (so the
  Almanac too). Primal Sunflower 100 sun, 50-sun suns. Primal Peashooter 175, double-damage peas
  that each push back only 10 px (`mShortKnockback`, v1.96). Primal Potato Mine 75, arms in 5 s,
  blast 1.5x wide reaching the next lanes, then a plain Potato Mine pops up in its tile.
  Perfume-shroom (v1.90) 150, slow recharge: hypnotizes every zombie in its lane on planting,
  then is used up. Mega Chomper 250, $30,000, digests in 1000 ticks, bites non-swallowable
  zombies for 400.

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

## Current status (v2.10)

### What's working

- Solar Pea fires PROJECTILE_CHAIN_BEAM; beam pierces all zombies in the lane; beam only
  splits to adjacent rows when a zombie is actually there.
- Solar Pea beam draws using Bubba's golden beam art (`solar_beam.png`).
- Lunar Shroom fires PROJECTILE_PUFF with MOTION_STRAIGHT (full lane range, not short range).
- Mirror Pea fires PROJECTILE_GLASS_SHARD forward only.
- Blackberry Cannon has `aMinCollisionZ = -30.0f` so the arc collision triggers correctly.
- All 4 plants have art at 70/42/100px sizes packed in the exe.
- All 4 plants have almanac text and Crazy Dave dialogue in Families.cpp (~line 329).
- Lunar Shroom and Solar Pea rivalry lore is in the almanac text.

### Known bugs (fix pending in v2.11)

1. **Almanac -- 4 new plants don't appear**
   - Root cause: `Family_IsNewPlant` in `Families.cpp:149` only covers
     `SEED_ICEBERG_LETTUCE <= x <= SEED_MEGA_CHOMPER`. The 4 new plants come after MEGA_CHOMPER
     in the enum so the function returns false for all of them.
   - `AlmanacListsSeed` (`AlmanacDialog.cpp:172`) returns `x < NUM_ALMANAC_SEEDS || IsNewPlant(x)`;
     since IsNewPlant is false and they're above NUM_ALMANAC_SEEDS, they never appear.
   - Fix: extend the range in `Family_IsNewPlant` to `<= SEED_BLACKBERRY_CANNON`.

2. **Blackberry Cannon -- always shoots to fixed x=700, ignores zombie position**
   - Root cause: the cabbagepult firing branch (`Plant.cpp:3700`) lists CABBAGEPULT, ICEBERG_LETTUCE,
     KERNELPULT, MELONPULT, WINTERMELON but not BLACKBERRY_CANNON. It falls through to
     `Fire(nullptr, mRow, WEAPON_PRIMARY)` with a null zombie pointer.
   - In `Plant::Fire`, when `theTargetZombie == nullptr` the lobbing code uses
     `aRangeX = 700.0f - aOriginX` (Plant.cpp:5321) -- a fixed position.
   - Fix: add `SEED_BLACKBERRY_CANNON` to the `else if` condition at Plant.cpp:3700.

3. **Solar Pea beam starts off-screen left instead of from the plant**
   - Root cause: v2.10 draws with the beam image's right edge at the projectile position
     (`Rect aDst(-aBW, ...)`) so the 800px image extends 800px to the left of the leading tip.
     The plant is near the left edge, so most of the image is off-screen.
   - Fix: draw from plant-to-current-position: `aBeamWidth = max(1, (int)(mProjectileAge * mVelX));
     Rect aDst(-aBeamWidth, ..., aBeamWidth, aBH)`. This stretches the image to fill whatever
     distance the beam has traveled (Hyper Beam style -- beam grows from plant to tip).

4. **Mirror Pea -- backward shot**
   - Root cause: v2.07 added a backward PROJECTILE_GLASS_SHARD in `Plant::Fire` at lines 5276-5287.
     Bubba only wants forward shots.
   - Fix: remove that block entirely.

5. **Lunar Shroom projectile shows pea sprite, not puffshroom**
   - Root cause: PROJECTILE_PUFF type is set, but `Projectile::Draw` has no special case for it
     and falls through to the standard pea image draw.
   - Fix: add a draw branch for PROJECTILE_PUFF from LUNAR_SHROOM that uses the puffshroom image.
     (Exact image source TBD -- could use IMAGE_PLANT_PUFFSHROOM from game resources or a modart.)

6. **Seed packet card images look bad**
   - Root cause: the auto-scaled `_sm` (42px) and `_al` (100px) variants in gen_modart.py are
     scaled from Bubba's full-size source PNG. If the source art has text, fine details or
     doesn't scale well, the small versions look pixelated or blurry.
   - Fix: Bubba needs to draw dedicated small-size card art, OR the source PNGs need to be
     higher-quality drawings that scale cleanly.

### Fixes tried that did not work / should not be repeated

- **CHAIN_BEAM as stretched pea (v2.08):** The draw code drew the pea image at 72x9px with a
  golden tint. It just looked like a golden pea, not a beam. Replaced by beam art in v2.09.
- **CHAIN_BEAM centered on projectile (v2.09):** Drew the 800px beam centered (`-aBW/2`), so
  400px extended behind the plant and 400px ahead. Looked like beam was coming from behind the
  plant. Changed to right-edge-at-projectile in v2.10.
- **CHAIN_BEAM right-edge at projectile (v2.10):** Drew 800px beam with right edge at projectile
  position. Beam appeared to come in from off the left edge of the map. The correct fix is the
  growing-width approach (see bug 3 above).
- **aMinCollisionZ for BLACKBERRY (v2.07):** Was supposed to fix the cannon shooting over zombies,
  but the real root cause is the null target zombie (bug 2). The aMinCollisionZ fix is still
  correct to keep (it prevents late arc collision) but was not sufficient on its own.
- **Mirror Pea backward shot (v2.07):** Added then removed. Bubba confirmed forward only.
- **MOTION_PUFF for LUNAR_SHROOM primary:** Was applied in early versions. Removed in v2.07
  because MOTION_PUFF kills the projectile after 75 ticks (~250px), making Lunar Shroom
  short-range. Primary shot should use MOTION_STRAIGHT.

## Guessed values (not specified by Bubba)

These are first guesses that need Bubba's confirmation. Document any change here.

| Plant / Feature | Value | Notes |
|---|---|---|
| Solar Pea sun cost | 500 | Not confirmed |
| Solar Pea refresh time | 5000 ticks | Not confirmed |
| Solar Pea launch rate | 150 | Not confirmed |
| Lunar Shroom sun cost | 300 | Not confirmed |
| Lunar Shroom refresh time | 3000 ticks | Not confirmed |
| Lunar Shroom launch rate | 100 | Not confirmed |
| Mirror Pea sun cost | 225 | Not confirmed |
| Mirror Pea refresh time | 750 ticks | Not confirmed |
| Mirror Pea launch rate | 150 | Not confirmed |
| Blackberry Cannon sun cost | 125 | Not confirmed |
| Blackberry Cannon refresh time | 2000 ticks | Not confirmed |
| Blackberry Cannon launch rate | 200 | Not confirmed |
| Blackberry Cannon AoE | 3x3 (*code uses same as cabbage*) | Not confirmed |
| Chain beam adjacent-row split check | `aZombie->mPosX > mPosX - 120.0f` | The 120px look-back range is guessed |
| Chain beam pierce cooldown | Uses `mJustGotShotCounter` (set to 25 by damage code) | Not a separate setting; relies on existing zombie flash counter |
| Lunar Shroom mushroom damage (secondary) | Same as puffshroom secondary | Not confirmed |
| Mirror Pea glass shard damage | Same as standard GLASS_SHARD | Not confirmed |
| Dragon HP | 6000 | First guess |
| Dragon lightning damage | 300 per tile | First guess |
| Imp Attacker ship damage | 15 per shot | First guess |
| Mega Gatling self-Plant-Food rate | 1 in 4000 ticks | First guess |
| Doom-shroom blast radius | 250 | First guess |
| Lava tile duration | 36000 ticks (6 min) | First guess |
| Perfume-shroom hypno duration | 3000 ticks | First guess |
| Bully Zombie health | 1100 | First guess |

## Known gaps and open items

- **Mid-level saves:** PvZ-Portable's `.v4` saves write objects field by field
  (`src/Lawn/System/SaveGame.cpp`). The newest mod fields (for example `mSkyPot`, `mMegaGatling`,
  `mMegaFusion`, the dragon and carrier fields on `Zombie`, the new 4 plant fields) are probably
  not saved, so quitting and resuming a level may lose them. Worth checking.
- **Positions to confirm from screenshots:** the helmet stars, the Split Pea back head, the
  Threepeater extra heads and the Skyshooter scarf on the Mega Gatling; the parachute; the Imp
  Carrier's height; the dragon's lightning and dive.
- Whether the Mega Gatling's helmet actually turns black depends on the Gatling Pea reanim's
  track or image names, which haven't been confirmed.
- Lunar Shroom projectile image: needs a draw branch for the puffshroom sprite (bug 5 above).
- Seed packet card art for the 4 new plants looks bad at small sizes (bug 6 above).
