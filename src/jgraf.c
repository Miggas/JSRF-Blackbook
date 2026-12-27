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
    return a == b || (p->set == q->set && p->id == q->id && p->type == q->type && p->dat == q->dat && p->marks == q->marks);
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

static void mission_free(JGMission *m) { free(m->list); free(m->ent); }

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
            if (g->tag[a].id < 0 || g->tag[a].id != g->tag[b].id || g->tag[a].type != g->tag[b].type || g->tag[a].dat != g->tag[b].dat) break;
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
struct Paint { int no; size_t off; uint32_t size, sum, vo, nv, io, ni; };

/* the record at *o, and *o past it: 0 read, 1 the file's end; ni 0: a mesh of another kind */
static int paint_next(const uint8_t *b, size_t n, size_t *o, struct Paint *p)
{
    const uint8_t *r = b + *o;
    uint32_t i;
    if (*o + 0x110 > n) return 1;
    p->no = (int)u32(r); p->size = u32(r + 4); p->off = *o;
    if (p->no < 0 || p->size < 0x110 || *o + p->size > n) return 1;
    p->vo = u32(r + 0xF4); p->nv = u32(r + 0xF8); p->io = u32(r + 0x104); p->ni = u32(r + 0x108);
    if (u32(r + 0xFC) != 0x1206 || u32(r + 0x100) != 32 || p->nv >= 65536 || p->ni >= 1000000
            || 0x60 + (size_t)p->vo + 32 * (size_t)p->nv > p->size || 0x60 + (size_t)p->io + 2 * (size_t)p->ni > p->size) p->ni = 0;
    for (p->sum = 2166136261u, i = 0x60; i < p->size; i++) p->sum = (p->sum ^ r[i]) * 16777619u;
    *o += p->size;
    return 0;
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
    int got = 0, i, k, q;
    while (!paint_next(b, n, &o, &p)) {
        const uint8_t *md = b + p.off + 0x60;
        JTag *t = NULL;
        float *np;
        for (i = 0; i < m->nent && !t; i++)
            if (m->ent[i].tag >= 0 && g->tag[m->ent[i].tag].dat == p.no) t = &g->tag[m->ent[i].tag];
        if (!t || t->nv || !p.ni) continue;
        np = (float *)realloc(g->paint, sizeof(float) * 3 * ((size_t)g->npaint + p.ni + 1));
        if (!np) return got;
        g->paint = np;
        for (k = 0; k < 16; k++) t->mat[k] = f32(b + p.off + 0x10 + 4 * k);
        t->sum = p.sum;
        t->v0 = g->npaint;
        for (k = 0; k + 2 < (int)p.ni; k += 3)
            for (q = 0; q < 3; q++) {
                uint32_t v = (uint32_t)(md[p.io + 2 * (k + q)] | md[p.io + 2 * (k + q) + 1] << 8);
                const uint8_t *s = md + p.vo + 32 * (v < p.nv ? v : 0);
                float x = f32(s), y = f32(s + 4), z = f32(s + 8), *d = g->paint + 3 * g->npaint++;
                for (i = 0; i < 3; i++) d[i] = x * t->mat[i] + y * t->mat[4 + i] + z * t->mat[8 + i] + t->mat[12 + i];
            }
        t->nv = g->npaint - t->v0;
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

int jg_copy(JGraf *g, int tag)
{
    JTag *nt = (JTag *)realloc(g->tag, sizeof *nt * (size_t)(g->ntag + 1)), *t;
    float *np;
    if (!nt) return -1;
    g->tag = nt;
    t = &g->tag[g->ntag];
    *t = g->tag[tag];
    t->moved = 1;
    np = (float *)realloc(g->paint, sizeof(float) * 3 * ((size_t)g->npaint + (size_t)t->nv + 1));
    if (!np) return -1;
    g->paint = np;
    t->geo = (float *)malloc(sizeof(float) * (size_t)t->ngeo);
    if (!t->geo) return -1;
    memcpy(t->geo, g->tag[tag].geo, sizeof(float) * (size_t)t->ngeo);
    memcpy(g->paint + 3 * (size_t)g->npaint, g->paint + 3 * (size_t)t->v0, sizeof(float) * 3 * (size_t)t->nv);
    t->v0 = g->npaint;
    g->npaint += t->nv;
    return g->ntag++;
}

void jg_drop_last(JGraf *g)
{
    const JTag *t = &g->tag[--g->ntag];
    g->npaint -= t->nv;
    free(t->geo);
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

/* m46: a moved one's record: its places as they are now, over those the file has, which must be as they were left */
static int write_places(const JGraf *g, const struct JGEnt *e, uint8_t *b, size_t n)
{
    const JTag *now = &g->tag[e->tag], *was = &g->tag[e->filed];
    struct Places at[5];
    const uint32_t rec = u32(e->b + 8);
    int k, i, floats, pass, np = places(b, n, rec, at, &floats);
    uint32_t j;
    if (!np || floats != now->ngeo || has_of(b + rec) != now->has) return -1;
    for (pass = 0; pass < 2; pass++)
        for (i = k = 0; k < np; k++)
            for (j = 0; j < at[k].n; j++, i++) {
                uint32_t v, w;
                memcpy(&v, &was->geo[i], 4); memcpy(&w, &now->geo[i], 4);
                if (pass) w32(b + at[k].off + 4 * j, w);
                else if (u32(b + at[k].off + 4 * j) != v) return -1;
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

int jg_write_paint(JGraf *g, int mi, uint8_t *b, size_t n)
{
    JGMission *m = &g->mis[mi];
    int k, i;
    for (k = 0; k < m->nent; k++) {
        struct JGEnt *e = &m->ent[k];
        const JTag *t;
        struct Paint p;
        size_t o = 0;
        uint8_t *at;
        if (e->tag == e->filed) continue;
        t = &g->tag[e->tag];
        do if (paint_next(b, n, &o, &p)) return -1; while (p.no != t->dat);
        if (p.sum != t->sum) return -1;             /* another paint than the one shown */
        at = b + p.off + 0x10;
        if (!e->hasmat) { for (i = 0; i < 16; i++) e->mat[i] = f32(at + 4 * i); e->hasmat = 1; }
        for (i = 0; i < 16; i++) {
            uint32_t v;
            memcpy(&v, e->tag == e->tag0 ? &e->mat[i] : &t->mat[i], 4);
            w32(at + 4 * i, v);
        }
    }
    return jg_moved(g, mi) > 0;
}

int jg_write(const JGraf *g, int mi, uint8_t *b, size_t n)
{
    const JGMission *m = &g->mis[mi];
    int l, k, pass, changed = 0;
    if (n < 0x220 || u32(b + LISTS) != m->lists || (int)u32(b + LISTS + 4) != m->nlist || !fits(n, m->lists, (uint32_t)m->nlist, 8)) return -1;
    for (l = 0; l < m->nlist; l++)
        if (u32(b + m->lists + 8 * l) != m->list[l].off || (int)u32(b + m->lists + 8 * l + 4) != m->list[l].now
                || (m->list[l].n && !fits(n, m->list[l].off, (uint32_t)m->list[l].n, ENTRY))) return -1;
    for (k = 0; k < m->nent; k++)                       /* m46: first: an entry's place in the lists may change after it */
        if (m->ent[k].tag != m->ent[k].filed) {
            if (write_places(g, &m->ent[k], b, n)) return -1;
            changed = 1;
        }
    for (l = 0; l < m->nlist; l++) {
        const struct JGList *li = &m->list[l];
        uint8_t *at = b + li->off;
        int now = 0;
        for (pass = 0; pass < 2; pass++)
            for (k = 0; k < li->n; k++) {
                const struct JGEnt *e = &m->ent[li->first + k];
                if (e->gone != pass) continue;
                if (memcmp(at, e->b, ENTRY)) { memcpy(at, e->b, ENTRY); changed = 1; }
                at += ENTRY;
                now += !pass;
            }
        if (now != li->now) { w32(b + m->lists + 8 * l + 4, (uint32_t)now); changed = 1; }
    }
    return changed;
}

void jg_written(JGraf *g, int mi)
{
    JGMission *m = &g->mis[mi];
    int l, k;
    for (k = 0; k < m->nent; k++) m->ent[k].filed = m->ent[k].tag;
    for (l = 0; l < m->nlist; l++)
        for (m->list[l].now = k = 0; k < m->list[l].n; k++) m->list[l].now += !m->ent[m->list[l].first + k].gone;
}

void jg_free(JGraf *g)
{
    int i;
    for (i = 0; i < g->nmis; i++) mission_free(&g->mis[i]);
    for (i = 0; i < g->ntag; i++) free(g->tag[i].geo);
    free(g->mis); free(g->tag); free(g->set); free(g->paint);
    memset(g, 0, sizeof *g);
}
