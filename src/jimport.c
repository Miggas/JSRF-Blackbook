/* m63: a stage from an .obj: see jimport.h */
#include "jimport.h"
#include "jgmarks.h"
#include "jstage.h"
#include "jstgmake.h"
#include "jtex.h"
#include "jway.h"
#include "jzones.h"
#include "util.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "stb_image.h"

enum { FLOOR = 1, WALL = 4, STAIRS = 16, WALLRIDE = 32, PIPE = 128, CEILING = 256, UNTOUCHABLE = 512, RAMP = 8192 };
enum { CORNERS = 256, FACES = 300 };            /* a collision model's: the game's have no more corners */
enum { MODEL_FACES = 5000, MODELS = 220 };      /* a stage model's, and about how many of them */
enum { TEXTURES = 240, PER_FILE = 80, FILE_SIZE = 2 << 20 };        /* the game: 500 at once with everybody's, 100 a file; its files are of 2 MB */

typedef struct { float p[3][3], uv[3][2], n[3][3]; int mat; } Tri;
typedef struct { float p[3][3]; uint32_t surf; } Solid;

/* ---- from the file's space to the game's ---- */

/* the game's is the other way round: a mirror's. The tool's old exports were as the game has them */
static void place(const JObj *o, const JIOpt *p, const float a[3], float out[3], float scale)
{
    const float y = p->zup ? a[2] : a[1], z = p->zup ? -a[1] : a[2];
    out[0] = (p->mirror ? -a[0] : a[0]) * scale;
    out[1] = y * scale;
    out[2] = (o->first == 2 ? z : -z) * scale;
}
static int turned(const JIOpt *p) { return !p->mirror; }        /* a mirror turns faces round; so were the old exports' */

void jimp_box(const JObj *o, const JIOpt *p, float lo[3], float hi[3])
{
    int i, j, k;
    for (k = 0; k < 3; k++) { lo[k] = 1e30f; hi[k] = -1e30f; }
    for (i = 0; i < o->nt; i++) for (j = 0; j < 3; j++) {
        float a[3];
        place(o, p, o->v[o->t[i].v[j]], a, p->scale);
        for (k = 0; k < 3; k++) { lo[k] = fminf(lo[k], a[k]); hi[k] = fmaxf(hi[k], a[k]); }
    }
    if (!o->nt) for (k = 0; k < 3; k++) lo[k] = hi[k] = 0;
}

float jimp_scale(const JObj *o)
{
    const JIOpt p = { 1, 0, 0, 0, 0, 0 };
    float lo[3], hi[3];
    jimp_box(o, &p, lo, hi);
    return o->first || fmaxf(hi[0] - lo[0], fmaxf(hi[1] - lo[1], hi[2] - lo[2])) > 800 ? 1.0f : 10.0f;
}

/* ---- what a face is ---- */

static int in_name(const char *s, const char *w)    /* small and big letters alike */
{
    const size_t n = strlen(w);
    size_t i;
    for (; *s; s++) {
        for (i = 0; i < n && tolower((unsigned char)s[i]) == w[i]; i++) ;
        if (i == n) return 1;
    }
    return 0;
}

static int starts(const char *s, const char *w) { while (*w && tolower((unsigned char)*s) == *w) { s++; w++; } return !*w; }
static int is_word(const char *s, const char *w) { return starts(s, w) && !isalpha((unsigned char)s[strlen(w)]); }

enum { K_SEEN = 1, K_SOLID = 2, K_SPAWN = 4 };
typedef struct { int kind, surf, exact; } Kind;     /* surf: -1 by the way it faces; exact: that, however it does */
static Kind kind_of(const char *mat, const char *obj)
{
    const char *const s[2] = { mat, obj };
    Kind k = { K_SEEN | K_SOLID, -1, 0 };
    int i;
    for (i = 1; i >= 0; i--) {                      /* the material's word over the object's */
        const char *q = s[i];
        if (starts(q, "surf_") && isdigit((unsigned char)q[5])) { k.kind = K_SOLID; k.surf = atoi(q + 5) & 0xFFFF; k.exact = 1; continue; }
        if (starts(q, "shadows_")) k.kind = 0;     /* the tool's own export: the shapes shadows are cast by */
        if (starts(q, "spawn") || is_word(q, "start")) k.kind = K_SPAWN;
        else if (in_name(q, "nocol") || in_name(q, "no_col") || in_name(q, "no-col") || in_name(q, "ghost")) k.kind = K_SEEN;
        else if (in_name(q, "collision") || in_name(q, "collider") || starts(q, "col_")) k.kind = K_SOLID;
        if (in_name(q, "halfpipe") || in_name(q, "half_pipe") || in_name(q, "half-pipe") || in_name(q, "quarterpipe")) k.surf = PIPE;
        else if (in_name(q, "wallride") || in_name(q, "billboard")) k.surf = WALLRIDE;
        else if (in_name(q, "stairs")) k.surf = STAIRS;
        else if (in_name(q, "untouchable")) k.surf = UNTOUCHABLE;
        else if (in_name(q, "ramp")) k.surf = RAMP;
    }
    return k;
}

