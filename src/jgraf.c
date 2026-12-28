/* m42: a stage's graffiti: see jgraf.h */
#include "jgraf.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LISTS   0x44        /* the header's block 2, and the script's four */
#define SCRIPT  0x174
#define ENTRY   12
#define RECORD  0xB8
#define COMMAND 84
#define MARK    0xA8

const char *const jg_type[6] = { "SS", "S", "M", "L", "XL", "Graffiti stop" };

static uint32_t u32(const uint8_t *b) { return b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24; }
static float f32(const uint8_t *b) { uint32_t v = u32(b); float f; memcpy(&f, &v, 4); return f; }
static void w32(uint8_t *b, uint32_t v) { b[0] = (uint8_t)v; b[1] = (uint8_t)(v >> 8); b[2] = (uint8_t)(v >> 16); b[3] = (uint8_t)(v >> 24); }
static int fits(size_t n, uint32_t off, uint32_t cnt, uint32_t size) { return cnt < 100000 && (size_t)off + (size_t)cnt * size <= n; }

/* m46: where a record's places are in its file, in order: its box (6 points, 6 normals) and arrow; its marks
 * (each a box, its place, the camera's); its outline (5 points, a normal); its second box; its matrix. Their
 * number, 0 when they aren't in the file; floats: how many in all */
struct Places { uint32_t off, n; };
static int places(const uint8_t *b, size_t n, uint32_t rec, struct Places at[5], int *floats)
{
    static const int size[3] = { 18, 36, 16 };
    uint32_t marks;
    int k, q = 0;
    if (!rec || !fits(n, rec, 1, RECORD)) return 0;
    marks = u32(b + rec + 0xA0);
    if (marks > 10) return 0;
    at[q].off = rec; at[q++].n = 39;
    if (marks) { at[q].off = u32(b + rec + 0x9C); at[q++].n = 42 * marks; }
    for (k = 0; k < 3; k++) {
        uint32_t o = u32(b + rec + 0xAC + 4 * k);
        if (o) { at[q].off = o; at[q++].n = (uint32_t)size[k]; }
    }
    for (*floats = k = 0; k < q; k++) {
        if (!fits(n, at[k].off, at[k].n, 4)) return 0;
        *floats += (int)at[k].n;
    }
    return q;
}

static int has_of(const uint8_t *r) { return (u32(r + 0xAC) != 0) | (u32(r + 0xB0) != 0) << 1 | (u32(r + 0xB4) != 0) << 2; }

/* the graffiti of a record (b + rec): the one already known, or a new one */
static int tag_of(JGraf *g, const uint8_t *b, size_t n, uint32_t rec, int id)
{
    const uint8_t *r = b + rec;
    struct Places at[5];
    JTag t, *nt;
    int i, k, q, np;
    uint32_t j;
    memset(&t, 0, sizeof t);
    t.id = id; t.set = -1;
    for (k = 0; k < 3; k++) t.p[k] = f32(r + 0x90 + 4 * k);
    t.marks = (int)u32(r + 0xA0);
    t.type = (int)u32(r + 0xA4);
    t.dat = (int)u32(r + 0xA8);
    if (t.type < 0 || t.type > 5 || !(np = places(b, n, rec, at, &t.ngeo))) return -1;
    t.has = (uint8_t)has_of(r);
    t.geo = (float *)malloc(sizeof(float) * (size_t)t.ngeo);
    if (!t.geo) return -1;
    for (i = k = 0; k < np; k++) for (j = 0; j < at[k].n; j++) t.geo[i++] = f32(b + at[k].off + 4 * j);
    for (i = 0; i < g->ntag; i++) {
        const JTag *o = &g->tag[i];
        for (q = o->id == t.id && o->type == t.type && o->dat == t.dat && o->ngeo == t.ngeo && o->has == t.has, k = 0; q && k < t.ngeo; k++)
            q = !memcmp(&o->geo[k], &t.geo[k], 4);
        if (q) { free(t.geo); return i; }
    }
    nt = (JTag *)realloc(g->tag, sizeof t * (size_t)(g->ntag + 1));
    if (!nt) { free(t.geo); return -1; }
    g->tag = nt;
    g->tag[g->ntag] = t;
    return g->ntag++;
}

