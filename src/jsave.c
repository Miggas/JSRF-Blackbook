/* m70: the game's save: see jsave.h */
#include <stdlib.h>
#include <string.h>
#include "jsave.h"

enum { SIGN = 20, HEAD = 0x4C, INFO = 0x1C, KEY = 0x50, SLOT = KEY + JV_DATA + 8, FILE_N = SIGN + HEAD + 3 * SLOT };
enum { CHAPTER_FLAGS = 0x14, GLOBAL_FLAGS = 0x54, SPECIAL_FLAGS = 0x94, SPAWNED = 0xD4, COLLECTED = 0xF4, HELD = 0x114, TAGS = 0x174,
       OBJECTIVES = 0x2A18, SCORES = 0x2A98, TIMERS = 0x3498 };

const char *const jv_chars[JV_CHARS] = { "Beat", "Corn", "Gum", "Combo", "Rhyth", "Soda", "Yoyo", "NT 3000", "Garam", "Boogie", "Cube", "Love Shocker",
    "Poison Jam", "Noise Tank", "Immortal", "Doom Rider", "Rapid 99", "Pots", "Gouji", "Roboy", "Clutch", "Jazz", "A. KU. MU", "Zero Beat" };

uint32_t jv_u32(const uint8_t *d, int at) { return d[at] | d[at + 1] << 8 | d[at + 2] << 16 | (uint32_t)d[at + 3] << 24; }
void jv_put(uint8_t *d, int at, uint32_t v) { d[at] = (uint8_t)v; d[at + 1] = (uint8_t)(v >> 8); d[at + 2] = (uint8_t)(v >> 16); d[at + 3] = (uint8_t)(v >> 24); }
static int bit(const uint8_t *d, int at, int k) { return d[at + k / 8] >> k % 8 & 1; }
static void set_bit(uint8_t *d, int at, int k, int on) { d[at + k / 8] = (uint8_t)((d[at + k / 8] & ~(1 << k % 8)) | (on ? 1 << k % 8 : 0)); }

/* ---- the signature: HMAC-SHA1 of all after it, the key zeros ---- */

typedef struct { uint32_t h[5]; uint8_t b[64]; uint64_t n; } Sha;

static void sha_block(Sha *s, const uint8_t *p)
{
    uint32_t w[80], a = s->h[0], b = s->h[1], c = s->h[2], d = s->h[3], e = s->h[4], t;
    int i;
    for (i = 0; i < 16; i++) w[i] = (uint32_t)p[4 * i] << 24 | p[4 * i + 1] << 16 | p[4 * i + 2] << 8 | p[4 * i + 3];
    for (; i < 80; i++) { t = w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16]; w[i] = t << 1 | t >> 31; }
    for (i = 0; i < 80; i++) {
        t = i < 20 ? ((b & c) | (~b & d)) + 0x5A827999u : i < 40 ? (b ^ c ^ d) + 0x6ED9EBA1u
          : i < 60 ? ((b & c) | (b & d) | (c & d)) + 0x8F1BBCDCu : (b ^ c ^ d) + 0xCA62C1D6u;
        t += (a << 5 | a >> 27) + e + w[i];
        e = d; d = c; c = b << 30 | b >> 2; b = a; a = t;
    }
    s->h[0] += a; s->h[1] += b; s->h[2] += c; s->h[3] += d; s->h[4] += e;
}

static void sha_start(Sha *s)
{
    static const uint32_t h[5] = { 0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u };
    memcpy(s->h, h, sizeof h);
    s->n = 0;
}

static void sha_add(Sha *s, const uint8_t *p, size_t n)
{
    while (n--) { s->b[s->n++ % 64] = *p++; if (s->n % 64 == 0) sha_block(s, s->b); }
}

static void sha_end(Sha *s, uint8_t out[20])
{
    const uint64_t bits = s->n * 8;
    uint8_t one = 0x80, zero = 0, len[8];
    int i;
    sha_add(s, &one, 1);
    while (s->n % 64 != 56) sha_add(s, &zero, 1);
    for (i = 0; i < 8; i++) len[i] = (uint8_t)(bits >> (56 - 8 * i));
    sha_add(s, len, 8);
    for (i = 0; i < 20; i++) out[i] = (uint8_t)(s->h[i / 4] >> (24 - 8 * (i % 4)));
}

