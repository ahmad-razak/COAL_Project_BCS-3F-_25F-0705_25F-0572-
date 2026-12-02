; =============================================================================
; gameplay.inc | Part 2 of the Super Mario Engine
;
; Included by mario.asm (it is not assembled on its own). Contains:
;   - scoring, lives and coins   : AddScore, AddLife, AddCoin
;   - Mario vs blocks / enemies  : InteractTiles, InteractEnemies
;   - game states                : TitleStep, PlayStep, PauseStep, EndStep,
;                                  BeginDeath, DyingStep, LifeLostStep,
;                                  TouchFlag, WinStep
;   - drawing                    : PutPixel, FillRect, DrawSprite, DrawTile,
;                                  DrawMap, DrawActors, DrawText,
;                                  FormatNumber, UpdateLabels, DrawHUD,
;                                  DrawPanel, DrawFrame
; Constants, variables and the PASS/SAVE/BACK macros come from mario.asm.
; =============================================================================

; AddScore | Add points to the 32-bit score with ADD/ADC, cap at 999,999.
; Stack: points. Outputs: score. Registers: none.

AddScore:
    push bp
    mov  bp,sp
    push ax
    mov  ax,[bp+4]
    add  [score_low],ax
    adc  word [score_high],0            ; carry into the high word
    ; 999,999 = 000F:423Fh
    cmp  word [score_high],0Fh
    jb   .done
    ja   .cap
    cmp  word [score_low],423Fh
    jbe  .done
.cap:
    mov  word [score_high],0Fh
    mov  word [score_low],423Fh
.done:
    pop  ax
    pop  bp
    ret


; AddLife | One more life, never above 99.
; Inputs: lives. Outputs: lives. Registers: none.

AddLife:
    cmp  word [lives],99
    jae  .done
    inc  word [lives]
.done:
    ret


; AddCoin | +200 points and +1 coin; 100 coins -> +1 life, coins back to 0.
; Inputs: coins. Outputs: coins, score, lives. Registers: none.

AddCoin:
    push ax
    PASS 200
    call AddScore
    add  sp,2
    inc  word [coins]
    cmp  word [coins],100
    jb   .done
    mov  word [coins],0
    call AddLife
.done:
    pop  ax
    ret

; InteractTiles | Handle a head bump, then coins and the flag Mario overlaps.
; Inputs: hero, working_map. Outputs: map, score, items, state.
; Registers: none.

InteractTiles:
    SAVE
    ; head bump from MoveActor
    ; (far targets use a short jump over a normal JMP: 8086 limit)
    mov  bx,[hero+A_HIT]
    cmp  bx,0FFFFh
    jne  .bumped
    jmp  .overlap_tiles                 ; nothing hit
.bumped:
    mov  al,[working_map+bx]
    cmp  al,3
    je   .coin_block
    cmp  al,4
    je   .mushroom_block
    cmp  al,2
    je   .brick
    jmp  .overlap_tiles                 ; not a block that reacts
    ; brick: only Super Mario breaks it
.brick:
    cmp  byte [hp],2
    je   .break_brick
    jmp  .overlap_tiles
.break_brick:
    mov  byte [working_map+bx],0
    PASS 50
    call AddScore
    add  sp,2
    jmp  .overlap_tiles

    ; "?" coin block -> empty block, coin pops out
.coin_block:
    mov  byte [working_map+bx],5
    mov  ax,bx                          ; offset -> row (AX), column (DX)
    xor  dx,dx
    mov  cx,MAP_W
    div  cx
    mov  cl,4
    shl  ax,cl                          ; row * 16 = pixel y
    shl  dx,cl                          ; column * 16 = pixel x
    sub  ax,14
    mov  [coin_pop_y],ax
    mov  [coin_pop_x],dx
    mov  byte [coin_pop_frames],18
    call AddCoin
    jmp  .overlap_tiles

    ; "?" mushroom block -> empty block, mushroom on top
.mushroom_block:
    mov  si,actors+6*A_SIZE             ; use slot 6, or 7 if 6 is busy
    cmp  byte [si+A_STATE],OFF
    je   .spawn
    add  si,A_SIZE
.spawn:
    mov  byte [working_map+bx],5
    mov  ax,bx
    xor  dx,dx
    mov  cx,MAP_W
    div  cx
    mov  cl,4
    shl  ax,cl
    shl  dx,cl
    mov  [si+A_X],dx
    mov  [si+A_Y],ax                    ; feet on top of the block
    mov  word [si+A_VX],MUSHROOM_SPEED  ; moves right
    mov  word [si+A_VY],0
    mov  word [si+A_FX],0
    mov  word [si+A_H],16
    mov  word [si+A_W],16
    mov  word [si+A_TIMER],0
    mov  byte [si+A_KIND],MUSHROOM
    mov  byte [si+A_STATE],WALK

    ;every tile Mario's box covers: coins and flag pole
