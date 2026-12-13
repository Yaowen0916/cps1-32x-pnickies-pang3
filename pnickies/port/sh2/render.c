/* Pnickies 32X renderer (see render.h). Slave renders packets to the
 * back FB, then in vblank uploads CRAM and flips (KotR M12B lessons:
 * CRAM only in blank, wait FS change + FEN clear before FB reuse).
 * CRAM slots allocated on demand by palette entry, reset when the
 * palette hash changes; gameplay uses <=167 colours (MAME snapshots),
 * so 255 slots suffice, overflow falls back to nearest colour. */
#include "render.h"
#include "mars.h"
#include "layout.h"

volatile u32 render_count, flip_count, slot_used, slot_overflow;
volatile u32 snap_count, snap_skip, gfx_bad_code;
volatile u32 dirty_cells, full_renders, full_pal, full_org;
volatile u32 prof_hash, prof_dirty, prof_draw, prof_flip, prof_wait;
volatile u32 dirty_s3, dirty_s2, dirty_s1, dirty_obj;
static u16 frc(void) { return *(volatile u16 *)0xFFFFFE12u; }
extern u16 io_cpsa_pub[16];      /* main.c CPS-A reg shadow */

#define FB_W 320
#define FB_H 224
#define GFXTILES ((const u8 *)(CART + C_GFX))

static void fb_clear(void)
{
    volatile u16 *f = &MARS_FRAMEBUFFER;
    for (int i = 0; i < 256; i++)
        f[i] = (u16)(0x100 + (i < FB_H ? i : FB_H - 1) * (FB_W / 2));
    volatile u32 *p = (volatile u32 *)0x24000200u;
    for (int i = 0; i < FB_W * FB_H / 4; i++) p[i] = 0;
}
static void wait_vblk(void)
{
    for (volatile int i = 0; i < 4000000; i++)
        if (MARS_VDP_FBCTL & MARS_VDP_VBLK) break;
}
static void wait_fen(void)
{
    for (volatile int i = 0; i < 4000000; i++)
        if (!(MARS_VDP_FBCTL & MARS_VDP_FEN)) break;
}
static void flip_bounded(void)
{
    u16 cur = MARS_VDP_FBCTL & MARS_VDP_FS;
    MARS_VDP_FBCTL = (u16)(cur ^ 1);
    for (volatile int i = 0; i < 4000000; i++)
        if ((MARS_VDP_FBCTL & MARS_VDP_FS) != cur) break;
    wait_fen();
}
void render_init_master(void)
{
    volatile u16 *c = &MARS_CRAM;
    wait_vblk();
    for (int i = 0; i < 256; i++) c[i] = 0x8000;
    wait_fen();
    fb_clear(); flip_bounded();
    fb_clear(); flip_bounded();
    wait_vblk();
    for (int i = 0; i < 256; i++) c[i] = 0x8000;
    MARS_VDP_DISPMODE = MARS_VDP_MODE_256 | MARS_VDP_PRIO_32X;
    HS_SEQ(0) = HS_SEQ(1) = 0;
    HS_DONE = 0;
    HS_COPYING = 0;
    HS_PAL_ACK = 0;
}

