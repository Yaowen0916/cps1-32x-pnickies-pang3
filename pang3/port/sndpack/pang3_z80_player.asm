; Pang!3 32X M3 -- MD Z80 YM2612 stream player (pnickj/KotR M10C variant).
; Pang tick = 2.0025ms = HALF of KotR/pnickj 4.005ms: Timer A count
; halved (NTSC 106.67, PAL 105.69). Fade F8/F9 (TL offset ramp ~2s,
; shadow TL regs rewritten) and tempo FA (x2.69 pending-tick rate)
; implemented; whether the game sends them is unverified (no latch
; tap yet). New BGM resets fade/tempo (arcade SEQ behaviour).
; Private research only. Plays M7 stream format v1 (tick 2.0025ms):
;   0x00 END (loop jump / stop)   0x01-0x1C wait n ticks
;   0x1D pp vv OKI trigger        0x1E mm OKI stop mask
;   0x1F reserved (skip)          0x20-0xCB YM2612 write (code, value)
; Tick source: YM2612 Timer A flag, POLLED. Two M8-D assumptions were
; wrong on MD hardware, both measured in MAME (M10C): (1) Timer B unit
; is 2304/YM-clock (~300us), not 288 (tick ran 8x slow); (2) the
; YM2612 IRQ pin is not wired to the Z80 on Mega Drive -- Z80 INT is
; VBlank only, so a Timer A IRQ handler ticked once per frame
; (293 ticks/300 frames). Timer A unit is 144/YM-clock (NTSC
; 18.77us), count 106.67 for the 2.0025ms stream tick. The timer
; auto-reloads (phase preserved); poll_tick() in the wait/idle loops
; clears the flag, Bresenham-adjusts TA for the next period, and
; increments pending/tick. Worst spread burst is 0.73 tick, so at
; most one expiry is ever pending and none coalesce away.
; Wait-debt catch-up: if a burst
; overruns a tick, pending ticks accumulate and later waits are consumed
; instantly, so tempo never drifts cumulatively.
; OKI events go to a ring in Z80 RAM for the 68k to forward to SH-2/PWM.
;
; RAM map (8KB Z80 RAM, uploaded by 68k):
;   0x0000 entry        0x0038 IRQ handler    0x0100 player code
;   0x0D00 REGTAB page  0x0E00 PORTTAB page   0x1100 song index (cmd 0x00-0x15 x 8B)
;   0x1000 vars         0x1E00 OKI ring (64 x 4B)  0x1F00 mailbox
;   stack top 0x1E00
; Song index entry (8B): start_bank, start_ptr lo/hi, loop_bank,
;   loop_ptr lo/hi, flags (bit0 loop, bit7 invalid), reserved.
; Mailbox (68k writes cmd+seq under busreq; Z80 acks):
;   +0 cmd  +1 seq  +2 ack  +3 region (0 NTSC, 1 PAL; set before reset release)
;   +4 oki_head (Z80)  +5 oki_tail (68k)  +6 status (cmd or 0xFF stopped)
;   +7 ring overflow flag
; Ring entry (4B): phrase (bit7 set = stop, vol byte = stop mask),
;   chan/vol, tick_lo, tick_hi (ticks since song start).

V_PENDING equ 0x1000
V_WAIT    equ 0x1001
V_PLAYING equ 0x1002
V_BANK    equ 0x1003
V_LBANK   equ 0x1004
V_LPTRLO  equ 0x1005
V_LPTRHI  equ 0x1006
V_FLAGS   equ 0x1007
V_TICKLO  equ 0x1008
V_TICKHI  equ 0x1009
V_PHASE   equ 0x100a
V_BASE    equ 0x100b
V_FRAC    equ 0x100c
V_MODE27  equ 0x100d
V_FRLO    equ 0x100e
V_FRHI    equ 0x100f
V_OVF     equ 0x1010
V_CMD     equ 0x1011
V_PAUSED  equ 0x1012
V_FADEOFF equ 0x1013        ; TL offset 0..127 added to shadow TL
V_FADETGT equ 0x1014        ; fade target offset
V_FADECTR equ 0x1015        ; ticks since last fade step (step/8 ticks)
V_TEMPO   equ 0x1016        ; 1 = tempo x2.69 (cmd FA)
V_TEMPOFR equ 0x1017        ; tempo Bresenham fraction
TL_SHADOW equ 0x1040        ; 64B: index (port<<5)|((reg-0x40)&0x1f)
TL_SHADOW1 equ 0x1060

