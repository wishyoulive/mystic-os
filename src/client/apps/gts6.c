/* ============================================================
 *  GRAND THEFT SIMPLE 6 - a small top-down crime game for Mystic OS.
 *
 *  No libc, no SDK: raw syscalls (x86-64) and the window-server
 *  text protocol from src/ipc.h.  Built with -nostdlib -static
 *  and measured in bytes (target <= 20 KB).
 *
 *  Host build (for fast iteration, no QEMU):
 *      zig cc -DLR_HOST -O1 -o host.exe src/client/apps/lastrun.c
 *      ./host.exe <frames> <ppm-prefix>
 * ============================================================ */
typedef unsigned int u32;
typedef unsigned short u16;
typedef unsigned char u8;
typedef long i64;

/* ------------------------------------------------------------
 *  platform
 * ------------------------------------------------------------ */
#ifdef LR_HOST
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
static unsigned char *FB; static int FSTRIDE = 640, FW = 640, FH = 480;
static double host_ms;
static unsigned long slen(const char *s) { const char *p = s; while (*p) p++; return (unsigned long)(p - s); }
static void s_exit(int c) { exit(c); }
#define SQRTF(x) sqrtf(x)
#define COSF(x) cosf(x)
#define SINF(x) sinf(x)
#define FABS(x) ((x) < 0 ? -(x) : (x))
#else
static inline long sc(long n, long a, long b, long c, long d, long e, long f)
{
    long r;
    register long r10 __asm__("r10") = d;
    register long r8 __asm__("r8") = e;
    register long r9 __asm__("r9") = f;
    __asm__ volatile("syscall" : "=a"(r)
        : "a"(n), "D"(a), "S"(b), "d"(c), "r"(r10), "r"(r8), "r"(r9)
        : "rcx", "r11", "memory");
    return r;
}
static long swrite(int fd, const void *b, long n) { return sc(1, fd, (long)b, n, 0, 0, 0); }
static long sread(int fd, void *b, long n) { return sc(0, fd, (long)b, n, 0, 0, 0); }
static int sopen(const char *p, int fl) { return (int)sc(2, (long)p, fl, 0, 0, 0, 0); }
static void sclose(int fd) { sc(3, fd, 0, 0, 0, 0, 0); }
static void *smmap(long len, int fd) { return (void *)sc(9, 0, len, 3, 1, fd, 0); }
static int ssocket(void) { return (int)sc(41, 1, 1, 0, 0, 0, 0); }
static int sconnect(int fd, const void *a, int len) { return (int)sc(42, fd, (long)a, len, 0, 0, 0); }
static int sfcntl(int fd, int cmd, long arg) { return (int)sc(72, fd, cmd, arg, 0, 0, 0); }
static void s_exit(int c) { sc(60, c, 0, 0, 0, 0, 0); for (;;) {} }
void *memset(void *d, int c, unsigned long n) {
    unsigned char *p = d; while (n--) *p++ = (unsigned char)c; return d;
}
void *memcpy(void *d, const void *s, unsigned long n) {
    unsigned char *p = d; const unsigned char *q = s; while (n--) *p++ = *q++; return d;
}
static unsigned long slen(const char *s) { const char *p = s; while (*p) p++; return (unsigned long)(p - s); }
static void memmove_(void *d, const void *s, unsigned long n) {
    unsigned char *a = d; const unsigned char *b = s;
    if (a < b) { while (n--) *a++ = *b++; }
    else { a += n; b += n; while (n--) *--a = *--b; }
}
static long now_ms(void) {
    struct { i64 s; long ns; } ts;
    sc(228, 1, (long)&ts, 0, 0, 0, 0);
    return ts.s * 1000 + ts.ns / 1000000;
}
static unsigned char *FB; static int FSTRIDE = 640, FW = 640, FH = 480;
static float SQRTF_(float x) { float r; __asm__("sqrtss %1,%0" : "=x"(r) : "x"(x)); return r; }
#define SQRTF(x) SQRTF_(x)
#define FABS(x) ((x) < 0 ? -(x) : (x))
#endif

/* ------------------------------------------------------------
 *  trig table (no libm)
 * ------------------------------------------------------------ */
static float SIN[256], COS[256];
static void trig_init(void) {
    float s = 0.0f, c = 1.0f;
    const float sd = 0.0245412285f, cd = 0.9996988187f;
    for (int i = 0; i < 256; i++) {
        SIN[i] = s; COS[i] = c;
        float ns = s * cd + c * sd;
        c = c * cd - s * sd;
        s = ns;
    }
}
#ifndef LR_HOST
#define SINF(a) (SIN[((int)((a) * 40.7436654f)) & 255])
#define COSF(a) (COS[((int)((a) * 40.7436654f)) & 255])
#endif

/* ------------------------------------------------------------
 *  drawing (into the shared RGBA window buffer)
 * ------------------------------------------------------------ */
static inline void px(int x, int y, u32 c) {
    if ((unsigned)x < (unsigned)FW && (unsigned)y < (unsigned)FH)
        ((u32 *)FB)[y * FSTRIDE + x] = c;
}
static void rect(int x, int y, int w, int h, u32 c) {
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w > FW ? FW : x + w, y1 = y + h > FH ? FH : y + h;
    for (int yy = y0; yy < y1; yy++) {
        u32 *p = (u32 *)FB + yy * FSTRIDE + x0;
        for (int xx = x0; xx < x1; xx++) *p++ = c;
    }
}
static void line(float x0, float y0, float x1, float y1, u32 c) {
    float dx = x1 - x0, dy = y1 - y0;
    float n = FABS(dx) > FABS(dy) ? FABS(dx) : FABS(dy);
    if (n < 1.0f) { px((int)x0, (int)y0, c); return; }
    float sx = dx / n, sy = dy / n;
    for (float i = 0; i <= n; i += 1.0f) { px((int)(x0 + i * sx), (int)(y0 + i * sy), c); }
}
static void disc(float cx, float cy, float r, u32 c) {
    int y0 = (int)(cy - r) - 1, y1 = (int)(cy + r) + 1;
    for (int y = y0; y <= y1; y++) {
        float dy = y + 0.5f - cy;
        float dx2 = r * r - dy * dy;
        if (dx2 < 0) continue;
        float dx = SQRTF(dx2);
        int xa = (int)(cx - dx), xb = (int)(cx + dx);
        for (int x = xa; x <= xb; x++) px(x, y, c);
    }
}
/* scanline polygon fill, additive variant when add != 0 */
static void poly(const float *xs, const float *ys, int n, u32 c, int add) {
    float miny = 1e9f, maxy = -1e9f;
    for (int i = 0; i < n; i++) { if (ys[i] < miny) miny = ys[i]; if (ys[i] > maxy) maxy = ys[i]; }
    int y0 = (int)miny, y1 = (int)maxy + 1;
    if (y0 < 0) y0 = 0; if (y1 >= FH) y1 = FH - 1;
    float cx[24];
    for (int y = y0; y <= y1; y++) {
        float sy = y + 0.5f; int k = 0;
        for (int i = 0; i < n; i++) {
            int j = (i + 1) % n;
            float ya = ys[i], yb = ys[j];
            if ((ya <= sy && yb > sy) || (yb <= sy && ya > sy)) {
                cx[k++] = xs[i] + (sy - ya) * (xs[j] - xs[i]) / (yb - ya);
            }
        }
        for (int a = 1; a < k; a++) {
            float t = cx[a]; int b = a - 1;
            while (b >= 0 && cx[b] > t) { cx[b + 1] = cx[b]; b--; }
            cx[b + 1] = t;
        }
        for (int a = 0; a + 1 < k; a += 2) {
            int xa = (int)(cx[a] + 0.5f), xb = (int)cx[a + 1];
            if (xa < 0) xa = 0; if (xb >= FW) xb = FW - 1;
            if (!add) {
                for (int x = xa; x <= xb; x++) px(x, y, c);
            } else {
                for (int x = xa; x <= xb; x++) {
                    if ((unsigned)x >= (unsigned)FW || (unsigned)y >= (unsigned)FH) continue;
                    u32 d = ((u32 *)FB)[y * FSTRIDE + x];
                    int r = (int)((d >> 16) & 255) + (int)((c >> 16) & 255);
                    int g = (int)((d >> 8) & 255) + (int)((c >> 8) & 255);
                    int b = (int)(d & 255) + (int)(c & 255);
                    if (r > 255) r = 255; if (g > 255) g = 255; if (b > 255) b = 255;
                    ((u32 *)FB)[y * FSTRIDE + x] = 0xFF000000u | ((u32)r << 16) | ((u32)g << 8) | (u32)b;
                }
            }
        }
    }
}

/* 3x5 glyphs (strings in FONTC, 15 bits each in FONTV, top row highest) */
static const char FONTC[] = " !$%'()+,-./0123456789:?ABCDEFGHIJKLMNOPQRSTUVWXYZ";
static const u16 FONTV[] = {0,9346,15518,21157,9216,10530,8778,1488,20,448,2,4772,31599,11415,25255,29391,23497,31118,14831,29330,31727,31694,1040,25218,11245,27566,14627,27502,31143,31140,14699,23533,29847,4714,23469,18727,24557,24573,31599,27556,31609,27565,14478,29842,23407,23402,23549,23213,23186,29351};
static void text(int x, int y, const char *s, u32 c, int sc) {
    for (; *s; s++, x += 4 * sc) {
        char ch = *s; if (ch >= 'a' && ch <= 'z') ch -= 32;
        int i = 0; while (FONTC[i] && FONTC[i] != ch) i++;
        if (!FONTC[i]) { i = 0; }
        u16 v = FONTV[i];
        for (int r = 0; r < 5; r++)
            for (int b = 0; b < 3; b++)
                if (v & (1u << (14 - (r * 3 + b)))) rect(x + b * sc, y + r * sc, sc, sc, c);
    }
}

/* ------------------------------------------------------------
 *  world: tile grid, lazily generated chunks
 * ------------------------------------------------------------ */
#define TS 24            /* tile size in pixels */
#define CH 16            /* chunk size in tiles */
#define WS 256           /* world size in tiles */
#define WB (WS / CH)     /* chunks per axis (16) */

enum { T_ROAD = 0, T_WALK, T_GRASS, T_FLOOR, T_WATER, T_GLASS, T_WOOD, T_BRICK,
       T_CONC, T_DOOR, T_RUBBLE, T_FURN, T_TREE, T_ROOF, T_COUNT };
enum { M_GLASS = 1, M_WOOD = 4, M_BRICK = 9, M_CONC = 16, M_FURN = 3 };

static u8 tiles[WS * WS];
static u8 dmg[WS * WS];
static u8 gen[WB * WB];

static u32 hash2(int a, int b) {
    u32 h = (u32)a * 0x9E3779B1u ^ (u32)b * 0x85EBCA6Bu;
    h ^= h >> 15; h *= 0x2545F491u; h ^= h >> 13; h *= 0x9E3779B1u; h ^= h >> 16;
    return h;
}

static int solid(int t) {
    return t == T_WATER || t == T_TREE || t == T_FURN ||
           t == T_GLASS || t == T_WOOD || t == T_BRICK || t == T_CONC;
}
static u8 tile_raw(int gx, int gy) {
    if (gx < 0 || gy < 0 || gx >= WS || gy >= WS) return T_WATER;
    return tiles[gy * WS + gx];
}
static int tile_solid(int gx, int gy) { return solid(tile_raw(gx, gy)); }

/* building block = 10x10 tiles; roads 2 tiles wide on every 10th column/row
 * aligned so the island centre (tile 128,128) is an intersection */
static int is_road(int gx, int gy) {
    return (((gx + 2) % 10) < 2) || (((gy + 2) % 10) < 2);
}