/* by the way it faces, as nearly all of the game's own are; what a name says only where it can be so */
static uint32_t surface(int says, int exact, float up)
{
    if (says >= 0 && exact) return (uint32_t)says;
    if (says == PIPE || says == UNTOUCHABLE) return (uint32_t)says;
    if (up > 0.65f) return says == STAIRS || says == RAMP ? (uint32_t)says : FLOOR;
    if (up < -0.5f) return CEILING;
    return says == WALLRIDE ? WALLRIDE : WALL;
}

static float facing(const float p[3][3], float n[3])        /* the way it faces; twice how big it is */
{
    float a[3], b[3], l;
    int k;
    for (k = 0; k < 3; k++) { a[k] = p[1][k] - p[0][k]; b[k] = p[2][k] - p[0][k]; }
    n[0] = a[1] * b[2] - a[2] * b[1]; n[1] = a[2] * b[0] - a[0] * b[2]; n[2] = a[0] * b[1] - a[1] * b[0];
    l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    for (k = 0; k < 3; k++) n[k] = l > 0 ? n[k] / l : 0;
    return l;
}

typedef struct { Tri *t; int nt; Solid *s; int ns; float spawn[3]; int nspawn; } Faces;

static int more(void **p, int n, size_t size)
{
    void *q;
    if (n & (n - 1)) return 0;
    if (!(q = realloc(*p, size * (size_t)(n ? 2 * n : 64)))) return -1;
    *p = q;
    return 0;
}
/* lists that double from 64 */
#define ROOM(p, n) ((n) >= 64 || !(n) ? more((void **)&(p), n, sizeof *(p)) : 0)

/* its faces sorted: seen, solid. all: every one is solid and none seen (a collision file) */
static int faces_of(const JObj *o, const JIOpt *p, int all, int solids, Faces *f)
{
    const int turn = turned(p);
    int i, j, k, side;
    for (i = 0; i < o->nt; i++) {
        const JOTri *t = &o->t[i];
        const char *mat = t->mat >= 0 ? o->m[t->mat].name : "";
        Kind kd = kind_of(mat, t->obj >= 0 ? o->o[t->obj] : "");
        Tri a;
        float n[3];
        if (all) kd.kind = K_SOLID;
        for (j = 0; j < 3; j++) {
            const int c = turn && j ? 3 - j : j;
            place(o, p, o->v[t->v[c]], a.p[j], p->scale);
            a.uv[j][0] = a.uv[j][1] = 0;
            if (t->t[c] >= 0) { a.uv[j][0] = o->vt[t->t[c]][0]; a.uv[j][1] = 1 - o->vt[t->t[c]][1]; }
        }
        if (kd.kind == K_SPAWN) { for (j = 0; j < 3; j++) { for (k = 0; k < 3; k++) f->spawn[k] += a.p[j][k]; f->nspawn++; } continue; }
        if (facing((const float (*)[3])a.p, n) < 1e-3f) continue;       /* nothing of it */
        for (side = 0; side < 1 + p->both; side++) {
            if (side) {                             /* its back */
                float x[3], u[2];
                memcpy(x, a.p[1], 12); memcpy(a.p[1], a.p[2], 12); memcpy(a.p[2], x, 12);
                memcpy(u, a.uv[1], 8); memcpy(a.uv[1], a.uv[2], 8); memcpy(a.uv[2], u, 8);
                for (k = 0; k < 3; k++) n[k] = -n[k];
            }
            if (kd.kind & K_SOLID && solids) {
                Solid *s;
                if (ROOM(f->s, f->ns)) return -1;
                s = &f->s[f->ns++];
                memcpy(s->p, a.p, sizeof s->p);
                s->surf = surface(kd.surf, kd.exact, n[1]);
                if (!s->surf) f->ns--;              /* one to pass through */
            }
            if (!(kd.kind & K_SEEN) || all) continue;
            for (j = 0; j < 3; j++) {
                const int c = turn && j ? 3 - j : j;
                memcpy(a.n[j], n, 12);
                if (t->n[c] >= 0 && !p->both) {     /* a smooth one's own */
                    float q[3], l;
                    place(o, p, o->vn[t->n[c]], q, 1);
                    l = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]);
                    if (l > 0.1f) for (k = 0; k < 3; k++) a.n[j][k] = q[k] / l;
                }
                if (t->t[c] < 0) {                  /* no place on a texture: by where it is, one each 64 */
                    const float *q = a.p[j];
                    a.uv[j][0] = (fabsf(n[1]) > 0.7f || fabsf(n[2]) > fabsf(n[0]) ? q[0] : q[2]) / 64;
                    a.uv[j][1] = (fabsf(n[1]) > 0.7f ? q[2] : -q[1]) / 64;
                }
            }
            a.mat = t->mat;
            if (ROOM(f->t, f->nt)) return -1;
            f->t[f->nt++] = a;
        }
    }
    return 0;
}

