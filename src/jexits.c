/* m59: where a mission's ways out lead: see jexits.h */
#include "jexits.h"
#include "jnewmis.h"
#include <stdlib.h>
#include <string.h>

#define u32 jmf_u32
#define w32 jmf_w32
enum { SCRIPT = 0x174, EXITS = 0x194, CMD = 84, SIZE = 68 };

static int list(const uint8_t *b, size_t n, uint32_t at, size_t size, uint32_t *off)
{
    const uint32_t o = n < 0x220 ? 0 : u32(b + at), c = n < 0x220 ? 0 : u32(b + at + 4);
    *off = o;
    return !o || c > 100000 || (size_t)o + c * size > n ? 0 : (int)c;
}

/* flag v among those a command has at k (0 waits for, 8 sets) */
static int has(const uint8_t *b, size_t n, const uint8_t *cmd, int k, uint32_t v)
{
    const uint32_t p = u32(cmd + k), m = u32(cmd + k + 4);
    uint32_t j;
    if (!p || m > 1000 || (size_t)p + 4 * m > n) return 0;
    for (j = 0; j < m; j++) if (u32(b + p + 4 * j) == v) return 1;
    return 0;
}

/* each line's flags, then what leaves when they're set */
static int read_uses(JXMis *m, const uint8_t *b, size_t n)
{
    uint32_t lo, wo;
    const int nl = list(b, n, SCRIPT + 8, CMD, &lo), nw = list(b, n, SCRIPT + 24, CMD, &wo);
    int i, j, k;
    for (i = 0; i < nl; i++) {
        const uint8_t *q = b + lo + CMD * i;
        const uint32_t p = u32(q + 8), c = u32(q + 12), line = u32(q + 28);
        if (u32(q + 16) != 1 || line > 255 || !p || c > 1000 || (size_t)p + 4 * c > n) continue;
        for (j = 0; j < (int)c; j++) for (k = 0; k < nw; k++) {
            const uint8_t *w = b + wo + CMD * k;
            const uint32_t v = u32(b + p + 4 * j), e = u32(w + 20);
            JXUse *nu;
            if (!(v & 0x80000u) || u32(w + 16) != 230 || e >= (uint32_t)m->n || e > 127 || !has(b, n, w, 0, v)) continue;
            if (!(nu = (JXUse *)realloc(m->use, sizeof *nu * (size_t)(m->nuse + 1)))) return -1;
            m->use = nu;
            nu[m->nuse].line = (uint8_t)line;
            nu[m->nuse++].exit = (int8_t)e;
        }
    }
    return 0;
}

/* the lines crossing which skates the player somewhere: the script's command 74, on a flag of theirs */
static int read_pairs(JXMis *m, const uint8_t *b, size_t n)
{
    uint32_t lo, wo;
    const int nl = list(b, n, SCRIPT + 8, CMD, &lo), nw = list(b, n, SCRIPT + 16, CMD, &wo);
    int i, j, k;
    for (i = 0; i < nl; i++) {
        const uint8_t *q = b + lo + CMD * i;
        const uint32_t p = u32(q + 8), c = u32(q + 12), line = u32(q + 28);
        if (u32(q + 16) != 1 || line > 255 || !p || c > 1000 || (size_t)p + 4 * c > n) continue;
        for (j = 0; j < (int)c; j++) for (k = 0; k < nw; k++) {
            const uint8_t *w = b + wo + CMD * k;
            const uint32_t v = u32(b + p + 4 * j), to = u32(w + 24), t = u32(w + 32), z = u32(w + 36);
            JXPair *np;
            if (!(v & 0x80000u) || u32(w + 16) != 74 || to > 1000 || !has(b, n, w, 0, v)) continue;
            if (!(np = (JXPair *)realloc(m->pair, sizeof *np * (size_t)(m->npair + 1)))) return -1;
            m->pair = np;
            np[m->npair].line = (uint8_t)line; np[m->npair].out = (int16_t)to;
            np[m->npair].cam = (int16_t)((z & 0xFFFF0000u) == JNM_CAM && (z & 0xFFFF) < 1000 ? (int)(z & 0xFFFF) : -1);
            np[m->npair++].in = (int16_t)((t & 0xFFFF0000u) == JNM_PAIR && (t & 0xFFFF) < 1000 ? (int)(t & 0xFFFF) : -1);
        }
    }
    return 0;
}

