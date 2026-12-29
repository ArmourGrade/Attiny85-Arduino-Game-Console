# ARMOUR GRADE games for the Cosmo console

| Game | Left button | Right button |
|---|---|---|
| **Nova Trooper** - run-and-gun, 10 levels, 10 bosses | Jump (again in the air: double jump) | Shoot (hold: rapid fire) |
| **Nebula Patrol** - space shooter, 10 sectors, 3 guardians | Fly left | Fly right |
| **Tinker Trek** - platform game, 10 levels | Roll left | Roll right |
| **Prism Raider** - tank raid, 10 mazes | Turn left | Turn right |
| **Comet Hauler** - side-scrolling space shooter, 10 routes, 5 gatekeepers | Fly up | Fly down |
| **Cosmo Snake** - 10 levels, each faster, new walls | Turn left | Turn right |

The chip holds one game at a time. Each saves its high score.

**Nova Trooper:** you run automatically. Jump over holes and shots. The star gives triple shot until
you are hit, the heart gives a life. After a game over, LEFT on the title screen continues
at the level you reached, RIGHT starts again (this is forgotten when you switch off).

**Nebula Patrol:** press both buttons together to shoot, and keep them down for rapid fire; the ship holds
still while it shoots. If you are hit, a nova pulse goes off by itself, clears the screen and saves the life;
you start with two. Catch the falling boxes for a life, twin shot or another pulse.

**Tinker Trek:** hold one button to roll that way and tap the other to jump (keep it down to jump
higher). Press both together to jump straight up.
Tap jump again in the air for a compressed-air boost, once per take-off; it uses a little charge. Bounce on bugs, avoid the spiky burrs and the zappers,
use the springs. The charge drains all the time, faster on every level, with fewer
batteries from level 4 and again from level 7, and quicker bugs and zappers: grab batteries, then jump and land
on top of the dock to finish the level.
After a game over, LEFT on the title screen continues at the level you reached.

**Prism Raider:** the tank drives by itself and stops at walls. Tap to turn, press both buttons together to
stop and shoot. Smash every reactor to finish the maze; until then they keep building enemy tanks. Prisms
(the slanted blocks) bend shots round corners, and some reactors can only be hit that way. Your tank takes
three hits. Crates can hide a repair kit. After a game over, LEFT on the title screen continues at the same maze.

**Comet Hauler:** press both buttons together to hold steady and shoot. Fly into drifting pods to tow up to
three: each one is an extra gun and takes a hit for you. Pods still in tow at the end pay a bonus, and three
earn a bonus ship. Keep off the comet surface. After a game over, LEFT on the title screen continues at the same route.

**Cosmo Snake:** eat 8 stars to finish a level. Level 10 is endless.

## Put a game on the chip

1. In the Arduino IDE, open File > Preferences and add this Boards Manager URL:
   `http://drazzy.com/package_drazzy.com_index.json`
2. In Tools > Board > Boards Manager install **ATTinyCore**.
3. Open `Nova_Trooper/Nova_Trooper.ino`, `Nebula_Patrol/Nebula_Patrol.ino`,
   `Tinker_Trek/Tinker_Trek.ino`, `Prism_Raider/Prism_Raider.ino`, `Comet_Hauler/Comet_Hauler.ino` or `Cosmo_Snake/Cosmo_Snake.ino`.
   Keep `nebula.h` and `art.h` in the same folder as the `.ino`.
4. Choose board **ATtiny25/45/85 (No bootloader)**, chip **ATtiny85**, clock **8 MHz (internal)**.
5. Click Verify first. It must report no more than 8192 bytes of program and 512 bytes of memory.
6. Choose your programmer, put the chip in it, and use Sketch > Upload Using Programmer.

"Burn Bootloader" is not needed on a factory-fresh chip: the game sets its own speed to 8 MHz.
If the chip was used before with a 16 MHz or crystal setting, burn the bootloader once with
8 MHz (internal) selected to restore it. That also decides whether high scores survive re-flashing.

## Change things

- Buttons reversed: swap `BTN_LEFT` and `BTN_RIGHT` in `nebula.h`.
- Snake speed: `pace += 14 + level * 3` in `playLevel`.
- Tinker Trek difficulty: `drain > 17 - level` in `moveHero` (keep the number above 10; higher is easier).
- Nova Trooper lives: `lives = 4` in `main`. Boss strength: `bossHp = 16 + level * 5`.
- Prism Raider: tanks per game `lives = 4` in `main`; how often reactors build `buildT = 130 - level * 7`.
- Comet Hauler: ships `lives = 3` in `main`; how often enemies come `spawnT = 46 - level * 2`.
