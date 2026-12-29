/* m59: a mission's file made into another: see jnewmis.h */
#include "jnewmis.h"
#include "jzones.h"
#include <math.h>
#include <string.h>

#define u32 jmf_u32
#define w32 jmf_w32
const uint8_t jnm_stages[JNM_STAGES] = { 14, 15, 25, 35, 55, 16, 26, 27, 44, 45, 46, 47, 49 };
int jnm_in_custom(int stage) { return stage / 10 == 4 || stage % 10 > 5; }

/* the header's blocks (offset, count), and its four lists of commands */
#define AT(block) (52 + 8 * (block))
enum { B_FILES = 0, B_SPAWNS = 1, B_TAGS = 2, B_LINES = 6, B_CANS = 10, B_CARS = 12, B_CROWD = 13, B_CAMERAS = 20, B_FALLS = 24, B_START = 40, B_LISTEN, B_DO, B_WAITED, B_EXITS };
enum { CMD = 84, LINE = 48, EXIT = 68, FALL = 48, SPAWN = 44, FILES = 32, CAMERA = 204 };
enum { C_LINE_CROSSED = 1, C_DIED = 16, C_START_PLAYER = 72, C_SKATE = 74, C_PUT_LINE = 92, C_PUT_CANS = 94, C_PUT_CARS = 96, C_PUT_CROWD = 102, C_PUT_CAMERA = 104, C_PUT_FALL = 108,
       C_PUT_TAGS = 132, C_MUSIC = 197, C_OVER = 228, C_LEAVE = 230, C_NONE = 0xFFFFFFFF };
enum { X_FADE = 252 };                          /* a way out that fades and loads: 251 to 253 lead to a mission, and this is the game's for another stage */
#define FLAGS 485                               /* the script's own flags the game's missions use: 0 to here */

/* a list of the header's: where, how many; 0 when there's none, or it isn't all in the file */
static int list(const uint8_t *b, size_t n, int block, size_t size, uint32_t *off)
{
    const uint32_t o = n < 0x220 ? 0 : u32(b + AT(block)), c = n < 0x220 ? 0 : u32(b + AT(block) + 4);
    *off = o;
    return !o || c > 100000 || (size_t)o + c * size > n ? 0 : (int)c;
}
static void set_list(JMFile *f, int block, uint32_t off, int count) { w32(f->b + AT(block), count ? off : 0); w32(f->b + AT(block) + 4, (uint32_t)count); }

/* a list with `more` empty places after what it has, moved to the file's end. -1 no memory */
static int grow(JMFile *f, int block, size_t size, int more, uint32_t *off)
{
    uint32_t was;
    const int n = list(f->b, f->n, block, size, &was);
    if (!(*off = jmf_tail(f, size * (size_t)(n + more)))) return -1;
    if (n) memcpy(f->b + *off, f->b + was, size * (size_t)n);
    set_list(f, block, *off, n + more);
    return n;
}

/* a command: its number and first three arguments; when: it waits for this flag (-1 none), or sets it, a listener */
static int command(JMFile *f, uint32_t at, uint32_t no, uint32_t a, uint32_t b, uint32_t c, int flag, int sets)
{
    uint32_t fl = 0;
    if (flag >= 0) { if (!(fl = jmf_tail(f, 4))) return -1; w32(f->b + fl, 0x80000u | (uint32_t)flag << 3); }     /* the flag, on, in the mission's own list */
    memset(f->b + at, 0, CMD);
    if (flag >= 0) { w32(f->b + at + (sets ? 8 : 0), fl); w32(f->b + at + (sets ? 12 : 4), 1); }
    w32(f->b + at + 16, no); w32(f->b + at + 20, a); w32(f->b + at + 24, b); w32(f->b + at + 28, c);
    return 0;
}

/* the first command `no` of a list that waits for nothing: its place in the file, 0 none */
static uint32_t find_cmd(const uint8_t *b, size_t n, int block, uint32_t no)
{
    uint32_t o;
    int i, c = list(b, n, block, CMD, &o);
    for (i = 0; i < c; i++) {
        const uint8_t *q = b + o + CMD * i;
        if (u32(q + 16) != no) continue;
        if (no == C_OVER || !u32(q + 4)) {
            if (no == C_DIED && u32(q + 20)) continue;                  /* the first player's */
            return o + CMD * (uint32_t)i;
        }
    }
    return 0;
}