static void gen_chunk(int cx, int cy) {
    for (int j = 0; j < CH; j++) {
        for (int i = 0; i < CH; i++) {
            int gx = cx * CH + i, gy = cy * CH + j;
            int dx = gx - 128, dy = gy - 128;
            int d2 = dx * dx + dy * dy;
            u8 t;
            if (d2 > 55 * 55) t = T_WATER;
            else if (d2 > 50 * 50) t = T_GRASS;
            else if (is_road(gx, gy)) t = T_ROAD;
            else {
                int lx = (gx + 2) % 10, ly = (gy + 2) % 10;   /* 2..9 within block */
                if (lx == 2 || lx == 9 || ly == 2 || ly == 9) t = T_WALK;
                else if (lx >= 3 && lx <= 8 && ly >= 3 && ly <= 8) {
                    /* building footprint 6x6 with walls on the ring */
                    int bx = (gx + 2) / 10, by = (gy + 2) / 10;
                    u32 bh = hash2(bx * 17 + 3, by * 31 + 7);
                    int blx = lx - 3, bly = ly - 3;     /* 0..5 inside block */
                    if (blx == 0 || blx == 5 || bly == 0 || bly == 5) {
                        /* wall ring; one door tile on a hashed side */
                        int side = bh & 3;
                        int doorpos = 1 + ((bh >> 4) % 4);
                        int isdoor = (side == 0 && bly == 0 && blx == doorpos) ||
                                     (side == 1 && bly == 5 && blx == doorpos) ||
                                     (side == 2 && blx == 0 && bly == doorpos) ||
                                     (side == 3 && blx == 5 && bly == doorpos);
                        if (isdoor) t = T_DOOR;
                        else {
                            u32 m = (bh >> 8) % 10;
                            t = m < 3 ? T_GLASS : m < 5 ? T_WOOD : m < 8 ? T_BRICK : T_CONC;
                        }
                    } else {
                        /* interior 4x4: floor + furniture */
                        t = T_FLOOR;
                        u32 fh = hash2(gx * 7 + 1, gy * 13 + 5) % 16;
                        if (fh < 2) t = T_FURN;
                    }
                } else t = T_GRASS;
            }
            tiles[gy * WS + gx] = t;
            dmg[gy * WS + gx] = 0;
        }
    }
    gen[cy * WB + cx] = 1;
}

static void ensure_tile(int gx, int gy) {
    if (gx < 0 || gy < 0 || gx >= WS || gy >= WS) return;
    int cx = gx / CH, cy = gy / CH;
    if (!gen[cy * WB + cx]) gen_chunk(cx, cy);
}
static u8 tile_at(int gx, int gy) {
    if (gx < 0 || gy < 0 || gx >= WS || gy >= WS) return T_WATER;
    ensure_tile(gx, gy);
    return tiles[gy * WS + gx];
}

/* ------------------------------------------------------------
 *  input + events
 * ------------------------------------------------------------ */
static u8 key_down[128];
static u8 key_hit[128];
static int mouse_x, mouse_y, mouse_btn;

/* ------------------------------------------------------------
 *  the car: arcade physics + soft-body shell
 * ------------------------------------------------------------ */
#define NCARS 16
#define NP 12
typedef struct {
    float x, y, ang, vx, vy, steer;
    float px[NP], py[NP], ox[NP], oy[NP];
    float rx[NP], ry[NP];
    float w, l, hp;
    u8 kind, col, flags, state;
    float t1;      /* cop fire cooldown */
} Car;

static Car cars[NCARS];
static float camx, camy;
static int player_ci = -1;   /* car index or -1 (on foot) */

static const float CARPROF[5][6] = {
    { 0.55f, 0.92f, 1.00f, 1.00f, 0.94f, 0.62f },   /* coupe */
    { 0.72f, 0.95f, 1.00f, 1.00f, 0.95f, 0.78f },   /* sedan */
    { 0.92f, 1.00f, 1.00f, 1.00f, 1.00f, 0.88f },   /* van */
    { 0.72f, 0.95f, 1.00f, 1.00f, 0.95f, 0.78f },   /* police */
    { 0.95f, 1.00f, 1.00f, 1.00f, 1.00f, 0.90f },   /* swat */
};
static const float CARDIM[5][2] = { {30,14}, {30,14}, {34,16}, {30,14}, {36,17} };
static const u32 CARCOL[8] = { 0xFF2A7FA8, 0xFF3A9F6A, 0xFFC8A03C, 0xFF9A3A9A,
                               0xFFD04A3A, 0xFF4A6AA8, 0xFF7A8A2A, 0xFFB8B8C8 };
static const u32 POLICE_COL = 0xFFE8E8F0;

static void car_place(Car *c, float x, float y, float ang) {
    c->x = x; c->y = y; c->ang = ang; c->vx = c->vy = 0; c->steer = 0;
    float l = c->l, w = c->w;
    for (int i = 0; i < NP; i++) {
        int st = i < 6 ? i : 11 - i;
        float lx = -l * 0.5f + l * (float)st / 5.0f;
        float ly = (i < 6 ? -1.0f : 1.0f) * w * 0.5f * CARPROF[c->kind][st];
        c->rx[i] = lx; c->ry[i] = ly;
        float ca = COSF(ang), sa = SINF(ang);
        c->px[i] = x + lx * ca - ly * sa;
        c->py[i] = y + lx * sa + ly * ca;
        c->ox[i] = c->px[i]; c->oy[i] = c->py[i];
    }
}

static void car_spawn(int i, u8 kind, float x, float y, float ang, u8 flags) {
    Car *c = &cars[i];
    memset(c, 0, sizeof *c);
    c->kind = kind; c->flags = flags; c->state = 1;
    c->l = CARDIM[kind][0]; c->w = CARDIM[kind][1];
    c->hp = 10;
    c->col = (u8)(hash2((int)x, (int)y) % 8);
    car_place(c, x, y, ang);
}

static void car_soft_step(Car *c, float k) {
    float ca = COSF(c->ang), sa = SINF(c->ang);
    for (int i = 0; i < NP; i++) {
        float tx = c->x + c->rx[i] * ca - c->ry[i] * sa;
        float ty = c->y + c->rx[i] * sa + c->ry[i] * ca;
        float vx = (c->px[i] - c->ox[i]) * 0.80f;
        float vy = (c->py[i] - c->oy[i]) * 0.80f;
        c->ox[i] = c->px[i]; c->oy[i] = c->py[i];
        c->px[i] += vx + (tx - c->px[i]) * k;
        c->py[i] += vy + (ty - c->py[i]) * k;
    }
}

/* dent the shell at world point (wx,wy) with strength s: pull rest points near
 * the impact inward so the body stays deformed */
static void car_dent(Car *c, float wx, float wy, float s) {
    float ca = COSF(c->ang), sa = SINF(c->ang);
    for (int i = 0; i < NP; i++) {
        float dx = c->px[i] - wx, dy = c->py[i] - wy;
        float d2 = dx * dx + dy * dy;
        if (d2 < 26 * 26) {
            c->ox[i] -= dx * s;   /* impulse outward shake */
            c->oy[i] -= dy * s;
            /* plastic: write current world pos back as rest local */
            float lx = (c->px[i] - c->x) * ca + (c->py[i] - c->y) * sa;
            float ly = -(c->px[i] - c->x) * sa + (c->py[i] - c->y) * ca;
            c->rx[i] += (lx - c->rx[i]) * 0.6f;
            c->ry[i] += (ly - c->ry[i]) * 0.6f;
        }
    }
}

/* ------------------------------------------------------------
 *  tile damage / collision for the car
 * ------------------------------------------------------------ */
static void hurt_tile(int gx, int gy, float dmgv) {
    if (gx < 0 || gy < 0 || gx >= WS || gy >= WS) return;
    u8 t = tiles[gy * WS + gx];
    float lim = t == T_GLASS ? M_GLASS : t == T_WOOD ? M_WOOD :
                t == T_BRICK ? M_BRICK : t == T_CONC ? M_CONC : t == T_FURN ? M_FURN : 0;
    if (!lim) return;
    dmg[gy * WS + gx] = (u8)(dmg[gy * WS + gx] + dmgv);
    if (dmg[gy * WS + gx] >= lim) {
        tiles[gy * WS + gx] = T_RUBBLE;
        dmg[gy * WS + gx] = 0;
    }
}

static void car_update(Car *c, float dt, float throttle, float steer_in, float hand) {
    float ca = COSF(c->ang), sa = SINF(c->ang);
    float vf = c->vx * ca + c->vy * sa;            /* forward speed */
    float vl = -c->vx * sa + c->vy * ca;           /* lateral speed */
    float accel = 380.0f, vmax = 520.0f;
    if (c->kind == 2) { accel = 300; vmax = 430; }
    if (c->kind == 4) { accel = 260; vmax = 380; }
    if (throttle > 0) vf += accel * throttle * dt;
    else if (throttle < 0) {
        if (vf > 10) vf -= 700 * dt;
        else vf -= accel * 0.5f * dt;
        if (vf < -vmax * 0.4f) vf = -vmax * 0.4f;
    }
    if (vf > vmax) vf = vmax;
    /* drag */
    vf *= (1.0f - 0.6f * dt);
    /* steering turns the body; turn rate grows with speed but not linearly */
    float sp = FABS(vf);
    float turn = steer_in * (sp / (sp + 160.0f)) * 2.4f * dt;
    if (vf < 0) turn = -turn;
    c->ang += turn;
    /* regenerate forward/right axes after turn, re-project velocity */
    ca = COSF(c->ang); sa = SINF(c->ang);
    /* lateral friction: grip loses when handbrake; drift keeps vl */
    float grip = hand ? 0.9f : 5.5f;
    vl *= (1.0f - grip * dt);
    c->vx = ca * vf - sa * vl;
    c->vy = sa * vf + ca * vl;
    c->x += c->vx * dt;
    c->y += c->vy * dt;
    c->steer = steer_in;
}

static void car_collide_tiles(Car *c) {
    for (int i = 0; i < NP; i++) {
        int gx = (int)(c->px[i] / TS), gy = (int)(c->py[i] / TS);
        u8 t = tile_at(gx, gy);
        if (!solid(t)) continue;
        float tx0 = gx * TS, ty0 = gy * TS, tx1 = tx0 + TS, ty1 = ty0 + TS;
        float px_ = c->px[i], py_ = c->py[i];
        /* nearest edge to push out */
        float dl = px_ - tx0, dr = tx1 - px_, du = py_ - ty0, dd = ty1 - py_;
        float m = dl; int dir = 0;
        if (dr < m) { m = dr; dir = 1; }
        if (du < m) { m = du; dir = 2; }
        if (dd < m) { m = dd; dir = 3; }
        float nx = 0, ny = 0;
        if (dir == 0) nx = -1; else if (dir == 1) nx = 1; else if (dir == 2) ny = -1; else ny = 1;
        c->x += nx * (m + 0.5f) * 0.5f;
        c->y += ny * (m + 0.5f) * 0.5f;
        float vn = c->vx * nx + c->vy * ny;
        if (vn < 0) {
            float imp = -vn;
            c->vx -= nx * vn * 1.2f;
            c->vy -= ny * vn * 1.2f;
            if (imp > 40) {
                hurt_tile(gx, gy, imp * 0.03f);
                car_dent(c, px_, py_, imp * 0.002f);
                c->hp -= imp * 0.008f;
                c->x -= nx * imp * 0.002f;
                c->y -= ny * imp * 0.002f;
            }
        }
        car_soft_step(c, 0.5f);
        break;
    }
}

/* ------------------------------------------------------------
 *  car update: drift arcade physics
 * ------------------------------------------------------------ */

/* ------------------------------------------------------------
 *  draw
 * ------------------------------------------------------------ */
/* ============================================================
 *  3D: camera, perspective projection, near clip, z-buffer,
 *  flat shading, distance fog.  World is (x, h, y) - h is up.
 * ============================================================ */
#define NEARZ 4.0f
static float zb[640 * 480];
static float cX, cY, cZ, cYaw, cPitch;
static float cFx, cFy, cFz, cRx, cRy, cRz, cUx, cUy, cUz;
static const float cFocal = 380.0f;
static const u32 FOGC = 0xFF1C1A2E;
static const float LX = -0.38f, LY = 0.78f, LZ = 0.50f;