int jg_same(const JGraf *g, int a, int b)
{
    const JTag *p = &g->tag[a], *q = &g->tag[b];
    return a == b || (p->set == q->set && p->id == q->id && p->dat == q->dat);
}

/* what the script asks for: graffiti sprayed (command 7: so many; 8: all), and the lists it brings out: 132 to be
 * sprayed, 133 shown alone (the game's Tag::Exec0Default: never active), 134 as Graffiti Wars has them */
static void script_read(JGMission *m, const uint8_t *b, size_t n)
{
    int k;
    uint32_t i, spray = 0;
    for (k = 0; k < 4; k++) {
        uint32_t o = u32(b + SCRIPT + 8 * k), c = u32(b + SCRIPT + 4 + 8 * k);
        if (!o || !fits(n, o, c, COMMAND)) continue;
        for (i = 0; i < c; i++) {
            const uint8_t *q = b + o + COMMAND * i;
            uint32_t op = u32(q + 16), a = u32(q + 20);
            if (k == 1 && (op == 7 || op == 8)) {
                int want = op == 7 ? (int)u32(q + 24) : 1;
                if (want < 1) want = 1;
                if (want > m->need) m->need = want;
            } else if (k != 1 && op >= 132 && op <= 134 && a < 32) {
                m->spawned |= 1u << a;
                if (op != 133) spray |= 1u << a;
            }
        }
    }
    m->locked = m->spawned & ~spray;
}

static void mission_free(JGMission *m)
{
    int k;
    for (k = 0; k < m->nent; k++) free(m->ent[k].rec);
    free(m->list); free(m->ent);
}

/* m46: the set of a mission none of whose graffiti are where another has them (all of them moved in it, as where
 * there's just one): the one that lists the same ones, by their numbers in the save; -1 none */
static int set_like(const JGraf *g, const JGMission *m)
{
    int s, k, same;
    for (s = 0; s < g->nset; s++) {
        const JGMission *o = &g->mis[g->set[s]];
        if (o->nent != m->nent) continue;
        for (same = 0, k = 0; k < m->nent; k++) {
            const int a = m->ent[k].tag0, b = o->ent[k].tag0;
            if ((a < 0) != (b < 0)) break;
            if (a < 0) continue;
            if (g->tag[a].id < 0 || g->tag[a].id != g->tag[b].id || g->tag[a].dat != g->tag[b].dat) break;
            same++;
        }
        if (k == m->nent && same) return s;
    }
    return -1;
}