MB_CMD    equ 0x1f00
MB_SEQ    equ 0x1f01
MB_ACK    equ 0x1f02
MB_REGION equ 0x1f03
MB_HEAD   equ 0x1f04
MB_TAIL   equ 0x1f05
MB_STATUS equ 0x1f06
MB_OVF    equ 0x1f07

        org 0x0000
entry:  di
        ld sp,0x1e00
        jp init
        org 0x0038
irq:    push af                ; VBlank INT only (YM IRQ not wired)
        push hl
        ld hl,V_FRLO
        inc (hl)
        jr nz,irq_done
        inc hl
        inc (hl)
irq_done:
        pop hl
        pop af
        ei
        db 0xed,0x4d          ; reti (assembler lacks mnemonic)

; ---- poll_tick: if Timer A flag set, clear it, Bresenham-adjust TA
; for the next period, pending++/tick++. Preserves HL and BC. ----
poll_tick:
        ld a,(0x4000)          ; YM status bit0 = Timer A overflow
        bit 0,a
        ret z
        push bc
        push hl
        ld a,(V_PHASE)
        ld b,a
        ld a,(V_FRAC)
        add a,b
        ld (V_PHASE),a
        ld a,(V_BASE)
        jr nc,pt_count
        inc a
pt_count:
        ld c,a                 ; count -> TA = 1024-count
        ld b,0
        ld hl,1024
        or a
        sbc hl,bc
        ld a,h                 ; reg24 = TA[9:2] = (h<<6)|(l>>2)
        rrca
        rrca
        and 0xc0
        ld b,a
        ld a,l
        rrca
        rrca
        and 0x3f
        or b
        ld b,a
        ld a,l
        and 0x03
        ld c,a                 ; reg25 = TA[1:0]
        ld a,0x24
        ld (0x4000),a
        nop
        ld a,b
        ld (0x4001),a
        ld a,0x25
        ld (0x4000),a
        nop
        ld a,c
        ld (0x4001),a
        ld a,(V_MODE27)
        or 0x15                ; RST A (clear flag) | EN A | LOAD A
        ld c,a
        ld a,0x27
        ld (0x4000),a
        nop
        ld a,c
        ld (0x4001),a
        ld a,(V_PAUSED)
        or a
        jr nz,pt_done
        ld a,(V_TEMPO)          ; FA: pending += 2.69/tick (Bresenham)
        or a
        jr z,pt_one
        ld a,(V_PENDING)
        cp 198
        jr nc,pt_tfr
        add a,2
        ld (V_PENDING),a
pt_tfr: ld a,(V_TEMPOFR)
        add a,69
        cp 100
        jr c,pt_tfr2
        sub 100
        ld (V_TEMPOFR),a
        ld a,(V_PENDING)
        cp 200
        jr nc,pt_fade
        inc a
        ld (V_PENDING),a
        jr pt_fade
pt_tfr2:
        ld (V_TEMPOFR),a
        jr pt_fade
pt_one: ld a,(V_PENDING)
        cp 200
        jr nc,pt_fade
        inc a
        ld (V_PENDING),a
pt_fade:
        call fade_step          ; preserves HL/BC (own push/pop)
        ld hl,V_TICKLO
        inc (hl)
        jr nz,pt_done
        inc hl
        inc (hl)
pt_done:
        pop hl
        pop bc
        ret

        org 0x0100
init:   ld a,(MB_REGION)
        ld c,a
        ld hl,0x1000           ; clear vars
        ld b,64
        xor a
init_clr:
        ld (hl),a
        inc hl
        djnz init_clr
        ld hl,0x1f00           ; clear mailbox, restore region
        ld b,16
        xor a
init_mb:
        ld (hl),a
        inc hl
        djnz init_mb
        ld hl,TL_SHADOW         ; TL shadow = mute until stream writes
        ld b,64
        ld a,0x7f
init_tl:
        ld (hl),a
        inc hl
        djnz init_tl
        ld a,c
        ld (MB_REGION),a
        ld a,0xff
        ld (MB_STATUS),a
        ; timer params (Timer A, unit 144/YM clock), tick 2.0025ms:
        ; NTSC count 106.67 base 106 frac 172; PAL 105.69 base 105 frac 177
        ld a,c
        or a
        jr nz,init_pal
        ld a,106
        ld (V_BASE),a
        ld a,172
        ld (V_FRAC),a
        jr init_ym
init_pal:
        ld a,105
        ld (V_BASE),a
        ld a,177
        ld (V_FRAC),a