static void cam_setup(void) {
    float cy = COSF(cYaw), sy = SINF(cYaw), cp = COSF(cPitch), sp = SINF(cPitch);
    cFx = cy * cp; cFy = -sp; cFz = sy * cp;
    cRx = -sy; cRy = 0; cRz = cy;
    cUx = cy * sp; cUy = cp; cUz = sy * sp;
}
static int to2d(float x, float y, float z, float *sx, float *sy) {
    float dx = x - cX, dy = y - cY, dz = z - cZ;
    float zc = dx * cFx + dy * cFy + dz * cFz;
    if (zc < NEARZ) return 0;
    float xc = dx * cRx + dz * cRz;
    float yc = dx * cUx + dy * cUy + dz * cUz;
    *sx = FW * 0.5f + xc * cFocal / zc;
    *sy = FH * 0.5f - yc * cFocal / zc;
    return 1;
}
static void tri_fill(float x0, float y0, float w0, float x1, float y1, float w1,
                     float x2, float y2, float w2, u32 col) {
    float area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
    if (area > -0.001f && area < 0.001f) return;
    float mnx = x0 < x1 ? (x0 < x2 ? x0 : x2) : (x1 < x2 ? x1 : x2);
    float mxx = x0 > x1 ? (x0 > x2 ? x0 : x2) : (x1 > x2 ? x1 : x2);
    float mny = y0 < y1 ? (y0 < y2 ? y0 : y2) : (y1 < y2 ? y1 : y2);
    float mxy = y0 > y1 ? (y0 > y2 ? y0 : y2) : (y1 > y2 ? y1 : y2);
    int i0 = (int)mnx, i1 = (int)mxx + 1, j0 = (int)mny, j1 = (int)mxy + 1;
    if (i0 < 0) i0 = 0; if (j0 < 0) j0 = 0;
    if (i1 > FW) i1 = FW; if (j1 > FH) j1 = FH;
    float inv = 1.0f / area;
    for (int y = j0; y < j1; y++) {
        float py = (float)y + 0.5f;
        for (int x = i0; x < i1; x++) {
            float pxx = (float)x + 0.5f;
            float a0 = (x2 - x1) * (py - y1) - (y2 - y1) * (pxx - x1);
            float a1 = (x0 - x2) * (py - y2) - (y0 - y2) * (pxx - x2);
            float a2 = (x1 - x0) * (py - y0) - (y1 - y0) * (pxx - x0);
            if (area > 0) { if (a0 < 0 || a1 < 0 || a2 < 0) continue; }
            else { if (a0 > 0 || a1 > 0 || a2 > 0) continue; }
            float w = (a0 * w0 + a1 * w1 + a2 * w2) * inv;
            int zi = y * 640 + x;
            if (w > zb[zi]) { zb[zi] = w; ((u32 *)FB)[y * FSTRIDE + x] = col; }
        }
    }
}
static void poly3(const float *p, int n, u32 col) {
    float ax = p[3] - p[0], ay = p[4] - p[1], az = p[5] - p[2];
    float bx = p[6] - p[0], by = p[7] - p[1], bz = p[8] - p[2];
    float nx = ay * bz - az * by, ny = az * bx - ax * bz, nz = ax * by - ay * bx;
    float nl = SQRTF(nx * nx + ny * ny + nz * nz);
    if (nl < 1e-6f) return;
    float d = (nx * LX + ny * LY + nz * LZ) / nl;
    if (d < 0) d = -d;
    float sh = 0.40f + 0.60f * d;
    int r = (int)((float)((col >> 16) & 255) * sh); if (r > 255) r = 255;
    int g = (int)((float)((col >> 8) & 255) * sh); if (g > 255) g = 255;
    int b = (int)((float)(col & 255) * sh); if (b > 255) b = 255;
    float cx[20], cy[20], cz[20];
    if (n > 16) n = 16;
    for (int i = 0; i < n; i++) {
        float dx = p[i * 3] - cX, dy = p[i * 3 + 1] - cY, dz = p[i * 3 + 2] - cZ;
        cx[i] = dx * cRx + dz * cRz;
        cy[i] = dx * cUx + dy * cUy + dz * cUz;
        cz[i] = dx * cFx + dy * cFy + dz * cFz;
    }
    float ox[24], oy[24], oz[24]; int m = 0;
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        int in1 = cz[i] >= NEARZ, in2 = cz[j] >= NEARZ;
        if (in1) { ox[m] = cx[i]; oy[m] = cy[i]; oz[m] = cz[i]; m++; }
        if (in1 != in2) {
            float t = (NEARZ - cz[i]) / (cz[j] - cz[i]);
            ox[m] = cx[i] + (cx[j] - cx[i]) * t;
            oy[m] = cy[i] + (cy[j] - cy[i]) * t;
            oz[m] = NEARZ; m++;
        }
    }
    if (m < 3) return;
    float zavg = 0; for (int i = 0; i < m; i++) zavg += oz[i]; zavg /= (float)m;
    float fg = (zavg - 60.0f) / 320.0f; if (fg < 0) fg = 0; if (fg > 1) fg = 1;
    r = (int)((float)r + ((float)((FOGC >> 16) & 255) - (float)r) * fg);
    g = (int)((float)g + ((float)((FOGC >> 8) & 255) - (float)g) * fg);
    b = (int)((float)b + ((float)(FOGC & 255) - (float)b) * fg);
    u32 fc = 0xFF000000u | ((u32)r << 16) | ((u32)g << 8) | (u32)b;
    float sx[24], sy[24], w[24];
    for (int i = 0; i < m; i++) {
        sx[i] = FW * 0.5f + ox[i] * cFocal / oz[i];
        sy[i] = FH * 0.5f - oy[i] * cFocal / oz[i];
        w[i] = 1.0f / oz[i];
    }
    for (int i = 1; i + 1 < m; i++)
        tri_fill(sx[0], sy[0], w[0], sx[i], sy[i], w[i], sx[i + 1], sy[i + 1], w[i + 1], fc);
}
/* axis-aligned ground quad */
static void q3(float x0, float z0, float x1, float z1, float y, u32 col) {
    float p[12] = { x0, y, z0, x1, y, z0, x1, y, z1, x0, y, z1 };
    poly3(p, 4, col);
}
/* axis-aligned box: top + 4 sides */
static void box3(float x0, float z0, float x1, float z1, float y0, float y1, u32 col, u32 roof) {
    float p[12];
    q3(x0, z0, x1, z1, y1, roof);
    p[0] = x0; p[1] = y0; p[2] = z0; p[3] = x1; p[4] = y0; p[5] = z0;
    p[6] = x1; p[7] = y1; p[8] = z0; p[9] = x0; p[10] = y1; p[11] = z0; poly3(p, 4, col);
    p[2] = z1; p[5] = z1; p[8] = z1; p[11] = z1; poly3(p, 4, col);
    p[0] = x0; p[1] = y0; p[2] = z0; p[3] = x0; p[4] = y0; p[5] = z1;
    p[6] = x0; p[7] = y1; p[8] = z1; p[9] = x0; p[10] = y1; p[11] = z0; poly3(p, 4, col);
    p[0] = x1; p[1] = y0; p[2] = z0; p[3] = x1; p[4] = y0; p[5] = z1;
    p[6] = x1; p[7] = y1; p[8] = z1; p[9] = x1; p[10] = y1; p[11] = z0; poly3(p, 4, col);
}
/* rotated box: hl along heading, hw across */
static void rbox(float cx, float cz, float hl, float hw, float ang, float y0, float y1, u32 col) {
    float ca = COSF(ang), sa = SINF(ang);
    float wx[4], wz[4];
    static const float sx[4] = { -1, 1, 1, -1 }, sz[4] = { -1, -1, 1, 1 };
    for (int i = 0; i < 4; i++) {
        float lx = sx[i] * hl, lz = sz[i] * hw;
        wx[i] = cx + lx * ca - lz * sa;
        wz[i] = cz + lx * sa + lz * ca;
    }
    float p[12];
    for (int i = 0; i < 4; i++) { p[i * 3] = wx[i]; p[i * 3 + 1] = y1; p[i * 3 + 2] = wz[i]; }
    poly3(p, 4, col);
    for (int i = 0; i < 4; i++) {
        int j = (i + 1) & 3;
        p[0] = wx[i]; p[1] = y0; p[2] = wz[i]; p[3] = wx[j]; p[4] = y0; p[5] = wz[j];
        p[6] = wx[j]; p[7] = y1; p[8] = wz[j]; p[9] = wx[i]; p[10] = y1; p[11] = wz[i];
        poly3(p, 4, col);
    }
}
static void line3(float x0, float y0, float z0, float x1, float y1, float z1, u32 col) {
    float ax, ay, bx, by;
    if (!to2d(x0, y0, z0, &ax, &ay)) return;
    if (!to2d(x1, y1, z1, &bx, &by)) return;
    line(ax, ay, bx, by, col);
}
static void draw_sky(void) {
    for (int y = 0; y < FH; y++) {
        float t = (float)y / (float)FH;
        int r = (int)(6 + 44 * t), g = (int)(8 + 26 * t), b = (int)(22 + 52 * t);
        u32 c = 0xFF000000u | ((u32)r << 16) | ((u32)g << 8) | (u32)b;
        u32 *row = (u32 *)FB + y * FSTRIDE;
        for (int x = 0; x < FW; x++) row[x] = c;
    }
    for (int i = 0; i < 640 * 480; i++) zb[i] = 0;
}

static void draw_car(Car *c) {
    u32 col = (c->kind == 3) ? POLICE_COL : CARCOL[c->col & 7];
    if (c->hp < 4) col = 0xFF6A6A70;
    /* body: prism over the soft-body shell ring (top at h=11, skirt to h=4) */
    float top[36];
    for (int i = 0; i < NP; i++) { top[i * 3] = c->px[i]; top[i * 3 + 1] = 11.0f; top[i * 3 + 2] = c->py[i]; }
    poly3(top, NP, col);
    for (int i = 0; i < NP; i++) {
        int j = (i + 1) % NP;
        float q[12] = { c->px[i], 4.0f, c->py[i], c->px[j], 4.0f, c->py[j],
                        c->px[j], 11.0f, c->py[j], c->px[i], 11.0f, c->py[i] };
        poly3(q, 4, col);
    }
    /* cabin */
    rbox(c->x, c->y, c->l * 0.22f, c->w * 0.30f, c->ang, 11.0f, 16.5f, 0xFF283A4C);
    /* wheels */
    float ca = COSF(c->ang), sa = SINF(c->ang);
    for (int a = -1; a <= 1; a += 2) for (int b = -1; b <= 1; b += 2) {
        float lx = (float)a * c->l * 0.28f, lz = (float)b * c->w * 0.46f;
        rbox(c->x + lx * ca - lz * sa, c->y + lx * sa + lz * ca, 4.0f, 2.6f, c->ang,
             0.0f, 5.0f, 0xFF0A0A0E);
    }
    if (c->kind == 3) rbox(c->x, c->y, c->l * 0.06f, c->w * 0.30f, c->ang, 16.5f, 18.5f, 0xFF202838);
}

static int T_MS;    /* game time ms */
static int dbg_t = 1;

/* ------------------------------------------------------------
 *  particles, explosions, rockets, tracers
 * ------------------------------------------------------------ */
typedef struct { float x, y, vx, vy, life; u32 col; } Part;
static Part parts[96];
typedef struct { float x0, y0, x1, y1, life; } Tracer;
static Tracer trs[12];
typedef struct { float x, y, vx, vy, life; int own; } Rocket;
static Rocket rockets[8];
typedef struct { float x, y, t, r; } Boom;
static Boom booms[8];
typedef struct { float x, y, t; } Strike;
static Strike strikes[8];
static float shake;

static void part_add(float x, float y, float vx, float vy, float life, u32 col) {
    for (int i = 0; i < 96; i++)
        if (parts[i].life <= 0) {
            parts[i].x = x; parts[i].y = y; parts[i].vx = vx; parts[i].vy = vy;
            parts[i].life = life; parts[i].col = col; return;
        }
}
static void tracer_add(float x0, float y0, float x1, float y1) {
    for (int i = 0; i < 12; i++)
        if (trs[i].life <= 0) { trs[i].x0 = x0; trs[i].y0 = y0; trs[i].x1 = x1; trs[i].y1 = y1; trs[i].life = 0.08f; return; }
}
static void part_burst(float x, float y, int n, u32 col, float spd) {
    for (int i = 0; i < n; i++) {
        float a = (float)(hash2((int)x + i * 7, (int)y + i * 13) & 255) * 0.02454f;
        part_add(x, y, COSF(a) * spd, SINF(a) * spd, 0.35f + (i & 7) * 0.05f, col);
    }
}

