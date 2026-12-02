# COAL_Project_BCS-3F-_25F-0705_25F-0572
# Super Mario Engine

**EL2003 – Computer Organization and Assembly Language · Semester Project**

A side-scrolling platform game written entirely in 16-bit x86 Assembly. It runs in Real Mode as a single `.COM` program, assembled with NASM and played in DOSBox. Everything on screen (graphics, keyboard input, timing, physics and game rules) is built from scratch with no libraries or game engines.

---

## Team

| Name | Roll Number | Modules |
|---|---|---|
| *AHMAD RAZA KHAN* | 25F-0572 | 1, 3, 6, 7, 8, 9, 10 – program skeleton, level map, camera, keyboard and timer interrupts, physics, collision |
| *IZZAH INAYAT* | 25F-0705 | 2, 4, 5, 11, 12, 13, 14, 15 – video and drawing, sprites, frame buffer, enemies, blocks and power-ups, score and HUD, game states, win/lose and exit |

**Section:** *BCS-3F* · **Lab Instructor:** *SHAHZAD TANVEER*

---

## Features

- One complete level: 60 × 12 tiles (3 screens wide) with ground, pits, pipes, bricks, "?" blocks, coins, stairs and a flag pole
- Walking, running, and variable-height jumping, with gravity, momentum and friction in 8.8 fixed-point
- Scrolling camera that follows Mario past the middle of the screen, never scrolls back, and stops at the end of the level
- Small and Super Mario forms with a health system (HP 1 / 2) and 2 seconds of blinking invulnerability after a hit
- Goombas and Koopa Troopas, with stationary and sliding shells
- Coins, coin blocks, mushroom blocks and breakable bricks
- Scoring that follows the manual: stomp chain (100 → 8000 → 1-UP), shell kills, flag-pole height bonus and time bonus
- HUD showing score, coins, world, time, lives and health hearts
- Title, Playing, Paused, Dying, Life-lost, Level-complete and Game-over screens
- Flicker-free drawing through an off-screen frame buffer
- Custom keyboard (INT 09h) and timer (INT 08h) interrupt handlers
- Restart without relaunching, and a clean exit that restores DOS

---

## Repository Contents

| File | Description |
|---|---|
| `mario.asm` | Main program: constants, variables, start-up and exit, keyboard and timer handlers, map lookup, physics, collision, camera, enemy movement |
| `gameplay.inc` | Scoring, blocks, combat, game states, drawing routines and HUD (included by `mario.asm`) |
| `level.inc` | Level map, 60 × 12 tiles. Each row has a picture of the level in its comment |
| `art.inc` | Tiles, sprites and a 5 × 7 bitmap font, all original artwork |
| `build.bat` | Builds `MARIO.COM` with NASM on Windows |
| `MARIO.COM` | Ready-to-run game |
| `PLAY.bat` | Starts the game in DOSBox with a double-click |
| `mario.conf` | DOSBox configuration used by `PLAY.bat` |
| `HOW TO PLAY.txt` | Short guide for players |

---

## Requirements

- [NASM](https://www.nasm.us/) 2.x for Windows (needed only to rebuild)
- [DOSBox](https://www.dosbox.com/) 0.74-3 or later

---

## Build

On Windows, from the project folder:

```bat
build.bat
```

or run NASM directly:

```bat
nasm -f bin mario.asm -o MARIO.COM
```

> Do not assemble inside DOSBox with the old lab NASM (0.98), which fails on a file of this size. Build on Windows, then run in DOSBox.

---

## Run

**Easiest:** double-click `PLAY.bat`. It finds DOSBox, mounts the folder and starts the game.

**By hand, inside DOSBox:**

```
mount c "C:\path\to\project"
c:
mario
```

If the game runs slowly, press `Ctrl+F12` a few times to give DOSBox more CPU cycles.

---

## Controls

| Key | Action |
|---|---|
| ← / → | Move left / right |
| Left Shift | Run (hold) |
| Space | Jump (hold for a higher jump) |
| ↑ / ↓ | Move the menu highlight |
| Enter | Select in menus, continue on end screens |
| P | Pause / resume |
| Esc | Back to the title / exit from the title |

---

## Technical Design

### Memory

The program is a `.COM` file, so code, data and stack share one 64 KB segment. At start-up the program shrinks its own memory block (`INT 21h, AH=4Ah`) and allocates **4000 paragraphs = 64,000 bytes** (`INT 21h, AH=48h`) in a second segment for the off-screen frame buffer.

Each frame works like this:
- It is cleared with `REP STOSW`.
- Everything is drawn into it.
- It is copied to video memory at `0A000h` with one `REP MOVSW`.

The buffer is freed (`AH=49h`) on exit.

The level map is kept twice: an **original** copy that never changes and a **working** copy that changes as blocks are hit and coins are collected. Restarting copies the original back with a single block move.

### Timer and Frame Rate

The PIT is reprogrammed to divisor **40,960** (about **29.13 frames per second**). The timer handler counts ticks and still calls the original BIOS handler at the normal 18.2 Hz rate. The game loop waits for the tick counter to change, so the game runs at the same speed on every computer. There are no delay loops.

### Keyboard

The INT 09h handler reads scan codes from port `60h`, ignores the `E0h` prefix of the arrow keys, and records each key in a 128-byte key-state table (1 = held). This lets several keys work together, for example Right + Shift + Space. It sends EOI to the PIC and returns with `IRET`.

### Clean Exit

On every exit path the program restores the keyboard and timer vectors and the normal timer rate, switches back to text mode and returns to DOS.

---

## Game States

The game runs as a state machine, using a jump table indexed by the state number.

| State | Behaviour |
|---|---|
| **TITLE** | Menu. Enter on START → PLAYING; Enter on EXIT or Esc → EXIT |
| **PLAYING** | Normal play. P → PAUSED; death → DYING; flag → WIN SEQUENCE; Esc → TITLE |
| **PAUSED** | Picture frozen with "PAUSED" shown. P → PLAYING; Esc → TITLE |
| **DYING** | 1.5 s death animation (hop and fall) → LIFE LOST or GAME OVER |
| **LIFE LOST** | Shows world and lives left for 2 s, then the level restarts |
| **WIN SEQUENCE** | Mario slides down the pole and walks to the castle → LEVEL COMPLETE |
| **LEVEL COMPLETE** | Shows score, coins, time and time bonus. Enter → TITLE |
| **GAME OVER** | Shows final score. Enter → TITLE |
| **EXIT** | Restores vectors, timer rate and text mode; returns to DOS |

---

## Debug Keys

None.

---

## Deviations from the Manual

| Change | Reason |
|---|---|
| Jump start speed is **−6.0 px/frame** (manual suggests −5.5) | With −5.5 Mario rose only about 58 px and could not land on the floating blocks 4 tiles (64 px) above the ground. −6.0 gives about 69 px. |
| Coins over the pits are on map row 5 | This is where a full jump over a pit passes, so all of them can be collected. |
| HUD hearts are drawn as two font glyphs | Filled and empty hearts use characters of the game's own bitmap font. |

## Bonus Features

- Walking animation for Mario
- Score pop-up: the coin from a "?" block rises above the block for 18 frames

## Known Limitations

- Only one level (World 1-1).
- No sound effects.
- The high score is not saved between runs.