/* ---- master snapshot ---- */
static void snap_layer(u16 *dst, u32 base, int ts, int cols, int rows,
                       s16 regx, s16 regy, s16 *ox, s16 *oy)
{
    /* screen x = c*ts - (regx+64), y = r*ts - (regy+16) */
    int scrollx = (s16)regx + 64, scrolly = (s16)regy + 16;
    int c0 = scrollx / ts; if (scrollx < 0 && scrollx % ts) c0--;
    int r0 = scrolly / ts; if (scrolly < 0 && scrolly % ts) r0--;
    *ox = (s16)(c0 * ts - scrollx);
    *oy = (s16)(r0 * ts - scrolly);
    const u32 *map = (const u32 *)(SD_GFX + base);
    u32 *d32 = (u32 *)dst;
    for (int r = 0; r < rows; r++)
        for (int c = 0; c < cols; c++) {
            int cc = c0 + c, rr = r0 + r, idx;
            if (ts == 8)       idx = (rr & 0x1F) + ((cc & 63) << 5) + ((rr & 0x20) << 6);
            else if (ts == 16) idx = (rr & 15) + ((cc & 63) << 4) + ((rr & 0x30) << 6);
            else               idx = (rr & 7) + ((cc & 63) << 3) + ((rr & 0x38) << 6);
            d32[r * cols + c] = map[idx];
        }
}
void render_snapshot(u32 seq)
{
    if (HS_COPYING) { snap_skip++; return; }
    Packet *p = PKT(0);
    u32 objbase = ((u32)(io_cpsa_pub[0] & 0xFF) << 8);       /* 0x0000/0x4000 */
    u32 s1base = ((u32)(io_cpsa_pub[1] & 0xFF) << 8);        /* 0x8000/0x18000 */
    const u32 *obj = (const u32 *)(SD_GFX + objbase);
    u32 *od = (u32 *)p->obj;
    for (int k = 0; k < 256 * 2; k++) od[k] = obj[k];
    snap_layer(p->s1, s1base, 8, 49, 29, io_cpsa_pub[6], io_cpsa_pub[7], &p->s1x, &p->s1y);
    snap_layer(p->s2, 0xC000, 16, 25, 15, io_cpsa_pub[8], io_cpsa_pub[9], &p->s2x, &p->s2y);
    snap_layer(p->s3, 0x10000, 32, 13, 8, io_cpsa_pub[10], io_cpsa_pub[11], &p->s3x, &p->s3y);
    const u32 *pal = (const u32 *)(SD_GFX + 0x14000);
    u32 *pd = (u32 *)p->pal;
    if (HS_PAL_ACK >= p->seq)   /* slave applied accumulated changes */
        for (int k = 0; k < 256; k++) p->pal_chg[k] = 0;
    u32 h = 2166136261u;
    for (int k = 0; k < 1024; k++) {
        u32 w = pal[k];
        if (w != pd[k]) {
            if ((w >> 16) != (pd[k] >> 16))
                p->pal_chg[(k * 2) >> 3] |= (u8)(1u << ((k * 2) & 7));
            if ((w & 0xFFFF) != (pd[k] & 0xFFFF))
                p->pal_chg[(k * 2 + 1) >> 3] |= (u8)(1u << ((k * 2 + 1) & 7));
        }
        pd[k] = w; h ^= w; h *= 16777619u;
    }
    p->pal_hash = h;
    p->seq = seq;
    HS_SEQ(0) = seq;                 /* publish last */
    snap_count++;
}

/* ---- slave render ---- */
static u8 slot_of[2048];
static u16 cram[256];
static u16 slot_rgb[256];
static int nslots;
static u32 pal_hash;
static const u16 *cur_pal;
static int clip_x0, clip_x1, clip_y0, clip_y1;  /* dest clip, set by draw_cell */

static u16 pal_rgb555(u16 v)
{
    int br = v >> 12;
    int r = ((v >> 8) & 15) * br / 15, g = ((v >> 4) & 15) * br / 15,
        b = (v & 15) * br / 15;
    return (u16)(0x8000 | ((b * 2 + (b >> 3)) << 10) |
                 ((g * 2 + (g >> 3)) << 5) | (r * 2 + (r >> 3)));
}
static u8 slot_alloc(u32 pal_idx)
{
    u16 rgb = pal_rgb555(cur_pal[pal_idx]);
    for (int i = 1; i < nslots; i++)
        if (slot_rgb[i] == rgb) { slot_of[pal_idx] = (u8)i; return (u8)i; }
    if (nslots < 256) {
        int i = nslots++;
        slot_rgb[i] = rgb; cram[i] = rgb;
        slot_of[pal_idx] = (u8)i;
        slot_used = nslots;
        return (u8)i;
    }
    slot_overflow++;
    int best = 1, bestd = 1 << 30;
    for (int i = 1; i < 256; i++) {
        int dr = (rgb & 31) - (slot_rgb[i] & 31);
        int dg = ((rgb >> 5) & 31) - ((slot_rgb[i] >> 5) & 31);
        int db = ((rgb >> 10) & 31) - ((slot_rgb[i] >> 10) & 31);
        int d = dr * dr + dg * dg + db * db;
        if (d < bestd) { bestd = d; best = i; }
    }
    slot_of[pal_idx] = (u8)best;
    return (u8)best;
}
/* blit one tile, src (x,y,ts) -> dest squeezed 5/6 horizontally.
 * M5 inner loop: no src_of_dx table loads (sx steps by 1 + carry every
 * 5 dest px, src=floor(6dx/5)), no divisions (magic /6), no FB
 * line-table reads (row addr = 0x100 + dy*160 words, as fb_clear
 * sets), lazy per-pen slot allocation inlined (no call per pixel). */