/* ---- textures ---- */

typedef struct { uint8_t *b; size_t n; int see; uint32_t id; char from[1024]; } Tex;

/* an image made size x size, each place the mean of what it covers */
static uint8_t *fitted(const uint8_t *px, int w, int h, int size)
{
    uint8_t *o = (uint8_t *)malloc((size_t)size * (size_t)size * 4);
    int x, y, k;
    if (!o) return NULL;
    for (y = 0; y < size; y++) for (x = 0; x < size; x++) {
        const float x0 = (float)x * (float)w / (float)size, x1 = (float)(x + 1) * (float)w / (float)size, y0 = (float)y * (float)h / (float)size, y1 = (float)(y + 1) * (float)h / (float)size;
        float c[4] = { 0, 0, 0, 0 }, all = 0, solid = 0;
        int i, j;
        if (x1 - x0 < 1 && y1 - y0 < 1) {           /* made bigger: between the four round it */
            const float fx = fmaxf((x0 + x1) / 2 - 0.5f, 0), fy = fmaxf((y0 + y1) / 2 - 0.5f, 0);
            const int a = (int)fx, b = (int)fy, a1 = a + 1 < w ? a + 1 : a, b1 = b + 1 < h ? b + 1 : b;
            const float s = fx - (float)a, t = fy - (float)b;
            for (k = 0; k < 4; k++)
                o[4 * ((size_t)y * size + x) + k] = (uint8_t)(((float)px[4 * ((size_t)b * w + a) + k] * (1 - s) + (float)px[4 * ((size_t)b * w + a1) + k] * s) * (1 - t)
                    + ((float)px[4 * ((size_t)b1 * w + a) + k] * (1 - s) + (float)px[4 * ((size_t)b1 * w + a1) + k] * s) * t + 0.5f);
            continue;
        }
        for (j = (int)y0; j < h && (float)j < y1; j++) for (i = (int)x0; i < w && (float)i < x1; i++) {
            const uint8_t *q = px + 4 * ((size_t)j * w + i);
            const float a = (fminf(x1, (float)i + 1) - fmaxf(x0, (float)i)) * (fminf(y1, (float)j + 1) - fmaxf(y0, (float)j));
            for (k = 0; k < 3; k++) c[k] += (float)q[k] * a * ((float)q[3] + 0.01f);
            c[3] += (float)q[3] * a; solid += a * ((float)q[3] + 0.01f); all += a;
        }
        for (k = 0; k < 3; k++) o[4 * ((size_t)y * size + x) + k] = (uint8_t)fminf(255, solid > 0 ? c[k] / solid + 0.5f : 0);
        o[4 * ((size_t)y * size + x) + 3] = (uint8_t)fminf(255, all > 0 ? c[3] / all + 0.5f : 255);
    }
    return o;
}

/* a material's: its file's image, or its colour. *lost: the file can't be read. 0, -1 no memory */
static int texture(const JOMat *m, const JIOpt *p, uint32_t id, Tex *t, int *lost)
{
    uint8_t *px = NULL, *sq;
    int w = 0, h = 0, c, size = 64, i, thin = 0;
    char *b = NULL;
    size_t n;
    *lost = 0;
    if (m && m->map[0]) {
        if (is_file(m->map) && (b = read_file(m->map, &n)) && n < 0x7FFFFFFF) px = stbi_load_from_memory((const stbi_uc *)b, (int)n, &w, &h, &c, 4);
        free(b);
        *lost = !px;
    }
    if (px) {
        const int big = w > h ? w : h;
        for (size = 32; size < p->texmost && (float)size * 1.42f < (float)big; size *= 2) ;
        sq = w == size && h == size ? (uint8_t *)malloc((size_t)size * (size_t)size * 4) : fitted(px, w, h, size);
        if (sq && w == size && h == size) memcpy(sq, px, (size_t)size * (size_t)size * 4);
        stbi_image_free(px);
    } else if ((sq = (uint8_t *)malloc(64 * 64 * 4)))
        for (i = 0; i < 64 * 64; i++) {
            for (c = 0; c < 3; c++) sq[4 * i + c] = (uint8_t)(255 * powf(fminf(1, fmaxf(0, m ? m->kd[c] : 0.8f)), 1 / 2.2f) + 0.5f);     /* a material's colour is of light, not of a picture */
            sq[4 * i + 3] = 255;
        }
    if (!sq) return -1;
    if (m && m->d > 0.01f && m->d < 0.99f) for (i = 0; i < size * size; i++) sq[4 * i + 3] = (uint8_t)((float)sq[4 * i + 3] * m->d);
    for (i = 0; i < size * size; i++) thin += sq[4 * i + 3] < 200;
    t->see = thin > size * size / 500;
    t->id = id;
    t->b = jt_make(id, sq, size, t->see, &t->n);
    free(sq);
    return t->b ? 0 : -1;
}