/* ------------------------------------------------------------
 *  peds: walkers that become ragdolls when hit
 * ------------------------------------------------------------ */
#define NPED 20
typedef struct { float x, y, vx, vy, ang; u8 alive; u32 col;
                 float px[4], py[4], ox[4], oy[4]; } Ped;
static Ped peds[NPED];

static void ped_ragdoll(Ped *p, float ix, float iy) {
    if (!p->alive) return;
    p->alive = 0;
    for (int i = 0; i < 4; i++) {
        float dx = p->px[i] - p->x, dy = p->py[i] - p->y;
        p->ox[i] = p->px[i] - (ix + dx * 8.0f) * 0.016f;
        p->oy[i] = p->py[i] - (iy + dy * 8.0f) * 0.016f;
    }
}
static void ped_spawn(Ped *p, float x, float y) {
    p->x = x; p->y = y; p->alive = 1;
    p->vx = 0; p->vy = 0; p->ang = (float)(hash2((int)x, (int)y) & 255) * 0.02454f;
    p->col = (hash2((int)x + 5, (int)y + 9) & 1) ? 0xFFC87A5A : 0xFF7A9AC8;
}
static void ped_step(Ped *p, float dt) {
    if (p->alive) {
        /* wander slowly */
        p->ang += ((float)(hash2((int)(p->x * 0.01f), T_MS >> 9) & 7) - 3.5f) * dt * 0.4f;
        p->vx = COSF(p->ang) * 26.0f; p->vy = SINF(p->ang) * 26.0f;
        float nx = p->x + p->vx * dt, ny = p->y + p->vy * dt;
        if (tile_solid((int)(nx / TS), (int)(p->y / TS))) p->ang += 1.7f;
        else if (tile_solid((int)(p->x / TS), (int)(ny / TS))) p->ang += 1.7f;
        else { p->x = nx; p->y = ny; }
        float ca = COSF(p->ang), sa = SINF(p->ang);
        for (int i = 0; i < 4; i++) {
            float lx = (i == 0 ? 5 : i == 3 ? -5 : 0), ly = (i & 1) ? 3 : -3;
            p->px[i] = p->x + lx * ca - ly * sa; p->py[i] = p->y + lx * sa + ly * ca;
            p->ox[i] = p->px[i]; p->oy[i] = p->py[i];
        }
    } else {
        /* ragdoll: verlet with ground friction, linked pairs */
        for (int i = 0; i < 4; i++) {
            float vx = (p->px[i] - p->ox[i]) * 0.86f, vy = (p->py[i] - p->oy[i]) * 0.86f;
            p->ox[i] = p->px[i]; p->oy[i] = p->py[i];
            p->px[i] += vx; p->py[i] += vy;
        }
        /* links: 0-1, 0-2, 1-3, 2-3 */
        static const u8 lnk[4][2] = { {0,1},{0,2},{1,3},{2,3} };
        for (int k = 0; k < 4; k++) {
            int a = lnk[k][0], b = lnk[k][1];
            float dx = p->px[b] - p->px[a], dy = p->py[b] - p->py[a];
            float d = SQRTF(dx * dx + dy * dy); if (d < 0.01f) continue;
            float f = (d - 5.0f) / d * 0.5f;
            p->px[a] += dx * f; p->py[a] += dy * f;
            p->px[b] -= dx * f; p->py[b] -= dy * f;
        }
        for (int i = 0; i < 4; i++) {
            int gx = (int)(p->px[i] / TS), gy = (int)(p->py[i] / TS);
            if (tile_solid(gx, gy)) { p->px[i] = p->x; p->py[i] = p->y; }
        }
        p->x = (p->px[0] + p->px[1] + p->px[2] + p->px[3]) * 0.25f;
        p->y = (p->py[0] + p->py[1] + p->py[2] + p->py[3]) * 0.25f;
    }
}

/* ------------------------------------------------------------
 *  game state, player on foot, weapons, wanted
 * ------------------------------------------------------------ */
static int state;          /* 0 title 1 play 2 wasted 3 busted 4 win 5 paused */
static float state_t;
static int mission, mphase;
static float mtimer, radio_t;
static const char *radio_msg;
static float m1x, m1y;   /* mission markers (world px) */

static int onfoot;                    /* 1 = player on foot */
static float ppx, ppy, pvx, pvy, pang;
static float php, parmor;             /* player health/armour on foot */
static int weapon;                    /* 0 fist 1 pistol 2 shotgun 3 rpg */
static int ammo2, ammo3;
static float fire_cd;
static float heat;                    /* wanted meter 0..6 */
static float cool;                    /* seconds unseen */
static float spawn_t;                 /* cop respawn timer */
static float jet_t;
                 /* player car hp tracked separately? */

static void msg(const char *m) { radio_msg = m; radio_t = 7.0f; }

static void car_hurt(Car *c, float d);
static void explode(float x, float y, float r);

static void explode(float x, float y, float r) {
    for (int i = 0; i < 8; i++) if (booms[i].t <= 0) { booms[i].x = x; booms[i].y = y; booms[i].t = 0.35f; booms[i].r = r; break; }
    part_burst(x, y, 14, 0xFFFFA030, 220.0f);
    part_burst(x, y, 8, 0xFF404040, 120.0f);
    shake = 9.0f;
    for (int i = 0; i < NCARS; i++) {
        Car *c = &cars[i];
        if (!c->state) continue;
        float dx = c->x - x, dy = c->y - y;
        if (dx * dx + dy * dy < (r + 20) * (r + 20)) car_hurt(c, 7.0f);
    }
    for (int i = 0; i < NPED; i++)
        if (peds[i].alive) {
            float dx = peds[i].x - x, dy = peds[i].y - y;
            if (dx * dx + dy * dy < r * r) ped_ragdoll(&peds[i], dx * 30.0f, dy * 30.0f);
        }
    /* break walls in radius */
    int tr = (int)(r / TS) + 1;
    int gx0 = (int)(x / TS), gy0 = (int)(y / TS);
    for (int gy = gy0 - tr; gy <= gy0 + tr; gy++)
        for (int gx = gx0 - tr; gx <= gx0 + tr; gx++)
            if (tile_solid(gx, gy)) hurt_tile(gx, gy, 6.0f);
    /* player on foot in radius */
    if (onfoot) {
        float dx = ppx - x, dy = ppy - y;
        if (dx * dx + dy * dy < r * r && state == 1) { php -= 40.0f; shake = 14.0f; }
    }
}

static void car_hurt(Car *c, float d) {
    if (!c->state) return;
    c->hp -= d;
    if (c->hp <= 0) {
        int wascop = (c->flags & 2) != 0;
        c->state = 0;
        explode(c->x, c->y, 46.0f);
        if (wascop) heat += 0.5f;
        if (c->flags & 1) { /* player's car died */ }
    }
}

/* find nearest target: peds alive, cops/mech (cars with flags&2), within range */
static int find_target(float x, float y, float range, float *ox, float *oy, int *kind) {
    float best = range * range; int hit = 0;
    for (int i = 0; i < NPED; i++) {
        if (!peds[i].alive) continue;
        float dx = peds[i].x - x, dy = peds[i].y - y, d2 = dx * dx + dy * dy;
        if (d2 < best) { best = d2; *ox = peds[i].x; *oy = peds[i].y; *kind = 0; hit = 1; }
    }
    for (int i = 0; i < NCARS; i++) {
        Car *c = &cars[i];
        if (!c->state || (c->flags & 3) == 0) continue;
        if (c->flags & 1) continue;
        float dx = c->x - x, dy = c->y - y, d2 = dx * dx + dy * dy;
        if (d2 < best) { best = d2; *ox = c->x; *oy = c->y; *kind = 1; hit = 2; }
    }
    {
        extern float mech_x, mech_y; extern int mech_state;
        if (mech_state) {
            float dx = mech_x - x, dy = mech_y - y, d2 = dx * dx + dy * dy;
            if (d2 < best) { best = d2; *ox = mech_x; *oy = mech_y; *kind = 2; hit = 3; }
        }
    }
    return hit;
}

static void hurt_at(float tx, float ty, float dmg, int isped) {
    if (isped) {
        for (int i = 0; i < NPED; i++) {
            if (!peds[i].alive) continue;
            float dx = peds[i].x - tx, dy = peds[i].y - ty;
            if (dx * dx + dy * dy < 20 * 20) { ped_ragdoll(&peds[i], dx * 6.0f, dy * 6.0f); heat += 0.25f; return; }
        }
    } else {
        for (int i = 0; i < NCARS; i++) {
            Car *c = &cars[i];
            if (!c->state || (c->flags & 1)) continue;
            float dx = c->x - tx, dy = c->y - ty;
            if (dx * dx + dy * dy < 26 * 26) { car_hurt(c, dmg); if (c->flags & 2) heat += 0.15f; return; }
        }
        extern float mech_x, mech_y; extern int mech_state, mech_hp;
        float dx = mech_x - tx, dy = mech_y - ty;
        if (mech_state && dx * dx + dy * dy < 34 * 34) { mech_hp -= (int)dmg; return; }
    }
}

static void fire_weapon(void) {
    float sx, sy;
    if (onfoot) { sx = ppx; sy = ppy; }
    else { Car *c = &cars[player_ci]; sx = c->x; sy = c->y; }
    if (weapon == 0) {
        /* fists: nearest ped within 22 */
        for (int i = 0; i < NPED; i++) if (peds[i].alive) {
            float dx = peds[i].x - sx, dy = peds[i].y - sy;
            if (dx * dx + dy * dy < 22 * 22) { ped_ragdoll(&peds[i], dx * 8.0f, dy * 8.0f); heat += 0.3f; return; }
        }
        return;
    }
    float tx = sx, ty = sy; int kind = 0;
    int hit = find_target(sx, sy, weapon == 3 ? 520.0f : 300.0f, &tx, &ty, &kind);
    float dx = tx - sx, dy = ty - sy, d = SQRTF(dx * dx + dy * dy);
    if (!hit) { dx = COSF(onfoot ? pang : cars[player_ci].ang) * 200.0f; dy = SINF(onfoot ? pang : cars[player_ci].ang) * 200.0f; d = 200.0f; tx = sx + dx; ty = sy + dy; }
    if (weapon == 1) {           /* pistol */
        tracer_add(sx, sy - camy, tx - camx, ty - camy);
        if (hit) hurt_at(tx, ty, 3.0f, kind == 0);
    } else if (weapon == 2) {    /* shotgun: 4 pellets in a cone */
        for (int k = 0; k < 4; k++) {
            float a = (k - 1.5f) * 0.09f;
            float ex = sx + (dx * COSF(a) - dy * SINF(a)), ey = sy + (dx * SINF(a) + dy * COSF(a));
            tracer_add(sx, sy - camy, ex, ey - camy);
            if (hit) hurt_at(tx, ty, 2.5f, kind == 0);
        }
    } else if (weapon == 3) {    /* rpg */
        for (int i = 0; i < 8; i++) if (rockets[i].life <= 0) {
            rockets[i].x = sx; rockets[i].y = sy;
            rockets[i].vx = dx / d * 420.0f; rockets[i].vy = dy / d * 420.0f;
            rockets[i].life = 2.0f; rockets[i].own = 0;
            break;
        }
    }
}

/* ------------------------------------------------------------
 *  special units: helicopter, jet, mech, gun ship
 * ------------------------------------------------------------ */
static float heli_x[2], heli_y[2], heli_ang[2], heli_rot;
static int heli_lit;
static float jetx, jety, jetvx, jetvy; static int jetstate;
float mech_x, mech_y; int mech_state, mech_hp; static float mech_fire;
static float ship_x, ship_y, ship_fire;
static int ship_ok;

static int los(float x0, float y0, float x1, float y1) {
    float dx = x1 - x0, dy = y1 - y0;
    float d = SQRTF(dx * dx + dy * dy);
    int n = (int)(d / 9.0f);
    for (int i = 1; i < n; i++) {
        int gx = (int)((x0 + dx * (float)i / (float)n) / TS);
        int gy = (int)((y0 + dy * (float)i / (float)n) / TS);
        if (tile_solid(gx, gy)) return 0;
    }
    return 1;
}