int jnm_stage(const uint8_t *b, size_t n)
{
    if (n < 0x220 || b[0] > 9 || b[1] || b[2] > 9 || b[3]) return -1;
    return 10 * b[2] + b[0];
}

int jnm_can_empty(const uint8_t *b, size_t n)
{
    uint32_t o;
    return jnm_stage(b, n) >= 0 && find_cmd(b, n, B_START, C_START_PLAYER) && find_cmd(b, n, B_LISTEN, C_DIED) && find_cmd(b, n, B_WAITED, C_OVER)
        && list(b, n, B_SPAWNS, SPAWN, &o) > 0;
}

int jnm_copy(JMFile *f, const uint8_t *b, size_t n, int stage)
{
    uint32_t o;
    int i, c;
    if (jnm_stage(b, n) < 0 || jmf_open(f, b, n)) return -1;
    w32(f->b, (uint32_t)(stage % 10) | (uint32_t)(stage / 10) << 16);
    c = list(f->b, n, B_FILES, FILES, &o);
    for (i = 0; i < c; i++) if (u32(f->b + o + FILES * i) == 15 && u32(f->b + o + FILES * i + 4)) w32(f->b + o + FILES * i + 4, 0);     /* 15 a map: 0 the menus' */
    return 0;
}

static void corners(uint8_t *q, const float line[12]) { int k; for (k = 0; k < 12; k++) { uint32_t v; memcpy(&v, &line[k], 4); w32(q + 4 * k, v); } }
static void point(uint8_t *q, float x, float y, float z) { const float p[3] = { x, y, z }; int k; for (k = 0; k < 3; k++) { uint32_t v; memcpy(&v, &p[k], 4); w32(q + 4 * k, v); } }

