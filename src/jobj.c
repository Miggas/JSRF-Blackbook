/* m63: a Wavefront .obj: see jobj.h */
#include "jobj.h"
#include "util.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MOST 4000000                        /* corners, triangles: past any map */

/* room for one more in a list that doubles; 0, -1 */
static int room(void **p, int n, size_t size)
{
    void *q;
    if (n && (n & (n - 1))) return 0;
    if (n > MOST || !(q = realloc(*p, size * (size_t)(n ? 2 * n : 1)))) return -1;
    *p = q;
    return 0;
}
#define ROOM(p, n) room((void **)&(p), n, sizeof *(p))

static char *skip(char *s) { while (*s == ' ' || *s == '\t') s++; return s; }
static char *word_end(char *s) { while (*s && *s != ' ' && *s != '\t') s++; return s; }

/* the next line, cut at its end, with one that goes on (\) joined; NULL no more */
static char *line(char **at)
{
    char *s = *at, *e = s, *o;
    if (!*s) return NULL;
    for (o = s; *e && *e != '\n'; ) {
        if (*e == '\\' && (e[1] == '\n' || (e[1] == '\r' && e[2] == '\n'))) { e += e[1] == '\r' ? 3 : 2; *o++ = ' '; continue; }
        *o++ = *e++;
    }
    *at = *e ? e + 1 : e;
    while (o > s && isspace((unsigned char)o[-1])) o--;
    *o = 0;
    return skip(s);
}

static int numbers(char *s, float *f, int n)        /* how many there are, up to n */
{
    int k;
    for (k = 0; k < n; k++) {
        char *e;
        f[k] = strtof(s, &e);
        if (e == s || !isfinite(f[k])) break;
        s = e;
    }
    return k;
}

static int key(char **s, const char *k)             /* the line begins with this word: past it */
{
    const size_t n = strlen(k);
    if (strncmp(*s, k, n) || ((*s)[n] && (*s)[n] != ' ' && (*s)[n] != '\t')) return 0;
    *s = skip(*s + n);
    return 1;
}

static void folder(const char *path, char *out, size_t n)
{
    char *a;
    snprintf(out, n, "%s", path);
    for (a = out + strlen(out); a > out && a[-1] != '/' && a[-1] != '\\'; a--) ;
    *a = 0;
}

/* a file named in another: as written, or from that one's folder, or by its name alone there, or in a folder textures or tex. 0 found */
static int find(const char *dir, const char *name, char *out, size_t n)
{
    static const char *const in[] = { "", "textures/", "Textures/", "tex/", "../textures/" };
    char w[1024];
    const char *base;
    int i;
    snprintf(w, sizeof w, "%s", name);
    for (i = 0; w[i]; i++) if (w[i] == '\\') w[i] = '/';
    if (w[0] == '/' || (w[0] && w[1] == ':')) { snprintf(out, n, "%s", w); if (is_file(out)) return 0; }
    else { snprintf(out, n, "%s%s", dir, w); if (is_file(out)) return 0; }
    base = strrchr(w, '/'); base = base ? base + 1 : w;
    for (i = 0; i < 5; i++) { snprintf(out, n, "%s%s%s", dir, in[i], base); if (is_file(out)) return 0; }
    snprintf(out, n, "%s", w);
    return -1;
}

/* a texture line's file: past its options, each with one word after it, or up to three numbers */
static char *map_name(char *s)
{
    while (*s == '-') {
        static const char *const one[] = { "-blendu", "-blendv", "-boost", "-texres", "-clamp", "-bm", "-imfchan", "-type", "-cc", "-colorspace" };
        char *e = word_end(s);
        const size_t l = (size_t)(e - s);
        const int many = l == 2 && strchr("ost", s[1]) ? 3 : l == 3 && !strncmp(s, "-mm", 3) ? 2 : 0;
        int k, n = 0;
        for (k = 0; k < 10; k++) n |= strlen(one[k]) == l && !strncmp(one[k], s, l);
        if (!many && !n) break;                     /* a name that begins so */
        s = skip(e);
        if (n) { s = skip(word_end(s)); continue; }
        for (k = 0; k < many; k++) {
            strtof(s, &e);
            if (e == s || (*e && *e != ' ' && *e != '\t')) break;      /* not a number: the name (of "1.png" too) */
            s = skip(e);
        }
    }
    return s;
}