static void sign(const uint8_t *p, size_t n, uint8_t out[20])
{
    uint8_t pad[64], in[20];
    Sha s;
    memset(pad, 0x36, sizeof pad);
    sha_start(&s); sha_add(&s, pad, 64); sha_add(&s, p, n); sha_end(&s, in);
    memset(pad, 0x5C, sizeof pad);
    sha_start(&s); sha_add(&s, pad, 64); sha_add(&s, in, 20); sha_end(&s, out);
}

/* ---- the scrambling: each slot has its own key: eight sums of the bits set, how far 32 bytes in turn are rotated, the order of each eight
 * bytes, and of each byte's bits. The key read is kept, but for the sums. ---- */

static int rotation(const uint8_t *key, size_t i) { const int r = (int8_t)key[32 + (i & 31)], a = abs(r) & 7; return r < 0 ? a : (8 - a) & 7; }   /* to the left, to unscramble */
static uint8_t left(uint8_t v, int by) { return (uint8_t)(v << by | v >> (8 - by)); }
static int ones(uint8_t v) { int n = 0; for (; v; v &= (uint8_t)(v - 1)) n++; return n; }

static int key_ok(const uint8_t *key)
{
    int lanes = 0, bits = 0, k;
    for (k = 0; k < 8; k++) { if (key[64 + k] > 7 || key[72 + k] > 7) return 0; lanes |= 1 << key[64 + k]; bits |= 1 << key[72 + k]; }
    return lanes == 255 && bits == 255;
}

static int open_slot(const uint8_t *f, uint8_t *out, uint8_t tail[8])
{
    uint32_t sum[8] = { 0 };
    size_t i;
    int k;
    if (!key_ok(f)) return 0;
    for (i = 0; i < JV_DATA + 8; i++) {
        const size_t to = f[64 + (i & 7)] + (i & ~(size_t)7);
        const uint8_t v = left(f[KEY + i], rotation(f, to));
        uint8_t o = 0;
        sum[i & 7] += (uint32_t)ones(f[KEY + i]);
        for (k = 0; k < 8; k++) o |= (uint8_t)((v >> f[72 + k] & 1) << k);
        if (to < JV_DATA) out[to] = o;
        else tail[to - JV_DATA] = o;
    }
    for (k = 0; k < 8; k++) if (sum[k] != jv_u32(f, 4 * k)) return 0;
    return 1;
}

static void close_slot(uint8_t *f, const uint8_t *in, const uint8_t tail[8])
{
    uint32_t sum[8] = { 0 };
    size_t i;
    int k;
    for (i = 0; i < JV_DATA + 8; i++) {
        const size_t from = f[64 + (i & 7)] + (i & ~(size_t)7);
        const uint8_t v = from < JV_DATA ? in[from] : tail[from - JV_DATA];
        uint8_t o = 0;
        for (k = 0; k < 8; k++) o |= (uint8_t)((v >> k & 1) << f[72 + k]);
        f[KEY + i] = left(o, (8 - rotation(f, from)) & 7);
        sum[i & 7] += (uint32_t)ones(f[KEY + i]);
    }
    for (k = 0; k < 8; k++) jv_put(f, 4 * k, sum[k]);
}

int jv_read(const uint8_t *b, size_t n, JSave *s)
{
    uint8_t mine[20], tail[8];
    int i;
    memset(s, 0, sizeof *s);
    if (n != FILE_N || memcmp(b + SIGN, "JSRF", 4)) return -1;
    s->file = (uint8_t *)malloc(n);
    memcpy(s->file, b, n);
    s->n = n;
    sign(b + SIGN, n - SIGN, mine);
    s->ours = !memcmp(mine, b, 20);
    for (i = 0; i < 3; i++) {
        s->used[i] = jv_u32(b, SIGN + INFO + 16 * i) != 0;
        s->good[i] = open_slot(b + SIGN + HEAD + i * SLOT, s->slot[i], tail);
    }
    return 0;
}

void jv_free(JSave *s) { free(s->file); memset(s, 0, sizeof *s); }