int jnm_empty(JMFile *f, const float at[3], const float line[12], int back, int spawn)
{
    static const uint8_t lists[4] = { B_TAGS, B_CANS, B_CARS, B_CROWD }, puts[4] = { C_PUT_TAGS, C_PUT_CANS, C_PUT_CARS, C_PUT_CROWD };
    const uint32_t start = find_cmd(f->b, f->n, B_START, C_START_PLAYER), music = find_cmd(f->b, f->n, B_START, C_MUSIC);
    const uint32_t died = find_cmd(f->b, f->n, B_LISTEN, C_DIED), over = find_cmd(f->b, f->n, B_WAITED, C_OVER);
    uint32_t has[4] = { 0 }, o, s, l, w, q, one, walk;
    const float mid[3] = { (line[0] + line[3]) / 2, line[7], (line[2] + line[5]) / 2 };
    int i, k, c, n = 0;
    if (!start || !died || !over) return -1;

    c = list(f->b, f->n, B_SPAWNS, SPAWN, &o);              /* every spawn there, and what it skates to a little on */
    for (i = 0; i < c; i++) {
        uint8_t *r = f->b + o + SPAWN * i;
        const uint32_t kind = u32(r);
        if (kind != 1) { point(r + 8, at[0], at[1], at[2]); w32(r + 20, 0); w32(r + 24, 0); w32(r + 28, 0); }
        if (kind) point(r + 32, at[0], at[1], at[2]);
        if (kind != 2) continue;                            /* on coming in: from the line that leads back */
        point(r + 8, mid[0], line[7], mid[2] + 15);
        point(r + 32, mid[0], line[7], mid[2] + 175);
    }
    for (k = 0; k < 4; k++) {                               /* the lists more can be put in: kept, with none in them */
        c = list(f->b, f->n, lists[k], 8, &o);
        for (i = 0; i < c; i++) w32(f->b + o + 8 * i + 4, 0);
        has[k] = c > 0;
        if (lists[k] != B_CROWD || !c) continue;
        if (!(walk = jmf_tail(f, 20))) return -1;           /* the crowd's ends with one that's nobody */
        w32(f->b + walk, 0xFF);
        for (i = 0; i < c; i++) { w32(f->b + o + 8 * i, walk); w32(f->b + o + 8 * i + 4, 1); }
    }
    for (k = 0; k < B_EXITS + 1; k++)                       /* and nothing of the rest */
        if (k != B_FILES && k != B_SPAWNS && k != B_TAGS && k != B_CANS && k != B_CARS && k != B_CROWD && !(k >= B_START && k <= B_WAITED)) set_list(f, k, 0, 0);

    w32(f->b + 0x21C, 0);                                   /* no paint in its .dat */

    if (!(o = jmf_tail(f, LINE))) return -1;
    corners(f->b + o, line);
    set_list(f, B_LINES, o, 1);
    if (!(o = jmf_tail(f, EXIT))) return -1;
    w32(f->b + o, X_FADE); w32(f->b + o + 4, (uint32_t)back); w32(f->b + o + 8, (uint32_t)spawn);
    set_list(f, B_EXITS, o, 1);
    if (!(q = jmf_tail(f, LINE)) || !(o = jmf_tail(f, FALL))) return -1;
    {                                                       /* crossed going down */
        static const float all[12] = { -20000, -200, -20000, 20000, -200, -20000, 20000, -200, 20000, -20000, -200, 20000 };
        corners(f->b + q, all);
    }
    w32(f->b + o, 2); w32(f->b + o + 4, q); w32(f->b + o + 8, 1);
    point(f->b + o + 16, at[0], at[1], at[2]);
    set_list(f, B_FALLS, o, 1);

    /* the script: the player and the music as they were (not the pause screen's text: it's of the mission's story); what's put out; the line and dying */
    if (!(s = jmf_tail(f, CMD * 8)) || !(l = jmf_tail(f, CMD * 2)) || !(w = jmf_tail(f, CMD * 2))) return -1;
    if (music) memcpy(f->b + s + CMD * n++, f->b + music, CMD);
    memcpy(f->b + s + CMD * n++, f->b + start, CMD);
    for (k = 0; k < 4; k++) if (has[k] && command(f, s + CMD * (uint32_t)n++, puts[k], 0, 0, 0, -1, 0)) return -1;
    if (command(f, s + CMD * (uint32_t)n++, C_PUT_FALL, 0, 0, 0, -1, 0) || command(f, s + CMD * (uint32_t)n++, C_PUT_LINE, 0, 0, 0, -1, 0)) return -1;
    if (command(f, l, C_LINE_CROSSED, 0, 1, 0, 1, 1) || command(f, w, C_LEAVE, 0, 0, 0, 1, 0)) return -1;
    memcpy(f->b + l + CMD, f->b + died, CMD); memcpy(f->b + w + CMD, f->b + over, CMD);
    if (!(one = jmf_tail(f, 4))) return -1;                 /* dying sets a flag, and the end waits for it */
    w32(f->b + one, 0x80000u | 2u << 3);
    w32(f->b + l + CMD, 0); w32(f->b + l + CMD + 4, 0);
    w32(f->b + l + CMD + 8, one); w32(f->b + l + CMD + 12, 1);
    w32(f->b + w + CMD, one); w32(f->b + w + CMD + 4, 1);
    w32(f->b + w + CMD + 8, 0); w32(f->b + w + CMD + 12, 0);
    set_list(f, B_START, s, n); set_list(f, B_LISTEN, l, 2); set_list(f, B_DO, 0, 0); set_list(f, B_WAITED, w, 2);
    {
        const float in[3] = { mid[0], line[7], mid[2] + 15 }, to[3] = { mid[0], line[7], mid[2] + 175 }, out[3] = { mid[0], line[7], mid[2] - 90 };
        const float cam[3] = { mid[0], line[7] + 30, mid[2] + 242 }, way[3] = { 0, 0, -1 };
        JZBox b;
        uint8_t raw[204];
        jzone_exit(&b, mid, way, fabsf(line[3] - line[0]), 90, cam);
        jzone_camera(raw, &b);
        if (jnm_line_spawns(f, 0, in, to, out, raw) < 0) return -1;
    }
    return 0;
}

/* a flag of the mission's own that nothing in its script has; -1 none left */
static int free_flag(const uint8_t *b, size_t n)
{
    uint8_t used[FLAGS] = { 0 };
    int l, i, k, c;
    uint32_t o, j;
    for (l = B_START; l <= B_WAITED; l++)
        for (c = list(b, n, l, CMD, &o), i = 0; i < c; i++)
            for (k = 0; k < 16; k += 8) {
                const uint32_t p = u32(b + o + CMD * i + k), m = u32(b + o + CMD * i + k + 4);
                if (!p || m > 1000 || (size_t)p + 4 * m > n) continue;
                for (j = 0; j < m; j++) { const uint32_t v = u32(b + p + 4 * j); if (!(v & 7) && (v >> 3 & 0xFFFF) < FLAGS) used[v >> 3 & 0xFFFF] = 1; }
            }
    for (c = list(b, n, B_FILES, FILES, &o), i = 0; i < c; i++)         /* what it loads can wait for and set some too */
        for (k = 8; k < 24; k += 8) {
            const uint32_t p = u32(b + o + FILES * i + k), m = u32(b + o + FILES * i + k + 4);
            if (!p || m > 1000 || (size_t)p + 4 * m > n) continue;
            for (j = 0; j < m; j++) { const uint32_t v = u32(b + p + 4 * j); if (!(v & 7) && (v >> 3 & 0xFFFF) < FLAGS) used[v >> 3 & 0xFFFF] = 1; }
        }
    for (i = FLAGS - 1; i > 0; i--) if (!used[i]) return i;
    return -1;
}

