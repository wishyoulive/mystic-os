/* GRAND THEFT SIMPLE 6 - fixed-point top-down crime game, no libc. */
typedef unsigned int u32; typedef unsigned short u16; typedef unsigned char u8;
typedef long long i64; typedef long long F;
#define ONE 65536L
#define Q(x) ((F)((x) * 65536.0))
#define MUL(a,b) (((a) * (b)) >> 16)
#define SQ(x) (Q((x)*(x)) * ONE)
#ifdef LR_HOST
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned char *FB; static int FSTRIDE = 640, FW = 640, FH = 480;
static unsigned long slen(const char *s) { const char *p = s; while (*p) p++; return (unsigned long)(p - s); }
static void __attribute__((unused)) s_exit(int c) { exit(c); }
#else
static inline long sc(long n, long a, long b, long c, long d, long e, long f) {
    long r; register long r10 __asm__("r10") = d; register long r8 __asm__("r8") = e; register long r9 __asm__("r9") = f;
    __asm__ volatile("syscall" : "=a"(r) : "a"(n), "D"(a), "S"(b), "d"(c), "r"(r10), "r"(r8), "r"(r9) : "rcx", "r11", "memory");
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
void *memset(void *d, int c, unsigned long n) { unsigned char *p = d; while (n--) *p++ = (unsigned char)c; return d; }
void *memcpy(void *d, const void *s, unsigned long n) { unsigned char *p = d; const unsigned char *q = s; while (n--) *p++ = *q++; return d; }
static unsigned long slen(const char *s) { const char *p = s; while (*p) p++; return (unsigned long)(p - s); }
static void memmove_(void *d, const void *s, unsigned long n) {
    unsigned char *a = d; const unsigned char *b = s;
    if (a < b) { while (n--) *a++ = *b++; } else { a += n; b += n; while (n--) *--a = *--b; }
}
static long now_ms(void) { struct { i64 s; long ns; } ts; sc(228, 1, (long)&ts, 0, 0, 0, 0); return ts.s * 1000 + ts.ns / 1000000; }
static unsigned char *FB; static int FSTRIDE = 640, FW = 640, FH = 480;
#endif
static int SIN[256], COS[256];
static void trig_init(void) {
    F s = 0, c = ONE;
    for (int i = 0; i < 256; i++) {
        SIN[i] = (int)s; COS[i] = (int)c;
        F ns = (s * 65516 + c * 1608) >> 16;
        c = (c * 65516 - s * 1608) >> 16; s = ns;
    }
}
#define SF(a) (SIN[(((int)((a) >> 16)) & 255)])
#define CF(a) (COS[(((int)((a) >> 16)) & 255)])
static F isqrt(F v) { double d = (double)v; __asm__("sqrtsd %1,%0" : "=x"(d) : "x"(d)); return (F)d; }
static int near(F ax, F ay, F bx, F by, F r) { F dx = ax - bx, dy = ay - by; return dx * dx + dy * dy < r * r; }
static F dist(F ax, F ay, F bx, F by) { F dx = ax - bx, dy = ay - by; return isqrt(dx * dx + dy * dy); }
static F angh(u32 h) { return (F)(h & 255) << 16; }
static F rat(F a, F b) { return b ? (a << 16) / b : 0; }
static inline void px(int x, int y, u32 c) {
    if ((unsigned)x < (unsigned)FW && (unsigned)y < (unsigned)FH) ((u32 *)FB)[y * FSTRIDE + x] = c;
}
static void rect(int x, int y, int w, int h, u32 c) {
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w > FW ? FW : x + w, y1 = y + h > FH ? FH : y + h;
    for (int yy = y0; yy < y1; yy++) { u32 *p = (u32 *)FB + yy * FSTRIDE + x0; for (int xx = x0; xx < x1; xx++) *p++ = c; }
}
static void line(F x0, F y0, F x1, F y1, u32 c) {
    int a = (int)(x0 >> 16), b = (int)(y0 >> 16), e = (int)(x1 >> 16), f = (int)(y1 >> 16);
    int dx = e > a ? e - a : a - e, sx = a < e ? 1 : -1;
    int dy = f > b ? b - f : f - b, sy = b < f ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        px(a, b, c);
        if (a == e && b == f) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; a += sx; }
        if (e2 <= dx) { err += dx; b += sy; }
    }
}
static void disc(F cx, F cy, F r, u32 c) {
    int x0 = (int)(cx >> 16), y0 = (int)(cy >> 16), rr = (int)(r >> 16);
    if (rr < 1) rr = 1;
    for (int y = -rr; y <= rr; y++) {
        int w = (int)isqrt((F)rr * rr - (F)y * y);
        for (int x = -w; x <= w; x++) px(x0 + x, y0 + y, c);
    }
}
static void poly(const F *xs, const F *ys, int n, u32 c) {
    F miny = ys[0], maxy = miny;
    for (int i = 1; i < n; i++) { if (ys[i] < miny) miny = ys[i]; if (ys[i] > maxy) maxy = ys[i]; }
    int y0 = (int)(miny >> 16), y1 = (int)(maxy >> 16) + 1;
    if (y0 < 0) y0 = 0; if (y1 >= FH) y1 = FH - 1;
    F cx[24];
    for (int y = y0; y <= y1; y++) {
        F sy = ((F)y << 16) + 32768; int k = 0;
        for (int i = 0; i < n; i++) {
            int j = (i + 1) % n; F ya = ys[i], yb = ys[j];
            if ((ya <= sy && yb > sy) || (yb <= sy && ya > sy))
                cx[k++] = xs[i] + (sy - ya) * (xs[j] - xs[i]) / (yb - ya);
        }
        for (int a = 1; a < k; a++) {
            F t = cx[a]; int b = a - 1;
            while (b >= 0 && cx[b] > t) { cx[b + 1] = cx[b]; b--; }
            cx[b + 1] = t;
        }
        for (int a = 0; a + 1 < k; a += 2) {
            int xa = (int)((cx[a] + 32768) >> 16), xb = (int)(cx[a + 1] >> 16);
            if (xa < 0) xa = 0; if (xb >= FW) xb = FW - 1;
            for (int x = xa; x <= xb; x++) ((u32 *)FB)[y * FSTRIDE + x] = c;
        }
    }
}
static const char FONTC[] = " !$%'()+,-./0123456789:?ABCDEFGHIJKLMNOPQRSTUVWXYZ";
static const u16 FONTV[] = {0,9346,15518,21157,9216,10530,8778,1488,20,448,2,4772,31599,11415,25255,29391,23497,31118,14831,29330,31727,31694,1040,25218,11245,27566,14627,27502,31143,31140,14699,23533,29847,4714,23469,18727,24557,24573,31599,27556,31609,27565,14478,29842,23407,23402,23549,23213,23186,29351};
static void text(int x, int y, const char *s, u32 c, int sc) {
    for (; *s; s++, x += 4 * sc) {
        char ch = *s;
        int i = 0; while (FONTC[i] && FONTC[i] != ch) i++;
        if (!FONTC[i]) i = 0;
        u16 v = FONTV[i];
        for (int r = 0; r < 5; r++) for (int b = 0; b < 3; b++)
            if (v & (1u << (14 - (r * 3 + b)))) rect(x + b * sc, y + r * sc, sc, sc, c);
    }
}
static void ntext_(int x, int y, int v, u32 c, int sc) {
    char b[12]; int n = 0;
    char t[12]; int m = 0;
    if (v == 0) t[m++] = '0';
    while (v > 0) { t[m++] = (char)('0' + v % 10); v /= 10; }
    for (int i = 0; i < m; i++) b[n++] = t[m - 1 - i];
    b[n] = 0; text(x, y, b, c, sc);
}
static void big_center(const char *s, int y, u32 c, int sc) {
    text(FW / 2 - (int)slen(s) * 2 * sc, y, s, c, sc);
}
#define TS 24
#define CH 16
#define WS 256
#define WB (WS / CH)
#define HC (Q(128 * TS + 12))
enum { T_ROAD = 0, T_WALK, T_GRASS, T_FLOOR, T_WATER, T_GLASS, T_WOOD, T_BRICK, T_CONC, T_DOOR, T_RUBBLE, T_FURN, T_TREE, T_ROOF, T_COUNT };
enum { M_GLASS = 1, M_WOOD = 4, M_BRICK = 9, M_CONC = 16, M_FURN = 3 };
static u8 tiles[WS * WS], dmg[WS * WS], gen[WB * WB];
static const u32 TCOL[T_COUNT] = { 0xFF191A22, 0xFF393A46, 0xFF152E1D, 0xFF20222C, 0xFF10283C, 0xFF2E4E66, 0xFF5A3A22, 0xFF6A3030, 0xFF4A4A52, 0xFF7A5A2A, 0xFF2A2A2E, 0xFF20222C, 0xFF152E1D, 0xFF20222C };
static const u8 MAT[T_COUNT] = { 0,0,0,0,0,M_GLASS,M_WOOD,M_BRICK,M_CONC,0,0,M_FURN,0,0 };
static u32 hash2(int a, int b) {
    u32 h = (u32)a * 0x9E3779B1u ^ (u32)b * 0x85EBCA6Bu;
    h ^= h >> 15; h *= 0x2545F491u; h ^= h >> 13; h *= 0x9E3779B1u; h ^= h >> 16; return h;
}
static u8 tile_raw(int gx, int gy) { if (gx < 0 || gy < 0 || gx >= WS || gy >= WS) return T_WATER; return tiles[gy * WS + gx]; }
static int solid(int t) { return t >= T_WATER && t <= T_CONC; }
static int tile_solid(int gx, int gy) { return solid(tile_raw(gx, gy)); }
static int is_road(int gx, int gy) { return (((gx + 2) % 10) < 2) || (((gy + 2) % 10) < 2); }
static void gen_chunk(int cx, int cy) {
    for (int j = 0; j < CH; j++) for (int i = 0; i < CH; i++) {
        int gx = cx * CH + i, gy = cy * CH + j, dx = gx - 128, dy = gy - 128, d2 = dx * dx + dy * dy;
        u8 t;
        int lx = (gx + 2) % 10, ly = (gy + 2) % 10;
        if (d2 > 55 * 55) t = T_WATER;
        else if (d2 > 50 * 50 || is_road(gx, gy)) t = d2 > 50 * 50 ? T_GRASS : T_ROAD;
        else if (lx == 2 || lx == 9 || ly == 2 || ly == 9) t = T_WALK;
        else if ((unsigned)(lx - 3) < 6 && (unsigned)(ly - 3) < 6) {
            int bx = (gx + 2) / 10, by = (gy + 2) / 10; u32 bh = hash2(bx * 17 + 3, by * 31 + 7);
            int blx = lx - 3, bly = ly - 3;
            if (!blx || !bly || blx == 5 || bly == 5) {
                int side = bh & 3, dp = 1 + (int)((bh >> 4) % 4);
                int door = side < 2 ? (blx == dp && bly == side * 5) : (bly == dp && blx == (side == 2 ? 0 : 5));
                if (door) t = T_DOOR;
                else { u32 m = (bh >> 8) % 10; t = m < 3 ? T_GLASS : m < 5 ? T_WOOD : m < 8 ? T_BRICK : T_CONC; }
            } else t = T_FLOOR;
        } else t = T_GRASS;
        tiles[gy * WS + gx] = t; dmg[gy * WS + gx] = 0;
    }
    gen[cy * WB + cx] = 1;
}
static void ensure_tile(int gx, int gy) {
    if (gx < 0 || gy < 0 || gx >= WS || gy >= WS) return;
    int cx = gx / CH, cy = gy / CH; if (!gen[cy * WB + cx]) gen_chunk(cx, cy);
}
static u8 tile_at(int gx, int gy) {
    if (gx < 0 || gy < 0 || gx >= WS || gy >= WS) return T_WATER;
    ensure_tile(gx, gy); return tiles[gy * WS + gx];
}
static int txy(F p) { return (int)((p >> 16) / TS); }
static u8 key_down[128], key_hit[128];
#define NCARS 16
#define NP 12
typedef struct {
    F x, y, ang, vx, vy, steer;
    F px[NP], py[NP], ox[NP], oy[NP], rx[NP], ry[NP];
    F w, l, hp; u8 kind, col, flags, state; F t1;
} Car;
static Car cars[NCARS];
static F camx, camy; static int player_ci = -1;
static const u8 PROF[5][6] = {
    { 141, 235, 255, 255, 241, 159 }, { 184, 243, 255, 255, 243, 200 },
    { 235, 255, 255, 255, 255, 225 }, { 184, 243, 255, 255, 243, 200 },
    { 243, 255, 255, 255, 255, 230 }
};
static const u8 DIM[5][2] = { {30,14},{30,14},{34,16},{30,14},{36,17} };
static const u32 CARCOL[8] = { 0xFF2A7FA8, 0xFF3A9F6A, 0xFFC8A03C, 0xFF9A3A9A, 0xFFD04A3A, 0xFF4A6AA8, 0xFF7A8A2A, 0xFFB8B8C8 };
static void car_place(Car *c, F x, F y, F ang) {
    c->x = x; c->y = y; c->ang = ang; c->vx = c->vy = 0; c->steer = 0;
    F l = c->l, w = c->w, ca = CF(ang), sa = SF(ang);
    for (int i = 0; i < NP; i++) {
        int st = i < 6 ? i : 11 - i;
        F lx = -l / 2 + l * st / 5;
        F ly = (i < 6 ? -1 : 1) * ((w * PROF[c->kind][st]) >> 9);
        c->rx[i] = lx; c->ry[i] = ly;
        c->px[i] = x + MUL(lx, ca) - MUL(ly, sa);
        c->py[i] = y + MUL(lx, sa) + MUL(ly, ca);
        c->ox[i] = c->px[i]; c->oy[i] = c->py[i];
    }
}
static void car_spawn(int i, u8 kind, F x, F y, F ang, u8 flags) {
    Car *c = &cars[i]; memset(c, 0, sizeof *c);
    c->kind = kind; c->flags = flags; c->state = 1;
    c->l = (F)DIM[kind][0] << 16; c->w = (F)DIM[kind][1] << 16; c->hp = Q(10);
    c->col = (u8)(hash2((int)(x >> 16), (int)(y >> 16)) % 8);
    car_place(c, x, y, ang);
}
static void car_soft_step(Car *c, int k) {
    F ca = CF(c->ang), sa = SF(c->ang);
    for (int i = 0; i < NP; i++) {
        F tx = c->x + MUL(c->rx[i], ca) - MUL(c->ry[i], sa);
        F ty = c->y + MUL(c->rx[i], sa) + MUL(c->ry[i], ca);
        F vx = ((c->px[i] - c->ox[i]) * 205) >> 8;
        F vy = ((c->py[i] - c->oy[i]) * 205) >> 8;
        c->ox[i] = c->px[i]; c->oy[i] = c->py[i];
        c->px[i] += vx + (((tx - c->px[i]) * k) >> 8);
        c->py[i] += vy + (((ty - c->py[i]) * k) >> 8);
    }
}
static void car_dent(Car *c, F wx, F wy, F s) {
    F ca = CF(c->ang), sa = SF(c->ang);
    for (int i = 0; i < NP; i++) {
        F dx = c->px[i] - wx, dy = c->py[i] - wy;
        if (dx * dx + dy * dy < SQ(26)) {
            c->ox[i] -= MUL(dx, s); c->oy[i] -= MUL(dy, s);
            F lx = MUL(c->px[i] - c->x, ca) + MUL(c->py[i] - c->y, sa);
            F ly = -MUL(c->px[i] - c->x, sa) + MUL(c->py[i] - c->y, ca);
            c->rx[i] += ((lx - c->rx[i]) * 154) >> 8;
            c->ry[i] += ((ly - c->ry[i]) * 154) >> 8;
        }
    }
}
static void hurt_tile(int gx, int gy, int d) {
    if (gx < 0 || gy < 0 || gx >= WS || gy >= WS) return;
    int idx = gy * WS + gx; u8 lim = MAT[tiles[idx]];
    if (!lim) return;
    int nv = dmg[idx] + d;
    if (nv >= lim) { tiles[idx] = T_RUBBLE; dmg[idx] = 0; } else dmg[idx] = (u8)nv;
}
static void car_collide_tiles(Car *c) {
    for (int i = 0; i < NP; i++) {
        int gx = txy(c->px[i]), gy = txy(c->py[i]);
        if (!solid(tile_at(gx, gy))) continue;
        F x0 = (F)gx * TS << 16, y0 = (F)gy * TS << 16, px_ = c->px[i], py_ = c->py[i];
        F dl = px_ - x0, dr = x0 + Q(TS) - px_, du = py_ - y0, dd = y0 + Q(TS) - py_;
        int nx = 0, ny = 0; F m;
        if (dl < dr) { m = dl; nx = -1; } else { m = dr; nx = 1; }
        if (du < m) { m = du; ny = -1; nx = 0; } else if (dd < m) { m = dd; ny = 1; nx = 0; }
        c->x += nx * ((m + 32768) >> 1); c->y += ny * ((m + 32768) >> 1);
        F vn = nx ? nx * c->vx : ny * c->vy;
        if (vn < 0) {
            F imp = -vn;
            c->vx -= nx * vn * 12 / 10; c->vy -= ny * vn * 12 / 10;
            if (imp > Q(40)) {
                F ip = imp >> 16;
                hurt_tile(gx, gy, (int)(ip * 3 / 100));
                car_dent(c, px_, py_, ip * 131);
                c->x -= nx * ip * 131; c->y -= ny * ip * 131;
            }
        }
        car_soft_step(c, 128);
        break;
    }
}
static void car_update(Car *c, F dt, F thr, F steer, int hand) {
    F ca = CF(c->ang), sa = SF(c->ang);
    F vf = MUL(c->vx, ca) + MUL(c->vy, sa), vl = -MUL(c->vx, sa) + MUL(c->vy, ca);
    F accel = c->kind == 2 ? Q(300) : c->kind == 4 ? Q(260) : Q(380);
    F vmax = c->kind == 2 ? Q(430) : c->kind == 4 ? Q(380) : Q(520);
    if (thr > 0) vf += MUL(accel, MUL(thr, dt));
    else if (thr < 0) {
        if (vf > Q(10)) vf -= dt * 700;
        else vf -= MUL(accel, dt) / 2;
        F lim = -vmax * 4 / 10; if (vf < lim) vf = lim;
    }
    if (vf > vmax) vf = vmax;
    vf -= MUL(vf, dt) * 6 / 10;
    F sp = vf < 0 ? -vf : vf;
    F turn = steer * 98 * dt >> 16;
    turn = turn * sp / (sp + Q(160));
    if (vf < 0) turn = -turn;
    c->ang += turn;
    ca = CF(c->ang); sa = SF(c->ang);
    F grip = hand ? 9 : 55;
    vl -= (vl * dt >> 16) * grip / 10;
    c->vx = MUL(ca, vf) - MUL(sa, vl);
    c->vy = MUL(sa, vf) + MUL(ca, vl);
    c->x += MUL(c->vx, dt); c->y += MUL(c->vy, dt);
    c->steer = steer;
}
static void draw_car(Car *c) {
    F xs[NP], ys[NP];
    for (int i = 0; i < NP; i++) { xs[i] = c->px[i] - camx; ys[i] = c->py[i] - camy; }
    disc(c->x - camx, c->y - camy, c->l / 2, 0xFF0A0C12);
    u32 col = c->kind == 3 ? 0xFFE8E8F0 : CARCOL[c->col & 7];
    if (c->hp < Q(4)) col = 0xFF6A6A70;
    poly(xs, ys, NP, col);
    if (c->kind == 3) disc(c->x - camx, c->y - camy, Q(4), 0xFF203048);
}
static int T_MS;
typedef struct { F x, y, t; } Strike;
typedef struct { F x, y; u8 type, on; } Pick;
typedef struct { F x, y, vx, vy, life; } Rocket;
static struct { Rocket rockets[8]; Strike strikes[8]; Pick picks[16]; } fx;
#define rockets fx.rockets
#define booms fx.booms
#define strikes fx.strikes
#define picks fx.picks
static F shake;
#define NPED 20
typedef struct { F x, y, vx, vy, ang; u8 alive; u32 col; F px[4], py[4], ox[4], oy[4]; } Ped;
static Ped peds[NPED];
static const u8 LNK[4][2] = { {0,1},{0,2},{1,3},{2,3} };
static void ped_ragdoll(Ped *p, F ix, F iy) {
    if (!p->alive) return; p->alive = 0;
    for (int i = 0; i < 4; i++) {
        F lx = (i == 0 ? 5 : i == 3 ? -5 : 0) << 16, ly = ((i & 1) ? 3 : -3) << 16;
        p->px[i] = p->x + lx; p->py[i] = p->y + ly;
        F dx = p->px[i] - p->x, dy = p->py[i] - p->y;
        p->ox[i] = p->px[i] - MUL(ix + dx * 8, Q(0.016));
        p->oy[i] = p->py[i] - MUL(iy + dy * 8, Q(0.016));
    }
}
static void ped_spawn(Ped *p, F x, F y) {
    p->x = x; p->y = y; p->alive = 1; p->vx = 0; p->vy = 0;
    p->ang = angh(hash2((int)(x >> 16), (int)(y >> 16)));
    p->col = (hash2((int)(x >> 16) + 5, (int)(y >> 16) + 9) & 1) ? 0xFFC87A5A : 0xFF7A9AC8;
}
static void ped_step(Ped *p, F dt) {
    if (p->alive) {
        p->vx = MUL(CF(p->ang), Q(26)); p->vy = MUL(SF(p->ang), Q(26));
        F nx = p->x + MUL(p->vx, dt), ny = p->y + MUL(p->vy, dt);
        if (tile_solid(txy(nx), txy(p->y)) || tile_solid(txy(p->x), txy(ny))) p->ang += Q(1.7);
        else { p->x = nx; p->y = ny; }
    } else {
        for (int i = 0; i < 4; i++) {
            F vx = ((p->px[i] - p->ox[i]) * 220) >> 8, vy = ((p->py[i] - p->oy[i]) * 220) >> 8;
            p->ox[i] = p->px[i]; p->oy[i] = p->py[i]; p->px[i] += vx; p->py[i] += vy;
        }
        for (int k = 0; k < 4; k++) {
            int a = LNK[k][0], b = LNK[k][1];
            F dx = p->px[b] - p->px[a], dy = p->py[b] - p->py[a];
            F d = isqrt(dx * dx + dy * dy); if (d < Q(0.01)) continue;
            F f = rat(d - Q(5), d) / 2;
            p->px[a] += MUL(dx, f); p->py[a] += MUL(dy, f);
            p->px[b] -= MUL(dx, f); p->py[b] -= MUL(dy, f);
        }
        p->x = (p->px[0] + p->px[1] + p->px[2] + p->px[3]) / 4;
        p->y = (p->py[0] + p->py[1] + p->py[2] + p->py[3]) / 4;
    }
}
static int state; static F state_t;
static int mission, mphase; static F radio_t; static const char *radio_msg;
static F m1x, m1y;
static int onfoot; static F ppx, ppy, pang, php;
static int weapon, ammo2, ammo3; static F fire_cd, heat, cool, spawn_t, jet_t;
static F heli_x[1], heli_y[1];
static F jetx, jety, jetvx, jetvy; static int jetstate; static int heli_lit;
static F mech_x, mech_y, mech_fire; static int mech_state, mech_hp;
static int cash;
static void msg(const char *m) { radio_msg = m; radio_t = Q(7); }
static F plx(void) { return onfoot ? ppx : (player_ci >= 0 ? cars[player_ci].x : 0); }
static F ply(void) { return onfoot ? ppy : (player_ci >= 0 ? cars[player_ci].y : 0); }
static int stars(void) { int s = (int)(heat >> 16); return s < 0 ? 0 : s > 6 ? 6 : s; }
static void car_hurt(Car *c, F d);
static void explode(F x, F y, F r) {
    shake = Q(9);
    for (int i = 0; i < NCARS; i++) if (cars[i].state && near(cars[i].x, cars[i].y, x, y, r + Q(20))) car_hurt(&cars[i], Q(7));
    for (int i = 0; i < NPED; i++) if (peds[i].alive && near(peds[i].x, peds[i].y, x, y, r))
        ped_ragdoll(&peds[i], (peds[i].x - x) * 30, (peds[i].y - y) * 30);
    if (tile_solid(txy(x), txy(y))) hurt_tile(txy(x), txy(y), 6);
    if (onfoot && state == 1 && near(ppx, ppy, x, y, r)) { php -= Q(40); shake = Q(14); }
}
static void car_hurt(Car *c, F d) {
    if (!c->state) return;
    c->hp -= d;
    if (c->hp <= 0) {
        int wascop = (c->flags & 2) != 0; c->state = 0;
        explode(c->x, c->y, Q(46));
        if (wascop) heat += Q(0.5);
    }
}
static int find_target(F x, F y, F range, F *ox, F *oy, int *kind) {
    F best = range * range; int hit = 0;
    for (int i = 0; i < NPED; i++) if (peds[i].alive) {
        F dx = peds[i].x - x, dy = peds[i].y - y, d2 = dx * dx + dy * dy;
        if (d2 < best) { best = d2; *ox = peds[i].x; *oy = peds[i].y; *kind = 0; hit = 1; }
    }
    for (int i = 0; i < NCARS; i++) {
        Car *c = &cars[i]; if (!c->state || (c->flags & 3) != 2) continue;
        F dx = c->x - x, dy = c->y - y, d2 = dx * dx + dy * dy;
        if (d2 < best) { best = d2; *ox = c->x; *oy = c->y; *kind = 1; hit = 1; }
    }
    if (mech_state) {
        F dx = mech_x - x, dy = mech_y - y, d2 = dx * dx + dy * dy;
        if (d2 < best) { best = d2; *ox = mech_x; *oy = mech_y; *kind = 1; hit = 1; }
    }
    return hit;
}
static void hurt_at(F tx, F ty, F dmg, int isped) {
    if (isped) {
        for (int i = 0; i < NPED; i++) if (peds[i].alive && near(peds[i].x, peds[i].y, tx, ty, Q(20))) {
            ped_ragdoll(&peds[i], (peds[i].x - tx) * 6, (peds[i].y - ty) * 6); heat += Q(0.25); return;
        }
    } else {
        for (int i = 0; i < NCARS; i++) {
            Car *c = &cars[i]; if (!c->state || (c->flags & 1)) continue;
            if (near(c->x, c->y, tx, ty, Q(26))) { car_hurt(c, dmg); if (c->flags & 2) heat += Q(0.15); return; }
        }
        if (mech_state && near(mech_x, mech_y, tx, ty, Q(34))) mech_hp -= (int)(dmg >> 16);
    }
}
static void fire_weapon(void) {
    F sx = plx(), sy = ply();
    if (weapon == 0) {
        for (int i = 0; i < NPED; i++) if (peds[i].alive) {
            F dx = peds[i].x - sx, dy = peds[i].y - sy;
            if (dx * dx + dy * dy < SQ(22)) { ped_ragdoll(&peds[i], dx * 8, dy * 8); heat += Q(0.3); return; }
        }
        return;
    }
    F tx = sx, ty = sy; int kind = 0;
    int hit = find_target(sx, sy, weapon == 3 ? Q(520) : Q(300), &tx, &ty, &kind);
    F dx = tx - sx, dy = ty - sy, d = isqrt(dx * dx + dy * dy);
    if (!hit) {
        F a = onfoot ? pang : (player_ci >= 0 ? cars[player_ci].ang : 0);
        dx = MUL(CF(a), Q(200)); dy = MUL(SF(a), Q(200)); d = Q(200); tx = sx + dx; ty = sy + dy;
    }
    if (weapon == 1 || weapon == 2) {
        if (hit) hurt_at(tx, ty, weapon == 1 ? Q(3) : Q(10), kind == 0);
    } else if (weapon == 3) {
        for (int i = 0; i < 8; i++) if (rockets[i].life <= 0) {
            rockets[i].x = sx; rockets[i].y = sy;
            rockets[i].vx = rat(dx, d ? d : 1) * 420; rockets[i].vy = rat(dy, d ? d : 1) * 420;
            rockets[i].life = Q(2); break;
        }
    }
}
static int los(F x0, F y0, F x1, F y1) {
    F dx = x1 - x0, dy = y1 - y0; F d = dist(x0, y0, x1, y1);
    int n = (int)(d >> 16) / 9;
    for (int i = 1; i < n; i++) {
        F t = rat((F)i, (F)n);
        if (tile_solid(txy(x0 + MUL(dx, t)), txy(y0 + MUL(dy, t)))) return 0;
    }
    return 1;
}
static void reset_game(void) {
    memset(cars, 0, sizeof cars); memset(peds, 0, sizeof peds); memset(&fx, 0, sizeof fx);
    heli_x[0] = heli_y[0] = 0;
    jetstate = 0; mech_state = 0; mech_hp = 40; mech_fire = 0;
    onfoot = 0; weapon = 1; ammo2 = 10; ammo3 = 2;
    php = Q(100); heat = 0; cool = 0; spawn_t = 0; jet_t = Q(3);
    fire_cd = 0; shake = 0; radio_msg = 0; radio_t = 0;
    state = 0; state_t = 0; mission = 0; mphase = 0;
}
static void start_mission(int m) {
    mission = m; mphase = 1;
    if (m == 1) { m1x = Q(168 * TS + 12); m1y = HC; msg("GET PACKAGE."); }
    if (m == 2) {
        m1x = Q(98 * TS + 12); m1y = HC; msg("STEAL CAR.");
        for (int i = 1; i < NCARS; i++) if (!cars[i].state) { car_spawn(i, 1, m1x, m1y, 29 * ONE, 0x10); break; }
    }
    if (m == 3) { heat = Q(4); msg("LOSE THEM."); }
    if (m == 4) { heat = Q(6); m1x = Q(168 * TS + 12); m1y = HC; msg("TO DOCKS!"); }
}
static int seen_by_cops(void) {
    F x = plx(), y = ply();
    for (int i = 0; i < NCARS; i++) {
        Car *c = &cars[i];
        if (c->state && (c->flags & 2) && near(c->x, c->y, x, y, Q(520)) && los(c->x, c->y, x, y)) return 1;
    }
    return heli_lit;
}
static F sp_x, sp_y, sp_a; static u32 sp_h;
static int spot(F range, int road, int n, int s1, int s2) {
    F x = plx(), y = ply();
    for (int k = 0; k < n; k++) {
        u32 h = hash2(T_MS + k * s1, (int)(x >> 16) + k * s2);
        F a = angh(h);
        F ex = x + MUL(CF(a), range), ey = y + MUL(SF(a), range);
        int gx = txy(ex), gy = txy(ey);
        if (gx < 1 || gy < 1 || gx >= WS - 1 || gy >= WS - 1 || tile_solid(gx, gy)) continue;
        if (road && tile_at(gx, gy) != T_ROAD) continue;
        sp_x = ex; sp_y = ey; sp_a = a; sp_h = h; return k;
    }
    return -1;
}
static void spawn_cop(void) {
    int k = spot(Q(460), 1, 6, 37, 11); if (k < 0) return;
    for (int i = 1; i < NCARS; i++) {
        if (cars[i].state) continue;
        int kind = (heat >= Q(4) && k == 0 && (hash2(T_MS, 7) & 1)) ? 4 : 3;
        car_spawn(i, (u8)kind, sp_x, sp_y, sp_a + Q(3.14), 2);
        cars[i].hp = Q(kind == 4 ? 18 : 10);
        return;
    }
}
static void spawn_ped(void) {
    if (spot(Q(240), 0, 8, 53, 29) < 0) return;
    for (int i = 0; i < NPED; i++) if (!peds[i].alive) { ped_spawn(&peds[i], sp_x, sp_y); return; }
}
static void spawn_pick(void) {
    if (spot(Q(260), 0, 8, 71, 17) < 0) return;
    for (int i = 0; i < 16; i++) if (!picks[i].on) {
        picks[i].x = sp_x; picks[i].y = sp_y; picks[i].type = (u8)(sp_h % 3); picks[i].on = 1; return;
    }
}
static void ambient(void) { for (int i = 0; i < 8; i++) { spawn_ped(); spawn_pick(); } }
static void player_damage(F d) {
    if (onfoot) {
        php -= d; if (php <= 0 && state == 1) { state = 2; state_t = 0; }
    } else if (player_ci >= 0) {
        Car *c = &cars[player_ci]; c->hp -= d * 6 / 10;
        if (c->hp <= 0 && state == 1) { c->state = 0; explode(c->x, c->y, Q(40)); state = 2; state_t = 0; onfoot = 0; player_ci = -1; }
    }
}
static void player_update(F dt) {
    int fwd = key_down[17] || key_down[103], back = key_down[31] || key_down[108];
    int left = key_down[30] || key_down[105], right = key_down[32] || key_down[106];
    int use = key_hit[18] || key_hit[33];
    if (onfoot) {
        F mx = (right ? ONE : 0) - (left ? ONE : 0);
        F my = (back ? ONE : 0) - (fwd ? ONE : 0);
        F nx = ppx + MUL(mx * 118, dt), ny = ppy + MUL(my * 118, dt);
        if (!tile_solid(txy(nx), txy(ppy))) ppx = nx;
        if (!tile_solid(txy(ppx), txy(ny))) ppy = ny;
        if (use) for (int i = 0; i < NCARS; i++) {
            Car *c = &cars[i];
            if (c->state && near(c->x, c->y, ppx, ppy, Q(34))) {
                player_ci = i; onfoot = 0;
                if (c->flags & 0x10) { c->flags &= (u8)~0x10; heat = Q(2); msg("ALARM!"); }
                break;
            }
        }
    } else if (player_ci >= 0) {
        Car *p = &cars[player_ci];
        car_update(p, dt, fwd ? ONE : back ? -ONE : 0, right ? ONE : left ? -ONE : 0, key_down[57] != 0);
        car_collide_tiles(p); car_soft_step(p, 90);
        if (use && p->vx * p->vx + p->vy * p->vy < SQ(120)) {
            onfoot = 1;
            ppx = p->x - MUL(SF(p->ang), Q(22)); ppy = p->y + MUL(CF(p->ang), Q(22));
            if (tile_solid(txy(ppx), txy(ppy))) { ppx = p->x; ppy = p->y; }
            player_ci = -1;
        }
    }
    fire_cd -= dt;
    if (key_hit[15]) weapon = (weapon + 1) & 3;
    if (key_hit[36] && fire_cd <= 0 && state == 1) {
        int w = weapon;
        if (w < 2 || (w == 2 ? ammo2 : ammo3) > 0) {
            fire_weapon();
            if (w == 2) ammo2--; else if (w == 3) ammo3--;
            fire_cd = w == 1 ? Q(0.18) : w == 2 ? Q(0.5) : w == 3 ? Q(0.6) : 0;
        }
    }
}
static void cop_ai(Car *c, F dt) {
    F tx = plx(), ty = ply();
    F dx = tx - c->x, dy = ty - c->y, d2 = dx * dx + dy * dy;
    F ca = CF(c->ang), sa = SF(c->ang);
    F fwd = MUL(dx, ca) + MUL(dy, sa), side = -MUL(dx, sa) + MUL(dy, ca);
    F st = side > 0 ? ONE : -ONE;
    if (fwd < 0) st = -st;
    if (d2 < SQ(60)) st = st * 4 / 10;
    car_update(c, dt, ONE, st, 0);
    car_collide_tiles(c); car_soft_step(c, 90);
    c->t1 -= dt;
    if (d2 < SQ(230) && c->t1 <= 0 && los(c->x, c->y, tx, ty)) {
        c->t1 = Q(0.9);
        player_damage(Q(4));
    }
}
static void units_update(F dt) {
    F x = plx(), y = ply(); int st = stars(); heli_lit = 0;
    if (st >= 5) {
        if (heli_x[0] == 0 && heli_y[0] == 0) { heli_x[0] = x + Q(260); heli_y[0] = y - Q(200); }
        heli_x[0] += MUL(x + Q(260) - heli_x[0], dt);
        heli_y[0] += MUL(y - Q(200) - heli_y[0], dt);
        if (los(heli_x[0], heli_y[0], x, y)) heli_lit = 1;
    }
    jet_t -= dt;
    if (st >= 6 && jet_t <= 0 && !jetstate) {
        jet_t = Q(8);
        F a = angh(hash2(T_MS, 3));
        jetx = x + MUL(CF(a), Q(900)); jety = y + MUL(SF(a), Q(900));
        jetvx = -MUL(CF(a), Q(560)); jetvy = -MUL(SF(a), Q(560));
        jetstate = 1;
    }
    if (jetstate) {
        jetx += MUL(jetvx, dt); jety += MUL(jetvy, dt);
        if (dist(jetx, jety, x, y) > Q(1300)) jetstate = 0;
    }
    if (st >= 6 && !mech_state && heat >= Q(5.9)) {
        mech_state = 1; mech_hp = 40;
        F a = angh(hash2(T_MS, 5));
        mech_x = x + MUL(CF(a), Q(420)); mech_y = y + MUL(SF(a), Q(420));
       
    }
    if (mech_state) {
        F dx = x - mech_x, dy = y - mech_y, d = isqrt(dx * dx + dy * dy);
        if (d > Q(50)) { mech_x += MUL(rat(dx, d) * 46, dt); mech_y += MUL(rat(dy, d) * 46, dt); }
        mech_fire -= dt;
        if (mech_fire <= 0 && d < Q(520) && los(mech_x, mech_y, x, y)) {
            mech_fire = Q(2.4);
            for (int i = 0; i < 8; i++) if (strikes[i].t <= 0) {
                strikes[i].x = x; strikes[i].y = y; strikes[i].t = Q(1.0); break;
            }
        }
        if (mech_hp <= 0) { mech_state = 0; explode(mech_x, mech_y, Q(70)); msg("MECH DOWN."); }
    }
}
static void entities_update(F dt) {
    F x = plx(), y = ply(); int st = stars();
    static const u8 WANT[7] = { 0, 1, 3, 4, 4, 5, 5 };
    int cops = 0; for (int i = 0; i < NCARS; i++) if (cars[i].state && (cars[i].flags & 2)) cops++;
    spawn_t -= dt;
    if (st >= 1 && cops < WANT[st] && spawn_t <= 0) { spawn_t = Q(1.4); spawn_cop(); }
    if (st >= 1) {
        if (seen_by_cops()) cool = 0;
        else { cool += dt; if (cool > Q(1.4)) heat -= dt * 55 / 100; }
        if (heat < Q(0.1)) heat = 0;
    }
    for (int i = 0; i < NPED; i++) {
        Ped *p = &peds[i];
        if (!p->alive && p->px[0] == 0 && p->py[0] == 0) continue;
        ped_step(p, dt);
        if (p->alive && !near(p->x, p->y, x, y, Q(620))) { p->alive = 0; p->px[0] = p->py[0] = 0; }
    }
    if (!onfoot && player_ci >= 0) {
        Car *p = &cars[player_ci]; F sp2 = p->vx * p->vx + p->vy * p->vy;
        for (int i = 0; i < NPED; i++) if (peds[i].alive) {
            F dx = peds[i].x - p->x, dy = peds[i].y - p->y;
            if (dx * dx + dy * dy < SQ(18)) {
                if (sp2 > SQ(40)) {
                    ped_ragdoll(&peds[i], p->vx * 8 / 10, p->vy * 8 / 10);
                    heat += Q(0.4); p->vx = p->vx * 96 / 100; p->vy = p->vy * 96 / 100;
                }
            }
        }
    }
    for (int i = 0; i < 16; i++) {
        if (!picks[i].on || !near(picks[i].x, picks[i].y, x, y, Q(20))) continue;
        picks[i].on = 0; int t = picks[i].type;
        if (t == 0) { ammo2 += 6; ammo3 += 1; }
        else if (t == 1) php = Q(100);
        else cash += 100;
    }
    for (int i = 0; i < 8; i++) if (rockets[i].life > 0) {
        rockets[i].life -= dt;
        rockets[i].x += MUL(rockets[i].vx, dt); rockets[i].y += MUL(rockets[i].vy, dt);
        F rx = rockets[i].x, ry = rockets[i].y;
        int hit = tile_solid(txy(rx), txy(ry));
        if (!hit) for (int k = 0; k < NCARS; k++)
            if (cars[k].state && !(cars[k].flags & 1) && near(cars[k].x, cars[k].y, rx, ry, Q(22))) { hit = 1; break; }
        if (hit || rockets[i].life <= 0) { if (rockets[i].life > 0) explode(rx, ry, Q(50)); rockets[i].life = 0; }
    }
    for (int i = 0; i < 8; i++) if (strikes[i].t > 0) {
        strikes[i].t -= dt;
        if (strikes[i].t <= 0) explode(strikes[i].x, strikes[i].y, Q(56));
    }
    for (int i = 0; i < NCARS; i++) if (cars[i].state)
        for (int j = i + 1; j < NCARS; j++) if (cars[j].state) {
            F dx = cars[j].x - cars[i].x, dy = cars[j].y - cars[i].y, d2 = dx * dx + dy * dy;
            if (d2 < SQ(30) && (dx || dy)) {
                F d = isqrt(d2), nx = rat(dx, d), ny = rat(dy, d), push = (Q(30) - d) / 2;
                cars[i].x -= MUL(nx, push); cars[i].y -= MUL(ny, push);
                cars[j].x += MUL(nx, push); cars[j].y += MUL(ny, push);
                F vn = MUL(cars[j].vx - cars[i].vx, nx) + MUL(cars[j].vy - cars[i].vy, ny);
                if (vn < 0) {
                    F imp = -vn * 7 / 10;
                    cars[i].vx -= MUL(nx, imp); cars[i].vy -= MUL(ny, imp);
                    cars[j].vx += MUL(nx, imp); cars[j].vy += MUL(ny, imp);
                }
            }
        }
    for (int i = 0; i < NCARS; i++) if (cars[i].state && (cars[i].flags & 2)) cop_ai(&cars[i], dt);
    if (state == 1 && !onfoot && player_ci >= 0) {
        Car *p = &cars[player_ci]; F sp2 = p->vx * p->vx + p->vy * p->vy;
        if (sp2 < SQ(30)) for (int i = 0; i < NCARS; i++)
            if (cars[i].state && (cars[i].flags & 2) && near(cars[i].x, cars[i].y, p->x, p->y, Q(34))) { state = 3; state_t = 0; break; }
    }
    if (state == 1 && heat > 0 && near(x, y, HC, HC, Q(34))) {
        heat = 0; cool = 0; msg("CLEAN.");
        for (int i = 0; i < NCARS; i++) if (cars[i].flags & 2) cars[i].state = 0;
        if (!onfoot && player_ci >= 0) cars[player_ci].col = (u8)((cars[player_ci].col + 1) & 7);
    }
    if (shake > 0) shake -= dt * 30;
    if (radio_t > 0) radio_t -= dt;
}
static void mission_update(F dt) {
    if (state != 1) return;
    F x = plx(), y = ply();
    if (mission == 1) {
        if (near(m1x, m1y, x, y, Q(30))) {
            if (mphase == 1) { mphase = 2; m1x = HC; m1y = HC; msg("GO HOME."); }
            else { cash += 500; start_mission(2); }
        }
    } else if (mission == 2) {
        if (mphase == 1) { if (!onfoot && player_ci > 0) { mphase = 2; heat = Q(2); msg("GO HOME."); } }
        else if (near(x, y, HC, HC, Q(34))) { cash += 800; start_mission(3); }
    } else if (mission == 3) {
        if (heat <= 0) { cash += 1000; start_mission(4); }
    } else if (mission == 4 && near(m1x, m1y, x, y, Q(32))) { state = 4; state_t = 0; }
}
static void draw_ped(Ped *p) {
    if (p->alive) {
        disc(p->x - camx, p->y - camy, Q(4), p->col);
        disc(p->x - camx, p->y - camy, Q(2), 0xFFE0B090);
    } else {
        for (int k = 0; k < 4; k++)
            line(p->px[LNK[k][0]] - camx, p->py[LNK[k][0]] - camy, p->px[LNK[k][1]] - camx, p->py[LNK[k][1]] - camy, p->col);
        disc(p->x - camx, p->y - camy, Q(2), 0xFF903030);
    }
}
static void draw_units(void) {
    int st = stars();
    if (st >= 5) {
        F hx = heli_x[0] - camx, hy = heli_y[0] - camy;
        F tx = plx() - heli_x[0], ty = ply() - heli_y[0], d = isqrt(tx * tx + ty * ty);
        if (d > ONE && los(heli_x[0], heli_y[0], plx(), ply())) {
            F ux = rat(tx, d), uy = rat(ty, d), px_ = -uy, py_ = ux;
            F ex = MUL(ux, Q(300)), ey = MUL(uy, Q(300)), wx = MUL(px_, Q(70)), wy = MUL(py_, Q(70));
            line(hx, hy, hx + ex - wx, hy + ey - wy, 0xFF5A5A40);
            line(hx, hy, hx + ex + wx, hy + ey + wy, 0xFF5A5A40);
        }
        disc(hx, hy, Q(11), 0xFF30343E); disc(hx, hy, Q(6), 0xFF6090C0);
    }
    if (jetstate) disc(jetx - camx, jety - camy, Q(6), 0xFFC8CCD4);
    if (mech_state) {
        F mx = mech_x - camx, my = mech_y - camy;
        disc(mx, my, Q(14), 0xFF5A5E68); disc(mx, my, Q(8), 0xFF8A5A2A);
    }
    for (int i = 0; i < 8; i++) if (strikes[i].t > 0)
        disc(strikes[i].x - camx, strikes[i].y - camy, Q(10) + (Q(1.2) - strikes[i].t) * 28, 0xFFC02020);
}
static void draw_hud(void) {
    int st = stars();
    for (int i = 0; i < 6; i++) disc(Q(FW - 20 - i * 18), Q(20), Q(6), i < st ? 0xFFFFD030 : 0xFF30343E);
    ntext_(12, 12, cash, 0xFF90E090, 1);
    if (radio_t > 0 && radio_msg) text(14, FH - 46, radio_msg, 0xFFFFD070, 1);
    if (state == 1 && (mission == 1 || mission == 4 || (mission == 2 && mphase == 2)))
        disc(m1x - camx, m1y - camy, Q(8), 0xFFFFD030);
}
static void draw_world(void) {
    int cx = (int)(camx >> 16), cy = (int)(camy >> 16);
    int tx0 = cx / TS - 1, ty0 = cy / TS - 1, tx1 = (cx + FW) / TS + 1, ty1 = (cy + FH) / TS + 1;
    int ptx = txy(plx()), pty = txy(ply());
    int pin = tile_at(ptx, pty) == T_FLOOR;
    int pblx = (ptx + 2) / 10, pbly = (pty + 2) / 10;
    for (int gy = ty0; gy <= ty1; gy++) for (int gx = tx0; gx <= tx1; gx++) {
        u8 t = tile_at(gx, gy);
        int sx = gx * TS - cx, sy = gy * TS - cy;
        u32 c = TCOL[t];
        if (t == T_FLOOR && pin && (gx + 2) / 10 == pblx && (gy + 2) / 10 == pbly) c = 0xFF3A2E28;
        rect(sx, sy, TS, TS, c);
    }
}
static void game_init(void) {
    trig_init(); memset(gen, 0, sizeof gen); reset_game();
    car_spawn(0, 0, HC, HC, 0, 1);
    player_ci = 0; onfoot = 0; ambient();
    for (int cy = 6; cy < 9; cy++) for (int cx = 6; cx < 9; cx++) gen_chunk(cx, cy);
    camx = cars[0].x - Q(FW / 2); camy = cars[0].y - Q(FH / 2);
}
static void draw_particles(void) {
    for (int i = 0; i < 8; i++) if (rockets[i].life > 0)
        disc(rockets[i].x - camx, rockets[i].y - camy, Q(2.5), 0xFFE0E0E0);
    static const u32 PC[3] = { 0xFFD0A030, 0xFF50C060, 0xFF90E090 };
    for (int i = 0; i < 16; i++) if (picks[i].on) {
        disc(picks[i].x - camx, picks[i].y - camy, Q(5), PC[picks[i].type]);
        disc(picks[i].x - camx, picks[i].y - camy, Q(2), 0xFF181A20);
    }
}
static void overlay(void) {
    if (state == 0) {
        rect(0, 0, FW, FH, 0xFF080A10);
        big_center("GRAND THEFT SIMPLE 6", 150, 0xFFFFD030, 4);
        big_center("PRESS ENTER", 360, 0xFFFFFFFF, 2);
    } else if (state == 2 || state == 3) {
        rect(0, 0, FW, FH, state == 2 ? 0xFF200808 : 0xFF081020);
        big_center(state == 2 ? "WASTED" : "BUSTED", 200, state == 2 ? 0xFFFF4040 : 0xFF80A0FF, 6);
    } else if (state == 4) {
        rect(0, 0, FW, FH, 0xFF081808);
        big_center("YOU GOT OUT.", 180, 0xFF90E090, 5);
    } else if (state == 5) big_center("PAUSED", 220, 0xFFFFFFFF, 4);
}
static void respawn(void) {
    heat = 0; cool = 0; php = Q(100);
    for (int i = 0; i < NCARS; i++) if (cars[i].state && (cars[i].flags & 2)) cars[i].state = 0;
    for (int i = 1; i < NCARS; i++) if (!cars[i].state) { car_spawn(i, 0, HC, HC, 0, 1); player_ci = i; break; }
    if (player_ci < 0 || !cars[player_ci].state) { car_spawn(0, 0, HC, HC, 0, 1); player_ci = 0; }
    onfoot = 0; state = 1; state_t = 0;
}
static void game_frame(F dt) {
    T_MS += (int)(dt * 1000 >> 16);
    if (state == 1) {
        player_update(dt); entities_update(dt); units_update(dt); mission_update(dt);
        if (key_hit[25]) state = 5; else if (key_hit[19]) state = 0;
    } else if (state == 5) { if (key_hit[25]) state = 1; }
    else if (state == 0) {
        if (key_hit[28]) {
            reset_game(); car_spawn(0, 0, HC, HC, 0, 1); player_ci = 0; onfoot = 0; ambient();
            state = 1; start_mission(1); php = Q(100); cash = 0;
        }
    } else if (state == 2 || state == 3) { state_t += dt; if (state_t > Q(2.2)) respawn(); }
    else if (state == 4 && key_hit[28]) state = 0;
    F x = plx(), y = ply();
    camx = x - Q(FW / 2); camy = y - Q(FH / 2);
    if (shake > 0) { camx += MUL(CF(shake * 3), shake); camy += MUL(SF(shake * 4), shake); }
    if (camx < 0) camx = 0; if (camy < 0) camy = 0;
    F mx = Q(WS * TS - FW), my = Q(WS * TS - FH);
    if (camx > mx) camx = mx; if (camy > my) camy = my;
    if (state == 0 || state == 4) overlay();
    else {
        draw_world(); draw_particles();
        for (int i = 0; i < NPED; i++) if (peds[i].alive || peds[i].px[0] != 0 || peds[i].py[0] != 0) draw_ped(&peds[i]);
        for (int i = 0; i < NCARS; i++) if (cars[i].state) draw_car(&cars[i]);
        draw_units();
        if (onfoot) { disc(ppx - camx, ppy - camy, Q(5), 0xFF30C0D0); disc(ppx - camx, ppy - camy, Q(2.5), 0xFFE8F0F8); }
        draw_hud();
        if (state != 1) overlay();
    }
    memset(key_hit, 0, sizeof key_hit);
}
#ifdef LR_HOST
static void host_dump(const char *prefix, int frame) {
    char name[256]; snprintf(name, sizeof name, "%s%03d.ppm", prefix, frame);
    FILE *f = fopen(name, "wb"); if (!f) return;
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
        if (f == 10) key_hit[28] = 1;
        if (f == 30) key_down[17] = 1;
        if (f == 90) key_down[32] = 1;
        if (f == 150) { key_down[32] = 0; key_down[30] = 1; }
        if (f == 200) key_hit[15] = 1;
        if (f == 230) key_hit[36] = 1;
        game_frame(ONE / 60);
        if (f % 30 == 0 || f == frames - 1) host_dump(pre, f);
    }
    printf("done, state=%d mission=%d heat=%.1f cash=%d\n", state, mission, (double)heat / ONE, cash);
    return 0;
}
#else
static int wmfd = -1; static char rxbuf[2048]; static int rxlen;
static void setkey(int code, int down) {
    if (code < 0 || code >= 128) return;
    if (down && !key_down[code]) key_hit[code] = 1;
    key_down[code] = (u8)down;
}
static int pnum(const char **p) {
    while (**p == ' ') (*p)++;
    int v = 0; while (**p >= '0' && **p <= '9') { v = v * 10 + (**p - '0'); (*p)++; }
    return v;
}
static void handle_line(char *l) {
    if (l[0] == 'K' && l[1] == 'E' && l[2] == 'Y') {
        const char *p = l + 4; int a = pnum(&p); pnum(&p); int c = pnum(&p); setkey(a, c);
    } else if (l[0] == 'C' && l[1] == 'L') s_exit(0);
}
static void poll_net(void) {
    for (;;) { long n = sread(wmfd, rxbuf + rxlen, sizeof rxbuf - 1 - rxlen); if (n <= 0) break; rxlen += (int)n; if (rxlen >= (int)sizeof rxbuf - 2) break; }
    rxbuf[rxlen] = 0; int start = 0;
    for (int i = 0; i < rxlen; i++) if (rxbuf[i] == '\n') { rxbuf[i] = 0; handle_line(rxbuf + start); start = i + 1; }
    if (start > 0) { memmove_(rxbuf, rxbuf + start, (unsigned long)(rxlen - start)); rxlen -= start; }
}
__attribute__((used)) int gstart(void) {
    wmfd = ssocket();
    struct { u16 fam; char path[108]; } sa = { 1, "/run/mystic/wm.sock" };
    if (sconnect(wmfd, &sa, 110) < 0) return 1;
    const char hello[] = "HELLO gts6 640 480 Grand Theft Simple 6\n";
    swrite(wmfd, hello, sizeof hello - 1);
    char line[256], shm[128]; int n = 0;
    while (n < 250 && sread(wmfd, line + n, 1) == 1) if (line[n++] == '\n') break;
    line[n < 250 ? n : 250] = 0;
    const char *q = line; while (*q && *q != ' ') q++; if (*q) q++;
    const char *e = q; while (*e && *e != ' ') e++;
    int si = (int)(e - q); if (si > 126) si = 126;
    memcpy(shm, q, (unsigned long)si); shm[si] = 0; q = e;
    int stride = pnum(&q); pnum(&q); int maxh = pnum(&q);
    FSTRIDE = stride ? stride : 640;
    int fdu = sopen(shm, 2); if (fdu < 0) return 2;
    FB = (unsigned char *)smmap((long)FSTRIDE * (maxh ? maxh : 480) * 4, fdu); sclose(fdu);
    sfcntl(wmfd, 3, 0); sfcntl(wmfd, 4, 0x800);
    game_init(); long last = now_ms();
    for (;;) {
        poll_net(); long t = now_ms();
        F dt = (F)(t - last) * ONE / 1000;
        if (dt > Q(0.05)) dt = Q(0.05); if (dt <= 0) dt = 1;
        last = t; game_frame(dt);
        swrite(wmfd, "FRAME\n", 6);
        long spent = now_ms() - t;
        if (spent < 16) {
            long sl = 16 - spent;
            struct { i64 s; long ns; } ts = { sl / 1000, (sl % 1000) * 1000000L };
            sc(35, (long)&ts, 0, 0, 0, 0, 0);
        }
    }
}
__attribute__((naked, noreturn)) void _start(void) { __asm__ volatile("xor %rbp, %rbp; and $-16, %rsp; call gstart"); }
#endif