uint8_t *jv_write(const JSave *s)
{
    uint8_t *f = (uint8_t *)malloc(s->n);
    int i;
    memcpy(f, s->file, s->n);
    for (i = 0; i < 3; i++) {
        uint8_t was[JV_DATA], tail[8], *at = f + SIGN + HEAD + i * SLOT;
        if (!s->used[i] || !s->good[i] || !open_slot(at, was, tail) || !memcmp(was, s->slot[i], JV_DATA)) continue;    /* as it was */
        close_slot(at, s->slot[i], tail);
        jv_put(f, SIGN + INFO + 16 * i + 4, jv_u32(s->slot[i], JV_CHAPTER));
        jv_put(f, SIGN + INFO + 16 * i + 8, jv_u32(s->slot[i], JV_FRAMES) / 60);
    }
    if (memcmp(f, s->file, s->n)) sign(f + SIGN, s->n - SIGN, f);
    return f;
}

/* ---- what's in a slot ---- */

static void pick_what_one_has(uint8_t *d)       /* a graffiti picked whose soul is gone: the first of its size */
{
    int k;
    for (k = 0; k < 5; k++) {
        const uint32_t id = jv_u32(d, JV_PICKED + 4 * k);
        if (!jv_u32(d, JV_CUSTOM + 4 * k) && id < 256 && !bit(d, COLLECTED, (int)id)) jv_put(d, JV_PICKED + 4 * k, (uint32_t)(28 * k));
    }
}

int jv_soul(const uint8_t *d, int soul) { return bit(d, COLLECTED, soul); }

void jv_set_soul(uint8_t *d, int soul, int has)
{
    set_bit(d, SPAWNED, soul, 1);               /* it stays put out: what brings one out may have been done, and not come again */
    set_bit(d, COLLECTED, soul, has);
    set_bit(d, HELD, soul, has);
    if (!has) pick_what_one_has(d);
}

/* the flags kept through the chapters, by the first chapter whose missions set them: who has joined (10 to 14), the gangs beaten (15 to 17) and
 * the streets the rivals have painted over (21 to 28) */
static int flag_chapter(int k) { return k == 10 ? 2 : k == 11 ? 4 : k == 13 || k == 14 ? 6 : 7; }
static int joined_flag(int who) { return who == 4 ? 10 : who == 9 ? 11 : who == 10 ? 12 : who == 21 ? 13 : who == 5 ? 14 : 0; }

int jv_char(const uint8_t *d, int who) { return bit(d, JV_UNLOCKED, who); }

void jv_set_char(uint8_t *d, int who, int has)
{
    const int k = joined_flag(who);
    set_bit(d, JV_UNLOCKED, who, has);
    /* unless their own chapter is still to come: there, the story counts on meeting them */
    if (k) set_bit(d, GLOBAL_FLAGS, k, has && (int)jv_u32(d, JV_CHAPTER) > flag_chapter(k));
}

int jv_tape(const uint8_t *d, int tape) { return bit(d, SPECIAL_FLAGS, tape); }

void jv_set_tape(uint8_t *d, int tape, int has)
{
    int k;
    set_bit(d, SPECIAL_FLAGS, tape, has);
    for (k = 0; k < 5; k++) set_bit(d, SPECIAL_FLAGS, 32 + 5 * tape + k, has);
}

int jv_stage_index(int stage)
{
    static const int8_t at[4][5] = { { 1, -1, -1, -1, -1 }, { 2, 3, 4, 5, -1 }, { 6, 7, 8, 9, 10 }, { 11, 12, 13, 14, 15 } };
    return stage < 0 || stage > 34 || stage % 10 > 4 ? -1 : at[stage / 10][stage % 10];
}

/* three bits a mark, 7 when it isn't sprayed, 0 when the player did; ten marks at most */
static uint32_t marks(int type) { static const int n[6] = { 1, 1, 3, 6, 10, 3 }; return (1u << 3 * n[type]) - 1; }
static int tag_at(int index, int tag) { return TAGS + (index * JV_TAGS + tag) * 8; }

