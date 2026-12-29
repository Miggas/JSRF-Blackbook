/* m58: a mission's exit names and cameras: see jzones.h */
#include "jzones.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define PI 3.14159265f
#define SCRIPT 0x174        /* the header's four lists of commands, 84 bytes each */
static const int s_block[JZ_KINDS] = { 0xC4, 0xD4 }, s_size[JZ_KINDS] = { 0xA0, 0xCC }, s_makes[JZ_KINDS] = { 114, 104 };

static void get(const uint8_t *b, float *p, int n) { int k; for (k = 0; k < n; k++) { uint32_t v = jmf_u32(b + 4 * k); memcpy(&p[k], &v, 4); } }
static void put(uint8_t *b, const float *p, int n) { int k; for (k = 0; k < n; k++) { uint32_t v; memcpy(&v, &p[k], 4); jmf_w32(b + 4 * k, v); } }
static float dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

/* ---- the files ---- */

static void read_box(const uint8_t *q, int kind, JZBox *b)
{
    get(q, b->p[0], 18); get(q + 0x48, b->n[0], 18);
    if (kind == JZ_NAME) { get(q + 0x90, b->at, 3); b->what = (int32_t)jmf_u32(q + 0x9C); }
    else { b->what = (int32_t)jmf_u32(q + 0x90); get(q + 0x94, &b->secs, 1); get(q + 0xA0, b->at, 3); get(q + 0xAC, b->plane, 7); }
}

static void write_box(uint8_t *q, int kind, const JZBox *b)
{
    put(q, b->p[0], 18); put(q + 0x48, b->n[0], 18);
    if (kind == JZ_NAME) { put(q + 0x90, b->at, 3); jmf_w32(q + 0x9C, (uint32_t)b->what); }
    else { jmf_w32(q + 0x90, (uint32_t)b->what); put(q + 0x94, &b->secs, 1); put(q + 0xA0, b->at, 3); put(q + 0xAC, b->plane, 7); }
}

void jzone_camera(uint8_t out[204], const JZBox *b) { memset(out, 0, 204); write_box(out, JZ_CAMERA, b); }

void jzone_exit(JZBox *b, const float mid[3], const float way[3], float wide, float past, const float cam[3])
{
    const float n[3][3] = { { way[2], 0, -way[0] }, { 0, 1, 0 }, { way[0], 0, way[2] } };
    const float far[3] = { wide / 2 + 15, 130, past + 10 }, near[3] = { wide / 2 + 15, 20, 165 };
    int i, k;
    memset(b, 0, sizeof *b);
    for (i = 0; i < 3; i++) for (k = 0; k < 3; k++) {
        b->n[i][k] = n[i][k]; b->p[i][k] = mid[k] + n[i][k] * far[i];
        b->n[i + 3][k] = -n[i][k]; b->p[i + 3][k] = mid[k] - n[i][k] * near[i];
    }
    memcpy(b->at, cam, 12);
    b->what = JZ_STANDS;
}

/* where those of a kind are in a file and how many: 0 when it has none (or none that can be read) */
static int find(const uint8_t *b, size_t n, int kind, uint32_t *off)
{
    uint32_t c;
    *off = 0;
    if (n < 0x220) return 0;
    *off = jmf_u32(b + s_block[kind]); c = jmf_u32(b + s_block[kind] + 4);
    return !*off || c > 1000 || (size_t)*off + (size_t)c * (size_t)s_size[kind] > n ? 0 : (int)c;
}

/* those the script puts out, by any of its commands */
static void find_used(JZMis *m, const uint8_t *b, size_t n)
{
    int l, k;
    for (l = 0; l < 4; l++) {
        const uint32_t o = jmf_u32(b + SCRIPT + 8 * l), c = jmf_u32(b + SCRIPT + 8 * l + 4);
        uint32_t i;
        if (!o || c > 10000 || (size_t)o + (size_t)c * 84 > n) continue;
        for (i = 0; i < c; i++)
            for (k = 0; k < JZ_KINDS; k++) {
                const uint32_t at = jmf_u32(b + o + 84 * i + 20);
                if ((int)jmf_u32(b + o + 84 * i + 16) == s_makes[k] && at < (uint32_t)m->cnt[k]) m->z[(k ? m->cnt[0] : 0) + (int)at].used = 1;
            }
    }
}

