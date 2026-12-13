.setcpu "HuC6280"

; Registers on the physical I/O page (MPR0). Zero page maps to work RAM at $2000.
VDATA = $0002
PAD = $1000
state = $00
tower = $01
cursor = $02
rings = $03
held = $04
edge = $05
sample = $06
envelope = $07
slot = $08
pitch = $09
notes = $10
goals = $14
progress = $2700

.macro reg id, value
    st0 #id
    st1 #<value
    st2 #>value
.endmacro

.segment "CODE"
reset:
    sei
    csh
    cld
    lda #$ff
    tam #1
    lda #$f8
    tam #2
    ldx #$ff
    txs
    stz $0c01
    lda #7
    sta $1402
    stz $2000
    tii $2000,$2001,$1fff
    reg 5,0
    reg 7,0
    reg 8,0
    reg 9,0                 ; 32 × 32 tile BAT
    reg 10,$0202
    reg 11,$041f            ; 256 active horizontal pixels
    reg 12,$1702
    reg 13,$00df            ; 224 active lines
    reg 14,$000c
    reg 15,0
    lda #4
    sta $0400
    stz $0402
    stz $0403
    tia palette,$0404,32
    stz $0402
    lda #1
    sta $0403
    tia palette,$0404,2            ; border color
    lda #1
    tam #4
    inc a
    tam #8
    inc a
    tam #16
    inc a
    tam #32
    reg 0,$1000
    st0 #2
    tia $4000,VDATA,$8000
    lda #5
    tam #4
    inc a
    tam #8
    jsr init_sound
    jsr draw_scene
main:
    lda a:$0000
    and #$20
    beq main
    jsr quiet
    jsr read_pad
    lda edge
    beq main
    lda state
    cmp #1
    beq playing
    lda edge
    and #$09                ; button I or Run
    beq main
    lda state
    cmp #4
    bne not_ending
    stz tower
    stz progress
not_ending:
    cmp #2
    bne start_level
    inc tower
start_level:
    jsr restart
    bra main
playing:
    lda edge
    and #2
    bne start_level
    lda edge
    and #$80                ; left
    beq move_right
    dec cursor
    lda cursor
    and #3
    sta cursor
    bra refresh
move_right:
    lda edge
    and #$20
    beq strike
    inc cursor
    lda cursor
    and #3
    sta cursor
    bra refresh
strike:
    lda edge
    and #1
    beq main
    ldx cursor
    jsr raise
    inx
    txa
    and #3
    tax
    jsr raise
    dec rings
    jsr ring
    ldx #3
compare:
    lda notes,x
    cmp goals,x
    bne unsolved
    dex
    bpl compare
    lda tower
    inc a
    sta progress
    cmp #6
    beq ending
    lda #2
    bra result
ending:
    lda #4
    bra result
unsolved:
    lda rings
    bne refresh
    lda #3
result:
    sta state
    jsr draw_scene
    jmp main
refresh:
    jsr instruments
    jmp main

raise:
    inc notes,x
    lda notes,x
    and #3
    sta notes,x
    rts

restart:
    ldx tower
    lda budget,x
    sta rings
    txa
    asl a
    asl a
    tay
    ldx #0
copy:
    lda initial,y
    sta notes,x
    lda target,y
    sta goals,x
    iny
    inx
    cpx #4
    bne copy
    stz cursor
    lda #1
    sta state
    jsr draw_scene
    jmp instruments

draw_scene:
    reg 0,0
    st0 #2
    lda state
    beq intro
    cmp #1
    beq board
    cmp #2
    beq tuned
    cmp #3
    beq missed
    tia $5c00,VDATA,$700
    bra enable
intro:
    tia $4000,VDATA,$700
    bra enable
board:
    tia $4700,VDATA,$700
    bra enable
tuned:
    tia $4e00,VDATA,$700
    bra enable
missed:
    tia $5500,VDATA,$700
enable:
    reg 5,$0088
    rts

; Refresh only the note pairs, selector and numeric readouts.
instruments:
    stz slot
next_slot:
    stz pitch
next_pitch:
    ldx pitch
    st0 #0
    lda row_lo,x
    ldy slot
    clc
    adc columns,y
    sta a:$0002
    lda row_hi,x
    sta a:$0003
    st0 #2
    ldx #0
    lda a:$2000+notes,y
    cmp pitch
    bne put_note
    ldx #2
put_note:
    jsr icon
    ldx #0
    lda a:$2000+goals,y
    cmp pitch
    bne put_target
    ldx #4
put_target:
    jsr icon
    inc pitch
    lda pitch
    cmp #4
    bne next_pitch

    st0 #0
    lda #<(21*32)
    clc
    adc columns,y
    sta a:$0002
    lda #>(21*32)
    sta a:$0003
    st0 #2
    ldx #6
    cpy cursor
    bne put_cursor
    ldx #8
put_cursor:
    jsr icon
    inc slot
    lda slot
    cmp #4
    bne next_slot
    reg 0,26
    st0 #2
    lda tower
    inc a
    jsr digit
    reg 0,(27*32+19)
    st0 #2
    lda rings
digit:
    asl a
    tax
    lda digits,x
    sta a:$0002
    lda digits+1,x
    sta a:$0003
    rts
icon:
    lda icons,x
    sta a:$0002
    lda icons+1,x
    sta a:$0003
    rts

read_pad:
    lda #1
    sta PAD
    jsr settle
    lda #3
    sta PAD
    jsr settle
    lda #1
    sta PAD
    jsr settle
    lda PAD
    asl a
    asl a
    asl a
    asl a
    sta sample
    stz PAD
    jsr settle
    lda PAD
    and #15
    ora sample
    eor #$ff
    tax
    eor held
    stx held
    and held
    sta edge
settle:
    rts

init_sound:
    stz $0800
    lda #$ff
    sta $0801
    sta $0805
    lda #$40
    sta $0804
    stz $0804
    ldx #0
wave_loop:
    lda wave,x
    sta $0806
    inx
    cpx #32
    bne wave_loop
    rts
ring:
    ldx cursor
    lda notes,x
    clc
    adc cursor
    tax
    lda freq,x
    sta $0802
    lda #1
    sta $0803
    lda #31
    sta envelope
    ora #$80
    sta $0804
    rts
quiet:
    lda envelope
    beq silent
    dec envelope
    ora #$80
    sta $0804
silent:
    rts

columns: .byte 5,12,19,26
row_lo: .lobytes 20*32,18*32,16*32,14*32
row_hi: .hibytes 20*32,18*32,16*32,14*32
freq: .byte 248,219,193,168,145,120,98
budget: .byte 4,5,6,7,7,6
initial: .byte 0,1,2,3, 1,2,0,1, 2,0,3,1, 1,1,3,3, 2,1,3,0, 0,1,1,0
target:  .byte 1,2,3,0, 3,0,1,2, 0,3,1,2, 2,0,3,1, 1,3,2,0, 3,2,0,1
palette: .incbin "build/palette.bin"
.include "build/ids.inc"
irq: rti
.segment "VECTORS"
.word irq,irq,irq,irq,reset
.segment "TILES"
.incbin "build/tiles.bin"
.segment "SCENES"
.incbin "build/scenes.bin"