init_ym:
        call keyoff_all
        ld a,(V_BASE)          ; TA = 1024-base, regs 0x24/0x25
        ld c,a
        ld b,0
        ld hl,1024
        or a
        sbc hl,bc
        ld a,h                 ; reg24 = TA[9:2] = (h<<6)|(l>>2)
        rrca
        rrca
        and 0xc0
        ld b,a
        ld a,l
        rrca
        rrca
        and 0x3f
        or b
        ld b,a
        ld a,l
        and 0x03
        ld c,a
        ld a,0x24
        ld (0x4000),a
        nop
        ld a,b
        ld (0x4001),a
        ld a,0x25
        ld (0x4000),a
        nop
        ld a,c
        ld (0x4001),a
        ld a,0x27
        ld (0x4000),a
        nop
        ld a,0x15              ; RST A | EN A | LOAD A
        ld (0x4001),a
        im 1
        ei
dispatch:
        ld a,(V_PLAYING)
        or a
        jp nz,decode
idle:   call poll_tick
        call check_mail
        jp dispatch

; ---- stream decode; HL = stream pointer in bank window 0x8000-0xFFFF ----
decode: ld a,(hl)
        inc l
        jr nz,dec_ok
        inc h
        jr nz,dec_ok
        call next_bank
dec_ok: cp 0x20
        jp nc,ym_op
        or a
        jp z,end_op
        cp 0x1d
        jp c,wait_op
        jp z,oki_trig
        cp 0x1e
        jp z,oki_stop
        jp decode              ; 0x1F reserved: skip

wait_op:
        ld (V_WAIT),a
wait_lp:
        call poll_tick
        call check_mail
        jp c,dispatch          ; song changed/stopped
        ld a,(V_WAIT)
        or a
        jp z,decode
        di
        ld a,(V_PENDING)
        or a
        jr z,wait_halt
        dec a
        ld (V_PENDING),a
        ei
        ld a,(V_WAIT)
        dec a
        ld (V_WAIT),a
        jr wait_lp
wait_halt:
        ei
        jr wait_lp             ; busy-poll Timer A flag (no YM IRQ)

end_op: ld a,(V_FLAGS)
        bit 0,a
        jp z,stop_song
        ld a,(V_LBANK)
        ld b,a
        ld a,(V_BANK)
        cp b
        jr z,end_ptr
        ld a,b
        ld (V_BANK),a
        call set_bank
end_ptr:
        ld a,(V_LPTRLO)
        ld l,a
        ld a,(V_LPTRHI)
        ld h,a
        jp decode

stop_song:
        call keyoff_all
        xor a
        ld (V_PLAYING),a
        ld (V_PAUSED),a
        ld a,0xff
        ld (V_CMD),a
        ld (MB_STATUS),a
        jp dispatch

; ---- YM write: A = code 0x20-0xCB, next stream byte = value ----
ym_op:  cp 0xc9                ; reg 0x27: preserve timer bits
        jr z,mode27_op
        ld e,a
        ld d,0x0d              ; REGTAB page
        ld a,(de)
        ld b,a                 ; register address
        inc d                  ; PORTTAB page
        ld a,(de)
        ld e,a                 ; port offset 0x00 / 0x02
        ld d,0x40              ; DE = 0x4000 / 0x4002
        ld a,(hl)              ; value
        inc l
        jr nz,ym_val
        inc h
        jr nz,ym_val
        call next_bank         ; preserves A, HL = 0x8000
ym_val: ld c,a
        ld a,b                  ; TL reg 0x40-0x4f? shadow + fade offset
        cp 0x40
        jr c,ym_wr
        cp 0x50
        jr nc,ym_wr
        push hl
        push de
        sub 0x40
        ld l,a
        ld a,e                  ; port offset 0x00/0x02 -> shadow bit5
        or a
        jr z,ym_tl1
        ld a,l
        or 0x20
        ld l,a
ym_tl1: ld h,0x10               ; TL_SHADOW 0x1040: h=0x10, l=0x40+idx
        ld a,l
        add a,0x40
        ld l,a
        ld a,c
        and 0x7f
        ld (hl),a               ; shadow = stream TL
        ld c,a
        ld a,(V_FADEOFF)
        add a,c
        jr nc,ym_tl2
        ld a,127
ym_tl2: cp 128
        jr c,ym_tl3
        ld a,127
ym_tl3: ld c,a
        pop de
        pop hl