int jzone_mission_add(JZones *c, const uint8_t *b, size_t n)
{
    JZMis m, *nm = (JZMis *)realloc(c->mis, sizeof m * (size_t)(c->nmis + 1));
    int k, i;
    if (!nm) return -1;
    c->mis = nm;
    memset(&m, 0, sizeof m);
    for (k = 0; k < JZ_KINDS; k++) m.n += m.cnt[k] = find(b, n, k, &m.off[k]);
    if (!(m.z = (JZone *)calloc((size_t)m.n + 1, sizeof *m.z))) return -1;
    for (i = 0; i < m.n; i++) {
        JZone *z = &m.z[i];
        z->kind = i >= m.cnt[0];
        read_box(b + m.off[z->kind] + s_size[z->kind] * (i - (z->kind ? m.cnt[0] : 0)), z->kind, &z->b);
        z->was = z->b;
    }
    if (m.n) find_used(&m, b, n);
    c->mis[c->nmis++] = m;
    return 0;
}

int jzone_write(const JZones *c, int mi, const uint8_t *was, size_t n, JMFile *f)
{
    const JZMis *m = &c->mis[mi];
    int k, i;
    for (k = 0; k < JZ_KINDS; k++) {
        const JZone *z = m->z + (k ? m->cnt[0] : 0);
        uint32_t off;
        if (!m->cnt[k]) continue;
        if (find(was, n, k, &off) != m->cnt[k] || off != m->off[k] || (size_t)off + (size_t)m->cnt[k] * (size_t)s_size[k] > f->size0) return -1;
        for (i = 0; i < m->cnt[k]; i++) write_box(f->b + off + s_size[k] * i, k, &z[i].b);
    }
    return 0;
}

void jzone_free(JZones *c)
{
    int i;
    for (i = 0; i < c->nmis; i++) free(c->mis[i].z);
    free(c->mis);
    memset(c, 0, sizeof *c);
}

int jzone_count(const JZones *c, int m, int kind)
{
    int i, n = 0;
    for (i = 0; i < c->mis[m].n; i++) n += c->mis[m].z[i].kind == kind && c->mis[m].z[i].used;
    return n;
}

int jzone_sign_stage(int sign)      /* by the exits beside each sign in the game's missions; 14 and 16 to 21 aren't used */
{
    static const signed char st[JZ_BACK] = { 10, 11, 12, 13, 20, 21, 22, 23, 24, 30, 31, 32, 33, 34, -1, 41, -1, -1, -1, -1, -1, -1, 0 };
    return sign >= 0 && sign < JZ_BACK ? st[sign] : -1;
}

/* ---- the box ---- */

/* the point that's h[k] along each of the ways k */
static void meet(const JZBox *b, const float h[3], float out[3])
{
    const float *n0 = b->n[0], *n1 = b->n[1], *n2 = b->n[2];
    float c[3][3], det;
    int k;
    for (k = 0; k < 3; k++) {
        const int i = (k + 1) % 3, j = (k + 2) % 3;
        c[0][k] = n1[i] * n2[j] - n1[j] * n2[i];
        c[1][k] = n2[i] * n0[j] - n2[j] * n0[i];
        c[2][k] = n0[i] * n1[j] - n0[j] * n1[i];
    }
    det = dot(n0, c[0]);
    for (k = 0; k < 3; k++) out[k] = fabsf(det) > 1e-6f ? (h[0] * c[0][k] + h[1] * c[1][k] + h[2] * c[2][k]) / det : b->p[0][k];
}