int jg_mission_add(JGraf *g, const char *file, int no, const uint8_t *b, size_t n)
{
    JGMission m, *nm;
    uint32_t i, j;
    int k, q;
    if (n < 0x220) return -1;
    memset(&m, 0, sizeof m);
    strncpy(m.file, file, sizeof m.file - 1);
    m.no = no;
    m.size0 = m.size = n;
    m.lists = u32(b + LISTS); m.nlist = (int)u32(b + LISTS + 4);
    if (!m.lists || m.nlist < 1 || m.nlist > 1000 || !fits(n, m.lists, (uint32_t)m.nlist, 8)) return -1;
    m.list = (struct JGList *)calloc((size_t)m.nlist, sizeof *m.list);
    if (!m.list) return -1;
    for (i = 0; i < (uint32_t)m.nlist; i++) {
        uint32_t o = u32(b + m.lists + 8 * i), c = u32(b + m.lists + 8 * i + 4);
        struct JGEnt *ne;
        if (c && !fits(n, o, c, ENTRY)) { mission_free(&m); return -1; }
        ne = (struct JGEnt *)realloc(m.ent, sizeof *ne * ((size_t)m.nent + c + 1));
        if (!ne) { mission_free(&m); return -1; }
        m.ent = ne;
        m.list[i].off = o; m.list[i].first = m.nent; m.list[i].n = m.list[i].now = (int)c;
        for (j = 0; j < c; j++) {
            struct JGEnt *e = &m.ent[m.nent++];
            uint32_t r;
            memset(e, 0, sizeof *e);
            memcpy(e->b, b + o + ENTRY * j, ENTRY);
            r = u32(e->b + 8);
            e->tag = e->filed = e->tag0 = u32(e->b) == 0 ? tag_of(g, b, n, r, (int)u32(e->b + 4)) : -1;
            if (e->tag >= 0) { e->marks0 = u32(b + r + 0x9C); e->nmarks0 = g->tag[e->tag].marks; }
        }
    }
    script_read(&m, b, n);
    /* its set: the one its graffiti are in, or a new one */
    m.set = -1;
    for (k = 0; k < m.nent; k++) if (m.ent[k].tag >= 0 && g->tag[m.ent[k].tag].set >= 0) { m.set = g->tag[m.ent[k].tag].set; break; }
    if (m.set < 0) m.set = set_like(g, &m);
    nm = (JGMission *)realloc(g->mis, sizeof m * (size_t)(g->nmis + 1));
    if (!nm) { mission_free(&m); return -1; }
    g->mis = nm;
    for (q = k = 0; k < m.nent; k++) q += m.ent[k].tag >= 0;
    if (m.set < 0 && q) {
        int *ns = (int *)realloc(g->set, sizeof(int) * (size_t)(g->nset + 1));
        if (!ns) { mission_free(&m); return -1; }
        g->set = ns;
        g->set[m.set = g->nset++] = g->nmis;
    }
    for (k = 0; k < m.nent; k++) if (m.ent[k].tag >= 0 && g->tag[m.ent[k].tag].set < 0) g->tag[m.ent[k].tag].set = m.set;
    g->mis[g->nmis++] = m;
    return 0;
}

/* a .dat: records of (number, bytes to the next, type, 0, a matrix) and a model at 0x60 with one mesh,
 * its head at 0x90: 0, where its vertices are, how many, their kind (0x1206), 32, where its indices are, how many */
#define MODEL 0x60
struct Paint { int no; size_t off; uint32_t size, nv, ni; };

/* a model's mesh, n bytes: 0, or -1 one of another kind */
static int mesh_of(const uint8_t *m, uint32_t n, uint32_t *vo, uint32_t *nv, uint32_t *io, uint32_t *ni)
{
    if (n < 0xB0) return -1;
    *vo = u32(m + 0x94); *nv = u32(m + 0x98); *io = u32(m + 0xA4); *ni = u32(m + 0xA8);
    return u32(m + 0x9C) != 0x1206 || u32(m + 0xA0) != 32 || !*nv || *nv >= 65536 || *ni >= 1000000
        || (size_t)*vo + 32 * (size_t)*nv > n || (size_t)*io + 2 * (size_t)*ni > n ? -1 : 0;
}

/* the record at *o, and *o past it: 0 read, 1 the file's end; ni 0: a mesh of another kind */
static int paint_next(const uint8_t *b, size_t n, size_t *o, struct Paint *p)
{
    const uint8_t *r = b + *o;
    uint32_t vo, io;
    if (*o + 0x110 > n) return 1;
    p->no = (int)u32(r); p->size = u32(r + 4); p->off = *o;
    if (p->no < 0 || p->size < 0x110 || *o + p->size > n) return 1;
    if (mesh_of(r + MODEL, p->size - MODEL, &vo, &p->nv, &io, &p->ni)) p->ni = 0;
    *o += p->size;
    return 0;
}

void jg_paint_place(JTag *t)
{
    uint32_t vo, nv, io, ni, k;
    int i;
    if (mesh_of(t->model, t->nmodel, &vo, &nv, &io, &ni)) return;
    for (k = 0; k < (uint32_t)t->nv; k++) {
        const uint8_t *q = t->model + io + 2 * k;
        const uint32_t v = (uint32_t)(q[0] | q[1] << 8);
        const uint8_t *s = t->model + vo + 32 * (v < nv ? v : 0);
        const float x = f32(s), y = f32(s + 4), z = f32(s + 8);
        for (i = 0; i < 3; i++) t->paint[3 * k + i] = x * t->mat[i] + y * t->mat[4 + i] + z * t->mat[8 + i] + t->mat[12 + i];
    }
}