ym_wr:  di                     ; IRQ handler writes YM too: keep pair atomic
        ld a,b
        ld (de),a
        nop
        inc e
        ld a,c
        ld (de),a
        ei
        jp decode

mode27_op:
        ld a,(hl)
        inc l
        jr nz,m27_val
        inc h
        jr nz,m27_val
        call next_bank
m27_val:
        and 0xc0               ; CH3 mode bits only
        ld (V_MODE27),a
        or 0x05                ; EN A | LOAD A, no RST (keep tick flag)
        ld c,a
        di
        ld a,0x27
        ld (0x4000),a
        nop
        ld a,c
        ld (0x4001),a
        ei
        jp decode

; ---- OKI events -> ring ----
oki_trig:
        call fetch_b           ; phrase
        ld b,a
        call fetch_b           ; chan/vol
        ld c,a
        call ring_put
        jp decode
oki_stop:
        call fetch_b           ; stop mask
        ld c,a
        ld b,0x80
        call ring_put
        jp decode

fetch_b:
        ld a,(hl)
        inc l
        jr nz,fetch_ok
        inc h
        jr nz,fetch_ok
        call next_bank
fetch_ok:
        ret

ring_put:                      ; B = phrase/type, C = vol/mask; preserves HL
        di
        ld a,(MB_HEAD)
        ld e,a
        sla e
        sla e
        ld d,0x1e              ; ring page 0x1E00
        ld a,b
        ld (de),a
        inc e
        ld a,c
        ld (de),a
        inc e
        ld a,(V_TICKLO)
        ld (de),a
        inc e
        ld a,(V_TICKHI)
        ld (de),a
        ld a,(MB_HEAD)
        inc a
        and 0x3f
        ld (MB_HEAD),a
        ld b,a
        ld a,(MB_TAIL)
        cp b
        jr nz,ring_ok
        ld a,1                 ; ring full: oldest entry overwritten
        ld (MB_OVF),a
        ld a,(V_OVF)
        inc a
        ld (V_OVF),a
ring_ok:
        ei
        ret

; ---- bank window ----
next_bank:                     ; preserves A; HL = 0x8000, bank++
        push af
        ld a,(V_BANK)
        inc a
        ld (V_BANK),a
        call set_bank
        ld hl,0x8000
        pop af
        ret

set_bank:                      ; A = bank; 9 bits LSB-first to 0x6000
        push bc
        ld b,9
        or a                   ; clear carry: bit8 written as 0
sb_lp:  ld (0x6000),a
        rra
        djnz sb_lp
        pop bc
        ret

; ---- mailbox ----
; returns carry set if song started/stopped (caller jumps to dispatch)
check_mail:
        ld a,(MB_SEQ)
        ld b,a
        ld a,(MB_ACK)
        cp b
        jr nz,cm_new
        or a                   ; clear carry
        ret
cm_new: ld a,b
        ld (MB_ACK),a
        ld a,(MB_CMD)
        cp 0x16
        jp c,start_song        ; 0x00-0x15 BGM (holes = invalid entry)
        cp 0xf0
        jp z,cm_stop
        cp 0xf7
        jp z,cm_stop
        cp 0xf8
        jp z,cm_fadein
        cp 0xf9
        jp z,cm_fadeout
        cp 0xfa
        jp z,cm_tempo
        cp 0xf2
        jp z,cm_pause
        cp 0xf3
        jp z,cm_resume
        or a                   ; SFX/fade/etc: ack only (future)
        ret
cm_stop:
        call keyoff_all
        xor a
        ld (V_PLAYING),a
        ld (V_PAUSED),a
        ld a,0xff
        ld (V_CMD),a
        ld (MB_STATUS),a
        scf
        ret
cm_pause:
        ld a,1
        ld (V_PAUSED),a
        or a
        ret
cm_resume:
        xor a
        ld (V_PAUSED),a
        di
        ld (V_PENDING),a
        ei
        or a
        ret

cm_fadein:                     ; F8: TL near-mute, ramp back ~2s
        ld a,100
        ld (V_FADEOFF),a
        xor a
        ld (V_FADETGT),a
        ld (V_FADECTR),a
        push hl                 ; check_mail caller keeps stream ptr in HL
        push bc
        push de
        call fade_rewrite
        pop de
        pop bc
        pop hl
        or a
        ret
cm_fadeout:                    ; F9: TL ramp to mute ~2s, hold
        ld a,127
        ld (V_FADETGT),a
        xor a
        ld (V_FADECTR),a
        or a
        ret
