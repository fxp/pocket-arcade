.setcpu "65816"
.a8
.i16
SCENE   = $00                 ; 24-bit pointer to current LoROM asset bank
stage   = $03
state   = $04                 ; intro, flight, clear, exhausted, ending
pos     = $05
goal    = $06
fuel    = $07
flight  = $08                 ; signed cell delta, or zero while stationary
delay   = $09
dirty   = $0a
old_hi  = $0b
old_lo  = $0c
new_hi  = $0d
new_lo  = $0e
candidate = $0f
cleared = $0700
tilemap = $0800

.macro index_x
    rep #$20
    .a16
    and #$00ff
    tax
    sep #$20
    .a8
.endmacro

.segment "CODE"
reset:
    sei
    clc
    xce
    rep #$38
    .a16
    ldx #$1fff
    txs
    lda #0
    tcd
    sep #$20
    .a8
    lda #$80
    sta $2100
    stz $4200
    stz $420b
    stz $420c
    stz $2130
    stz $2131
    stz $2133
    stz $212e
    stz $212f
    stz $2132
    lda #5
    sta $2105                 ; 16-wide, 8-high BG1 tilemap cells
    lda #$60
    sta $2107                 ; tilemap at VRAM word $6000
    stz $210b                 ; 4bpp patterns from word $0000
    stz $210d
    stz $210d
    stz $210e
    stz $210e
    lda #1
    sta $212c
    sta $212d                 ; high-res interleaves main and sub dots
    sta $4200                 ; auto joypad read
    stz stage
    stz state
    stz cleared
    stz old_hi
    stz old_lo
    jsr load_scene

main:
    jsr compose_if_dirty
wait_active:
    bit $4212
    bmi wait_active
wait_blank:
    bit $4212
    bpl wait_blank
    lda dirty
    beq scan_pad
    jsr upload_map
    stz dirty
scan_pad:
    lda #$0f
    sta $2100
    lda $4212
    and #1
    bne scan_pad
    lda old_hi
    eor #$ff
    and $4219
    sta new_hi
    lda $4219
    sta old_hi
    lda old_lo
    eor #$ff
    and $4218
    sta new_lo
    lda $4218
    sta old_lo
    jsr update
    bra main

load_scene:
    lda #$80
    sta $2100
    lda stage
    inc
    sta SCENE+2
    stz SCENE
    lda #$80
    sta SCENE+1
    sta $2115
    stz $2121
    stz $4300
    lda #$22
    sta $4301
    ldx #$8000
    stx $4302
    lda SCENE+2
    sta $4304
    ldx #32
    stx $4305
    lda #1
    sta $420b
    ldx #0
    stx $2116
    lda #1
    sta $4300
    lda #$18
    sta $4301
    ldx #$9000
    stx $4302
    ldy #$0c50
    rep #$20
    .a16
    lda [SCENE],y
    sta $4305
    sep #$20
    .a8
    lda #1
    sta $420b
restart:
    ldy #$856
    lda [SCENE],y
    sta pos
    iny
    lda [SCENE],y
    sta goal
    iny
    lda [SCENE],y
    sta fuel
    stz flight
    stz delay
    inc dirty
    rts

update:
    lda state
    cmp #1
    beq playing
    lda new_hi
    and #$10
    bne next_state
    lda new_lo
    bpl idle
next_state:
    lda state
    beq activate
    cmp #2
    beq next_stage
    cmp #4
    bne retry
    stz stage
    stz cleared
    bra enter_stage
next_stage:
    inc stage
enter_stage:
    lda #1
    sta state
    jmp load_scene
retry:
    jsr restart
activate:
    lda #1
    sta state
    inc dirty
idle:
    rts
playing:
    lda new_hi
    bmi retry
    lda flight
    bne travel
    lda new_hi
    lsr
    bcs right
    lsr
    bcs left
    lsr
    bcs down
    lsr
    bcc idle
    lda #$f7
    bra begin_flight
down:
    lda #9
    bra begin_flight
left:
    lda #$ff
    bra begin_flight
right:
    lda #1
begin_flight:
    sta flight
    jsr next_cell
    bcs valid
    stz flight                 ; pushing against a wall costs no flight
    rts
valid:
    dec fuel
    stz delay
travel:
    lda delay
    beq advance
    dec delay
    rts
advance:
    jsr next_cell
    bcc dock
    lda candidate
    sta pos
    lda #3
    sta delay
    inc dirty
    rts
dock:
    stz flight
    lda pos
    cmp goal
    bne check_fuel
    lda stage
    inc
    sta cleared
    cmp #6
    beq all_clear
    lda #2
    bra set_state
all_clear:
    lda #4
    bra set_state
check_fuel:
    lda fuel
    bne idle
    lda #3
set_state:
    sta state
    inc dirty
    rts

next_cell:
    lda pos
    index_x
    lda flight
    cmp #1
    bne check_left
    lda columns,x
    cmp #8
    beq blocked
    bra check_tile
check_left:
    cmp #$ff
    bne check_tile
    lda columns,x
    beq blocked
check_tile:
    lda pos
    clc
    adc flight
    cmp #54
    bcs blocked
    sta candidate
    rep #$20
    .a16
    and #$00ff
    clc
    adc #$820
    tay
    sep #$20
    .a8
    lda [SCENE],y
    bne blocked
    sec
    rts
blocked:
    clc
    rts

compose_if_dirty:
    lda dirty
    bne compose
    rts
compose:
    ldy #32
    rep #$20
    .a16
base_loop:
    lda [SCENE],y
    sta tilemap-32,y
    iny
    iny
    cpy #32+2048
    bne base_loop

    lda pos
    and #$00ff
    asl
    tax
    lda offsets,x
    tax
    ldy #$c18
    sep #$20
    .a8
    lda pos
    cmp goal
    bne draw_player
    ldy #$c24
draw_player:
    rep #$20
    .a16
.repeat 3, row
.repeat 2, col
    lda [SCENE],y
    sta tilemap+row*64+col*2,x
    iny
    iny
.endrepeat
.endrepeat
    lda state
    and #$00ff
    xba
    lsr                       ; state * 128
    clc
    adc #$900
    tay
    ldx #0
footer_loop:
    lda [SCENE],y
    sta tilemap+26*64,x
    iny
    iny
    inx
    inx
    cpx #128
    bne footer_loop
    sep #$20
    .a8
    lda fuel
    index_x
    beq composed
    ldy #$c42
    rep #$20
    .a16
    txa
    asl
    tax
    lda [SCENE],y
pip_loop:
    sta tilemap+21*64+20*2-2,x
    dex
    dex
    bne pip_loop
    sep #$20
    .a8
composed:
    rts

upload_map:
    lda #$80
    sta $2115
    ldx #$6000
    stx $2116
    lda #1
    sta $4300
    lda #$18
    sta $4301
    ldx #tilemap
    stx $4302
    stz $4304
    ldx #2048
    stx $4305
    lda #1
    sta $420b
    rts

columns:
.repeat 54,n
.byte n .mod 9
.endrepeat
offsets:
.repeat 54,n
.word (8+3*(n/9))*64+2+(n .mod 9)*4
.endrepeat
irq: rti

.segment "HEADER"
.byte "PRISM CROSSING       "
.byte $20,0,8,0,1,$33,0
.word 0,$ffff
.segment "VECTORS"
.repeat 12
.word irq
.endrepeat
.word irq,irq,reset,irq
.repeat 6,n
.segment .sprintf("S%d",n)
.incbin .sprintf("build/sector%d.bin",n)
.endrepeat