const char *jg_paint_file(const JGraf *g, int mi, char *out, size_t n)
{
    size_t l;
    snprintf(out, n, "%s", g->mis[mi].file);
    l = strlen(out);
    if (l > 4) memcpy(out + l - 4, out[l - 1] >= 'A' && out[l - 1] <= 'Z' ? ".DAT" : ".dat", 4);
    return out;
}

int jg_paint_wanted(const JGraf *g, int mi)
{
    const JGMission *m = &g->mis[mi];
    int k;
    for (k = 0; k < m->nent; k++) if (m->ent[k].tag >= 0 && !g->tag[m->ent[k].tag].nv) return 1;
    return 0;
}

int jg_paint_add(JGraf *g, int mi, const uint8_t *b, size_t n)
{
    const JGMission *m = &g->mis[mi];
    struct Paint p;
    size_t o = 0;
    int got = 0, i, k;
    while (!paint_next(b, n, &o, &p)) {
        JTag *t = NULL;
        for (i = 0; i < m->nent && !t; i++)
            if (m->ent[i].tag >= 0 && g->tag[m->ent[i].tag].dat == p.no) t = &g->tag[m->ent[i].tag];
        if (!t || t->nv || p.ni < 3) continue;
        t->nmodel = p.size - MODEL;
        t->model = (uint8_t *)malloc(t->nmodel);
        t->nv = (int)(p.ni - p.ni % 3);
        t->paint = (float *)malloc(sizeof(float) * 3 * (size_t)t->nv);
        if (!t->model || !t->paint) { free(t->model); free(t->paint); t->model = NULL; t->paint = NULL; t->nv = 0; return got; }
        memcpy(t->model, b + p.off + MODEL, t->nmodel);
        for (k = 0; k < 16; k++) t->mat[k] = f32(b + p.off + 0x10 + 4 * k);
        jg_paint_place(t);
        got++;
    }
    return got;
}

/* the missions asked for */
static int first(int m) { return m < 0 ? 0 : m; }
static int last(const JGraf *g, int m) { return m < 0 ? g->nmis : m + 1; }

static int is(const JGraf *g, const struct JGEnt *e, int tag) { return e->tag >= 0 && jg_same(g, e->tag, tag); }

static int in_mission(const JGraf *g, const JGMission *m, int tag)
{
    int k;
    for (k = 0; k < m->nent; k++) if (is(g, &m->ent[k], tag) && !m->ent[k].gone) return 1;
    return 0;
}

int jg_here(const JGraf *g, int m, int tag)
{
    int i, n = 0;
    for (i = first(m); i < last(g, m); i++) n += in_mission(g, &g->mis[i], tag);
    return n;
}

int jg_placed(const JGraf *g, int tag)
{
    int i, k, n = 0;
    for (i = 0; i < g->nmis; i++)
        for (k = 0; k < g->mis[i].nent; k++) if (g->mis[i].ent[k].tag == tag && !g->mis[i].ent[k].gone) { n++; break; }
    return n;
}

int jg_use(const JGraf *g, int mi, int tag)
{
    const JGMission *m = &g->mis[mi];
    int l, k, best = JG_NOT;
    for (l = 0; l < m->nlist; l++)
        for (k = 0; k < m->list[l].n; k++) {
            const struct JGEnt *e = &m->ent[m->list[l].first + k];
            const uint32_t bit = l < 32 ? 1u << l : 0;
            int u;
            if (e->tag != tag || e->gone) continue;
            u = !(m->spawned & bit) ? JG_UNUSED : m->locked & bit ? JG_LOCKED : JG_SPRAY;
            if (u > best) best = u;
        }
    return best;
}