/* ---- the stage models ---- */

typedef struct { int tex, x, z, i; } Key;           /* a face: its texture, the square it's in, its number */
static int by_key(const void *a, const void *b)
{
    const Key *p = (const Key *)a, *q = (const Key *)b;
    return p->tex != q->tex ? p->tex - q->tex : p->x != q->x ? p->x - q->x : p->z != q->z ? p->z - q->z : p->i - q->i;
}

/* the faces as models: each of one texture, in one square, of so many faces at most */
static int models(const Faces *f, const Tex *tex, int ntex, const int *of_mat, const float light[3], JMBuf *place, JIOut *out)
{
    Key *k = (Key *)malloc(sizeof *k * (size_t)(f->nt + 1));
    JMVert *v = (JMVert *)malloc(sizeof *v * 3 * MODEL_FACES);
    uint16_t *ix = (uint16_t *)malloc(sizeof *ix * 3 * MODEL_FACES);
    int *hash = (int *)malloc(sizeof *hash * 65536), i, j, n, bad = !k || !v || !ix || !hash, t;
    float square = 1024;
    JMBuf d = { 0 }, tx = { 0 };
    int intx = 0;
    while (!bad) {
        for (i = 0; i < f->nt; i++) {
            const Tri *a = &f->t[i];
            k[i].tex = of_mat[a->mat + 1];
            k[i].x = (int)floorf((a->p[0][0] + a->p[1][0] + a->p[2][0]) / 3 / square);
            k[i].z = (int)floorf((a->p[0][2] + a->p[1][2] + a->p[2][2]) / 3 / square);
            k[i].i = i;
        }
        qsort(k, (size_t)f->nt, sizeof *k, by_key);
        for (i = n = 0; i < f->nt; i++) n += !i || k[i].tex != k[i - 1].tex || k[i].x != k[i - 1].x || k[i].z != k[i - 1].z;
        if (n <= MODELS || n <= ntex + 8 || square > 60000) break;
        square *= 1.5f;
    }
    for (i = 0; !bad && i < f->nt; ) {
        int nv = 0, nt = 0;
        t = k[i].tex;
        memset(hash, 0xFF, sizeof *hash * 65536);
        for (j = i; j < f->nt && nt < MODEL_FACES && k[j].tex == t && k[j].x == k[i].x && k[j].z == k[i].z; j++) {
            const Tri *a = &f->t[k[j].i];
            int c;
            for (c = 0; c < 3; c++) {               /* its corners: each once */
                JMVert q;
                uint32_t h = 2166136261u, w[7];
                int e;
                memset(&q, 0, sizeof q);
                memcpy(q.p, a->p[c], 12); memcpy(q.uv, a->uv[c], 8);
                q.lit = floorf(jm_lit(a->n[c], light) * 512 + 0.5f) / 512;
                memcpy(w, &q, 24);
                for (e = 0; e < 6; e++) h = (h ^ w[e]) * 16777619u, h ^= h >> 13;
                for (h &= 65535; hash[h] >= 0 && memcmp(&v[hash[h]], &q, sizeof q); h = (h + 1) & 65535) ;
                if (hash[h] < 0) { hash[h] = nv; v[nv++] = q; }
                ix[3 * nt + c] = (uint16_t)hash[h];
            }
            nt++;
        }
        if (i && t != k[i - 1].tex && (d.n + tx.n > FILE_SIZE || intx >= PER_FILE) && out->ndat < JIMP_FILES - 1) {        /* a file is full: the next */
            jm_u32(&d, 0); jm_add(&d, tx.b, tx.n); jm_u32(&d, 0);
            bad |= d.bad || tx.bad;
            out->dat[out->ndat].b = d.b; out->dat[out->ndat++].n = d.n;
            free(tx.b); memset(&d, 0, sizeof d); memset(&tx, 0, sizeof tx); intx = 0;
        }
        if (!i || t != k[i - 1].tex) { jm_add(&tx, tex[t].b, tex[t].n); intx++; }
        jm_model(&d, out->models, tex[t].id, v, nv, ix, nt);
        jm_place(place, out->models++, tex[t].see);
        i = j;
    }
    jm_u32(&d, 0); jm_add(&d, tx.b, tx.n); jm_u32(&d, 0);
    bad |= d.bad || tx.bad || intx > 99;
    out->dat[out->ndat].b = d.b; out->dat[out->ndat++].n = d.n;
    free(tx.b); free(k); free(v); free(ix); free(hash);
    return bad ? -1 : 0;
}