static void materials(JObj *o, const char *dir, const char *name)
{
    char p[LPATH], md[LPATH], *b, *at, *s;
    size_t n;
    JOMat *m = NULL;
    if (find(dir, name, p, sizeof p) || !(b = read_file(p, &n))) { o->nomtl = 1; return; }
    folder(p, md, sizeof md);
    for (at = b; (s = line(&at)); ) {
        if (key(&s, "newmtl")) {
            if (ROOM(o->m, o->nm)) break;
            m = &o->m[o->nm++];
            memset(m, 0, sizeof *m);
            snprintf(m->name, sizeof m->name, "%s", s);
            m->kd[0] = m->kd[1] = m->kd[2] = 0.8f; m->d = 1;
        } else if (!m) continue;
        else if (key(&s, "Kd")) { float f[3]; if (numbers(s, f, 3) == 3) memcpy(m->kd, f, 12); }
        else if (key(&s, "d")) numbers(s, &m->d, 1);
        else if (key(&s, "Tr")) { float f; if (numbers(s, &f, 1) == 1) m->d = 1 - f; }
        else if (key(&s, "map_Kd")) find(md, map_name(s), m->map, sizeof m->map);
    }
    free(b);
}

static int named(JObj *o, const char *s)            /* an object's or group's number; -1 */
{
    int i;
    for (i = o->no - 1; i >= 0 && i > o->no - 200; i--) if (!strncmp(o->o[i], s, 127)) return i;
    if (ROOM(o->o, o->no)) return -1;
    snprintf(o->o[o->no], sizeof o->o[0], "%s", s);
    return o->no++;
}

/* one of a face's corners, "v/vt/vn": 0, -1 none more or none there is */
static int corner(const JObj *o, char **s, int c[3])
{
    const int n[3] = { o->nv, o->nvt, o->nvn };
    int k;
    char *a = skip(*s), *e;
    c[0] = c[1] = c[2] = -1;
    if (!*a) return -1;
    for (k = 0; k < 3; k++) {
        const long v = strtol(a, &e, 10);
        if (e != a) c[k] = v < 0 ? n[k] + (int)v : v > 0 && v <= n[k] ? (int)v - 1 : -1;
        if (c[k] < 0 || c[k] >= n[k]) c[k] = -1;
        a = e;
        if (*a != '/') break;
        a++;
    }
    *s = word_end(a);
    return c[0] < 0 ? -1 : 0;
}

/* a face of n corners in triangles: by its ears, as it may be bent in. 0, -1 no memory */
static int face(JObj *o, int (*c)[3], int n, int mat, int obj)
{
    float nr[3] = { 0, 0, 0 };
    int i, j, k, ax, ay, left = n;
    int *at = (int *)malloc(sizeof(int) * (size_t)n);
    if (!at) return -1;
    for (i = 0; i < n; i++) {                       /* the way it faces */
        const float *p = o->v[c[i][0]], *q = o->v[c[(i + 1) % n][0]];
        nr[0] += (p[1] - q[1]) * (p[2] + q[2]); nr[1] += (p[2] - q[2]) * (p[0] + q[0]); nr[2] += (p[0] - q[0]) * (p[1] + q[1]);
        at[i] = i;
    }
    k = fabsf(nr[0]) > fabsf(nr[1]) ? (fabsf(nr[0]) > fabsf(nr[2]) ? 0 : 2) : fabsf(nr[1]) > fabsf(nr[2]) ? 1 : 2;
    ax = (k + 1) % 3; ay = (k + 2) % 3;
    if (nr[k] < 0) { i = ax; ax = ay; ay = i; }
#define P(i) o->v[c[at[i]][0]]
#define TURN(a, b, d) (((b)[ax] - (a)[ax]) * ((d)[ay] - (a)[ay]) - ((b)[ay] - (a)[ay]) * ((d)[ax] - (a)[ax]))
    while (left >= 3) {
        int ear = -1;
        for (i = 0; left > 3 && i < left && ear < 0; i++) {
            const float *a = P((i + left - 1) % left), *b = P(i), *d = P((i + 1) % left);
            if (TURN(a, b, d) <= 0) continue;
            for (j = 0; j < left; j++) {
                const float *q = P(j);
                if (j == i || j == (i + 1) % left || j == (i + left - 1) % left) continue;
                if (TURN(a, b, q) >= 0 && TURN(b, d, q) >= 0 && TURN(d, a, q) >= 0 && memcmp(q, a, 12) && memcmp(q, b, 12) && memcmp(q, d, 12)) break;
            }
            if (j == left) ear = i;
        }
        if (ear < 0) ear = 1;                       /* the last three, or one that crosses itself */
        if (ROOM(o->t, o->nt)) { free(at); return -1; }
        {
            JOTri *t = &o->t[o->nt++];
            const int e[3] = { at[(ear + left - 1) % left], at[ear], at[(ear + 1) % left] };
            for (j = 0; j < 3; j++) { t->v[j] = c[e[j]][0]; t->t[j] = c[e[j]][1]; t->n[j] = c[e[j]][2]; }
            t->mat = mat; t->obj = obj;
        }
        memmove(at + ear, at + ear + 1, sizeof(int) * (size_t)(left - ear - 1));
        left--;
    }
#undef P
#undef TURN
    free(at);
    return 0;
}