int jg_needed(const JGraf *g, int mi, int tag)
{
    int i, l, k;
    if ((uint32_t)g->tag[tag].id < 3) return -1;        /* the game doesn't count these */
    for (i = first(mi); i < last(g, mi); i++) {
        const JGMission *m = &g->mis[i];
        int left = 0;
        if (!m->need || !in_mission(g, m, tag)) continue;
        for (l = 0; l < m->nlist && l < 32; l++)
            if (m->spawned >> l & 1)
                for (k = 0; k < m->list[l].n; k++) {
                    const struct JGEnt *e = &m->ent[m->list[l].first + k];
                    left += e->tag >= 0 && !is(g, e, tag) && !e->gone && (uint32_t)g->tag[e->tag].id >= 3;
                }
        if (left < m->need) return m->no;
    }
    return -1;
}

void jg_remove(JGraf *g, int m, int tag)
{
    int i, k;
    for (i = first(m); i < last(g, m); i++)
        for (k = 0; k < g->mis[i].nent; k++) if (is(g, &g->mis[i].ent[k], tag)) g->mis[i].ent[k].gone = 1;
}

static void tag_free(JTag *t) { free(t->geo); free(t->paint); free(t->model); }

int jg_copy(JGraf *g, int tag)
{
    JTag *nt = (JTag *)realloc(g->tag, sizeof *nt * (size_t)(g->ntag + 1)), *t;
    const JTag *o;
    if (!nt) return -1;
    g->tag = nt;
    t = &g->tag[g->ntag];
    o = &g->tag[tag];
    *t = *o;
    t->moved = 1;
    t->geo = (float *)malloc(sizeof(float) * (size_t)t->ngeo);
    t->paint = (float *)malloc(sizeof(float) * 3 * (size_t)t->nv + 1);
    t->model = (uint8_t *)malloc(t->nmodel + 1);
    if (!t->geo || !t->paint || !t->model) { tag_free(t); return -1; }
    memcpy(t->geo, o->geo, sizeof(float) * (size_t)t->ngeo);
    if (t->nv) memcpy(t->paint, o->paint, sizeof(float) * 3 * (size_t)t->nv);
    if (t->nmodel) memcpy(t->model, o->model, t->nmodel);
    return g->ntag++;
}

void jg_drop_last(JGraf *g) { tag_free(&g->tag[--g->ntag]); }

int jg_was(const JGraf *g, int mi, int tag)
{
    const JGMission *m = &g->mis[mi];
    int k;
    for (k = 0; k < m->nent; k++) if (m->ent[k].tag == tag) return m->ent[k].tag0;
    return -1;
}

void jg_put(JGraf *g, int m, int tag)
{
    int i, k;
    for (i = first(m); i < last(g, m); i++)
        for (k = 0; k < g->mis[i].nent; k++) if (is(g, &g->mis[i].ent[k], tag)) g->mis[i].ent[k].tag = tag;
}

int jg_gone(const JGraf *g, int m)
{
    int i, k, n = 0;
    for (i = first(m); i < last(g, m); i++) for (k = 0; k < g->mis[i].nent; k++) n += g->mis[i].ent[k].gone;
    return n;
}

JGWas *jg_state(const JGraf *g)
{
    size_t n = 1;
    int i, k;
    JGWas *st, *o;
    for (i = 0; i < g->nmis; i++) n += (size_t)g->mis[i].nent;
    o = st = (JGWas *)malloc(sizeof *st * n);
    for (i = 0; st && i < g->nmis; i++)
        for (k = 0; k < g->mis[i].nent; k++, o++) { o->tag = g->mis[i].ent[k].tag; o->gone = g->mis[i].ent[k].gone; }
    return st;
}

void jg_set_state(JGraf *g, const JGWas *st)
{
    int i, k;
    for (i = 0; i < g->nmis; i++)
        for (k = 0; k < g->mis[i].nent; k++, st++) { g->mis[i].ent[k].tag = st->tag; g->mis[i].ent[k].gone = st->gone; }
}