void jzone_corners(const JZBox *b, float out[8][3])
{
    int i, k;
    for (i = 0; i < 8; i++) {
        float h[3];
        for (k = 0; k < 3; k++) h[k] = dot(b->p[i >> k & 1 ? k + 3 : k], b->n[k]);
        meet(b, h, out[i]);
    }
}

void jzone_middle(const JZBox *b, float out[3])
{
    float h[3];
    int k;
    for (k = 0; k < 3; k++) h[k] = (dot(b->p[k], b->n[k]) + dot(b->p[k + 3], b->n[k])) / 2;
    meet(b, h, out);
}

int jzone_up(const JZBox *b)
{
    int k, up = 0;
    for (k = 1; k < 3; k++) if (fabsf(b->n[k][1]) > fabsf(b->n[up][1])) up = k;
    return up;
}

float jzone_side(const JZBox *b, int way)
{
    return fabsf(dot(b->p[way], b->n[way]) - dot(b->p[way + 3], b->n[way]));
}

float jzone_dir(const JZBox *b)
{
    const float *n = b->n[(jzone_up(b) + 1) % 3];
    return atan2f(n[0], n[2]) * 180 / PI;
}

void jzone_move(JZBox *b, const float d[3])
{
    int i, k;
    for (i = 0; i < 6; i++) for (k = 0; k < 3; k++) b->p[i][k] += d[k];
}

static void turn(float v[3], const float mid[3], float ca, float sa)
{
    const float x = v[0] - (mid ? mid[0] : 0), z = v[2] - (mid ? mid[2] : 0);
    v[0] = (mid ? mid[0] : 0) + x * ca + z * sa;
    v[2] = (mid ? mid[2] : 0) + z * ca - x * sa;
}

void jzone_turn(JZBox *b, float deg)
{
    const float ca = cosf(deg * PI / 180), sa = sinf(deg * PI / 180);
    float mid[3];
    int i;
    jzone_middle(b, mid);
    for (i = 0; i < 6; i++) { turn(b->p[i], mid, ca, sa); turn(b->n[i], NULL, ca, sa); }
}

void jzone_size(JZBox *b, int way, float len)
{
    const float more = len - jzone_side(b, way);
    const int up = jzone_up(b) == way;
    int i, k;
    for (i = way; i < 6; i += 3) {
        const float by = !up ? more / 2 : b->n[i][1] > 0 ? more : 0;
        for (k = 0; k < 3; k++) b->p[i][k] += b->n[i][k] * by;
    }
}

/* ---- the camera ---- */

void jzone_cam(const JZBox *b, const float feet[3], float out[3])
{
    int k;
    if (b->what == JZ_SLIDES) {                 /* the plane's nearest point to the player's head */
        const float head[3] = { feet[0], feet[1] + JZ_HEAD, feet[2] }, d = dot(head, b->plane + 4) - b->plane[3];
        for (k = 0; k < 3; k++) out[k] = head[k] - b->plane[4 + k] * d;
    } else for (k = 0; k < 3; k++) out[k] = b->at[k] + (b->what == JZ_FOLLOWS ? feet[k] : 0);
}

void jzone_cam_put(JZBox *b, const float feet[3], const float p[3])
{
    int k;
    if (b->what == JZ_SLIDES) {
        const float x = feet[0] - p[0], z = feet[2] - p[2], l = sqrtf(x * x + z * z);
        if (l > 1e-3f) { b->plane[4] = x / l; b->plane[5] = 0; b->plane[6] = z / l; }
        else if (dot(b->plane + 4, b->plane + 4) < 0.5f) { b->plane[4] = b->plane[5] = 0; b->plane[6] = 1; }
        b->plane[0] = p[0]; b->plane[1] = p[1]; b->plane[2] = p[2];
        b->plane[3] = dot(p, b->plane + 4);
    } else for (k = 0; k < 3; k++) b->at[k] = p[k] - (b->what == JZ_FOLLOWS ? feet[k] : 0);
}