static void reset_game(void) {
    for (int i = 0; i < NCARS; i++) cars[i].state = 0;
    for (int i = 0; i < NPED; i++) peds[i].alive = 0;
    for (int i = 0; i < 96; i++) parts[i].life = 0;
    for (int i = 0; i < 12; i++) trs[i].life = 0;
    for (int i = 0; i < 8; i++) { rockets[i].life = 0; booms[i].t = 0; strikes[i].t = 0; }
    heli_x[0] = heli_x[1] = 0; heli_y[0] = heli_y[1] = 0;
    jetstate = 0; mech_state = 0; mech_hp = 40; mech_fire = 0;
    ship_fire = 0;
    onfoot = 0; weapon = 1; ammo2 = 10; ammo3 = 2;
    php = 100; parmor = 0; heat = 0; cool = 0; spawn_t = 0; jet_t = 3;
    fire_cd = 0; shake = 0; radio_msg = 0; radio_t = 0;
    state = 0; state_t = 0; mission = 0; mphase = 0; mtimer = 0;
}

static void start_mission(int m) {
    mission = m; mphase = 1; mtimer = 0;
    if (m == 1) { m1x = 168 * TS + 12; m1y = 128 * TS + 12; msg("PICK UP THE PACKAGE AT THE DOCKS."); }
    if (m == 2) {
        m1x = 98 * TS + 12; m1y = 128 * TS + 12;
        msg("STEAL THE BLUE SEDAN. IT HAS AN ALARM.");
        for (int i = 1; i < NCARS; i++) if (!cars[i].state) { car_spawn(i, 1, m1x, m1y, 0.7f, 0x10); break; }
    }
    if (m == 3) { heat = 4; msg("THEY KNOW YOUR FACE. SHAKE THE COPS."); }
    if (m == 4) { heat = 6; m1x = 168 * TS + 12; m1y = 128 * TS + 12; msg("THEY WANT THE MONEY. SO DO I. DRIVE!"); }
}

/* does any cop / the heli see the player right now */
static float plx(void) { return onfoot ? ppx : (player_ci >= 0 ? cars[player_ci].x : 0); }
static float ply(void) { return onfoot ? ppy : (player_ci >= 0 ? cars[player_ci].y : 0); }

static int seen_by_cops(void) {
    float x = plx(), y = ply();
    for (int i = 0; i < NCARS; i++) {
        Car *c = &cars[i];
        if (!c->state || !(c->flags & 2)) continue;
        float dx = c->x - x, dy = c->y - y;
        if (dx * dx + dy * dy < 520 * 520 && los(c->x, c->y, x, y)) return 1;
    }
    return heli_lit;
}

static void spawn_cop(void) {
    float x = plx(), y = ply();
    for (int k = 0; k < 6; k++) {
        u32 h = hash2(T_MS + k * 37, (int)x + k * 11);
        float a = (float)(h & 255) * 0.02454f;
        float ex = x + COSF(a) * 460.0f, ey = y + SINF(a) * 460.0f;
        int gx = (int)(ex / TS), gy = (int)(ey / TS);
        if (gx < 1 || gy < 1 || gx >= WS - 1 || gy >= WS - 1) continue;
        if (tile_solid(gx, gy) || tile_at(gx, gy) != T_ROAD) continue;
        for (int i = 1; i < NCARS; i++) {
            if (cars[i].state) continue;
            int kind = (heat >= 4.0f && k == 0 && (hash2(T_MS, 7) & 1)) ? 4 : 3;
            car_spawn(i, kind, ex, ey, a + 3.14f, 2);
            cars[i].hp = kind == 4 ? 18.0f : 10.0f;
            return;
        }
        return;
    }
}

static void spawn_ped(void) {
    float x = plx(), y = ply();
    for (int k = 0; k < 8; k++) {
        u32 h = hash2(T_MS + k * 53, (int)x + k * 29);
        float a = (float)(h & 255) * 0.02454f;
        float ex = x + COSF(a) * 240.0f, ey = y + SINF(a) * 240.0f;
        int gx = (int)(ex / TS), gy = (int)(ey / TS);
        if (gx < 1 || gy < 1 || gx >= WS - 1 || gy >= WS - 1) continue;
        if (tile_solid(gx, gy)) continue;
        for (int i = 0; i < NPED; i++) if (!peds[i].alive) { ped_spawn(&peds[i], ex, ey); return; }
        return;
    }
}

/* pickups: 0 shotgun ammo 1 rpg 2 health 3 armour 4 cash */
typedef struct { float x, y; u8 type, on; } Pick;
static Pick picks[16];
static int cash;


static void spawn_pick(void) {
    float x = plx(), y = ply();
    for (int k = 0; k < 8; k++) {
        u32 h = hash2(T_MS + k * 71, (int)x + k * 17);
        float a = (float)(h & 255) * 0.02454f;
        float ex = x + COSF(a) * 260.0f, ey = y + SINF(a) * 260.0f;
        int gx = (int)(ex / TS), gy = (int)(ey / TS);
        if (gx < 1 || gy < 1 || gx >= WS - 1 || gy >= WS - 1) continue;
        if (tile_solid(gx, gy)) continue;
        for (int i = 0; i < 16; i++) if (!picks[i].on) {
            picks[i].x = ex; picks[i].y = ey; picks[i].type = (u8)(h % 5); picks[i].on = 1; return;
        }
        return;
    }
}

/* ------------------------------------------------------------
 *  player + entity updates
 * ------------------------------------------------------------ */
static void player_damage(float d) {
    if (onfoot) {
        if (parmor > 0) { float a = d * 0.7f; if (a > parmor) a = parmor; parmor -= a; d -= a; }
        php -= d;
        if (php <= 0 && state == 1) { state = 2; state_t = 0; }
    } else if (player_ci >= 0) {
        Car *c = &cars[player_ci];
        c->hp -= d * 0.6f;
        if (c->hp <= 0 && state == 1) {
            c->state = 0; explode(c->x, c->y, 40.0f);
            state = 2; state_t = 0; onfoot = 0; player_ci = -1;
        }
    }
}

static void player_update(float dt) {
    float thr = 0, st = 0, hand = 0;
    if (key_down[17] || key_down[103]) thr = 1;
    if (key_down[31] || key_down[108]) thr = -1;
    if (key_down[30] || key_down[105]) st = 1;
    if (key_down[32] || key_down[106]) st = -1;
    if (key_down[57]) hand = 1;
    if (onfoot) {
        float mx = (key_down[32] || key_down[106]) ? 1.0f : 0.0f;
        mx -= (key_down[30] || key_down[105]) ? 1.0f : 0.0f;
        float my = (key_down[31] || key_down[108]) ? 1.0f : 0.0f;
        my -= (key_down[17] || key_down[103]) ? 1.0f : 0.0f;
        float sp = 118.0f;
        float nx = ppx + mx * sp * dt, ny = ppy + my * sp * dt;
        if (!tile_solid((int)(nx / TS), (int)(ppy / TS))) ppx = nx;
        if (!tile_solid((int)(ppx / TS), (int)(ny / TS))) ppy = ny;
        if (mx != 0 || my != 0) { pang = 0; pvx = mx; pvy = my; }
        /* enter a car */
        if (key_hit[18] || key_hit[33]) {
            for (int i = 0; i < NCARS; i++) {
                Car *c = &cars[i];
                if (!c->state) continue;
                float dx = c->x - ppx, dy = c->y - ppy;
                if (dx * dx + dy * dy < 34 * 34) {
                    player_ci = i; onfoot = 0;
                    if (c->flags & 0x10) { c->flags &= (u8)~0x10; heat = 2.0f; msg("ALARM! LOSE THEM."); }
                    break;
                }
            }
        }
    } else if (player_ci >= 0) {
        Car *p = &cars[player_ci];
        car_update(p, dt, thr, st, hand);
        car_collide_tiles(p);
        car_soft_step(p, 0.35f);
        if (key_hit[18] || key_hit[33]) {
            float sp2 = p->vx * p->vx + p->vy * p->vy;
            if (sp2 < 120 * 120) {
                onfoot = 1; ppx = p->x - SINF(p->ang) * 22.0f; ppy = p->y + COSF(p->ang) * 22.0f;
                if (tile_solid((int)(ppx / TS), (int)(ppy / TS))) { ppx = p->x; ppy = p->y; }
                pvx = pvy = 0; player_ci = -1;
            }
        }
    }
    /* firing */
    if (fire_cd > 0) fire_cd -= dt;
    if (key_down[57] && onfoot && 0) fire_cd -= dt;
    if (key_hit[57] && !onfoot) { /* space is handbrake in a car: no fire */ }
    /* weapon switch */
    if (key_hit[15]) {
        weapon = (weapon + 1) % 4;
        if (weapon == 1) msg("PISTOL");
        else if (weapon == 2) msg(ammo2 > 0 ? "SHOTGUN" : "NO SHELLS");
        else if (weapon == 3) msg(ammo3 > 0 ? "RPG" : "NO ROCKETS");
        else msg("FISTS");
    }
    /* fire: left mouse button or J (36) */
    if ((key_hit[36] || (mouse_btn & 1)) && fire_cd <= 0 && state == 1) {
        if (weapon == 0) fire_weapon();
        else if (weapon == 1) { fire_weapon(); fire_cd = 0.18f; }
        else if (weapon == 2 && ammo2 > 0) { fire_weapon(); ammo2--; fire_cd = 0.5f; }
        else if (weapon == 3 && ammo3 > 0) { fire_weapon(); ammo3--; fire_cd = 0.6f; }
    }
}

static void cop_ai(Car *c, float dt) {
    float tx = plx(), ty = ply();
    float dx = tx - c->x, dy = ty - c->y;
    float d2 = dx * dx + dy * dy;
    float ca = COSF(c->ang), sa = SINF(c->ang);
    float fwd = dx * ca + dy * sa, side = -dx * sa + dy * ca;
    float st = side > 0 ? 1.0f : -1.0f;
    if (fwd < 0) st = -st;
    if (d2 < 60 * 60) st *= 0.4f;
    car_update(c, dt, 1.0f, st, 0);
    car_collide_tiles(c);
    car_soft_step(c, 0.35f);
    /* shoot at the player */
    c->t1 -= dt;
    float d = SQRTF(d2);
    if (d < 230 && c->t1 <= 0 && los(c->x, c->y, tx, ty)) {
        c->t1 = 0.9f;
        tracer_add(c->x - camx, c->y - camy, tx - camx, ty - camy);
        player_damage(4.0f);
    }
}