static int div6_trunc(int n)
{
    int m = (n < 0 ? -n : n) * 10923 >> 16;
    return n < 0 ? -m : m;
}
static void blit(u32 code, u16 at, int page, int x, int y, int ts)
{
    u32 maxcode = (ts == 8) ? 0x8000 : (ts == 16) ? 0x4000 : 0x1000;
    if (code >= maxcode) { gfx_bad_code++; return; }
    const u8 *tile = GFXTILES + code * (ts == 8 ? 64 : ts == 16 ? 128 : 512);
    int rowbytes = (ts == 32) ? 16 : 8;
    int dx0 = x >= 0 ? div6_trunc(x * 5 + 5) : div6_trunc(x * 5) - 1;
    int dx1 = div6_trunc((x + ts) * 5 + 5);
    if (dx0 < clip_x0) dx0 = clip_x0;
    if (dx1 > clip_x1) dx1 = clip_x1;
    int y0 = y < clip_y0 ? clip_y0 : y, y1 = y + ts > clip_y1 ? clip_y1 : y + ts;
    if (dx0 >= dx1 || y0 >= y1) return;
    volatile u16 *f = &MARS_FRAMEBUFFER;
    u32 pal_base = (u32)page * 512 + (at & 31) * 16;
    u8 slot16[16];
    for (int pen = 0; pen < 16; pen++) slot16[pen] = 0;
    int flipx = at & 0x20, flipy = at & 0x40;
    /* src x for dx0: floor(6*dx0/5); dx0>=0 here (clip >=0) */
    int sx_start = (dx0 * 6) / 5 - x;
    int frac_start = (dx0 * 6) % 5;
    for (int dy = y0; dy < y1; dy++) {
        int sy = dy - y;
        if (flipy) sy = ts - 1 - sy;
        const u8 *row = tile + sy * rowbytes;
        /* all-0xFF row = fully transparent, skip (obj tiles);
         * pen extraction stays byte reads (word+dynamic-shift
         * extraction measured slower, M5 v3/v4) */
        const u32 *rwp = (const u32 *)row;
        u32 rw0 = rwp[0], rw1 = rwp[1];
        u32 rw2 = 0xFFFFFFFFu, rw3 = 0xFFFFFFFFu;
        if (rowbytes == 16) { rw2 = rwp[2]; rw3 = rwp[3]; }
        if (rw0 == 0xFFFFFFFFu && rw1 == 0xFFFFFFFFu &&
            rw2 == 0xFFFFFFFFu && rw3 == 0xFFFFFFFFu) continue;
        volatile u16 *frow = f + 0x100 + dy * (FB_W / 2);
        int dx = dx0, sx = sx_start, frac = frac_start;
        if (dx & 1) {
            if ((unsigned)sx < (unsigned)ts) {
                int px = flipx ? ts - 1 - sx : sx;
                int b = row[px >> 1];
                int pen = (px & 1) ? (b & 15) : (b >> 4);
                if (pen != 15) {
                    u8 slot = slot16[pen];
                    if (!slot) {
                        slot = slot_of[pal_base + pen];
                        if (!slot) slot = slot_alloc(pal_base + pen);
                        slot16[pen] = slot;
                    }
                    volatile u16 *wp = frow + (dx >> 1);
                    *wp = (u16)((*wp & 0xFF00) | slot);
                }
            }
            dx++; sx++; frac++;
            if (frac >= 5) { sx++; frac -= 5; }
        }
        for (; dx + 1 < dx1; dx += 2) {
            int s0 = 0, s1 = 0;
            if ((unsigned)sx < (unsigned)ts) {
                int px = flipx ? ts - 1 - sx : sx;
                int b = row[px >> 1];
                int pen = (px & 1) ? (b & 15) : (b >> 4);
                if (pen != 15) {
                    s0 = slot16[pen];
                    if (!s0) {
                        s0 = slot_of[pal_base + pen];
                        if (!s0) s0 = slot_alloc(pal_base + pen);
                        slot16[pen] = (u8)s0;
                    }
                }
            }
            sx++; frac++;
            if (frac >= 5) { sx++; frac -= 5; }
            if ((unsigned)sx < (unsigned)ts) {
                int px = flipx ? ts - 1 - sx : sx;
                int b = row[px >> 1];
                int pen = (px & 1) ? (b & 15) : (b >> 4);
                if (pen != 15) {
                    s1 = slot16[pen];
                    if (!s1) {
                        s1 = slot_of[pal_base + pen];
                        if (!s1) s1 = slot_alloc(pal_base + pen);
                        slot16[pen] = (u8)s1;
                    }
                }
            }
            sx++; frac++;
            if (frac >= 5) { sx++; frac -= 5; }
            if (!s0 && !s1) continue;
            volatile u16 *wp = frow + (dx >> 1);
            u16 w = (!s0 || !s1) ? *wp : 0;
            if (s0) w = (u16)((w & 0x00FF) | (s0 << 8));
            if (s1) w = (u16)((w & 0xFF00) | s1);
            *wp = w;
        }
        if (dx < dx1 && (unsigned)sx < (unsigned)ts) {
            int px = flipx ? ts - 1 - sx : sx;
            int b = row[px >> 1];
            int pen = (px & 1) ? (b & 15) : (b >> 4);
            if (pen != 15) {
                u8 slot = slot16[pen];
                if (!slot) {
                    slot = slot_of[pal_base + pen];
                    if (!slot) slot = slot_alloc(pal_base + pen);
                    slot16[pen] = slot;
                }
                volatile u16 *wp = frow + (dx >> 1);
                *wp = (u16)((*wp & 0x00FF) | (slot << 8));
            }
        }
    }
}
/* ---- dirty-cell rendering ----
 * Full-frame blit is ~130k pixels (s3 background dominates) = ~23
 * frames/render in MAME. Background layers are static in gameplay, so
 * each FB buffer keeps its previous packet state; only 16x16 cells
 * touched by changed s2/s3 tiles, s1 text, or old/new obj are redrawn
 * (full layer stack clipped to the cell). Palette change, origin
 * change, or >200 dirty cells -> full render. */
