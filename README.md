# PvZ 1.5: Second Helping

<div align="center">
  <img src="mod-art/pvz15_title_logo.png" alt="PvZ 1.5: Second Helping" width="450">
</div>

**PvZ 1.5** is a fan-made mod of *Plants vs. Zombies: Game of the Year Edition*. It keeps the whole original game and adds new worlds, plants, zombies, bosses, challenges and a Sandbox mode on top.

It runs on [PvZ-Portable](https://github.com/wszqkzqk/PvZ-Portable), an open-source C++ remake of the game's engine. The original PvZ-Portable readme is kept in [README-PvZ-Portable.md](README-PvZ-Portable.md).

> You need your own copy of *Plants vs. Zombies: GOTY Edition* (for example from [Steam](https://store.steampowered.com/app/3590/Plants_vs_Zombies_GOTY_Edition/)). This repository has no game art, sound or music from the original game. It is a non-commercial fan project and is not made or endorsed by PopCap Games or Electronic Arts.

---

## What's new

### Extra Levels

Three new worlds in the **MORE** menu's **Extra Levels** page, each with 5 levels that open in order and a boss at the end.

- **Sky City:** defend an airship in the clouds. Zombies fly in on jetpacks, and new ones show up: the Cloak Zombie, the Imp Attacker (an imp in a gold ship that shoots at your airship) and the Imp Carrier (a flying cannon that fires imps behind your plants). Level 5 is a rainstorm fight against the **Zombot Dark Dragon**.
- **Jurassic Marsh:** a swamp where dinosaurs (Raptor, Stegosaurus, Pterodactyl, T-Rex, Ankylosaurus) help the zombies by kicking, flinging and carrying them. Watch out for the tough Bully Zombie. Level 5 is the **Zombot Dinotronic Mechasaur**, with a Brontosaurus that stomps your plants.
- **Great Wall:** a flat stone wall where every plant needs a Flower Pot. Open it from the **TRAVEL TO GREAT WALL** button at the bottom of the Achievements screen. Level 5 is Dr. Zomboss as the **Ox-Demon King**. Beating level 1 unlocks a Great Wall Flower Pot skin, which you can switch on and off in the Almanac.

<table><tr><td align="center"><img src="mod-art/sky_dragon.png" height="80"><br>Zombot Dark Dragon</td><td align="center"><img src="mod-art/imp_ship.png" height="80"><br>Imp Attacker's ship</td><td align="center"><img src="mod-art/jurassic_zombot.png" height="80"><br>Zombot Mechasaur</td><td align="center"><img src="mod-art/gw_ox_head.png" height="80"><br>Ox-Demon King</td><td align="center"><img src="mod-art/gw_pot.png" height="80"><br>Great Wall pot</td></tr></table>

### New plants

- **Sky plants:** Skyshooter, Spinapple (bats Imp Attacker shots back), Moon Bean and Sky Pot, won in Sky City.
- **Primal plants:** Primal Sunflower, Primal Peashooter, Primal Potato Mine and Perfume-shroom (hypnotizes dinosaurs), won in Jurassic Marsh.
- **Mega plants** from the shop: Mega Gatling Pea (fuse other peashooters onto him for new powers), Mega Doom-shroom (grows, blasts and leaves lava), Mega Threepeater and Mega Chomper.
- **More plants:** Iceberg Lettuce, Macadamia and Hurrikale.
- **Plant Food** for every plant, with its own power for each one.

<table><tr><td align="center"><img src="mod-art/spinapple.png" height="80"><br>Spinapple</td><td align="center"><img src="mod-art/moon_bean.png" height="80"><br>Moon Bean</td><td align="center"><img src="mod-art/hurrikale_head.png" height="80"><br>Hurrikale</td><td align="center"><img src="mod-art/mega_doom_5.png" height="80"><br>Mega Doom-shroom</td><td align="center"><img src="mod-art/mega_threepeater.png" height="80"><br>Mega Threepeater</td></tr></table>

### Challenges

New challenges in the MORE menu: Friendly Fire, Ambush, Rebellion, Sleep Deprived, Giga Gathering, Inflation, Good Choice, Endangered, Mirror, Sky City and Dino Marsh. Most can also be played on the Extra Levels' maps.

### Sandbox

Build any lawn and spawn any zombie. Pick a map (Day, Night, Pool, Fog, Roof, Moon, and Sky, Marsh and Wall once unlocked), place plants and zombies freely, and set off hazards. The bosses, dinosaurs and new zombies join the Sandbox as you beat them. In Sandbox and Rebellion, plants can fight each other.

### Other

- New Almanac entries for the new plants and zombies.
- A **Full Unlock** option for trying everything at once.

---

## Playing it

1. Build the game (see below), or use a `PvZ-1.5-vX.YY.exe` you were given.
2. Put the exe in your *Plants vs. Zombies* folder, next to `main.pak` and the `properties` folder.
3. Run it.

Saves are stored in `%APPDATA%\io.github.wszqkzqk\PvZPortable\` on Windows.

## Building on Windows

Install [MSYS2](https://www.msys2.org/), open the **UCRT64** shell, then run:

```bash
pacman -S --needed base-devel mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-gcc \
  mingw-w64-ucrt-x86_64-libjpeg-turbo mingw-w64-ucrt-x86_64-libopenmpt mingw-w64-ucrt-x86_64-libpng \
  mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-sdl3 mingw-w64-ucrt-x86_64-sdl3-mixer
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_STATIC=ON
cmake --build build
strip -o PvZ-1.5.exe build/pvz-portable.exe
```

Other systems build the same way as PvZ-Portable: see "Building from Source" in [README-PvZ-Portable.md](README-PvZ-Portable.md).

All the mod's work is on the `pvz-1.5` branch. Mod changes in the engine's own files are marked with `// PvZ 1.5:` comments, and the mod's new pictures are in `mod-art/`.

---

## Credits and license

- **PvZ-Portable** by wszqkzqk and its contributors, the engine this mod is built on.
- **Plants vs. Zombies** and all its original art, sound and music belong to PopCap Games and Electronic Arts.

The code is licensed under the [GNU Lesser General Public License v3.0 or later](https://www.gnu.org/licenses/lgpl-3.0.html), the same as PvZ-Portable. See `LICENSE` and `COPYING`. Portions of `src/SexyAppFramework` come from the PopCap Games Framework, © 2005-2009 PopCap Games, Inc. (http://popcapframework.sourceforge.net/).
