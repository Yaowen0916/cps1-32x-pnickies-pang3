| Pang!3 32X M3 - Mega Drive side: boot + pad -> COMM0/8 + Z80
| YM2612 player upload / sound-command forwarding (BGM 01-15,
| F0 stop, F8/F9 fade, FA tempo) + OKI drum forwarding COMM4 +
| SSF bank switching for gfx window slots 5-7 (slave request COMM14,
| master parks via CMD interrupt + COMM12 ack, switch routine runs
| from MD RAM 0xFF0000 because RV=1 takes the cartridge away;
| protocol after WoF_32X p1/md/boot.s bank_sw, read-only reference).
| Cart: SSF 8MB, slots 0-4 fixed identity, slots 5-7 = gfx banks.
| Private research only, not for distribution.
| Structure adapted from WoF_32X p1/md/boot.s (MANA, CC BY-NC-SA 4.0)
| via KotR/pnickj M3. Handshake: 32X boot ROM copies SH-2 program at
| 0x3C0 into SDRAM, COMM0="M_OK", COMM4="S_OK"; crt0 spins until MD
| clears them.
        .include "sh2syms.inc"
        .ifndef SND_TEST
        .equ SND_TEST, 0
        .endif
| MD sound state / probe counters (MD work RAM, below stack at 0xFFFE00)
        .equ MD_SND_RX,   0xFFFC00      | long: COMM2 cmds consumed
        .equ MD_SND_FWD,  0xFFFC04      | long: cmds sent to Z80 mailbox
        .equ MD_SND_DROP, 0xFFFC08      | long: arcade cmds not forwarded
        .equ MD_OKI_CNT,  0xFFFC0C      | long: OKI ring events drained
        .equ MD_LAST_CMD, 0xFFFC10      | word: last COMM2 value seen
        .equ MD_MB_SEQ,   0xFFFC12      | byte: Z80 mailbox sequence
        .equ MD_REGION,   0xFFFC13      | byte: 0 NTSC, 1 PAL (to mailbox)
        .equ MD_OKI_TAIL, 0xFFFC14      | byte: OKI ring tail shadow
        .equ MD_OKI_LAST, 0xFFFC15      | byte: last OKI phrase drained
        .equ MD_POLL_CTR, 0xFFFC16      | word: OKI drain throttle
        .equ MD_DBG_SRC,  0xFFFC20      | word: player src word @886000
        .equ MD_DBG_DST,  0xFFFC22      | word: Z80 RAM word after copy
        .equ MD_DBG_BUS0, 0xFFFC24      | word: A11100 before busreq wait
        .equ MD_DBG_BUS1, 0xFFFC26      | word: A11100 after busreq wait
        .equ MD_DBG_DST2, 0xFFFC28      | word: Z80 RAM word after busrel
        .equ MD_OKI_FWD,  0xFFFC30      | long: OKI events sent via COMM4
        .equ MD_OKI_DROP, 0xFFFC34      | long: OKI ack-timeout drops
        .equ MD_OKI_BUF,  0xFFFD00      | 64 x word: drained event staging
        .section .header,"ax"
        .long   0x01000000              | initial SSP (top of MD work RAM)
        .rept 63
        .long   0x000003F0              | all vectors -> ICD block entry
        .endr
        .org    0x100
        .ascii  "SEGA 32X        "
        .ascii  "(C)SEGA 2026.DEC"
        .ascii  "PANG!3 32X M4                                   "
        .ascii  "PANG!3 32X M4                                   "
        .ascii  "GM PANG32X-1  "
        .word   0x0000                  | checksum (filled by mkrom.py)
        .ascii  "J6              "
        .long   0x00000000,0x003FFFFF   | ROM start/end (4 MB, no SSF)
        .long   0x00FF0000,0x00FFFFFF   | RAM start/end
        .ascii  "            "
        .ascii  "            "
        .ascii  "                                        "
        .ascii  "JUE             "
        .org    0x200
        .macro  jump address
        .word   0x4EF9                  | jmp absolute long
        .long   \address
        .endm
        jump    0x880800                | 1 reset (MD view of cart via 32X)
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_vblank               | 30 level 6 (VBlank)
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        jump    md_rte
        .org    0x3C0
        .ascii  "PANG32X         "      | module name (16)
        .long   0x00000000              | version
        .long   SH2_ROM_OFS             | SH-2 program offset in cart
        .long   0x00001000              | SDRAM destination offset (0x06001000)
        .long   SH2_SIZE                | SH-2 program size
        .long   SH2_MSTART
        .long   SH2_SSTART
        .long   SH2_MVBR
        .long   SH2_SVBR
        .include "icd_block.inc"        | 0x3F0: SEGA MARS initial/security block

        .section .text,"ax"
        .global _start