cm_tempo:                      ; FA: tempo x2.69 until next BGM
        ld a,1
        ld (V_TEMPO),a
        xor a
        ld (V_TEMPOFR),a
        ret
; ---- fade_step: every 8 ticks move offset 1 toward target
; (127 steps x 8 x 2.0025ms = 2.03s), rewrite TL regs on change.
; Preserves HL/BC/DE. Called from poll_tick only. ----
fade_step:
        ld a,(V_FADEOFF)
        ld b,a
        ld a,(V_FADETGT)
        cp b
        ret z
        push hl
        push bc
        push de
        ld a,(V_FADECTR)
        inc a
        cp 8
        jr nc,fs_go
        ld (V_FADECTR),a
        jr fs_done
fs_go:  xor a
        ld (V_FADECTR),a
        ld a,(V_FADEOFF)
        ld b,a
        ld a,(V_FADETGT)
        cp b
        jr c,fs_dec
        inc b
        jr fs_set
fs_dec: dec b
fs_set: ld a,b
        ld (V_FADEOFF),a
        call fade_rewrite
fs_done:
        pop de
        pop bc
        pop hl
        ret
fade_rewrite:
        ld hl,TL_SHADOW
        ld de,0x4000
        call fr_port
        ld hl,TL_SHADOW1
        ld de,0x4002
        jp fr_port
fr_port:                       ; DE = YM addr port, HL = shadow (16 regs)
        ld b,0x40               ; reg 0x40-0x4f
fr_lp:  ld a,b
        and 0x03
        cp 0x03
        jr z,fr_skip            ; ch3 does not exist (regs x3/x7/xb/xf)
        ld a,(hl)
        ld c,a
        ld a,(V_FADEOFF)
        add a,c
        jr nc,fr_v1
        ld a,127
fr_v1:  cp 128
        jr c,fr_v2
        ld a,127
fr_v2:  ld c,a
        di
        ld a,b
        ld (de),a
        nop
        inc e
        ld a,c
        ld (de),a
        dec e
        ei
fr_skip:
        inc hl
        inc b
        ld a,b
        cp 0x50
        jr nz,fr_lp
        ret
start_song:                    ; A = cmd 0x00-0x15
        ld (V_CMD),a
        ld l,a
        ld h,0
        add hl,hl
        add hl,hl
        add hl,hl              ; cmd*8
        ld de,0x1100           ; song index base
        add hl,de
        ld a,(hl)              ; start bank
        ld (V_BANK),a
        inc hl
        ld a,(hl)
        ld e,a                 ; start ptr lo
        inc hl
        ld a,(hl)
        ld d,a                 ; start ptr hi
        inc hl
        ld a,(hl)
        ld (V_LBANK),a
        inc hl
        ld a,(hl)
        ld (V_LPTRLO),a
        inc hl
        ld a,(hl)
        ld (V_LPTRHI),a
        inc hl
        ld a,(hl)
        ld (V_FLAGS),a
        ex de,hl               ; HL = stream ptr (keyoff preserves HL)
        bit 7,a                ; invalid entry (e.g. cmd 0x15 silence)
        jp nz,cm_stop
        push hl
        call keyoff_all
        pop hl
        ld a,(V_BANK)
        call set_bank
        di
        xor a
        ld (V_PENDING),a
        ld (V_WAIT),a
        ld (V_TICKLO),a
        ld (V_TICKHI),a
        ld (V_PAUSED),a
        ld (V_MODE27),a
        ld (V_FADEOFF),a        ; new BGM resets fade + tempo (SEQ)
        ld (V_FADETGT),a
        ld (V_FADECTR),a
        ld (V_TEMPO),a
        ld (V_TEMPOFR),a
        ei
        ld a,1
        ld (V_PLAYING),a
        ld a,(V_CMD)
        ld (MB_STATUS),a
        scf
        ret

keyoff_all:                    ; preserves HL
        push hl
        ld hl,keyoff_tab
        ld b,8
ko_lp:  ld a,(hl)
        inc hl
        ld c,a                 ; value
        ld a,(hl)
        inc hl                 ; register
        di
        ld (0x4000),a
        nop
        ld a,c
        ld (0x4001),a
        ei
        djnz ko_lp
        pop hl
        ret
keyoff_tab:
        db 0x00,0x28, 0x01,0x28, 0x02,0x28, 0x04,0x28
        db 0x05,0x28, 0x06,0x28, 0x00,0x2b, 0x00,0x22