/* a listener for line i that sets a flag nothing else has, and a way out that waits for it */
static int lead(JMFile *f, int i, int to, int spawn)
{
    const int flag = free_flag(f->b, f->n);
    uint32_t e, l, w;
    const int ne = flag < 0 ? -1 : grow(f, B_EXITS, EXIT, 1, &e), nl = ne < 0 ? -1 : grow(f, B_LISTEN, CMD, 1, &l), nw = nl < 0 ? -1 : grow(f, B_WAITED, CMD, 1, &w);
    if (nw < 0) return -1;
    w32(f->b + e + EXIT * (uint32_t)ne, X_FADE); w32(f->b + e + EXIT * (uint32_t)ne + 4, (uint32_t)to); w32(f->b + e + EXIT * (uint32_t)ne + 8, (uint32_t)spawn);
    return command(f, l + CMD * (uint32_t)nl, C_LINE_CROSSED, 0, 1, (uint32_t)i, flag, 1) || command(f, w + CMD * (uint32_t)nw, C_LEAVE, (uint32_t)ne, 0, 0, flag, 0) ? -1 : 0;
}

/* a line's put-out command, after the script's own */
static int put_out(JMFile *f, int i)
{
    uint32_t s;
    const int n = grow(f, B_START, CMD, 1, &s);
    return n < 0 ? -1 : command(f, s + CMD * (uint32_t)n, C_PUT_LINE, (uint32_t)i, 0, 0, -1, 0);
}

int jnm_warp(JMFile *f, const float line[12], int to, int spawn)
{
    uint32_t p;
    const int i = grow(f, B_LINES, LINE, 1, &p);
    if (i < 0) return -1;
    corners(f->b + p + LINE * (uint32_t)i, line);
    return put_out(f, i) || lead(f, i, to, spawn) ? -1 : 0;
}

/* nothing hears line i any more */
static void unhear(JMFile *f, int i)
{
    uint32_t o;
    int k, c = list(f->b, f->n, B_LISTEN, CMD, &o);
    for (k = 0; k < c; k++) {
        uint8_t *q = f->b + o + CMD * k;
        if (u32(q + 16) == C_LINE_CROSSED && u32(q + 28) == (uint32_t)i) w32(q + 16, C_NONE);
    }
}

/* record r's flags at `at` (8 bytes: where, how many) have one of the mission's own, by its number */
static int has_flag(const JMFile *f, const uint8_t *r, int at, uint32_t flag)
{
    const uint32_t p = u32(r + at), m = u32(r + at + 4);
    uint32_t j;
    if (!p || m > 1000 || (size_t)p + 4 * m > f->n) return 0;
    for (j = 0; j < m; j++) if (!(u32(f->b + p + 4 * j) & 7) && (u32(f->b + p + 4 * j) >> 3 & 0xFFFF) == flag) return 1;
    return 0;
}

/* something in the script, or a file it loads, still sets it */
static int is_set(const JMFile *f, uint32_t flag)
{
    uint32_t o;
    int l, i, c;
    for (l = B_START; l <= B_WAITED; l++)
        for (c = list(f->b, f->n, l, CMD, &o), i = 0; i < c; i++)
            if (u32(f->b + o + CMD * i + 16) != C_NONE && has_flag(f, f->b + o + CMD * i, 8, flag)) return 1;
    for (c = list(f->b, f->n, B_FILES, FILES, &o), i = 0; i < c; i++) if (has_flag(f, f->b + o + FILES * i, 16, flag)) return 1;
    return 0;
}