int jobj_read(const char *path, JObj *o, char *err, size_t errn)
{
    char dir[LPATH], *b, *at, *s;
    size_t n;
    int mat = -1, obj = -1, bad = 0, i, cap = 0, (*c)[3] = NULL;
    char (*want)[128] = NULL;                       /* the materials faces ask for */
    int nwant = 0;
    memset(o, 0, sizeof *o);
    if (!(b = read_file(path, &n))) { snprintf(err, errn, "It can't be read."); return -1; }
    if (n < 4 || memchr(b, 0, n < 4096 ? n : 4096)) { free(b); snprintf(err, errn, "It isn't a text .obj file."); return -1; }
    if (!strncmp(b, "# JSRF Blackbook:", 17)) { const char *e = strchr(b, '\n'), *r = strstr(b, "right-handed"); o->first = r && e && r < e ? 1 : 2; }
    folder(path, dir, sizeof dir);
    for (at = b; !bad && (s = line(&at)); ) {
        if (*s == '#' || !*s) continue;
        if (key(&s, "v")) { bad = ROOM(o->v, o->nv); if (!bad && numbers(s, o->v[o->nv], 3) == 3) o->nv++; else if (!bad) { memset(o->v[o->nv++], 0, 12); } }
        else if (key(&s, "vt")) { bad = ROOM(o->vt, o->nvt); if (!bad) { o->vt[o->nvt][0] = o->vt[o->nvt][1] = 0; numbers(s, o->vt[o->nvt++], 2); } }
        else if (key(&s, "vn")) { bad = ROOM(o->vn, o->nvn); if (!bad) { memset(o->vn[o->nvn], 0, 12); numbers(s, o->vn[o->nvn++], 3); } }
        else if (key(&s, "f")) {
            int k = 0;
            for (;;) {
                if (k == cap) { int (*nc)[3] = (int (*)[3])realloc(c, sizeof *c * (size_t)(cap + 64)); if (!nc) { bad = 1; break; } c = nc; cap += 64; }
                if (!*skip(s)) break;
                if (corner(o, &s, c[k])) { k = 0; break; }
                if (++k > 100000) { k = 0; break; }
            }
            if (!bad && k >= 3) bad = face(o, c, k, mat, obj);
        } else if (key(&s, "l")) {
            JOLine l = { o->nlv, 0, obj };
            int q[3];
            while (!bad && *skip(s) && !corner(o, &s, q)) { bad = ROOM(o->lv, o->nlv); if (!bad) { o->lv[o->nlv++] = q[0]; l.n++; } }
            if (!bad && l.n > 1) { bad = ROOM(o->l, o->nl); if (!bad) o->l[o->nl++] = l; }
        } else if (key(&s, "usemtl")) {
            for (i = nwant - 1; i >= 0 && strncmp(want[i], s, 127); i--) ;
            if (i < 0) { bad = ROOM(want, nwant); if (!bad) { snprintf(want[nwant], sizeof want[0], "%s", s); i = nwant++; } }
            mat = i;
        } else if (key(&s, "o") || key(&s, "g")) { if (*s) obj = named(o, s); }
        else if (key(&s, "mtllib")) materials(o, dir, s);
    }
    free(b); free(c);
    if (!bad && nwant) {                            /* the materials they are, or one of that name with nothing known of it */
        int *is = (int *)malloc(sizeof(int) * (size_t)nwant), j;
        bad = !is;
        for (i = 0; !bad && i < nwant; i++) {
            for (j = 0; j < o->nm && strcmp(o->m[j].name, want[i]); j++) ;
            if (j == o->nm) {
                if ((bad = ROOM(o->m, o->nm))) break;
                memset(&o->m[j], 0, sizeof o->m[j]);
                snprintf(o->m[j].name, sizeof o->m[j].name, "%s", want[i]);
                o->m[j].kd[0] = o->m[j].kd[1] = o->m[j].kd[2] = 0.8f; o->m[j].d = 1;
                o->nm++;
            }
            is[i] = j;
        }
        for (i = 0; !bad && i < o->nt; i++) if (o->t[i].mat >= 0) o->t[i].mat = is[o->t[i].mat];
        free(is);
    }
    free(want);
    if (bad) { jobj_free(o); snprintf(err, errn, "It's too big: there's no memory for it."); return -1; }
    return 0;
}

void jobj_free(JObj *o)
{
    free(o->v); free(o->vt); free(o->vn); free(o->t); free(o->l); free(o->lv); free(o->m); free(o->o);
    memset(o, 0, sizeof *o);
}