/* ---- the collision ---- */

typedef struct { int first, n; } Part;
typedef struct { const Solid *s; int *at; Part *part; int nparts; int *area; int nareas; int bad; } Split;     /* at: the faces' order; area: the first part of each */

static int s_axis;
static const Solid *s_of;
static int by_middle(const void *a, const void *b)
{
    const float (*p)[3] = s_of[*(const int *)a].p, (*q)[3] = s_of[*(const int *)b].p;
    const float x = p[0][s_axis] + p[1][s_axis] + p[2][s_axis], y = q[0][s_axis] + q[1][s_axis] + q[2][s_axis];
    return x < y ? -1 : x > y ? 1 : *(const int *)a - *(const int *)b;
}
/* a part's corners, each once, and its faces by them: how many corners, more than CORNERS too many */
static int corners(const Solid *s, const int *at, int n, float (*v)[3], JMTri *t)
{
    int nv = 0, i, j, k;
    for (i = 0; i < n; i++) {
        for (j = 0; j < 3; j++) {
            for (k = nv - 1; k >= 0 && memcmp(v[k], s[at[i]].p[j], 12); k--) ;
            if (k < 0) {
                if (nv == CORNERS) return CORNERS + 1;
                memcpy(v[k = nv++], s[at[i]].p[j], 12);
            }
            t[i].c[j] = k;
        }
        t[i].surf = s[at[i]].surf;
    }
    return nv;
}
static void split(Split *z, int first, int n, int inarea)
{
    float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f }, v[CORNERS][3];
    JMTri t[FACES];
    int i, j, k;
    if (!inarea && n <= 10 * FACES) {               /* so many parts together: an area */
        if (ROOM(z->area, z->nareas)) { z->bad = 1; return; }
        z->area[z->nareas++] = z->nparts;
        inarea = 1;
    }
    if (n <= FACES && corners(z->s, z->at + first, n, v, t) <= CORNERS) {
        if (ROOM(z->part, z->nparts)) { z->bad = 1; return; }
        z->part[z->nparts].first = first; z->part[z->nparts++].n = n;
        return;
    }
    for (i = 0; i < n; i++) for (j = 0; j < 3; j++) for (k = 0; k < 3; k++) { const float x = z->s[z->at[first + i]].p[j][k]; lo[k] = fminf(lo[k], x); hi[k] = fmaxf(hi[k], x); }
    s_axis = hi[0] - lo[0] > hi[2] - lo[2] ? (hi[0] - lo[0] > hi[1] - lo[1] ? 0 : 1) : hi[2] - lo[2] > hi[1] - lo[1] ? 2 : 1;
    s_of = z->s;
    qsort(z->at + first, (size_t)n, sizeof *z->at, by_middle);
    split(z, first, n / 2, inarea);
    if (!z->bad) split(z, first + n / 2, n - n / 2, inarea);
}

/* the most faces the game would find about any place */
static int densest(const Solid *s, int n)
{
    const int step = n / 400 + 1;
    int i, j, k, most = 0;
    for (i = 0; i < n; i += step) {
        int c = 0;
        float m[3];
        for (k = 0; k < 3; k++) m[k] = (s[i].p[0][k] + s[i].p[1][k] + s[i].p[2][k]) / 3;
        for (j = 0; j < n; j++) {
            for (k = 0; k < 3; k++) {
                const float *a = s[j].p[0], *b = s[j].p[1], *d = s[j].p[2];
                if (fminf(a[k], fminf(b[k], d[k])) > m[k] + 100 || fmaxf(a[k], fmaxf(b[k], d[k])) < m[k] - 100) break;
            }
            c += k == 3;
        }
        if (c > most) most = c;
    }
    return most;
}

/* ---- the rails ---- */

