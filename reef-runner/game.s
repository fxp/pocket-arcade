/* Reef Runner. Original 68000 cartridge for a 40-cell NTSC Mega Drive. */
.equ ctrl, 0xc00004
.equ data, 0xc00000
.equ psg,  0xc00011
.equ stage,    0xff0000
.equ state,    0xff0002     /* 0 title, 1 play, 2 rescued, 3 cleared, 4 ending */
.equ position, 0xff0004
.equ air,      0xff0006
.equ found,    0xff0008
.equ lastpad,  0xff000a
.equ repeat,   0xff000c
.equ facing,   0xff000e
.equ ringing,  0xff0010
.equ progress, 0xff0700

.section .text
.long 0x00fffffc,boot
.rept 62
    .long trap_return
.endr
.ascii "SEGA MEGA DRIVE "
.ascii "(C)REEF 2026.NOV"
.ascii "REEF RUNNER"
.space 37,0x20
.ascii "REEF RUNNER"
.space 37,0x20
.ascii "GM 20261125-00"
.word 0
.ascii "J               "
.long 0,0x3ffff,0xff0000,0xffffff
.space 12,0x20
.space 12,0x20
.space 40,0x20
.ascii "JUE             "

boot:
    move.w #0x2700,sr
    move.b 0xa10001,d0
    andi.b #0xf,d0
    beq.s hardware_ready
    move.l #0x53454741,0xa14000
hardware_ready:
    move.w #0x100,0xa11100
    move.w #0x100,0xa11200
    move.b #0x40,0xa10009
    move.b #0x40,0xa10003
    move.b #0x9f,psg
    move.b #0xbf,psg
    move.b #0xdf,psg
    move.b #0xff,psg
    lea vdp_regs,a0
    moveq #23,d0
    move.w ctrl,d1
vdp_init:
    move.w (a0)+,ctrl
    dbra d0,vdp_init
    move.l #0x40000000,ctrl
    move.w #0x7fff,d0
clear_vram:
    move.w #0,data
    dbra d0,clear_vram
    move.l #0x40000010,ctrl       /* VSRAM */
    move.l #0,data
    move.l #0xc0000000,ctrl
    lea palette,a0
    moveq #15,d0
palette_loop:
    move.w (a0)+,data
    dbra d0,palette_loop
    move.l #0x60000002,ctrl
    lea hud_tiles,a0
    move.w #(hud_end-hud_tiles)/2-1,d0
hud_load:
    move.w (a0)+,data
    dbra d0,hud_load
    lea stage,a0
    moveq #8,d0
zero:
    clr.w (a0)+
    dbra d0,zero
    clr.b progress
    moveq #0,d0
    bsr draw_screen
main:
    bsr vblank
    tst.w ringing
    beq.s quiet
    subq.w #1,ringing
    bne.s quiet
    move.b #0x9f,psg
quiet:
    bsr pad
    move.w lastpad,d5
    not.w d5
    and.w d6,d5                 /* pressed this frame */
    move.w d6,lastpad
    cmpi.w #1,state
    beq play
    andi.w #0xf0,d5
    beq main
    cmpi.w #3,state
    bne.s no_advance
    addq.w #1,stage
    bra start_dive
no_advance:
    cmpi.w #2,state
    beq start_dive
    clr.w stage
    clr.b progress
start_dive:
    bsr chart_data
    clr.w d0
    move.b (a3),d0
    move.w d0,position
    move.b 5(a3),d0
    move.w d0,air
    clr.w found
    clr.w facing
    clr.w repeat
    move.w #1,state
    move.w stage,d0
    addq.w #4,d0
    bsr draw_screen
    bsr instruments
    bra main

play:
    btst #7,d5
    bne start_dive
    andi.w #0x0f,d6
    beq release
    andi.w #0x0f,d5
    bne move_now
    subq.w #1,repeat
    bgt main
move_now:
    move.w #10,repeat
    moveq #0,d0
    move.w position,d0
    divu.w #14,d0
    move.w d0,d2                /* y */
    swap d0
    move.w d0,d1                /* x */
    btst #0,d6
    beq.s not_up
    subq.w #1,d2
    bra.s bounds
not_up:
    btst #1,d6
    beq.s not_down
    addq.w #1,d2
    bra.s bounds
not_down:
    btst #2,d6
    beq.s go_right
    subq.w #1,d1
    move.w #0x800,facing
    bra.s bounds
go_right:
    addq.w #1,d1
    clr.w facing
bounds:
    cmpi.w #13,d1
    bhi main
    cmpi.w #7,d2
    bhi main
    mulu.w #14,d2
    add.w d1,d2
    bsr chart_data
    tst.b 6(a3,d2.w)
    bne main
    move.w d2,position
    subq.w #1,air
    moveq #0,d3
    lea 2(a3),a0