static void units_update(float dt) {
    float x = plx(), y = ply();
    int stars = (int)heat; if (stars > 6) stars = 6; if (stars < 0) stars = 0;
    heli_lit = 0;
    /* helicopter */
    if (stars >= 5) {
        for (int h = 0; h < (stars >= 6 ? 2 : 1); h++) {
            if (heli_x[h] == 0 && heli_y[h] == 0) { heli_x[h] = x + 260; heli_y[h] = y - 200; heli_ang[h] = 0; }
            float dx = x - heli_x[h], dy = y - heli_y[h];
            float d = SQRTF(dx * dx + dy * dy);
            float tx = x - dx / (d + 1) * 120.0f + COSF((float)(T_MS >> 9) + h * 2.0f) * 40.0f;
            float ty = y - dy / (d + 1) * 120.0f + SINF((float)(T_MS >> 9) + h * 2.0f) * 40.0f;
            heli_x[h] += (tx - heli_x[h]) * dt * 0.9f;
            heli_y[h] += (ty - heli_y[h]) * dt * 0.9f;
            heli_rot += dt * 24.0f;
            if (los(heli_x[h], heli_y[h], x, y)) {
                heli_lit = 1; heli_ang[h] = 0;
                /* store lit dir as angle index using atan-free interpolation */
                heli_ang[h] = (float)((int)((dx == 0 && dy == 0) ? 0 : 0));
            }
        }
    }
    /* jet */
    jet_t -= dt;
    if (stars >= 6 && jet_t <= 0 && !jetstate) {
        jet_t = 8.0f;
        float a = (float)(hash2(T_MS, 3) & 255) * 0.02454f;
        float ox = x + COSF(a) * 900.0f, oy = y + SINF(a) * 900.0f;
        float dx = x - ox, dy = y - oy, d = SQRTF(dx * dx + dy * dy);
        jetx = ox; jety = oy; jetvx = dx / d * 560.0f; jetvy = dy / d * 560.0f;
        jetstate = 1; msg("JET INBOUND.");
    }
    if (jetstate) {
        jetx += jetvx * dt; jety += jetvy * dt;
        static float drop = 0; drop += dt;
        if (drop > 0.35f) {
            drop = 0; part_add(jetx, jety, 0, 0, 0.1f, 0xFF000000);
        }
        for (int i = 0; i < 8; i++) if (strikes[i].t <= 0 && (hash2((int)jetx, (int)jety) % 90) == 0) {
            strikes[i].x = jetx; strikes[i].y = jety; strikes[i].t = 1.1f; break;
        }
        float dx = jetx - x, dy = jety - y;
        if (dx * dx + dy * dy > 1300 * 1300) jetstate = 0;
    }
    /* mech at 6 stars */
    if (stars >= 6 && !mech_state && heat >= 5.9f) {
        mech_state = 1; mech_hp = 40;
        float a = (float)(hash2(T_MS, 5) & 255) * 0.02454f;
        mech_x = x + COSF(a) * 420.0f; mech_y = y + SINF(a) * 420.0f;
        msg("MECH DEPLOYED.");
    }
    if (mech_state) {
        float dx = x - mech_x, dy = y - mech_y;
        float d = SQRTF(dx * dx + dy * dy);
        if (d > 50) { mech_x += dx / d * 46.0f * dt; mech_y += dy / d * 46.0f * dt; }
        mech_fire -= dt;
        if (mech_fire <= 0 && d < 520 && los(mech_x, mech_y, x, y)) {
            mech_fire = 2.4f;
            for (int i = 0; i < 8; i++) if (rockets[i].life <= 0) {
                rockets[i].x = mech_x; rockets[i].y = mech_y;
                rockets[i].vx = dx / d * 210.0f; rockets[i].vy = dy / d * 210.0f;
                rockets[i].life = 3.0f; rockets[i].own = 2; break;
            }
        }
        if (mech_hp <= 0) { mech_state = 0; explode(mech_x, mech_y, 70.0f); msg("MECH DOWN."); }
    }
    /* gun ship at 6 stars (fires from the water) */
    if (ship_ok && stars >= 6) {
        ship_fire -= dt;
        if (ship_fire <= 0) {
            ship_fire = 2.2f;
            for (int i = 0; i < 8; i++) if (strikes[i].t <= 0) { strikes[i].x = x; strikes[i].y = y; strikes[i].t = 1.2f; break; }
        }
    }
}

static void entities_update(float dt) {
    float x = plx(), y = ply();
    /* cops count vs wanted */
    int stars = (int)heat; if (stars > 6) stars = 6; if (stars < 0) stars = 0;
    int cops = 0;
    for (int i = 0; i < NCARS; i++) if (cars[i].state && (cars[i].flags & 2)) cops++;
    int want = stars == 1 ? 1 : stars == 2 ? 3 : stars == 3 ? 4 : stars == 4 ? 4 : stars >= 5 ? 5 : 0;
    spawn_t -= dt;
    if (stars >= 1 && cops < want && spawn_t <= 0) { spawn_t = 1.4f; spawn_cop(); }
    /* seen / cooldown */
    if (stars >= 1) {
        if (seen_by_cops()) cool = 0;
        else { cool += dt; if (cool > 1.4f) heat -= dt * 0.55f; }
        if (heat < 0.1f) heat = 0;
    }
    /* peds + pickups spawn */
    static float ped_t, pk_t;
    ped_t -= dt; pk_t -= dt;
    if (ped_t <= 0) { ped_t = 0.4f; int n = 0; for (int i = 0; i < NPED; i++) if (peds[i].alive) n++; if (n < NPED) spawn_ped(); }
    if (pk_t <= 0) { pk_t = 2.0f; spawn_pick(); }
    /* peds */
    for (int i = 0; i < NPED; i++) {
        Ped *p = &peds[i];
        if (!p->alive && (p->px[0] == 0 && p->py[0] == 0)) continue;
        ped_step(p, dt);
        if (p->alive) {
            float dx = p->x - x, dy = p->y - y;
            if (dx * dx + dy * dy > 620 * 620) { p->alive = 0; p->px[0] = p->py[0] = 0; }
        }
    }
    /* ped vs player car */
    if (!onfoot && player_ci >= 0) {
        Car *p = &cars[player_ci];
        float sp2 = p->vx * p->vx + p->vy * p->vy;
        for (int i = 0; i < NPED; i++) if (peds[i].alive) {
            float dx = peds[i].x - p->x, dy = peds[i].y - p->y;
            if (dx * dx + dy * dy < 18 * 18) {
                if (sp2 > 40 * 40) { ped_ragdoll(&peds[i], p->vx * 0.8f, p->vy * 0.8f); heat += 0.4f; p->vx *= 0.96f; p->vy *= 0.96f; }
                else { peds[i].x -= dx * 0.1f; peds[i].y -= dy * 0.1f; }
            }
        }
    }
    /* pickups */
    for (int i = 0; i < 16; i++) {
        if (!picks[i].on) continue;
        float dx = picks[i].x - x, dy = picks[i].y - y;
        if (dx * dx + dy * dy < 20 * 20) {
            picks[i].on = 0;
            switch (picks[i].type) {
            case 0: ammo2 += 6; msg("SHOTGUN SHELLS +6"); if (weapon == 0) weapon = 2; break;
            case 1: ammo3 += 2; msg("RPG ROCKETS +2"); break;
            case 2: php = 100; msg("HEALTH"); break;
            case 3: parmor = 60; msg("ARMOUR"); break;
            case 4: cash += 100; msg("$100"); break;
            }
        }
    }
    /* rockets */
    for (int i = 0; i < 8; i++) if (rockets[i].life > 0) {
        rockets[i].life -= dt;
        rockets[i].x += rockets[i].vx * dt; rockets[i].y += rockets[i].vy * dt;
        part_add(rockets[i].x, rockets[i].y, 0, 0, 0.15f, 0xFF909090);
        int solid_hit = tile_solid((int)(rockets[i].x / TS), (int)(rockets[i].y / TS));
        int hit = solid_hit;
        if (!hit) {
            for (int k = 0; k < NCARS; k++) if (cars[k].state && !(cars[k].flags & 1)) {
                float dx = cars[k].x - rockets[i].x, dy = cars[k].y - rockets[i].y;
                if (dx * dx + dy * dy < 22 * 22) { hit = 1; break; }
            }
        }
        if (!hit && onfoot) { float dx = ppx - rockets[i].x, dy = ppy - rockets[i].y; if (dx * dx + dy * dy < 16 * 16) hit = 1; }
        if (!hit && mech_state) { float dx = mech_x - rockets[i].x, dy = mech_y - rockets[i].y; if (dx * dx + dy * dy < 28 * 28) hit = 1; }
        if (hit || rockets[i].life <= 0) {
            if (rockets[i].life > 0) explode(rockets[i].x, rockets[i].y, 50.0f);
            rockets[i].life = 0;
        }
    }
    /* strikes (jet bombs / ship shells): marker then boom */
    for (int i = 0; i < 8; i++) if (strikes[i].t > 0) {
        strikes[i].t -= dt;
        if (strikes[i].t <= 0) explode(strikes[i].x, strikes[i].y, 56.0f);
    }
    /* car vs car collisions */
    for (int i = 0; i < NCARS; i++) if (cars[i].state)
        for (int j = i + 1; j < NCARS; j++) if (cars[j].state) {
            float dx = cars[j].x - cars[i].x, dy = cars[j].y - cars[i].y;
            float d2 = dx * dx + dy * dy;
            if (d2 < 30 * 30 && d2 > 0.01f) {
                float d = SQRTF(d2), nx = dx / d, ny = dy / d;
                float push = (30 - d) * 0.5f;
                cars[i].x -= nx * push; cars[i].y -= ny * push;
                cars[j].x += nx * push; cars[j].y += ny * push;
                float rvx = cars[j].vx - cars[i].vx, rvy = cars[j].vy - cars[i].vy;
                float vn = rvx * nx + rvy * ny;
                if (vn < 0) {
                    float imp = -vn * 0.7f;
                    cars[i].vx -= nx * imp; cars[i].vy -= ny * imp;
                    cars[j].vx += nx * imp; cars[j].vy += ny * imp;
                    if (-vn > 60) {
                        if ((cars[i].flags & 1) || (cars[j].flags & 1)) {
                            car_hurt(&cars[i], -vn * 0.02f); car_hurt(&cars[j], -vn * 0.02f);
                            if ((cars[i].flags & 2) || (cars[j].flags & 2)) heat += 0.25f;
                        }
                    }
                }
            }
        }
    /* cops AI + hurt */
    for (int i = 0; i < NCARS; i++) if (cars[i].state && (cars[i].flags & 2)) cop_ai(&cars[i], dt);
    /* player health via car hit by cops: handled in collision */
    /* wanted / busted */
    if (state == 1 && !onfoot && player_ci >= 0) {
        Car *p = &cars[player_ci];
        float sp2 = p->vx * p->vx + p->vy * p->vy;
        for (int i = 0; i < NCARS; i++) if (cars[i].state && (cars[i].flags & 2)) {
            float dx = cars[i].x - p->x, dy = cars[i].y - p->y;
            if (dx * dx + dy * dy < 34 * 34 && sp2 < 30 * 30) { state = 3; state_t = 0; break; }
        }
    }
    /* hideout: clear heat and respray */
    if (state == 1 && heat > 0) {
        float dx = x - (128 * TS + 12.0f), dy = y - (128 * TS + 12.0f);
        if (dx * dx + dy * dy < 34 * 34) {
            heat = 0; cool = 0; msg("RESPRAY. CLEAN.");
            for (int i = 0; i < NCARS; i++) if (cars[i].flags & 2) cars[i].state = 0;
            if (!onfoot && player_ci >= 0) cars[player_ci].col = (u8)((cars[player_ci].col + 1) & 7);
        }
    }
    /* particles */
    for (int i = 0; i < 96; i++) if (parts[i].life > 0) {
        parts[i].life -= dt; parts[i].x += parts[i].vx * dt; parts[i].y += parts[i].vy * dt;
        parts[i].vx *= (1.0f - 1.5f * dt); parts[i].vy *= (1.0f - 1.5f * dt);
    }
    for (int i = 0; i < 12; i++) if (trs[i].life > 0) trs[i].life -= dt;
    for (int i = 0; i < 8; i++) if (booms[i].t > 0) booms[i].t -= dt;
    if (shake > 0) shake -= dt * 30.0f;
    if (radio_t > 0) radio_t -= dt;
}

static void mission_update(float dt) {
    if (state != 1) return;
    mtimer += dt;
    float x = plx(), y = ply();
    float d1x = m1x - x, d1y = m1y - y, d1 = d1x * d1x + d1y * d1y;
    if (mission == 1) {
        if (mphase == 1 && d1 < 30 * 30) { mphase = 2; m1x = 128 * TS + 12; m1y = 128 * TS + 12; msg("PACKAGE SECURED. GET TO THE HIDEOUT."); }
        else if (mphase == 2 && d1 < 30 * 30) { cash += 500; start_mission(2); }
    } else if (mission == 2) {
        if (mphase == 1) {
            for (int i = 0; i < NCARS; i++) if (!onfoot && player_ci == i && i != 0) {
                mphase = 2; heat = 2.0f; msg("ALARM! LOSE THEM AT THE HIDEOUT.");
            }
        } else if (mphase == 2) {
            float hx = x - (128 * TS + 12.0f), hy = y - (128 * TS + 12.0f);
            if (hx * hx + hy * hy < 34 * 34) { cash += 800; start_mission(3); }
        }
    } else if (mission == 3) {
        if (heat <= 0 && mphase == 1) { cash += 1000; start_mission(4); }
    } else if (mission == 4) {
        if (mphase == 1 && d1 < 32 * 32) { state = 4; state_t = 0; }
    }
}

/* ------------------------------------------------------------
 *  drawing helpers for the new entities
 * ------------------------------------------------------------ */
static void draw_ped(Ped *p) {
    if (p->alive) {
        rbox(p->x, p->y, 3.2f, 2.8f, p->ang, 0.0f, 12.0f, p->col);
        rbox(p->x, p->y, 2.6f, 2.6f, p->ang, 12.0f, 17.0f, 0xFFE0B090);
    } else {
        for (int i = 0; i < 4; i++) rbox(p->px[i], p->py[i], 2.4f, 2.4f, 0, 0.0f, 3.0f, p->col);
    }
}