.overlap_tiles:
    mov  si,[hero+A_Y]
    sub  si,[hero+A_H]
    and  si,0FFF0h                      ; round down to a tile row
.row:
    cmp  si,[hero+A_Y]
    jge  .done
    mov  di,[hero+A_X]
    and  di,0FFF0h                      ; round down to a tile column
    mov  cx,[hero+A_X]
    add  cx,[hero+A_W]
.column:
    push si
    push di
    call GetTile
    add  sp,4
    cmp  al,11                          ; coin tile
    jne  .flag
    mov  bx,dx
    mov  byte [working_map+bx],0
    call AddCoin
.flag:
    cmp  al,12                          ; flag pole
    je   .pole
    cmp  al,13                          ; flag top (if your art uses it)
    jne  .next_tile
.pole:
    push di
    call TouchFlag
    add  sp,2
    jmp  .done
.next_tile:
    add  di,16
    cmp  di,cx
    jl   .column
    add  si,16
    jmp  .row
.done:
    BACK


; InteractEnemies | Shell kills, enemy-enemy turning, then Mario vs actors:
; stomp, hurt, kick, mushroom. Inputs: hero, actors. Outputs: combat
; results and score. Registers: none.

InteractEnemies:
    SAVE

    ;1. sliding shells remove walking enemies and resting shells
    mov  si,actors
.shell_pair:
    cmp  byte [si+A_STATE],SLIDE
    jne  .shell_next
    mov  di,actors
.shell_target:
    cmp  si,di
    je   .target_next
    mov  al,[di+A_STATE]
    cmp  al,WALK
    je   .hit_check
    cmp  al,SHELL
    jne  .target_next
.hit_check:
    push di
    push si
    call Overlap
    add  sp,4
    or   ax,ax
    jz   .target_next
    mov  byte [di+A_STATE],OFF
    PASS 500
    call AddScore
    add  sp,2
.target_next:
    add  di,A_SIZE
    cmp  di,actors+6*A_SIZE
    jb   .shell_target
.shell_next:
    add  si,A_SIZE
    cmp  si,actors+6*A_SIZE
    jb   .shell_pair

    ;2. two walking enemies that meet head-on both turn around 
    mov  si,actors
.walk_pair:
    cmp  byte [si+A_STATE],WALK
    jne  .walk_next
    mov  di,si
    add  di,A_SIZE
.walk_target:
    cmp  di,actors+6*A_SIZE
    jae  .walk_next
    cmp  byte [di+A_STATE],WALK
    jne  .walk_target_next
    push di
    push si
    call Overlap
    add  sp,4
    or   ax,ax
    jz   .walk_target_next
    mov  ax,[si+A_VX]
    cmp  ax,[di+A_VX]
    je   .walk_target_next              ; same direction: leave them
    mov  bx,[si+A_X]
    cmp  bx,[di+A_X]
    jg   .right_actor
    cmp  ax,[di+A_VX]                   ; SI on the left: turn only if
    jle  .walk_target_next              ; they are moving towards each other
    jmp  .turn_pair
.right_actor:
    cmp  ax,[di+A_VX]
    jge  .walk_target_next
.turn_pair:
    neg  word [si+A_VX]
    neg  word [di+A_VX]
.walk_target_next:
    add  di,A_SIZE
    jmp  .walk_target
.walk_next:
    add  si,A_SIZE
    cmp  si,actors+6*A_SIZE
    jb   .walk_pair

    ;3. Mario against every active actor
    mov  si,actors
.hero_contact:
    ; On the 8086 a conditional jump reaches only 127 bytes, so far
    ; targets use a short jump over a normal JMP.
    mov  bl,[si+A_STATE]
    cmp  bl,OFF
    je   .skip_actor
    cmp  bl,FLAT
    je   .skip_actor
    push si
    PASS hero
    call Overlap
    add  sp,4
    or   ax,ax
    jnz  .touching
.skip_actor:
    jmp  .hero_next
.touching:
    cmp  byte [si+A_KIND],MUSHROOM
    jne  .not_mushroom
    jmp  .mushroom
.not_mushroom:
    cmp  bl,SHELL
    jne  .not_resting
    jmp  .kick                          ; resting shell: always a kick