check_pearl:
    cmp.b (a0)+,d2
    bne.s no_pearl
    move.w found,d4
    bset d3,d4
    bne.s no_pearl
    move.w d4,found
    move.b #0x87,psg
    move.b #0x09,psg
    move.b #0x94,psg
    move.w #7,ringing
no_pearl:
    addq.w #1,d3
    cmpi.w #3,d3
    blo.s check_pearl
    cmp.b 1(a3),d2
    bne.s remaining
    cmpi.w #7,found
    bne.s remaining
    move.w stage,d0
    addq.w #1,d0
    move.b d0,progress
    cmpi.w #3,d0
    beq.s final_dive
    move.w #3,state
    moveq #2,d0
    bra.s result
final_dive:
    move.w #4,state
    moveq #3,d0
    bra.s result
remaining:
    tst.w air
    beq.s rescue
    bsr instruments
    bra main
rescue:
    move.w #2,state
    moveq #1,d0
result:
    bsr draw_screen
    bra main
release:
    clr.w repeat
    bra main

chart_data:
    move.w stage,d0
    mulu.w #118,d0
    lea charts,a3
    adda.l d0,a3
    rts

vblank:
    move.w ctrl,d0
    btst #3,d0
    bne.s vblank
wait_start:
    move.w ctrl,d0
    btst #3,d0
    beq.s wait_start
    rts

pad:
    move.b #0x40,0xa10003
    nop
    nop
    moveq #0,d6
    move.b 0xa10003,d6
    not.b d6
    andi.w #0x3f,d6
    move.b #0,0xa10003
    nop
    nop
    move.b 0xa10003,d0
    not.b d0
    andi.w #0x30,d0
    lsl.w #2,d0
    or.w d0,d6
    move.b #0x40,0xa10003
    rts

draw_screen:
    move.w #0x8104,ctrl
    lea screens,a0
    lsl.w #2,d0
    movea.l (a0,d0.w),a0
    move.l #0x40000000,ctrl
    move.w (a0)+,d1
copy_tiles:
    move.w (a0)+,data
    dbra d1,copy_tiles
    move.l #0x40000003,ctrl
    move.w #1791,d1
copy_names:
    move.w (a0)+,data
    dbra d1,copy_names
    move.l #0x50000003,ctrl
    move.l #0,data              /* hide sprite list */
    move.w #0x8144,ctrl
    rts

instruments:
    /* Name-table addresses for the two-digit air gauge and pearl counter. */
    move.l #0x45c00003,ctrl
    moveq #0,d0
    move.w air,d0
    divu.w #10,d0
    move.w d0,d1
    addi.w #1288,d1
    move.w d1,data
    swap d0
    addi.w #1288,d0
    move.w d0,data
    move.l #0x48400003,ctrl
    moveq #0,d0
    move.w found,d1
    lsr.w #1,d1
    addx.w d0,d0
    lsr.w #1,d1
    bcc.s one
    addq.w #1,d0
one:
    lsr.w #1,d1
    bcc.s two
    addq.w #1,d0
two:
    addi.w #1288,d0
    move.w d0,data
    bsr chart_data
    move.l #0x50000003,ctrl
    move.w position,d0
    move.w #1280,d1
    or.w facing,d1
    move.w #0x0501,d2           /* 2x2 tiles, link to sprite 1 */
    bsr sprite
    lea 2(a3),a0
    moveq #0,d3
pearls:
    moveq #0,d0
    move.b (a0)+,d0
    move.w #1284,d1
    move.w #0x0502,d2
    add.w d3,d2
    cmpi.w #2,d3
    bne.s link_ok
    move.w #0x0500,d2
link_ok:
    move.w found,d4
    btst d3,d4
    beq.s visible
    move.w #0,data
    move.w d2,data
    move.w d1,data
    move.w #0,data
    bra.s next_pearl
visible:
    bsr sprite
next_pearl:
    addq.w #1,d3
    cmpi.w #3,d3
    blo.s pearls
    rts

sprite:
    andi.l #0xffff,d0
    divu.w #14,d0
    move.w d0,d4
    lsl.w #4,d4
    addi.w #192,d4
    move.w d4,data
    move.w d2,data
    move.w d1,data
    swap d0
    lsl.w #4,d0
    addi.w #144,d0
    move.w d0,data
    rts
trap_return: rte

vdp_regs:
    .word 0x8004,0x8104,0x8230,0x833c,0x8407,0x8568,0x8600,0x8701
    .word 0x8800,0x8900,0x8aff,0x8b00,0x8c81,0x8d3e,0x8e00,0x8f02
    .word 0x9001,0x9100,0x9200,0x9300,0x9400,0x9500,0x9600,0x9700
palette: .incbin "build/palette.bin"
hud_tiles: .incbin "build/hud.bin"
hud_end:
charts: .incbin "build/charts.bin"
.include "build/screens.inc"