#define CELLS_X 24
#define CELLS_Y 14
typedef struct {
    u8 valid;
    u32 pal_hash;
    s16 s1x, s1y, s2x, s2y, s3x, s3y;
    u16 s2[25 * 15 * 2];
    u16 s3[13 * 8 * 2];
    u16 obj[256 * 4];            /* last seen obj table (diff marking) */
    u16 s1list[192 * 3];         /* idx, code, attr of non-blank s1 */
    u16 s1_n;
} Prev;
static Prev prev_seen;
static u8 dirty[CELLS_X * CELLS_Y];
static u8 prio[CELLS_X * CELLS_Y];
/* M5 budgeted rendering: changes accumulate in pending[buf]; each
 * flip draws priority cells (playfield/score motion) plus a budget
 * of remaining cells, so the falling piece updates every flip even
 * though the animated side characters cannot all redraw at 60fps.
 * Catch-up cells (drawn in the other buffer, pending here) go
 * first among side cells to avoid inter-buffer flicker. */
static u8 pending[2][CELLS_X * CELLS_Y];
static u8 prio_pending[2][CELLS_X * CELLS_Y];
static int full_pending = 2;
static int side_cursor;
#define CELL_BUDGET 64
static volatile u32 *mark_src;

static void mark_rect(int x, int y, int w, int h, int is_prio)
{
    int cx0 = x >> 4, cy0 = y >> 4;
    int cx1 = (x + w - 1) >> 4, cy1 = (y + h - 1) >> 4;
    if (cx0 < 0) cx0 = 0; if (cy0 < 0) cy0 = 0;
    if (cx1 >= CELLS_X) cx1 = CELLS_X - 1;
    if (cy1 >= CELLS_Y) cy1 = CELLS_Y - 1;
    for (int cy = cy0; cy <= cy1; cy++)
        for (int cx = cx0; cx <= cx1; cx++) {
            int i = cy * CELLS_X + cx;
            if (!dirty[i]) { dirty[i] = 1; if (mark_src) (*mark_src)++; }
            if (is_prio) prio[i] = 1;
        }
}
static void mark_obj_one(const u16 *o)
{
    u16 x = o[0], y = o[1], code = o[2], at = o[3];
    if (!x && !y && !code && !at) return;
    int nx = (at & 0xFF00) ? ((at >> 8) & 15) + 1 : 1;
    int ny = (at & 0xFF00) ? ((at >> 12) & 15) + 1 : 1;
    int ox = (x & 0x1FF) - 64, oy = (y & 0x1FF) - 16;
    /* priority if the obj overlaps playfields/score (src x 64..320);
     * side characters are budget/catch-up work */
    int is_prio = (ox + nx * 16 > 64 && ox < 320);
    mark_rect(ox, oy, nx * 16, ny * 16, is_prio);
}
static void mark_obj_diff(Packet *p, Prev *pv)
{
    const u32 *cur = (const u32 *)p->obj;
    const u32 *old = (const u32 *)pv->obj;
    for (int i = 0; i < 256; i++) {
        if (cur[i * 2] == old[i * 2] && cur[i * 2 + 1] == old[i * 2 + 1])
            continue;
        mark_obj_one(&pv->obj[i * 4]);
        mark_obj_one(&p->obj[i * 4]);
    }
}
static u8 act_idx[256];
static int act_n;
static void build_active(Packet *p)
{
    act_n = 0;
    for (int i = 0; i < 256; i++) {
        const u16 *o = &p->obj[i * 4];
        if (o[0] || o[1] || o[2] || o[3]) act_idx[act_n++] = (u8)i;
    }
}
static void draw_layers(Packet *p)
{
    for (int r = 0; r < 8; r++)
        for (int c = 0; c < 13; c++) {
            u16 code = p->s3[(r * 13 + c) * 2], at = p->s3[(r * 13 + c) * 2 + 1];
            if (code != 0xC00) blit(code, at, 3, p->s3x + c * 32, p->s3y + r * 32, 32);
        }
    for (int r = 0; r < 15; r++)
        for (int c = 0; c < 25; c++) {
            u16 code = p->s2[(r * 25 + c) * 2], at = p->s2[(r * 25 + c) * 2 + 1];
            if (code != 0x1800 && at != 0xFFFF)
                blit(code & 0x7FFF, at, 2, p->s2x + c * 16, p->s2y + r * 16, 16);
        }
    for (int ai = act_n - 1; ai >= 0; ai--) {
        int i = act_idx[ai];
        u16 x = p->obj[i * 4], y = p->obj[i * 4 + 1];
        u16 code = p->obj[i * 4 + 2], at = p->obj[i * 4 + 3];
        int nx = (at & 0xFF00) ? ((at >> 8) & 15) + 1 : 1;
        int ny = (at & 0xFF00) ? ((at >> 12) & 15) + 1 : 1;
        for (int j = 0; j < ny; j++)
            for (int k = 0; k < nx; k++) {
                u32 tc = code;
                if (at & 0xFF00) {
                    int cx = (at & 0x20) ? ((code + (nx - 1 - k)) & 15) : ((code + k) & 15);
                    int cy = (at & 0x40) ? 0x10 * (ny - 1 - j) : 0x10 * j;
                    tc = (code & ~0xFu) + cx + cy;
                }
                blit(tc & 0x7FFF, at, 0, ((x + k * 16) & 0x1FF) - 64,
                     ((y + j * 16) & 0x1FF) - 16, 16);
            }
    }
    for (int r = 0; r < 29; r++)
        for (int c = 0; c < 49; c++) {
            u16 code = p->s1[(r * 49 + c) * 2], at = p->s1[(r * 49 + c) * 2 + 1];
            if (code != 0x20) blit(code, at, 1, p->s1x + c * 8, p->s1y + r * 8, 8);
        }
}
static int floordiv(int a, int shift) { return a >> shift; }
static void draw_region(Packet *p, int sx0, int sy0, int sx1, int sy1)
{
    clip_x0 = (sx0 * 5 + 5) / 6;
    clip_x1 = ((sx1) * 5 + 5) / 6;
    clip_y0 = sy0; clip_y1 = sy1;
    if (clip_x1 > FB_W) clip_x1 = FB_W;
    if (clip_y1 > FB_H) clip_y1 = FB_H;
    volatile u16 *f = &MARS_FRAMEBUFFER;
    /* byte-safe clear: clip_x0 is odd for cx=2,5,8,... (squeeze 5/6);
     * a plain word clear there also zeroed dx=clip_x0-1, which the
     * clipped blit never redraws -> black vertical lines every 40px
     * (PicoDrive, 2026-12-13). Preserve neighbour bytes. */
    for (int y = clip_y0; y < clip_y1; y++) {
        volatile u16 *row = f + 0x100 + y * (FB_W / 2);
        int dx = clip_x0;
        if (dx & 1) { row[dx >> 1] &= 0xFF00; dx++; }
        for (; dx + 1 < clip_x1; dx += 2) row[dx >> 1] = 0;
        if (dx < clip_x1) row[dx >> 1] &= 0x00FF;
    }
    /* s3 tiles intersecting cell */
    {
        int c0 = floordiv(sx0 - p->s3x, 5), c1 = floordiv(sx1 - 1 - p->s3x, 5);
        int r0 = floordiv(sy0 - p->s3y, 5), r1 = floordiv(sy1 - 1 - p->s3y, 5);
        if (c0 < 0) c0 = 0; if (r0 < 0) r0 = 0;
        if (c1 > 12) c1 = 12; if (r1 > 7) r1 = 7;
        for (int r = r0; r <= r1; r++)
            for (int c = c0; c <= c1; c++) {
                u16 code = p->s3[(r * 13 + c) * 2], at = p->s3[(r * 13 + c) * 2 + 1];
                if (code != 0xC00) blit(code, at, 3, p->s3x + c * 32, p->s3y + r * 32, 32);
            }
    }
    {
        int c0 = floordiv(sx0 - p->s2x, 4), c1 = floordiv(sx1 - 1 - p->s2x, 4);
        int r0 = floordiv(sy0 - p->s2y, 4), r1 = floordiv(sy1 - 1 - p->s2y, 4);
        if (c0 < 0) c0 = 0; if (r0 < 0) r0 = 0;
        if (c1 > 24) c1 = 24; if (r1 > 14) r1 = 14;
        for (int r = r0; r <= r1; r++)
            for (int c = c0; c <= c1; c++) {
                u16 code = p->s2[(r * 25 + c) * 2], at = p->s2[(r * 25 + c) * 2 + 1];
                if (code != 0x1800 && at != 0xFFFF)
                    blit(code & 0x7FFF, at, 2, p->s2x + c * 16, p->s2y + r * 16, 16);
            }
    }
    for (int ai = act_n - 1; ai >= 0; ai--) {
        int i = act_idx[ai];
        u16 x = p->obj[i * 4], y = p->obj[i * 4 + 1];
        u16 code = p->obj[i * 4 + 2], at = p->obj[i * 4 + 3];
        int nx = (at & 0xFF00) ? ((at >> 8) & 15) + 1 : 1;
        int ny = (at & 0xFF00) ? ((at >> 12) & 15) + 1 : 1;
        int ox = (x & 0x1FF) - 64, oy = (y & 0x1FF) - 16;
        if (ox + nx * 16 <= sx0 || ox >= sx1 || oy + ny * 16 <= sy0 || oy >= sy1)
            continue;
        for (int j = 0; j < ny; j++)
            for (int k = 0; k < nx; k++) {
                u32 tc = code;
                if (at & 0xFF00) {
                    int ccx = (at & 0x20) ? ((code + (nx - 1 - k)) & 15) : ((code + k) & 15);
                    int ccy = (at & 0x40) ? 0x10 * (ny - 1 - j) : 0x10 * j;
                    tc = (code & ~0xFu) + ccx + ccy;
                }
                blit(tc & 0x7FFF, at, 0, ox + k * 16, oy + j * 16, 16);
            }
    }
    {
        int c0 = floordiv(sx0 - p->s1x, 3), c1 = floordiv(sx1 - 1 - p->s1x, 3);
        int r0 = floordiv(sy0 - p->s1y, 3), r1 = floordiv(sy1 - 1 - p->s1y, 3);
        if (c0 < 0) c0 = 0; if (r0 < 0) r0 = 0;
        if (c1 > 48) c1 = 48; if (r1 > 28) r1 = 28;
        for (int r = r0; r <= r1; r++)
            for (int c = c0; c <= c1; c++) {
                u16 code = p->s1[(r * 49 + c) * 2], at = p->s1[(r * 49 + c) * 2 + 1];
                if (code != 0x20) blit(code, at, 1, p->s1x + c * 8, p->s1y + r * 8, 8);
            }
    }
    clip_x0 = 0; clip_x1 = FB_W; clip_y0 = 0; clip_y1 = FB_H;
}
static void save_seen(Packet *p, Prev *pv, u32 h)
{
    pv->valid = 1; pv->pal_hash = h;
    pv->s1x = p->s1x; pv->s1y = p->s1y; pv->s2x = p->s2x; pv->s2y = p->s2y;
    pv->s3x = p->s3x; pv->s3y = p->s3y;
    {
        const u32 *src = (const u32 *)p->s2; u32 *dst = (u32 *)pv->s2;
        for (int i = 0; i < 25 * 15; i++) dst[i] = src[i];
        src = (const u32 *)p->s3; dst = (u32 *)pv->s3;
        for (int i = 0; i < 13 * 8; i++) dst[i] = src[i];
        src = (const u32 *)p->obj; dst = (u32 *)pv->obj;
        for (int i = 0; i < 256 * 2; i++) dst[i] = src[i];
    }
    pv->s1_n = 0;
    for (int i = 0; i < 49 * 29 && pv->s1_n < 192; i++)
        if (p->s1[i * 2] != 0x20) {
            pv->s1list[pv->s1_n * 3] = (u16)i;
            pv->s1list[pv->s1_n * 3 + 1] = p->s1[i * 2];
            pv->s1list[pv->s1_n * 3 + 2] = p->s1[i * 2 + 1];
            pv->s1_n++;
        }
}
static void render_packet(Packet *p, int buf)
{
    u16 t0 = frc();
    u32 h = p->pal_hash;
    cur_pal = p->pal;
    if (h != pal_hash) {
        /* small palette animation: update CRAM slots in place
         * (existing FB pixels keep slot indices, colour follows)
         * instead of resetting slots + two full renders */
        int chg_n = 0;
        for (int i = 0; i < 256; i++) {
            u8 b = p->pal_chg[i];
            while (b) { chg_n += b & 1; b >>= 1; }
        }
        int inplace = (chg_n > 0 && chg_n <= 64 && prev_seen.valid);
        if (inplace) {
            for (int idx = 0; idx < 2048 && inplace; idx++) {
                if (!(p->pal_chg[idx >> 3] & (1u << (idx & 7)))) continue;
                u8 slot = slot_of[idx];
                if (!slot) continue;   /* future alloc uses new pal */
                u16 rgb = pal_rgb555(cur_pal[idx]);
                if (slot_rgb[slot] == rgb) continue;
                for (int j = 0; j < 2048; j++) {
                    if (j == idx || slot_of[j] != slot) continue;
                    if (pal_rgb555(cur_pal[j]) != rgb) { inplace = 0; break; }
                }
                if (inplace) { slot_rgb[slot] = rgb; cram[slot] = rgb; }
            }
        }
        HS_PAL_ACK = p->seq;
        if (inplace) {
            pal_hash = h;
        } else {
            pal_hash = h;
            for (int i = 0; i < 2048; i++) slot_of[i] = 0;
            nslots = 1; cram[0] = 0x8000; slot_rgb[0] = 0x8000;
            slot_used = 1;
            prev_seen.valid = 0;
            full_pending = 2;
            full_pal++;
        }
    }
    prof_hash += (u16)(frc() - t0); t0 = frc();
    Prev *pv = &prev_seen;
    if (pv->valid && (pv->s1x != p->s1x || pv->s1y != p->s1y ||
                      pv->s2x != p->s2x || pv->s2y != p->s2y ||
                      pv->s3x != p->s3x || pv->s3y != p->s3y)) {
        full_pending = 2;
        full_org++;
    }
    build_active(p);
    if (full_pending > 0) {
        full_renders++;
        clip_x0 = 0; clip_x1 = FB_W; clip_y0 = 0; clip_y1 = FB_H;
        fb_clear();
        draw_layers(p);
        for (int i = 0; i < CELLS_X * CELLS_Y; i++)
            pending[buf][i] = prio_pending[buf][i] = 0;
        full_pending--;
        save_seen(p, pv, h);
        prof_dirty += (u16)(frc() - t0);
        render_count++;
        return;
    }
    /* diff newest packet vs last seen -> pending both buffers */
    for (int i = 0; i < CELLS_X * CELLS_Y; i++) dirty[i] = prio[i] = 0;
    mark_src = &dirty_s3;
    for (int r = 0; r < 8; r++)
        for (int c = 0; c < 13; c++) {
            int i = (r * 13 + c) * 2;
            if (p->s3[i] != pv->s3[i] || p->s3[i + 1] != pv->s3[i + 1])
                mark_rect(p->s3x + c * 32, p->s3y + r * 32, 32, 32, 1);
        }
    mark_src = &dirty_s2;
    for (int r = 0; r < 15; r++)
        for (int c = 0; c < 25; c++) {
            int i = (r * 25 + c) * 2;
            if (p->s2[i] != pv->s2[i] || p->s2[i + 1] != pv->s2[i + 1])
                mark_rect(p->s2x + c * 16, p->s2y + r * 16, 16, 16, 1);
        }
    mark_src = &dirty_s1;
    {
        int j = 0;
        for (int i = 0; i < 49 * 29; i++) {
            int cur = p->s1[i * 2] != 0x20;
            int prv = j < pv->s1_n && pv->s1list[j * 3] == i;
            if (cur && prv && p->s1[i * 2] == pv->s1list[j * 3 + 1] &&
                p->s1[i * 2 + 1] == pv->s1list[j * 3 + 2]) { j++; continue; }
            if (cur || prv)
                mark_rect(p->s1x + (i % 49) * 8, p->s1y + (i / 49) * 8, 8, 8, 0);
            if (prv) j++;
        }
    }
    mark_src = &dirty_obj;
    mark_obj_diff(p, pv);
    mark_src = 0;
    save_seen(p, pv, h);
    int pend_n = 0;
    for (int i = 0; i < CELLS_X * CELLS_Y; i++) {
        if (dirty[i]) pending[0][i] = pending[1][i] = 1;
        if (prio[i]) prio_pending[0][i] = prio_pending[1][i] = 1;
        pend_n += pending[buf][i];
    }
    dirty_cells = pend_n;
    prof_dirty += (u16)(frc() - t0); t0 = frc();
    u32 seq_draw0 = HS_SEQ(0);
    /* select: all priority, then centre, then side catch-up/both */
    static u8 selected[CELLS_X * CELLS_Y];
    for (int i = 0; i < CELLS_X * CELLS_Y; i++) selected[i] = 0;
    int used = 0;
    for (int i = 0; i < CELLS_X * CELLS_Y; i++)
        if (prio_pending[buf][i]) { selected[i] = 1; used++; }
    for (int cy = 0; cy < CELLS_Y && used < CELL_BUDGET; cy++)
        for (int cx = 4; cx < 20 && used < CELL_BUDGET; cx++) {
            int i = cy * CELLS_X + cx;
            if (pending[buf][i] && !selected[i]) { selected[i] = 1; used++; }
        }
    for (int pass = 0; pass < 2 && used < CELL_BUDGET; pass++)
        for (int k = 0; k < CELLS_X * CELLS_Y && used < CELL_BUDGET; k++) {
            int i = (side_cursor + k) % (CELLS_X * CELLS_Y);
            int cx = i % CELLS_X;
            if (cx >= 4 && cx < 20) continue;
            if (!pending[buf][i] || selected[i]) continue;
            int catchup = !pending[buf ^ 1][i];
            if ((pass == 0) != catchup) continue;
            selected[i] = 1; used++;
        }
    side_cursor = (side_cursor + 37) % (CELLS_X * CELLS_Y);
    /* merge selected cells into greedy rectangles, draw once/rect
     * (seen = bit1 of selected, lo bss is full) */
    for (int cy = 0; cy < CELLS_Y; cy++)
        for (int cx = 0; cx < CELLS_X; cx++) {
            if (!(selected[cy * CELLS_X + cx] & 1) || (selected[cy * CELLS_X + cx] & 2))
                continue;
            int w = 1;
            while (cx + w < CELLS_X && (selected[cy * CELLS_X + cx + w] & 1) &&
                   !(selected[cy * CELLS_X + cx + w] & 2)) w++;
            int hh = 1;
            for (;;) {
                if (cy + hh >= CELLS_Y) break;
                int ok = 1;
                for (int k = 0; k < w; k++)
                    if (!(selected[(cy + hh) * CELLS_X + cx + k] & 1) ||
                        (selected[(cy + hh) * CELLS_X + cx + k] & 2)) { ok = 0; break; }
                if (!ok) break;
                hh++;
            }
            for (int yy = 0; yy < hh; yy++)
                for (int xx = 0; xx < w; xx++)
                    selected[(cy + yy) * CELLS_X + cx + xx] |= 2;
            draw_region(p, cx * 16, cy * 16, (cx + w) * 16, (cy + hh) * 16);
        }
    for (int i = 0; i < CELLS_X * CELLS_Y; i++)
        if (selected[i] & 1) pending[buf][i] = prio_pending[buf][i] = 0;
    prof_draw += (u16)(frc() - t0);
    prof_hash += HS_SEQ(0) - seq_draw0;   /* draw time in logic frames */
    render_count++;
}
void render_slave_main(void)
{
    *(volatile u8 *)0xFFFFFE16u = 2;   /* FRT TCR: phi/128 prof tick */
    u32 done = 0;
    int buf = 0;
    clip_x0 = 0; clip_x1 = FB_W; clip_y0 = 0; clip_y1 = FB_H;
    for (;;) {
        u32 seq;
        u16 tw = frc();
        /* wait for a packet newer than done, copy it to cached SDRAM.
         * Master overwrites the packet each vint unless HS_COPYING;
         * if a snapshot was in flight when we started copying, the
         * seq changes under us and we retry with the newest. */
        for (;;) {
            seq = HS_SEQ(0);
            if (!seq || seq == done) continue;
            HS_COPYING = 1;
            if (HS_SEQ(0) != seq) { HS_COPYING = 0; continue; }
            {
                const u32 *src = (const u32 *)PKT(0);
                u32 *dst = (u32 *)PKT_COPY;
                for (int i = 0; i < (int)(PKT_COPY_BYTES / 4); i++)
                    dst[i] = src[i];
            }
            u32 seq2 = HS_SEQ(0);
            HS_COPYING = 0;
    HS_PAL_ACK = 0;
            if (seq2 == seq) break;
        }
        prof_wait += (u16)(frc() - tw);
        render_packet(PKT_COPY, buf);
        { u16 t0 = frc();
          wait_vblk();
        volatile u16 *c = &MARS_CRAM;
        for (int k = 0; k < 256; k++) c[k] = cram[k];
        flip_bounded();
          prof_flip += (u16)(frc() - t0); }
        flip_count++;
        buf ^= 1;
        done = seq;
        HS_DONE = seq;
    }
}