.not_resting:
    cmp  bl,SLIDE
    jne  .stomp_test
    cmp  word [si+A_TIMER],0            ; just kicked: ignore Mario
    jne  .skip_actor

    ; stomp = moving down AND last frame's feet above the enemy's middle
.stomp_test:
    cmp  word [hero+A_VY],0
    jle  .hurt
    mov  ax,[si+A_Y]
    sub  ax,8
    cmp  [previous_feet],ax
    jg   .hurt
    ; put Mario on top and bounce (higher if Space is held)
    mov  ax,[si+A_Y]
    sub  ax,16
    mov  [hero+A_Y],ax
    mov  byte [hero+A_FY],0
    mov  word [hero+A_VY],STOMP_BOUNCE
    cmp  byte [frame_keys+KEY_SPACE],0
    je   .chain
    mov  word [hero+A_VY],STOMP_BOUNCE_HIGH
    ; stomp chain: 100, 200 ... 8000, then 1-UP from the 11th stomp
.chain:
    xor  bh,bh
    mov  bl,[stomp_chain]
    cmp  bl,10
    jae  .chain_life
    inc  byte [stomp_chain]
    shl  bx,1
    push word [stomp_points+bx]
    call AddScore
    add  sp,2
    jmp  .stomp_result
.chain_life:
    call AddLife
.stomp_result:
    mov  word [si+A_VX],0
    cmp  byte [si+A_KIND],GOOMBA
    jne  .stop_shell
    mov  byte [si+A_STATE],FLAT         ; Goomba: squashed for about 1 s
    mov  word [si+A_TIMER],FLAT_FRAMES
    jmp  .done
.stop_shell:
    mov  byte [si+A_STATE],SHELL        ; Koopa or sliding shell: resting shell
    jmp  .done

    ; side contact: Super shrinks and blinks, Small dies
.hurt:
    cmp  byte [invulnerable],0
    jne  .hero_next
    cmp  byte [hp],2
    jne  .dead
    mov  byte [hp],1
    mov  word [hero+A_H],16             ; feet stay put, height shrinks
    mov  byte [invulnerable],INVULN_FRAMES
    jmp  .hero_next
.dead:
    call BeginDeath
    jmp  .done

    ; kick a resting shell away from Mario
.kick:
    mov  byte [si+A_STATE],SLIDE
    mov  word [si+A_TIMER],KICK_GRACE
    mov  word [si+A_VX],SHELL_SPEED
    mov  ax,[hero+A_X]
    cmp  ax,[si+A_X]
    jle  .kick_points
    neg  word [si+A_VX]                 ; Mario on the right: slide left
.kick_points:
    PASS 400
    call AddScore
    add  sp,2
    jmp  .hero_next

    ; mushroom: +1000, become Super (HP never above 2)
.mushroom:
    mov  byte [si+A_STATE],OFF
    mov  byte [hp],2
    mov  word [hero+A_H],32             ; feet stay put, height grows
    PASS 1000
    call AddScore
    add  sp,2

.hero_next:
    add  si,A_SIZE
    cmp  si,actors+8*A_SIZE
    jae  .done
    jmp  .hero_contact
.done:
    BACK


; TitleStep | Up/Down move the highlight, Enter selects, Esc exits.
; Inputs: pressed. Outputs: menu_choice, state. Registers: none.

TitleStep:
    cmp  byte [pressed+KEY_ESC],0
    jne  .exit
    cmp  byte [pressed+KEY_UP],0
    je   .down
    mov  byte [menu_choice],0
.down:
    cmp  byte [pressed+KEY_DOWN],0
    je   .enter
    mov  byte [menu_choice],1
.enter:
    cmp  byte [pressed+KEY_ENTER],0
    je   .done
    cmp  byte [menu_choice],0
    jne  .exit
    call NewGame                        ; sets state = PLAY
.done:
    ret
.exit:
    mov  byte [state],EXIT
    ret


; PlayStep | One PLAYING frame, in the order of Section 5.13.
; Inputs: keys, level state. Outputs: next frame state. Registers: none.

PlayStep:
    cmp  byte [pressed+KEY_ESC],0
    je   .no_escape
    jmp  ReturnTitle                    ; too far for a short jump
.no_escape:
    cmp  byte [pressed+KEY_P],0
    je   .update
    mov  byte [state],PAUSED_STATE
    ret
.update:
    ; the popped coin floats up for a few frames
    cmp  byte [coin_pop_frames],0
    je   .move_hero
    dec  byte [coin_pop_frames]
    dec  word [coin_pop_y]