const JXPair *jexit_pair(const JExits *c, int mi, int line)
{
    const JXMis *m = &c->mis[mi];
    int i;
    for (i = 0; i < m->npair; i++) if (m->pair[i].line == line) return &m->pair[i];
    return NULL;
}

int jexit_mission_add(JExits *c, const uint8_t *b, size_t n)
{
    JXMis m, *nm = (JXMis *)realloc(c->mis, sizeof m * (size_t)(c->nmis + 1));
    int i;
    if (!nm) return -1;
    c->mis = nm;
    memset(&m, 0, sizeof m);
    m.n = list(b, n, EXITS, SIZE, &m.off);
    if (!(m.e = (JXExit *)calloc((size_t)m.n + 1, sizeof *m.e))) return -1;
    for (i = 0; i < m.n; i++) {
        const uint8_t *q = b + m.off + SIZE * i;
        m.e[i].how = (int32_t)u32(q); m.e[i].to = (int32_t)u32(q + 4); m.e[i].spawn = (int32_t)u32(q + 8);
    }
    if (read_uses(&m, b, n) || read_pairs(&m, b, n)) { free(m.e); free(m.use); free(m.pair); return -1; }
    c->mis[c->nmis++] = m;
    return 0;
}

void jexit_free(JExits *c)
{
    int i;
    for (i = 0; i < c->nmis; i++) { free(c->mis[i].e); free(c->mis[i].use); free(c->mis[i].pair); }
    free(c->mis);
    memset(c, 0, sizeof *c);
}

int jexit_of(const JExits *c, int mi, int line, int k)
{
    const JXMis *m = &c->mis[mi];
    int i, j;
    for (i = 0; i < m->nuse; i++) {
        const int e = m->use[i].exit;
        if (m->use[i].line != line || m->e[e].how < 251 || m->e[e].how > 253) continue;
        for (j = 0; j < i && (m->use[j].line != line || m->use[j].exit != e); j++) ;       /* once each */
        if (j == i && !k--) return e;
    }
    return -1;
}

int jexit_lines(const JExits *c, int mi, int e)
{
    uint8_t seen[256] = { 0 };
    const JXMis *m = &c->mis[mi];
    int i, n = 0;
    for (i = 0; i < m->nuse; i++) if (m->use[i].exit == e && !seen[m->use[i].line]++) n++;
    return n;
}

void jexit_set(JExits *c, int mi, int e, int to, int spawn, int other_stage)
{
    JXExit *x = &c->mis[mi].e[e];
    if (to != x->to && other_stage && x->how == 251) x->how = 252;      /* 251 goes on at once, for the same stage: the game's fade for others */
    x->to = to;
    x->spawn = spawn;
}

void *jexit_state(const JExits *c)
{
    size_t n = 0;
    int m;
    JXExit *st;
    for (m = 0; m < c->nmis; m++) n += (size_t)c->mis[m].n;
    if (!(st = (JXExit *)malloc(sizeof *st * (n + 1)))) return NULL;
    for (m = 0, n = 0; m < c->nmis; n += (size_t)c->mis[m++].n) memcpy(st + n, c->mis[m].e, sizeof *st * (size_t)c->mis[m].n);
    return st;
}

void jexit_set_state(JExits *c, const void *state)
{
    const JXExit *st = (const JXExit *)state;
    int m;
    for (m = 0; m < c->nmis; st += c->mis[m++].n) memcpy(c->mis[m].e, st, sizeof *st * (size_t)c->mis[m].n);
}

int jexit_write(const JExits *c, int mi, const uint8_t *was, size_t n, JMFile *f)
{
    const JXMis *m = &c->mis[mi];
    uint32_t off;
    int i;
    if (!m->n) return 0;
    if (list(was, n, EXITS, SIZE, &off) != m->n || off != m->off || (size_t)off + SIZE * (size_t)m->n > f->size0) return -1;
    for (i = 0; i < m->n; i++) {
        uint8_t *q = f->b + off + SIZE * i;
        w32(q, (uint32_t)m->e[i].how); w32(q + 4, (uint32_t)m->e[i].to); w32(q + 8, (uint32_t)m->e[i].spawn);
    }
    return 0;
}
