/* m51: a stage's spray cans: see jcans.h */
#include "jcans.h"
#include <stdlib.h>
#include <string.h>

#define LISTS   132         /* the header's block 10; the script's four */
#define SCRIPT  0x174
#define COMMAND 84
#define PUT_OUT 94          /* the command that puts a list out */
#define CAN     16

const char *jcan_name(int type)
{
    static const char *const nm[6] = { "Yellow can", "Blue can", "Red can", "Red can", "Green can", "Versus item" };
    return type >= 0 && type < 6 ? nm[type] : "Unknown can";
}

static int fits(size_t n, uint32_t off, uint32_t cnt, uint32_t size) { return cnt < 100000 && (size_t)off + (size_t)cnt * size <= n; }

static void get(const uint8_t *b, JCan *c)
{
    int k;
    for (k = 0; k < 3; k++) { uint32_t v = jmf_u32(b + 4 * k); memcpy(&c->p[k], &v, 4); }
    c->type = (int)jmf_u32(b + 12);
}
static void put(uint8_t *b, const JCan *c)
{
    int k;
    for (k = 0; k < 3; k++) { uint32_t v; memcpy(&v, &c->p[k], 4); jmf_w32(b + 4 * k, v); }
    jmf_w32(b + 12, (uint32_t)c->type);
}

static int in_list(const JCan *c, int n, int l)
{
    int k, q = 0;
    for (k = 0; k < n; k++) q += c[k].list == l;
    return q;
}

int jcan_mission_add(JCans *c, int kind, const uint8_t *b, size_t n)
{
    JCMission m, *nm = (JCMission *)realloc(c->mis, sizeof m * (size_t)(c->nmis + 1));
    uint32_t i, j;
    int l, k, all = 0;
    if (!nm) return -1;
    c->mis = nm;
    memset(&m, 0, sizeof m);
    m.kind = kind;
    if (n >= 0x220) {
        m.lists = jmf_u32(b + LISTS); m.nlist = (int)jmf_u32(b + LISTS + 4);
        if (!m.lists || m.nlist < 0 || m.nlist > 1000 || !fits(n, m.lists, (uint32_t)m.nlist, 8)) m.nlist = 0;
    }
    for (l = 0; l < m.nlist; l++) {
        const uint32_t o = jmf_u32(b + m.lists + 8 * l), q = jmf_u32(b + m.lists + 8 * l + 4);
        if (q && !fits(n, o, q, CAN)) { m.nlist = 0; all = 0; break; }
        all += (int)q;
    }
    m.list = (struct JCList *)calloc((size_t)m.nlist + 1, sizeof *m.list);
    m.can = (JCan *)malloc(sizeof(JCan) * (size_t)(all + 1));
    m.was = (JCan *)malloc(sizeof(JCan) * (size_t)(all + 1));
    if (!m.list || !m.can || !m.was) { free(m.list); free(m.can); free(m.was); return -1; }
    for (l = 0; l < m.nlist; l++) {
        struct JCList *li = &m.list[l];
        li->off = li->at = jmf_u32(b + m.lists + 8 * l);
        li->n0 = li->now = (int)jmf_u32(b + m.lists + 8 * l + 4);
        for (k = 0; k < li->n0; k++) { get(b + li->off + CAN * k, &m.can[m.n]); m.can[m.n++].list = l; }
    }
    memcpy(m.was, m.can, sizeof(JCan) * (size_t)m.n);
    m.nwas = m.n;
    for (k = 0; k < 4 && m.nlist; k++) {
        const uint32_t o = jmf_u32(b + SCRIPT + 8 * k), q = jmf_u32(b + SCRIPT + 8 * k + 4);
        if (k == 1 || !o || !fits(n, o, q, COMMAND)) continue;      /* 1: what it waits for */
        for (i = 0; i < q; i++)
            if (jmf_u32(b + o + COMMAND * i + 16) == PUT_OUT && (j = jmf_u32(b + o + COMMAND * i + 20)) < 32) m.spawned |= 1u << j;
    }
    c->mis[c->nmis++] = m;
    return 0;
}

int jcan_list(const JCans *c, int mi)
{
    const JCMission *m = &c->mis[mi];
    int l, best = -1, bn = -1;
    for (l = 0; l < m->nlist && l < 32; l++) {
        const int n = in_list(m->was, m->nwas, l);
        if ((m->spawned >> l & 1) && n > bn) { best = l; bn = n; }
    }
    return best;
}

int jcan_add(JCans *c, int mi, int list, const float p[3], int type)
{
    JCMission *m = &c->mis[mi];
    JCan *nc = (JCan *)realloc(m->can, sizeof *nc * (size_t)(m->n + 1));
    if (!nc) return -1;
    m->can = nc;
    memcpy(nc[m->n].p, p, 12);
    nc[m->n].type = type;
    nc[m->n].list = list;
    return m->n++;
}

void jcan_del(JCans *c, int mi, int i)
{
    JCMission *m = &c->mis[mi];
    memmove(m->can + i, m->can + i + 1, sizeof(JCan) * (size_t)(m->n - i - 1));
    m->n--;
}