static int rails(const JObj *o, const JIOpt *p, JSBin *b, JIOut *out)
{
    int i, j, k, x, z;
    for (i = 0; i < o->nl; i++) {
        const JOLine *l = &o->l[i];
        const char *nm = l->obj >= 0 ? o->o[l->obj] : "", *u = strrchr(nm, '_');
        uint32_t flags = in_name(nm, "concrete") ? 0x10000 : in_name(nm, "cable") ? 0x20000 : 0;
        float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
        JMBuf q = { 0 };
        JRail *nr = (JRail *)realloc(b->rail, sizeof *nr * (size_t)(b->nrail + 1)), *r;
        if (!nr) return -1;
        b->rail = nr;
        if (u && u[1] == 'x') flags = (uint32_t)strtoul(u + 2, NULL, 16);       /* the tool's own export: rail_12_x10001 */
        r = &nr[b->nrail];
        memset(r, 0, sizeof *r);
        for (j = 0; j < l->n; j++) {
            float a[3];
            place(o, p, o->v[o->lv[l->at + j]], a, p->scale);
            for (k = 0; k < 3; k++) { jm_f32(&q, a[k]); lo[k] = fminf(lo[k], a[k]); hi[k] = fmaxf(hi[k], a[k]); }
            jm_f32(&q, 0); jm_f32(&q, 1); jm_f32(&q, 0);
        }
        if (q.bad) { free(q.b); return -1; }
        r->pts.p = q.b; r->pts.n = q.n;
        for (k = 0; k < 4; k++) r->rest[k] = (uint8_t)(flags >> (8 * k));
        memcpy(r->rest + 4, lo, 12); memcpy(r->rest + 16, hi, 12);
        b->nrail++; out->rails++;
    }
    if (!b->nrail) return 0;
    b->list = (int **)calloc(1024, sizeof *b->list); b->nlist = (int *)calloc(1024, sizeof *b->nlist);
    if (!b->list || !b->nlist) return -1;
    for (i = 0; i < 1024; i++) {                    /* every square of 128 a rail is in (they come round every 32) has it on a list of its own */
        int *l = (int *)malloc(sizeof *l * (size_t)b->nrail), n = 0;
        if (!l) return -1;
        for (j = 0; j < b->nrail; j++) {
            float a[6];
            int in = 0;
            memcpy(a, b->rail[j].rest + 4, 24);
            for (x = (int)floorf((a[0] - 1) / 128); x <= (int)floorf((a[3] + 1) / 128) && !in; x++)
                for (z = (int)floorf((a[2] - 1) / 128); z <= (int)floorf((a[5] + 1) / 128) && !in; z++) in = (x & 31) == (i & 31) && (z & 31) == i >> 5;
            if (in) l[n++] = j;
        }
        if (!n) { free(l); continue; }
        b->list[b->nlists] = l; b->nlist[b->nlists] = n;
        b->slot[i] = b->nlists++;
    }
    return 0;
}

/* ---- where to start ---- */

typedef struct { float d, at[3]; } Floor;
static int by_far(const void *a, const void *b) { const float x = ((const Floor *)a)->d, y = ((const Floor *)b)->d; return x < y ? -1 : x > y; }

static int roofed(const Faces *f, const float m[3])
{
    int j;
    for (j = 0; j < f->ns; j++) {
        const float (*q)[3] = f->s[j].p;
        float a, b, c;
        if (f->s[j].surf != CEILING || fminf(q[0][1], fminf(q[1][1], q[2][1])) > m[1] + 40 || fmaxf(q[0][1], fmaxf(q[1][1], q[2][1])) < m[1] + 1) continue;
        a = (q[1][0] - q[0][0]) * (m[2] - q[0][2]) - (q[1][2] - q[0][2]) * (m[0] - q[0][0]);
        b = (q[2][0] - q[1][0]) * (m[2] - q[1][2]) - (q[2][2] - q[1][2]) * (m[0] - q[1][0]);
        c = (q[0][0] - q[2][0]) * (m[2] - q[2][2]) - (q[0][2] - q[2][2]) * (m[0] - q[2][0]);
        if ((a >= 0 && b >= 0 && c >= 0) || (a <= 0 && b <= 0 && c <= 0)) return 1;
    }
    return 0;
}

/* the way with the most room before it, and some behind: how much, 340 at most */
static float room(const JStage *s, const float at[3], float way[3])
{
    float far = -1;
    int i;
    for (i = 0; i < 16; i++) {
        const float a = (float)i * 3.14159265f / 8, d[3] = { sinf(a), 0, cosf(a) }, b[3] = { -d[0], 0, -d[2] };
        float p[3], q[3], r;
        jway_along(s, NULL, at, d, 260, p);
        jway_along(s, NULL, at, b, 160, q);
        r = hypotf(p[0] - at[0], p[2] - at[2]) + 0.5f * hypotf(q[0] - at[0], q[2] - at[2]);
        if (r > far + 1) { far = r; memcpy(way, d, 12); }
    }
    return far;
}