static void draw_units(void) {
    int stars = (int)heat; if (stars > 6) stars = 6;
    if (stars >= 5) for (int h = 0; h < (stars >= 6 ? 2 : 1); h++) {
        float hx = heli_x[h], hy = heli_y[h];
        rbox(hx, hy, 10.0f, 4.0f, heli_rot * 0.1f, 30.0f, 38.0f, 0xFF30343E);
        float rx = COSF(heli_rot) * 22.0f, ry = SINF(heli_rot) * 22.0f;
        line3(hx - rx, 40.0f, hy - ry, hx + rx, 40.0f, hy + ry, 0xFFB0B8C8);
    }
    if (jetstate) rbox(jetx, jety, 14.0f, 5.0f, 0, 22.0f, 26.0f, 0xFFC8CCD4);
    if (mech_state) {
        rbox(mech_x, mech_y, 7.0f, 8.0f, 0, 16.0f, 34.0f, 0xFF5A5E68);
        rbox(mech_x, mech_y, 3.0f, 3.0f, 0, 0.0f, 16.0f, 0xFF3A3E48);
        float dx = plx() - mech_x, dy = ply() - mech_y, d = SQRTF(dx * dx + dy * dy) + 1.0f;
        line3(mech_x, 30.0f, mech_y, mech_x + dx / d * 18.0f, 30.0f, mech_y + dy / d * 18.0f, 0xFFB0B4BC);
    }
    if (ship_ok) {
        rbox(ship_x, ship_y, 34.0f, 12.0f, 0.3f, 0.0f, 14.0f, 0xFF3A4A5A);
        rbox(ship_x, ship_y, 8.0f, 6.0f, 0.3f, 14.0f, 24.0f, 0xFF8A8E98);
    }
    for (int i = 0; i < 8; i++) if (strikes[i].t > 0) {
        float r = 8.0f + (1.2f - strikes[i].t) * 24.0f;
        float p[12] = { strikes[i].x - r, 0.3f, strikes[i].y, strikes[i].x, 0.3f, strikes[i].y - r,
                        strikes[i].x + r, 0.3f, strikes[i].y, strikes[i].x, 0.3f, strikes[i].y + r };
        poly3(p, 4, 0xFFC02020);
    }
}

/* ------------------------------------------------------------
 *  HUD
 * ------------------------------------------------------------ */
static void ntext_(int x, int y, int v, u32 c, int sc) {
    char b[12]; int n = 0;
    if (v < 0) { b[n++] = '-'; v = -v; }
    char t[12]; int m = 0;
    if (v == 0) t[m++] = '0';
    while (v > 0) { t[m++] = (char)('0' + v % 10); v /= 10; }
    for (int i = 0; i < m; i++) b[n++] = t[m - 1 - i];
    b[n] = 0;
    text(x, y, b, c, sc);
}
static void star5(float cx, float cy, float r, u32 c) {
    float xs[10], ys[10];
    for (int i = 0; i < 10; i++) {
        float a = (float)i * 0.6283185f - 1.5708f;
        float rr = (i & 1) ? r * 0.45f : r;
        xs[i] = cx + COSF(a) * rr; ys[i] = cy + SINF(a) * rr;
    }
    poly(xs, ys, 10, c, 0);
}

static void draw_hud(void) {
    int stars = (int)heat; if (stars > 6) stars = 6; if (stars < 0) stars = 0;
    char line[48];
    /* wanted stars, top right */
    for (int i = 0; i < 6; i++) star5((float)(FW - 24 - i * 20), 20.0f, 7.0f, i < stars ? 0xFFFFD030 : 0xFF30343E);
    /* health + armour bars bottom-left */
    float hp = onfoot ? php : (player_ci >= 0 ? cars[player_ci].hp * 10.0f : 0);
    rect(12, FH - 26, 120, 8, 0xFF20222C);
    rect(12, FH - 26, (int)(hp > 0 ? hp * 1.2f : 0), 8, hp > 40 ? 0xFF40C060 : 0xFFC04040);
    rect(12, FH - 14, 120, 6, 0xFF20222C);
    rect(12, FH - 14, (int)(parmor * 1.2f > 120 ? 120 : parmor * 1.2f), 6, 0xFF5080D0);
    /* cash top-left */
    text(12, 12, "$", 0xFF90E090, 1);
    ntext_(22, 12, cash, 0xFF90E090, 1);
    /* weapon bottom right */
    static const char *WN[4] = { "FIST", "PISTOL", "SHOTGUN", "RPG" };
    text(FW - 110, FH - 26, WN[weapon], 0xFFE0E4EC, 1);
    if (weapon == 2) ntext_(FW - 46, FH - 26, ammo2, 0xFFB8C8E0, 1);
    if (weapon == 3) ntext_(FW - 46, FH - 26, ammo3, 0xFFB8C8E0, 1);
    /* radio / mission line */
    if (radio_t > 0 && radio_msg) text(14, FH - 46, radio_msg, 0xFFFFD070, 1);
    if (state == 1 && mission >= 1 && (mission == 1 || (mission == 2 && mphase == 2) || mission == 4)) {
        float mx, my;
        if (to2d(m1x, 6.0f, m1y, &mx, &my) && mx > 10 && my > 10 && mx < FW - 10 && my < FH - 10) {
            disc(mx, my, 12.0f, 0xFFFFD030); disc(mx, my, 8.0f, 0xFF18181E);
        } else {
            float dx = m1x - plx(), dy = m1y - ply();
            float side = -dx * SINF(cYaw) + dy * COSF(cYaw);
            float fwd = dx * COSF(cYaw) + dy * SINF(cYaw);
            float d = SQRTF(side * side + fwd * fwd) + 1.0f;
            float ax = FW * 0.5f + side / d * (FW * 0.45f);
            float ay = FH * 0.5f - fwd / d * (FH * 0.42f);
            if (ax < 8) ax = 8; if (ax > FW - 8) ax = FW - 8;
            if (ay < 8) ay = 8; if (ay > FH - 8) ay = FH - 8;
            star5(ax, ay, 8.0f, 0xFFFFD030);
        }
    }
    (void)line;
}

/* ------------------------------------------------------------
 *  world rendering (kept from the first pass)
 * ------------------------------------------------------------ */
static void draw_world(void) {
    draw_sky();
    float px_ = plx(), py_ = ply();
    int ptx = (int)(px_ / TS), pty = (int)(py_ / TS);
    const int R = 12;
    for (int gy = pty - R; gy <= pty + R; gy++) {
        for (int gx = ptx - R; gx <= ptx + R; gx++) {
            int ddx = gx - ptx, ddy = gy - pty;
            if (ddx * ddx + ddy * ddy > R * R) continue;
            u8 t = tile_at(gx, gy);
            u32 c;
            switch (t) {
            case T_ROAD: c = 0xFF191A22; break;
            case T_WALK: c = 0xFF3A3B48; break;
            case T_GRASS: c = 0xFF16321F; break;
            case T_WATER: c = 0xFF10283C; break;
            case T_FLOOR: case T_FURN: case T_DOOR: c = 0xFF2A2A32; break;
            case T_RUBBLE: c = 0xFF2A2A2E; break;
            default: c = 0xFF2E3038; break;
            }
            q3((float)(gx * TS), (float)(gy * TS), (float)((gx + 1) * TS), (float)((gy + 1) * TS), 0.0f, c);
            if (t == T_ROAD) {
                if (((gx + 2) % 10) == 1 && ((gy & 1) == 0))
                    q3((float)(gx * TS + 10), (float)(gy * TS + 4), (float)(gx * TS + 14), (float)(gy * TS + 20), 0.2f, 0xFF6A6A2A);
                if (((gy + 2) % 10) == 1 && ((gx & 1) == 0))
                    q3((float)(gx * TS + 4), (float)(gy * TS + 10), (float)(gx * TS + 20), (float)(gy * TS + 14), 0.2f, 0xFF6A6A2A);
            } else if (t == T_TREE) {
                rbox((float)(gx * TS + 12), (float)(gy * TS + 12), 5.0f, 5.0f, 0, 0.0f, 16.0f, 0xFF1A4A26);
                rbox((float)(gx * TS + 12), (float)(gy * TS + 12), 2.0f, 2.0f, 0, 0.0f, 5.0f, 0xFF3A2A1A);
            }
        }
    }
    /* buildings: 6x6 tile footprints on the 10-tile block grid */
    int pbx = (ptx + 2) / 10, pby = (pty + 2) / 10;
    for (int by = pby - 1; by <= pby + 1; by++) {
        for (int bx = pbx - 1; bx <= pbx + 1; bx++) {
            int g0x = bx * 10 + 1, g0y = by * 10 + 1;
            u8 tt = tile_at(g0x, g0y);
            if (tt != T_BRICK && tt != T_CONC && tt != T_GLASS && tt != T_WOOD) continue;
            u32 bh = hash2(bx * 17 + 3, by * 31 + 7);
            float h = 26.0f + (float)((bh >> 12) % 5) * 16.0f;
            u32 wc = tt == T_BRICK ? 0xFF7A3A32 : tt == T_CONC ? 0xFF565A66 : tt == T_GLASS ? 0xFF2E5A7A : 0xFF6A4A2A;
            u32 rc = 0xFF23252F;
            box3((float)(g0x * TS), (float)(g0y * TS), (float)((g0x + 6) * TS), (float)((g0y + 6) * TS), 0.0f, h, wc, rc);
            /* lit roof block */
            box3((float)(g0x * TS + 20), (float)(g0y * TS + 20), (float)((g0x + 6) * TS - 20), (float)((g0y + 6) * TS - 20), h, h + 6.0f, 0xFF2C2E3A, 0xFF3A3C4A);
        }
    }
    /* interior furniture as low boxes (only if standing inside the building) - skip */
}

static void game_init(void) {
    trig_init();
    memset(gen, 0, sizeof gen);
    reset_game();
    for (int i = 0; i < 16; i++) picks[i].on = 0;
    car_spawn(0, 0, 128 * TS + 12.0f, 128 * TS + 12.0f, 0.0f, 1);
    player_ci = 0; onfoot = 0;
    ship_x = 185 * TS + 12.0f; ship_y = 128 * TS + 12.0f; ship_ok = 1;
    for (int gy = 0; gy < 40; gy++) for (int gx = 0; gx < 40; gx++) ensure_tile(100 + gx, 100 + gy);
    camx = cars[0].x - FW * 0.5f; camy = cars[0].y - FH * 0.5f;
    state = 0;
}

static void draw_particles(void) {
    for (int i = 0; i < 96; i++) if (parts[i].life > 0) {
        float sx, sy;
        if (to2d(parts[i].x, 4.0f, parts[i].y, &sx, &sy))
            disc(sx, sy, parts[i].life > 0.3f ? 2.5f : 1.5f, parts[i].col);
    }
    for (int i = 0; i < 12; i++) if (trs[i].life > 0) {
        float ax, ay, bx, by;
        if (to2d(trs[i].x0, 7.0f, trs[i].y0, &ax, &ay) && to2d(trs[i].x1, 7.0f, trs[i].y1, &bx, &by))
            line(ax, ay, bx, by, 0xFFFFF0A0);
    }
    for (int i = 0; i < 8; i++) if (booms[i].t > 0) {
        float sx, sy;
        if (to2d(booms[i].x, 4.0f, booms[i].y, &sx, &sy)) {
            float k = booms[i].t / 0.35f;
            disc(sx, sy, 18.0f * (1.2f - k), 0xFFFFA030);
            disc(sx, sy, 9.0f * (0.6f - k * 0.5f), 0xFFFFF0C0);
        }
    }
    for (int i = 0; i < 8; i++) if (rockets[i].life > 0) {
        float sx, sy;
        if (to2d(rockets[i].x, 6.0f, rockets[i].y, &sx, &sy)) disc(sx, sy, 3.0f, 0xFFE0E0E0);
    }
    for (int i = 0; i < 16; i++) if (picks[i].on) {
        static const u32 PC[5] = { 0xFFD0A030, 0xFFD05050, 0xFF50C060, 0xFF5080D0, 0xFF90E090 };
        rbox(picks[i].x, picks[i].y, 5.0f, 5.0f, 0, 2.0f, 10.0f, PC[picks[i].type]);
    }
}