/* m46: whether the file has e's graffiti as it was left there: 0, or -1 */
static int as_filed(const JGraf *g, const struct JGEnt *e, const uint8_t *b, size_t n)
{
    const JTag *was = &g->tag[e->filed];
    struct Places at[5];
    const uint32_t rec = u32(e->b + 8);
    int k, i, floats, np = places(b, n, rec, at, &floats);
    uint32_t j;
    if (!np || floats != was->ngeo || has_of(b + rec) != was->has || (int)u32(b + rec + 0xA4) != was->type) return -1;
    for (i = k = 0; k < np; k++)
        for (j = 0; j < at[k].n; j++, i++) {
            uint32_t v;
            memcpy(&v, &was->geo[i], 4);
            if (u32(b + at[k].off + 4 * j) != v) return -1;
        }
    return 0;
}

/* its record as it is now: its size, its marks (m49: at `end` when they're more than it had: end past them then), its places */
static int write_record(const JGraf *g, const struct JGEnt *e, uint8_t *b, size_t n, size_t *end)
{
    const JTag *t = &g->tag[e->tag];
    struct Places at[5];
    const uint32_t rec = u32(e->b + 8);
    uint32_t j, marks = e->marks0;
    int k, i, floats, np;
    if (t->marks > e->nmarks0) {
        marks = (uint32_t)*end;
        *end += MARK * (size_t)t->marks;
        if (*end > n) return -1;
    }
    w32(b + rec + 0x9C, marks); w32(b + rec + 0xA0, (uint32_t)t->marks); w32(b + rec + 0xA4, (uint32_t)t->type);
    np = places(b, n, rec, at, &floats);
    if (!np || floats != t->ngeo || has_of(b + rec) != t->has) return -1;
    for (i = k = 0; k < np; k++)
        for (j = 0; j < at[k].n; j++, i++) {
            uint32_t w;
            memcpy(&w, &t->geo[i], 4);
            w32(b + at[k].off + 4 * j, w);
        }
    return 0;
}

int jg_moved(const JGraf *g, int mi)
{
    const JGMission *m = &g->mis[mi];
    int k, n = 0;
    for (k = 0; k < m->nent; k++) n += m->ent[k].tag != m->ent[k].filed;
    return n;
}

/* bytes at the end of a file being made */
struct Grow { uint8_t *b; size_t n, cap; };
static uint8_t *grow(struct Grow *g, size_t n)
{
    if (g->n + n > g->cap) {
        const size_t cap = 2 * (g->n + n);
        uint8_t *nb = (uint8_t *)realloc(g->b, cap);
        if (!nb) return NULL;
        g->b = nb; g->cap = cap;
    }
    g->n += n;
    return g->b + g->n - n;
}

int jg_write_paint(JGraf *g, int mi, const uint8_t *b, size_t n, uint8_t **out, size_t *outn)
{
    JGMission *m = &g->mis[mi];
    struct Grow f = { NULL, 0, 0 };
    struct Paint p;
    size_t o = 0, from;
    uint32_t nv = 0, ni = 0, vo, v, io, i;
    uint8_t *w;
    int k, done = 0;
    for (from = 0; !paint_next(b, n, &o, &p); from = o) {
        struct JGEnt *e = NULL;
        for (k = 0; k < m->nent && !e; k++)
            if (m->ent[k].tag != m->ent[k].filed && g->tag[m->ent[k].tag].dat == p.no) e = &m->ent[k];
        if (!e) {
            if (!(w = grow(&f, p.size))) goto fail;
            memcpy(w, b + from, p.size);
        } else {
            const JTag *t = &g->tag[e->tag], *was = &g->tag[e->filed];
            if (was->nmodel != p.size - MODEL || memcmp(was->model, b + from + MODEL, was->nmodel)) goto fail;   /* another paint than the one shown */
            if (!e->rec) {
                if (!(e->rec = (uint8_t *)malloc(p.size))) goto fail;
                memcpy(e->rec, b + from, p.size);
                e->nrec = p.size;
            }
            if (e->tag == e->tag0) {
                if (!(w = grow(&f, e->nrec))) goto fail;
                memcpy(w, e->rec, e->nrec);
            } else {
                if (!(w = grow(&f, MODEL + (size_t)t->nmodel))) goto fail;
                memcpy(w, e->rec, MODEL);
                w32(w + 4, MODEL + t->nmodel);
                w32(w + 8, (uint32_t)t->type);
                for (k = 0; k < 16; k++) { memcpy(&v, &t->mat[k], 4); w32(w + 0x10 + 4 * k, v); }
                memcpy(w + MODEL, t->model, t->nmodel);
            }
            done++;
        }
        if (!mesh_of(f.b + f.n - (e ? (e->tag == e->tag0 ? e->nrec : MODEL + g->tag[e->tag].nmodel) : p.size) + MODEL, 0x7FFFFFFF, &vo, &v, &io, &i)) { nv += v; ni += i; }
    }
    if (done != jg_moved(g, mi) || nv >= 0x10000 || ni >= 0x40000) goto fail;   /* the game puts all of a mission's in one buffer */
    if (!(w = grow(&f, n - from + 1))) goto fail;
    memcpy(w, b + from, n - from);
    *out = f.b; *outn = f.n - 1;
    return done > 0;
fail:
    free(f.b);
    return -1;
}

