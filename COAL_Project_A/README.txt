SUPER MARIO ENGINE - EL2003 COAL Semester Project
==================================================

Team (fill in)
  Name ............ 25F-XXXX ... Modules ...
  Name ............ 25F-XXXX ... Modules ...

Files
  mario.asm     part 1: constants, variables, start-up and exit,
                keyboard and timer handlers, map, physics, camera,
                enemy movement
  gameplay.inc  part 2: scoring, blocks, combat, game states, drawing
                and HUD (included by mario.asm)
  level.inc     level map, 60 x 12 tiles (db rows, picture in comments)
  art.inc       tiles, sprites and 5x7 font (db rows, picture in comments)
  build.bat   builds MARIO.COM
  MARIO.COM   ready-to-run program

Build
  nasm -f bin mario.asm -o MARIO.COM      (or run build.bat)

Run in DOSBox
  mount c c:\mario        (the folder holding MARIO.COM)
  c:
  mario

Controls
  Left / Right arrows  move           Left Shift  run
  Space                jump (hold = higher)
  Up / Down + Enter    menu           P           pause / resume
  Esc                  back to title / exit from the title

Memory
  The program is a .COM file (code, data and stack in one 64 KB segment).
  At start it shrinks its own memory block (INT 21h AH=4Ah) and allocates
  4000 paragraphs = 64,000 bytes (INT 21h AH=48h) for the off-screen frame
  buffer. Each frame is drawn there, then copied to 0A000h with REP MOVSW.
  The block is freed (AH=49h) on exit.

Timer
  The PIT is set to divisor 40,960 (about 29.13 frames per second). The
  timer handler counts ticks and chains to the original BIOS handler at the
  normal 18.2 Hz rate. The normal rate and both vectors are restored on exit.

Game states (jump table indexed by the state number)
  TITLE        menu; Enter on START -> PLAYING, EXIT or Esc -> EXIT
  PLAYING      normal game; P -> PAUSED, death -> DYING, flag -> WIN, Esc -> TITLE
  PAUSED       frozen picture with PAUSED; P -> PLAYING, Esc -> TITLE
  DYING        1.5 s hop and fall -> LIFE LOST or GAME OVER
  LIFE LOST    world and lives for 2 s, then the level restarts
  WIN SEQUENCE slide down the pole, walk right -> LEVEL COMPLETE
  LEVEL COMPLETE score, coins, time, bonus; Enter -> TITLE
  GAME OVER    final score; Enter -> TITLE
  EXIT         restore vectors, timer rate, text mode, return to DOS

Debug keys
  None.

Deviations and limitations
  - HUD hearts are drawn as two font glyphs ('*' filled, '@' empty).
  - The coin from a "?" block is drawn rising for 18 frames (bonus: pop-up).
  - Walking animation for the hero (bonus).
  - Jump start speed is -6.0 px/frame (manual suggests -5.5). With -5.5
    Mario rose only about 58 px and could not land on the floating blocks
    4 tiles (64 px) above the ground. -6.0 gives about 69 px.
  - Coins over the pits are on map row 5, in the path of a full jump.