/* the flag line i sets that something leaves by (as the script has it), 0 none */
static uint32_t way_flag(const JMFile *f, int i)
{
    uint32_t o, w, j;
    const int c = list(f->b, f->n, B_LISTEN, CMD, &o), nw = list(f->b, f->n, B_WAITED, CMD, &w);
    int k, q;
    for (k = 0; k < c; k++) {
        const uint8_t *r = f->b + o + CMD * k;
        const uint32_t p = u32(r + 8), m = u32(r + 12);
        if (u32(r + 16) != C_LINE_CROSSED || u32(r + 28) != (uint32_t)i || !p || m > 1000 || (size_t)p + 4 * m > f->n) continue;
        for (j = 0; j < m; j++) {
            const uint32_t v = u32(f->b + p + 4 * j);
            if (!(v & 0x80000u) || v & 7) continue;
            for (q = 0; q < nw; q++) if (u32(f->b + w + CMD * q + 16) == C_LEAVE && has_flag(f, f->b + w + CMD * q, 0, v >> 3 & 0xFFFF)) return v;
        }
    }
    return 0;
}

int jnm_line_spawns(JMFile *f, int i, const float in[3], const float to[3], const float out[3], const uint8_t cam[204])
{
    const uint32_t v = way_flag(f, i);
    uint32_t s, d, c, p;
    int k, n, nc = -1, at = -1, nd = list(f->b, f->n, B_DO, CMD, &d);
    const int have = list(f->b, f->n, B_SPAWNS, SPAWN, &s);
    if (!v) return -1;
    for (k = 0; k < nd && at < 0; k++) {                    /* those of one that was shut: used again */
        const uint8_t *q = f->b + d + CMD * k;
        if (u32(q + 16) == C_NONE && (u32(q + 32) & 0xFFFF0000u) == JNM_PAIR && (int)(u32(q + 32) & 0xFFFF) + 1 < have) at = k;
    }
    if (at >= 0) n = (int)(u32(f->b + d + CMD * at + 32) & 0xFFFF);
    else {
        if ((n = grow(f, B_SPAWNS, SPAWN, 2, &s)) < 0 || (at = grow(f, B_DO, CMD, 1, &d)) < 0) return -1;
    }
    if (have < 0) return -1;
    k = list(f->b, f->n, B_CAMERAS, CAMERA, &c);            /* its camera: the one it had, put out again, or one more */
    if ((u32(f->b + d + CMD * (uint32_t)at + 36) & 0xFFFF0000u) == JNM_CAM && (int)(u32(f->b + d + CMD * (uint32_t)at + 36) & 0xFFFF) < k) {
        nc = (int)(u32(f->b + d + CMD * (uint32_t)at + 36) & 0xFFFF);
        k = list(f->b, f->n, B_START, CMD, &p);
        while (--k >= 0) if (u32(f->b + p + CMD * (uint32_t)k + 16) == C_NONE && u32(f->b + p + CMD * (uint32_t)k + 20) == (uint32_t)nc && u32(f->b + p + CMD * (uint32_t)k + 32) == JNM_CAM) break;
        if (k < 0) return -1;
        w32(f->b + p + CMD * (uint32_t)k + 16, C_PUT_CAMERA); w32(f->b + p + CMD * (uint32_t)k + 32, 0);
    } else {
        if ((nc = grow(f, B_CAMERAS, CAMERA, 1, &c)) < 0 || (k = grow(f, B_START, CMD, 1, &p)) < 0 || command(f, p + CMD * (uint32_t)k, C_PUT_CAMERA, (uint32_t)nc, 0, 0, -1, 0)) return -1;
    }
    memcpy(f->b + c + CAMERA * (uint32_t)nc, cam, CAMERA);
    memset(f->b + s + SPAWN * (uint32_t)n, 0, 2 * SPAWN);
    w32(f->b + s + SPAWN * (uint32_t)n, 2);
    point(f->b + s + SPAWN * (uint32_t)n + 8, in[0], in[1], in[2]);
    w32(f->b + s + SPAWN * (uint32_t)n + 24, (uint32_t)(int32_t)lroundf(atan2f(to[0] - in[0], to[2] - in[2]) * 65536 / 6.2831853f));
    point(f->b + s + SPAWN * (uint32_t)n + 32, to[0], to[1], to[2]);
    w32(f->b + s + SPAWN * (uint32_t)(n + 1), 1);
    point(f->b + s + SPAWN * (uint32_t)(n + 1) + 32, out[0], out[1], out[2]);
    d += CMD * (uint32_t)at;
    if (command(f, d, C_SKATE, 0, (uint32_t)n + 1, 0, 0, 0)) return -1;     /* the first player */
    w32(f->b + u32(f->b + d), v);
    w32(f->b + d + 32, JNM_PAIR | (uint32_t)n);             /* a fourth thing it's told, that the game never reads; and a fifth */
    w32(f->b + d + 36, JNM_CAM | (uint32_t)nc);
    return n;
}

