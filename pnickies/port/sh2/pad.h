/* Pnickies pad: MD pads (COMM0=pad1, COMM8=pad2, 1=pressed:
 * 0 U 1 D 2 L 3 R 4 A 5 B 6 C 7 START 8 X 9 Y 10 Z 11 MODE)
 * -> CPS1 inputs. Mapping proven by MAME ioport probe (mamecap/input.lua):
 * 0x800001=P1, 0x800000=P2, bits R=01 L=02 D=04 U=08 B1=10 B2=20 B3=40;
 * 0x800018 system: coin1=01 coin2=02 start1=10 start2=20 (IRQ decode
 * 0xCE4: starts->FF801C bits0/1, coins->FF8020 bits0/1);
 * DIP 0x80001A=FF 0x80001C=FC 0x80001E=DF (MAME defaults).
 * START edge = coin then start pulses (WoF/KotR timing); MODE = coin. */
#ifndef PN_PAD_H
#define PN_PAD_H
#define PAD_U 0x001
#define PAD_D 0x002
#define PAD_L 0x004
#define PAD_R 0x008
#define PAD_A 0x010
#define PAD_B 0x020
#define PAD_C 0x040
#define PAD_START 0x080
#define PAD_X 0x100
#define PAD_Y 0x200
#define PAD_MODE 0x800
volatile u32 pad_raw, pad2_raw, pad_in1 = 0xFF, pad_in0 = 0xFF;
volatile u32 pad_coin_pulses, pad_start_pulses, pad_frames;
static u16 pad_prev, pad2_prev;
static u32 seq_t[2] = {0xFFFF, 0xFFFF}, coin_t[2] = {0xFFFF, 0xFFFF};
static u8 pad_byte(u16 p)
{
    u8 v = 0xFF;
    if (p & PAD_R) v &= ~0x01;
    if (p & PAD_L) v &= ~0x02;
    if (p & PAD_D) v &= ~0x04;
    if (p & PAD_U) v &= ~0x08;
    if (p & (PAD_A | PAD_X)) v &= ~0x10;   /* button1 rotate */
    if (p & (PAD_B | PAD_Y)) v &= ~0x20;   /* button2 rotate */
    if (p & PAD_C) v &= ~0x40;             /* button3 */
    return v;
}
static void pad_frame(u8 *io)
{
    u16 p1 = MARS_SYS_COMM0 & 0x0FFF, p2 = MARS_SYS_COMM8 & 0x0FFF;
    u16 e1 = p1 & ~pad_prev, e2 = p2 & ~pad2_prev;
    pad_prev = p1; pad2_prev = p2; pad_raw = p1; pad2_raw = p2; pad_frames++;
    io[1] = pad_byte(p1);
    io[0] = pad_byte(p2);
    u8 sys = 0xFF;
    if (e1 & PAD_START) { seq_t[0] = 0; pad_start_pulses++; }
    if (e2 & PAD_START) { seq_t[1] = 0; pad_start_pulses++; }
    if (e1 & PAD_MODE) { coin_t[0] = 0; pad_coin_pulses++; }
    if (e2 & PAD_MODE) { coin_t[1] = 0; pad_coin_pulses++; }
    for (int i = 0; i < 2; i++) {
        if (seq_t[i] < 6 || coin_t[i] < 6) sys &= ~(1 << i);          /* coin */
        if ((seq_t[i] >= 30 && seq_t[i] < 36) ||
            (seq_t[i] >= 80 && seq_t[i] < 86)) sys &= ~(0x10 << i);   /* start */
        if (seq_t[i] < 0xFFFF) seq_t[i]++;
        if (coin_t[i] < 0xFFFF) coin_t[i]++;
    }
    io[0x18] = sys;
    io[0x1A] = 0xFF; io[0x1C] = 0xFC; io[0x1E] = 0xDF;
    pad_in1 = io[1]; pad_in0 = sys;
}
#endif