static void draw_player_onfoot(void) {
    if (!onfoot) return;
    rbox(ppx, ppy, 3.5f, 3.0f, pang, 0.0f, 13.0f, 0xFF30C0D0);
    rbox(ppx, ppy, 2.8f, 2.8f, pang, 13.0f, 18.0f, 0xFFE8F0F8);
}

static void big_center(const char *s, int y, u32 c, int sc) {
    int len = (int)slen(s);
    text(FW / 2 - len * 2 * sc, y, s, c, sc);
}

static void overlay(void) {
    if (state == 0) {
        rect(0, 0, FW, FH, 0xFF080A10);
        big_center("GRAND THEFT SIMPLE 6", 150, 0xFFFFD030, 4);
        big_center("A NEON CITY. ONE NIGHT.", 230, 0xFFB8C8E0, 1);
        big_center("WASD DRIVE  E ENTER/EXIT  SPACE FIRE/HANDBRAKE", 280, 0xFF90A0B8, 1);
        big_center("TAB WEAPON  P PAUSE  J FIRE", 300, 0xFF90A0B8, 1);
        big_center("PRESS ENTER", 360, 0xFFFFFFFF, 2);
    } else if (state == 2) {
        rect(0, 0, FW, FH, 0xFF200808);
        big_center("WASTED", 200, 0xFFFF4040, 6);
    } else if (state == 3) {
        rect(0, 0, FW, FH, 0xFF081020);
        big_center("BUSTED", 200, 0xFF80A0FF, 6);
    } else if (state == 4) {
        rect(0, 0, FW, FH, 0xFF081808);
        big_center("YOU GOT OUT.", 180, 0xFF90E090, 5);
        big_center("THE CITY KEEPS HUMMING.", 250, 0xFFB8C8E0, 2);
        big_center("PRESS ENTER", 340, 0xFFFFFFFF, 2);
    } else if (state == 5) {
        big_center("PAUSED", 220, 0xFFFFFFFF, 4);
    }
}

static void respawn(void) {
    heat = 0; cool = 0; php = 100; parmor = 0;
    for (int i = 0; i < NCARS; i++) if (cars[i].state && (cars[i].flags & 2)) cars[i].state = 0;
    for (int i = 1; i < NCARS; i++) if (!cars[i].state) { car_spawn(i, 0, 128 * TS + 12, 128 * TS + 12, 0, 1); player_ci = i; break; }
    if (player_ci < 0 || !cars[player_ci].state) { car_spawn(0, 0, 128 * TS + 12, 128 * TS + 12, 0, 1); player_ci = 0; }
    onfoot = 0;
    state = 1; state_t = 0;
}

#ifndef LR_HOST
static void dbg3(int a, int b, int c) {
    char buf[40]; int n = 0;
    buf[n++] = 'g'; buf[n++] = 't'; buf[n++] = 's'; buf[n++] = '6'; buf[n++] = ':';
    int v[3] = {a, b, c};
    for (int k = 0; k < 3; k++) {
        buf[n++] = ' ';
        int x = v[k]; if (x < 0) { buf[n++] = '-'; x = -x; }
        char t[8]; int m = 0;
        if (x == 0) t[m++] = '0';
        while (x) { t[m++] = (char)('0' + x % 10); x /= 10; }
        while (m) buf[n++] = t[--m];
    }
    buf[n++] = 10;
    swrite(2, buf, n);
}
#endif
static void game_frame(float dt) {
    T_MS += (int)(dt * 1000.0f);
#ifndef LR_HOST
    if (--dbg_t <= 0) { dbg_t = 60; dbg3(state, mission, (int)(heat * 10)); }
#endif

    if (state == 1) {
        player_update(dt);
        entities_update(dt);
        units_update(dt);
        mission_update(dt);
        if (key_hit[25]) state = 5;
        if (key_hit[19]) { state = 0; }
    } else if (state == 5) {
        if (key_hit[25]) state = 1;
    } else if (state == 0) {
        if (key_hit[28]) { reset_game(); state = 1; start_mission(1); php = 100; parmor = 0; cash = 0; }
    } else if (state == 2 || state == 3) {
        state_t += dt;
        if (state_t > 2.2f) respawn();
    } else if (state == 4) {
        if (key_hit[28]) state = 0;
    }
    /* 3D camera: chase view behind the player */
    {
        float px = plx(), py = ply();
        float yaw = onfoot ? 0.0f : (player_ci >= 0 ? cars[player_ci].ang : 0.0f);
        static float smyaw = 0.0f;
        if (onfoot) yaw = smyaw;
        float dy = yaw - smyaw;
        while (dy > 3.14159f) dy -= 6.28318f;
        while (dy < -3.14159f) dy += 6.28318f;
        float k = dt * 4.0f; if (k > 1.0f) k = 1.0f;
        smyaw += dy * k;
        cYaw = smyaw;
        cPitch = 0.46f;
        cX = px - COSF(cYaw) * 150.0f;
        cY = 120.0f;
        cZ = py - SINF(cYaw) * 150.0f;
        if (shake > 0) { cX += COSF(shake * 3.0f) * shake; cZ += SINF(shake * 4.0f) * shake; }
        cam_setup();
        camx = 0; camy = 0;
    }
    if (state == 0 || state == 4) { rect(0, 0, FW, FH, 0xFF080A10); overlay(); }
    else {
        draw_world();
        draw_particles();
        for (int i = 0; i < NPED; i++)
            if (peds[i].alive || (peds[i].px[0] != 0 || peds[i].py[0] != 0)) draw_ped(&peds[i]);
        for (int i = 0; i < NCARS; i++) if (cars[i].state) draw_car(&cars[i]);
        draw_units();
        draw_player_onfoot();
        draw_hud();
        if (state != 1) overlay();
    }
    for (int i = 0; i < 128; i++) key_hit[i] = 0;
}

/* ------------------------------------------------------------
 *  entry
 * ------------------------------------------------------------ */
#ifdef LR_HOST
static void host_dump(const char *prefix, int frame) {
    char name[256];
    snprintf(name, sizeof name, "%s%03d.ppm", prefix, frame);
    FILE *f = fopen(name, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", FW, FH);
    for (int i = 0; i < FW * FH; i++) {
        u32 c = ((u32 *)FB)[i];
        fputc((int)((c >> 16) & 255), f); fputc((int)((c >> 8) & 255), f); fputc((int)(c & 255), f);
    }
    fclose(f);
}
int main(int argc, char **argv) {
    int frames = argc > 1 ? atoi(argv[1]) : 120;
    const char *pre = argc > 2 ? argv[2] : "frame";
    FB = (unsigned char *)calloc(1, FW * FH * 4);
    game_init();
    for (int f = 0; f < frames; f++) {
        if (f == 10) key_hit[28] = 1;         /* enter: title -> play */
        if (f == 30) key_down[17] = 1;        /* throttle */
        if (f == 90) key_down[32] = 1;        /* steer */
        if (f == 150) { key_down[32] = 0; key_down[30] = 1; }
        if (f == 200) key_hit[15] = 1;        /* tab: weapon */
        if (f == 230) key_hit[36] = 1;        /* fire */
        game_frame(1.0f / 60.0f);
        if (f % 30 == 0 || f == frames - 1) host_dump(pre, f);
    }
    printf("done, state=%d mission=%d heat=%.1f cash=%d\n", state, mission, (double)heat, cash);
    return 0;
}
#else
/* the window-server connection and frame loop (unchanged from the probe) */
static int wmfd = -1;
static char rxbuf[2048]; static int rxlen;
static void setkey(int code, int down) {
    if (code < 0 || code >= 128) return;
    if (down && !key_down[code]) key_hit[code] = 1;
    key_down[code] = (u8)down;
}
static void handle_line(char *l) {
    if (l[0] == 'K' && l[1] == 'E' && l[2] == 'Y') {
        const char *p = l + 4; int a = 0, c = 0;
        while (*p == ' ') p++; while (*p >= '0' && *p <= '9') { a = a * 10 + (*p - '0'); p++; }
        while (*p == ' ') p++; while (*p >= '0' && *p <= '9') { p++; }
        while (*p == ' ') p++; while (*p >= '0' && *p <= '9') { c = c * 10 + (*p - '0'); p++; }
        setkey(a, c);
    } else if (l[0] == 'M' && l[1] == 'O' && l[2] == 'U') {
        const char *p = l + 6; int v[3] = {0, 0, 0};
        for (int k = 0; k < 3; k++) { while (*p == ' ') p++; while (*p >= '0' && *p <= '9') { v[k] = v[k] * 10 + (*p - '0'); p++; } }
        mouse_x = v[0]; mouse_y = v[1]; mouse_btn = v[2];
    } else if (l[0] == 'C' && l[1] == 'L') {
        s_exit(0);
    }
}
static void poll_net(void) {
    for (;;) {
        long n = sread(wmfd, rxbuf + rxlen, sizeof rxbuf - 1 - rxlen);
        if (n <= 0) break;
        rxlen += (int)n;
        if (rxlen >= (int)sizeof rxbuf - 2) break;
    }
    rxbuf[rxlen] = 0;
    int start = 0;
    for (int i = 0; i < rxlen; i++) {
        if (rxbuf[i] == '\n') {
            rxbuf[i] = 0;
            handle_line(rxbuf + start);
            start = i + 1;
        }
    }
    if (start > 0) { memmove_(rxbuf, rxbuf + start, (unsigned long)(rxlen - start)); rxlen -= start; }
}
__attribute__((used)) int gstart(void) {
    trig_init();
    wmfd = ssocket();
    struct { u16 fam; char path[108]; } sa;
    memset(&sa, 0, sizeof sa);
    sa.fam = 1;
    const char *pth = "/run/mystic/wm.sock";
    for (int i = 0; pth[i]; i++) sa.path[i] = pth[i];
    if (sconnect(wmfd, &sa, 110) < 0) return 1;
    char msg[64] = "HELLO gts6 640 480 Grand Theft Simple 6\n";
    swrite(wmfd, msg, slen(msg));
    char line[256]; int n = 0;
    while (n < 250) {
        char ch;
        if (sread(wmfd, &ch, 1) != 1) break;
        line[n++] = ch;
        if (ch == '\n') break;
    }
    line[n] = 0;
    int k = 0; while (line[k] && line[k] != ' ') k++; k++;
    char shm[128]; int si = 0;
    while (line[k] && line[k] != ' ' && si < 126) shm[si++] = line[k++];
    shm[si] = 0;
    int stride = 0, maxh = 0;
    while (line[k] == ' ') k++;
    while (line[k] >= '0' && line[k] <= '9') { stride = stride * 10 + (line[k++] - '0'); }
    while (line[k] == ' ') k++;
    while (line[k] >= '0' && line[k] <= '9') { k++; }
    while (line[k] == ' ') k++;
    while (line[k] >= '0' && line[k] <= '9') { maxh = maxh * 10 + (line[k++] - '0'); }
    FSTRIDE = stride ? stride : 640;
    int fdu = sopen(shm, 2);
    if (fdu < 0) return 2;
    FB = (unsigned char *)smmap((long)FSTRIDE * (maxh ? maxh : 480) * 4, fdu);
    sclose(fdu);
    sfcntl(wmfd, 3, 0); sfcntl(wmfd, 4, 0x800);
    game_init();
    long last = now_ms();
    for (;;) {
        poll_net();
        long t = now_ms();
        float dt = (float)(t - last) / 1000.0f;
        if (dt > 0.05f) dt = 0.05f;
        if (dt <= 0) dt = 0.001f;
        last = t;
        game_frame(dt);
        swrite(wmfd, "FRAME\n", 6);
        long spent = now_ms() - t;
        if (spent < 16) { long sl = 16 - spent; struct { i64 s; long ns; } ts = { sl / 1000, (sl % 1000) * 1000000L }; sc(35, (long)&ts, 0, 0, 0, 0, 0); }
    }
}
__attribute__((naked, noreturn)) void _start(void) {
    __asm__ volatile("xor %rbp, %rbp; and $-16, %rsp; call gstart");
}
#endif