int jnm_line_shut(JMFile *f, int i)
{
    uint32_t heard[64], o, w, e;
    int nh = 0, k, j, c = list(f->b, f->n, B_LISTEN, CMD, &o), nw, ne, left;
    uint32_t q;
    for (k = 0; k < c; k++) {                               /* the flags it sets */
        const uint8_t *r = f->b + o + CMD * k;
        const uint32_t p = u32(r + 8), m = u32(r + 12);
        if (u32(r + 16) != C_LINE_CROSSED || u32(r + 28) != (uint32_t)i || !p || m > 1000 || (size_t)p + 4 * m > f->n) continue;
        for (q = 0; q < m && nh < 64; q++) if (!(u32(f->b + p + 4 * q) & 7)) heard[nh++] = u32(f->b + p + 4 * q) >> 3 & 0xFFFF;
    }
    unhear(f, i);
    nw = list(f->b, f->n, B_WAITED, CMD, &w); ne = list(f->b, f->n, B_EXITS, EXIT, &e);
    for (k = 0; k < nw; k++) {                              /* those that left when one was, which nothing sets now */
        uint8_t *r = f->b + w + CMD * k;
        const uint32_t x = u32(r + 20);
        if (u32(r + 16) != C_LEAVE) continue;
        for (j = 0; j < nh && !(has_flag(f, r, 0, heard[j]) && !is_set(f, heard[j])); j++) ;
        if (j == nh) continue;
        w32(r + 16, C_NONE);
        for (left = j = 0; j < nw; j++) left |= u32(f->b + w + CMD * j + 16) == C_LEAVE && u32(f->b + w + CMD * j + 20) == x;
        if (!left && x < (uint32_t)ne) w32(f->b + e + EXIT * x, 0);
    }
    nw = list(f->b, f->n, B_DO, CMD, &w);
    for (k = 0; k < nw; k++) {                              /* nor skates off, or is watched by its camera */
        uint8_t *r = f->b + w + CMD * k;
        if (u32(r + 16) != C_SKATE) continue;
        for (j = 0; j < nh && !(has_flag(f, r, 0, heard[j]) && !is_set(f, heard[j])); j++) ;
        if (j == nh) continue;
        w32(r + 16, C_NONE);
        if ((u32(r + 36) & 0xFFFF0000u) != JNM_CAM) continue;
        c = list(f->b, f->n, B_START, CMD, &o);
        for (j = 0; j < c; j++) {
            uint8_t *z = f->b + o + CMD * j;
            if (u32(z + 16) == C_PUT_CAMERA && u32(z + 20) == (u32(r + 36) & 0xFFFF)) { w32(z + 16, C_NONE); w32(z + 32, JNM_CAM); }
        }
    }
    return 0;
}

int jnm_line_out(JMFile *f, int i, int to, int spawn)
{
    uint32_t o;
    int k, c, put = 0;
    unhear(f, i);
    c = list(f->b, f->n, B_START, CMD, &o);
    for (k = 0; k < c; k++) put |= u32(f->b + o + CMD * k + 16) == C_PUT_LINE && u32(f->b + o + CMD * k + 20) == (uint32_t)i && !u32(f->b + o + CMD * k + 4);
    return (!put && put_out(f, i)) || lead(f, i, to, spawn) ? -1 : 0;
}

int jnm_leads_to(const uint8_t *b, size_t n, int no)
{
    uint32_t o;
    int i, c = list(b, n, B_EXITS, EXIT, &o);
    for (i = 0; i < c; i++) if (u32(b + o + EXIT * i) >= 251 && u32(b + o + EXIT * i) <= 253 && u32(b + o + EXIT * i + 4) % 100 == (uint32_t)no % 100) return 1;
    return 0;
}

int jnm_spawn(const uint8_t *b, size_t n, int k, float at[3])
{
    uint32_t o;
    int j;
    if (k < 0 || k >= list(b, n, B_SPAWNS, SPAWN, &o)) return -1;
    o += SPAWN * (uint32_t)k;
    for (j = 0; j < 3; j++) { uint32_t v = u32(b + o + (u32(b + o) == 1 ? 32 : 8) + 4 * j); memcpy(&at[j], &v, 4); }
    return (int)u32(b + o);
}

int jnm_way_in(const uint8_t *b, size_t n)
{
    float at[3];
    int k, kind;
    for (k = 0; (kind = jnm_spawn(b, n, k, at)) >= 0; k++) if (kind == 2) return k;
    return 0;
}