static void begin(const Faces *f, const float lo[3], const float hi[3], JNMStart *st)
{
    JStage s;
    float at[3] = { (lo[0] + hi[0]) / 2, hi[1], (lo[2] + hi[2]) / 2 }, low = 1e30f, way[3] = { 0, 0, 1 }, got[4][3], far = -1, y, side[2];
    JZBox cam;
    Floor *fl = (Floor *)malloc(sizeof *fl * (size_t)(f->ns + 1));
    int i, k;
    memset(&s, 0, sizeof s);
    s.nct = f->ns; s.ncv = 3 * f->ns;
    s.cp = (float *)malloc(sizeof(float) * 9 * (size_t)(f->ns + 1)); s.cix = (uint32_t *)malloc(sizeof(uint32_t) * 3 * (size_t)(f->ns + 1));
    if (!s.cp || !s.cix) s.nct = 0;
    for (i = 0; i < s.nct; i++) { memcpy(s.cp + 9 * (size_t)i, f->s[i].p, 36); for (k = 0; k < 3; k++) s.cix[3 * i + k] = (uint32_t)(3 * i + k); }
    for (i = 0; i < s.nct; i++) if (f->s[i].surf == FLOOR) low = fminf(low, f->s[i].p[0][1]);
    if (f->nspawn) {                                /* where it says */
        for (k = 0; k < 3; k++) at[k] = f->spawn[k] / (float)f->nspawn;
        at[1] += 20;
        if (!jg_ground(&s, at, 2000, &y)) at[1] = y;
        room(&s, at, way);
    } else if (fl) {                                /* the low floor nearest the middle that has some room round it, or the one with the most */
        int n = 0, tried = 0;
        for (i = 0; i < s.nct; i++) {
            float up[3], *m = fl[n].at;
            if (f->s[i].surf != FLOOR || facing((const float (*)[3])f->s[i].p, up) < 200 || up[1] < 0.95f) continue;
            for (k = 0; k < 3; k++) m[k] = (f->s[i].p[0][k] + f->s[i].p[1][k] + f->s[i].p[2][k]) / 3;
            fl[n++].d = hypotf(m[0] - (lo[0] + hi[0]) / 2, m[2] - (lo[2] + hi[2]) / 2) + 4 * (m[1] - low);
        }
        qsort(fl, (size_t)n, sizeof *fl, by_far);
        for (i = 0; i < n && tried < 80 && far < 320; i++) {
            float w[3], r;
            for (k = 0; k < i && (fl[k].d < 0 || hypotf(fl[k].at[0] - fl[i].at[0], fl[k].at[2] - fl[i].at[2]) > 40); k++) ;
            if (k < i || roofed(f, fl[i].at)) { fl[i].d = -1; continue; }       /* (beside one tried, or with something close over it) */
            tried++;
            r = room(&s, fl[i].at, w);
            if (r > far + 1) { far = r; memcpy(at, fl[i].at, 12); memcpy(way, w, 12); }
        }
    }
    free(fl);
    {                                               /* the way back a little behind, crossed going from the start */
        const float back[3] = { -way[0], 0, -way[2] };
        float m[3];
        jway_along(&s, NULL, at, back, 100, m);
        for (i = 0; i < 2; i++) {
            const float r[3] = { i ? -back[2] : back[2], 0, i ? back[0] : -back[0] };
            side[i] = fminf(100, fmaxf(jway_clear(&s, NULL, m, r, 100), 10) + 2);
        }
        for (i = 0; i < 4; i++) {
            const float w = i == 1 || i == 2 ? -side[1] : side[0];
            st->line[3 * i] = m[0] + w * back[2]; st->line[3 * i + 1] = m[1] + (i > 1 ? 0 : 150.0f); st->line[3 * i + 2] = m[2] - w * back[0];
        }
        jway_places(&s, NULL, st->line, back, got, &cam);
        jzone_camera(st->cam, &cam);
    }
    memcpy(st->in, got[0], 12); memcpy(st->to, got[1], 12); memcpy(st->out, got[2], 12);
    memcpy(st->at, at, 12); st->at[1] += 1;
    st->facing = atan2f(way[0], way[2]) * 180 / 3.14159265f;
    st->under = lo[1] - 200;
    free(s.cp); free(s.cix);
}

/* ---- all of it ---- */