/* a state: each mission's number of cans, then all their cans */
void *jcan_state(const JCans *c)
{
    size_t n = 0;
    int i, *st;
    JCan *q;
    for (i = 0; i < c->nmis; i++) n += (size_t)c->mis[i].n;
    st = (int *)malloc(sizeof(int) * (size_t)(c->nmis + 1) + sizeof(JCan) * n);
    if (!st) return NULL;
    q = (JCan *)(st + c->nmis);
    for (i = 0; i < c->nmis; q += c->mis[i++].n) { st[i] = c->mis[i].n; memcpy(q, c->mis[i].can, sizeof(JCan) * (size_t)c->mis[i].n); }
    return st;
}

void jcan_set_state(JCans *c, const void *state)
{
    const int *st = (const int *)state;
    const JCan *q = (const JCan *)(st + c->nmis);
    int i;
    for (i = 0; i < c->nmis; q += st[i++]) {
        JCan *nc = (JCan *)realloc(c->mis[i].can, sizeof(JCan) * (size_t)(st[i] + 1));
        if (!nc) continue;
        c->mis[i].can = nc;
        memcpy(nc, q, sizeof(JCan) * (size_t)st[i]);
        c->mis[i].n = st[i];
    }
}

static int same_can(const JCan *a, const JCan *b)
{
    int k;
    for (k = 0; k < 3; k++) if (!(a->p[k] - b->p[k] < 0.1f && b->p[k] - a->p[k] < 0.1f)) return 0;
    return a->type == b->type;
}
static int find_can(const JCMission *m, const JCan *as) { int i; for (i = 0; i < m->n && !same_can(&m->can[i], as); i++) ; return i < m->n ? i : -1; }

/* m65: a change is one can changed, taken out or (at the end) added */
int jcan_spread(JCans *c, int mi, const void *before)
{
    const int *st = (const int *)before;
    const JCan *was = (const JCan *)(st + c->nmis);
    const int n0 = st[mi], n1 = c->mis[mi].n;
    JCan *now = (JCan *)malloc(sizeof *now * (size_t)(n1 + 1)), *nc;
    int i, m, done = 1;
    if (!now) return 1;
    memcpy(now, c->mis[mi].can, sizeof *now * (size_t)n1);
    for (i = 0; i < mi; i++) was += st[i];
    jcan_set_state(c, before);                  /* the others from where they were: the last of a run of changes counts */
    if ((nc = (JCan *)realloc(c->mis[mi].can, sizeof *nc * (size_t)(n1 + 1)))) { c->mis[mi].can = nc; memcpy(nc, now, sizeof *nc * (size_t)n1); c->mis[mi].n = n1; }
    for (i = 0; i < n0 && i < n1 && !memcmp(&was[i], &now[i], sizeof *now); i++) ;
    for (m = 0; m < c->nmis; m++) {
        JCMission *o = &c->mis[m];
        int k;
        if (m == mi || o->kind != c->mis[mi].kind) continue;
        if (n1 > n0) {
            if (jcan_list(c, m) >= 0 && find_can(o, &now[n1 - 1]) < 0) done += jcan_add(c, m, jcan_list(c, m), now[n1 - 1].p, now[n1 - 1].type) >= 0;
        } else if (i < n0 && (k = find_can(o, &was[i])) >= 0) {
            if (n1 < n0) jcan_del(c, m, k);
            else { memcpy(o->can[k].p, now[i].p, 12); o->can[k].type = now[i].type; }
            done++;
        }
    }
    free(now);
    return done;
}

int jcan_write(JCans *c, int mi, const uint8_t *was, size_t n, JMFile *f)
{
    JCMission *m = &c->mis[mi];
    int l, k;
    if (!m->nlist) return 0;
    if (n < 0x220 || jmf_u32(was + LISTS) != m->lists || (int)jmf_u32(was + LISTS + 4) != m->nlist || !fits(n, m->lists, (uint32_t)m->nlist, 8)) return -1;
    for (l = 0; l < m->nlist; l++)
        if (jmf_u32(was + m->lists + 8 * l) != m->list[l].at || (int)jmf_u32(was + m->lists + 8 * l + 4) != m->list[l].now) return -1;
    for (l = 0; l < m->nlist; l++) {
        struct JCList *li = &m->list[l];
        uint32_t at = li->off;
        li->nnext = in_list(m->can, m->n, l);
        if (li->nnext > li->n0 && !(at = jmf_tail(f, CAN * (size_t)li->nnext))) return -1;
        li->next = at;
        for (k = 0; k < m->n; k++) if (m->can[k].list == l) { put(f->b + at, &m->can[k]); at += CAN; }
        jmf_w32(f->b + m->lists + 8 * l, li->next);
        jmf_w32(f->b + m->lists + 8 * l + 4, (uint32_t)li->nnext);
    }
    return 0;
}

void jcan_written(JCans *c, int mi)
{
    JCMission *m = &c->mis[mi];
    int l;
    for (l = 0; l < m->nlist; l++) { m->list[l].at = m->list[l].next; m->list[l].now = m->list[l].nnext; }
}

void jcan_free(JCans *c)
{
    int i;
    for (i = 0; i < c->nmis; i++) { free(c->mis[i].list); free(c->mis[i].can); free(c->mis[i].was); }
    free(c->mis);
    memset(c, 0, sizeof *c);
}