.move_hero:
    call MoveHero                       ; step 3: Mario moves
    call MoveEnemies                    ; step 4: enemies, shells, mushrooms
    call InteractEnemies                ; step 5: stomp, hurt, kick, collect
    cmp  byte [state],PLAY
    jne  .done
    call InteractTiles                  ; step 5: blocks, coins, flag pole
    cmp  byte [state],PLAY
    jne  .done

    ; step 6: invulnerability and the clock
    cmp  byte [invulnerable],0
    je   .clock
    dec  byte [invulnerable]
.clock:
    ; each tick adds 1000; 29,131 parts make one real second
    push cx
    mov  cx,[frame_ticks]
.tick:
    add  word [clock_fraction],1000
    cmp  word [clock_fraction],29131
    jb   .next_tick
    sub  word [clock_fraction],29131
    dec  word [seconds]
    jz   .clock_death
.next_tick:
    loop .tick
    pop  cx

    ; step 7: pit (top of Mario below y 192)
    push ax
    mov  ax,[hero+A_Y]
    sub  ax,[hero+A_H]
    cmp  ax,192
    pop  ax
    jl   .camera
    call BeginDeath
    mov  word [hero+A_VY],MAX_FALL      ; pit death: no upward hop
    ret
.clock_death:
    pop  cx
    call BeginDeath
    ret

    ; step 8
.camera:
    call UpdateCamera
.done:
    ret


; PauseStep | Everything frozen; P resumes, Esc goes to the title.
; Inputs: pressed. Outputs: state. Registers: none.

PauseStep:
    cmp  byte [pressed+KEY_ESC],0
    jne  ReturnTitle
    cmp  byte [pressed+KEY_P],0
    je   .done
    mov  byte [state],PLAY
.done:
    ret


; EndStep / ReturnTitle | Enter on an end screen goes back to the title.
; Inputs: pressed. Outputs: state. Registers: none.

EndStep:
    cmp  byte [pressed+KEY_ENTER],0
    je   ReturnTitle.done
ReturnTitle:
    mov  byte [state],TITLE
    mov  byte [menu_choice],0
.done:
    ret


; BeginDeath | Freeze play and start the death hop.
; Inputs: none. Outputs: state, timer, hero speed. Registers: none.

BeginDeath:
    mov  byte [state],DYING
    mov  word [state_timer],DEATH_FRAMES
    mov  word [hero+A_VY],DEATH_HOP
    ret


; DyingStep | Mario rises and falls with no collisions, then lives - 1.
; Inputs: hero, state_timer. Outputs: hero, lives, state. Registers: none.

DyingStep:
    push ax
    add  word [hero+A_VY],GRAVITY
    mov  ax,[hero+A_VY]
    mov  al,ah                          ; whole-pixel part of the speed
    cbw
    add  [hero+A_Y],ax
    pop  ax
    dec  word [state_timer]
    jnz  .done
    dec  word [lives]
    jz   .over
    mov  byte [state],LIFE_LOST
    mov  word [state_timer],LOST_FRAMES
.done:
    ret
.over:
    mov  byte [state],GAME_OVER
    ret


; LifeLostStep | Show the life-lost screen for about 2 s, then restart.
; Inputs: state_timer. Outputs: state. Registers: none.

LifeLostStep:
    dec  word [state_timer]
    jnz  .done
    call ResetLevel
.done:
    ret


; TouchFlag | Snap to the pole, score by the row of Mario's feet, start win.
; Stack: pole x. Outputs: hero, score, state. Registers: none.

TouchFlag:
    SAVE
    mov  ax,[bp+4]
    add  ax,2
    mov  [hero+A_X],ax
    ; row of the bottom pixel = (feet - 1) / 16, kept inside rows 2..8
    mov  bx,[hero+A_Y]
    dec  bx
    mov  cl,4
    shr  bx,cl
    cmp  bx,2
    jae  .low
    mov  bx,2
.low:
    cmp  bx,8
    jbe  .zone
    mov  bx,8
.zone:
    sub  bx,2                           ; row 2 -> entry 0
    shl  bx,1                           ; word table
    push word [flag_points+bx]
    call AddScore
    add  sp,2
    mov  byte [state],WIN_SEQUENCE
    mov  word [state_timer],58          ; 1 s slide + 1 s walk
    mov  byte [invulnerable],0
    BACK

; WinStep | Slide down the pole, walk right, then add time x 50.
; Inputs: state_timer, seconds. Outputs: hero, bonus, score, state.
; Registers: none.

WinStep:
    SAVE
    cmp  word [state_timer],29
    jbe  .walk
    ; first second: ease down towards the base (feet y 144)
    mov  ax,144
    sub  ax,[hero+A_Y]
    jle  .count
    add  ax,3
    shr  ax,1
    shr  ax,1
    add  [hero+A_Y],ax
    jmp  .count
    ; second second: walk right towards the castle
.walk:
    mov  word [hero+A_Y],144
    cmp  word [hero+A_X],RIGHT_EDGE
    jae  .count
    inc  word [hero+A_X]
.count:
    dec  word [state_timer]
    jnz  .done
    mov  ax,[seconds]
    mov  bx,50
    mul  bx                             ; 300 x 50 = 15,000 fits in a word
    mov  [bonus],ax
    push ax
    call AddScore
    add  sp,2
    mov  byte [state],COMPLETE
.done:
    BACK

; PutPixel | Plot one pixel if it is on the screen.
; Stack: x, y, colour. Input ES: render segment. Registers: none.

PutPixel:
    SAVE
    mov  bx,[bp+4]
    cmp  bx,SCREEN_W
    jae  .done
    mov  ax,[bp+6]
    cmp  ax,SCREEN_H
    jae  .done
    ; offset = y*320 + x = y*64 + y*256 + x (shifts only)
    mov  cl,6
    shl  ax,cl                          ; y * 64
    mov  di,ax
    shl  ax,1
    shl  ax,1                           ; y * 256
    add  di,ax
    add  di,bx
    mov  ax,[bp+8]
    mov  [es:di],al
.done:
    BACK


; FillRect | Fill a rectangle, clipped to the screen.
; Stack: x, y, w, h, colour. Input ES: render segment. Registers: none.

FillRect:
    SAVE
    mov  bx,[bp+4]                      ; left
    mov  si,[bp+6]                      ; top
    mov  dx,bx
    add  dx,[bp+8]                      ; right
    mov  ax,si
    add  ax,[bp+10]                     ; bottom
    ; clip all four sides
    cmp  bx,0
    jge  .right
    xor  bx,bx
.right:
    cmp  dx,SCREEN_W
    jle  .top
    mov  dx,SCREEN_W
.top:
    cmp  si,0
    jge  .bottom
    xor  si,si
.bottom:
    cmp  ax,SCREEN_H
    jle  .size
    mov  ax,SCREEN_H
.size:
    sub  dx,bx                          ; width after clipping
    jle  .done
    sub  ax,si                          ; height after clipping
    jle  .done
    mov  cx,SCREEN_W
    xchg ax,si                          ; AX = top, SI = rows
    push dx
    mul  cx
    pop  dx
    add  ax,bx
    mov  di,ax                          ; start offset
    mov  ax,[bp+12]                     ; colour
    mov  bx,SCREEN_W
    sub  bx,dx                          ; jump to the next row
    cld
.row:
    mov  cx,dx
    rep  stosb
    add  di,bx
    dec  si
    jnz  .row
.done:
    BACK


; DrawSprite | Draw a 16-wide sprite; colour 0 is transparent.
; Stack: x, y, bitmap, flags (bit 0 = mirror, bit 1 = 32 rows tall).
; Input ES: render segment. Clipped on all sides. Registers: none.
; Locals: [bp-14] rows left, [bp-16] current y.

DrawSprite:
    SAVE
    sub  sp,4
    mov  si,[bp+8]
    mov  bx,[bp+6]
    mov  word [bp-14],16
    test word [bp+10],2
    jz   .row
    mov  word [bp-14],32
.row:
    cmp  bx,SCREEN_H                    ; row off screen (also y < 0)
    jae  .skip
    mov  ax,bx
    mov  dx,SCREEN_W
    mul  dx
    mov  di,ax
    add  di,[bp+4]
    mov  ax,[bp+4]                      ; AX = screen x of this pixel
    mov  dx,1                           ; step right...
    test word [bp+10],1
    jz   .start_pixels
    add  di,15                          ; ...or start at the right and
    add  ax,15                          ; step left for a mirrored sprite
    mov  dx,-1
.start_pixels:
    mov  cx,16
    mov  [bp-16],bx
.pixel:
    mov  bl,[si]
    inc  si
    cmp  ax,SCREEN_W                    ; off the left/right edge
    jae  .next_pixel
    or   bl,bl                          ; transparent
    jz   .next_pixel
    mov  [es:di],bl
.next_pixel:
    add  ax,dx
    add  di,dx
    loop .pixel
    mov  bx,[bp-16]
    jmp  .next_row
.skip:
    add  si,16
.next_row:
    inc  bx
    dec  word [bp-14]
    jnz  .row
    add  sp,4
    BACK

; DrawTile | Draw one tile at a screen position.
; Stack: x, y, tile code. Input ES: render segment. Registers: none.

DrawTile:
    SAVE
    mov  bx,[bp+8]
    or   bx,bx                          ; sky: nothing to draw
    jz   .done
    cmp  bx,10
    ja   .transparent
    mov  dx,[bp+4]
    cmp  bx,8
    je   .transparent
    cmp  bx,9
    je   .transparent
    cmp  dx,SCREEN_W-16                 ; partly off screen: use the clipped path
    ja   .transparent
    ; fully visible solid tile: fast copy, 8 words per row
    shl  bx,1
    mov  si,[tile_art+bx]
    mov  ax,[bp+6]
    mov  cx,SCREEN_W
    mul  cx
    add  ax,[bp+4]
    mov  di,ax
    mov  dx,16
    cld
.row:
    mov  cx,8
    rep  movsw
    add  di,SCREEN_W-16
    dec  dx
    jnz  .row
    jmp  .done
.transparent:
    shl  bx,1
    xor  ax,ax
    push ax
    push word [tile_art+bx]
    push word [bp+6]
    push word [bp+4]
    call DrawSprite
    add  sp,8
.done:
    BACK


; DrawMap | Draw rows 1-11: 20 columns plus one partial column.
; First column = camera / 16, starting at screen x = -(camera mod 16).
; Inputs: working_map, camera. Input ES: render segment. Registers: none.

DrawMap:
    SAVE
    sub  sp,2
    mov  ax,[camera]
    mov  dx,ax
    and  dx,15
    neg  dx
    mov  [bp-14],dx                     ; pixel offset of the first column
    mov  cl,4
    shr  ax,cl
    mov  si,ax                          ; first column
    add  si,MAP_W                       ; start at row 1 (row 0 is the HUD)
    mov  di,16                          ; screen y of row 1
.row:
    mov  bx,si
    mov  dx,[bp-14]
    mov  cx,21
.column:
    xor  ah,ah
    mov  al,[working_map+bx]
    push ax
    push di
    push dx
    call DrawTile
    add  sp,6
    inc  bx
    add  dx,16
    cmp  dx,SCREEN_W
    jge  .next_row
    loop .column
.next_row:
    add  si,MAP_W
    add  di,16
    cmp  di,192
    jb   .row
    add  sp,2
    BACK


; DrawActors | Draw the popped coin, enemies, mushrooms and Mario.
; Inputs: actors, hero, camera. Input ES: render segment. Registers: none.

DrawActors:
    SAVE
    ; coin popping out of a "?" block
    cmp  byte [coin_pop_frames],0
    je   .start_actors
    mov  cx,[coin_pop_x]
    sub  cx,[camera]
    xor  ax,ax
    push ax
    PASS coin_art
    push word [coin_pop_y]
    push cx
    call DrawSprite
    add  sp,8

    ; enemies and mushrooms, only if -16 < screen x < 320
.start_actors:
    mov  si,actors
.actor:
    mov  al,[si+A_STATE]
    test al,al
    jz   .advance
    mov  cx,[si+A_X]
    sub  cx,[camera]
    cmp  cx,-16
    jle  .advance
    cmp  cx,SCREEN_W
    jge  .advance
    ; pick the picture
    mov  bx,beetle_art
    cmp  byte [si+A_KIND],MUSHROOM
    jne  .enemy
    mov  bx,mushroom_art
    jmp  .art
.enemy:
    cmp  al,FLAT
    jne  .koopa
    mov  bx,flat_art
    jmp  .art
.koopa:
    cmp  byte [si+A_KIND],KOOPA
    jne  .art
    mov  bx,turtle_art
    cmp  al,SHELL
    jb   .art
    mov  bx,shell_art
.art:
    xor  ax,ax                          ; mirror when moving right
    cmp  word [si+A_VX],0
    jl   .draw
    inc  ax
.draw:
    mov  dx,[si+A_Y]
    sub  dx,16
    push ax
    push bx
    push dx
    push cx
    call DrawSprite
    add  sp,8
.advance:
    add  si,A_SIZE
    cmp  si,actors+8*A_SIZE
    jb   .actor

    ; Mario blinks: skip drawing on odd ticks while invulnerable
    cmp  byte [invulnerable],0
    je   .hero
    test word [last_tick],1
    jnz  .done

    ; pose: 0 stand, 2 run, 4 jump (+6 for the Super versions)
.hero:
    xor  ax,ax
    mov  al,[left_facing]               ; flag bit 0 = mirror
    xor  si,si
    cmp  byte [state],DYING
    je   .air
    cmp  byte [hero+A_GROUND],0
    je   .air
    cmp  word [hero+A_VX],0
    je   .form
    test word [last_tick],4             ; swap run frames every 4 ticks
    jz   .form
    mov  si,2
    jmp  .form
.air:
    mov  si,4
.form:
    cmp  byte [hp],2
    jne  .hero_draw
    add  si,6
    or   al,2                           ; flag bit 1 = 32 rows tall
.hero_draw:
    mov  bx,[hero_art+si]
    mov  cx,[hero+A_X]
    sub  cx,[camera]
    sub  cx,2                           ; centre the 12-wide hitbox in 16
    mov  dx,[hero+A_Y]
    sub  dx,[hero+A_H]
    push ax
    push bx
    push dx
    push cx
    call DrawSprite
    add  sp,8
.done:
    BACK

; RECT x,y,w,h,colour and TEXT x,y,string,colour: drawing shortcuts.
%macro RECT 5
    PASS %5
    PASS %4
    PASS %3
    PASS %2
    PASS %1
    call FillRect
    add  sp,10
%endmacro
%macro TEXT 4
    PASS %4
    PASS %3
    PASS %2
    PASS %1
    call DrawText
    add  sp,8
%endmacro


; DrawText | Draw a zero-terminated string with the 5x7 font.
; Stack: x, y, string, colour. Input ES: render segment. Registers: none.
; Local: [bp-14] saved string pointer.

DrawText:
    SAVE
    sub  sp,2
    mov  si,[bp+8]
    mov  bx,[bp+4]
    cld
.character:
    lodsb
    test al,al
    jz   .done
    sub  al,32                          ; font starts at the space character
    cmp  al,58
    ja   .advance
    mov  dl,7                           ; 7 bytes per glyph
    mul  dl
    mov  di,font
    add  di,ax
    mov  [bp-14],si
    mov  si,[bp+6]                      ; SI = current pixel row
.row:
    mov  dl,[di]
    mov  cx,5
    mov  ax,bx
.pixel:
    test dl,16                          ; bit 4 = leftmost of 5 pixels
    jz   .skip
    push word [bp+10]
    push si
    push ax
    call PutPixel
    add  sp,6
.skip:
    shl  dl,1
    inc  ax
    loop .pixel
    inc  si
    inc  di
    mov  ax,si
    sub  ax,[bp+6]
    cmp  ax,7
    jb   .row
    mov  si,[bp-14]
.advance:
    add  bx,6                           ; 5 pixels + 1 gap
    jmp  .character
.done:
    add  sp,2
    BACK


; FormatNumber | 32-bit number -> fixed-width ASCII digits.
; Divide by 10 again and again, push each remainder, then pop them so the
; most significant digit comes out first.
; Stack: low word, high word, destination, digit count. Registers: none.

FormatNumber:
    SAVE
    mov  bx,10
    mov  cx,[bp+10]                     ; digit count
    mov  si,[bp+4]                      ; SI = low word
    mov  ax,[bp+6]                      ; AX = high word
.divide:
    xor  dx,dx
    div  bx                             ; high / 10 -> AX new high, DX carry
    xchg ax,si                          ; AX = low, SI = new high
    div  bx                             ; DX:AX / 10 -> AX new low, DX digit
    xchg ax,si                          ; SI = new low, AX = new high
    push dx                             ; lowest digit is pushed first
    loop .divide
    mov  cx,[bp+10]
    mov  di,[bp+8]
.write:
    pop  dx                             ; highest digit comes off first
    add  dl,'0'
    mov  [di],dl
    inc  di
    loop .write
    BACK


; UpdateLabels | Turn the counters into HUD text.
; Inputs: score, coins, seconds, lives, bonus, hp. Outputs: digit strings.
; Registers: none.

UpdateLabels:
    push ax
    PASS 6                              ; score: 6 digits
    PASS score_digits
    push word [score_high]
    push word [score_low]
    call FormatNumber
    add  sp,8
    PASS 2                              ; coins: 2 digits
    PASS coin_digits
    xor  ax,ax
    push ax
    push word [coins]
    call FormatNumber
    add  sp,8
    PASS 3                              ; time: 3 digits
    PASS time_digits
    xor  ax,ax
    push ax
    push word [seconds]
    call FormatNumber
    add  sp,8
    PASS 2                              ; lives: 2 digits
    PASS life_digits
    xor  ax,ax
    push ax
    push word [lives]
    call FormatNumber
    add  sp,8
    PASS 5                              ; time bonus: 5 digits
    PASS bonus_digits
    xor  ax,ax
    push ax
    push word [bonus]
    call FormatNumber
    add  sp,8
    ; hearts: '*' = filled, '@' = empty (font glyphs in art.inc)
    mov  byte [health_text+1],'@'
    cmp  byte [hp],2
    jne  .done
    mov  byte [health_text+1],'*'
.done:
    pop  ax
    ret


; DrawHUD | Fixed top strip: score, coins, world, time, lives, health.
; Input ES: render segment. Registers: none.

DrawHUD:
    push ax
    RECT 0,0,320,16,INK
    TEXT 5,4,score_text,WHITE
    TEXT 84,4,coin_text,GOLD
    TEXT 137,4,world_text,WHITE
    TEXT 199,4,time_text,WHITE
    TEXT 252,4,life_text,WHITE
    TEXT 300,4,health_text,12
    RECT 0,192,320,8,0                  ; bottom 8 pixels stay black
    pop  ax
    ret


; DrawPanel | Bordered box used by the menu and end screens.
; Input ES: render segment. Registers: none.

DrawPanel:
    push ax
    RECT 55,53,210,99,INK
    RECT 58,56,204,93,3
    RECT 61,59,198,87,INK
    pop  ax
    ret


; DrawFrame | Clear the back buffer, draw the current screen, copy to VGA.
; Inputs: state, scene, buffer_seg. Outputs: picture. Registers: none.

DrawFrame:
    SAVE
    push ds
    push es
    ; clear the back buffer to sky colour with one block fill
    mov  es,[buffer_seg]
    xor  di,di
    mov  al,SKY
    mov  ah,al
    mov  cx,32000
    cld
    rep  stosw
    call UpdateLabels

    ; choose what to draw (the screens are far away, so each test
    ; skips over a normal JMP: 8086 conditional jumps reach 127 bytes)
    cmp  byte [state],TITLE
    jne  .not_title
    jmp  .title
.not_title:
    cmp  byte [state],LIFE_LOST
    jne  .not_lost
    jmp  .lost
.not_lost:
    cmp  byte [state],COMPLETE
    jne  .not_complete
    jmp  .complete
.not_complete:
    cmp  byte [state],GAME_OVER
    jne  .not_over
    jmp  .over
.not_over:
    ; PLAY, PAUSED, DYING and WIN_SEQUENCE show the level
    call DrawMap
    call DrawActors
    call DrawHUD
    cmp  byte [state],PAUSED_STATE
    je   .paused
    jmp  .present
.paused:
    call DrawPanel
    TEXT 142,87,pause_text,GOLD
    TEXT 100,110,pause_hint,WHITE
    jmp  .present

.title:
    call DrawMap
    call DrawPanel
    TEXT 97,66,game_title,GOLD
    TEXT 88,79,game_subtitle,WHITE
    TEXT 110,98,start_text,WHITE
    TEXT 110,111,exit_text,WHITE
    cmp  byte [menu_choice],0
    jne  .exit_selected
    TEXT 96,98,select_text,GOLD
    jmp  .title_hint
.exit_selected:
    TEXT 96,111,select_text,GOLD
.title_hint:
    TEXT 72,130,controls_text,WHITE
    jmp  .present

.lost:
    call DrawPanel
    TEXT 94,76,world_text,GOLD
    TEXT 112,99,life_text,WHITE
    xor  ax,ax
    push ax
    PASS small_stand_art
    PASS 94
    PASS 89
    call DrawSprite
    add  sp,8
    jmp  .present

.complete:
    call DrawPanel
    TEXT 94,62,win_text,GOLD
    TEXT 94,75,score_text,WHITE
    TEXT 94,87,coin_text,WHITE
    TEXT 168,87,time_text,WHITE
    TEXT 94,100,bonus_text,GOLD
    TEXT 94,126,return_text,WHITE
    jmp  .present

.over:
    call DrawPanel
    TEXT 94,73,over_text,GOLD
    TEXT 94,97,score_text,WHITE
    TEXT 94,122,return_text,WHITE

    ; copy the finished picture to video memory with one block move
.present:
    mov  ds,[buffer_seg]
    mov  ax,0A000h
    mov  es,ax
    xor  si,si
    xor  di,di
    mov  cx,32000
    cld
    rep  movsw
    pop  es
    pop  ds
    BACK