int jimp_make(const JObj *o, const JObj *col, const JObj *lines, const JIOpt *p, const JSBin *like, const float eye[3], JIOut *out, char *err, size_t errn)
{
    Faces f;
    Tex *tex = NULL;
    int *of_mat = NULL, ntex = 0, i, j, k, bad = 0, area;
    const char *why = "there's no memory for it";
    JSBin b;
    JMBuf place_b = { 0 };
    Split z;
    float light[3], lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
    memset(&f, 0, sizeof f); memset(out, 0, sizeof *out); memset(&b, 0, sizeof b); memset(&z, 0, sizeof z);
    area = jm_light(like, eye, light);
    if (faces_of(o, p, 0, !col, &f) || (col && faces_of(col, p, 1, 1, &f))) goto fail;
    if (!f.nt) { why = "nothing in it is seen"; goto fail; }
    if (!f.ns) { why = "nothing in it is solid"; goto fail; }
    for (i = 0; i < f.ns; i++) for (j = 0; j < 3; j++) for (k = 0; k < 3; k++) { lo[k] = fminf(lo[k], f.s[i].p[j][k]); hi[k] = fmaxf(hi[k], f.s[i].p[j][k]); }
    for (k = 0; k < 3; k++) if (lo[k] < (k == 1 ? -9000 : -28000) || hi[k] > 28000) { why = "it's too big, or too far from the middle: a smaller scale, please"; goto fail; }

    /* the textures the faces have, each file once. 0 is for faces with no material */
    of_mat = (int *)malloc(sizeof *of_mat * (size_t)(o->nm + 1));
    if (!of_mat) goto fail;
    for (i = 0; i <= o->nm; i++) of_mat[i] = -1;
    for (i = 0; i < f.nt; i++) {
        const JOMat *m = f.t[i].mat >= 0 ? &o->m[f.t[i].mat] : NULL;
        Tex *nt;
        int lost;
        if (of_mat[f.t[i].mat + 1] >= 0) continue;
        for (j = 0; m && m->map[0] && m->d > 0.99f && j < ntex; j++) if (!strcmp(tex[j].from, m->map)) break;
        if (m && m->map[0] && m->d > 0.99f && j < ntex) { of_mat[f.t[i].mat + 1] = j; continue; }
        if (ntex == TEXTURES) { why = "it has more than 240 textures, and the game has no room for them"; goto fail; }
        if (!(nt = (Tex *)realloc(tex, sizeof *nt * (size_t)(ntex + 1)))) goto fail;
        tex = nt;
        memset(&tex[ntex], 0, sizeof *tex);
        if (texture(m, p, 0x59B00000u | (uint32_t)p->stage << 12 | (uint32_t)ntex, &tex[ntex], &lost)) goto fail;
        if (m && m->map[0] && m->d > 0.99f) snprintf(tex[ntex].from, sizeof tex[0].from, "%s", m->map);
        if (lost && !out->missing++) { const char *q = strrchr(m->map, '/'); snprintf(out->lost, sizeof out->lost, "%.63s", q ? q + 1 : m->map); }
        of_mat[f.t[i].mat + 1] = ntex++;
    }
    if (models(&f, tex, ntex, of_mat, light, &place_b, out)) goto fail;

    z.s = f.s;
    if (!(z.at = (int *)malloc(sizeof(int) * (size_t)f.ns))) goto fail;
    for (i = 0; i < f.ns; i++) z.at[i] = i;
    split(&z, 0, f.ns, 0);
    if (z.bad || jm_begin(&b, out->models, z.nparts, z.nareas, out->ndat)) goto fail;
    for (i = 0; i < z.nparts; i++) {
        float v[CORNERS][3];
        JMTri t[FACES];
        const int nv = corners(f.s, z.at + z.part[i].first, z.part[i].n, v, t);
        if (jm_collide(&b, i, (const float (*)[3])v, nv, t, z.part[i].n)) goto fail;
    }
    for (i = 0; i < z.nareas; i++) {
        const int end = i + 1 < z.nareas ? z.area[i + 1] : z.nparts;
        float a[6] = { 1e30f, 1e30f, 1e30f, -1e30f, -1e30f, -1e30f }, c[6];
        b.ca[i].first = z.area[i]; b.ca[i].count = end - z.area[i];
        for (j = z.area[i]; j < end; j++) { memcpy(c, b.cm[j].head, 24); for (k = 0; k < 3; k++) { a[k] = fminf(a[k], c[k]); a[3 + k] = fmaxf(a[3 + k], c[3 + k]); } }
        memcpy(b.ca[i].box, a, 24);
    }
    if (rails(lines ? lines : o, p, &b, out) || jm_land(&b, like, area, &place_b) || !(out->bin = jsb_write(&b, 0, &out->nbin))) goto fail;
    begin(&f, lo, hi, &out->start);
    out->seen = f.nt; out->solid = f.ns; out->textures = ntex;
    out->dense = densest(f.s, f.ns);
    goto done;
fail:
    bad = 1;
    jimp_free(out);
    snprintf(err, errn, "%s", why);
done:
    for (i = 0; i < ntex; i++) free(tex[i].b);
    free(tex); free(of_mat); free(f.t); free(f.s); free(place_b.b); free(z.at); free(z.part); free(z.area);
    jsb_free(&b);
    return bad ? -1 : 0;
}

void jimp_free(JIOut *out)
{
    int i;
    free(out->bin);
    for (i = 0; i < out->ndat; i++) free(out->dat[i].b);
    memset(out, 0, sizeof *out);
}