int jg_write(JGraf *g, int mi, const uint8_t *was, size_t n, uint8_t **out, size_t *outn)
{
    JGMission *m = &g->mis[mi];
    int l, k, pass, more = 0;
    size_t size, end;
    uint8_t *b;
    if (n != m->size || n < 0x220 || u32(was + LISTS) != m->lists || (int)u32(was + LISTS + 4) != m->nlist || !fits(n, m->lists, (uint32_t)m->nlist, 8)) return -1;
    for (l = 0; l < m->nlist; l++)
        if (u32(was + m->lists + 8 * l) != m->list[l].off || (int)u32(was + m->lists + 8 * l + 4) != m->list[l].now
                || (m->list[l].n && !fits(n, m->list[l].off, (uint32_t)m->list[l].n, ENTRY))) return -1;
    for (k = 0; k < m->nent; k++) {
        const struct JGEnt *e = &m->ent[k];
        if (e->tag < 0) continue;
        if (e->tag != e->filed && as_filed(g, e, was, n)) return -1;
        if (g->tag[e->tag].marks > e->nmarks0) more += g->tag[e->tag].marks;
    }
    end = (m->size0 + 15) & ~(size_t)15;                /* m49: the marks there was no room for, after all the file had */
    size = more ? end + MARK * (size_t)more : m->size0;
    if (!(b = (uint8_t *)calloc(size, 1))) return -1;
    memcpy(b, was, m->size0);
    for (k = 0; k < m->nent; k++) {                     /* m46: first: an entry's place in the lists may change after it */
        const struct JGEnt *e = &m->ent[k];
        if (e->tag >= 0 && (e->tag != e->filed || g->tag[e->tag].marks > e->nmarks0) && write_record(g, e, b, size, &end)) { free(b); return -1; }
    }
    for (l = 0; l < m->nlist; l++) {
        const struct JGList *li = &m->list[l];
        uint8_t *at = b + li->off;
        int now = 0;
        for (pass = 0; pass < 2; pass++)
            for (k = 0; k < li->n; k++) {
                const struct JGEnt *e = &m->ent[li->first + k];
                if (e->gone != pass) continue;
                memcpy(at, e->b, ENTRY);
                at += ENTRY;
                now += !pass;
            }
        w32(b + m->lists + 8 * l + 4, (uint32_t)now);
    }
    *out = b; *outn = m->next = size;
    return size != n || memcmp(b, was, n) != 0;
}

void jg_written(JGraf *g, int mi)
{
    JGMission *m = &g->mis[mi];
    int l, k;
    for (k = 0; k < m->nent; k++) m->ent[k].filed = m->ent[k].tag;
    m->size = m->next;
    for (l = 0; l < m->nlist; l++)
        for (m->list[l].now = k = 0; k < m->list[l].n; k++) m->list[l].now += !m->ent[m->list[l].first + k].gone;
}

void jg_free(JGraf *g)
{
    int i;
    for (i = 0; i < g->nmis; i++) mission_free(&g->mis[i]);
    for (i = 0; i < g->ntag; i++) tag_free(&g->tag[i]);
    free(g->mis); free(g->tag); free(g->set);
    memset(g, 0, sizeof *g);
}
