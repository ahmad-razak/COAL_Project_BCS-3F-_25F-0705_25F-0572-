; mario.asm  |  Super Mario Engine - EL2003 COAL Semester Project
; Build:  nasm -f bin mario.asm -o MARIO.COM
; Run:    MARIO.COM inside DOSBox
; Needs:  level.inc (original_map, MAP_W x MAP_H tile bytes)
;         art.inc   (tile_art, hero_art, sprites, font)

bits 16
cpu 8086
org 100h
jmp Start

; Screen, map and colour constants

SCREEN_W    equ 320
SCREEN_H    equ 200
MAP_W       equ 60                      ; level is 60 tiles wide
MAP_H       equ 12                      ; and 12 tiles high
MAP_SIZE    equ MAP_W * MAP_H
RIGHT_EDGE  equ MAP_W * 16 - 16         ; furthest x Mario may stand at (944)
CAMERA_END  equ MAP_W * 16 - SCREEN_W   ; last camera position (640)
SKY         equ 54
INK         equ 1
WHITE       equ 15
GOLD        equ 14

; Keyboard scan codes (Appendix A.3)

KEY_LEFT    equ 4Bh
KEY_RIGHT   equ 4Dh
KEY_UP      equ 48h
KEY_DOWN    equ 50h
KEY_SHIFT   equ 2Ah
KEY_SPACE   equ 39h
KEY_ENTER   equ 1Ch
KEY_ESC     equ 01h
KEY_P       equ 19h