_start:
        move.w  #0x2700,sr
        lea     0x00FFFE00,sp
        lea     0xC00004,a0             | MD VDP control
        move.w  #0x8004,(a0)            | reg0: H-int off
        move.w  #0x8134,(a0)            | reg1: display off, V-int on, DMA on
        move.w  #0x8C81,(a0)            | reg12: H40 (320px)
        move.w  #0x8F02,(a0)            | reg15: auto-increment 2
        lea     0xC00000,a1             | MD VDP data
        move.l  #0xC0000000,(a0)        | CRAM write addr 0: all black
        moveq   #31,d0
2:      clr.l   (a1)
        dbra    d0,2b
        move.b  #0x40,0xA10009          | pad 1 TH output
        move.b  #0x40,0xA10003          | TH = 1
        move.b  #0x40,0xA1000B          | pad 2 TH output
        move.b  #0x40,0xA10005          | TH = 1
        bsr     snd_init                | upload Z80 player, release it
4:      cmp.l   #0x4D5F4F4B,0xA15120    | wait COMM0 = 'M_OK' (master up)
        bne.s   4b
5:      cmp.l   #0x535F4F4B,0xA15124    | wait COMM4 = 'S_OK' (slave up)
        bne.s   5b
        lea     bank_sw(pc),a1          | SSF switch runs from RAM (WoF order:
        lea     0xFF0000,a2             | bank_id after handshake wait,
        move.w  #(bank_sw_end-bank_sw)/2-1,d0 | before releasing SH-2s)
7:      move.w  (a1)+,(a2)+
        dbra    d0,7b
        | M4: plain 4MB cart, no SSF bank_id (gfx LZ in cart)
        move.w  #0x0000,0xA15120        | release master (COMM0 hi = pad input)
        clr.w   0xA15124                | release slave
        clr.w   0xA15128                | COMM8 = pad2, 10 lframes, 12 park, 14 SSF req
        clr.w   0xA1512A
        clr.w   0xA1512C
        clr.w   0xA1512E
        move.w  #0x2000,sr              | allow level-6 VBlank
        clr.w   0xA15122                | COMM2 = 0
        clr.w   0xA15126                | COMM6 = 0 (SH-2 cpu_bad writes here later)
        .if SND_TEST
        move.l  #0x80000,d0             | test build: settle, then cmd01
snd_delay:
        subq.l  #1,d0
        bne.s   snd_delay
        moveq   #1,d0                   | Stage 1 theme
        bsr     snd_send
        .endif
| MD main loop: bg_step + sound-command forwarding + OKI ring drain
| (M11C: drum events forwarded via COMM4, packed
| 0x8000|phrase<<7|chanmask<<3|vol, SH-2 clears = ack; stop events
| use phrase 0x7F with chanmask = stopped voices). SFX cmds never
| reach here (SH-2 intercepts them for PWM).
| Pad handling stays in the vblank handler below, untouched.
md_main:
        tst.w   0xA1512E                | COMM14 = SSF switch request?
        bne.s   ssf_service
        move.w  0xA15122,d0             | COMM2 = seq<<8 | arcade cmd
        bne.s   md_cmd
md_poll:
        subq.w  #1,MD_POLL_CTR
        bne.s   md_main
        move.w  #0x0100,MD_POLL_CTR     | ~1.25 ms between busreq checks (M4 drum lag)
        bsr     oki_drain
        bra     md_main
md_cmd:
        clr.w   0xA15122                | ack: SH-2 may send the next cmd
        addq.l  #1,MD_SND_RX
        move.w  d0,MD_LAST_CMD
        .if SND_TEST
        addq.l  #1,MD_SND_DROP         | test build: latch BGM ignored
        bra.s   md_poll
        .else
        cmpi.b  #0xF0,d0
        beq.s   md_fwd                  | stop
        cmpi.b  #0xF8,d0
        beq.s   md_fwd                  | fade in
        cmpi.b  #0xF9,d0
        beq.s   md_fwd                  | fade out
        cmpi.b  #0xFA,d0
        beq.s   md_fwd                  | tempo x2.69
        cmpi.b  #0x15,d0
        bhi.s   md_drop
        tst.b   d0
        beq.s   md_drop                 | 0x00 silent
md_fwd:
        bsr     snd_send
        bra.s   md_poll
md_drop:
        addq.l  #1,MD_SND_DROP          | SFX/voice: future PWM/YM-borrow
        bra.s   md_poll
        .endif

| ---- SSF gfx window switch service ----
| COMM14 request: 0x8000 | slot(0-2)<<8 | filebank(5-12).
| Park master (CMD int, ack COMM12=0xA55A, master masks VINT),
| run bank_sw from RAM, release master, ack slave (clear COMM14).
ssf_service:
        move.w  0xA1512E,d0
        move.w  d0,d1
        andi.w  #0x00FF,d1              | d1 = file bank
        move.w  d0,d2
        lsr.w   #8,d2
        andi.w  #0x0003,d2              | d2 = slot 0-2
        move.w  #3,0xA15102             | CMD interrupt to both (slave handler empty, masked in wait)
ssf_wait_park:
        cmp.w   #0xA55A,0xA1512C        | COMM12 park ack
        bne.s   ssf_wait_park
        jsr     0xFF0000                | bank_sw (RAM copy)
        move.w  #0xFFFE,0xA1512C        | release master
ssf_wait_rel:
        tst.w   0xA1512C
        bne.s   ssf_wait_rel
        move.w  #0,0xA15102             | clear CMD
        clr.w   0xA1512E                | ack slave
        bra     md_main

| bank_sw (copied to 0xFF0000): d1=file bank, d2=slot 0-2.
| RV=1, write SSF slot reg, RV=0, rewrite 1MB window reg (PicoDrive
| maps new SSF banks into 0x900000 only when A15105 is written, WoF).
bank_sw:
        move    #0x2700,sr
        bset    #0,0xA15107             | RV = 1
        lea     0xA130FB,a0
        add.w   d2,d2
        move.b  d1,(a0,d2.w)            | slot reg FB/FD/FF
        bclr    #0,0xA15107             | RV = 0
        move.b  #2,0xA15105
        move.b  #3,0xA15105
        move    #0x2000,sr
        rts
| bank_id: slots 5,6,7 = file banks 5,6,7 (gfx banks 0,1,2)
bank_id:
        move    #0x2700,sr
        bset    #0,0xA15107
        move.b  #5,0xA130FB
        move.b  #6,0xA130FD
        move.b  #7,0xA130FF
        bclr    #0,0xA15107
        move.b  #2,0xA15105
        move.b  #3,0xA15105
        move    #0x2000,sr
        rts
bank_sw_end:

| ---- Z80 sound driver plumbing ----
z80_busreq:
        move.w  #0x0100,0xA11100
        move.w  #0x0100,d7              | busack read is open-bus garbage in
z80_wait:                               | MAME 32X (measured), so wait a fixed
        dbra    d7,z80_wait             | delay for the Z80 to halt instead;
        rts                             | harmless on real HW (cmd latency)
z80_busrel:
        move.w  #0x0000,0xA11100
        rts

| snd_send: d0.b = player cmd -> mailbox cmd+seq under busreq
snd_send:
        move.w  d0,-(sp)
        bsr     z80_busreq
        move.w  (sp)+,d0
        move.b  d0,0xA01F00             | MB_CMD
        addq.b  #1,MD_MB_SEQ
        move.b  MD_MB_SEQ,d1
        move.b  d1,0xA01F01             | MB_SEQ (player polls, acks itself)
        addq.l  #1,MD_SND_FWD
        bra     z80_busrel

| oki_drain (M11C): copy OKI ring events to MD staging under busreq,
| release the Z80, then forward each via COMM4 to the SH-2 PWM
| mixer (ack = COMM4 cleared; bounded wait, drop+count on timeout
| so a hung SH-2 cannot wedge the MD loop or the Z80 player).
oki_drain:
        bsr     z80_busreq
        move.b  0xA01F04,d0             | MB_HEAD (Z80 writes)
        move.b  MD_OKI_TAIL,d1
        cmp.b   d1,d0
        beq     oki_done
        lea     MD_OKI_BUF,a1
        moveq   #0,d3                   | staged count
oki_loop:
        moveq   #0,d2
        move.b  d1,d2
        lsl.w   #2,d2
        lea     0xA01E00,a0             | ring base (Z80 0x1E00)
        adda.w  d2,a0
        move.b  (a0),MD_OKI_LAST        | phrase (bit7 = stop)
        move.w  (a0),(a1)+              | phrase + chanvol/mask
        addq.w  #1,d3
        addq.l  #1,MD_OKI_CNT
        addq.b  #1,d1
        andi.b  #0x3F,d1
        cmp.b   d0,d1
        bne.s   oki_loop
        move.b  d1,MD_OKI_TAIL
        move.b  d1,0xA01F05             | MB_TAIL (68k writes)
        bsr     z80_busrel
        lea     MD_OKI_BUF,a1
oki_fwd:
        move.w  (a1)+,d0                | d0 = phrase<<8 | chanvol/mask
        move.w  d0,d1
        lsr.w   #8,d1                   | phrase byte
        btst    #7,d1
        bne.s   oki_stop
        andi.w  #0x007F,d1
        lsl.w   #7,d1                   | phrase<<7
        move.w  d0,d2
        lsr.w   #4,d2
        andi.w  #0x000F,d2              | chanmask
        lsl.w   #3,d2
        or.w    d2,d1
        andi.w  #0x000F,d0              | vol, cap 7
        cmpi.w  #7,d0
        bls.s   oki_vol
        moveq   #7,d0
oki_vol:
        or.w    d0,d1
        bra.s   oki_send
oki_stop:
        move.w  #0x3F80,d1            | phrase 0x7F << 7
        andi.w  #0x0078,d0              | stop mask bits 3-6
        lsr.w   #3,d0
        lsl.w   #3,d0
        or.w    d0,d1
oki_send:
        ori.w   #0x8000,d1
        move.l  #0x3FFFF,d4             | ack wait bound
oki_wait:
        tst.w   0xA15124                | COMM4 free?
        beq.s   oki_put
        subq.l  #1,d4
        bne.s   oki_wait
        addq.l  #1,MD_OKI_DROP
        bra.s   oki_next
oki_put:
        move.w  d1,0xA15124             | COMM4 = packed event
        addq.l  #1,MD_OKI_FWD
oki_next:
        subq.w  #1,d3
        bne.s   oki_fwd
        rts
oki_done:
        bra     z80_busrel

| snd_init: clear state, silence PSG, upload 8 KB player image from
| cart 0x6000 (fixed-bank mirror 0x886000) to Z80 RAM, set region,
| release Z80 reset + bus. Runs before the SH-2 handshake release.
snd_init:
        lea     MD_SND_RX,a0
        moveq   #7,d0
snd_clr:
        clr.l   (a0)+
        dbra    d0,snd_clr
        move.w  #0x0100,MD_POLL_CTR
        clr.l   MD_OKI_FWD
        clr.l   MD_OKI_DROP
        lea     0xC00011,a0             | PSG: silence all 4 channels
        move.b  #0x9F,(a0)
        move.b  #0xBF,(a0)
        move.b  #0xDF,(a0)
        move.b  #0xFF,(a0)
        move.w  0x886000,MD_DBG_SRC
        move.w  #0x0100,0xA11200        | release reset first: busack only
                                        | responds while Z80 is running
        move.w  #0x0100,0xA11100
        move.w  0xA11100,MD_DBG_BUS0
        bsr     z80_busreq
        move.w  0xA11100,MD_DBG_BUS1
        lea     0x886000,a0             | copy while busreq-halted, reset
                                        | still released (MAME 32X blocks
                                        | Z80 RAM writes under reset?)             | player image (cart 0x6000)
        lea     0xA00000,a1             | Z80 RAM (byte-wide bus: copy bytes)
        move.w  #8191,d0
snd_copy:
        move.b  (a0)+,(a1)+
        dbra    d0,snd_copy
        move.w  0xA00000,MD_DBG_DST
        moveq   #0,d0                   | region: version reg bit6 = PAL
        btst    #6,0xA10001
        beq.s   snd_region
        moveq   #1,d0
snd_region:
        move.b  d0,0xA01F03             | MB_REGION (player preserves it)
        move.b  d0,MD_REGION
        move.w  #0x0000,0xA11200        | pulse reset so player starts at 0
        move.w  #0x0100,d0
snd_rpulse:
        dbra    d0,snd_rpulse
        move.w  #0x0100,0xA11200        | release Z80 reset
        move.w  #0x0100,d0
snd_settle:
        dbra    d0,snd_settle
        bsr     z80_busrel
        bsr     z80_busreq              | read back after release
        move.w  0xA00000,MD_DBG_DST2
        bra     z80_busrel

| M10A FIX (integration baseline): jump table had md_vblank at index 28
| (vector 29); WoF has it at index 29 = vector 30 (level 6). MD vblank
| never fired in M8/M9, so COMM0 stayed 0. One md_rte added before
| md_vblank (+1 at table end, 46 entries like WoF). Do not remove.
| VBlank: pad 1 -> COMM0, raw bits (1 = pressed), same mapping as WoF:
| 0 U 1 D 2 L 3 R 4 A 5 B 6 C 7 START 8 X 9 Y 10 Z 11 MODE, 15 = 6-button
md_vblank:
        movem.l d0-d4/a0,-(sp)
        tst.w   0xC00004                | ack VDP interrupt
        lea     0xA10003,a0
        move.b  #0x40,(a0)
        nop
        nop
        move.b  (a0),d0                 | ?1CBRLDU
        move.b  #0x00,(a0)
        nop
        nop
        move.b  (a0),d1                 | ?0SA00DU
        moveq   #0,d4
        move.b  #0x40,(a0)
        nop
        nop
        move.b  #0x00,(a0)
        nop
        nop
        move.b  #0x40,(a0)
        nop
        nop
        move.b  #0x00,(a0)
        nop
        nop
        move.b  (a0),d3                 | ?0SA0000 on a 6-button pad
        move.b  #0x40,(a0)
        nop
        nop
        andi.b  #0x0F,d3
        bne.s   9f
        move.b  (a0),d4                 | ?1CBMXYZ
        not.b   d4
        andi.w  #0x0F,d4
        bset    #4,d4                   | (6-button)
9:      move.b  #0x00,(a0)
        nop
        nop
        move.b  #0x40,(a0)
        not.b   d0
        not.b   d1
        moveq   #0,d3
        move.b  d0,d3
        andi.w  #0x0F,d3
        btst    #4,d1
        beq.s   11f
        bset    #4,d3                   | A
11:     btst    #4,d0
        beq.s   12f
        bset    #5,d3                   | B
12:     btst    #5,d0
        beq.s   13f
        bset    #6,d3                   | C
13:     btst    #5,d1
        beq.s   14f
        bset    #7,d3                   | START
14:     btst    #0,d4
        beq.s   16f
        bset    #10,d3                  | Z
16:     btst    #1,d4
        beq.s   17f
        bset    #9,d3                    | Y
17:     btst    #2,d4
        beq.s   18f
        bset    #8,d3                    | X
18:     btst    #3,d4
        beq.s   19f
        bset    #11,d3                  | MODE
19:     btst    #4,d4
        beq.s   20f
        bset    #15,d3
20:     move.w  d3,0xA15120             | COMM0 = pad bits
        bsr     pad2_read               | pad2 -> COMM8
        movem.l (sp)+,d0-d4/a0
md_rte: rte

| pad2_read: same decode as md_vblank pad1, port 0xA10005 -> COMM8.
| Clobbers d0-d4/a0 (saved by md_vblank).
pad2_read:
        lea     0xA10005,a0
        move.b  #0x40,(a0)
        nop
        nop
        move.b  (a0),d0
        move.b  #0x00,(a0)
        nop
        nop
        move.b  (a0),d1
        moveq   #0,d4
        move.b  #0x40,(a0)
        nop
        nop
        move.b  #0x00,(a0)
        nop
        nop
        move.b  #0x40,(a0)
        nop
        nop
        move.b  #0x00,(a0)
        nop
        nop
        move.b  (a0),d3
        move.b  #0x40,(a0)
        nop
        nop
        andi.b  #0x0F,d3
        bne.s   9f
        move.b  (a0),d4
        not.b   d4
        andi.w  #0x0F,d4
        bset    #4,d4
9:      move.b  #0x00,(a0)
        nop
        nop
        move.b  #0x40,(a0)
        not.b   d0
        not.b   d1
        moveq   #0,d3
        move.b  d0,d3
        andi.w  #0x0F,d3
        btst    #4,d1
        beq.s   11f
        bset    #4,d3
11:     btst    #4,d0
        beq.s   12f
        bset    #5,d3
12:     btst    #5,d0
        beq.s   13f
        bset    #6,d3
13:     btst    #5,d1
        beq.s   14f
        bset    #7,d3
14:     btst    #0,d4
        beq.s   16f
        bset    #10,d3
16:     btst    #1,d4
        beq.s   17f
        bset    #9,d3
17:     btst    #2,d4
        beq.s   18f
        bset    #8,d3
18:     btst    #3,d4
        beq.s   19f
        bset    #11,d3
19:     btst    #4,d4
        beq.s   20f
        bset    #15,d3
20:     move.w  d3,0xA15128             | COMM8 = pad2 bits
        rts