void jzone_cam_how(JZBox *b, const float feet[3], int how)
{
    float p[3];
    jzone_cam(b, feet, p);
    b->what = how;
    if (how == JZ_SLIDES) memset(b->at, 0, sizeof b->at); else memset(b->plane, 0, sizeof b->plane);    /* as the game's own */
    if (how != JZ_GLIDES) b->secs = 0;
    jzone_cam_put(b, feet, p);
}

void jzone_cam_turn(JZBox *b, const float mid[3], float deg)
{
    const float ca = cosf(deg * PI / 180), sa = sinf(deg * PI / 180);
    if (b->what == JZ_SLIDES) { turn(b->plane, mid, ca, sa); turn(b->plane + 4, NULL, ca, sa); b->plane[3] = dot(b->plane, b->plane + 4); }
    else turn(b->at, b->what == JZ_FOLLOWS ? NULL : mid, ca, sa);
}

void jzone_along(JZone *z, const float d[3])
{
    const int slides = z->kind == JZ_CAMERA && z->b.what == JZ_SLIDES;
    float *p = slides ? z->b.plane : z->b.at;
    int k;
    if (z->kind == JZ_CAMERA && z->b.what == JZ_FOLLOWS) return;        /* it's from the player */
    for (k = 0; k < 3; k++) p[k] += d[k];
    if (slides) p[3] = dot(p, p + 4);
}

void jzone_along_turn(JZone *z, const float mid[3], float deg)
{
    if (z->kind == JZ_CAMERA) jzone_cam_turn(&z->b, mid, deg);
    else turn(z->b.at, mid, cosf(deg * PI / 180), sinf(deg * PI / 180));
}

/* ---- the missions ---- */

/* a state: every mission's, one after another (how many never changes) */
void *jzone_state(const JZones *c)
{
    size_t n = 0;
    int m, i;
    JZBox *st;
    for (m = 0; m < c->nmis; m++) n += (size_t)c->mis[m].n;
    if (!(st = (JZBox *)malloc(sizeof *st * (n + 1)))) return NULL;
    for (m = 0, n = 0; m < c->nmis; m++) for (i = 0; i < c->mis[m].n; i++) st[n++] = c->mis[m].z[i].b;
    return st;
}

void jzone_set_state(JZones *c, const void *state)
{
    const JZBox *st = (const JZBox *)state;
    int m, i;
    for (m = 0; m < c->nmis; m++) for (i = 0; i < c->mis[m].n; i++) c->mis[m].z[i].b = *st++;
}

int jzone_spread(JZones *c, int mi, const void *before)
{
    const JZMis *a = &c->mis[mi];
    const JZBox *was = (const JZBox *)before;
    JZBox *now = (JZBox *)malloc(sizeof *now * (size_t)(a->n + 1));
    int m, i, k, done = 1;
    if (!now) return 1;
    for (i = 0; i < a->n; i++) now[i] = a->z[i].b;
    for (m = 0; m < mi; m++) was += c->mis[m].n;
    jzone_set_state(c, before);
    for (i = 0; i < a->n; i++) a->z[i].b = now[i];
    for (m = 0; m < c->nmis; m++) {
        int hit = 0;
        for (i = 0; m != mi && i < a->n; i++) {
            if (!memcmp(&now[i], &was[i], sizeof *now)) continue;
            for (k = 0; k < c->mis[m].n; k++) {     /* the same as read, or as it was before this */
                JZone *z = &c->mis[m].z[k];
                if (z->kind != a->z[i].kind || !z->used || (memcmp(&z->was, &a->z[i].was, sizeof z->was) && memcmp(&z->b, &was[i], sizeof z->b))) continue;
                z->b = now[i]; hit = 1;
                break;
            }
        }
        done += hit;
    }
    free(now);
    return done;
}