int jv_tag(const uint8_t *d, int index, int tag, int type) { return !(jv_u32(d, tag_at(index, tag)) & marks(type)); }
void jv_set_tag(uint8_t *d, int index, int tag, int type, int on) { jv_put(d, tag_at(index, tag), on ? ~marks(type) : 0xFFFFFFFFu); }
void jv_clear_tags(uint8_t *d, int index) { memset(d + tag_at(index, 0), 0xFF, JV_TAGS * 8); }

int jv_has_run(int index, int run)
{
    if (index < 2 || index > 15 || index == 13) return 0;
    return run < 2 || (index == 3 || index == 4 || index == 8 || index == 9 || index == 12 || index == 14) == (run == 2);
}

static int score_at(int index, int run, int row) { return SCORES + ((index * 4 + run) * 5 + row) * 8; }

JScore jv_score(const uint8_t *d, int index, int run, int row)
{
    const int at = score_at(index, run, row);
    const JScore v = { jv_u32(d, at), d[at + 4], d[at + (run == 1 ? 5 : 6)] };
    return v;
}

void jv_set_score(uint8_t *d, int index, int run, int row, JScore v)
{
    const int at = score_at(index, run, row);
    jv_put(d, at, v.score);
    d[at + 4] = (uint8_t)v.who;
    d[at + (run == 1 ? 5 : 6)] = (uint8_t)v.rank;
}

void jv_sort_scores(uint8_t *d)                 /* the best first; alike ones stay in their order */
{
    int s, run, i, j;
    for (s = 0; s < JV_STAGES; s++) for (run = 0; run < 4; run++) for (i = 1; i < 5; i++) for (j = i; j; j--) {
        uint8_t *a = d + score_at(s, run, j - 1), *b = a + 8, t[8];
        if (run == 1 ? jv_u32(a, 0) >= jv_u32(b, 0) : jv_u32(a, 0) <= jv_u32(b, 0)) break;
        memcpy(t, a, 8); memcpy(a, b, 8); memcpy(b, t, 8);
    }
}

int jv_has_opening(int chapter) { return chapter > 1 && chapter < 9; }

void jv_go(uint8_t *d, int chapter, int opening, int clear)
{
    /* who joins on the way and nowhere later, by the last chapter they can */
    static const struct { int who, chapter; } joins[] = { { 0, 1 }, { 3, 1 }, { 8, 3 }, { 20, 7 } };
    const int from = (int)jv_u32(d, JV_CHAPTER);
    int k;
    jv_put(d, JV_CHAPTER, (uint32_t)chapter);
    jv_put(d, JV_MISSION, opening && jv_has_opening(chapter) ? 96 : chapter == 5 ? 510 : 0);
    jv_put(d, JV_SPAWN, 0);
    memset(d + CHAPTER_FLAGS, 0, 64);           /* the game forgets these at each chapter */
    memset(d + TIMERS, 0, 8);
    memcpy(d + HELD, d + COLLECTED, 32);        /* in chapter 7 they can be stolen */
    for (k = 0; k < (int)(sizeof joins / sizeof joins[0]); k++) if (chapter > joins[k].chapter) set_bit(d, JV_UNLOCKED, joins[k].who, 1);
    set_bit(d, JV_UNLOCKED, 6, chapter < 4 || chapter >= 8);          /* Yoyo is away from chapter 4 until chapter 7 is over */
    set_bit(d, GLOBAL_FLAGS, 1, 1);             /* the first tutorial is over */
    set_bit(d, GLOBAL_FLAGS, 20, 0);            /* no police about */
    for (k = 10; k < 29; k++) if (k != 18 && k != 19 && k != 20 && chapter <= flag_chapter(k)) set_bit(d, GLOBAL_FLAGS, k, 0);
    if (chapter > 3) d[OBJECTIVES] = 0xFF, d[OBJECTIVES + 1] |= 3;     /* the ten switches of the sewers, in chapter 3 */
    if (chapter <= from) memset(d + OBJECTIVES + 4, 0, 124);           /* what's to destroy is there again */
    if (chapter <= 3) memset(d + OBJECTIVES, 0, 4);
    if (clear) for (k = 1; k < JV_STAGES; k++) jv_clear_tags(d, k);
}