; Game states (index into state_table

TITLE        equ 0
PLAY         equ 1
PAUSED_STATE equ 2
DYING        equ 3
LIFE_LOST    equ 4
WIN_SEQUENCE equ 5
COMPLETE     equ 6
GAME_OVER    equ 7
EXIT         equ 8

; Actor record layout (hero, enemies and mushrooms all use this shape)
; X is a whole-pixel word, FX is its 8-bit fraction -> 8.8 precision
; over the whole 960-pixel world.

A_X      equ 0                          ; left edge, whole pixels
A_Y      equ 2                          ; feet: one pixel below the bottom row
A_VX     equ 4                          ; signed 8.8 horizontal speed
A_VY     equ 6                          ; signed 8.8 vertical speed
A_FX     equ 8                          ; fraction of x
A_FY     equ 9                          ; fraction of y
A_H      equ 10                         ; hitbox height
A_W      equ 12                         ; hitbox width
A_GROUND equ 14                         ; 1 = standing on something solid
A_WALL   equ 15                         ; 1 = bumped a wall this frame
A_HIT    equ 16                         ; map offset hit by the head, FFFFh if none
A_KIND   equ 18                         ; GOOMBA / KOOPA / MUSHROOM
A_STATE  equ 19                         ; OFF / WALK / FLAT / SHELL / SLIDE
A_TIMER  equ 20                         ; flat timer or kick grace timer
A_SIZE   equ 22

GOOMBA   equ 1
KOOPA    equ 2
MUSHROOM equ 3
OFF      equ 0
WALK     equ 1
FLAT     equ 2
SHELL    equ 3
SLIDE    equ 4

; Timing and physics (Appendix A.5). 8.8 fixed point: 256 = 1 px per frame.

PIT_DIVISOR       equ 40960             ; 1,193,182 / 40,960 = about 29.13 frames/s
WALK_ACCEL        equ 32                ; 0.125 px/frame while a direction is held
BRAKE_EXTRA       equ 16                ; extra slowdown when pressing the other way
FRICTION          equ 16                ; 0.0625 px/frame when no direction is held
WALK_MAX          equ 384               ; 1.5 px/frame
RUN_MAX           equ 640               ; 2.5 px/frame (Shift held)
GRAVITY           equ 64                ; 0.25 px/frame added every frame
JUMP_SPEED        equ -1536             ; -6.0 px/frame (about 4.3 tiles high);
                                        ; -5.5 only rose 58 px, too low to land
                                        ; on blocks 4 tiles (64 px) up
JUMP_CUT          equ -512              ; -2.0 px/frame when Space is let go
MAX_FALL          equ 1024              ; 4.0 px/frame
STOMP_BOUNCE      equ -768              ; -3.0 px/frame after a stomp
STOMP_BOUNCE_HIGH equ -1024             ; bounce when Space is held on a stomp
DEATH_HOP         equ -1320             ; upward speed of the death animation
GOOMBA_SPEED      equ 128               ; 0.5 px/frame
KOOPA_SPEED       equ 192               ; 0.75 px/frame
SHELL_SPEED       equ 768               ; 3.0 px/frame
MUSHROOM_SPEED    equ 256               ; 1.0 px/frame
KICK_GRACE        equ 8                 ; frames a kicked shell ignores Mario
FLAT_FRAMES       equ 29                ; about 1 s squashed Goomba
INVULN_FRAMES     equ 59                ; about 2 s blinking after a hit
DEATH_FRAMES      equ 44                ; about 1.5 s death animation
LOST_FRAMES       equ 58                ; about 2 s life-lost screen


;variables


;system 
buffer_seg         dw 0                 ; segment of the 64,000-byte back buffer
old_video          db 3                 ; video mode to restore on exit
old_keyboard       dd 0                 ; original INT 09h vector
old_timer          dd 0                 ; original INT 08h vector
bios_tick_fraction dw 0                 ; decides when to chain to the BIOS timer
ticks              dw 0                 ; incremented by our timer handler
last_tick          dw 0
frame_ticks        dw 1                 ; ticks that passed since the last frame

;keyboard 
keys          times 128 db 0            ; written by the ISR: 1 = key held
previous_keys times 128 db 0            ; last frame's copy
pressed       times 128 db 0            ; 1 = key went down this frame
frame_keys    times 128 db 0            ; this frame's copy of keys
skip_scan     db 0                      ; bytes left to skip after an E1h prefix
jump_latched  db 0                      ; Space went down since the last frame

;game 
state           db TITLE
menu_choice     db 0                    ; 0 = START GAME, 1 = EXIT
camera          dw 0                    ; world x of the left edge of the screen
score_low       dw 0                    ; 32-bit score, low word
score_high      dw 0                    ; 32-bit score, high word
coins           dw 0
lives           dw 3
hp              db 1                    ; 1 = Small, 2 = Super
seconds         dw 300
clock_fraction  dw 0
state_timer     dw 0                    ; frame countdown for timed states
bonus           dw 0                    ; time bonus shown on Level Complete
invulnerable    db 0                    ; blink frames left
stomp_chain     db 0                    ; stomps since Mario last touched ground
left_facing     db 0
previous_feet   dw 0                    ; Mario's feet before this frame's move
coin_pop_x      dw 0
coin_pop_y      dw 0
coin_pop_frames db 0
hero        times A_SIZE db 0
actors      times A_SIZE * 8 db 0       ; slots 0-5 enemies, 6-7 mushrooms
working_map times MAP_SIZE db 0         ; copy of the level that gets changed

;tables 
state_table   dw TitleStep, PlayStep, PauseStep, DyingStep, LifeLostStep
              dw WinStep, EndStep, EndStep
stomp_points  dw 100,200,400,500,800,1000,2000,4000,5000,8000
flag_points   dw 5000,5000,2000,800,400,400,100   ; rows 2,3,4,5,6,7,8
enemy_start   dw 218,GOOMBA, 377,KOOPA, 460,GOOMBA
              dw 588,GOOMBA, 695,KOOPA, 766,GOOMBA


; Macros (they only expand into normal 8086 instructions)


; PASS value -> push one word. Push arguments right to left.
%macro PASS 1
    mov  ax,%1
    push ax
%endmacro

; SAVE / BACK -> standard frame: BP points at old BP, args start at [bp+4].
; After SAVE, [bp-2]..[bp-12] hold the saved registers, so local
; variables start at [bp-14].
%macro SAVE 0
    push bp
    mov  bp,sp
    push ax
    push bx
    push cx
    push dx
    push si
    push di
%endmacro
%macro BACK 0
    pop  di
    pop  si
    pop  dx
    pop  cx
    pop  bx
    pop  ax
    pop  bp
    ret
%endmacro


; Start | Set up memory, video and interrupts, then run the frame loop.
; Inputs: DOS .COM entry. Outputs: exit code to DOS. Registers: all (entry).

Start:
    ; put the stack inside our own program
    cli
    mov  ax,cs
    mov  ss,ax
    mov  sp,stack_top
    mov  ds,ax
    mov  es,ax
    sti

    ; shrink our memory block to the program size, then ask DOS for
    ; 4000 paragraphs (64,000 bytes) for the back buffer
    mov  bx,(program_end - $$ + 100h + 15) / 16
    mov  ah,4Ah
    int  21h
    jc   .failed
    mov  bx,4000
    mov  ah,48h
    int  21h
    jc   .failed
    mov  [buffer_seg],ax

    ; remember the old video mode, then switch to VGA 13h
    mov  ah,0Fh
    int  10h
    mov  [old_video],al
    mov  ax,0013h
    int  10h

    call InstallHandlers
    call NewGame
    mov  byte [state],TITLE

    ; main loop: wait for a tick, read keys, run the state, draw
.frame:
    call WaitFrame
    call ReadKeys
    xor  ah,ah
    mov  al,[state]
    cmp  al,EXIT
    je   .exit
    mov  bx,ax
    shl  bx,1                           ; word table -> index * 2
    call word [state_table+bx]
    cmp  byte [state],EXIT
    je   .exit
    call DrawFrame
    jmp  .frame

    ; clean exit: vectors, video mode, memory, then back to DOS
.exit:
    call RestoreHandlers
    xor  ah,ah
    mov  al,[old_video]
    int  10h
    mov  es,[buffer_seg]
    mov  ah,49h
    int  21h
    mov  ax,4C00h
    int  21h

    ; memory failure happens before the handlers are installed
.failed:
    mov  dx,memory_error
    mov  ah,09h
    int  21h
    mov  ax,4C01h
    int  21h
memory_error db 'Unable to allocate the VGA back buffer.',13,10,'$'

; InstallHandlers | Save INT 09h/08h, install ours, speed up the PIT.
; Inputs: none. Outputs: new vectors. Registers: none.

InstallHandlers:
    SAVE
    push es
    ; save the old keyboard vector (AH=35h returns it in ES:BX)
    mov  ax,3509h
    int  21h
    mov  [old_keyboard],bx
    mov  [old_keyboard+2],es
    ; save the old timer vector
    mov  ax,3508h
    int  21h
    mov  [old_timer],bx
    mov  [old_timer+2],es
    ; install our handlers (AH=25h, DS:DX = handler)
    mov  ax,2509h
    mov  dx,KeyboardISR
    int  21h
    mov  ax,2508h
    mov  dx,TimerISR
    int  21h
    ; program PIT channel 0 to fire about 29 times a second
    cli
    mov  al,36h
    out  43h,al
    mov  ax,PIT_DIVISOR
    out  40h,al                         ; low byte
    mov  al,ah
    out  40h,al                         ; high byte
    sti
    pop  es
    BACK

; RestoreHandlers | Put back the original vectors and the normal PIT rate.
; Inputs: saved vectors. Outputs: restored vectors. Registers: none.

RestoreHandlers:
    SAVE
    push ds
    lds  dx,[old_keyboard]              ; DS:DX = old keyboard handler
    mov  ax,2509h
    int  21h
    pop  ds
    push ds
    lds  dx,[old_timer]                 ; DS:DX = old timer handler
    mov  ax,2508h
    int  21h
    pop  ds
    ; divisor 0 means 65,536 -> the normal 18.2 ticks per second
    cli
    mov  al,36h
    out  43h,al
    xor  al,al
    out  40h,al
    out  40h,al
    sti
    BACK

; KeyboardISR | Read a scan code from port 60h and update the key table.
; Inputs: port 60h. Outputs: keys[], jump_latched, EOI. Registers: none.

KeyboardISR:
    push ax
    push bx
    in   al,60h
    ; E1h starts the 6-byte Pause key sequence: skip the next 5 bytes
    cmp  al,0E1h
    jne  .prefix
    mov  byte [cs:skip_scan],5
    jmp  .ack
.prefix:
    cmp  byte [cs:skip_scan],0
    je   .normal
    dec  byte [cs:skip_scan]
    jmp  .ack
.normal:
    ; E0h is the extra byte sent before arrow keys: ignore it
    cmp  al,0E0h
    je   .ack
    xor  bh,bh
    mov  bl,al
    and  bl,7Fh                         ; key number without the release bit
    test al,80h                         ; bit 7 set = key released
    jnz  .release
    cmp  byte [cs:keys+bx],0            ; ignore auto-repeat of a held key
    jne  .ack
    mov  byte [cs:keys+bx],1
    cmp  bl,KEY_SPACE                   ; remember a Space tap even if it is
    jne  .ack                           ; released before the next frame
    mov  byte [cs:jump_latched],1
    jmp  .ack
.release:
    mov  byte [cs:keys+bx],0
.ack:
    ; acknowledge the keyboard controller, then send EOI to the PIC
    in   al,61h
    mov  ah,al
    or   al,80h
    out  61h,al
    mov  al,ah
    out  61h,al
    mov  al,20h
    out  20h,al
    pop  bx
    pop  ax
    iret

; TimerISR | Count one game tick; chain to BIOS at its normal 18.2 Hz pace.
; Inputs: IRQ0. Outputs: ticks, BIOS chain. Registers: none (flags kept).

TimerISR:
    pushf
    inc  word [cs:ticks]
    ; add our divisor each tick; when it overflows 65,536 a normal BIOS
    ; tick is due, so chain to the old handler (it sends the EOI)
    add  word [cs:bios_tick_fraction],PIT_DIVISOR
    jc   .chain
    push ax
    mov  al,20h                         ; not chaining: send EOI ourselves
    out  20h,al
    pop  ax
    popf
    iret
.chain:
    popf
    jmp  far [cs:old_timer]


; WaitFrame | Sleep until the tick counter changes (no delay loops).
; Inputs: ticks. Outputs: last_tick, frame_ticks. Registers: none.

WaitFrame:
    push ax
.wait:
    cli
    mov  ax,[ticks]
    cmp  ax,[last_tick]
    jne  .ready
    sti
    hlt                                 ; sleep until the next interrupt
    jmp  .wait
.ready:
    push ax
    sub  ax,[last_tick]
    mov  [frame_ticks],ax               ; how many ticks this frame covers
    pop  ax
    mov  [last_tick],ax
    sti
    pop  ax
    ret

; ReadKeys | Copy the key table and work out which keys were just pressed.
; Inputs: keys[]. Outputs: frame_keys[], pressed[]. Registers: none.

ReadKeys:
    SAVE
    push es
    push ds
    pop  es
    cld
    ; copy the whole table at once with interrupts off
    mov  si,keys
    mov  di,frame_keys
    mov  cx,64
    cli
    rep  movsw
    mov  dl,[jump_latched]
    mov  byte [jump_latched],0
    sti
    ; pressed = held now AND not held last frame
    xor  bx,bx
.next:
    mov  al,[frame_keys+bx]
    mov  ah,[previous_keys+bx]
    mov  [previous_keys+bx],al
    xor  ah,al
    and  al,ah
    mov  [pressed+bx],al
    inc  bx
    cmp  bx,128
    jb   .next
    or   [pressed+KEY_SPACE],dl         ; include a very quick Space tap
    pop  es
    BACK


; ResetMap | Copy the original level over the working level in one move.
; Inputs: original_map. Outputs: working_map. Registers: none.

ResetMap:
    SAVE
    push es
    push ds
    pop  es
    mov  si,original_map
    mov  di,working_map
    mov  cx,MAP_SIZE
    cld
    rep  movsb
    pop  es
    BACK


; ResetLevel | Start a life: map, Mario, enemies, clock and camera.
; Inputs: level template. Outputs: level state, state = PLAY. Registers: none.

ResetLevel:
    SAVE
    push es
    call ResetMap

    ; clear the hero record and all 8 actor records (9 records in a row)
    push ds
    pop  es
    mov  di,hero
    xor  ax,ax
    mov  cx,9*A_SIZE/2
    cld
    rep  stosw

    ; Small Mario at the level start
    mov  word [hero+A_X],32
    mov  word [hero+A_Y],160            ; feet on top of row 10
    mov  word [hero+A_H],16
    mov  word [hero+A_W],12
    mov  byte [hero+A_GROUND],1
    mov  byte [hp],1

    ; clock, camera and per-life counters
    mov  word [camera],0
    mov  word [seconds],300
    mov  word [clock_fraction],0
    mov  byte [invulnerable],0
    mov  byte [stomp_chain],0
    mov  byte [left_facing],0
    mov  byte [coin_pop_frames],0

    ; place the 6 enemies from enemy_start (x, kind pairs)
    mov  si,enemy_start
    mov  bx,actors
    mov  cx,6
.enemy:
    lodsw
    mov  [bx+A_X],ax
    lodsw
    mov  [bx+A_KIND],al
    mov  word [bx+A_Y],160
    mov  word [bx+A_H],16
    mov  word [bx+A_W],16
    mov  word [bx+A_VX],-GOOMBA_SPEED   ; everyone starts walking left
    cmp  al,KOOPA
    jne  .go
    mov  word [bx+A_VX],-KOOPA_SPEED
.go:
    mov  byte [bx+A_STATE],WALK
    add  bx,A_SIZE
    loop .enemy

    mov  byte [state],PLAY
    pop  es
    BACK


; NewGame | Reset score, coins and lives, then start the level.
; Inputs: none. Outputs: new game state. Registers: none.

NewGame:
    mov  word [score_low],0
    mov  word [score_high],0
    mov  word [coins],0
    mov  word [lives],3
    call ResetLevel
    ret


; GetTile | Pixel position -> tile code in the working map.
; Stack: x, y. Returns: AL = tile (0 outside), DX = map offset or FFFFh.
; Registers changed: AX, DX.

GetTile:
    push bp
    mov  bp,sp
    push bx
    push cx
    mov  dx,0FFFFh
    xor  ax,ax
    mov  bx,[bp+4]                      ; x
    cmp  bx,MAP_W*16                    ; unsigned compare also rejects x < 0
    jae  .done
    mov  ax,[bp+6]                      ; y
    cmp  ax,MAP_H*16
    jae  .outside
    mov  cl,4
    shr  bx,cl                          ; column = x / 16
    shr  ax,cl                          ; row    = y / 16
    mov  dx,MAP_W
    mul  dx                             ; row * 60
    add  bx,ax                          ; + column
    mov  dx,bx
    xor  ax,ax
    mov  al,[working_map+bx]
    jmp  .done
.outside:
    xor  ax,ax
.done:
    pop  cx
    pop  bx
    pop  bp
    ret


; IsSolid | Is the pixel inside a solid tile (codes 1 to 10)?
; Stack: x, y. Returns: AX = 1 solid, 0 empty. Registers changed: AX.

IsSolid:
    push bp
    mov  bp,sp
    push dx
    push word [bp+6]
    push word [bp+4]
    call GetTile
    add  sp,4
    cmp  al,1
    jb   .empty
    cmp  al,10
    ja   .empty
    mov  ax,1
    jmp  .done
.empty:
    xor  ax,ax
.done:
    pop  dx
    pop  bp
    ret


; MoveActor | Move an actor by its 8.8 speed: x first, then y, one pixel
; at a time, stopping at solid tiles.
; Stack: actor address, minimum x. Outputs: position, A_GROUND, A_WALL,
; A_HIT. Registers: none. Locals: [bp-14] pixels left, [bp-16] next pos.

MoveActor:
    SAVE
    sub  sp,4
    mov  si,[bp+4]
    mov  byte [si+A_GROUND],0
    mov  byte [si+A_WALL],0
    mov  word [si+A_HIT],0FFFFh

    ;horizontal: add speed to the fraction, carry gives whole pixels
    mov  ax,[si+A_VX]
    add  al,[si+A_FX]
    adc  ah,0
    mov  [si+A_FX],al
    mov  al,ah
    cbw
    mov  [bp-14],ax                     ; signed pixels to move
.x_step:
    cmp  word [bp-14],0
    je   .vertical
    mov  bx,[si+A_X]
    mov  dx,bx
    js   .left
    inc  bx                             ; moving right: test the right edge
    mov  dx,bx
    add  dx,[si+A_W]
    dec  dx
    jmp  .x_bounds
.left:
    dec  bx                             ; moving left: test the left edge
    mov  dx,bx
.x_bounds:
    cmp  bx,[bp+6]                      ; left wall (camera for Mario)
    jl   .wall
    cmp  bx,RIGHT_EDGE                  ; right end of the level
    jg   .wall
    mov  [bp-16],bx
    ; sample the leading edge every 8 pixels from head to feet
    mov  di,[si+A_Y]
    sub  di,[si+A_H]
    mov  cx,di
    add  cx,[si+A_H]
.x_sample:
    push di
    push dx
    call IsSolid
    add  sp,4
    or   ax,ax
    jnz  .wall
    add  di,8
    cmp  di,cx
    jl   .x_sample
    dec  cx                             ; and the bottom pixel row
    push cx
    push dx
    call IsSolid
    add  sp,4
    or   ax,ax
    jnz  .wall
    mov  bx,[bp-16]                     ; free: take the step
    mov  [si+A_X],bx
    cmp  word [bp-14],0
    jl   .x_left
    dec  word [bp-14]
    jmp  .x_step
.x_left:
    inc  word [bp-14]
    jmp  .x_step
.wall:
    mov  byte [si+A_FX],0
    mov  byte [si+A_WALL],1

    ;vertical: same idea for y 
.vertical:
    mov  ax,[si+A_VY]
    add  al,[si+A_FY]
    adc  ah,0
    mov  [si+A_FY],al
    mov  al,ah
    cbw
    mov  [bp-14],ax
.y_step:
    mov  bx,[si+A_Y]
    cmp  word [bp-14],0
    jg   .down
    jl   .up
    cmp  word [si+A_VY],0               ; no whole pixel this frame: still
    jl   .done                          ; check the floor so A_GROUND stays 1
    mov  dx,bx
    jmp  .y_sample
.down:
    mov  dx,bx                          ; pixel just under the feet
    inc  bx
    jmp  .y_sample
.up:
    dec  bx
    mov  dx,bx
    sub  dx,[si+A_H]                    ; pixel just above the head
.y_sample:
    mov  [bp-16],bx
    mov  di,[si+A_X]                    ; test the left and right corners
    push dx
    push di
    call IsSolid
    add  sp,4
    or   ax,ax
    jnz  .y_contact
    add  di,[si+A_W]
    dec  di
    push dx
    push di
    call IsSolid
    add  sp,4
    or   ax,ax
    jnz  .y_contact
    mov  bx,[bp-16]
    mov  [si+A_Y],bx
    cmp  word [bp-14],0
    je   .done
    jl   .y_up
    dec  word [bp-14]
    jmp  .y_step
.y_up:
    inc  word [bp-14]
    jmp  .y_step
.y_contact:
    mov  byte [si+A_FY],0
    mov  word [si+A_VY],0
    cmp  word [bp-14],0
    jl   .head
    mov  byte [si+A_GROUND],1           ; landed
    jmp  .done
.head:
    ; head bump: remember the tile under the centre of the head
    mov  ax,[si+A_W]
    shr  ax,1
    add  ax,[si+A_X]
    push dx
    push ax
    call GetTile
    add  sp,4
    mov  [si+A_HIT],dx
.done:
    add  sp,4
    BACK


; ApplyGravity | Add gravity to an actor's vertical speed, up to MAX_FALL.
; Stack: actor address. Outputs: A_VY. Registers: none.

ApplyGravity:
    push bp
    mov  bp,sp
    push bx
    mov  bx,[bp+4]
    add  word [bx+A_VY],GRAVITY
    cmp  word [bx+A_VY],MAX_FALL
    jle  .done
    mov  word [bx+A_VY],MAX_FALL
.done:
    pop  bx
    pop  bp
    ret


; MoveHero | Controls, jump, gravity and world collision for Mario.
; Inputs: frame_keys, pressed, hero, camera. Outputs: hero. Registers: none.

MoveHero:
    SAVE
    mov  ax,[hero+A_Y]
    mov  [previous_feet],ax             ; needed for the stomp test
    mov  dx,[hero+A_VX]

    ;choose the speed limit
    mov  cx,WALK_MAX
    cmp  byte [frame_keys+KEY_SHIFT],0
    je   .direction
    mov  cx,RUN_MAX

    ;accelerate/brake/friction
.direction:
    cmp  byte [frame_keys+KEY_RIGHT],0
    je   .check_left
    cmp  byte [frame_keys+KEY_LEFT],0
    jne  .friction                      ; both arrows: treat as none
    mov  byte [left_facing],0
    add  dx,WALK_ACCEL
    cmp  dx,0
    jge  .limit
    add  dx,BRAKE_EXTRA                 ; still moving left: brake harder
    jmp  .limit
.check_left:
    cmp  byte [frame_keys+KEY_LEFT],0
    je   .friction
    mov  byte [left_facing],1
    sub  dx,WALK_ACCEL
    cmp  dx,0
    jle  .limit
    sub  dx,BRAKE_EXTRA                 ; still moving right: brake harder
    jmp  .limit
.friction:
    cmp  dx,0
    je   .limit
    jl   .slow_left
    sub  dx,FRICTION
    jge  .limit
    xor  dx,dx                          ; don't pass zero
    jmp  .limit
.slow_left:
    add  dx,FRICTION
    jle  .limit
    xor  dx,dx

    ;clamp to -limit .. +limit
.limit:
    cmp  dx,cx
    jle  .limit_left
    mov  dx,cx
.limit_left:
    neg  cx
    cmp  dx,cx
    jge  .store
    mov  dx,cx
.store:
    mov  [hero+A_VX],dx

    ;jump: Space just pressed AND standing on ground (no double jump)
    cmp  byte [pressed+KEY_SPACE],0
    je   .release_check
    cmp  byte [hero+A_GROUND],0
    je   .release_check
    mov  byte [hero+A_FY],0
    mov  word [hero+A_VY],JUMP_SPEED

    ;variable height: Space let go while rising fast -> cut speed
.release_check:
    cmp  byte [frame_keys+KEY_SPACE],0
    jne  .fall
    cmp  word [hero+A_VY],JUMP_CUT
    jge  .fall
    mov  word [hero+A_VY],JUMP_CUT

    ;gravity, then move with the camera as the left wall 
.fall:
    PASS hero
    call ApplyGravity
    add  sp,2
    push word [camera]
    PASS hero
    call MoveActor
    add  sp,4
    cmp  byte [hero+A_WALL],0
    je   .landing
    mov  word [hero+A_VX],0             ; hit a wall: stop
.landing:
    cmp  byte [hero+A_GROUND],0
    je   .done
    mov  byte [stomp_chain],0           ; touching ground ends the chain
.done:
    BACK


; UpdateCamera | Follow Mario past screen x 160, never go back, stop at 640.
; Inputs: hero, camera. Outputs: camera. Registers: none.

UpdateCamera:
    push ax
    mov  ax,[hero+A_X]
    sub  ax,160                         ; camera that keeps Mario at x 160
    cmp  ax,[camera]
    jle  .done                          ; never move left
    cmp  ax,CAMERA_END
    jle  .store
    mov  ax,CAMERA_END
.store:
    mov  [camera],ax
.done:
    pop  ax
    ret

; Overlap | Do two actor boxes overlap? (touching edges do not count)
; Stack: first actor, second actor. Returns: AX = 1 yes, 0 no.
; Registers changed: AX.

Overlap:
    push bp
    mov  bp,sp
    push si
    push di
    mov  si,[bp+4]
    mov  di,[bp+6]
    mov  ax,[si+A_X]                    ; first.right <= second.left ?
    add  ax,[si+A_W]
    cmp  ax,[di+A_X]
    jle  .no
    mov  ax,[di+A_X]                    ; second.right <= first.left ?
    add  ax,[di+A_W]
    cmp  ax,[si+A_X]
    jle  .no
    mov  ax,[si+A_Y]                    ; first.top >= second.bottom ?
    sub  ax,[si+A_H]
    cmp  ax,[di+A_Y]
    jge  .no
    mov  ax,[di+A_Y]                    ; second.top >= first.bottom ?
    sub  ax,[di+A_H]
    cmp  ax,[si+A_Y]
    jge  .no
    mov  ax,1
    jmp  .done
.no:
    xor  ax,ax
.done:
    pop  di
    pop  si
    pop  bp
    ret


; MoveEnemies | Activate, move, turn and remove enemies and mushrooms.
; Inputs: actors, camera. Outputs: actors. Registers: none.

MoveEnemies:
    SAVE
    mov  si,actors
.next:
    mov  al,[si+A_STATE]
    cmp  al,OFF
    jne  .active
    jmp  .advance                       ; empty slot (too far for a short jump)
.active:

    ; screen x decides activation (within one tile) and removal
    mov  ax,[si+A_X]
    sub  ax,[camera]
    cmp  ax,336                         ; not yet within one tile: stand still
    jl   .in_range
    jmp  .advance
.in_range:
    cmp  ax,-32                         ; far left of the screen: remove
    jl   .remove
    cmp  byte [si+A_KIND],MUSHROOM
    jne  .check_state
    cmp  ax,-16                         ; mushroom gone off the left side
    jle  .remove

    ; flat Goomba only counts down, then disappears
.check_state:
    cmp  byte [si+A_STATE],FLAT
    jne  .motion
    dec  word [si+A_TIMER]
    jz   .remove
    jmp  .advance

    ; kick grace timer for shells
.motion:
    cmp  word [si+A_TIMER],0
    je   .ledge
    dec  word [si+A_TIMER]

    ; walking Koopa turns around at a platform edge
.ledge:
    cmp  byte [si+A_KIND],KOOPA
    jne  .move
    cmp  byte [si+A_STATE],WALK
    jne  .move
    cmp  byte [si+A_GROUND],0
    je   .move
    mov  bx,[si+A_X]
    dec  bx                             ; pixel just left of the feet...
    cmp  word [si+A_VX],0
    jl   .support
    add  bx,17                          ; ...or just right of them
.support:
    push word [si+A_Y]
    push bx
    call IsSolid
    add  sp,4
    or   ax,ax
    jnz  .move
    neg  word [si+A_VX]                 ; no floor ahead: turn

    ; gravity + move, fall out of the map, turn at walls
.move:
    push si
    call ApplyGravity
    add  sp,2
    xor  ax,ax
    push ax                             ; minimum x = 0
    push si
    call MoveActor
    add  sp,4
    cmp  word [si+A_Y],208              ; fell below the map
    jge  .remove
    cmp  byte [si+A_WALL],0
    je   .advance
    neg  word [si+A_VX]
    jmp  .advance
.remove:
    mov  byte [si+A_STATE],OFF
.advance:
    add  si,A_SIZE
    cmp  si,actors+8*A_SIZE
    jb   .next
    BACK


; =============================================================================
; Part 2: game rules, screens and drawing live in gameplay.inc
; (AddScore ... DrawFrame). NASM pastes that file in right here.
; =============================================================================
%include "gameplay.inc"



; Text

score_text      db 'SCORE '
score_digits    db '000000',0
coin_text       db 'COIN X'
coin_digits     db '00',0
world_text      db 'WORLD 1-1',0
time_text       db 'TIME '
time_digits     db '000',0
life_text       db 'L X'
life_digits     db '03',0
health_text     db '*@',0
bonus_text      db 'TIME BONUS '
bonus_digits    db '00000',0
pause_text      db 'PAUSED',0
pause_hint      db 'P RESUME   ESC TITLE',0
game_title      db 'COPPER COURIER',0
game_subtitle   db '16-BIT PLATFORM ENGINE',0
start_text      db 'START GAME',0
exit_text       db 'EXIT',0
select_text     db '>',0
controls_text   db 'ARROWS MOVE  SPACE  SHIFT RUN',0
win_text        db 'LEVEL COMPLETE',0
over_text       db 'GAME OVER',0
return_text     db 'ENTER FOR TITLE',0

%include "level.inc"
%include "art.inc"


; Stack (inside the program, set up in Start)

align 2, db 0
stack_space times 1024 db 0
stack_top:
program_end:
