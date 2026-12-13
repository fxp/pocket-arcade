; Harbor Breaker — mapper 0, one PRG and one CHR bank, standard NES joypad.
.setcpu "6502"

CTRL=$2000
MASK=$2001
STATUS=$2002
SCROLL=$2005
ADDR=$2006
DATA=$2007
PAD=$4016
OAM=$0200
MAIL=$0700
TITLE=0
SERVE=1
PLAY=2
PAUSE=3
LOST=4
WON=5
AKEY=$80
START=$10
LEFT=$02
RIGHT=$01

.segment "HEADER"
.byte $4e,$45,$53,$1a,1,1,0,0,0,0,0,0,0,0,0,0

.segment "ZEROPAGE"
source: .res 2
text: .res 2
addr: .res 2
state: .res 1
wave: .res 1
lives: .res 1
score: .res 2
hundreds: .res 2
bat: .res 1
ballx: .res 1
bally: .res 1
xvel: .res 1
yvel: .res 1
oldx: .res 1
oldy: .res 1
held: .res 1
prev: .res 1
edges: .res 1
left_count: .res 1
dirty: .res 1
id: .res 1
row: .res 1
column: .res 1
tmp: .res 1
hud_dirty: .res 1

.segment "BSS"
bricks: .res 28
digits: .res 4

.segment "CODE"
reset:
    sei
    cld
    ldx #$ff
    txs
    inx
    stx CTRL
    stx MASK
    stx $4010
    lda #$40
    sta $4017
    jsr wait_vblank
    jsr wait_vblank
    lda #0
clear_ram:
    sta $0000,x
    sta $0200,x
    sta $0300,x
    sta $0700,x
    inx
    bne clear_ram
    lda #1
    sta $4015
    jsr set_palette
    lda #<title_map
    ldx #>title_map
    jsr load_map
    jsr scroll_home
    lda #$0a
    sta MASK
loop:
    jsr wait_vblank
    lda state
    beq @input
    jsr flush_frame
@input:
    jsr read_pad
    lda state
    bne @game
    lda edges
    and #(AKEY|START)
    beq loop
    jsr new_game
    jmp loop
@game:
    cmp #LOST
    bcc @active
    lda edges
    and #(AKEY|START)
    beq loop
    jsr new_game
    jmp loop
@active:
    cmp #PAUSE
    bne @moving
    lda edges
    and #START
    beq loop
    lda #PLAY
    sta state
    inc hud_dirty
    jmp loop
@moving:
    jsr move_bat
    lda state
    cmp #SERVE
    bne @flight
    jsr attach_ball
    lda edges
    and #(AKEY|START)
    beq loop
    lda #1
    sta xvel
    lda #$fe
    sta yvel
    lda #PLAY
    sta state
    inc hud_dirty
    jsr sound_serve
    jmp loop
@flight:
    lda edges
    and #START
    beq @go
    lda #PAUSE
    sta state
    inc hud_dirty
    jmp loop
@go:
    jsr fly
    jmp loop

wait_vblank:
    bit STATUS
    bpl wait_vblank
    rts
scroll_home:
    lda #0
    sta SCROLL
    sta SCROLL
    rts
read_pad:
    lda held
    sta prev
    lda #1
    sta PAD
    lda #0
    sta PAD
    ldx #8
@bit:
    lda PAD
    lsr a
    rol held
    dex
    bne @bit
    lda prev
    eor #$ff
    and held
    sta edges
    rts
set_palette:
    bit STATUS
    lda #$3f
    sta ADDR
    lda #0
    sta ADDR
    ldx #0
@copy:
    lda palette,x
    sta DATA
    inx
    cpx #32
    bne @copy
    rts
load_map:
    sta source
    stx source+1
    bit STATUS
    lda #$20
    sta ADDR
    lda #0
    sta ADDR
    ldy #0
    ldx #4
@copy:
    lda (source),y
    sta DATA
    iny
    bne @copy
    inc source+1
    dex
    bne @copy
    rts

new_game:
    lda #0
    sta MAIL+6
    sta score
    sta score+1
    sta wave
    lda #3
    sta lives
new_wave:
    lda #0
    sta MASK
    lda #$18
    sta CTRL
    lda #<field_map
    ldx #>field_map
    jsr load_map
    lda #0
    sta left_count
    sta id
    ldx wave
    lda wave_offset,x
    sta tmp
@slot:
    ldx tmp
    lda layouts,x
    ldx id
    sta bricks,x
    cmp #0
    beq @skip
    inc left_count
    jsr draw_brick
@skip:
    inc tmp
    inc id
    lda id
    cmp #28
    bne @slot
    lda #$ff
    sta dirty
    lda #$f0
    ldx #0
@hide:
    sta OAM,x
    inx
    bne @hide
    lda #112
    sta bat
    lda #SERVE
    sta state
    lda #1
    sta hud_dirty
    jsr attach_ball
    jsr flush_frame
    jsr wait_vblank
    jsr scroll_home
    lda #$1e
    sta MASK
    rts

move_bat:
    lda held
    and #LEFT
    beq @right
    lda bat
    cmp #11
    bcc @left_limit
    sec
    sbc #4
    sta bat
    rts
@left_limit:
    lda #7
    sta bat
    rts
@right:
    lda held
    and #RIGHT
    beq @done
    lda bat
    cmp #213
    bcs @right_limit
    clc
    adc #4
    sta bat
    rts
@right_limit:
    lda #217
    sta bat
@done:
    rts
attach_ball:
    lda bat
    clc
    adc #13
    sta ballx
    lda #191
    sta bally
    rts

fly:
    lda ballx
    sta oldx
    clc
    adc xvel
    sta ballx
    cmp #7
    bcc @wall
    cmp #244
    bcc @vertical
@wall:
    lda oldx
    sta ballx
    jsr flip_x
@vertical:
    lda bally
    sta oldy
    clc
    adc yvel
    sta bally
    cmp #41
    bcs @paddle
    lda #41
    sta bally
    jsr flip_y
@paddle:
    lda yvel
    bmi @bricks
    lda bally
    cmp #192
    bcc @bricks
    cmp #199
    bcs @bottom
    lda ballx
    clc
    adc #3
    sec
    sbc bat
    cmp #32
    bcs @bottom
    lsr a
    lsr a
    tax
    lda angles,x
    sta xvel
    lda #$fe
    sta yvel
    lda #191
    sta bally
    jsr sound_bat
    rts
@bottom:
    lda bally
    cmp #222
    bcs :+
    rts
:
    dec lives
    lda #1
    sta hud_dirty
    lda lives
    beq @lost
    lda #SERVE
    sta state
    jmp attach_ball
@lost:
    lda #LOST
    jmp settle
@bricks:
    lda bally
    clc
    adc #3
    sec
    sbc #64
    cmp #64
    bcs @return
    lsr a
    lsr a
    lsr a
    lsr a
    sta row
    tax
    lda ballx
    clc
    adc #3
    sec
    sbc #16
    cmp #224
    bcs @return
    lsr a
    lsr a
    lsr a
    lsr a
    lsr a
    clc
    adc row_offset,x
    tax
    lda bricks,x
    beq @return
    lda #0
    sta bricks,x
    stx dirty
    ; Crossing a horizontal tile boundary reflects vertically, otherwise the side.
    lda oldy
    clc
    adc #3
    eor collision_rows,x
    and #$f0
    beq @side
    jsr flip_y
    jmp @award
@side:
    jsr flip_x
@award:
    lda oldx
    sta ballx
    lda oldy
    sta bally
    ldx wave
    lda score
    clc
    adc reward,x
    sta score
    bcc @sound
    inc score+1
@sound:
    jsr sound_crate
    lda #1
    sta hud_dirty
    dec left_count
    bne @return
    lda wave
    cmp #2
    beq @clear
    inc wave
    jmp new_wave
@clear:
    lda #WON
    jmp settle
@return:
    rts

settle:
    sta state
    lda #$50
    sta MAIL
    lda #$41
    sta MAIL+1
    lda #$53
    sta MAIL+2
    lda #1
    sta MAIL+3
    lda score
    sta MAIL+4
    lda score+1
    sta MAIL+5
    eor score
    eor #$a5
    sta MAIL+7
    lda #$a5
    sta MAIL+6
    rts
flip_x:
    lda xvel
    eor #$ff
    clc
    adc #1
    sta xvel
    rts
flip_y:
    lda yvel
    eor #$ff
    clc
    adc #1
    sta yvel
    rts
sound_serve:
    lda #$9f
    ldx #$c0
    bne gen_tone
sound_bat:
    lda #$98
    ldx #$da
    bne gen_tone
sound_crate:
    lda #$5a
    ldx #$76
gen_tone:
    sta $4000
    lda #0
    sta $4001
    stx $4002
    lda #$08
    sta $4003
    rts

brick_address:
    ldx id
    lda positions_lo,x
    sta addr
    lda positions_hi,x
    sta addr+1
    sta ADDR
    lda addr
    sta ADDR
    rts
second_row:
    lda addr
    clc
    adc #32
    tax
    lda addr+1
    adc #0
    sta ADDR
    stx ADDR
    rts
draw_brick:
    jsr brick_address
    ldx #0
@top:
    lda crate_tiles,x
    sta DATA
    inx
    cpx #4
    bne @top
    jsr second_row
    ldx #4
@bottom:
    lda crate_tiles,x
    sta DATA
    inx
    cpx #8
    bne @bottom
    rts
erase_brick:
    jsr brick_address
    lda #BLANK
    .repeat 4
        sta DATA
    .endrepeat
    jsr second_row
    lda #BLANK
    .repeat 4
        sta DATA
    .endrepeat
    rts

flush_frame:
    bit STATUS
    lda dirty
    bmi @hud
    sta id
    jsr erase_brick
    lda #$ff
    sta dirty
@hud:
    lda hud_dirty
    beq @sprites
    lda #0
    sta hud_dirty
    jsr paint_score
    jsr message
@sprites:
    lda bat
    sta tmp
    ldx #0
@bat:
    lda #197
    sta OAM,x
    txa
    lsr a
    lsr a
    clc
    adc #245
    sta OAM+1,x
    lda #0
    sta OAM+2,x
    lda tmp
    sta OAM+3,x
    clc
    adc #8
    sta tmp
    inx
    inx
    inx
    inx
    cpx #16
    bne @bat
    lda bally
    ldx state
    cpx #LOST
    bcc @ball
    lda #$f0
@ball:
    sec
    sbc #1
    sta OAM+16
    lda #249
    sta OAM+17
    lda #1
    sta OAM+18
    lda ballx
    sta OAM+19
    lda #0
    sta $2003
    lda #2
    sta $4014
    jmp scroll_home

paint_score:
    lda score
    sta hundreds
    lda score+1
    sta hundreds+1
    ldx #0
@digit:
    ldy #0
@subtract:
    lda hundreds+1
    cmp places_hi,x
    bcc @write
    bne @enough
    lda hundreds
    cmp places_lo,x
    bcc @write
@enough:
    sec
    lda hundreds
    sbc places_lo,x
    sta hundreds
    lda hundreds+1
    sbc places_hi,x
    sta hundreds+1
    iny
    jmp @subtract
@write:
    lda charset,y
    sta digits,x
    inx
    cpx #4
    bne @digit
    lda #$20
    sta ADDR
    lda #$38
    sta ADDR
    ldx #0
@display:
    lda digits,x
    sta DATA
    inx
    cpx #4
    bne @display
    lda #$20
    sta ADDR
    lda #$66
    sta ADDR
    ldx wave
    inx
    lda charset,x
    sta DATA
    lda #$20
    sta ADDR
    lda #$70
    sta ADDR
    ldx lives
    lda charset,x
    sta DATA
    rts

message:
    ldx state
    lda texts_lo,x
    sta text
    lda texts_hi,x
    sta text+1
    cpx #LOST
    bcs @end
    lda #$23
    sta ADDR
    lda #$82
    sta ADDR
    jmp @copy
@end:
    lda #$22
    sta ADDR
    lda #$47
    sta ADDR
@copy:
    ldy #0
@next:
    lda (text),y
    cmp #$ff
    beq @done
    sta DATA
    iny
    bne @next
@done:
    rts
interrupt:
    rti

.segment "RODATA"
.include "build/tiles.inc"
texts_lo: .lobytes msg_space,msg_serve,msg_play,msg_pause,msg_loss,msg_win
texts_hi: .hibytes msg_space,msg_serve,msg_play,msg_pause,msg_loss,msg_win
places_hi: .hibytes 1000,100,10,1
places_lo: .lobytes 1000,100,10,1
angles: .byte -3 & $ff,-2 & $ff,-1 & $ff,-1 & $ff,1,1,2,3
reward: .byte 10,20,30
row_offset: .byte 0,7,14,21
wave_offset: .byte 0,28,56
layouts:
; North pier: 20 containers
.byte 0,1,1,1,1,1,0, 1,1,1,1,1,1,1, 0,1,1,1,1,1,0, 0,0,1,1,1,0,0
; Twin locks: 22 containers
.byte 1,1,1,0,1,1,1, 1,1,0,1,0,1,1, 1,1,0,1,0,1,1, 1,1,1,0,1,1,1
; Beacon: 20 containers
.byte 0,0,1,1,1,0,0, 0,1,1,1,1,1,0, 1,1,1,1,1,1,1, 0,1,1,1,1,1,0
positions_lo:
.repeat 28,i
    .byte <($2102+(i/7)*64+(i .mod 7)*4)
.endrepeat
positions_hi:
.repeat 28,i
    .byte >($2102+(i/7)*64+(i .mod 7)*4)
.endrepeat
collision_rows:
.repeat 28,i
    .byte 64+(i/7)*16
.endrepeat
palette:
.byte $0f,$11,$21,$30, $0f,$18,$27,$37, $0f,$07,$16,$36, $0f,$0c,$2b,$3a
.byte $0f,$21,$16,$30, $0f,$30,$27,$38, $0f,$11,$21,$30, $0f,$09,$19,$29
title_map: .incbin "build/title.nam"
field_map: .incbin "build/field.nam"
.segment "VECTORS"
.word interrupt,reset,interrupt
.segment "CHARS"
.incbin "build/chr.bin"
