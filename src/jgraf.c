/* m42: a stage's graffiti: see jgraf.h */
#include "jgraf.h"
#include <math.h>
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

/* the graffiti of a record: the one already known, or a new one */
static int tag_of(JGraf *g, const uint8_t *r, int id)
{
    JTag t, *nt;
    int i, k;
    memset(&t, 0, sizeof t);
    t.id = id; t.set = -1;
    for (k = 0; k < 3; k++) t.p[k] = f32(r + 0x90 + 4 * k);
    t.marks = (int)u32(r + 0xA0);
    t.type = (int)u32(r + 0xA4);
    t.dat = (int)u32(r + 0xA8);
    if (t.type < 0 || t.type > 5 || t.marks < 0 || t.marks > 10) return -1;
    for (i = 0; i < g->ntag; i++) {
        const JTag *o = &g->tag[i];
        if (o->id == t.id && o->type == t.type && o->dat == t.dat
                && fabsf(o->p[0] - t.p[0]) + fabsf(o->p[1] - t.p[1]) + fabsf(o->p[2] - t.p[2]) < 0.1f) return i;
    }
    nt = (JTag *)realloc(g->tag, sizeof t * (size_t)(g->ntag + 1));
    if (!nt) return -1;
    g->tag = nt;
    g->tag[g->ntag] = t;
    return g->ntag++;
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
            memcpy(e->b, b + o + ENTRY * j, ENTRY);
            e->gone = 0;
            r = u32(e->b + 8);
            e->tag = u32(e->b) == 0 && r && fits(n, r, 1, RECORD) ? tag_of(g, b + r, (int)u32(e->b + 4)) : -1;
        }
    }
    script_read(&m, b, n);
    /* its set: the one its graffiti are in, or a new one */
    m.set = -1;
    for (k = 0; k < m.nent; k++) if (m.ent[k].tag >= 0 && g->tag[m.ent[k].tag].set >= 0) { m.set = g->tag[m.ent[k].tag].set; break; }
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
int jg_paint_add(JGraf *g, int set, const uint8_t *b, size_t n)
{
    size_t o = 0;
    int got = 0, i, k, q;
    while (o + 0x110 <= n) {
        int no = (int)u32(b + o);
        uint32_t size = u32(b + o + 4), vo = u32(b + o + 0xF4), nv = u32(b + o + 0xF8), io = u32(b + o + 0x104), ni = u32(b + o + 0x108);
        const uint8_t *m = b + o + 0x60;
        JTag *t = NULL;
        if (no < 0 || size < 0x110 || o + size > n) break;
        for (i = 0; i < g->ntag; i++) if (g->tag[i].set == set && g->tag[i].dat == no && !g->tag[i].nv) { t = &g->tag[i]; break; }
        if (t && u32(b + o + 0xFC) == 0x1206 && u32(b + o + 0x100) == 32 && nv < 65536 && ni < 1000000
                && 0x60 + (size_t)vo + 32 * (size_t)nv <= size && 0x60 + (size_t)io + 2 * (size_t)ni <= size) {
            float *np = (float *)realloc(g->paint, sizeof(float) * 3 * ((size_t)g->npaint + ni + 1)), M[16];
            if (!np) return got;
            g->paint = np;
            for (k = 0; k < 16; k++) M[k] = f32(b + o + 0x10 + 4 * k);
            t->v0 = g->npaint;
            for (k = 0; k + 2 < (int)ni; k += 3)
                for (q = 0; q < 3; q++) {
                    uint32_t v = (uint32_t)(m[io + 2 * (k + q)] | m[io + 2 * (k + q) + 1] << 8);
                    const uint8_t *s = m + vo + 32 * (v < nv ? v : 0);
                    float x = f32(s), y = f32(s + 4), z = f32(s + 8), *d = g->paint + 3 * g->npaint++;
                    for (i = 0; i < 3; i++) d[i] = x * M[i] + y * M[4 + i] + z * M[8 + i] + M[12 + i];
                }
            t->nv = g->npaint - t->v0;
            got++;
        }
        o += size;
    }
    return got;
}

/* the missions asked for */
static int first(int m) { return m < 0 ? 0 : m; }
static int last(const JGraf *g, int m) { return m < 0 ? g->nmis : m + 1; }

static int in_mission(const JGMission *m, int tag)
{
    int k;
    for (k = 0; k < m->nent; k++) if (m->ent[k].tag == tag && !m->ent[k].gone) return 1;
    return 0;
}

int jg_here(const JGraf *g, int m, int tag)
{
    int i, n = 0;
    for (i = first(m); i < last(g, m); i++) n += in_mission(&g->mis[i], tag);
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
        if (!m->need || !in_mission(m, tag)) continue;
        for (l = 0; l < m->nlist && l < 32; l++)
            if (m->spawned >> l & 1)
                for (k = 0; k < m->list[l].n; k++) {
                    const struct JGEnt *e = &m->ent[m->list[l].first + k];
                    left += e->tag >= 0 && e->tag != tag && !e->gone && (uint32_t)g->tag[e->tag].id >= 3;
                }
        if (left < m->need) return m->no;
    }
    return -1;
}

void jg_remove(JGraf *g, int m, int tag)
{
    int i, k;
    for (i = first(m); i < last(g, m); i++)
        for (k = 0; k < g->mis[i].nent; k++) if (g->mis[i].ent[k].tag == tag) g->mis[i].ent[k].gone = 1;
}

int jg_gone(const JGraf *g, int m)
{
    int i, k, n = 0;
    for (i = first(m); i < last(g, m); i++) for (k = 0; k < g->mis[i].nent; k++) n += g->mis[i].ent[k].gone;
    return n;
}

uint8_t *jg_state(const JGraf *g)
{
    size_t n = 1;
    int i, k;
    uint8_t *st, *o;
    for (i = 0; i < g->nmis; i++) n += (size_t)g->mis[i].nent;
    o = st = (uint8_t *)malloc(n);
    for (i = 0; st && i < g->nmis; i++) for (k = 0; k < g->mis[i].nent; k++) *o++ = g->mis[i].ent[k].gone;
    return st;
}

void jg_set_state(JGraf *g, const uint8_t *st)
{
    int i, k;
    for (i = 0; i < g->nmis; i++) for (k = 0; k < g->mis[i].nent; k++) g->mis[i].ent[k].gone = *st++;
}

int jg_write(const JGraf *g, int mi, uint8_t *b, size_t n)
{
    const JGMission *m = &g->mis[mi];
    int l, k, pass, changed = 0;
    if (n < 0x220 || u32(b + LISTS) != m->lists || (int)u32(b + LISTS + 4) != m->nlist || !fits(n, m->lists, (uint32_t)m->nlist, 8)) return -1;
    for (l = 0; l < m->nlist; l++)
        if (u32(b + m->lists + 8 * l) != m->list[l].off || (int)u32(b + m->lists + 8 * l + 4) != m->list[l].now
                || (m->list[l].n && !fits(n, m->list[l].off, (uint32_t)m->list[l].n, ENTRY))) return -1;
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
    for (l = 0; l < m->nlist; l++)
        for (m->list[l].now = k = 0; k < m->list[l].n; k++) m->list[l].now += !m->ent[m->list[l].first + k].gone;
}

void jg_free(JGraf *g)
{
    int i;
    for (i = 0; i < g->nmis; i++) mission_free(&g->mis[i]);
    free(g->mis); free(g->tag); free(g->set); free(g->paint);
    memset(g, 0, sizeof *g);
}
