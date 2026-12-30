/* m26: the stage viewer: see stage3d.h */
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NK_INCLUDE_FIXED_TYPES
#define NK_INCLUDE_STANDARD_IO
#define NK_INCLUDE_STANDARD_VARARGS
#define NK_INCLUDE_DEFAULT_ALLOCATOR
#define NK_INCLUDE_VERTEX_BUFFER_OUTPUT
#define NK_INCLUDE_FONT_BAKING
#define NK_INCLUDE_DEFAULT_FONT
#include "nuklear.h"

#include "stage3d.h"
#include "jsbuild.h"
#include "jpaths.h"
#include "jgraf.h"
#include "jgplace.h"
#include "jgmarks.h"
#include "jcans.h"
#include "jsouls.h"
#include "jspawns.h"
#include "jthings.h"
#include "jzones.h"
#include "jexits.h"
#include "jnewmis.h"
#include "jshape.h"
#include "jway.h"
#include "util.h"

/* what is under a pixel: the layer in the top bits, the triangle below */
enum { ID_NONE = 0, ID_STAGE = 1, ID_SEE = 2, ID_PROP = 3, ID_COLL = 4, ID_SHADOW = 5, ID_GRAF = 6 };
#define ID_KEEP 0xFFFFFFFFu                     /* m46: drawn, but under the mouse is still what it lies on */
#define ID_LIGHT 0xFFFFFFFEu                    /* m58: the same, and more seen through: areas are big, and many over one another */
#define ID_OF(l, i) ((uint32_t)(l) << 28 | ((uint32_t)(i) & 0x0FFFFFFFu))

typedef struct { int n; int w[14], h[14]; uint8_t *px[14]; } Mip;

typedef struct {
    float x[3], y[3], iz[3], u[3], v[3];   /* u, v already divided by z */
    float miny, maxy;
    const uint8_t *px;                     /* the texture's level, or NULL: plain colour */
    int tw, th;
    uint8_t r, g, b, mode;                 /* mode 0 opaque, 1 cut-out (alpha test), 2 laid over (half) */
    uint32_t id;
} STri;

#define SOUL_UP 12.0f                           /* m54: a soul's, as nearly all the game's */
#define CAN_UP 8.0f                             /* m51: a can's height over the ground: the game's most common */

static struct {
    JStage s;
    int open;
    Mip *mip;
    /* the camera */
    float pos[3], yaw, pitch, speed;
    int cam_set;
    /* the layers */
    int vis, see, prop, coll, rail, shadow, shadows, surf[JST_NSURF], scount[JST_NSURF];
    /* the picture */
    SDL_Texture *rt;
    int tw, th;                            /* the texture's size */
    int rw, rh;                            /* drawn this time (smaller while moving) */
    uint8_t *fb;
    float *zb;
    uint32_t *idb;
    int8_t *sb;                            /* m26e: the shadow volumes' count */
    int shadow_on_surf;                    /* this picture has shadows cast */
    int need, moving, still;
    float *vv, *cv;                        /* the vertices in the camera's space */
    STri *st;
    int nst, cst, nover;                   /* the laid-over ones come after nover */
    int nthreads;
    uint64_t last_t;
    uint32_t hover;
    float ms;                              /* the last picture's time */
    /* m28: the editor (stage editor, level 3: props) */
    char dir[2048];
    JSBin ed;                              /* the .bin as read, its placements kept */
    int ed_ok;
    int sel, grab, dirty, leave_ask;
    int split;                             /* m65: collision models were split for the pieces picked: they aren't as in the files */
    float grab_r[12], grab_dy;
    int press, pmoved;
    float px0, py0;
    uint8_t kprev[SDL_NUM_SCANCODES];
    struct Undo {
        int n; float (*r)[12]; uint8_t *rm; int np; float (*pc)[4]; uint8_t *prm;
        uint16_t *surf; int nsurf;             /* m38: by the triangles' own numbers */
        int nr; struct RailWas { int rs, rn; uint32_t flag; uint8_t state; } *rail;   /* m34 */
        JGWas *graf;                           /* m42: the graffiti as they were: a change to them alone (all else NULL) */
        void *cans;                            /* m51: the cans as they were: the same */
        void *souls;                           /* m54: the graffiti souls: the same */
        void *spots;                           /* m56: the spawns: the same */
        void *things;                          /* m57: the exits, areas, cars and crowd: the same */
        void *zones;                           /* m58: the exit names and cameras: the same */
        void *exits;                           /* m59: where the ways out lead: the same */
    } undo[64];
    int psel;                              /* m29: a piece picked (-1 none), the first of ... */
    int *pset, npset, cpset;               /* ... the pieces picked together */
    uint8_t *inset;                        /* a piece's picked or not */
    float grab_pos[3], grab_yaw;
    int *ctm;                              /* m29: a collision triangle's model */
    float (*cm0)[28];                      /* m29: the collision models' heads as read (rows, position, box) */
    int *tset0;                            /* their triangle sets as read */
    int *tset_own;                         /* m29d: a moved model's own copy of its triangles (-1) */
    int ncm0, nrail0, nmod0, nnew, lastdat;   /* m29g: counts as read; new models made; the .dat they go in */
    int srail0;                            /* m34: the viewer's rails as read (nrail0: the file's, which can have
                                            * more: a deleted rail stays in it, in no list) */
    int *newid;                            /* m29g: a stage model's copies' new model id (-1) */
    float (*chbase)[22];                   /* m29g: a copied collision model's head where it started */
    /* m29o: car routes and mission chains on this stage */
    int showcars, showmis, cars_done, mis_done, mis_sel, nmis;
    JPaths cars;                           /* the car routes lying on this stage's floor */
    JMission *msn;                         /* m29s: this stage's missions (by the stage number in their header) */
    int *misno;                            /* their numbers */
    JGraf graf;                            /* m42: their graffiti, read with them (jgraf.h) */
    int showgraf, gsel, gdirty;            /* shown, the one picked (-1), changed and not saved */
    int ggrab, gfrom;                      /* m46: the picked one follows the mouse (2 once put somewhere); the one it was */
    int gnew;                              /* m50: a new one: nowhere yet till ggrab is 2 */
    JGSpot gspot; float groll;             /* where it's put now, how far it was turned meanwhile */
    uint8_t *ghere;                        /* m43: what the mission shown does with each (JG_), 0 the ones not drawn */
    int gkept;                             /* m67: the picked one, shown though not in the mission (-1 none) */
    int gunused, nunused;                  /* m44: those it lists and never brings out: drawn too, how many */
    int mistab;                            /* opened from the Missions tab: changes are that mission's alone */
    int edit, *lit[2];                     /* m65: what's edited (ED_); what that made be shown, not shown before */
    struct MisFile { char file[24]; size_t size0, size; } *mfile;    /* m51: the missions' files, each with its size as read, and now */
    JCans cans;                            /* m51: their cans */
    JExits exits;                          /* m59: where their ways out lead */
    int back_no, back_at, back_n;          /* m62: a mission's ways back here, to that spawn: how many aren't (-1 not looked yet) */
    int spawns_no, spawns_n, spawns_at; char spawns_is[48];     /* a mission's spawns, how many; what one is */
    JZones zones;                          /* m58: their exit names and cameras */
    int zsel, zgrab, zend, zlevel;         /* the one picked (-1); it follows the mouse (2 once moved): its camera or its arrow's point (zend), not the box; it goes level */
    int zalone; float zup;                 /* a box moves without them; its height over the ground */
    JThings things;                        /* m57: their exits, fall-out areas, parked cars and crowd */
    int tsel, tpt, tgrab;                  /* the one picked (-1), a point of it (-1 all); it follows the mouse (2 once moved) */
    int tlevel; float tup;                 /* it goes level, there being no ground under it; its height over the ground */
    JSpots spots;                          /* m56: their spawns, and where falling out puts you back */
    int qhover, qhend;                     /* m64: the spawn under the mouse (-1), and which end */
    int qsel, qend, qgrab;                 /* the one picked (-1), its place or where it skates to (1); it follows the mouse (2 once moved) */
    float qup;                             /* its height over the ground while it does */
    JSouls souls;                          /* m54: their graffiti souls */
    int ucam;                              /* m55: what follows the mouse is where its camera stops */
    int usel, ugrab;                       /* the soul picked (-1); it follows the mouse (2 once moved) */
    JSl ufrom; float uup;                  /* as it was when that began, and its height over the ground */
    int csel, cgrab;                       /* the can picked (-1); it follows the mouse (2 once moved) */
    int cnew;                              /* cans being added, of a type (-1 none) ... */
    float cghost[3]; int cok;              /* ... where the next goes; there's a place under the mouse */
    float cfrom, cup;                      /* m52: over the ground: the one being moved, those being added */
    int showmarks, showped, showwarp, showexit, showpick, showsoul, showparked, showname, showcam;
    char sname[16];                        /* the stage's name (Stg11) */
    int help;                              /* m29t: the shortcuts window open */
    int *fgcell, *fgtri, fgw, fgh;         /* the floor's triangles by 64-unit squares, for the test */
    float fgx0, fgz0;
    uint32_t drawflag;                     /* m29k: the next drawn rail's flags */
    int rsel, rpt;                         /* m34: the rail picked and its point (-1 none) */
    int rdrag;                             /* its point dragged: 1 pressed, 2 moving */
    int hrail;                             /* the rail under the mouse (-1) */
    int surfsaved;                         /* m38: the files have surfaces painted here */
    int shape;                             /* m60: the collision's shape changed (brush is on too) */
    uint8_t *spick; int nspick, slike;     /* its faces picked; the model of the last (-1) */
    float shit[3], snrm[3];                /* where that was clicked, and the way it faces */
    int scor, sgrab; float sfrom[3], sto[3];       /* a corner of theirs picked, where it is and where it goes; it follows the mouse */
    int sbox, bgrab, sseen, sin; JSBox sbx;        /* the box, following the mouse; what's seen goes with it; what's cut is like inside */
    int brush, btype, bhow;                /* m38: surfaces painted: on, the type (jst_surf's), what a click takes (BR_) */
    int *cadj;                             /* a collision triangle's neighbour across each edge (3 each, -1 none) */
    uint8_t *cmark; int nmark, bat;        /* what a click would take, for the triangle bat (-1 none) */
    uint16_t *rb;                          /* the rail seen at each pixel, +1 */
    int rbytype;                          /* m32: rails drawn by what they are */
    int draw, dn, dok, dsnap;              /* m29j: the grind tool: on, its points, a point under the mouse, snapped (1 corner, 2 edge) */
    float dpts[512][3], dhit[3];
    int *vset0; uint8_t (*tail0)[8];       /* m29g: the collision models' other parts as read */
    int *cafirst0, *cacount0;
    uint8_t (*cabox0)[24];                 /* the collision areas' boxes as read */
    float *pyaw_saved;                     /* a piece's turn as last saved (normals in the .dat) */
    int *rmap;                             /* m29: a rail's number in G.ed (-1) */
    int **list0, *nlist0;                  /* G.ed's rail lists as read */
    int slot0[1024], nlists0;              /* G.ed's slots as read */
    int nundo;
} G;

static void ed_box(int k, float lo[3], float hi[3]);
static void surf_count(void)                    /* how many triangles of each surface */
{
    int k;
    memset(G.scount, 0, sizeof G.scount);
    for (k = 0; k < G.s.nct; k++) G.scount[jst_surf_index(G.s.csurf[k])]++;
}
/* m65: what a click picks and the panel has the options of. From ED_GRAF on they're the missions' */
enum { ED_MAP, ED_RAILS, ED_COLL, ED_GRAF, ED_CANS, ED_SOULS, ED_SPAWNS, ED_WAYS, ED_CAMS, ED_TRAFFIC, ED_KINDS };
enum { BR_TRI, BR_SURFACE, BR_PART };              /* m38: a click paints a triangle; the surface round it, up to a sharp edge or another type; every one joined to it */
static void brush_reset(void)                   /* the triangles or their types changed */
{
    free(G.cadj); G.cadj = NULL;
    free(G.cmark); G.cmark = NULL;
    G.nmark = 0; G.bat = -1;
}
static void pset_clear(void);
static void rail_pick(int r);
static void undo_free(struct Undo *u) { free(u->r); free(u->rm); free(u->pc); free(u->prm); free(u->rail); free(u->surf); free(u->graf); free(u->cans); free(u->souls); free(u->spots); jthing_state_free(u->things); free(u->zones); free(u->exits); }
static int obj_ok(void);
static void pset_clean(void);
static void obj_box(float lo[3], float hi[3]);
static int (*s_saver)(const char *file, const uint8_t *data, size_t n, void *u);
static void *s_saver_u;
void s3d_set_saver(int (*save)(const char *file, const uint8_t *data, size_t n, void *u), void *u)
{
    s_saver = save;
    s_saver_u = u;
}

/* ---- textures: smaller levels, so far surfaces don't shimmer ---- */

static void make_mips(void)
{
    int k, l;
    G.mip = (Mip *)calloc((size_t)(G.s.ntex ? G.s.ntex : 1), sizeof(Mip));
    for (k = 0; k < G.s.ntex; k++) {
        Mip *m = &G.mip[k];
        m->n = 1;
        m->w[0] = G.s.tex[k].w; m->h[0] = G.s.tex[k].h; m->px[0] = G.s.tex[k].rgba;
        for (l = 1; l < 14 && (m->w[l - 1] > 1 || m->h[l - 1] > 1); l++) {
            int w = m->w[l - 1] > 1 ? m->w[l - 1] / 2 : 1, h = m->h[l - 1] > 1 ? m->h[l - 1] / 2 : 1, x, y, c;
            const uint8_t *s = m->px[l - 1];
            int sw = m->w[l - 1], sh = m->h[l - 1];
            uint8_t *d = (uint8_t *)malloc((size_t)w * h * 4);
            if (!d) break;
            for (y = 0; y < h; y++)
                for (x = 0; x < w; x++)
                    for (c = 0; c < 4; c++) {
                        int x0 = x * 2 < sw ? x * 2 : sw - 1, x1 = x * 2 + 1 < sw ? x * 2 + 1 : sw - 1;
                        int y0 = y * 2 < sh ? y * 2 : sh - 1, y1 = y * 2 + 1 < sh ? y * 2 + 1 : sh - 1;
                        d[((size_t)y * w + x) * 4 + c] = (uint8_t)((s[((size_t)y0 * sw + x0) * 4 + c] + s[((size_t)y0 * sw + x1) * 4 + c]
                                                                   + s[((size_t)y1 * sw + x0) * 4 + c] + s[((size_t)y1 * sw + x1) * 4 + c] + 2) / 4);
                    }
            m->w[l] = w; m->h[l] = h; m->px[l] = d;
            m->n = l + 1;
        }
    }
}

static void free_mips(void)
{
    int k, l;
    if (!G.mip) return;
    for (k = 0; k < G.s.ntex; k++)
        for (l = 1; l < G.mip[k].n; l++) free(G.mip[k].px[l]);
    free(G.mip);
    G.mip = NULL;
}

/* ---- opening ---- */

static void overview(void)
{
    const float *lo = G.s.lo, *hi = G.s.hi;
    float c[3] = { (lo[0] + hi[0]) * 0.5f, (lo[1] + hi[1]) * 0.5f, (lo[2] + hi[2]) * 0.5f };
    float size = fmaxf(hi[0] - lo[0], hi[2] - lo[2]);
    G.pos[0] = c[0];
    G.pos[1] = hi[1] + size * 0.45f;
    G.pos[2] = lo[2] - size * 0.35f;
    G.yaw = 0;                                  /* towards +z */
    G.pitch = -atan2f(G.pos[1] - c[1], c[2] - G.pos[2]);
    G.speed = size * 0.25f;                     /* a quarter of the stage a second */
    G.cam_set = 1;
    G.need = 1;
}

static void mis_drop(void);
static void shape_forget(void);
int s3d_open(const char *dir, const char *name, char *err, size_t errn)
{
    int k;
    s3d_close();
    shape_forget();                             /* m60 */
    if (jst_load(dir, name, &G.s, err, errn)) return -1;
    G.open = 1;
    snprintf(G.dir, sizeof G.dir, "%s", dir);
    snprintf(G.sname, sizeof G.sname, "%s", name);   /* m29s */
    G.sel = -1; G.grab = 0; G.dirty = 0; G.leave_ask = 0; G.nundo = 0; G.split = 0;
    G.ed_ok = 0;
    if (G.s.binfile[0]) {                       /* m28: the .bin in its parts, for saving edits */
        char p[2048], e2[300];
        size_t n = 0;
        uint8_t *b;
        pjoin(p, dir, G.s.binfile);
        b = (uint8_t *)read_file(p, &n);
        if (b && !jsb_parse(b, n, &G.ed, e2, sizeof e2)) G.ed_ok = 1;
        free(b);
    }
    G.psel = -1;                                /* m29 */
    G.npset = 0;
    free(G.inset);
    G.inset = (uint8_t *)calloc((size_t)G.s.npiece + 1, 1);
    G.ctm = (int *)malloc(sizeof(int) * (size_t)(G.s.nct + 1));
    if (G.ctm) {
        int i, j;
        for (i = 0; i < G.s.nct; i++) G.ctm[i] = -1;
        for (i = 0; i < G.s.ncmodel; i++)
            for (j = 0; j < G.s.cmodels[i].nt; j++) G.ctm[G.s.cmodels[i].t0 + j] = i;
    }
    G.pyaw_saved = (float *)calloc((size_t)G.s.npiece + 1, sizeof(float));
    G.nnew = 0; G.lastdat = -1;                 /* m29g */
    G.draw = G.dn = G.dok = 0;       /* m29j */
    G.drawflag = 0;                             /* m29k */
    G.rsel = G.rpt = G.hrail = -1; G.rdrag = 0;   /* m34 */
    G.srail0 = G.s.nrail;
    {                                           /* m29o */
        jp_free(&G.cars);
        mis_drop();
        G.cars_done = 0;
        G.cup = CAN_UP;
        jg_free(&G.graf); free(G.ghere); G.ghere = NULL; G.gsel = -1; G.ggrab = G.gnew = G.gdirty = G.mistab = G.showmis = 0;   /* m42 */
        G.edit = ED_MAP; G.lit[0] = G.lit[1] = NULL;
    }
    G.newid = (int *)malloc(sizeof(int) * (size_t)(G.s.nmodel + 1));
    if (G.newid) { int i; for (i = 0; i < G.s.nmodel; i++) G.newid[i] = -1; }
    {
        int i, best = -1;
        for (i = 0; i < G.s.nmodel; i++) if (G.s.models[i].id > best) { best = G.s.models[i].id; G.lastdat = G.s.models[i].dat; }
    }
    G.nmod0 = G.ed_ok ? (int)(G.ed.head[24] | G.ed.head[25] << 8 | G.ed.head[26] << 16 | G.ed.head[27] << 24) : 0;
    G.nrail0 = G.ed_ok ? G.ed.nrail : 0;
    if (G.ed_ok) {                              /* the viewer's rails to the file's (by their points), and the lists as read */
        int i, j;
        G.rmap = (int *)malloc(sizeof(int) * (size_t)(G.s.nrail + 1));
        for (i = 0; G.rmap && i < G.s.nrail; i++) {
            G.rmap[i] = -1;
            for (j = 0; j < G.ed.nrail; j++) {   /* m29e: every point the same, and each file rail once (stages have rails twice over) */
                int q2, same = (int)(G.ed.rail[j].pts.n / 24) == G.s.rn[i] && G.s.rn[i] > 0, k2;
                for (q2 = 0; same && q2 < G.s.rn[i]; q2++)
                    same = !memcmp(G.ed.rail[j].pts.p + (size_t)q2 * 24, G.s.rp0 + (size_t)(G.s.rs[i] + q2) * 3, 12);
                for (k2 = 0; same && k2 < i; k2++) if (G.rmap[k2] == j) same = 0;
                if (same) { G.rmap[i] = j; break; }
            }
        }
        memcpy(G.slot0, G.ed.slot, sizeof G.slot0);
        G.nlists0 = G.ed.nlists;
        G.list0 = (int **)calloc((size_t)G.ed.nlists + 1, sizeof(int *));
        G.nlist0 = (int *)calloc((size_t)G.ed.nlists + 1, sizeof(int));
        for (i = 0; G.list0 && G.nlist0 && i < G.ed.nlists; i++) {
            G.list0[i] = (int *)malloc(sizeof(int) * (size_t)(G.ed.nlist[i] + 1));
            if (G.list0[i]) memcpy(G.list0[i], G.ed.list[i], sizeof(int) * (size_t)G.ed.nlist[i]);
            G.nlist0[i] = G.ed.nlist[i];
        }
    }
    if (G.ed_ok && G.ed.ncm == G.s.ncmodel) {   /* the collision as read, to move it with the pieces */
        int i;
        G.cm0 = (float (*)[28])calloc((size_t)G.ed.ncm + 1, sizeof *G.cm0);
        G.tset0 = (int *)calloc((size_t)G.ed.ncm + 1, sizeof(int));
        G.cabox0 = (uint8_t (*)[24])calloc((size_t)G.ed.nca + 1, 24);
        if (G.cm0 && G.tset0 && G.cabox0) {
            for (i = 0; i < G.ed.ncm; i++) { memcpy(G.cm0[i], G.ed.cm[i].head, 88); G.tset0[i] = G.ed.cm[i].tset; }
            G.tset_own = (int *)malloc(sizeof(int) * (size_t)(G.ed.ncm + 1));
            if (G.tset_own) for (i = 0; i < G.ed.ncm; i++) G.tset_own[i] = -1;
            G.ncm0 = G.ed.ncm;
            G.vset0 = (int *)malloc(sizeof(int) * (size_t)(G.ed.ncm + 1));
            G.tail0 = (uint8_t (*)[8])malloc(8 * (size_t)(G.ed.ncm + 1));
            G.cafirst0 = (int *)malloc(sizeof(int) * (size_t)(G.ed.nca + 1));
            G.cacount0 = (int *)malloc(sizeof(int) * (size_t)(G.ed.nca + 1));
            if (G.vset0 && G.tail0 && G.cafirst0 && G.cacount0) {
                for (i = 0; i < G.ed.ncm; i++) { G.vset0[i] = G.ed.cm[i].vset; memcpy(G.tail0[i], G.ed.cm[i].tail, 8); }
                for (i = 0; i < G.ed.nca; i++) { G.cafirst0[i] = G.ed.ca[i].first; G.cacount0[i] = G.ed.ca[i].count; }
            }
            for (i = 0; i < G.ed.nca; i++) memcpy(G.cabox0[i], G.ed.ca[i].box, 24);
        } else { free(G.cm0); free(G.tset0); free(G.cabox0); G.cm0 = NULL; G.tset0 = NULL; G.cabox0 = NULL; }
    }
    make_mips();
    G.vis = G.see = G.prop = 1;
    G.shadow = 0;
    G.shadows = 1;                              /* m26e: cast on the surfaces, as in the game */
    G.coll = 0;
    G.rail = 1;
    G.rbytype = 1;                              /* m32 */
    surf_count();
    G.surfsaved = 0;
    G.shape = 0; free(G.spick); G.spick = NULL; G.nspick = G.scor = G.sgrab = G.sbox = G.bgrab = 0; G.slike = -1;  /* m60 */
    G.brush = 0; G.btype = jst_surf_index(32); G.bhow = BR_TRI; G.bat = -1;   /* m38 */
    for (k = 0; k < JST_NSURF; k++) G.surf[k] = 1;
    G.vv = (float *)malloc(sizeof(float) * 3 * (size_t)(G.s.nv + 1));
    G.cv = (float *)malloc(sizeof(float) * 3 * (size_t)(G.s.ncv + 1));
    G.nthreads = cpu_count();
    if (G.nthreads < 1) G.nthreads = 1;
    if (G.nthreads > 16) G.nthreads = 16;
    overview();
    return 0;
}

void s3d_close(void)
{
    if (!G.open) return;
    free_mips();
    {
        int k;
        for (k = 0; k < G.nundo; k++) undo_free(&G.undo[k]);
        free(G.ctm); free(G.cm0); free(G.tset0); free(G.tset_own); free(G.cabox0); free(G.pyaw_saved); free(G.rmap);
        G.tset_own = NULL;
        free(G.newid); free(G.chbase); free(G.vset0); free(G.tail0); free(G.cafirst0); free(G.cacount0);
        G.newid = NULL; G.chbase = NULL; G.vset0 = NULL; G.tail0 = NULL; G.cafirst0 = NULL; G.cacount0 = NULL;
        if (G.list0) for (k = 0; k < G.nlists0; k++) free(G.list0[k]);
        free(G.list0); free(G.nlist0);
        G.rmap = NULL; G.list0 = NULL; G.nlist0 = NULL;
        brush_reset();
        free(G.pset); free(G.inset); G.pset = NULL; G.inset = NULL; G.npset = G.cpset = 0;
        G.ctm = NULL; G.cm0 = NULL; G.tset0 = NULL; G.cabox0 = NULL; G.pyaw_saved = NULL;
        G.nundo = 0;
    }
    if (G.ed_ok) jsb_free(&G.ed);
    G.ed_ok = 0;
    jst_free(&G.s);
    free(G.vv); free(G.cv); free(G.st);
    G.vv = G.cv = NULL; G.st = NULL; G.cst = G.nst = 0;
    G.open = 0;
}

int s3d_is_open(void) { return G.open; }
const JStage *s3d_stage(void) { return G.open ? &G.s : NULL; }

void s3d_set_camera(float x, float y, float z, float yaw_deg, float pitch_deg)
{
    G.pos[0] = x; G.pos[1] = y; G.pos[2] = z;
    G.yaw = yaw_deg * 3.14159265f / 180.0f;
    G.pitch = pitch_deg * 3.14159265f / 180.0f;
    G.cam_set = 1;
    G.need = 1;
}

void s3d_set_layers(const char *l)
{
    G.vis = G.see = !!strchr(l, 'v');
    G.prop = !!strchr(l, 'p');
    G.coll = !!strchr(l, 'c');
    G.rail = !!strchr(l, 'r');
    G.shadow = !!strchr(l, 's');
    G.shadows = !strchr(l, 'n');   /* n: no shadows cast */
    G.need = 1;
}

/* ---- drawing ---- */

typedef struct { float x, y, z, u, v; } CV;   /* a vertex in the camera's space */

static float s_focal, s_cx, s_cy;
#define NEAR_Z 2.0f

static STri *new_tri(void)
{
    if (G.nst == G.cst) {
        int nc = G.cst ? G.cst * 2 : 65536;
        STri *n = (STri *)realloc(G.st, sizeof(STri) * (size_t)nc);
        if (!n) return NULL;
        G.st = n;
        G.cst = nc;
    }
    return &G.st[G.nst++];
}

/* a triangle in the camera's space, cut at the near plane, onto the screen */
static void emit(const CV *in, const Mip *mip, uint8_t r, uint8_t g, uint8_t b, int mode, uint32_t id)
{
    /* m26f: cut at the near plane and at a band around the screen's edges
     * (four times its size). Before, only the near plane: a triangle close
     * by reached screen coordinates past 1e5 and was dropped whole, so
     * surfaces flickered out up close (and the ground showed the sky), and a
     * shadow volume's face dropped that way left its count off */
    CV poly[2][12];
    int n = 3, i, k, level = 0, pl, cur = 0;
    float gx = s_cx * 4.0f / s_focal, gy = s_cy * 4.0f / s_focal;
    for (i = 0; i < 3; i++) poly[0][i] = in[i];
    for (pl = 0; pl < 5 && n >= 3; pl++) {
        const CV *src = poly[cur];
        CV *dst = poly[cur ^ 1];
        int m = 0;
        for (i = 0; i < n; i++) {
            const CV *a = &src[i], *c = &src[(i + 1) % n];
            /* d >= 0: inside this plane */
            float da = pl == 0 ? a->z - NEAR_Z : pl == 1 ? gx * a->z - a->x : pl == 2 ? gx * a->z + a->x
                     : pl == 3 ? gy * a->z - a->y : gy * a->z + a->y;
            float dc = pl == 0 ? c->z - NEAR_Z : pl == 1 ? gx * c->z - c->x : pl == 2 ? gx * c->z + c->x
                     : pl == 3 ? gy * c->z - c->y : gy * c->z + c->y;
            if (da >= 0) dst[m++] = *a;
            if ((da >= 0) != (dc >= 0) && m < 12) {
                float t = da / (da - dc);
                CV q;
                q.x = a->x + (c->x - a->x) * t; q.y = a->y + (c->y - a->y) * t; q.z = a->z + (c->z - a->z) * t;
                q.u = a->u + (c->u - a->u) * t; q.v = a->v + (c->v - a->v) * t;
                if (pl == 0) q.z = NEAR_Z;
                dst[m++] = q;
            }
            if (m >= 11) break;
        }
        n = m;
        cur ^= 1;
    }
    if (n < 3) return;
    {
        float sx[12], sy[12], iz[12], minx = 1e30f, maxx = -1e30f, miny = 1e30f, maxy = -1e30f;
        for (i = 0; i < n; i++) {
            iz[i] = 1.0f / poly[cur][i].z;
            sx[i] = s_cx + poly[cur][i].x * s_focal * iz[i];
            sy[i] = s_cy - poly[cur][i].y * s_focal * iz[i];
            if (sx[i] < minx) minx = sx[i];
            if (sx[i] > maxx) maxx = sx[i];
            if (sy[i] < miny) miny = sy[i];
            if (sy[i] > maxy) maxy = sy[i];
        }
        if (maxx < 0 || minx >= (float)G.rw || maxy < 0 || miny >= (float)G.rh) return;
        if (mip && mip->n) {                    /* the level: texels per pixel */
            /* m26f: the whole cut polygon's areas (its first three corners can be a sliver) */
            float sa = 0, ta = 0;
            for (i = 0; i < n; i++) {
                int j = (i + 1) % n;
                sa += sx[i] * sy[j] - sx[j] * sy[i];
                ta += poly[cur][i].u * poly[cur][j].v - poly[cur][j].u * poly[cur][i].v;
            }
            sa = fabsf(sa);
            ta = fabsf(ta) * (float)mip->w[0] * (float)mip->h[0];
            if (sa > 1e-3f && ta > 0) {
                float r2 = ta / sa;
                level = r2 > 1 ? (int)floorf(0.5f * log2f(r2)) : 0;
                if (level >= mip->n) level = mip->n - 1;
                if (level < 0) level = 0;
            } else if (sa <= 1e-3f) level = mip->n - 1;
        }
        for (k = 1; k + 1 < n; k++) {
            STri *t = new_tri();
            int vi[3] = { 0, k, k + 1 };
            if (!t) return;
            for (i = 0; i < 3; i++) {
                t->x[i] = sx[vi[i]]; t->y[i] = sy[vi[i]]; t->iz[i] = iz[vi[i]];
                t->u[i] = poly[cur][vi[i]].u * iz[vi[i]]; t->v[i] = poly[cur][vi[i]].v * iz[vi[i]];
            }
            t->miny = fminf(t->y[0], fminf(t->y[1], t->y[2]));
            t->maxy = fmaxf(t->y[0], fmaxf(t->y[1], t->y[2]));
            t->px = mip && mip->n ? mip->px[level] : NULL;
            t->tw = mip && mip->n ? mip->w[level] : 0;
            t->th = mip && mip->n ? mip->h[level] : 0;
            t->r = r; t->g = g; t->b = b; t->mode = (uint8_t)mode;
            t->id = id;
        }
    }
}

/* the light: from above, a little from the side; both faces lit */
static float shade(const float *a, const float *b, const float *c, float lo, float hi)
{
    float e1[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, e2[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
    float n[3] = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0] };
    float l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]), d;
    if (l < 1e-12f) return hi;
    d = fabsf(n[0] * 0.35f + n[1] * 0.85f + n[2] * 0.40f) / (l * 1.0124f);
    return lo + (hi - lo) * d;
}

typedef struct { int y0, y1; } Band;

static int raster_band(void *u)
{
    const Band *bd = (const Band *)u;
    int i, pass;
    /* pass 0: the surfaces; 1: the shadow volumes, counted behind them
     * (m26f, z-fail: a pixel left counted is in the shadow, and is
     * darkened; counting in front went wrong with the camera inside a
     * volume, whose near faces are cut away); 2: what is laid over (the collision) */
    for (pass = 0; pass < 3; pass++) {
    if (pass == 2 && G.shadow_on_surf) {
        int x, y;
        for (y = bd->y0; y < bd->y1; y++)
            for (x = 0; x < G.rw; x++) {
                size_t pi = (size_t)y * G.rw + x;
                if (G.sb[pi]) {
                    uint8_t *o = G.fb + pi * 4;
                    o[0] = (uint8_t)(o[0] * 11 / 20); o[1] = (uint8_t)(o[1] * 11 / 20); o[2] = (uint8_t)(o[2] * 12 / 20);
                    G.sb[pi] = 0;
                }
            }
    }
    for (i = 0; i < G.nst; i++) {
        const STri *t = &G.st[i];
        float area, inv, minx, maxx;
        int x0, x1, y0, y1, x, y, sgn;
        if ((pass == 0) != (t->mode <= 1) || (pass == 1) != (t->mode == 3) || (pass == 2) != (t->mode == 2)) continue;
        if (t->maxy < (float)bd->y0 || t->miny >= (float)bd->y1) continue;
        area = (t->x[1] - t->x[0]) * (t->y[2] - t->y[0]) - (t->y[1] - t->y[0]) * (t->x[2] - t->x[0]);
        if (fabsf(area) < 1e-8f) continue;
        sgn = area > 0 ? 1 : -1;
        inv = 1.0f / area;
        minx = fminf(t->x[0], fminf(t->x[1], t->x[2]));
        maxx = fmaxf(t->x[0], fmaxf(t->x[1], t->x[2]));
        x0 = (int)floorf(minx); x1 = (int)ceilf(maxx);
        y0 = (int)floorf(t->miny); y1 = (int)ceilf(t->maxy);
        if (x0 < 0) x0 = 0;
        if (x1 > G.rw - 1) x1 = G.rw - 1;
        if (y0 < bd->y0) y0 = bd->y0;
        if (y1 > bd->y1 - 1) y1 = bd->y1 - 1;
        for (y = y0; y <= y1; y++) {
            float py = (float)y + 0.5f;
            for (x = x0; x <= x1; x++) {
                float px = (float)x + 0.5f;
                float w0 = ((t->x[1] - px) * (t->y[2] - py) - (t->y[1] - py) * (t->x[2] - px)) * inv;
                float w1 = ((t->x[2] - px) * (t->y[0] - py) - (t->y[2] - py) * (t->x[0] - px)) * inv;
                float w2 = 1.0f - w0 - w1, iz;
                size_t pi = (size_t)y * G.rw + x;
                uint8_t *o, cr, cg, cb;
                if (w0 < 0 || w1 < 0 || w2 < 0) continue;
                iz = w0 * t->iz[0] + w1 * t->iz[1] + w2 * t->iz[2];
                if (t->mode == 3) { if (iz < G.zb[pi]) G.sb[pi] = (int8_t)(G.sb[pi] + sgn); continue; }   /* m26f: faces behind the surface (z-fail): right with the camera inside a volume too */
                if (t->mode == 2) { if (iz * 1.004f < G.zb[pi]) continue; }
                else if (iz <= G.zb[pi]) continue;
                if (t->px) {
                    float uz = w0 * t->u[0] + w1 * t->u[1] + w2 * t->u[2];
                    float vz = w0 * t->v[0] + w1 * t->v[1] + w2 * t->v[2];
                    float uu = uz / iz, vv = vz / iz;
                    int tx, ty;
                    const uint8_t *s;
                    if (!(fabsf(uu) < 1e6f && fabsf(vv) < 1e6f)) uu = vv = 0;
                    tx = (int)floorf((uu - floorf(uu)) * (float)t->tw);
                    ty = (int)floorf((vv - floorf(vv)) * (float)t->th);
                    if (tx >= t->tw) tx = t->tw - 1;
                    if (ty >= t->th) ty = t->th - 1;
                    if (tx < 0) tx = 0;
                    if (ty < 0) ty = 0;
                    s = t->px + ((size_t)ty * t->tw + tx) * 4;
                    if (t->mode == 1 && s[3] < 100) continue;
                    cr = (uint8_t)((s[0] * t->r) >> 8); cg = (uint8_t)((s[1] * t->g) >> 8); cb = (uint8_t)((s[2] * t->b) >> 8);
                } else { cr = t->r; cg = t->g; cb = t->b; }
                o = G.fb + pi * 4;
                if (t->mode == 2 && t->id == ID_LIGHT) {
                    o[0] = (uint8_t)((o[0] * 5 + cr) / 6); o[1] = (uint8_t)((o[1] * 5 + cg) / 6); o[2] = (uint8_t)((o[2] * 5 + cb) / 6);
                } else if (t->mode == 2) {
                    o[0] = (uint8_t)((o[0] * 2 + cr * 3) / 5); o[1] = (uint8_t)((o[1] * 2 + cg * 3) / 5); o[2] = (uint8_t)((o[2] * 2 + cb * 3) / 5);
                } else {
                    o[0] = cr; o[1] = cg; o[2] = cb;
                    G.zb[pi] = iz;
                }
                o[3] = 255;
                if (t->id < ID_LIGHT) G.idb[pi] = t->id;
            }
        }
    }
    }
    return 0;
}

/* ---- m29o: car routes and mission chains (jpaths.c), kept when they lie on this stage ---- */

/* the floor's triangles (facing up) by 64-unit squares in x, z */
static void fg_build(void)
{
    float lo[2] = { 1e30f, 1e30f }, hi[2] = { -1e30f, -1e30f };
    int t, pass, *cnt;
    if (G.fgcell || G.s.nct <= 0) return;
    for (t = 0; t < G.s.ncv; t++) {
        float x = G.s.cp[(size_t)t * 3], z = G.s.cp[(size_t)t * 3 + 2];
        if (x < lo[0]) lo[0] = x;
        if (x > hi[0]) hi[0] = x;
        if (z < lo[1]) lo[1] = z;
        if (z > hi[1]) hi[1] = z;
    }
    G.fgx0 = lo[0]; G.fgz0 = lo[1];
    G.fgw = (int)((hi[0] - lo[0]) / 64) + 1; G.fgh = (int)((hi[1] - lo[1]) / 64) + 1;
    if (G.fgw < 1 || G.fgh < 1 || (long long)G.fgw * G.fgh > 4000000) return;
    G.fgcell = (int *)calloc((size_t)G.fgw * G.fgh + 1, sizeof(int));
    cnt = (int *)calloc((size_t)G.fgw * G.fgh + 1, sizeof(int));
    if (!G.fgcell || !cnt) { free(cnt); free(G.fgcell); G.fgcell = NULL; return; }
    for (pass = 0; pass < 2; pass++) {
        int total = 0, c;
        for (t = 0; t < G.s.nct; t++) {
            const float *a = G.s.cp + (size_t)G.s.cix[t * 3] * 3, *b = G.s.cp + (size_t)G.s.cix[t * 3 + 1] * 3, *c3 = G.s.cp + (size_t)G.s.cix[t * 3 + 2] * 3;
            float e1x = b[0] - a[0], e1z = b[2] - a[2], e2x = c3[0] - a[0], e2z = c3[2] - a[2];
            int x0, x1, z0, z1, gx, gz;
            if (fabsf(e1x * e2z - e1z * e2x) < 1e-6f) continue;   /* standing up: no floor */
            x0 = (int)((fminf(a[0], fminf(b[0], c3[0])) - G.fgx0) / 64); x1 = (int)((fmaxf(a[0], fmaxf(b[0], c3[0])) - G.fgx0) / 64);
            z0 = (int)((fminf(a[2], fminf(b[2], c3[2])) - G.fgz0) / 64); z1 = (int)((fmaxf(a[2], fmaxf(b[2], c3[2])) - G.fgz0) / 64);
            for (gz = z0; gz <= z1 && gz < G.fgh; gz++)
                for (gx = x0; gx <= x1 && gx < G.fgw; gx++) {
                    size_t ci = (size_t)gz * G.fgw + gx;
                    if (pass == 0) cnt[ci]++;
                    else G.fgtri[G.fgcell[ci] + cnt[ci]++] = t;
                }
        }
        if (pass == 0) {
            for (c = 0; c < G.fgw * G.fgh; c++) { G.fgcell[c] = total; total += cnt[c]; cnt[c] = 0; }
            G.fgcell[G.fgw * G.fgh] = total;
            G.fgtri = (int *)malloc(sizeof(int) * (size_t)(total + 1));
            if (!G.fgtri) { free(cnt); free(G.fgcell); G.fgcell = NULL; return; }
        }
    }
    free(cnt);
}

/* a point within 4 units of the floor under it */
static int fg_on(const float *p)
{
    int gx, gz, k;
    if (!G.fgcell) return 0;
    gx = (int)((p[0] - G.fgx0) / 64); gz = (int)((p[2] - G.fgz0) / 64);
    if (gx < 0 || gz < 0 || gx >= G.fgw || gz >= G.fgh) return 0;
    for (k = G.fgcell[(size_t)gz * G.fgw + gx]; k < G.fgcell[(size_t)gz * G.fgw + gx + 1]; k++) {
        int t = G.fgtri[k];
        const float *a = G.s.cp + (size_t)G.s.cix[t * 3] * 3, *b = G.s.cp + (size_t)G.s.cix[t * 3 + 1] * 3, *c = G.s.cp + (size_t)G.s.cix[t * 3 + 2] * 3;
        float d = (b[2] - c[2]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[2] - c[2]), l1, l2, l3, y;
        if (fabsf(d) < 1e-9f) continue;
        l1 = ((b[2] - c[2]) * (p[0] - c[0]) + (c[0] - b[0]) * (p[2] - c[2])) / d;
        l2 = ((c[2] - a[2]) * (p[0] - c[0]) + (a[0] - c[0]) * (p[2] - c[2])) / d;
        l3 = 1 - l1 - l2;
        if (l1 < -1e-4f || l2 < -1e-4f || l3 < -1e-4f) continue;
        y = l1 * a[1] + l2 * b[1] + l3 * c[1];
        if (fabsf(y - p[1]) < 4.0f) return 1;
    }
    return 0;
}

/* the share of a set's points on this stage's floor */
static float fg_share(const JPaths *ps, int from)
{
    int i, j, on = 0, all = 0;
    for (i = from; i < ps->npath; i++)
        for (j = 0; j < ps->path[i].n; j++) { all++; on += fg_on(ps->path[i].p + j * 3); }
    return all ? (float)on / (float)all : 0;
}

/* the game's Media folder: the stage's folder's parent (or its parent's, for Stage/Custom) */
static int media_dir(char *out)
{
    char d[LPATH], t[LPATH];
    int up;
    snprintf(d, sizeof d, "%s", G.dir);
    for (up = 0; up < 4; up++) {
        char *e = d + strlen(d);
        while (e > d && (e[-1] == '/' || e[-1] == '\\')) *--e = 0;
        while (e > d && e[-1] != '/' && e[-1] != '\\') e--;
        if (e == d) return -1;
        e[-1] = 0;
        pjoin(t, d, "StgObj");
        if (is_dir(t)) { snprintf(out, LPATH, "%s", d); return 0; }
    }
    return -1;
}

struct mis_scan { char dir[LPATH]; int nf; char (*names)[24]; };
static void mis_list_cb(const char *name, bool isdir, void *u)
{
    struct mis_scan *m = (struct mis_scan *)u;
    size_t L = strlen(name);
    char (*nn)[24];
    if (isdir || L < 5 || L > 20 || (strcmp(name + L - 4, ".bin") && strcmp(name + L - 4, ".BIN"))) return;
    nn = (char (*)[24])realloc(m->names, sizeof(*nn) * (size_t)(m->nf + 1));
    if (!nn) return;
    m->names = nn;
    snprintf(m->names[m->nf++], 24, "%s", name);
}
static int name_cmp(const void *a, const void *b) { return strcmp((const char *)a, (const char *)b); }

/* the car routes (every CarObj file) lying on this stage, the first time they're asked for */
static void cars_load(void)
{
    char md[LPATH], so[LPATH], fp[LPATH];
    struct mis_scan m;
    int i;
    if (G.cars_done) return;
    G.cars_done = 1;
    fg_build();
    if (media_dir(md)) return;
    pjoin(so, md, "StgObj");
    memset(&m, 0, sizeof m);
    list_dir(so, mis_list_cb, &m);
    for (i = 0; i < m.nf; i++) {
        JPaths one = { 0 };
        size_t n;
        char *b;
        int k;
        if (strncmp(m.names[i], "CarObj", 6) && strncmp(m.names[i], "carobj", 6)) continue;
        pjoin(fp, so, m.names[i]);
        b = read_file(fp, &n);
        if (!b) continue;
        jp_cars((const uint8_t *)b, n, i, &one);
        free(b);
        for (k = 0; k < one.npath; k++) {           /* each route: kept when it lies on this stage */
            JPaths t1 = { &one.path[k], 1 };
            if (fg_share(&t1, 0) >= 0.7f) {
                JPath *np = (JPath *)realloc(G.cars.path, sizeof(JPath) * (size_t)(G.cars.npath + 1));
                if (!np) break;
                G.cars.path = np;
                G.cars.path[G.cars.npath++] = one.path[k];
                one.path[k].p = NULL; one.path[k].key = NULL;
            }
        }
        jp_free(&one);
    }
    free(m.names);
}

/* m59: what's read of the missions forgotten */
static void mis_drop(void)
{
    int i;
    for (i = 0; i < G.nmis; i++) jp_mission_free(&G.msn[i]);
    free(G.msn); G.msn = NULL; free(G.misno); G.misno = NULL; free(G.mfile); G.mfile = NULL;
    G.nmis = G.mis_done = G.mis_sel = 0;
    jcan_free(&G.cans); jsoul_free(&G.souls); jspot_free(&G.spots); jthing_free(&G.things); jzone_free(&G.zones); jexit_free(&G.exits);
    G.cgrab = G.ugrab = G.qgrab = G.tgrab = G.zgrab = G.ggrab = G.gnew = 0;
    G.csel = G.cnew = G.usel = G.qsel = G.tsel = G.zsel = G.gsel = -1;
    G.spawns_no = G.spawns_at = -1;
    jg_free(&G.graf); free(G.ghere); G.ghere = NULL;
}

/* m29s: this stage's missions: those whose header names its stage number, the first time they're asked for */
static void mis_load(void)
{
    char md[LPATH], fp[LPATH];
    struct mis_scan m;
    int i, major = -1, minor = -1;
    if (G.mis_done) return;
    G.mis_done = 1;
    if (strlen(G.sname) >= 5 && (G.sname[0] == 'S' || G.sname[0] == 's') && isdigit((unsigned char)G.sname[3]) && isdigit((unsigned char)G.sname[4])) {
        major = G.sname[3] - '0'; minor = G.sname[4] - '0';
    }
    if (major < 0 || media_dir(md)) return;
    memset(&m, 0, sizeof m);
    pjoin(m.dir, md, "Mission");
    list_dir(m.dir, mis_list_cb, &m);
    if (m.nf > 1) qsort(m.names, (size_t)m.nf, sizeof *m.names, name_cmp);
    for (i = 0; i < m.nf; i++) {
        uint8_t hd[4];
        FILE *f;
        JMission one;
        size_t n;
        char *b;
        if (strncmp(m.names[i], "mssn", 4) && strncmp(m.names[i], "MSSN", 4)) continue;
        if (!strrchr(m.names[i], '.') || SDL_strcasecmp(strrchr(m.names[i], '.'), ".bin")) continue;
        pjoin(fp, m.dir, m.names[i]);
        jspot_exits(&G.spots, fp);               /* m56: from other stages too */
        f = fopen(fp, "rb");                     /* the stage number first: most missions are elsewhere */
        if (!f) continue;
        if (fread(hd, 1, 4, f) != 4) { fclose(f); continue; }
        fclose(f);
        jthing_stage(&G.things, atoi(m.names[i] + 4), (hd[2] | hd[3] << 8) * 10 + (hd[0] | hd[1] << 8));     /* m57: for where exits lead */
        if ((hd[0] | hd[1] << 8) != minor || (hd[2] | hd[3] << 8) != major) continue;
        b = read_file(fp, &n);
        if (!b) continue;
        if (jp_mission_read((const uint8_t *)b, n, &one) == 0) {
            JMission *nm = (JMission *)realloc(G.msn, sizeof(JMission) * (size_t)(G.nmis + 1));
            int *nn = (int *)realloc(G.misno, sizeof(int) * (size_t)(G.nmis + 1));
            if (nm) G.msn = nm;
            if (nn) G.misno = nn;
            if (!nm || !nn) { jp_mission_free(&one); free(b); break; }
            G.msn[G.nmis] = one;
            G.misno[G.nmis] = atoi(m.names[i] + 4);
            G.nmis++;
            {                                    /* m51: its cans, and its file's name and size, for writing it */
                struct MisFile *nf = (struct MisFile *)realloc(G.mfile, sizeof *nf * (size_t)G.nmis);
                const int gr = jp_mission_group(G.misno[G.nmis - 1]);
                if (nf) G.mfile = nf;
                if (!nf || jcan_mission_add(&G.cans, gr >= 1 && gr <= 9 ? 1 : gr, (const uint8_t *)b, n) || jsoul_mission_add(&G.souls, (const uint8_t *)b, n)
                    || jspot_mission_add(&G.spots, G.misno[G.nmis - 1], gr >= 1 && gr <= 9 ? 1 : gr, (const uint8_t *)b, n)
                    || jthing_mission_add(&G.things, G.misno[G.nmis - 1], gr >= 1 && gr <= 9 ? 1 : gr, (const uint8_t *)b, n)
                    || jzone_mission_add(&G.zones, (const uint8_t *)b, n) || jexit_mission_add(&G.exits, (const uint8_t *)b, n)) { G.nmis--; jp_mission_free(&one); free(b); break; }
                snprintf(nf[G.nmis - 1].file, sizeof nf->file, "%s", m.names[i]);
                nf[G.nmis - 1].size0 = nf[G.nmis - 1].size = n;
            }
            jg_mission_add(&G.graf, m.names[i], G.misno[G.nmis - 1], (const uint8_t *)b, n);   /* m42 */
        }
        free(b);
    }
    free(m.names);
    for (i = 0; i < G.graf.nmis; i++) {         /* m42: the graffiti's paint: m46: from the first mission that has each where it is */
        char df[24];
        size_t n;
        char *b;
        if (!jg_paint_wanted(&G.graf, i)) continue;
        pjoin(fp, m.dir, jg_paint_file(&G.graf, i, df, sizeof df));
        b = read_file(fp, &n);
        if (b) jg_paint_add(&G.graf, i, (const uint8_t *)b, n);
        free(b);
    }
}

static int rail_drawn(int r) { return r >= G.srail0 && G.s.rsrc && G.s.rsrc[r] < 0; }   /* m29j */
static uint32_t rail_flags(int r) { return r >= 0 && r < G.s.nrail && G.s.rflag ? G.s.rflag[r] : 0; }   /* m29m */
/* m32: a rail's flags, as the game's code reads them (Jet2's decompilation; heard and seen in the game):
 * not a list of types but parts that combine. The top 16 bits are its material, which only chooses
 * the grinding sound */
#define RAIL_500   1u                    /* a grind gives 500 points, not 10 */
#define RAIL_PIPE  2u                    /* a half-pipe's edge */
#define RAIL_SIDE  4u                    /* ...with the pipe on its other side */
static const struct { const char *name; uint8_t c[3]; } s_mat[3] = {     /* the colours JSRF Rewired's view has */
    { "Metal", { 255, 196, 30 } }, { "Concrete", { 80, 170, 255 } }, { "Cable", { 255, 140, 200 } }
};
static const uint8_t *rail_colour(uint32_t v)
{
    static const uint8_t other[3] = { 190, 190, 190 };
    return v >> 16 < 3 ? s_mat[v >> 16].c : other;
}
static const char *rail_text(uint32_t v, char *out, size_t n)
{
    char m[24];
    if (v >> 16 < 3) snprintf(m, sizeof m, "%s", s_mat[v >> 16].name);
    else snprintf(m, sizeof m, "Material %u", v >> 16);
    snprintf(out, n, "%s, %s points%s%s", m, v & RAIL_500 ? "500" : "10", v & RAIL_PIPE ? ", half-pipe edge" : "",
             v & RAIL_PIPE && v & RAIL_SIDE ? " (other side)" : "");
    if (v & 0xFFF8u) snprintf(out + strlen(out), n - strlen(out), " +%X", v & 0xFFF8u);
    return out;
}

static void basis(float f[3], float r[3], float u[3])
{
    float cp = cosf(G.pitch);
    f[0] = sinf(G.yaw) * cp; f[1] = sinf(G.pitch); f[2] = cosf(G.yaw) * cp;
    r[0] = cosf(G.yaw); r[1] = 0; r[2] = -sinf(G.yaw);          /* (0,1,0) x f: x to the right, as the game has it */
    u[0] = f[1] * r[2] - f[2] * r[1]; u[1] = f[2] * r[0] - f[0] * r[2]; u[2] = f[0] * r[1] - f[1] * r[0];
}

static void to_cam(const float *p, int n, float *out, const float f[3], const float r[3], const float u[3])
{
    int i;
    for (i = 0; i < n; i++) {
        float d0 = p[i * 3] - G.pos[0], d1 = p[i * 3 + 1] - G.pos[1], d2 = p[i * 3 + 2] - G.pos[2];
        out[i * 3] = d0 * r[0] + d1 * r[1] + d2 * r[2];
        out[i * 3 + 1] = d0 * u[0] + d1 * u[1] + d2 * u[2];
        out[i * 3 + 2] = d0 * f[0] + d1 * f[1] + d2 * f[2];
    }
}

static int s_line_rail;                         /* m34: the lines drawn now are this rail's (+1), 0 none */
static int s_line_over;                         /* m60: lines seen through what's in front */
static void line3(const float *a, const float *b, const float f[3], const float r[3], const float u[3], uint8_t cr, uint8_t cg, uint8_t cb, int thick)
{
    float pa[3], pb[3], ia, ib, ax, ay, bx, by, dx, dy, s0 = 0, s1 = 1;
    int n, k;
    to_cam(a, 1, pa, f, r, u);
    to_cam(b, 1, pb, f, r, u);
    if (pa[2] < NEAR_Z && pb[2] < NEAR_Z) return;
    if (pa[2] < NEAR_Z || pb[2] < NEAR_Z) {
        float t = (NEAR_Z - pa[2]) / (pb[2] - pa[2]), q[3];
        for (k = 0; k < 3; k++) q[k] = pa[k] + (pb[k] - pa[k]) * t;
        if (pa[2] < NEAR_Z) memcpy(pa, q, sizeof q); else memcpy(pb, q, sizeof q);
    }
    ia = 1.0f / pa[2]; ib = 1.0f / pb[2];
    ax = s_cx + pa[0] * s_focal * ia; ay = s_cy - pa[1] * s_focal * ia;
    bx = s_cx + pb[0] * s_focal * ib; by = s_cy - pb[1] * s_focal * ib;
    dx = bx - ax; dy = by - ay;
    /* m35: only the part on the screen (from s0 to s1 of it): near the camera a line gets very long
     * (one over 20000 pixels wasn't drawn: a rail vanished as the camera came near) */
    {
        const float at[2] = { ax, ay }, d[2] = { dx, dy }, end[2] = { (float)(G.rw + thick), (float)(G.rh + thick) };
        for (k = 0; k < 2; k++) {
            float e0 = (float)-thick - at[k], e1 = end[k] - at[k];
            if (fabsf(d[k]) < 1e-6f) { if (e0 > 0 || e1 < 0) return; continue; }
            e0 /= d[k]; e1 /= d[k];
            s0 = fmaxf(s0, fminf(e0, e1)); s1 = fminf(s1, fmaxf(e0, e1));
        }
        if (s0 > s1) return;
    }
    n = (int)ceilf(fmaxf(fabsf(dx), fabsf(dy)) * (s1 - s0));
    for (k = 0; k <= n; k++) {
        float s = n ? s0 + (s1 - s0) * (float)k / (float)n : s0, iz = ia + (ib - ia) * s;
        int x = (int)(ax + dx * s), y = (int)(ay + dy * s), ox, oy;
        for (oy = 0; oy < thick; oy++)
            for (ox = 0; ox < thick; ox++) {
                int xx = x + ox - thick / 2, yy = y + oy - thick / 2;
                size_t i;
                uint8_t *o;
                if (xx < 0 || yy < 0 || xx >= G.rw || yy >= G.rh) continue;
                i = (size_t)yy * G.rw + xx;
                if (!s_line_over && iz < G.zb[i] * 0.97f) continue;   /* hidden (a little slack: rails lie on their edges) */
                o = G.fb + i * 4;
                o[0] = cr; o[1] = cg; o[2] = cb;
                if (s_line_rail) G.rb[i] = (uint16_t)s_line_rail;
            }
    }
}

/* m32: a rail by what it is: its material's colour, wide with a white middle for 500 points, dashed for
 * a half-pipe's edge (as in JSRF Rewired's rails view) */
static void rail_lines(int k, const float f[3], const float r[3], const float u[3], int thick)
{
    const float dash = 6, gap = 4;
    const uint32_t v = rail_flags(k);
    const uint8_t *c = rail_colour(v);
    float at = 0;                               /* how far along the dash or gap */
    int q, wide = v & RAIL_500 ? thick * 2 : rail_drawn(k) ? thick + 1 : thick;
    for (q = 0; q + 1 < G.s.rn[k]; q++) {
        const float *a = G.s.rp + (G.s.rs[k] + q) * 3, *b = a + 3;
        float d[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, L = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), s = 0;
        if (!(v & RAIL_PIPE) || L > 20000) {
            line3(a, b, f, r, u, c[0], c[1], c[2], wide);
            if (v & RAIL_500) line3(a, b, f, r, u, 255, 255, 255, thick > 2 ? 2 : 1);
            continue;
        }
        while (s < L) {
            int on = at < dash;
            float e = s + (on ? dash - at : dash + gap - at), p0[3], p1[3];
            int i;
            if (e > L) e = L;
            if (on) {
                for (i = 0; i < 3; i++) { p0[i] = a[i] + d[i] * s / L; p1[i] = a[i] + d[i] * e / L; }
                line3(p0, p1, f, r, u, c[0], c[1], c[2], wide);
                if (v & RAIL_500) line3(p0, p1, f, r, u, 255, 255, 255, thick > 2 ? 2 : 1);
            }
            at += e - s;
            if (at >= dash + gap - 1e-3f) at = 0;
            else if (on && at >= dash - 1e-3f) at = dash;
            if (e <= s) break;
            s = e;
        }
    }
}

/* m42: the graffiti's colours, by size, and whether they're drawn (not while painting surfaces or drawing rails: they'd be in the way) */
static const uint8_t graf_col[6][3] = { {255,240,130}, {255,200,40}, {255,135,30}, {255,70,70}, {225,70,220}, {80,205,255} };
static const uint8_t graf_grey[2][3] = { {105,95,125}, {185,185,190} };   /* m44: not used by the mission, only shown by it */
static const uint8_t s_white[3] = { 255, 255, 255 }, s_red[3] = { 255, 60, 50 }, s_yellow[3] = { 255, 225, 60 };
#define GRAF_LIES 0.95f                         /* m46: less of it painted than this: said */
#define GRAF_FEW 0.6f                           /* m47: than this: red while it's moved */
static int graf_nowhere(void) { return G.gnew && G.ggrab == 1; }     /* m50: the picked one is new, and not put anywhere yet */
static int graf_on(void) { return G.showmis && G.showgraf && G.ghere && !G.brush && !G.draw; }

static int can_height(const float p[3], float *h);
static void things_draw(const float f[3], const float r[3], const float u[3], int thick);
static void shape_draw(const float f[3], const float r[3], const float u[3], int thick);     /* m60 */
static const uint8_t thing_col[JT_KINDS][3] = { { 255, 200, 30 }, { 190, 90, 255 }, { 70, 170, 255 }, { 255, 110, 210 } };

/* m57: is thing k (of the mission's set) shown; the picked one */
static int thing_shown(int k)
{
    const JTSet *s;
    if (!G.showmis || G.brush || G.draw || G.mis_sel < 0 || G.mis_sel >= G.things.nmis) return 0;
    s = G.things.mis[G.mis_sel].now;
    if (k < 0 || k >= s->n) return 0;
    switch (s->t[k].kind) {
    case JT_EXIT: return G.showexit;
    case JT_FALL: return G.showwarp;
    case JT_CAR: return G.showparked;
    default: return G.showped;
    }
}
static int thing_mine(int k)                    /* m65: and one of the kinds edited */
{
    static const uint8_t of[JT_KINDS] = { ED_WAYS, ED_SPAWNS, ED_TRAFFIC, ED_TRAFFIC };
    return thing_shown(k) && of[G.things.mis[G.mis_sel].now->t[k].kind] == G.edit;
}
static JThing *thing_here(void) { return thing_shown(G.tsel) ? &G.things.mis[G.mis_sel].now->t[G.tsel] : NULL; }

static void zones_draw(const float f[3], const float r[3], const float u[3], int thick);
static const uint8_t zone_col[JZ_KINDS][3] = { { 90, 230, 110 }, { 150, 170, 190 } };       /* the game's own, in its view of them */

/* m58: is box k (of the mission's) shown; the picked one */
static int zone_shown(int k)
{
    const JZMis *m;
    if (!G.showmis || G.brush || G.draw || G.mis_sel < 0 || G.mis_sel >= G.zones.nmis) return 0;
    m = &G.zones.mis[G.mis_sel];
    return k >= 0 && k < m->n && m->z[k].used && (m->z[k].kind == JZ_NAME ? G.showname : G.showcam);
}
static int zone_mine(int k) { return zone_shown(k) && (G.zones.mis[G.mis_sel].z[k].kind == JZ_NAME ? ED_WAYS : ED_CAMS) == G.edit; }     /* m65 */
static JZone *zone_here(void) { return zone_shown(G.zsel) ? &G.zones.mis[G.mis_sel].z[G.zsel] : NULL; }

/* m56: is spawn k (in the mission's list) shown; the picked one */
static int spot_shown(int k)
{
    const JSpotMis *m;
    if (!G.showmis || G.brush || G.draw || G.mis_sel < 0 || G.mis_sel >= G.spots.nmis) return 0;
    m = &G.spots.mis[G.mis_sel];
    return k >= 0 && k < m->n && (m->s[k].kind == SP_FALL ? G.showwarp : G.showmarks);
}
static JSpot *spot_here(void) { return spot_shown(G.qsel) ? &G.spots.mis[G.mis_sel].s[G.qsel] : NULL; }
static int souls_on(void) { return G.showmis && G.showsoul && !G.brush && !G.draw && G.mis_sel >= 0 && G.mis_sel < G.souls.nmis; }    /* m54 */
static int cans_on(void) { return G.showmis && G.showpick && !G.brush && !G.draw && G.mis_sel >= 0 && G.mis_sel < G.cans.nmis; }     /* m51 */

static void diamond(const float p[3], float size, const float f[3], const float r[3], const float u[3], const uint8_t c[3])
{
    static const float dm[6][3] = { {1,0,0}, {0,0,1}, {-1,0,0}, {0,0,-1}, {0,1.4f,0}, {0,-1.4f,0} };
    float v[6][3];
    int k, q;
    for (k = 0; k < 6; k++) for (q = 0; q < 3; q++) v[k][q] = p[q] + dm[k][q] * size;
    for (k = 0; k < 4; k++) {
        line3(v[k], v[(k + 1) & 3], f, r, u, c[0], c[1], c[2], 2);
        line3(v[k], v[4], f, r, u, c[0], c[1], c[2], 2);
        line3(v[k], v[5], f, r, u, c[0], c[1], c[2], 2);
    }
}

/* a box, its corners by which side of each of its three ways they're on (bits) */
static void box3(float c[8][3], const float f[3], const float r[3], const float u[3], uint8_t cr, uint8_t cg, uint8_t cb)
{
    static const int e[12][2] = { {0,1},{1,3},{3,2},{2,0},{4,5},{5,7},{7,6},{6,4},{0,4},{1,5},{2,6},{3,7} };
    int q;
    for (q = 0; q < 12; q++) line3(c[e[q][0]], c[e[q][1]], f, r, u, cr, cg, cb, G.rw >= 900 ? 2 : 1);
}

static void render(void)
{
    float f[3], r[3], u[3];
    int i, y;
    uint64_t t0 = SDL_GetPerformanceCounter();
    basis(f, r, u);
    s_focal = (float)G.rh * 0.5f / tanf(0.6f);  /* about 69 degrees high */
    s_cx = (float)G.rw * 0.5f;
    s_cy = (float)G.rh * 0.5f;
    for (y = 0; y < G.rh; y++) {                /* the sky */
        float k = (float)y / (float)(G.rh ? G.rh : 1);
        uint8_t cr = (uint8_t)(70 + 60 * k), cg = (uint8_t)(110 + 60 * k), cb = (uint8_t)(170 + 50 * k);
        uint8_t *o = G.fb + (size_t)y * G.rw * 4;
        for (i = 0; i < G.rw; i++, o += 4) { o[0] = cr; o[1] = cg; o[2] = cb; o[3] = 255; }
    }
    memset(G.zb, 0, sizeof(float) * (size_t)G.rw * G.rh);
    memset(G.idb, 0, sizeof(uint32_t) * (size_t)G.rw * G.rh);
    memset(G.rb, 0, sizeof(uint16_t) * (size_t)G.rw * G.rh);
    G.nst = 0;
    to_cam(G.s.p, G.s.nv, G.vv, f, r, u);
    to_cam(G.s.cp, G.s.ncv, G.cv, f, r, u);
    {
        int over = G.coll && (G.vis || G.see || G.prop);
        /* the models and props */
        for (i = 0; i < G.s.nt; i++) {
            int kind = G.s.tkind[i], k, hl = 0;
            CV c[3];
            const uint32_t *ix = G.s.ix + i * 3;
            const Mip *m;
            uint32_t col = 0;
            float l;
            int cr = 0, cg = 0, cb = 0;
            if (kind == JST_T_GONE) continue;          /* m28: deleted in the editor */
            {                                           /* m29: a removed piece's; the picked one stands out */
                int pk = G.s.tpiece ? G.s.tpiece[i] : -1;
                if (pk >= 0 && G.s.pieces[pk].removed) continue;
                hl = pk >= 0 && G.inset && G.inset[pk];
            }
            if ((kind == JST_T_STAGE && !G.vis) || (kind == JST_T_SEE && !G.see) || (kind == JST_T_PROP && !G.prop)
                || (kind == JST_T_SHADOW && !G.shadow && !G.shadows)) continue;
            for (k = 0; k < 3; k++) {
                const float *p = G.vv + ix[k] * 3;
                c[k].x = p[0]; c[k].y = p[1]; c[k].z = p[2];
                c[k].u = G.s.uv[ix[k] * 2]; c[k].v = G.s.uv[ix[k] * 2 + 1];
                col = G.s.col[ix[k]];
                cr += (int)(col & 255); cg += (int)(col >> 8 & 255); cb += (int)(col >> 16 & 255);
            }
            if (c[0].z < NEAR_Z && c[1].z < NEAR_Z && c[2].z < NEAR_Z) continue;
            m = G.s.ttex[i] >= 0 ? &G.mip[G.s.ttex[i]] : NULL;
            l = shade(G.s.p + ix[0] * 3, G.s.p + ix[1] * 3, G.s.p + ix[2] * 3, 0.78f, 1.0f);
            if (m) {
                int rr = (int)(cr / 3 * l), gg = (int)(cg / 3 * l), bb = (int)(cb / 3 * l);
                if (hl || (G.sel >= 0 && i >= G.s.props[G.sel].t0 && i < G.s.props[G.sel].t0 + G.s.props[G.sel].nt)) {
                    rr = rr / 2 + 150; gg = gg / 2 + 110; bb = bb / 3 + 20;   /* m28: the picked prop, orange */
                }
                emit(c, m, (uint8_t)(rr > 255 ? 255 : rr), (uint8_t)(gg > 255 ? 255 : gg), (uint8_t)(bb > 255 ? 255 : bb),
                     kind == JST_T_STAGE && !G.s.tex[G.s.ttex[i]].holes ? 0 : 1, ID_OF(kind == JST_T_STAGE ? ID_STAGE : kind == JST_T_SEE ? ID_SEE : ID_PROP, i));
            } else if (kind == JST_T_SHADOW) {      /* m26e: cast on the surfaces; and/or the volumes laid over, dark */
                if (G.shadows) emit(c, NULL, 0, 0, 0, 3, 0);
                if (G.shadow) emit(c, NULL, hl ? 230 : 20, hl ? 150 : 20, hl ? 50 : 30, 2, ID_OF(ID_SHADOW, i));
            }
            else if (hl)
                emit(c, NULL, (uint8_t)(230 * l), (uint8_t)(160 * l), (uint8_t)(60 * l), 0,
                     ID_OF(kind == JST_T_STAGE ? ID_STAGE : kind == JST_T_SEE ? ID_SEE : ID_PROP, i));
            else
                emit(c, NULL, (uint8_t)(150 * l), (uint8_t)(150 * l), (uint8_t)(155 * l), 0,
                     ID_OF(kind == JST_T_STAGE ? ID_STAGE : kind == JST_T_SEE ? ID_SEE : ID_PROP, i));
        }
        G.nover = G.nst;
        /* the collision, by surface: laid over the models, or on its own */
        if (G.coll)
            for (i = 0; i < G.s.nct; i++) {
                int s = jst_surf_index(G.s.csurf[i]), k;
                CV c[3];
                const uint32_t *ix = G.s.cix + i * 3;
                float l;
                if (!G.surf[s]) continue;
                {                                       /* m29: a removed piece's collision is gone */
                    int cmi = G.ctm ? G.ctm[i] : -1, pk = cmi >= 0 && G.s.cpiece ? G.s.cpiece[cmi] : -1;
                    if (pk >= 0 && G.s.pieces[pk].removed) continue;
                    if (pk >= 0 && G.inset && G.inset[pk]) {
                        for (k = 0; k < 3; k++) { const float *p = G.cv + ix[k] * 3; c[k].x = p[0]; c[k].y = p[1]; c[k].z = p[2]; c[k].u = c[k].v = 0; }
                        if (!(c[0].z < NEAR_Z && c[1].z < NEAR_Z && c[2].z < NEAR_Z))
                            emit(c, NULL, 255, 140, 40, over ? 2 : 0, ID_OF(ID_COLL, i));
                        continue;
                    }
                }
                for (k = 0; k < 3; k++) {
                    const float *p = G.cv + ix[k] * 3;
                    c[k].x = p[0]; c[k].y = p[1]; c[k].z = p[2]; c[k].u = c[k].v = 0;
                }
                if (c[0].z < NEAR_Z && c[1].z < NEAR_Z && c[2].z < NEAR_Z) continue;
                l = shade(G.s.cp + ix[0] * 3, G.s.cp + ix[1] * 3, G.s.cp + ix[2] * 3, 0.45f, 1.0f);
                if (G.shape && G.spick && G.spick[i]) { emit(c, NULL, 255, 140, 40, over ? 2 : 0, ID_OF(ID_COLL, i)); continue; }   /* m60: picked */
                if (G.brush && G.cmark && G.cmark[i] && (G.shape ? !G.sbox : G.s.csurf[i] != jst_surf[G.btype].flag)) {   /* m38: what a click would paint: white */
                    emit(c, NULL, 255, 255, 255, over ? 2 : 0, ID_OF(ID_COLL, i));
                    continue;
                }
                emit(c, NULL, (uint8_t)(jst_surf[s].r * l), (uint8_t)(jst_surf[s].g * l), (uint8_t)(jst_surf[s].b * l),
                     over ? 2 : 0, ID_OF(ID_COLL, i));
            }
        if (graf_on())                              /* m42: the graffiti's paint, by size; the picked one white */
            for (i = 0; i < G.graf.ntag; i++) {
                const JTag *t = &G.graf.tag[i];
                const uint8_t *cl = i == G.gsel ? G.ggrab && t->found < GRAF_FEW ? s_red : s_white : G.ghere[i] == JG_SPRAY ? graf_col[t->type] : graf_grey[G.ghere[i] == JG_LOCKED];
                int k, q;
                if (!G.ghere[i] || (i == G.gsel && graf_nowhere())) continue;
                for (k = 0; k < t->nv; k += 3) {
                    CV c[3];
                    float cp[9];
                    to_cam(t->paint + 3 * k, 3, cp, f, r, u);
                    for (q = 0; q < 3; q++) { c[q].x = cp[3 * q]; c[q].y = cp[3 * q + 1]; c[q].z = cp[3 * q + 2]; c[q].u = c[q].v = 0; }
                    if (c[0].z < NEAR_Z && c[1].z < NEAR_Z && c[2].z < NEAR_Z) continue;
                    emit(c, NULL, cl[0], cl[1], cl[2], 2, G.ggrab || G.edit != ED_GRAF ? ID_KEEP : ID_OF(ID_GRAF, i));
                }
            }
        for (i = 0; G.mis_sel >= 0 && G.mis_sel < G.things.nmis && i < G.things.mis[G.mis_sel].now->n; i++) {   /* m57: exits and fall-out areas, seen through */
            const JTSet *ts = G.things.mis[G.mis_sel].now;
            const uint8_t *cl = i == G.tsel ? s_white : thing_col[ts->t[i].kind];
            int k, q;
            if (ts->t[i].kind > JT_FALL || !thing_shown(i)) continue;
            for (k = 0; k < 2; k++) {
                const float *p = ts->p + 3 * (size_t)ts->t[i].at;
                CV c[3];
                float cp[9], v[9];
                memcpy(v, p, 12); memcpy(v + 3, p + 3 * (k + 1), 24);
                to_cam(v, 3, cp, f, r, u);
                for (q = 0; q < 3; q++) { c[q].x = cp[3 * q]; c[q].y = cp[3 * q + 1]; c[q].z = cp[3 * q + 2]; c[q].u = c[q].v = 0; }
                if (c[0].z < NEAR_Z && c[1].z < NEAR_Z && c[2].z < NEAR_Z) continue;
                emit(c, NULL, cl[0], cl[1], cl[2], 2, ts->t[i].kind == JT_EXIT ? ID_LIGHT : ID_KEEP);
            }
        }
        for (i = 0; G.mis_sel >= 0 && G.mis_sel < G.zones.nmis && i < G.zones.mis[G.mis_sel].n; i++) {  /* m58: exit names and cameras: the sides the view is in front of */
            const JZone *z = &G.zones.mis[G.mis_sel].z[i];
            const uint8_t *cl = i == G.zsel ? s_white : zone_col[z->kind];
            float v[8][3];
            int k, q;
            if (!zone_shown(i)) continue;
            jzone_corners(&z->b, v);
            for (k = 0; k < 12; k++) {
                const int way = k / 4, far = k / 2 % 2 ? 1 << way : 0, a = 1 << (way + 1) % 3, b3 = 1 << (way + 2) % 3;
                const float *n = z->b.n[far ? way + 3 : way], *at = v[far];
                CV c[3];
                float cp[9], w[9];
                if ((G.pos[0] - at[0]) * n[0] + (G.pos[1] - at[1]) * n[1] + (G.pos[2] - at[2]) * n[2] <= 0) continue;
                memcpy(w, at, 12); memcpy(w + 3, v[far | (k & 1 ? a | b3 : a)], 12); memcpy(w + 6, v[far | (k & 1 ? b3 : a | b3)], 12);
                to_cam(w, 3, cp, f, r, u);
                for (q = 0; q < 3; q++) { c[q].x = cp[3 * q]; c[q].y = cp[3 * q + 1]; c[q].z = cp[3 * q + 2]; c[q].u = c[q].v = 0; }
                if (c[0].z < NEAR_Z && c[1].z < NEAR_Z && c[2].z < NEAR_Z) continue;
                emit(c, NULL, cl[0], cl[1], cl[2], 2, ID_LIGHT);
            }
        }
    }
    G.shadow_on_surf = G.shadows && G.s.nshadow && G.sb;
    /* the triangles, a band of rows a thread (the laid-over ones last in each) */
    {
        SDL_Thread *th[16];
        Band bd[16];
        int n = G.nthreads, k;
        if (n > G.rh / 8) n = G.rh / 8 > 0 ? G.rh / 8 : 1;
        for (k = 0; k < n; k++) {
            bd[k].y0 = G.rh * k / n;
            bd[k].y1 = G.rh * (k + 1) / n;
            th[k] = k ? SDL_CreateThread(raster_band, "stage", &bd[k]) : NULL;
            if (k && !th[k]) raster_band(&bd[k]);
        }
        raster_band(&bd[0]);
        for (k = 1; k < n; k++) if (th[k]) SDL_WaitThread(th[k], NULL);
    }
    /* the rails, over it all where they're seen */
    if (G.rail) {
        int k, q, thick = G.rw >= 900 ? 3 : 2;
        for (k = 0; k < G.s.nrail; k++) {
            int with_picked = G.inset && G.s.rpiece && G.s.rpiece[k] >= 0 && G.inset[G.s.rpiece[k]];   /* m29e */
            if (jst_rail_gone(&G.s, k)) continue;
            s_line_rail = k + 1 < 65536 ? k + 1 : 0;
            if (k == G.rsel)                       /* m34: picked: a light line round it */
                for (q = 0; q + 1 < G.s.rn[k]; q++) line3(G.s.rp + (G.s.rs[k] + q) * 3, G.s.rp + (G.s.rs[k] + q + 1) * 3, f, r, u, 235, 255, 255, thick * 2 + 2);
            if (G.rbytype && !with_picked) { rail_lines(k, f, r, u, thick); continue; }   /* m32 */
            for (q = 0; q + 1 < G.s.rn[k]; q++) {
                const float *a = G.s.rp + (G.s.rs[k] + q) * 3;
                if (with_picked) line3(a, a + 3, f, r, u, 255, 110, 20, thick + 1);
                else if (rail_drawn(k)) line3(a, a + 3, f, r, u, 90, 255, 120, thick);   /* m29j: drawn here */
                else line3(a, a + 3, f, r, u, 255, 196, 30, thick);
            }
        }
        s_line_rail = 0;
    }
    {                                               /* m29o: car routes (blue) and mission chains (pink) */
        int k, q, thick = G.rw >= 900 ? 3 : 2;
        if (G.showcars)
            for (k = 0; k < G.cars.npath; k++) {
                const JPath *pp = &G.cars.path[k];
                for (q = 0; q < pp->n; q++) {
                    int q2 = q + 1 < pp->n ? q + 1 : 0;     /* a loop: the last back to the first */
                    if (q2 == 0 && !pp->loop) break;
                    line3(pp->p + q * 3, pp->p + q2 * 3, f, r, u, 70, 170, 255, thick);
                }
            }
    }
    if (G.shape) shape_draw(f, r, u, G.rw >= 900 ? 3 : 2);      /* m60 */
    if (G.showmis && G.msn && G.mis_sel >= 0 && G.mis_sel < G.nmis) {   /* m29s: the picked mission's data */
        const JMission *ms = &G.msn[G.mis_sel];
        int k, q, thick = G.rw >= 900 ? 3 : 2;
        float t[3], b2[3];
        things_draw(f, r, u, thick);               /* m57 */
        zones_draw(f, r, u, thick);                /* m58 */
        if (G.showmarks)
            for (k = 0; k < G.spots.mis[G.mis_sel].n; k++) {    /* positions: spawns green (an arrow where they face), skate-to yellow */
                const JSpot *e = &G.spots.mis[G.mis_sel].s[k];
                if (e->kind == SP_FALL) continue;
                if (jspot_has(e, 0)) {
                    float a = (float)e->facing * 6.2831853f / 65536.0f;
                    memcpy(t, e->p, 12); t[1] += 24;
                    line3(e->p, t, f, r, u, 60, 255, 90, thick + 1);
                    memcpy(b2, e->p, 12); b2[1] += 2;
                    memcpy(t, b2, 12); t[0] += 18 * sinf(a); t[2] += 18 * cosf(a);
                    line3(b2, t, f, r, u, 60, 255, 90, thick + 1);
                }
                if (jspot_has(e, 1)) {
                    memcpy(t, e->to, 12); t[1] += 24;
                    line3(e->to, t, f, r, u, 255, 230, 40, thick + 1);
                    if (e->kind == SP_ENTER) line3(e->p, e->to, f, r, u, 255, 230, 40, 1);
                }
            }
        if (G.showexit) {                          /* teleporters orange */
            for (k = 0; k < ms->ntp; k++)
                for (q = 0; q < 4; q++) line3(ms->tp[k].c[q], ms->tp[k].c[(q + 1) & 3], f, r, u, 255, 150, 40, thick);
        }
        if (G.showwarp)                            /* death warps: purple planes, a line from each to where it sends you */
            for (k = 0; k < ms->ndw; k++) {
                const JWarp *w = &ms->dw[k];
                const JSpotMis *qm = &G.spots.mis[G.mis_sel];
                const JSpot *e = k < qm->cnt[1] ? &qm->s[qm->cnt[0] + k] : NULL;     /* m56: where it is now, and the way it faces */
                const float *to = e ? e->p : w->to;
                memcpy(t, to, 12); t[1] += 30;
                line3(to, t, f, r, u, 190, 90, 255, thick + 2);
                if (e) {
                    const float a = (float)(e->facing % 65536) * 6.2831853f / 65536.0f;
                    float t2[3];
                    memcpy(b2, to, 12); b2[1] += 2;
                    memcpy(t2, b2, 12); t2[0] += 18 * sinf(a); t2[2] += 18 * cosf(a);
                    line3(b2, t2, f, r, u, 190, 90, 255, thick + 1);
                }
            }
        if (spot_here()) {                         /* m56: the picked one: its end, and down to the ground */
            const float *p = jspot_at(spot_here(), G.qend);
            float h;
            memcpy(t, p, 12); t[1] += 12;
            diamond(t, 9.0f, f, r, u, s_white);
            if (!can_height(p, &h)) { memcpy(t, p, 12); t[1] -= h; line3(p, t, f, r, u, 255, 255, 255, 1); }
        }
        if (cans_on()) {                           /* cans: a short post in the can's colour */
            const JCMission *cm = &G.cans.mis[G.mis_sel];
            for (k = 0; k <= cm->n; k++) {         /* m51: the last: the one being added */
                const JCan *cn = &cm->can[k], next = { { G.cghost[0], G.cghost[1], G.cghost[2] }, G.cnew, 0 };
                static const uint8_t pc[6][3] = { {255,220,40}, {60,140,255}, {255,60,60}, {255,60,60}, {80,220,80}, {255,255,255} };
                int ty;
                float h;
                if (k == cm->n) { if (G.cnew < 0 || !G.cok) break; cn = &next; }
                ty = cn->type >= 0 && cn->type < 6 ? cn->type : 5;
                memcpy(t, cn->p, 12); t[1] += 8;
                line3(cn->p, t, f, r, u, pc[ty][0], pc[ty][1], pc[ty][2], thick + 2);
                if (k == G.csel || k == cm->n) { memcpy(t, cn->p, 12); t[1] += 4; diamond(t, 6.0f, f, r, u, s_white);
                    if (!can_height(cn->p, &h)) { memcpy(t, cn->p, 12); t[1] -= h; line3(cn->p, t, f, r, u, 255, 255, 255, 1); } }    /* m52: down to the ground */
            }
        }
        if (souls_on())                            /* graffiti souls: a white cross up high */
            for (k = 0; k < G.souls.mis[G.mis_sel].n; k++) {
                const JSl *so = &G.souls.mis[G.mis_sel].s[k];
                memcpy(t, so->p, 12); memcpy(b2, so->p, 12);
                t[1] -= 6; b2[1] += 6; line3(t, b2, f, r, u, 255, 255, 255, thick + 1);
                t[1] += 6; b2[1] -= 6; t[0] -= 6; b2[0] += 6; line3(t, b2, f, r, u, 255, 255, 255, thick + 1);
                if (k == G.usel) {                 /* m54: down to the ground, and the camera's way when it appears */
                    float h;
                    diamond(so->p, 9.0f, f, r, u, s_white);
                    if (!can_height(so->p, &h)) { memcpy(t, so->p, 12); t[1] -= h; line3(so->p, t, f, r, u, 255, 255, 255, 1); }
                    if (fabsf(so->cam[1][0] - G.pos[0]) + fabsf(so->cam[1][1] - G.pos[1]) + fabsf(so->cam[1][2] - G.pos[2]) > 12) {   /* not when looking from there */
                                                   /* m55: red with a wall in the way; the end that can be moved bigger */
                        const uint8_t *cl = jsoul_seen(so, &G.s) ? s_yellow : s_red;
                        line3(so->cam[0], so->cam[1], f, r, u, cl[0], cl[1], cl[2], thick + 1);
                        diamond(so->cam[0], 2.0f, f, r, u, cl);
                        diamond(so->cam[1], 6.0f, f, r, u, cl);
                    }
                }
            }
    }
    if (graf_on())                                  /* m42: the graffiti's arrows: a diamond where the game has its own */
        for (i = 0; i < G.graf.ntag; i++) {
            const JTag *t = &G.graf.tag[i];
            const uint8_t *cl = i == G.gsel ? s_white : G.ghere[i] == JG_SPRAY ? graf_col[t->type] : graf_grey[G.ghere[i] == JG_LOCKED];
            float at[3];
            int k;
            if (!G.ghere[i] || (i == G.gsel && graf_nowhere())) continue;
            diamond(t->p, 5.0f, f, r, u, cl);
            if (i == G.gsel && t->marks > 1)         /* m48: and each spray's own */
                for (k = 0; !jg_mark_at(t, k, at); k++) diamond(at, 2.5f, f, r, u, s_yellow);
        }
    if (obj_ok()) {                                /* m28: the picked prop's box (m29: or piece's) */
        float lo[3], hi[3], c[8][3];
        int q;
        obj_box(lo, hi);
        for (q = 0; q < 8; q++) { c[q][0] = q & 1 ? hi[0] : lo[0]; c[q][1] = q & 2 ? hi[1] : lo[1]; c[q][2] = q & 4 ? hi[2] : lo[2]; }
        box3(c, f, r, u, 80, 230, 255);
    } else if (graf_on() && G.gsel >= 0 && !graf_nowhere()) {         /* m46: where the picked graffiti can be sprayed from */
        float c[8][3];
        if (!jg_box(&G.graf, G.gsel, c)) box3(c, f, r, u, 255, 255, 255);
    }
    G.ms = (float)((double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency());
    if (getenv("MT_WINDING")) {                  /* (tests) which way the triangles seen turn on the screen */
        int pos = 0, neg = 0, q;
        for (q = 0; q < G.nst; q++) {
            const STri *t = &G.st[q];
            float a = (t->x[1] - t->x[0]) * (t->y[2] - t->y[0]) - (t->y[1] - t->y[0]) * (t->x[2] - t->x[0]);
            int seen = 0;
            size_t pi;
            for (pi = 0; pi < (size_t)G.rw * G.rh && !seen; pi += 7) seen = G.idb[pi] == t->id;
            if (!seen || (t->id >> 28) != ID_STAGE) continue;
            if (a > 0) pos++; else neg++;
        }
        fprintf(stderr, "[winding] seen stage triangles: %d clockwise on the screen, %d anticlockwise\n", pos, neg);
    }
}


/* ---- m28: the editor (stage editor, level 3): props picked, moved,
 * turned, copied, deleted, with undo; saved through the rebuild (m27) ---- */

static void rail_check(void)                    /* m34: the picked rail and point still there? */
{
    if (G.rsel >= G.s.nrail || (G.rsel >= 0 && jst_rail_gone(&G.s, G.rsel))) G.rsel = -1;
    if (G.rsel < 0 || G.rpt >= G.s.rn[G.rsel]) G.rpt = -1;
    G.rdrag = 0;
}

static struct Undo *undo_new(void)              /* the next one, empty (counted by who fills it) */
{
    if (G.nundo == 64) {                        /* the oldest goes */
        undo_free(&G.undo[0]);
        memmove(&G.undo[0], &G.undo[1], sizeof G.undo[0] * 63);
        G.nundo--;
    }
    memset(&G.undo[G.nundo], 0, sizeof G.undo[0]);
    return &G.undo[G.nundo];
}

static void ed_snap(void)                       /* the props as they are, before a change */
{
    struct Undo *u = undo_new();
    int k;
    u->n = G.s.nprop;
    u->r = (float (*)[12])malloc(sizeof(float) * 12 * (size_t)(u->n + 1));
    u->rm = (uint8_t *)malloc((size_t)u->n + 1);
    u->np = G.s.npiece;
    u->pc = (float (*)[4])malloc(sizeof(float) * 4 * (size_t)(u->np + 1));
    u->prm = (uint8_t *)malloc((size_t)u->np + 1);
    u->nr = G.s.rstate ? G.s.nrail : 0;
    u->rail = (struct RailWas *)malloc(sizeof *u->rail * (size_t)(u->nr + 1));
    u->nsurf = G.s.ctid ? G.s.nctid : 0;
    u->surf = (uint16_t *)calloc((size_t)u->nsurf + 1, sizeof(uint16_t));
    if (!u->r || !u->rm || !u->pc || !u->prm || !u->rail || !u->surf) { undo_free(u); return; }
    for (k = 0; k < G.s.nct && u->nsurf; k++) u->surf[G.s.ctid[k]] = G.s.csurf[k];
    for (k = 0; k < u->nr; k++) {
        u->rail[k].rs = G.s.rs[k]; u->rail[k].rn = G.s.rn[k]; u->rail[k].flag = G.s.rflag[k]; u->rail[k].state = G.s.rstate[k];
    }
    for (k = 0; k < u->n; k++) { memcpy(u->r[k], G.s.props[k].r, sizeof u->r[k]); u->rm[k] = (uint8_t)G.s.props[k].removed; }
    for (k = 0; k < u->np; k++) {
        const JSPiece *pc = &G.s.pieces[k];
        u->pc[k][0] = pc->yaw; u->pc[k][1] = pc->t3[0]; u->pc[k][2] = pc->t3[1]; u->pc[k][3] = pc->t3[2];
        u->prm[k] = (uint8_t)pc->removed;
    }
    G.nundo++;
}

static void ed_changed(int k)
{
    jst_prop_update(&G.s, k);
    G.dirty = 1;
    G.leave_ask = 0;
    G.need = 1;
}

static void graf_refresh(void);
static void graf_ungrab(void);
static void can_ungrab(void);
static void soul_ungrab(void);
static void spot_ungrab(void);
static void thing_ungrab(void);
static void zone_ungrab(void);
static int shape_undo(void);
static void way_forget(void);
static int ed_undo(void)
{
    struct Undo *u;
    int k;
    if (G.ggrab) { graf_ungrab(); return 1; }   /* m46: moving: as it was before */
    if (G.cgrab) { can_ungrab(); return 1; }    /* m51 */
    if (G.ugrab) { soul_ungrab(); return 1; }   /* m54 */
    if (G.qgrab) { spot_ungrab(); return 1; }   /* m56 */
    if (G.tgrab) { thing_ungrab(); return 1; }  /* m57 */
    if (G.zgrab) { zone_ungrab(); return 1; }   /* m58 */
    if (!G.nundo) return shape_undo();          /* m60 */
    u = &G.undo[--G.nundo];
    if (u->cans || u->souls || u->spots || u->things || u->zones || u->exits) {     /* m51, m54, m56 to m59: one of these alone */
        if (u->cans) { jcan_set_state(&G.cans, u->cans); G.csel = -1; }
        else if (u->souls) jsoul_set_state(&G.souls, u->souls);
        else if (u->spots && !u->things) jspot_set_state(&G.spots, u->spots);
        else if (u->zones && !u->things) jzone_set_state(&G.zones, u->zones);
        else if (u->exits) jexit_set_state(&G.exits, u->exits);
        else {
            const int n0 = G.mis_sel >= 0 && G.mis_sel < G.things.nmis ? G.things.mis[G.mis_sel].now->n : 0;
            jthing_set_state(&G.things, u->things);
            if (u->spots) jspot_set_state(&G.spots, u->spots);  /* m62 */
            if (u->zones) jzone_set_state(&G.zones, u->zones);
            way_forget();
            if (thing_here() && G.things.mis[G.mis_sel].now->n == n0) { if (G.tpt >= thing_here()->n) G.tpt = -1; } else G.tsel = -1;     /* their numbers move when one is added or removed */
        }
        undo_free(u);
        G.gdirty = 1;
        G.leave_ask = 0;
        G.need = 1;
        return 1;
    }
    if (u->graf) {                              /* m42: graffiti alone: the stage is as it was */
        jg_set_state(&G.graf, u->graf);
        undo_free(u);
        graf_refresh();
        G.gdirty = 1;
        G.leave_ask = 0;
        G.need = 1;
        return 1;
    }
    for (k = 0; k < G.s.nprop; k++) {
        JSProp *pp = &G.s.props[k];
        if (k < u->n) { memcpy(pp->r, u->r[k], sizeof pp->r); pp->removed = u->rm[k]; }
        else pp->removed = 1;                   /* a copy made after: gone again */
        jst_prop_update(&G.s, k);
    }
    for (k = 0; G.s.rstate && k < G.s.nrail; k++) {     /* m34: the rails that differ (their old points are still there) */
        const struct RailWas *w = &u->rail[k];
        if (k >= u->nr) { G.s.rstate[k] |= JST_RAIL_DELETED; continue; }   /* made after it */
        if (w->rs == G.s.rs[k] && w->rn == G.s.rn[k] && w->flag == G.s.rflag[k] && w->state == G.s.rstate[k]) continue;
        G.s.rs[k] = w->rs; G.s.rn[k] = w->rn; G.s.rflag[k] = w->flag;
        G.s.rstate[k] = (uint8_t)(w->state | JST_RAIL_EDITED);   /* it may have been saved since: written again */
    }
    for (k = 0; k < G.s.npiece && k < u->np; k++) {     /* m29: the pieces that differ */
        JSPiece *pc = &G.s.pieces[k];
        if (pc->yaw != u->pc[k][0] || pc->t3[0] != u->pc[k][1] || pc->t3[1] != u->pc[k][2] || pc->t3[2] != u->pc[k][3]
                || pc->removed != u->prm[k]) {
            pc->yaw = u->pc[k][0]; pc->t3[0] = u->pc[k][1]; pc->t3[1] = u->pc[k][2]; pc->t3[2] = u->pc[k][3];
            pc->removed = u->prm[k];
            pc->touched = 1;
            jst_piece_update(&G.s, k);
        }
    }
    for (k = u->np; k < G.s.npiece; k++)        /* m29g: copies made after it: gone again */
        if (!G.s.pieces[k].removed) { G.s.pieces[k].removed = 1; jst_piece_update(&G.s, k); }
    for (k = 0; k < G.s.nrail; k++) jst_rail_update(&G.s, k);
    for (k = 0; k < G.s.nct && u->nsurf; k++) if (G.s.ctid[k] < u->nsurf) G.s.csurf[k] = u->surf[G.s.ctid[k]];
    surf_count();
    brush_reset();
    undo_free(u);
    rail_check();
    if (G.sel >= 0 && G.s.props[G.sel].removed) G.sel = -1;
    pset_clean();
    G.grab = 0;
    G.dirty = 1;
    G.need = 1;
    return 1;
}

static void ed_turn(int k, float deg)           /* about the world's up, round its own place */
{
    JSProp *pp = &G.s.props[k];
    float a = deg * 3.14159265f / 180.0f, c = cosf(a), sn = sinf(a);
    int i;
    for (i = 0; i < 3; i++) {
        float x = pp->r[i * 3], z = pp->r[i * 3 + 2];
        pp->r[i * 3] = x * c + z * sn;
        pp->r[i * 3 + 2] = -x * sn + z * c;
    }
    ed_changed(k);
}

static float ed_heading(int k)                  /* the way its x row points, degrees */
{
    const float *r = G.s.props[k].r;
    return atan2f(-r[2], r[0]) * 180.0f / 3.14159265f;
}

/* the point on the level y under the mouse (mx, my in the view's pixels); 0 found */
static int ed_ray_y(float mx, float my, float y, float out[3])
{
    float f[3], r[3], u[3], d[3], foc = (float)G.th * 0.5f / tanf(0.6f), t;
    int k;
    basis(f, r, u);
    for (k = 0; k < 3; k++) d[k] = f[k] + r[k] * ((mx - (float)G.tw * 0.5f) / foc) - u[k] * ((my - (float)G.th * 0.5f) / foc);
    if (fabsf(d[1]) < 1e-5f) return -1;
    t = (y - G.pos[1]) / d[1];
    if (t <= 0 || t > 1e6f) return -1;
    for (k = 0; k < 3; k++) out[k] = G.pos[k] + d[k] * t;
    return 0;
}

static void ed_box(int k, float lo[3], float hi[3])
{
    const JSProp *pp = &G.s.props[k];
    int i, q;
    for (q = 0; q < 3; q++) { lo[q] = 1e30f; hi[q] = -1e30f; }
    for (i = 0; i < pp->nv; i++)
        for (q = 0; q < 3; q++) {
            float v = G.s.p[(size_t)(pp->v0 + i) * 3 + q];
            if (v < lo[q]) lo[q] = v;
            if (v > hi[q]) hi[q] = v;
        }
}

static void ed_delete(int k)
{
    ed_snap();
    G.s.props[k].removed = 1;
    ed_changed(k);
    if (G.sel == k) G.sel = -1;
    G.grab = 0;
}

static int ed_copy(int k)                       /* a copy beside it, picked and grabbed */
{
    int n, nv0 = G.s.nv;
    float lo[3], hi[3];
    ed_snap();
    n = jst_prop_dup(&G.s, k);
    if (n < 0) return -1;
    if (G.s.nv > nv0) {                         /* the camera-space buffer grows with it */
        float *vv = (float *)realloc(G.vv, sizeof(float) * 3 * (size_t)(G.s.nv + 1));
        if (vv) G.vv = vv;
    }
    ed_box(k, lo, hi);
    G.s.props[n].r[9] += (hi[0] - lo[0]) + 2.0f;   /* beside the first */
    ed_changed(n);
    G.sel = n;
    return n;
}


/* ---- m29: pieces of the map, and one way to edit a prop or a piece ---- */

static void piece_changed(int k)
{
    JSPiece *pc = &G.s.pieces[k];
    pc->touched = 1;
    jst_piece_update(&G.s, k);
    G.dirty = 1;
    G.leave_ask = 0;
    G.need = 1;
}

/* ---- m29j: grind rails drawn: click points on surfaces, a straight rail between each two ---- */


/* world point p to the view's pixels (mx, my); 0 in front */
static int ed_screen(const float p[3], float *mx, float *my)
{
    float f[3], r[3], u[3], c[3], x, y, z, foc = (float)G.th * 0.5f / tanf(0.6f);
    int k;
    basis(f, r, u);
    for (k = 0; k < 3; k++) c[k] = p[k] - G.pos[k];
    x = c[0] * r[0] + c[1] * r[1] + c[2] * r[2];
    y = c[0] * u[0] + c[1] * u[1] + c[2] * u[2];
    z = c[0] * f[0] + c[1] * f[1] + c[2] * f[2];
    if (z < 0.05f) return -1;
    *mx = (float)G.tw * 0.5f + x * foc / z;
    *my = (float)G.th * 0.5f - y * foc / z;
    return 0;
}

/* the surface point under the mouse (mx, my in the view's pixels): where the ray (d) meets the triangle
 * under it, whose corners are v. 0 found */
static int surf_hit(float mx, float my, float out[3], const float *v[3], float d[3])
{
    uint32_t id = G.hover, l = id >> 28, ti = id & 0x0FFFFFFFu;
    float f[3], r[3], u[3], foc = (float)G.th * 0.5f / tanf(0.6f), e1[3], e2[3], pv[3], tv[3], qv[3], det, a, b, t;
    int k;
    if ((l == ID_STAGE || l == ID_SEE || l == ID_PROP) && (int)ti < G.s.nt)
        for (k = 0; k < 3; k++) v[k] = G.s.p + (size_t)G.s.ix[ti * 3 + k] * 3;
    else if (l == ID_COLL && (int)ti < G.s.nct)
        for (k = 0; k < 3; k++) v[k] = G.s.cp + (size_t)G.s.cix[ti * 3 + k] * 3;
    else return -1;
    basis(f, r, u);
    for (k = 0; k < 3; k++) d[k] = f[k] + r[k] * ((mx - (float)G.tw * 0.5f) / foc) - u[k] * ((my - (float)G.th * 0.5f) / foc);
    for (k = 0; k < 3; k++) { e1[k] = v[1][k] - v[0][k]; e2[k] = v[2][k] - v[0][k]; tv[k] = G.pos[k] - v[0][k]; }
    pv[0] = d[1] * e2[2] - d[2] * e2[1]; pv[1] = d[2] * e2[0] - d[0] * e2[2]; pv[2] = d[0] * e2[1] - d[1] * e2[0];
    det = e1[0] * pv[0] + e1[1] * pv[1] + e1[2] * pv[2];
    if (fabsf(det) < 1e-9f) return -1;
    a = (tv[0] * pv[0] + tv[1] * pv[1] + tv[2] * pv[2]) / det;
    qv[0] = tv[1] * e1[2] - tv[2] * e1[1]; qv[1] = tv[2] * e1[0] - tv[0] * e1[2]; qv[2] = tv[0] * e1[1] - tv[1] * e1[0];
    b = (d[0] * qv[0] + d[1] * qv[1] + d[2] * qv[2]) / det;
    t = (e2[0] * qv[0] + e2[1] * qv[1] + e2[2] * qv[2]) / det;
    if (t <= 0) return -1;
    if (a < 0) a = 0;                           /* the id buffer is a pixel off at times: kept on the triangle */
    if (b < 0) b = 0;
    if (a + b > 1) { float s2 = a + b; a /= s2; b /= s2; }
    for (k = 0; k < 3; k++) out[k] = v[0][k] + e1[k] * a + e2[k] * b;
    return 0;
}

/* the same for the rails: a corner of the triangle within 10 pixels, or a point on an edge within 7, wins
 * (rails lie on edges) */
static int draw_hit(float mx, float my, float out[3], int *snap)
{
    const float *v[3];
    float d[3], f[3], r[3], u[3], sx[3], sy[3], best = 1e30f;
    int k, c, ok[3];
    *snap = 0;
    if (surf_hit(mx, my, out, v, d)) return -1;
    basis(f, r, u);
    for (c = 0; c < 3; c++) ok[c] = !ed_screen(v[c], &sx[c], &sy[c]);
    for (c = 0; c < 3; c++) {                   /* a corner */
        float dd;
        if (!ok[c]) continue;
        dd = (sx[c] - mx) * (sx[c] - mx) + (sy[c] - my) * (sy[c] - my);
        if (dd < 100.0f && dd < best) { best = dd; memcpy(out, v[c], 12); *snap = 1; }
    }
    if (*snap) return 0;
    for (c = 0; c < 3; c++) {                   /* an edge */
        int c2 = (c + 1) % 3;
        float ex, ey, L, s2, px, py, dd;
        if (!ok[c] || !ok[c2]) continue;
        ex = sx[c2] - sx[c]; ey = sy[c2] - sy[c];
        L = ex * ex + ey * ey;
        if (L < 1) continue;
        s2 = ((mx - sx[c]) * ex + (my - sy[c]) * ey) / L;
        if (s2 < 0) s2 = 0;
        if (s2 > 1) s2 = 1;
        px = sx[c] + ex * s2; py = sy[c] + ey * s2;
        dd = (px - mx) * (px - mx) + (py - my) * (py - my);
        if (dd < 49.0f && dd < best) {
            /* the edge's point seen there: the screen's share mended for depth */
            float z0, z1, w;
            float cf[3], c0[3], c1[3];
            for (k = 0; k < 3; k++) { c0[k] = v[c][k] - G.pos[k]; c1[k] = v[c2][k] - G.pos[k]; }
            z0 = c0[0] * f[0] + c0[1] * f[1] + c0[2] * f[2];
            z1 = c1[0] * f[0] + c1[1] * f[1] + c1[2] * f[2];
            w = s2 * z0 / (s2 * z0 + (1 - s2) * z1);
            for (k = 0; k < 3; k++) cf[k] = v[c][k] + (v[c2][k] - v[c][k]) * w;
            best = dd; memcpy(out, cf, 12); *snap = 2;
        }
    }
    return 0;
}

/* the way a rail goes at point i: between the ways of its two sides (a unit long, or 0) */
static void rail_dir(const float *pts, int n, int i, float d[3])
{
    int k, s;
    float L;
    d[0] = d[1] = d[2] = 0;
    for (s = i - 1; s <= i; s++) {
        const float *a = pts + s * 3, *b = a + 3;
        if (s < 0 || s + 1 >= n) continue;
        L = sqrtf((b[0] - a[0]) * (b[0] - a[0]) + (b[1] - a[1]) * (b[1] - a[1]) + (b[2] - a[2]) * (b[2] - a[2]));
        if (L > 1e-6f) for (k = 0; k < 3; k++) d[k] += (b[k] - a[k]) / L;
    }
    L = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (L > 1e-4f) for (k = 0; k < 3; k++) d[k] /= L;
    else d[0] = d[1] = d[2] = 0;
}

/* normal m turned to stand square to the way d (as the game's rails on slopes have it); up when it can't */
static void rail_square(float m[3], const float d[3])
{
    float dot = m[0] * d[0] + m[1] * d[1] + m[2] * d[2], L;
    int k;
    for (k = 0; k < 3; k++) m[k] -= d[k] * dot;
    L = sqrtf(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
    for (k = 0; k < 3; k++) m[k] = L < 1e-2f ? (float)(k == 1) : m[k] / L;
}

/* m34: normal m turned as much as the rail did there, from the way a to the way b */
static void rail_turn(float m[3], const float a[3], const float b[3])
{
    float x[3] = { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };   /* the axis, by the sine */
    float c = a[0] * b[0] + a[1] * b[1] + a[2] * b[2], xm, y[3];
    int k;
    if (x[0] * x[0] + x[1] * x[1] + x[2] * x[2] < 1e-10f || c < -0.999f) return;   /* the same way (or turned right back) */
    xm = (x[0] * m[0] + x[1] * m[1] + x[2] * m[2]) / (1 + c);
    y[0] = x[1] * m[2] - x[2] * m[1]; y[1] = x[2] * m[0] - x[0] * m[2]; y[2] = x[0] * m[1] - x[1] * m[0];
    for (k = 0; k < 3; k++) m[k] = m[k] * c + y[k] + x[k] * xm;
}

static void rail_changed(void) { G.dirty = 1; G.leave_ask = 0; G.need = 1; }

/* the points drawn made a rail, its normals up */
static void draw_finish(void)
{
    if (G.dn >= 2) {
        float nrm[512][3];
        int i, r;
        for (i = 0; i < G.dn; i++) {
            float d[3];
            nrm[i][0] = 0; nrm[i][1] = 1; nrm[i][2] = 0;
            rail_dir(&G.dpts[0][0], G.dn, i, d);
            rail_square(nrm[i], d);
        }
        ed_snap();
        r = jst_rail_add(&G.s, &G.dpts[0][0], &nrm[0][0], G.dn);
        if (r >= 0) { G.s.rflag[r] = G.drawflag; rail_changed(); }
    }
    G.dn = 0;
    G.need = 1;
}

/* ---- m38: surfaces painted: the type of the collision's triangles changed by clicking ---- */

typedef struct { int64_t lo, hi; int t, e; } BEdge;     /* an edge by its two places in the stage, the lower first */
static int bedge_cmp(const void *a, const void *b)
{
    const BEdge *x = (const BEdge *)a, *y = (const BEdge *)b;
    if (x->lo != y->lo) return x->lo < y->lo ? -1 : 1;
    if (x->hi != y->hi) return x->hi < y->hi ? -1 : 1;
    return 0;
}
static int64_t place_key(const float *p)                /* within a twentieth of a unit: the same place */
{
    int64_t k = 0;
    int q;
    for (q = 0; q < 3; q++) k = k << 21 | (llrintf(p[q] * 20.0f) & 0x1FFFFF);
    return k;
}
static void ct_normal(int t, float n[3])
{
    const float *a = G.s.cp + G.s.cix[t * 3] * 3, *b = G.s.cp + G.s.cix[t * 3 + 1] * 3, *c = G.s.cp + G.s.cix[t * 3 + 2] * 3;
    float u[3], v[3], L;
    int q;
    for (q = 0; q < 3; q++) { u[q] = b[q] - a[q]; v[q] = c[q] - a[q]; }
    n[0] = u[1] * v[2] - u[2] * v[1]; n[1] = u[2] * v[0] - u[0] * v[2]; n[2] = u[0] * v[1] - u[1] * v[0];
    L = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (L > 0) for (q = 0; q < 3; q++) n[q] /= L;
}
static int ct_gone(int t)                               /* its piece was deleted */
{
    int cm = G.ctm ? G.ctm[t] : -1, pk = cm >= 0 && G.s.cpiece ? G.s.cpiece[cm] : -1;
    return pk >= 0 && G.s.pieces[pk].removed;
}

/* which triangles meet at each edge (two; of more, the first two). 0 done */
static int brush_adjacent(void)
{
    BEdge *e;
    int n = G.s.nct * 3, i, k;
    if (G.cadj) return 0;
    G.cadj = (int *)malloc(sizeof(int) * (size_t)(n + 1));
    e = (BEdge *)malloc(sizeof *e * (size_t)(n + 1));
    if (!G.cadj || !e) { free(e); free(G.cadj); G.cadj = NULL; return -1; }
    for (i = 0; i < G.s.nct; i++)
        for (k = 0; k < 3; k++) {
            int64_t a = place_key(G.s.cp + G.s.cix[i * 3 + k] * 3), b = place_key(G.s.cp + G.s.cix[i * 3 + (k + 1) % 3] * 3);
            BEdge *x = &e[i * 3 + k];
            x->lo = a < b ? a : b; x->hi = a < b ? b : a; x->t = i; x->e = k;
            G.cadj[i * 3 + k] = -1;
        }
    qsort(e, (size_t)n, sizeof *e, bedge_cmp);
    for (i = 0; i + 1 < n; i++)
        if (!bedge_cmp(&e[i], &e[i + 1])) {
            G.cadj[e[i].t * 3 + e[i].e] = e[i + 1].t;
            G.cadj[e[i + 1].t * 3 + e[i + 1].e] = e[i].t;
            i++;
        }
    free(e);
    return 0;
}

/* what a click on triangle t would paint, marked */
static void brush_mark(int t)
{
    int *q, h = 0, n = 0, k;
    if (t == G.bat) return;
    if (!G.cmark) G.cmark = (uint8_t *)malloc((size_t)G.s.nct + 1);
    G.bat = t;
    G.nmark = 0;
    G.need = 1;
    if (!G.cmark) return;
    memset(G.cmark, 0, (size_t)G.s.nct);
    if (t < 0 || ct_gone(t)) return;
    q = (int *)malloc(sizeof(int) * (size_t)(G.s.nct + 1));
    if (!q || brush_adjacent()) { free(q); return; }
    G.cmark[q[n++] = t] = 1;
    while (h < n && G.bhow != BR_TRI) {
        float a[3], b[3];
        int c = q[h++];
        ct_normal(c, a);
        for (k = 0; k < 3; k++) {
            int o = G.cadj[c * 3 + k];
            if (o < 0 || G.cmark[o] || ct_gone(o)) continue;
            if (G.bhow == BR_SURFACE) {            /* the same type, bending less than 30 degrees at the edge */
                ct_normal(o, b);
                if (G.s.csurf[o] != G.s.csurf[t] || a[0] * b[0] + a[1] * b[1] + a[2] * b[2] < 0.866f) continue;
            }
            G.cmark[q[n++] = o] = 1;
        }
    }
    free(q);
    G.nmark = n;
}

/* how many triangles a click would change */
static int brush_changes(void)
{
    int i, n = 0;
    for (i = 0; G.cmark && G.nmark && i < G.s.nct; i++) n += G.cmark[i] && G.s.csurf[i] != jst_surf[G.btype].flag;
    return n;
}

static void brush_paint(void)
{
    const uint16_t to = jst_surf[G.btype].flag;
    int i;
    if (!brush_changes()) return;
    ed_snap();
    for (i = 0; i < G.s.nct; i++) if (G.cmark[i]) G.s.csurf[i] = to;
    surf_count();
    G.bat = -1;                                 /* looked up again: its surroundings' type is another */
    G.dirty = 1; G.leave_ask = 0; G.need = 1;
}

static void brush_set(int on)
{
    if (on) {
        if (G.draw) { draw_finish(); G.draw = 0; }
        G.sel = -1; pset_clear(); rail_pick(-1); G.grab = 0;
        if (!G.coll) { G.coll = 1; G.brush = 2; } else G.brush = 1;   /* 2: it turned the collision on, and off after */
    } else {
        if (G.brush == 2) G.coll = 0;
        G.brush = 0;
    }
    brush_reset();
    G.need = 1;
}

/* ---- m34: rails already there: picked, their points moved, added and taken out, what they are, deleted ---- */

/* it's in the file (or made here), so it can be edited */
static int rail_editable(int r)
{
    return G.ed_ok && r >= 0 && r < G.s.nrail && G.s.rstate && !jst_rail_gone(&G.s, r) && (r >= G.srail0 || (G.rmap && G.rmap[r] >= 0));
}

static void rail_pick(int r)
{
    G.rsel = rail_editable(r) ? r : -1;
    G.rpt = -1;
    G.rdrag = 0;
    G.need = 1;
}

enum { RE_MOVE, RE_INSERT, RE_REMOVE };
/* point i of rail r moved to p, a point put in before i at p, or i taken out. The normals there turn
 * as the rail does; a new point's is between its neighbours'. in_place: a drag going on. 0 done */
static int rail_edit(int r, int what, int i, const float *p, int in_place)
{
    const int n = G.s.rn[r], add = what == RE_INSERT, gone = what == RE_REMOVE, m = n + add - gone;
    const float *op = G.s.rp + (size_t)G.s.rs[r] * 3, *on = G.s.rnrm + (size_t)G.s.rs[r] * 3;
    float *pts, *nrm;
    int j, k, bad = -1;
    if (m < 2 || i < 0 || i >= n + add) return -1;
    pts = (float *)malloc(sizeof(float) * 3 * (size_t)m);
    nrm = (float *)malloc(sizeof(float) * 3 * (size_t)m);
    if (pts && nrm) {
        for (j = 0; j < m; j++) {
            int o = add && j > i ? j - 1 : gone && j >= i ? j + 1 : j;   /* its number before */
            if (add && j == i) continue;
            memcpy(pts + j * 3, op + o * 3, 12);
            memcpy(nrm + j * 3, on + o * 3, 12);
        }
        if (!gone) memcpy(pts + i * 3, p, 12);
        for (j = i - 1; j <= i + 1; j++) {
            int o = add && j > i ? j - 1 : gone && j >= i ? j + 1 : j;
            float was[3], now[3];
            if (j < 0 || j >= m) continue;
            rail_dir(pts, m, j, now);
            if (add && j == i) {
                for (k = 0; k < 3; k++) nrm[j * 3 + k] = (i > 0 ? on[(i - 1) * 3 + k] : 0) + (i < n ? on[i * 3 + k] : 0);
                rail_square(nrm + j * 3, now);
            } else {
                rail_dir(op, n, o, was);
                rail_turn(nrm + j * 3, was, now);
            }
        }
        bad = jst_rail_set(&G.s, r, pts, nrm, m, in_place);
        if (!bad) rail_changed();
    }
    free(pts); free(nrm);
    return bad;
}

/* the whole rail up or down */
static void rail_raise(int r, float by)
{
    int n = G.s.rn[r], i;
    float *pts = (float *)malloc(sizeof(float) * 3 * (size_t)n), *nrm = (float *)malloc(sizeof(float) * 3 * (size_t)n);
    if (pts && nrm) {
        memcpy(pts, G.s.rp + (size_t)G.s.rs[r] * 3, sizeof(float) * 3 * (size_t)n);
        memcpy(nrm, G.s.rnrm + (size_t)G.s.rs[r] * 3, sizeof(float) * 3 * (size_t)n);
        for (i = 0; i < n; i++) pts[i * 3 + 1] += by;
        if (!jst_rail_set(&G.s, r, pts, nrm, n, 0)) rail_changed();
    }
    free(pts); free(nrm);
}

/* a point put in beside the picked one: halfway to the next on that side, or past the rail's end */
static void rail_add_point(int after)
{
    const float *q = G.s.rp + (size_t)G.s.rs[G.rsel] * 3;
    int i = G.rpt, n = G.s.rn[G.rsel], k, o = after ? i + 1 : i - 1;
    float p[3];
    if (i < 0) return;
    for (k = 0; k < 3; k++)
        p[k] = o >= 0 && o < n ? (q[i * 3 + k] + q[o * 3 + k]) * 0.5f : 2 * q[i * 3 + k] - q[(after ? i - 1 : i + 1) * 3 + k];
    ed_snap();
    if (!rail_edit(G.rsel, RE_INSERT, after ? i + 1 : i, p, 0) && after) G.rpt = i + 1;
}

static void rail_delete(void)
{
    ed_snap();
    G.s.rstate[G.rsel] |= JST_RAIL_DELETED | JST_RAIL_EDITED;
    rail_check();
    rail_changed();
}
static void rail_delete_point(void)
{
    if (G.rpt < 0 || G.s.rn[G.rsel] <= 2) return;
    ed_snap();
    rail_edit(G.rsel, RE_REMOVE, G.rpt, NULL, 0);
    G.rpt = -1;
}

/* the rail seen nearest the mouse (mx, my in the view's pixels), within 6 of them; -1 none */
static int rail_at(float mx, float my)
{
    int cx, cy, x, y, rad, best = -1, bd;
    if (!G.rb || !G.rail || G.rw < 1) return -1;
    cx = (int)(mx * (float)G.rw / (float)G.tw); cy = (int)(my * (float)G.rh / (float)G.th);
    rad = 6 * G.rw / G.tw;
    bd = rad * rad + 1;
    for (y = cy - rad; y <= cy + rad; y++)
        for (x = cx - rad; x <= cx + rad; x++) {
            int d = (x - cx) * (x - cx) + (y - cy) * (y - cy), v;
            if (x < 0 || y < 0 || x >= G.rw || y >= G.rh || d >= bd) continue;
            v = G.rb[(size_t)y * G.rw + x];
            if (v && v <= G.s.nrail) { bd = d; best = v - 1; }
        }
    return best;
}

/* the picked rail's point under the mouse, within 9 pixels; -1 none */
static int rail_point_at(float mx, float my)
{
    int i, best = -1;
    float bd = 81, x, y;
    if (G.rsel < 0) return -1;
    for (i = 0; i < G.s.rn[G.rsel]; i++)
        if (!ed_screen(G.s.rp + (size_t)(G.s.rs[G.rsel] + i) * 3, &x, &y)) {
            float d = (x - mx) * (x - mx) + (y - my) * (y - my);
            if (d < bd) { bd = d; best = i; }
        }
    return best;
}

static void cur_head(int ci, float h[22]);
/* m29i: the viewer's collision buffers grown for the models from ncm_before on (copied or split
 * off): their triangles' model, own triangle set (none yet), head where they start. 0 done */
static int cm_view_grow(int ncm_before)
{
    int k, j;
    float *cv = (float *)realloc(G.cv, sizeof(float) * 3 * (size_t)(G.s.ncv + 1));
    int *ctm = (int *)realloc(G.ctm, sizeof(int) * (size_t)(G.s.nct + 1));
    int *to = G.tset_own ? (int *)realloc(G.tset_own, sizeof(int) * (size_t)(G.s.ncmodel + 1)) : NULL;
    float (*cb)[22] = (float (*)[22])realloc(G.chbase, sizeof(float) * 22 * (size_t)(G.s.ncmodel + 1));
    if (cv) G.cv = cv;
    if (ctm) {
        G.ctm = ctm;
        for (k = ncm_before; k < G.s.ncmodel; k++)
            for (j = 0; j < G.s.cmodels[k].nt; j++) G.ctm[G.s.cmodels[k].t0 + j] = k;
    }
    if (to) { G.tset_own = to; for (k = ncm_before; k < G.s.ncmodel; k++) G.tset_own[k] = -1; }
    if (cb) {                                   /* it starts where its source is now */
        G.chbase = cb;
        for (k = ncm_before; k < G.s.ncmodel; k++) cur_head(G.s.cmodels[k].src, G.chbase[k]);
    }
    return cv && ctm && cb ? 0 : -1;
}

/* m29b: what lies inside the picked pieces together goes with them: a
 * collision model or rail (as read) inside their boxes taken together, not
 * yet with one of them, is given to the first one, when none of them has
 * moved yet (a platform's ramp kept its collision and its rails
 * where they were; each was bigger than any one of the platform's pieces) */
static void pset_claim(void)
{
    float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
    int j, i, q, to;
    if (G.npset < 1) return;
    for (j = 0; j < G.npset; j++) if (G.s.pieces[G.pset[j]].src >= 0) return;   /* m29g: copies bring their own */
    for (j = 0; j < G.npset; j++) {
        const JSPiece *pc = &G.s.pieces[G.pset[j]];
        if (pc->touched && (pc->yaw != 0 || pc->t3[0] != 0 || pc->t3[1] != 0 || pc->t3[2] != 0)) return;
        for (q = 0; q < 3; q++) { if (pc->lo[q] < lo[q]) lo[q] = pc->lo[q]; if (pc->hi[q] > hi[q]) hi[q] = pc->hi[q]; }
    }
    to = G.pset[0];
    for (i = 0; i < G.s.ncmodel; i++) {
        const JSCModel *cm = &G.s.cmodels[i];
        float clo[3] = { 1e30f, 1e30f, 1e30f }, chi[3] = { -1e30f, -1e30f, -1e30f };
        int k, owner = G.s.cpiece[i];
        if (cm->nv <= 0 || (owner >= 0 && G.inset[owner])) continue;
        if (owner >= 0 && G.s.pieces[owner].touched) continue;
        for (k = 0; k < cm->nv; k++)
            for (q = 0; q < 3; q++) {
                float v = G.s.cp0[(size_t)(cm->v0 + k) * 3 + q];
                if (v < clo[q]) clo[q] = v;
                if (v > chi[q]) chi[q] = v;
            }
        for (q = 0; q < 3; q++) if (clo[q] < lo[q] - 1.0f || chi[q] > hi[q] + 1.0f) break;
        if (q < 3) continue;
        if (owner >= 0) {                        /* out of its old piece's list */
            JSPiece *op = &G.s.pieces[owner];
            for (k = 0; k < op->ncm; k++) if (op->cm[k] == i) { op->cm[k] = op->cm[--op->ncm]; break; }
        }
        {
            JSPiece *tp = &G.s.pieces[to];
            int *nc = (int *)realloc(tp->cm, sizeof(int) * (size_t)(tp->ncm + 1));
            if (!nc) continue;
            tp->cm = nc;
            tp->cm[tp->ncm++] = i;
            G.s.cpiece[i] = to;
        }
    }
    /* m29i: then triangle by triangle. Most of the map's collision models span several pieces
     * (a flight of stairs: its steps, its sides: stairs left most of their collision
     * behind), so a model's triangles lying in the picked pieces (the smallest piece round each
     * is one of them, or none is and it's inside their joint box) go with them, split off into a
     * model of their own when the rest stays */
    if (G.s.ctpiece && G.s.ctsi && G.tset_own) {
        int ncm_before = G.s.ncmodel, n = G.s.ncmodel;
        uint8_t *take = NULL;
        for (i = 0; i < n; i++) {
            JSCModel *cm = &G.s.cmodels[i];
            int k, owner = G.s.cpiece[i], nt = 0;
            if (cm->nv <= 0 || cm->nt <= 0 || (owner >= 0 && (G.inset[owner] || G.s.pieces[owner].touched))) continue;
            if (owner >= 0 && G.s.pieces[owner].src >= 0) continue;
            {
                uint8_t *nb = (uint8_t *)realloc(take, (size_t)cm->nt + 1);
                if (!nb) break;
                take = nb;
            }
            for (k = 0; k < cm->nt; k++) {
                int t = cm->t0 + k, tp = G.s.ctpiece[t], c2;
                take[k] = 0;
                if (tp >= 0) { if (G.inset[tp]) take[k] = 1; }
                else {
                    for (c2 = 0; c2 < 3; c2++) {
                        const float *v = G.s.cp0 + (size_t)G.s.cix[t * 3 + c2] * 3;
                        for (q = 0; q < 3; q++) if (v[q] < lo[q] - 1.0f || v[q] > hi[q] + 1.0f) break;
                        if (q < 3) break;
                    }
                    if (c2 == 3) take[k] = 1;
                }
                nt += take[k];
            }
            if (!nt) continue;
            if (nt == cm->nt) {                  /* all of it: the model itself */
                if (owner >= 0) {
                    JSPiece *op = &G.s.pieces[owner];
                    for (k = 0; k < op->ncm; k++) if (op->cm[k] == i) { op->cm[k] = op->cm[--op->ncm]; break; }
                }
                {
                    JSPiece *tp = &G.s.pieces[to];
                    int *nc = (int *)realloc(tp->cm, sizeof(int) * (size_t)(tp->ncm + 1));
                    if (!nc) continue;
                    tp->cm = nc;
                    tp->cm[tp->ncm++] = i;
                    G.s.cpiece[i] = to;
                }
            } else jst_cmodel_split(&G.s, i, take, to);
        }
        free(take);
        if (G.s.ncmodel > ncm_before) { cm_view_grow(ncm_before); G.split = 1; }      /* m65: nothing to save till it's moved */
    }
    for (i = 0; i < G.s.nrail && G.s.rpiece; i++) {
        float rlo[3] = { 1e30f, 1e30f, 1e30f }, rhi[3] = { -1e30f, -1e30f, -1e30f };
        int k, owner = G.s.rpiece[i];
        if (owner >= 0 && (G.inset[owner] || G.s.pieces[owner].touched)) continue;
        for (k = 0; k < G.s.rn[i]; k++)
            for (q = 0; q < 3; q++) {
                float v = G.s.rp0[(size_t)(G.s.rs[i] + k) * 3 + q];
                if (v < rlo[q]) rlo[q] = v;
                if (v > rhi[q]) rhi[q] = v;
            }
        /* m29e: a rail only within one of the pieces' own boxes (not anywhere in their joint box:
         * rails beside a moved platform went with it, away from their bars) */
        {
            int j2, in = 0;
            for (j2 = 0; j2 < G.npset && !in; j2++) {
                const JSPiece *sp = &G.s.pieces[G.pset[j2]];
                for (q = 0; q < 3; q++) if (rlo[q] < sp->lo[q] - 1.0f || rhi[q] > sp->hi[q] + 1.0f) break;
                if (q == 3) in = 1;
            }
            if (!in) continue;
        }
        if (owner >= 0) {
            JSPiece *op = &G.s.pieces[owner];
            for (k = 0; k < op->nrail; k++) if (op->rail[k] == i) { op->rail[k] = op->rail[--op->nrail]; break; }
        }
        {
            JSPiece *tp = &G.s.pieces[to];
            int *nr = (int *)realloc(tp->rail, sizeof(int) * (size_t)(tp->nrail + 1));
            if (!nr) continue;
            tp->rail = nr;
            tp->rail[tp->nrail++] = i;
            G.s.rpiece[i] = to;
        }
    }
}

/* the pieces picked: a set (m29) */
static void pset_clear(void)
{
    int i;
    for (i = 0; i < G.npset; i++) if (G.inset) G.inset[G.pset[i]] = 0;
    G.npset = 0;
    G.psel = -1;
}
static void pset_add(int k)
{
    if (k < 0 || k >= G.s.npiece || !G.inset || G.inset[k] || G.s.pieces[k].removed) return;
    if (G.npset == G.cpset) {
        int nc = G.cpset ? G.cpset * 2 : 64, *np = (int *)realloc(G.pset, sizeof(int) * (size_t)nc);
        if (!np) return;
        G.pset = np;
        G.cpset = nc;
    }
    G.pset[G.npset++] = k;
    G.inset[k] = 1;
    G.psel = G.pset[0];
}
static void pset_remove(int k)
{
    int i;
    for (i = 0; i < G.npset; i++)
        if (G.pset[i] == k) { G.pset[i] = G.pset[--G.npset]; G.inset[k] = 0; break; }
    G.psel = G.npset ? G.pset[0] : -1;
}
static void pset_clean(void)                    /* removed ones out */
{
    int i;
    for (i = 0; i < G.npset; ) {
        if (G.s.pieces[G.pset[i]].removed) { G.inset[G.pset[i]] = 0; G.pset[i] = G.pset[--G.npset]; }
        else i++;
    }
    G.psel = G.npset ? G.pset[0] : -1;
}

/* what's picked: 1 a prop, 2 pieces, 0 nothing */
static int obj_ok(void)
{
    if (G.sel >= 0 && G.sel < G.s.nprop && !G.s.props[G.sel].removed) return 1;
    if (G.npset > 0) return 2;
    return 0;
}

static void obj_box(float lo[3], float hi[3])
{
    int q, i, j;
    if (obj_ok() == 1) { ed_box(G.sel, lo, hi); return; }
    for (q = 0; q < 3; q++) { lo[q] = 1e30f; hi[q] = -1e30f; }
    for (j = 0; j < G.npset; j++) {
        const JSPiece *pc = &G.s.pieces[G.pset[j]];
        for (i = 0; i < pc->nv; i++)
            for (q = 0; q < 3; q++) {
                float v = G.s.p[(size_t)pc->v[i] * 3 + q];
                if (v < lo[q]) lo[q] = v;
                if (v > hi[q]) hi[q] = v;
            }
    }
}

static void obj_get(float pos[3], float *yaw)
{
    int k;
    if (obj_ok() == 1) {
        for (k = 0; k < 3; k++) pos[k] = G.s.props[G.sel].r[9 + k];
        *yaw = ed_heading(G.sel);
    } else if (obj_ok() == 2) {                 /* the pieces' middle, as they are now; the first one's turn */
        float lo[3], hi[3];
        obj_box(lo, hi);
        for (k = 0; k < 3; k++) pos[k] = (lo[k] + hi[k]) * 0.5f;
        *yaw = G.s.pieces[G.pset[0]].yaw;
    } else { pos[0] = pos[1] = pos[2] = 0; *yaw = 0; }
}

static void obj_set(const float pos[3], float yaw)
{
    int k, j;
    if (obj_ok() == 1) {
        float h = ed_heading(G.sel);
        for (k = 0; k < 3; k++) G.s.props[G.sel].r[9 + k] = pos[k];
        if (yaw != h) ed_turn(G.sel, yaw - h);
        else ed_changed(G.sel);
    } else if (obj_ok() == 2) {
        float cur[3], cy, d[3], a, c, sn;
        pset_claim();                           /* m29b: before the first move */
        obj_get(cur, &cy);
        for (k = 0; k < 3; k++) d[k] = pos[k] - cur[k];
        a = (yaw - cy) * 3.14159265f / 180.0f; c = cosf(a); sn = sinf(a);
        for (j = 0; j < G.npset; j++) {
            JSPiece *pc = &G.s.pieces[G.pset[j]];
            if (yaw != cy) {                    /* turned about the pieces' middle: t' = Ra (pv + t - W) + W - pv */
                float x = pc->pv[0] + pc->t3[0] - cur[0], z = pc->pv[2] + pc->t3[2] - cur[2];
                pc->t3[0] = x * c + z * sn + cur[0] - pc->pv[0];
                pc->t3[2] = -x * sn + z * c + cur[2] - pc->pv[2];
                pc->yaw = fmodf(pc->yaw + (yaw - cy), 360.0f);
            }
            for (k = 0; k < 3; k++) pc->t3[k] += d[k];
            piece_changed(G.pset[j]);
        }
    }
}

static void obj_turn(float deg)
{
    float p[3], y;
    obj_get(p, &y);
    obj_set(p, y + deg);
}

static void obj_delete(void)
{
    int j;
    if (obj_ok() == 1) { ed_delete(G.sel); return; }
    if (obj_ok() == 2) {
        ed_snap();
        pset_claim();                           /* m29b: what's inside them goes too */
        for (j = 0; j < G.npset; j++) {
            G.s.pieces[G.pset[j]].removed = 1;
            piece_changed(G.pset[j]);
        }
        pset_clear();
        G.grab = 0;
    }
}

static void piece_box_now(int k, float lo[3], float hi[3])
{
    const JSPiece *pc = &G.s.pieces[k];
    int i, q;
    for (q = 0; q < 3; q++) { lo[q] = 1e30f; hi[q] = -1e30f; }
    for (i = 0; i < pc->nv; i++)
        for (q = 0; q < 3; q++) {
            float v = G.s.p[(size_t)pc->v[i] * 3 + q];
            if (v < lo[q]) lo[q] = v;
            if (v > hi[q]) hi[q] = v;
        }
}

/* the parts touching the picked pieces (at most four times as big as all of
 * them together: the ground and the big walls stay out); pressed again, the
 * next ring */
static int obj_add_touching(void)
{
    float lo[3], hi[3], vol;
    int k, q, j, n = 0, *add;
    if (obj_ok() != 2) return 0;
    obj_box(lo, hi);
    vol = (hi[0] - lo[0] + 1) * (hi[1] - lo[1] + 1) * (hi[2] - lo[2] + 1);
    add = (int *)malloc(sizeof(int) * (size_t)(G.s.npiece + 1));
    if (!add) return 0;
    for (k = 0; k < G.s.npiece; k++) {
        float plo[3], phi[3];
        if (G.inset[k] || G.s.pieces[k].removed) continue;
        if (!G.shadow && G.s.pieces[k].nt && G.s.tkind[G.s.pieces[k].t[0]] == JST_T_SHADOW) continue;   /* shadows only when shown */
        piece_box_now(k, plo, phi);
        for (q = 0; q < 3; q++) if (phi[q] < lo[q] - 1.0f || plo[q] > hi[q] + 1.0f) break;
        if (q < 3) continue;
        if ((phi[0] - plo[0] + 1) * (phi[1] - plo[1] + 1) * (phi[2] - plo[2] + 1) > vol * 4.0f) continue;
        for (j = 0; j < G.npset; j++) {          /* touching one of them, not only the whole box */
            float slo[3], shi[3];
            piece_box_now(G.pset[j], slo, shi);
            for (q = 0; q < 3; q++) if (phi[q] < slo[q] - 1.0f || plo[q] > shi[q] + 1.0f) break;
            if (q == 3) break;
        }
        if (j < G.npset) add[n++] = k;
    }
    for (j = 0; j < n; j++) pset_add(add[j]);
    free(add);
    pset_claim();
    G.need = 1;
    return n;
}

static void obj_add_inside(void)                /* the parts inside the picked pieces' box */
{
    float lo[3], hi[3];
    int k, q, n = 0;
    if (obj_ok() != 2) return;
    obj_box(lo, hi);
    for (k = 0; k < G.s.npiece; k++) {
        const JSPiece *pc = &G.s.pieces[k];
        float plo[3], phi[3];
        int i;
        if (G.inset[k] || pc->removed) continue;
        for (q = 0; q < 3; q++) { plo[q] = 1e30f; phi[q] = -1e30f; }
        for (i = 0; i < pc->nv; i++)
            for (q = 0; q < 3; q++) {
                float v = G.s.p[(size_t)pc->v[i] * 3 + q];
                if (v < plo[q]) plo[q] = v;
                if (v > phi[q]) phi[q] = v;
            }
        for (q = 0; q < 3; q++) if (plo[q] < lo[q] - 1.0f || phi[q] > hi[q] + 1.0f) break;
        if (q == 3) { pset_add(k); n++; }
    }
    pset_claim();
    G.need = 1;
}

static void obj_unpick(void) { G.sel = -1; pset_clear(); G.grab = 0; G.need = 1; }

static void obj_grab(void)
{
    if (!obj_ok() || G.grab) return;
    ed_snap();
    obj_get(G.grab_pos, &G.grab_yaw);
    G.grab = 1;
}

static void obj_ungrab(void)                    /* cancelled: back where it was */
{
    if (!G.grab) return;
    obj_set(G.grab_pos, G.grab_yaw);
    if (G.nundo) undo_free(&G.undo[--G.nundo]);
    G.grab = 0;
}

static const char *kind_name(int k)
{
    const JSPiece *pc = &G.s.pieces[k];
    const JSModel *md = &G.s.models[pc->model];
    int t = pc->nt ? pc->t[0] : -1;
    if (t >= 0 && G.s.tkind[t] == JST_T_SHADOW) return "shadow volume";
    return md->kind == 2 ? "see-through part" : "map piece";
}


/* ---- m29g: a collision model's head (box, rows, position) as it is now ---- */

static void head_turn_move(float h[22], float yaw, const float pv[3], const float t[3])
{
    float a = yaw * 3.14159265f / 180.0f, c = cosf(a), sn = sinf(a), dx, dz;
    int r;
    for (r = 0; r < 3; r++) {                   /* the rows turned */
        float x = h[6 + r * 4], z = h[6 + r * 4 + 2];
        h[6 + r * 4] = x * c + z * sn;
        h[6 + r * 4 + 2] = -x * sn + z * c;
    }
    dx = h[18] - pv[0]; dz = h[20] - pv[2];     /* the position turned about pv, then moved */
    h[18] = pv[0] + dx * c + dz * sn + t[0];
    h[19] += t[1];
    h[20] = pv[2] - dx * sn + dz * c + t[2];
}

/* collision model ci's head now: its start (as read, or where its copy began) turned and moved
 * as its piece is, its box round its corners as they are */
static void cur_head(int ci, float h[22])
{
    const JSCModel *cr = &G.s.cmodels[ci];
    int pk = G.s.cpiece ? G.s.cpiece[ci] : -1, q, r;
    float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
    if (ci < G.ncm0) memcpy(h, G.cm0[ci], 88);
    else memcpy(h, G.chbase[ci], 88);
    if (pk >= 0) head_turn_move(h, G.s.pieces[pk].yaw, G.s.pieces[pk].pv, G.s.pieces[pk].t3);
    for (q = 0; q < cr->nv; q++)
        for (r = 0; r < 3; r++) {
            float v = G.s.cp[(size_t)(cr->v0 + q) * 3 + r];
            if (v < lo[r]) lo[r] = v;
            if (v > hi[r]) hi[r] = v;
        }
    if (cr->nv) for (r = 0; r < 3; r++) { h[r] = lo[r]; h[3 + r] = hi[r]; }
}

static int root_cm(int ci)                      /* the collision model as read a copy comes from */
{
    while (ci >= G.ncm0 && G.s.cmodels[ci].src >= 0) ci = G.s.cmodels[ci].src;
    return ci;
}
static int root_rail(int r)
{
    while (r >= G.srail0 && G.s.rsrc && G.s.rsrc[r] >= 0) r = G.s.rsrc[r];
    return r;
}
/* m32: how many rails have each part: the materials (other: any after the three), 500 points, half-pipe edge */
enum { RC_OTHER = 3, RC_500, RC_PIPE, RC_N };
static int rails_count(int n[RC_N])         /* all of them: returned */
{
    int r, all = 0;
    memset(n, 0, sizeof(int) * RC_N);
    for (r = 0; r < G.s.nrail; r++) {
        uint32_t v = rail_flags(r);
        if (G.s.rn[r] < 2 || jst_rail_gone(&G.s, r)) continue;
        n[v >> 16 < 3 ? v >> 16 : RC_OTHER]++;
        if (v & RAIL_500) n[RC_500]++;
        if (v & RAIL_PIPE) n[RC_PIPE]++;
        all++;
    }
    return all;
}
/* a copy's vertex: the vertex as read it comes from */
static int root_vert(int v)
{
    int pk = G.s.vpiece[v];
    while (pk >= 0 && G.s.pieces[pk].src >= 0) {
        const JSPiece *pc = &G.s.pieces[pk];
        v = G.s.pieces[pc->src].v[v - pc->v[0]];
        pk = G.s.vpiece[v];
    }
    return v;
}
static int root_piece(int k)
{
    while (k >= 0 && G.s.pieces[k].src >= 0) k = G.s.pieces[k].src;
    return k;
}

/* the picked pieces copied, with their collision and rails, beside them */
static void obj_copy_pieces(void)
{
    int first, n0, ncm_before, j, k;
    float lo[3], hi[3], p[3], y;
    if (obj_ok() != 2) return;
    ed_snap();
    pset_claim();                               /* m29i: what goes with them is copied with them */
    n0 = G.s.npiece; ncm_before = G.s.ncmodel;
    first = jst_piece_copy(&G.s, G.pset, G.npset);
    if (first < 0) return;
    {                                           /* the viewer's buffers grow with it */
        float *vv = (float *)realloc(G.vv, sizeof(float) * 3 * (size_t)(G.s.nv + 1));
        uint8_t *in = (uint8_t *)realloc(G.inset, (size_t)G.s.npiece + 1);
        float *py = (float *)realloc(G.pyaw_saved, sizeof(float) * (size_t)(G.s.npiece + 1));
        int cg = cm_view_grow(ncm_before);
        if (vv) G.vv = vv;
        if (in) { G.inset = in; memset(G.inset + n0, 0, (size_t)(G.s.npiece - n0) + 1); }
        if (py) { G.pyaw_saved = py; for (k = n0; k < G.s.npiece; k++) G.pyaw_saved[k] = 0; }
        if (!vv || cg || !in || !py) return;
    }
    pset_clear();
    for (k = first; k < G.s.npiece; k++) pset_add(k);
    obj_box(lo, hi);
    obj_get(p, &y);
    p[0] += (hi[0] - lo[0]) + 2.0f;             /* beside the first */
    obj_set(p, y);
    G.dirty = 1;
}

/* m34: a rail not as it was read: made here, edited, or its piece moved */
static int rail_touched(int r)
{
    return r >= G.srail0 || (G.s.rstate && G.s.rstate[r]) || (G.s.rpiece && G.s.rpiece[r] >= 0 && G.s.pieces[G.s.rpiece[r]].touched);
}

/* m38: collision model i's triangles of another surface than in the file as read */
static int surf_edited(int i)
{
    const JSCModel *cm = &G.s.cmodels[i];
    const int ri = root_cm(i);
    const JBytes *src;
    int j, n = 0;
    if (!G.tset0 || !G.s.ctsi || ri < 0 || ri >= G.ncm0) return 0;
    src = &G.ed.ts[G.tset0[ri]];
    for (j = cm->t0; j < cm->t0 + cm->nt; j++) {
        size_t e = (size_t)G.s.ctsi[j] * 8;
        if (e + 8 <= src->n && (src->p[e + 4] | src->p[e + 5] << 8) != G.s.csurf[j]) n++;
    }
    return n;
}

/* the pieces' edits into the .dat files (vertex positions, normals, the
 * spheres the game culls by) and the collision moved with them into G.ed;
 * the .dat files written by the saver. 0 done */
static int pieces_save(int *files, int *pieces_n, char *msg, size_t msgn)
{
    int m, any = 0, k, surfs = 0;
    uint8_t *buf[64] = { 0 };
    size_t bn[64] = { 0 };
    int dirtyf[64] = { 0 };
    *files = 0; *pieces_n = 0;
    for (k = 0; k < G.s.npiece; k++) if (G.s.pieces[k].touched) { any = 1; (*pieces_n)++; }
    for (k = 0; k < G.s.nrail; k++) if (rail_drawn(k) || (G.s.rstate && G.s.rstate[k])) any = 1;   /* m29j: rails drawn; m34: or edited */
    for (k = 0; k < G.s.ncmodel && !surfs; k++) surfs = surf_edited(k);   /* m38 */
    if (!any && !surfs && !G.surfsaved) return 0;
    surfs |= G.surfsaved;                       /* saved painted before: written again, painted or not */
    for (m = 0; m < G.s.nmodel; m++) {
        const JSModel *md = &G.s.models[m];
        uint8_t *b, *D, *base, *mh;
        uint32_t vo, vc, fvf, vs, io, ic, strip, go, gc, g, i;
        int mt = 0;
        if (md->dat < 0 || md->dat >= 64) continue;
        for (k = 0; k < G.s.npiece && !mt; k++) if (G.s.pieces[k].model == m && G.s.pieces[k].touched && G.s.pieces[k].src < 0) mt = 1;
        if (!mt) continue;
        if (!buf[md->dat]) {
            char p[2048];
            pjoin(p, G.dir, G.s.datfile[md->dat]);
            buf[md->dat] = (uint8_t *)read_file(p, &bn[md->dat]);
            if (!buf[md->dat]) { snprintf(msg, msgn, "Couldn't read %s.", G.s.datfile[md->dat]); goto fail; }
        }
        b = buf[md->dat];
        if (md->doff + 0x90 > bn[md->dat]) continue;
        D = b + md->doff; base = D + 0x10;
#define U32(x) ((uint32_t)(x)[0] | (uint32_t)(x)[1] << 8 | (uint32_t)(x)[2] << 16 | (uint32_t)(x)[3] << 24)
        mh = base + U32(D + 0x10);
        vo = U32(mh); vc = U32(mh + 4); fvf = U32(mh + 8); vs = U32(mh + 12);
        io = U32(mh + 16); ic = U32(mh + 20); strip = U32(mh + 24);
        go = U32(D + 0x80); gc = U32(D + 0x84);
        if ((int)vc != md->nv) continue;           /* not as read: leave it */
        for (i = 0; i < vc; i++) {
            int gv = md->v0 + (int)i, pk = G.s.vpiece[gv];
            uint8_t *v = base + vo + (size_t)i * vs;
            float pos[3];
            if (pk < 0 || !G.s.pieces[pk].touched) continue;
            if (G.s.pieces[pk].removed) {          /* gone: every corner at one point, nothing to see */
                for (k = 0; k < 3; k++) pos[k] = G.s.pieces[pk].c[k];
            } else memcpy(pos, G.s.p + (size_t)gv * 3, 12);
            memcpy(v, pos, 12);
            if (fvf & 0x10) {                      /* its normal turned as much as it was since the last save */
                float a = (G.s.pieces[pk].yaw - G.pyaw_saved[pk]) * 3.14159265f / 180.0f, n[3];
                memcpy(n, v + 12, 12);
                if (a != 0) {
                    float c = cosf(a), sn = sinf(a), x = n[0], z = n[2];
                    n[0] = x * c + z * sn; n[2] = -x * sn + z * c;
                    memcpy(v + 12, n, 12);
                }
            }
        }
        /* the spheres: each group's that has a piece changed, and the model's */
        for (g = 0; g < gc; g++) {
            uint8_t *e = base + go + (size_t)g * 32;
            uint32_t cnt = U32(e), first = U32(e + 4), so = U32(e + 28), n = strip ? cnt + 2 : cnt * 3, q;
            float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f }, c[3], r2 = 0;
            int touched = 0;
            if ((size_t)(io + (first + n) * 2) > (size_t)(bn[md->dat] - (size_t)(base - b))) continue;
            for (q = 0; q < n; q++) {
                uint32_t vi = (uint32_t)base[io + (first + q) * 2] | (uint32_t)base[io + (first + q) * 2 + 1] << 8;
                int pk;
                const float *pp;
                if (vi >= vc) continue;
                pk = G.s.vpiece[md->v0 + (int)vi];
                if (pk >= 0 && G.s.pieces[pk].touched) touched = 1;
                if (pk >= 0 && G.s.pieces[pk].removed) continue;
                pp = G.s.p + (size_t)(md->v0 + (int)vi) * 3;
                for (k = 0; k < 3; k++) { if (pp[k] < lo[k]) lo[k] = pp[k]; if (pp[k] > hi[k]) hi[k] = pp[k]; }
            }
            if (!touched || lo[0] > hi[0]) continue;
            for (k = 0; k < 3; k++) c[k] = (lo[k] + hi[k]) * 0.5f;
            for (q = 0; q < n; q++) {
                uint32_t vi = (uint32_t)base[io + (first + q) * 2] | (uint32_t)base[io + (first + q) * 2 + 1] << 8;
                const float *pp;
                float d2;
                if (vi >= vc) continue;
                pp = G.s.p + (size_t)(md->v0 + (int)vi) * 3;
                d2 = (pp[0] - c[0]) * (pp[0] - c[0]) + (pp[1] - c[1]) * (pp[1] - c[1]) + (pp[2] - c[2]) * (pp[2] - c[2]);
                if (d2 > r2) r2 = d2;
            }
            {
                float sp[4] = { c[0], c[1], c[2], sqrtf(r2) * 1.001f + 0.01f };
                if (so + 16 <= (uint32_t)(bn[md->dat] - (size_t)(base - b))) memcpy(base + so, sp, 16);
            }
        }
        {
            float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f }, c[3], r2 = 0, sp[4];
            for (i = 0; i < vc; i++) {
                const float *pp = G.s.p + (size_t)(md->v0 + (int)i) * 3;
                for (k = 0; k < 3; k++) { if (pp[k] < lo[k]) lo[k] = pp[k]; if (pp[k] > hi[k]) hi[k] = pp[k]; }
            }
            for (k = 0; k < 3; k++) c[k] = (lo[k] + hi[k]) * 0.5f;
            for (i = 0; i < vc; i++) {
                const float *pp = G.s.p + (size_t)(md->v0 + (int)i) * 3;
                float d2 = (pp[0] - c[0]) * (pp[0] - c[0]) + (pp[1] - c[1]) * (pp[1] - c[1]) + (pp[2] - c[2]) * (pp[2] - c[2]);
                if (d2 > r2) r2 = d2;
            }
            sp[0] = c[0]; sp[1] = c[1]; sp[2] = c[2]; sp[3] = sqrtf(r2) * 1.001f + 0.01f;
            memcpy(D + 0x20, sp, 16);
        }
#undef U32
        dirtyf[md->dat] = 1;
    }
    /* the collision moved with them, made again from the models as read each time (m29g: copies
     * added to their source's area); a moved one's triangles get their corner notes again (m29d) */
    if ((*pieces_n || surfs) && G.cm0 && G.vset0 && G.cafirst0 && G.tset0) {
        int empty = -1, i, a, nn = 0, cap = G.s.ncmodel + 16;
        float (*cur)[22] = (float (*)[22])malloc(sizeof(float) * 22 * (size_t)(G.s.ncmodel + 1));
        int *ctset = (int *)malloc(sizeof(int) * (size_t)(G.s.ncmodel + 1)), *keep = (int *)calloc((size_t)G.s.ncmodel + 1, sizeof(int));
        JCModel *ncm = (JCModel *)malloc(sizeof(JCModel) * (size_t)cap);
        if (!cur || !ctset || !keep || !ncm) { free(cur); free(ctset); free(keep); free(ncm); goto rails; }
        for (i = 0; i < G.ed.nts; i++) if (!G.ed.ts[i].n) empty = i;
        for (i = 0; i < G.s.ncmodel; i++) {
            int pk = G.s.cpiece ? G.s.cpiece[i] : -1, ri = root_cm(i);
            const JSPiece *pc = pk >= 0 ? &G.s.pieces[pk] : NULL;
            int moved = i >= G.ncm0 || (pc && pc->touched && (pc->yaw != 0 || pc->t3[0] != 0 || pc->t3[1] != 0 || pc->t3[2] != 0));
            keep[i] = i < G.ncm0 || !(pc && pc->removed);
            if (i < G.ncm0 && !moved && !G.s.cmodels[i].part) memcpy(cur[i], G.cm0[i], 88);   /* m38: exactly as read */
            else cur_head(i, cur[i]);
            ctset[i] = G.tset0[ri];
            if (pc && pc->removed) {                    /* gone: no triangles left to stand on */
                if (empty < 0) {
                    JBytes *nt = (JBytes *)realloc(G.ed.ts, sizeof(JBytes) * (size_t)(G.ed.nts + 1));
                    if (nt) { G.ed.ts = nt; nt[G.ed.nts].p = (uint8_t *)malloc(1); nt[G.ed.nts].n = 0; empty = G.ed.nts++; }
                }
                if (empty >= 0) ctset[i] = empty;
            } else if ((moved || G.s.cmodels[i].part || surf_edited(i)) && G.tset_own && G.s.ctsi) {
                /* m29d: each triangle notes which corner is lowest and highest on each axis, from its
                 * world place (bits 16..27 of its second word: min x, max x, min y, max y, min z,
                 * max z, two bits each, the first corner on a tie). The game builds the triangle's box
                 * from it, so a moved or turned model's own copy of its triangles gets them again */
                /* m29i: its own set holds its triangles (by their places in the set as read): all
                 * of them, or what's left after a split, or what was split off */
                int own = G.tset_own[i];
                const JSCModel *cmi = &G.s.cmodels[i];
                const JBytes *src = &G.ed.ts[G.tset0[ri]], *vsb = &G.ed.vs[G.vset0[ri]];
                if (own < 0) {
                    JBytes *nt = (JBytes *)realloc(G.ed.ts, sizeof(JBytes) * (size_t)(G.ed.nts + 1));
                    if (nt) {
                        G.ed.ts = nt;
                        nt[G.ed.nts].n = 0;
                        nt[G.ed.nts].p = (uint8_t *)malloc(1);
                        if (nt[G.ed.nts].p) own = G.tset_own[i] = G.ed.nts++;
                    }
                }
                if (own >= 0) {
                    JBytes *tb = &G.ed.ts[own];
                    const float *head = cur[i];
                    size_t t, nv, tn = 0;
                    uint8_t *np = (uint8_t *)realloc(tb->p, (size_t)cmi->nt * 8 + 1);
                    int j3;
                    if (!np) continue;
                    tb->p = np;
                    src = &G.ed.ts[G.tset0[ri]];
                    vsb = &G.ed.vs[G.vset0[ri]];
                    nv = vsb->n / 16;
                    for (j3 = 0; j3 < cmi->nt; j3++) {
                        size_t e = (size_t)G.s.ctsi[cmi->t0 + j3] * 8;
                        if (e + 8 > src->n) continue;
                        memcpy(tb->p + tn, src->p + e, 8);
                        tb->p[tn + 4] = (uint8_t)G.s.csurf[cmi->t0 + j3]; tb->p[tn + 5] = (uint8_t)(G.s.csurf[cmi->t0 + j3] >> 8);   /* m38 */
                        tn += 8;
                    }
                    tb->n = tn;
                    ctset[i] = own;
                    for (t = 0; moved && t + 8 <= tb->n; t += 8) {
                        uint32_t w0 = tb->p[t] | tb->p[t + 1] << 8 | tb->p[t + 2] << 16 | (uint32_t)tb->p[t + 3] << 24;
                        uint32_t w1 = tb->p[t + 4] | tb->p[t + 5] << 8 | tb->p[t + 6] << 16 | (uint32_t)tb->p[t + 7] << 24;
                        float wv[3][3];
                        int cn, ax, bits = 0;
                        for (cn = 0; cn < 3; cn++) {
                            uint32_t vi = (w0 >> (10 * cn)) & 1023u;
                            float lv[3];
                            if (vi >= nv) break;
                            memcpy(lv, vsb->p + vi * 16, 12);
                            for (ax = 0; ax < 3; ax++)   /* world = position + x row0 + y row1 + z row2 */
                                wv[cn][ax] = (float)((double)head[18 + ax] + (double)lv[0] * head[6 + ax]
                                                     + (double)lv[1] * head[10 + ax] + (double)lv[2] * head[14 + ax]);
                        }
                        if (cn < 3) continue;
                        for (ax = 0; ax < 3; ax++) {
                            int mn = 0, mx = 0;
                            for (cn = 1; cn < 3; cn++) {
                                if (wv[cn][ax] < wv[mn][ax]) mn = cn;
                                if (wv[cn][ax] > wv[mx][ax]) mx = cn;
                            }
                            bits |= mn << (4 * ax) | mx << (4 * ax + 2);
                        }
                        w1 = (w1 & ~(0xFFFu << 16)) | (uint32_t)bits << 16;
                        tb->p[t + 4] = (uint8_t)w1; tb->p[t + 5] = (uint8_t)(w1 >> 8);
                        tb->p[t + 6] = (uint8_t)(w1 >> 16); tb->p[t + 7] = (uint8_t)(w1 >> 24);
                    }
                }
            }
        }
        /* each area: its models as read, then the copies of models in it */
        for (a = 0; a < G.ed.nca; a++) {
            float bx[6];
            int jj, r;
            G.ed.ca[a].first = nn;
            memcpy(bx, G.cabox0[a], 24);
            for (i = 0; i < G.s.ncmodel; i++) {
                int ri = root_cm(i);
                if (i < G.ncm0 ? !(i >= G.cafirst0[a] && i < G.cafirst0[a] + G.cacount0[a]) : (!keep[i] || G.s.cmodels[ri].area != a)) continue;
                if (i >= G.ncm0 && a != G.s.cmodels[i].area) continue;
                if (nn == cap) break;
                memcpy(ncm[nn].head, cur[i], 88);
                ncm[nn].vset = G.vset0[ri]; ncm[nn].tset = ctset[i];
                memcpy(ncm[nn].tail, G.tail0[ri], 8);
                nn++;
            }
            G.ed.ca[a].count = nn - G.ed.ca[a].first;
            for (jj = G.ed.ca[a].first; jj < nn; jj++) {   /* the area's box grown round its models as they are now */
                float hb[6];
                memcpy(hb, ncm[jj].head, 24);
                for (r = 0; r < 3; r++) { if (hb[r] < bx[r]) bx[r] = hb[r]; if (hb[3 + r] > bx[3 + r]) bx[3 + r] = hb[3 + r]; }
            }
            memcpy(G.ed.ca[a].box, bx, 24);
        }
        free(G.ed.cm);
        G.ed.cm = ncm;
        G.ed.ncm = nn;
        free(cur); free(ctset); free(keep);
    }
rails:
    /* the rails moved with them; a removed piece's rails taken out of the lists that find them */
    if (G.rmap && G.list0) {
        int r, i, j, q;
        int *rfile = (int *)malloc(sizeof(int) * (size_t)(G.s.nrail + 1));   /* each rail's number in G.ed (-1) */
        if (!rfile) goto fail;
        for (r = 0; r < G.s.nrail; r++) rfile[r] = r < G.srail0 ? G.rmap[r] : -1;
        for (r = G.nrail0; r < G.ed.nrail; r++) free(G.ed.rail[r].pts.p);   /* m29g: copies made again below */
        if (G.ed.nrail > G.nrail0) G.ed.nrail = G.nrail0;
        for (r = G.srail0; r < G.s.nrail; r++) {        /* m29g: copied and drawn rails, after the rails as read */
            JRail *nr;
            if (jst_rail_gone(&G.s, r) || (!rail_drawn(r) && rfile[root_rail(r)] < 0)) continue;
            nr = (JRail *)realloc(G.ed.rail, sizeof(JRail) * (size_t)(G.ed.nrail + 1));
            if (!nr) break;
            G.ed.rail = nr;
            memset(&nr[G.ed.nrail], 0, sizeof *nr);
            rfile[r] = G.ed.nrail++;
        }
        for (r = 0; r < G.s.nrail; r++) {        /* the changed ones: points, flags, box */
            const float *pp = G.s.rp + (size_t)G.s.rs[r] * 3, *nn = G.s.rnrm + (size_t)G.s.rs[r] * 3;
            float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
            uint32_t fl = rail_flags(r);
            JRail *jr;
            if (rfile[r] < 0 || !rail_touched(r)) continue;
            jr = &G.ed.rail[rfile[r]];
            if (!jr->pts.p || jr->pts.n != (size_t)G.s.rn[r] * 24) {
                uint8_t *np = (uint8_t *)realloc(jr->pts.p, (size_t)G.s.rn[r] * 24);
                if (!np) { free(rfile); goto fail; }
                jr->pts.p = np; jr->pts.n = (size_t)G.s.rn[r] * 24;
            }
            for (i = 0; i < G.s.rn[r]; i++, pp += 3, nn += 3) {
                memcpy(jr->pts.p + (size_t)i * 24, pp, 12);
                memcpy(jr->pts.p + (size_t)i * 24 + 12, nn, 12);
                for (q = 0; q < 3; q++) { if (pp[q] < lo[q]) lo[q] = pp[q]; if (pp[q] > hi[q]) hi[q] = pp[q]; }
            }
            for (i = 0; i < 4; i++) jr->rest[i] = (uint8_t)(fl >> (8 * i));
            memcpy(jr->rest + 4, lo, 12);           /* its box, after its flags */
            memcpy(jr->rest + 16, hi, 12);
        }
        /* m29b: the 1024 slots are a grid of 128-unit squares (x, z; wrapping every 32): a rail is
         * listed in every square its box (a unit wider) covers, which is how the game finds what to
         * grind (moved rails couldn't be ground). The slots are made again: as read, less the
         * rails that changed, plus those (not removed) in the squares where they are now */
        {
            int *chg = (int *)calloc((size_t)G.ed.nrail + 1, sizeof(int));   /* 1 changed, 2 removed */
            int **nl = (int **)calloc(1025, sizeof(int *)), *nn = (int *)calloc(1025, sizeof(int)), nlists = 0, sl;
            int *cap = (int *)calloc(1025, sizeof(int)), *tmp = (int *)malloc(sizeof(int) * (size_t)(G.ed.nrail + 1));
            if (chg && nl && nn && cap && tmp) {
                for (r = 0; r < G.s.nrail; r++)
                    if (rfile[r] >= 0 && rail_touched(r)) chg[rfile[r]] = jst_rail_gone(&G.s, r) ? 2 : 1;
                for (sl = 0; sl < 1024; sl++) {
                    int n = 0, l0 = G.slot0[sl], cx = sl & 31, cz = sl >> 5, a2, b2;
                    if (l0 >= 0) for (j = 0; j < G.nlist0[l0]; j++) if (!chg[G.list0[l0][j]]) tmp[n++] = G.list0[l0][j];
                    for (r = 0; r < G.ed.nrail; r++) {
                        float bx[6];
                        int x0, x1, z0, z1, xx, zz, in = 0;
                        if (chg[r] != 1) continue;
                        memcpy(bx, G.ed.rail[r].rest + 4, 24);
                        x0 = (int)floorf((bx[0] - 1.0f) / 128.0f); x1 = (int)floorf((bx[3] + 1.0f) / 128.0f);
                        z0 = (int)floorf((bx[2] - 1.0f) / 128.0f); z1 = (int)floorf((bx[5] + 1.0f) / 128.0f);
                        for (xx = x0; xx <= x1 && !in; xx++)
                            for (zz = z0; zz <= z1 && !in; zz++)
                                if ((xx & 31) == cx && (zz & 31) == cz) in = 1;
                        if (in) tmp[n++] = r;
                    }
                    for (a2 = 1; a2 < n; a2++)          /* in rail order, as the game's are */
                        for (b2 = a2; b2 > 0 && tmp[b2 - 1] > tmp[b2]; b2--) { int t = tmp[b2]; tmp[b2] = tmp[b2 - 1]; tmp[b2 - 1] = t; }
                    if (!n) { G.ed.slot[sl] = -1; continue; }
                    /* m29f: every slot its own list, never shared with another slot's, as in the game's
                     * files: the game turns the offsets in a list into addresses where they lie when it
                     * loads, so a shared list was turned twice and its rails lost (grinds that
                     * only started from one end, or stopped midway, after any change) */
                    j = nlists;
                    {
                        nl[j] = (int *)malloc(sizeof(int) * (size_t)n);
                        if (!nl[j]) continue;
                        memcpy(nl[j], tmp, sizeof(int) * (size_t)n);
                        nn[j] = n;
                        nlists++;
                    }
                    G.ed.slot[sl] = j;
                }
                for (j = 0; j < G.ed.nlists; j++) free(G.ed.list[j]);
                free(G.ed.list); free(G.ed.nlist);
                G.ed.list = nl; G.ed.nlist = nn; G.ed.nlists = nlists;
                nl = NULL; nn = NULL;
            }
            free(chg); free(nl); free(nn); free(cap); free(tmp);
        }
        free(rfile);
    }
    /* m29g: copies of map pieces: for each stage model they come from, one new stage model (a block
     * at the end of the .dat holding the stage's last model, the next model number, placed in its
     * source's area, the .bin's model count one more) */
    if (G.newid && G.lastdat >= 0 && G.lastdat < 64 && G.ed_ok) {
#define RD32(x) ((uint32_t)(x)[0] | (uint32_t)(x)[1] << 8 | (uint32_t)(x)[2] << 16 | (uint32_t)(x)[3] << 24)
#define WR32(x, v) do { uint32_t v_ = (uint32_t)(v); (x)[0] = (uint8_t)v_; (x)[1] = (uint8_t)(v_ >> 8); (x)[2] = (uint8_t)(v_ >> 16); (x)[3] = (uint8_t)(v_ >> 24); } while (0)
        for (m = 0; m < G.s.nmodel; m++) {
            const JSModel *md = &G.s.models[m];
            int has = 0, anyc = 0, q, gi, nvn = 0, ntri = 0, *vmap = NULL, *vlist = NULL, *gcount = NULL, id;
            uint32_t i;
            uint8_t *sb, *D, *sbase, *mh, *blk, *nd;
            uint32_t vo, vc, fvf, vs, mh7, goff, gc, nmat, ntex, msize, mrel, grel, srel, vrel, irel, dsize, bsize;
            int ngu = 0, *gused = NULL;
            uint16_t *ib = NULL;
            size_t boff, off;
            for (k = 0; k < G.s.npiece; k++)
                if (G.s.pieces[k].src >= 0 && G.s.pieces[k].model == m) { anyc = 1; if (!G.s.pieces[k].removed) has = 1; }
            if (!anyc || (!has && G.newid[m] < 0)) continue;
            if (md->dat < 0 || md->dat >= 64) continue;
            for (q = 0; q < 2; q++) {                   /* the source's file and the one the new model goes in */
                int fi = q ? G.lastdat : md->dat;
                if (!buf[fi]) {
                    char pth[2048];
                    pjoin(pth, G.dir, G.s.datfile[fi]);
                    buf[fi] = (uint8_t *)read_file(pth, &bn[fi]);
                    if (!buf[fi]) { snprintf(msg, msgn, "Couldn't read %s.", G.s.datfile[fi]); goto fail; }
                }
            }
            sb = buf[md->dat];
            if (md->boff + 20 > bn[md->dat] || md->doff + 0x90 > bn[md->dat]) continue;
            ntex = RD32(sb + md->boff + 16);
            D = sb + md->doff; sbase = D + 0x10;
            mh = sbase + RD32(D + 0x10);
            vo = RD32(mh); vc = RD32(mh + 4); fvf = RD32(mh + 8); vs = RD32(mh + 12); mh7 = RD32(mh + 28);
            goff = RD32(D + 0x80); gc = RD32(D + 0x84); nmat = RD32(D + 0x7C);
            if (!gc || gc > 4096 || nmat > 64 || (int)vc != md->nv) continue;
            vmap = (int *)malloc(sizeof(int) * (size_t)(G.s.nv + 1));
            vlist = (int *)malloc(sizeof(int) * (size_t)(G.s.nv + 1));
            gcount = (int *)calloc(gc, sizeof(int));
            gused = (int *)malloc(sizeof(int) * gc);
            if (!vmap || !vlist || !gcount || !gused) { free(vmap); free(vlist); free(gcount); free(gused); continue; }
            for (k = 0; k < G.s.nv; k++) vmap[k] = -1;
            /* the triangles, by the group they come from */
            for (k = 0; k < G.s.npiece; k++) {
                const JSPiece *pc = &G.s.pieces[k];
                if (pc->src < 0 || pc->model != m || pc->removed) continue;
                for (i = 0; i < (uint32_t)pc->nt; i++) {
                    int t = pc->t[i], g2 = G.s.tgroup ? G.s.tgroup[t] : -1;
                    if (g2 < 0 || (uint32_t)g2 >= gc) continue;
                    gcount[g2]++;
                    ntri++;
                }
            }
            for (gi = 0; gi < (int)gc; gi++) if (gcount[gi]) gused[ngu++] = gi;
            ib = (uint16_t *)malloc(sizeof(uint16_t) * (size_t)(ntri * 3 + 2));
            if (!ib) { free(vmap); free(vlist); free(gcount); free(gused); continue; }
            /* the new model's parts, laid out as the game's: header, materials, mesh header, groups,
             * spheres, vertices, indices (a list, not a strip) */
            mrel = 0x80 + 20 * nmat;
            grel = mrel + 32;
            srel = grel + 32 * (uint32_t)ngu;
            {
                int ti = 0;
                for (gi = 0; gi < ngu; gi++)
                    for (k = 0; k < G.s.npiece; k++) {
                        const JSPiece *pc = &G.s.pieces[k];
                        if (pc->src < 0 || pc->model != m || pc->removed) continue;
                        for (i = 0; i < (uint32_t)pc->nt; i++) {
                            int t = pc->t[i], c3;
                            if (!G.s.tgroup || G.s.tgroup[t] != gused[gi]) continue;
                            for (c3 = 0; c3 < 3; c3++) {
                                int v = (int)G.s.ix[(size_t)t * 3 + c3];
                                if (vmap[v] < 0) { vmap[v] = nvn; vlist[nvn++] = v; }
                                ib[ti * 3 + c3] = (uint16_t)vmap[v];
                            }
                            ti++;
                        }
                    }
            }
            vrel = srel + 16 * (uint32_t)ngu;
            irel = vrel + (uint32_t)nvn * vs;
            dsize = (irel + 0x10 + (uint32_t)ntri * 6 + 3) & ~3u;
            bsize = 20 + 4 * ntex + dsize;
            blk = (uint8_t *)calloc(1, bsize);
            if (!blk || nvn > 65535) { free(blk); free(ib); free(vmap); free(vlist); free(gcount); free(gused); continue; }
            id = G.newid[m] >= 0 ? G.newid[m] : G.nmod0 + G.nnew;
            WR32(blk, 1); WR32(blk + 4, id); WR32(blk + 8, dsize); WR32(blk + 12, md->kind); WR32(blk + 16, ntex);
            memcpy(blk + 20, sb + md->boff + 20, 4 * ntex);
            nd = blk + 20 + 4 * ntex;
            memcpy(nd, D, 0x90);
            memcpy(nd + 0x90, D + 0x90, 20 * nmat);
            WR32(nd + 0x10, mrel);
            WR32(nd + 0x80, grel);
            WR32(nd + 0x84, ngu);
            {
                uint8_t *nmh = nd + 0x10 + mrel;
                WR32(nmh, vrel); WR32(nmh + 4, nvn); WR32(nmh + 8, fvf); WR32(nmh + 12, vs);
                WR32(nmh + 16, irel); WR32(nmh + 20, ntri * 3); WR32(nmh + 24, 0); WR32(nmh + 28, mh7);
            }
            for (i = 0; i < (uint32_t)nvn; i++) {     /* each corner: as read, at its place now, its normal turned */
                int v = vlist[i], rv = root_vert(v), pk = G.s.vpiece[v], rp = root_piece(pk);
                uint8_t *dv = nd + 0x10 + vrel + i * vs;
                memcpy(dv, sbase + vo + (size_t)(rv - md->v0) * vs, vs);
                memcpy(dv, G.s.p + (size_t)v * 3, 12);
                if ((fvf & 0x10) && pk >= 0 && rp >= 0) {
                    float a2 = (G.s.pieces[pk].yaw + G.s.pieces[pk].yaw_base - G.s.pieces[rp].yaw) * 3.14159265f / 180.0f, nrm[3];
                    if (a2 != 0) {
                        float c = cosf(a2), sn = sinf(a2), x;
                        memcpy(nrm, dv + 12, 12);
                        x = nrm[0];
                        nrm[0] = x * c + nrm[2] * sn; nrm[2] = -x * sn + nrm[2] * c;
                        memcpy(dv + 12, nrm, 12);
                    }
                }
            }
            memcpy(nd + 0x10 + irel, ib, (size_t)ntri * 6);
            {                                           /* groups and their spheres; the model's */
                int first = 0;
                float mlo[3] = { 1e30f, 1e30f, 1e30f }, mhi[3] = { -1e30f, -1e30f, -1e30f }, mr2 = 0, mc[3];
                for (gi = 0; gi < ngu; gi++) {
                    uint8_t *ge = nd + 0x10 + grel + 32 * gi;
                    float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f }, cc[3], r2 = 0, sp[4];
                    int z;
                    memcpy(ge, sbase + goff + 32 * gused[gi], 32);
                    WR32(ge, gcount[gused[gi]]); WR32(ge + 4, first * 3); WR32(ge + 28, srel + 16 * gi);
                    for (z = first * 3; z < (first + gcount[gused[gi]]) * 3; z++) {
                        const float *pp = G.s.p + (size_t)vlist[ib[z]] * 3;
                        for (q = 0; q < 3; q++) { if (pp[q] < lo[q]) lo[q] = pp[q]; if (pp[q] > hi[q]) hi[q] = pp[q]; }
                    }
                    for (q = 0; q < 3; q++) cc[q] = (lo[q] + hi[q]) * 0.5f;
                    for (z = first * 3; z < (first + gcount[gused[gi]]) * 3; z++) {
                        const float *pp = G.s.p + (size_t)vlist[ib[z]] * 3;
                        float d2 = (pp[0] - cc[0]) * (pp[0] - cc[0]) + (pp[1] - cc[1]) * (pp[1] - cc[1]) + (pp[2] - cc[2]) * (pp[2] - cc[2]);
                        if (d2 > r2) r2 = d2;
                    }
                    sp[0] = cc[0]; sp[1] = cc[1]; sp[2] = cc[2]; sp[3] = sqrtf(r2) * 1.001f + 0.01f;
                    memcpy(nd + 0x10 + srel + 16 * gi, sp, 16);
                    for (q = 0; q < 3; q++) { if (lo[q] < mlo[q]) mlo[q] = lo[q]; if (hi[q] > mhi[q]) mhi[q] = hi[q]; }
                    first += gcount[gused[gi]];
                }
                for (q = 0; q < 3; q++) mc[q] = (mlo[q] + mhi[q]) * 0.5f;
                for (i = 0; i < (uint32_t)nvn; i++) {
                    const float *pp = G.s.p + (size_t)vlist[i] * 3;
                    float d2 = (pp[0] - mc[0]) * (pp[0] - mc[0]) + (pp[1] - mc[1]) * (pp[1] - mc[1]) + (pp[2] - mc[2]) * (pp[2] - mc[2]);
                    if (d2 > mr2) mr2 = d2;
                }
                {
                    float sp[4] = { mc[0], mc[1], mc[2], sqrtf(mr2) * 1.001f + 0.01f };
                    if (!nvn) sp[0] = sp[1] = sp[2] = sp[3] = 0;
                    memcpy(nd + 0x20, sp, 16);
                }
            }
            /* into the last models' .dat: its earlier version out, this one after the file's last model,
             * before its textures (m29h: copies saved after the textures never showed in the
             * game, which reads a file's models up to the first block that isn't one) */
            {
                uint8_t *tb = buf[G.lastdat];
                size_t tn = bn[G.lastdat], end = 0, cut0 = 0, cut1 = 0;
                int found = 0;
                off = 0;
                while (off + 8 <= tn) {
                    uint32_t t = RD32(tb + off);
                    size_t e2;
                    if (t == 1) { if (off + 20 > tn) break; e2 = off + 20 + (size_t)RD32(tb + off + 16) * 4 + RD32(tb + off + 8); }
                    else if (t == 0) e2 = off + 8 + RD32(tb + off + 4);
                    else e2 = off + 4 + (size_t)t;
                    if (e2 <= off || e2 > tn) break;
                    if (t == 1 && (int)RD32(tb + off + 4) == id) { cut0 = off; cut1 = e2; }
                    if (t != 1 && !found) { end = off; found = 1; }   /* m29h: the models come first, then the textures */
                    off = e2;
                }
                if (!found) end = off;
                if (cut1 > cut0) {
                    memmove(tb + cut0, tb + cut1, tn - cut1);
                    tn -= cut1 - cut0;
                    end -= cut1 - cut0;
                }
                tb = (uint8_t *)realloc(tb, tn + bsize);
                if (!tb) { free(blk); free(ib); free(vmap); free(vlist); free(gcount); free(gused); snprintf(msg, msgn, "Out of memory."); goto fail; }
                memmove(tb + end + bsize, tb + end, tn - end);
                memcpy(tb + end, blk, bsize);
                buf[G.lastdat] = tb;
                bn[G.lastdat] = tn + bsize;
                dirtyf[G.lastdat] = 1;
            }
            if (G.newid[m] < 0) {                       /* a new model: its placement, beside its source's */
                int a2;
                G.newid[m] = id;
                G.nnew++;
                for (a2 = 0; a2 < G.ed.nva; a2++) {
                    size_t e, ne = G.ed.pl[a2].n / 80;
                    for (e = 0; e < ne; e++)
                        if ((int)RD32(G.ed.pl[a2].p + e * 80 + 64) == md->id) break;
                    if (e < ne) {
                        uint8_t *np = (uint8_t *)realloc(G.ed.pl[a2].p, G.ed.pl[a2].n + 80);
                        if (np) {
                            memcpy(np + G.ed.pl[a2].n, np + e * 80, 80);
                            WR32(np + G.ed.pl[a2].n + 64, id);
                            G.ed.pl[a2].p = np;
                            G.ed.pl[a2].n += 80;
                        }
                        break;
                    }
                }
                WR32(G.ed.head + 24, G.nmod0 + G.nnew);
            }
            free(blk); free(ib); free(vmap); free(vlist); free(gcount); free(gused);
        }
#undef RD32
#undef WR32
    }
    for (k = 0; k < 64; k++)
        if (dirtyf[k]) {
            if (s_saver(G.s.datfile[k], buf[k], bn[k], s_saver_u)) { snprintf(msg, msgn, "Couldn't write %s.", G.s.datfile[k]); goto fail; }
            (*files)++;
        }
    for (k = 0; k < G.s.npiece; k++) G.pyaw_saved[k] = G.s.pieces[k].yaw;
    if (surfs) G.surfsaved = 1;
    for (k = 0; k < 64; k++) free(buf[k]);
    return 0;
fail:
    for (k = 0; k < 64; k++) free(buf[k]);
    return -1;
}

/* the edits into the .bin's placements, written by the saver; 0 done */
static int ed_save(char *msg, size_t msgn)
{
    int a, k, moved = 0, removed = 0, added = 0;
    uint8_t *w;
    size_t wn = 0;
    JBytes *npl;
    int *newe, dfiles = 0, npc = 0;
    if (!G.ed_ok || !s_saver) { snprintf(msg, msgn, "This stage's .bin couldn't be read in its parts: can't save."); return -1; }
    if (pieces_save(&dfiles, &npc, msg, msgn)) return -1;   /* m29: the map's pieces first (their collision goes in G.ed) */
    npl = (JBytes *)calloc((size_t)G.ed.nva + 1, sizeof(JBytes));
    newe = (int *)malloc(sizeof(int) * (size_t)(G.s.nprop + 1));
    if (!npl || !newe) { free(npl); free(newe); return -1; }
    for (k = 0; k < G.s.nprop; k++) newe[k] = -2;
    for (a = 0; a < G.ed.nva; a++) {
        size_t ne = G.ed.pl[a].n / 80, j;
        uint8_t *o = (uint8_t *)malloc((ne + (size_t)G.s.nprop) * 80 + 80);
        size_t on = 0;
        if (!o) { for (k = 0; k < a; k++) free(npl[k].p); free(npl); free(newe); return -1; }
        for (j = 0; j < ne; j++) {
            const uint8_t *e = G.ed.pl[a].p + j * 80;
            int pk = -1;
            for (k = 0; k < G.s.nprop; k++)
                if (G.s.props[k].area == a && G.s.props[k].entry == (int)j) { pk = k; break; }
            if (pk < 0) { memcpy(o + on, e, 80); on += 80; continue; }   /* a stage model's, as it was */
            if (G.s.props[pk].removed) { removed++; continue; }
            newe[pk] = (int)(on / 80);
            memcpy(o + on, e, 80);
            for (k = 0; k < 3; k++) memcpy(o + on + 16 * k, &G.s.props[pk].r[k * 3], 12);
            memcpy(o + on + 48, &G.s.props[pk].r[9], 12);
            if (memcmp(o + on, e, 80)) moved++;
            on += 80;
        }
        for (k = 0; k < G.s.nprop; k++) {          /* copies made here, at the end of their area's list */
            JSProp *pp = &G.s.props[k];
            int q;
            if (pp->area != a || pp->entry >= 0 || pp->removed) continue;
            newe[k] = (int)(on / 80);
            memcpy(o + on, pp->bytes, 80);
            for (q = 0; q < 3; q++) memcpy(o + on + 16 * q, &pp->r[q * 3], 12);
            memcpy(o + on + 48, &pp->r[9], 12);
            on += 80;
            added++;
        }
        npl[a].p = o;
        npl[a].n = on;
    }
    {
        JBytes *old = G.ed.pl;
        G.ed.pl = npl;
        w = jsb_write(&G.ed, 0, &wn);
        if (!w || s_saver(G.s.binfile, w, wn, s_saver_u)) {
            G.ed.pl = old;
            for (a = 0; a < G.ed.nva; a++) free(npl[a].p);
            free(npl);
            free(w);
            free(newe);
            snprintf(msg, msgn, "Couldn't write %s.", G.s.binfile);
            return -1;
        }
        for (a = 0; a < G.ed.nva; a++) free(old[a].p);
        free(old);
        free(w);
    }
    /* the props' entries as now written (a deleted one has none: -2; undone, it's added as a copy) */
    for (k = 0; k < G.s.nprop; k++) G.s.props[k].entry = newe[k];
    free(newe);
    if (npc)
        snprintf(msg, msgn, "%s saved: %d map piece%s changed (%d .dat file%s); props: %d moved, %d deleted, %d copied. The originals are in mod_backups.",
                 G.s.name, npc, npc == 1 ? "" : "s", dfiles, dfiles == 1 ? "" : "s", moved, removed, added);
    else
        snprintf(msg, msgn, "%s saved: %d prop%s moved, %d deleted, %d copied (the original in mod_backups).",
                 G.s.binfile, moved, moved == 1 ? "" : "s", removed, added);
    {                                           /* m34: the rails, since the stage was opened */
        int made = 0, edited = 0, gone = 0;
        size_t l = strlen(msg);
        for (k = 0; k < G.s.nrail; k++) {
            int st = G.s.rstate ? G.s.rstate[k] : 0, dr = rail_drawn(k);
            if (st & JST_RAIL_DELETED) gone += k < G.srail0;
            else if (dr) made++;
            else if (st) edited++;
        }
        if (made + edited + gone && l < msgn) snprintf(msg + l, msgn - l, " Rails: %d drawn, %d edited, %d deleted.", made, edited, gone);
        l = strlen(msg);
        made = 0;                               /* m38: and the surfaces */
        for (k = 0; k < G.s.ncmodel; k++) made += surf_edited(k);
        if (made && l < msgn) snprintf(msg + l, msgn - l, " Surfaces: %d faces painted.", made);
    }
    G.dirty = 0;
    return 0;
}

/* ---- m42: the stage's graffiti (jgraf.h): shown, picked, removed ---- */

/* the mission shown, in G.graf.mis: -1 one without graffiti */
static int graf_mis(void)
{
    int i;
    if (G.mis_sel < 0 || G.mis_sel >= G.nmis) return -1;
    for (i = 0; i < G.graf.nmis; i++) if (G.graf.mis[i].no == G.misno[G.mis_sel]) return i;
    return -1;
}

static void graf_refresh(void)                  /* the mission shown, or its graffiti, changed */
{
    int i, m = graf_mis();
    uint8_t *nh = (uint8_t *)realloc(G.ghere, (size_t)G.graf.ntag + 1);
    if (!nh) return;
    G.ghere = nh;
    for (G.nunused = i = 0; i < G.graf.ntag; i++) {
        G.ghere[i] = (uint8_t)(m >= 0 ? jg_use(&G.graf, m, i) : JG_NOT);
        if (!G.ghere[i] && m >= 0 && jg_elsewhere(&G.graf, m, i)) G.ghere[i] = JG_UNUSED;      /* m67: taken out of this one */
        if (G.ghere[i] == JG_UNUSED) { G.nunused++; if (!G.gunused && i != G.gsel) G.ghere[i] = JG_NOT; }      /* the picked one stays, to be put back */
    }
    if (G.gsel >= 0 && G.gsel < G.graf.ntag && !G.ghere[G.gsel])    /* m46: moved, or its move undone: still the one picked */
        for (i = 0; i < G.graf.ntag; i++) if (G.ghere[i] && jg_same(&G.graf, i, G.gsel)) { G.gsel = i; break; }
    if (G.gsel >= G.graf.ntag || (G.gsel >= 0 && !G.ghere[G.gsel])) G.gsel = -1;
    G.gkept = G.gsel >= 0 && G.ghere[G.gsel] == JG_UNUSED ? G.gsel : -1;
    G.need = 1;
}

static int graf_count(int type, int use)        /* in the mission shown: of a size, or all (-1), and so used */
{
    int i, n = 0;
    for (i = 0; G.ghere && i < G.graf.ntag; i++) n += G.ghere[i] == use && (type < 0 || G.graf.tag[i].type == type);
    return n;
}

static void mis_pick(int k)                     /* mission k of the stage's shown */
{
    if (k < 0 || k >= G.nmis) return;
    if (G.ggrab) graf_ungrab();
    if (G.cgrab) can_ungrab();
    if (G.ugrab) soul_ungrab();
    if (G.qgrab) spot_ungrab();
    if (G.tgrab) thing_ungrab();
    if (G.zgrab) zone_ungrab();
    G.csel = G.cnew = G.usel = G.qsel = G.tsel = G.zsel = -1;
    G.mis_sel = k;
    graf_refresh();                             /* m67: the graffiti picked stays so, if it's one of the stage's there too */
}

/* the stage's missions read and shown: the first time with what's most used */
static void mis_show(void)
{
    static int once;
    G.showmis = 1;
    if (!once) { once = 1; G.showgraf = G.showmarks = G.showexit = G.showname = G.showpick = G.showsoul = 1; }
    if (!G.mis_done) {
        int i, k = 0;
        mis_load();
        for (i = 0; i < G.nmis; i++)            /* the first with graffiti: Shibuya Terminal's own first is the title screen */
            if (G.graf.nset && G.misno[i] == G.graf.mis[G.graf.set[0]].no) { k = i; break; }
        mis_pick(k);
    }
    G.need = 1;
}

static void tool_set(int k);
int s3d_set_mission(int no, int only)
{
    int i;
    if (!G.open) return -1;
    mis_show();
    if (only) { G.mistab = 1; tool_set(ED_GRAF); }
    for (i = 0; i < G.nmis; i++) if (G.misno[i] == no) { mis_pick(i); return 0; }
    return -1;
}

/* the one under the mouse: its paint, or its arrow within 10 pixels; -1 none */
static int graf_at(float mx, float my)
{
    int i, best = -1;
    float bd = 100, x, y;
    if (!graf_on()) return -1;
    if (G.hover >> 28 == ID_GRAF) return (int)(G.hover & 0x0FFFFFFFu);
    for (i = 0; i < G.graf.ntag; i++) {
        const JTag *t = &G.graf.tag[i];
        float d, f[3], r[3], u[3], c[3];
        int px, py;
        if (!G.ghere[i] || ed_screen(t->p, &x, &y)) continue;
        d = (x - mx) * (x - mx) + (y - my) * (y - my);
        if (d >= bd) continue;
        basis(f, r, u);                         /* not one behind a wall */
        to_cam(t->p, 1, c, f, r, u);
        px = (int)(x * (float)G.rw / (float)G.tw); py = (int)(y * (float)G.rh / (float)G.th);
        if (px < 0 || py < 0 || px >= G.rw || py >= G.rh || 1.0f / c[2] < G.zb[(size_t)py * G.rw + px] * 0.97f) continue;
        bd = d; best = i;
    }
    return best;
}

/* ---- m65: opened from Stages, a change is made in all of the stage's missions that have the same thing; from Missions, in the one shown ---- */

static int in_all(void) { return !G.mistab; }

static const char *in_which(int n)              /* where a change is, for the status line */
{
    static char o[64];
    if (n > 1) snprintf(o, sizeof o, "in %d missions", n);
    else snprintf(o, sizeof o, in_all() ? "in mission %04d: no other has it" : "in mission %04d only", G.misno[G.mis_sel]);
    return o;
}

static void way_follow(void);
/* what's changed since the last undo's state, in the other missions too: how many have it now */
static int spread(void)
{
    const struct Undo *u;
    int n = 1, k;
    if (!in_all() || !G.nundo) return 1;
    way_follow();                               /* a way out's spawns and camera, first */
    u = &G.undo[G.nundo - 1];
    if (u->cans && (k = jcan_spread(&G.cans, G.mis_sel, u->cans)) > n) n = k;
    if (u->souls && (k = jsoul_spread(&G.souls, G.mis_sel, u->souls)) > n) n = k;
    if (u->things && (k = jthing_spread(&G.things, G.mis_sel, u->things)) > n) n = k;
    if (u->spots && (k = jspot_spread(&G.spots, G.mis_sel, u->spots)) > n) n = k;
    if (u->zones && (k = jzone_spread(&G.zones, G.mis_sel, u->zones)) > n) n = k;
    return n;
}

/* out of the mission shown, or of every one that has it */
static void graf_remove(int i, char *msg, size_t msgn)
{
    const int all = in_all();
    struct Undo *u;
    int no, n, m = all ? -1 : graf_mis();
    if (G.gnew) { graf_ungrab(); return; }      /* m50: not put yet: not added */
    if ((m < 0 && !all) || i < 0 || i >= G.graf.ntag || !G.ghere || !G.ghere[i]) return;
    if ((no = jg_needed(&G.graf, m, i)) >= 0) {
        snprintf(msg, msgn, "Can't remove it: mission %04d (%s) waits for graffiti to be sprayed, and needs at least one left.", no, jp_mission_name(no));
        return;
    }
    u = undo_new();
    u->graf = jg_state(&G.graf);
    if (!u->graf) return;
    G.nundo++;
    n = jg_here(&G.graf, -1, i);
    jg_remove(&G.graf, m, i);
    graf_refresh();
    G.ggrab = 0;
    if (all) snprintf(msg, msgn, "Removed from %s. Save to keep it.", n == 1 ? "the one mission that had it" : "every mission that had it");
    else if (n > 1) snprintf(msg, msgn, "Removed from mission %04d only: %d other%s still ha%s it. Save to keep it.", G.misno[G.mis_sel], n - 1, n == 2 ? "" : "s", n == 2 ? "s" : "ve");
    else snprintf(msg, msgn, "Removed from mission %04d. Save to keep it.", G.misno[G.mis_sel]);
    G.gdirty = 1; G.leave_ask = 0;
}

/* a second one like the picked one, in its place in the mission shown, to be moved from where G.gfrom is. 0 done */
static int graf_begin(char *msg, size_t msgn)
{
    struct Undo *u;
    int to, m = graf_mis();
    if (!graf_on() || G.ggrab || m < 0 || G.gsel < 0 || G.gsel >= G.graf.ntag || !G.ghere[G.gsel]) return -1;
    if (!jg_here(&G.graf, m, G.gsel)) { snprintf(msg, msgn, "It isn't in mission %04d: tick it first, or choose a mission that has it.", G.misno[G.mis_sel]); return -1; }     /* m67 */
    if (jg_spot(&G.graf, G.gsel, &G.gspot)) {
        snprintf(msg, msgn, "Can't move it: its paint isn't in the mission's .dat file, or that file is missing.");
        return -1;
    }
    u = undo_new();
    u->graf = jg_state(&G.graf);
    if (!u->graf) return -1;
    to = jg_copy(&G.graf, G.gsel);
    if (to < 0) { undo_free(u); memset(u, 0, sizeof *u); return -1; }
    G.nundo++;
    if (!G.graf.tag[to].placed) G.graf.tag[to].found = 1;
    G.gfrom = G.gsel;
    jg_put(&G.graf, m, to);
    G.gsel = to;
    graf_refresh();
    return 0;
}

static void graf_changed(const char *what, char *msg, size_t msgn)
{
    if (in_all()) {
        jg_put(&G.graf, -1, G.gsel);
        if (G.gnew || jg_here(&G.graf, -1, G.gsel) == 1) jg_add_all(&G.graf, graf_mis(), G.gsel);     /* m66: one added in this mission alone, too */
    }
    snprintf(msg, msgn, "%s %s. Save to keep it.", what, in_which(in_all() ? jg_here(&G.graf, -1, G.gsel) : 1));
    G.gdirty = 1; G.leave_ask = 0;
}

static void graf_grab(char *msg, size_t msgn)
{
    if (graf_begin(msg, msgn)) return;
    G.ggrab = 1;                                /* 2 once it was put somewhere */
    G.groll = 0;
}

static void graf_ungrab(void)                   /* back where it was */
{
    struct Undo *u = &G.undo[G.nundo - 1];
    if (!G.ggrab) return;
    G.ggrab = 0;
    jg_set_state(&G.graf, u->graf);
    undo_free(u);
    G.nundo--;
    jg_drop_last(&G.graf);
    G.gsel = G.gfrom;
    if (G.gnew) { jg_drop_last(&G.graf); G.gsel = -1; G.gnew = 0; }     /* m50: not added */
    graf_refresh();
}

static void graf_drop(char *msg, size_t msgn)
{
    if (G.ggrab == 1) { graf_ungrab(); return; }
    if (!G.ggrab) return;
    G.ggrab = 0;
    graf_changed(G.gnew ? "Added" : "Moved", msg, msgn);
    G.gnew = 0;
    G.need = 1;
}

/* it goes to the surface under the mouse, facing as it does */
static void graf_follow(float mx, float my)
{
    const float *v[3];
    float at[3], d[3], e1[3], e2[3], n[3], fwd[3], r[3], u[3], l;
    JGSpot s;
    int k;
    if (G.hover >> 28 == ID_PROP || surf_hit(mx, my, at, v, d)) return;     /* m47: not on props: they can be knocked over */
    for (k = 0; k < 3; k++) { e1[k] = v[1][k] - v[0][k]; e2[k] = v[2][k] - v[0][k]; }
    n[0] = e1[1] * e2[2] - e1[2] * e2[1]; n[1] = e1[2] * e2[0] - e1[0] * e2[2]; n[2] = e1[0] * e2[1] - e1[1] * e2[0];
    l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (l < 1e-9f) return;
    if (n[0] * d[0] + n[1] * d[1] + n[2] * d[2] > 0) l = -l;    /* the side seen */
    for (k = 0; k < 3; k++) n[k] /= l;
    basis(fwd, r, u);
    if (jg_lay(&G.graf, G.gfrom, at, n, fwd, G.groll, &s) || !memcmp(&s, &G.gspot, sizeof s)) return;
    jg_place(&G.graf, G.gsel, G.gfrom, &s, &G.s);
    if (!G.graf.tag[G.gsel].cut && G.graf.tag[G.gsel].type < 5) {       /* m50: nothing to paint there: where it was before */
        jg_place(&G.graf, G.gsel, G.gfrom, &G.gspot, &G.s);
        return;
    }
    G.gspot = s;
    G.ggrab = 2;
    G.need = 1;
}

/* where it is: turned, or slid along the surface toward its top */
static void graf_nudge(float deg, float up, char *msg, size_t msgn)
{
    int k;
    if (G.ggrab) { G.groll += deg; return; }
    if (graf_begin(msg, msgn)) return;
    jg_spot_turn(&G.gspot, deg);
    for (k = 0; k < 3; k++) G.gspot.at[k] += up * G.gspot.up[k];
    jg_place(&G.graf, G.gsel, G.gfrom, &G.gspot, &G.s);
    graf_changed("Moved", msg, msgn);
}

static void can_new(int type, char *msg, size_t msgn);
/* m50: a new one of a size, on the mouse till it's put somewhere, in the mission shown */
static void graf_new(int type, char *msg, size_t msgn)
{
    struct Undo *u;
    const int m = graf_mis();
    int from, to, list = 0;
    if (G.ggrab) graf_ungrab();
    if (G.cnew >= 0) can_new(-1, msg, msgn);
    if (!graf_on()) return;
    if (m < 0) { snprintf(msg, msgn, "This mission has no graffiti of its own: none can be added."); return; }
    u = undo_new();
    u->graf = jg_state(&G.graf);
    if (!u->graf) return;
    from = jg_new(&G.graf, m, type, &list);
    to = from >= 0 ? jg_copy(&G.graf, from) : -1;
    if (to < 0 || jg_add(&G.graf, m, list, to)) {
        if (to >= 0) jg_drop_last(&G.graf);
        if (from >= 0) jg_drop_last(&G.graf);
        undo_free(u);
        memset(u, 0, sizeof *u);
        snprintf(msg, msgn, "%s", from == -1 ? "Nothing can be sprayed in this mission: pick another to add graffiti."
                 : from == -2 ? "This stage is full: the game's save has room for 77 graffiti in each."
                 : from == -3 ? "The paint of this mission's graffiti couldn't be read (its .dat file): none can be added." : "Out of memory.");
        return;
    }
    G.nundo++;
    rail_pick(-1); G.sel = -1; pset_clear();
    G.gfrom = from;
    G.gsel = to;
    G.gspot = G.graf.tag[from].spot;
    G.groll = 0;
    G.gnew = G.ggrab = 1;
    graf_refresh();
    snprintf(msg, msgn, "Click a wall to put it there. Right click or Esc cancels.");
}

/* m67: the picked one in the mission shown, or out of it; the others keep it as they have it */
static void graf_have(int on, char *msg, size_t msgn)
{
    const int m = graf_mis();
    struct Undo *u;
    int no;
    if (G.ggrab || G.gsel < 0 || m < 0) return;
    if (!on && (no = jg_needed(&G.graf, m, G.gsel)) >= 0) {
        snprintf(msg, msgn, "Mission %04d waits for graffiti to be sprayed, and needs this one: put another in it first.", no);
        return;
    }
    if (on && jg_spot(&G.graf, G.gsel, &G.gspot)) { snprintf(msg, msgn, "Its paint couldn't be read (the missions' .dat files): it can't be put here."); return; }
    u = undo_new();
    if (!(u->graf = jg_state(&G.graf))) return;
    G.nundo++;
    if (jg_have(&G.graf, m, G.gsel, on)) {
        undo_free(u); memset(u, 0, sizeof *u); G.nundo--;
        snprintf(msg, msgn, "It can't be put in mission %04d.", G.misno[G.mis_sel]);
        return;
    }
    graf_refresh();
    snprintf(msg, msgn, on ? "It's in mission %04d now. Save to keep it." : "It's out of mission %04d; the others keep theirs. Save to keep it.", G.misno[G.mis_sel]);
    G.gdirty = 1; G.leave_ask = 0;
}

/* m66: the picked one put in the stage's other missions, those it was added without or removed from */
static void graf_everywhere(char *msg, size_t msgn)
{
    struct Undo *u;
    int n;
    if (G.ggrab || G.gsel < 0 || graf_mis() < 0) return;
    if (jg_spot(&G.graf, G.gsel, &G.gspot)) { snprintf(msg, msgn, "Its paint isn't in the mission's .dat file, or that file is missing."); return; }
    u = undo_new();
    if (!(u->graf = jg_state(&G.graf))) return;
    G.nundo++;
    n = jg_add_all(&G.graf, graf_mis(), G.gsel);
    snprintf(msg, msgn, "Added to %d more mission%s. Save to keep it.", n, n == 1 ? "" : "s");
    G.gdirty = 1; G.leave_ask = 0;
}

/* m49: the picked one made another size, where it is */
static void graf_size(int type, char *msg, size_t msgn)
{
    char what[24];
    int was;
    if (G.gnew) { graf_new(type, msg, msgn); return; }
    graf_drop(msg, msgn);
    if (G.gsel < 0 || G.graf.tag[G.gsel].type == type || graf_begin(msg, msgn)) return;
    was = jg_was(&G.graf, graf_mis(), G.gsel);
    if (jg_resize(&G.graf, G.gsel, G.gfrom, type, was, &G.s)) {
        G.ggrab = 1;
        graf_ungrab();
        snprintf(msg, msgn, "It can't be size %s here: there's no wall to put it on.", jg_type[type]);
        return;
    }
    graf_refresh();
    snprintf(what, sizeof what, "Now size %s", jg_type[type]);
    graf_changed(what, msg, msgn);
}

/* ---- m51: the mission's cans (jcans.h): picked, moved, added, removed ---- */

static JCMission *cans_here(void) { return cans_on() ? &G.cans.mis[G.mis_sel] : NULL; }

/* how far the mouse is from an upright thing from p, `high` up, squared, in pixels; -1 off the screen or behind a wall */
static float post_dist(const float p[3], float high, float mx, float my)
{
    const float mid[3] = { p[0], p[1] + high / 2, p[2] }, top[3] = { p[0], p[1] + high, p[2] };
    float x, y, x1, y1, x0, y0, w, c[3], f[3], r[3], u[3];
    int px, py;
    if (ed_screen(mid, &x, &y) || ed_screen(p, &x0, &y0) || ed_screen(top, &x1, &y1)) return -1;
    w = (x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0);
    w = w > 0 ? ((mx - x0) * (x1 - x0) + (my - y0) * (y1 - y0)) / w : 0;
    w = w < 0 ? 0 : w > 1 ? 1 : w;
    x0 += w * (x1 - x0) - mx; y0 += w * (y1 - y0) - my;
    basis(f, r, u);
    to_cam(mid, 1, c, f, r, u);
    px = (int)(x * (float)G.rw / (float)G.tw); py = (int)(y * (float)G.rh / (float)G.th);
    if (px < 0 || py < 0 || px >= G.rw || py >= G.rh || 1.0f / c[2] < G.zb[(size_t)py * G.rw + px] * 0.97f) return -1;
    return x0 * x0 + y0 * y0;
}

/* the can whose post is under the mouse, within 12 pixels, not behind a wall; -1 none */
static int can_at(float mx, float my)
{
    const JCMission *m = cans_here();
    float bd = 144, d;
    int i, best = -1;
    for (i = 0; m && i < m->n; i++)
        if ((d = post_dist(m->can[i].p, 8, mx, my)) >= 0 && d < bd) { bd = d; best = i; }
    return best;
}

static int can_snap(void)                       /* the cans as they are, before a change: 0, or -1 no memory */
{
    struct Undo *u = undo_new();
    if (!(u->cans = jcan_state(&G.cans))) return -1;
    G.nundo++;
    return 0;
}

static void cans_changed(const char *what, char *msg, size_t msgn)
{
    snprintf(msg, msgn, "%s %s. Save to keep it.", what, in_which(spread()));
    G.gdirty = 1; G.leave_ask = 0; G.need = 1;
}

static void can_pick(int i)                     /* -1: none; it alone */
{
    G.csel = i;
    G.need = 1;
    if (i < 0) return;
    G.sel = -1; pset_clear(); rail_pick(-1); G.gsel = G.usel = G.qsel = G.tsel = G.zsel = -1;
}

/* where a can goes for a point on a surface: `up` over the ground, or as far from a wall */
static int s_on_wall;                           /* what can_place found last */
static int can_place(float mx, float my, float up, float out[3])
{
    const float *v[3];
    float at[3], d[3], e1[3], e2[3], n[3], l;
    int k;
    if (surf_hit(mx, my, at, v, d)) return -1;
    for (k = 0; k < 3; k++) { e1[k] = v[1][k] - v[0][k]; e2[k] = v[2][k] - v[0][k]; }
    n[0] = e1[1] * e2[2] - e1[2] * e2[1]; n[1] = e1[2] * e2[0] - e1[0] * e2[2]; n[2] = e1[0] * e2[1] - e1[1] * e2[0];
    l = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (l < 1e-9f) return -1;
    if (n[0] * d[0] + n[1] * d[1] + n[2] * d[2] > 0) l = -l;
    for (k = 0; k < 3; k++) n[k] /= l;
    s_on_wall = n[1] <= 0.5f;
    if (!s_on_wall) { memcpy(out, at, 12); out[1] += up; }
    else for (k = 0; k < 3; k++) out[k] = at[k] + CAN_UP * n[k];
    return 0;
}

/* m52: a can's height over the ground under it: 0, or -1 none there */
static int can_height(const float p[3], float *h)
{
    const float at[3] = { p[0], p[1] + 0.1f, p[2] };    /* one lying on it too */
    float y;
    if (jg_ground(&G.s, at, 1000, &y)) return -1;
    *h = fmaxf(p[1] - y, 0);
    return 0;
}

static void can_grab(void)
{
    const JCMission *m = cans_here();
    if (!m || G.csel < 0 || G.csel >= m->n || G.cgrab || can_snap()) return;
    G.cgrab = 1;
    if (can_height(m->can[G.csel].p, &G.cfrom)) G.cfrom = CAN_UP;      /* it keeps its height */
}

static void can_ungrab(void)                    /* back where it was */
{
    if (!G.cgrab) return;
    G.cgrab = 0;
    if (G.nundo && G.undo[G.nundo - 1].cans) { jcan_set_state(&G.cans, G.undo[G.nundo - 1].cans); undo_free(&G.undo[--G.nundo]); }
    G.need = 1;
}

static void can_drop(char *msg, size_t msgn)
{
    if (G.cgrab == 1) { can_ungrab(); return; }
    if (!G.cgrab) return;
    G.cgrab = 0;
    cans_changed("Moved", msg, msgn);
}

/* the picked one, or the next to be added, goes along the surfaces under the mouse */
static void can_follow(float mx, float my)
{
    JCMission *m = cans_here();
    float p[3];
    int ok;
    if (!m) { can_ungrab(); G.cnew = -1; return; }
    ok = !can_place(mx, my, G.cgrab ? G.cfrom : G.cup, p);
    if (G.cgrab) {
        if (!ok || !memcmp(p, m->can[G.csel].p, 12)) return;
        memcpy(m->can[G.csel].p, p, 12);
        G.cgrab = 2;
    } else {
        if (ok == G.cok && (!ok || !memcmp(p, G.cghost, 12))) return;
        G.cok = ok;
        if (ok) memcpy(G.cghost, p, 12);
    }
    G.need = 1;
}

/* the picked one changed: moved by (dx, dy, dz), made another type (-1: as it is), or removed */
static void can_edit(const float d[3], int type, int del, char *msg, size_t msgn)
{
    JCMission *m = cans_here();
    int k;
    if (!m || G.csel < 0 || G.csel >= m->n) return;
    can_drop(msg, msgn);
    if ((type >= 0 && type == m->can[G.csel].type) || can_snap()) return;
    if (del) { jcan_del(&G.cans, G.mis_sel, G.csel); G.csel = -1; }
    else {
        for (k = 0; k < 3; k++) if (d) m->can[G.csel].p[k] += d[k];
        if (type >= 0) m->can[G.csel].type = type;
    }
    cans_changed(del ? "Removed" : type >= 0 ? "Changed" : "Moved", msg, msgn);
}

/* m52: a thing's height as a number: what's on the mouse (held: it goes there with it), or where p is. Its change for p; *first: the
 * first of a run of changes to `who`, which are one undo */
static int run_first(int who)
{
    static Uint64 typed;
    static int of = -1, undos;
    const int first = of != who || undos != G.nundo || !G.nundo || SDL_GetTicks64() - typed > 700;
    of = who; undos = G.nundo + (first && G.nundo < 64); typed = SDL_GetTicks64();
    return first;
}

static float height_field(struct nk_context *ctx, float *held, const float p[3], int who, int *first)
{
    float h, h0;
    int ground = 1;
    if (held) h = *held;
    else if (can_height(p, &h)) { h = p[1]; ground = 0; }      /* none under it: where it is */
    h0 = h;
    nk_property_float(ctx, ground ? "#Height:" : "#Y:", ground ? 0 : -100000.0f, &h, 100000.0f, 1.0f, 0.25f);
    if (h == h0) return 0;
    if (held) { *held = h; return 0; }
    *first = run_first(who);
    return h - h0;
}

static void can_height_edit(struct nk_context *ctx, char *msg, size_t msgn)
{
    JCMission *m = cans_here();
    float *held = G.cnew >= 0 ? &G.cup : G.cgrab ? &G.cfrom : NULL, d;
    int first = 0;
    if (!m || (!held && (G.csel < 0 || G.csel >= m->n))) { nk_label(ctx, "", NK_TEXT_LEFT); return; }
    d = height_field(ctx, held, held ? NULL : m->can[G.csel].p, G.csel, &first);
    if (d == 0 || (first && can_snap())) return;
    m->can[G.csel].p[1] += d;
    cans_changed("Moved", msg, msgn);
}

static void can_new(int type, char *msg, size_t msgn)   /* start adding them (-1: stop) */
{
    if (G.cgrab) can_ungrab();
    if (G.ggrab) graf_ungrab();
    if (G.ugrab) soul_ungrab();
    if (G.qgrab) spot_ungrab();
    if (G.tgrab) thing_ungrab();
    if (G.zgrab) zone_ungrab();
    if (type >= 0 && (!cans_on() || jcan_list(&G.cans, G.mis_sel) < 0)) {
        snprintf(msg, msgn, "This mission puts out no cans: none can be added.");
        type = -1;
    }
    if (type >= 0) { can_pick(-1); G.gsel = G.usel = G.qsel = G.tsel = G.zsel = -1; G.sel = -1; pset_clear(); rail_pick(-1); }
    G.cnew = type;
    G.cok = 0;
    G.need = 1;
}

static void can_put(char *msg, size_t msgn)             /* one added where the next goes */
{
    if (!G.cok || can_snap()) return;
    if (jcan_add(&G.cans, G.mis_sel, jcan_list(&G.cans, G.mis_sel), G.cghost, G.cnew) >= 0) cans_changed("Added", msg, msgn);
}

/* ---- m54: the mission's graffiti souls (jsouls.h): picked and moved, with their cameras ---- */

static JSl *soul_here(void) { return souls_on() && G.usel >= 0 && G.usel < G.souls.mis[G.mis_sel].n ? &G.souls.mis[G.mis_sel].s[G.usel] : NULL; }

static int soul_at(float mx, float my)          /* the one under the mouse, within 12 pixels, not behind a wall; -1 none */
{
    const JSMis *m = souls_on() ? &G.souls.mis[G.mis_sel] : NULL;
    float bd = 144, d;
    int i, best = -1;
    for (i = 0; m && i < m->n; i++) {
        const float low[3] = { m->s[i].p[0], m->s[i].p[1] - 6, m->s[i].p[2] };
        if ((d = post_dist(low, 12, mx, my)) >= 0 && d < bd) { bd = d; best = i; }
    }
    return best;
}

static void soul_pick(int i)                    /* -1: none; it alone */
{
    G.usel = i;
    G.need = 1;
    if (i < 0) return;
    G.sel = -1; pset_clear(); rail_pick(-1); G.gsel = G.csel = G.qsel = G.tsel = G.zsel = -1;
}

static int soul_snap(void)                      /* the souls as they are, before a change: 0, or -1 no memory */
{
    struct Undo *u = undo_new();
    if (!(u->souls = jsoul_state(&G.souls))) return -1;
    G.nundo++;
    return 0;
}

static void soul_changed(const char *what, char *msg, size_t msgn)
{
    snprintf(msg, msgn, "%s %s. Save to keep it.%s", what, in_which(spread()),
             jsoul_seen(soul_here(), &G.s) ? "" : " A wall is in its camera's way: move the camera or the soul.");
    G.gdirty = 1; G.leave_ask = 0; G.need = 1;
}

static void soul_grab(void)
{
    const JSl *so = soul_here();
    if (!so || G.ugrab || soul_snap()) return;
    G.ugrab = 1;
    G.ucam = 0;
    G.ufrom = *so;
    if (can_height(so->p, &G.uup)) G.uup = SOUL_UP;     /* it keeps its height */
}

static void soul_ungrab(void)                   /* back where it was */
{
    if (!G.ugrab) return;
    G.ugrab = 0;
    if (G.nundo && G.undo[G.nundo - 1].souls) { jsoul_set_state(&G.souls, G.undo[G.nundo - 1].souls); undo_free(&G.undo[--G.nundo]); }
    G.need = 1;
}

static void soul_drop(char *msg, size_t msgn)
{
    if (G.ugrab == 1) { soul_ungrab(); return; }
    if (!G.ugrab) return;
    G.ugrab = 0;
    soul_changed(G.ucam ? "Camera moved" : "Moved", msg, msgn);
}

/* m55: where its camera stops, on the mouse: level, at the height it's at */
static void soul_cam_grab(void)
{
    if (!soul_here() || G.ugrab || soul_snap()) return;
    G.ugrab = G.ucam = 1;
    G.need = 1;
}

/* is the mouse on that end of the yellow line */
static int soul_cam_at(float mx, float my)
{
    const JSl *so = soul_here();
    float x, y;
    return so && !ed_screen(so->cam[1], &x, &y) && (x - mx) * (x - mx) + (y - my) * (y - my) < 144;
}

static void soul_cam_put(const float end[3], char *msg, size_t msgn)     /* there in one go */
{
    if (!soul_here()) return;
    soul_drop(msg, msgn);
    if (soul_snap()) return;
    jsoul_aim(soul_here(), end);
    soul_changed("Camera moved", msg, msgn);
}

static void soul_follow(float mx, float my)     /* along the surfaces under the mouse */
{
    JSl *so = soul_here();
    float p[3];
    if (!so) { soul_ungrab(); return; }
    if (G.ucam) {
        if (ed_ray_y(mx, my, so->cam[1][1], p) || !memcmp(p, so->cam[1], 12)
            || hypotf(p[0] - so->p[0], p[2] - so->p[2]) > 1000) return;     /* the horizon: too far to mean it */
        jsoul_aim(so, p);
        G.ugrab = 2;
        G.need = 1;
        return;
    }
    if (can_place(mx, my, G.uup, p) || !memcmp(p, so->p, 12)) return;
    jsoul_place(so, &G.ufrom, p, &G.s);
    G.ugrab = 2;
    G.need = 1;
}

/* the picked one raised (with its camera), or its camera turned round it */
static void soul_edit(float up, float deg, char *msg, size_t msgn)
{
    JSl *so = soul_here();
    if (!so) return;
    soul_drop(msg, msgn);
    if (soul_snap()) return;
    if (deg != 0) jsoul_turn(so, deg);
    so->p[1] += up; so->cam[0][1] += up; so->cam[1][1] += up;
    soul_changed(deg != 0 ? "Camera turned" : "Moved", msg, msgn);
}

static void soul_look(void)                     /* the view where its camera stops, looking at it */
{
    const JSl *so = soul_here();
    float d[3];
    int k;
    if (!so) return;
    for (k = 0; k < 3; k++) d[k] = so->p[k] - so->cam[1][k];
    memcpy(G.pos, so->cam[1], 12);
    G.yaw = atan2f(d[0], d[2]);
    G.pitch = atan2f(d[1], sqrtf(d[0] * d[0] + d[2] * d[2]));
    G.need = 1;
}

/* ---- m56: the mission's spawns (jspawns.h): picked, moved and turned ---- */

/* the one under the mouse, within 12 pixels, not behind a wall; -1 none. *end: its place (0) or where it skates to (1) */
static int spot_at(float mx, float my, int *end)
{
    float bd = 144, d;
    int i, e, best = -1;
    if (G.mis_sel < 0 || G.mis_sel >= G.spots.nmis) return -1;
    for (i = 0; i < G.spots.mis[G.mis_sel].n; i++) {
        JSpot *s = &G.spots.mis[G.mis_sel].s[i];
        for (e = 0; spot_shown(i) && e < 2; e++)
            if (jspot_has(s, e) && (d = post_dist(jspot_at(s, e), s->kind == SP_FALL ? 30 : 24, mx, my)) >= 0 && d < bd) { bd = d; best = i; *end = e; }
    }
    return best;
}

static void spot_pick(int i, int end)           /* -1: none; it alone */
{
    G.qsel = i; G.qend = end;
    G.need = 1;
    if (i < 0) return;
    G.sel = -1; pset_clear(); rail_pick(-1); G.gsel = G.csel = G.usel = G.tsel = G.zsel = -1;
}

static int spot_snap(void)                      /* the spawns as they are, before a change: 0, or -1 no memory */
{
    struct Undo *u = undo_new();
    if (!(u->spots = jspot_state(&G.spots))) return -1;
    G.nundo++;
    return 0;
}

static void spot_changed(const char *what, char *msg, size_t msgn)
{
    float h;
    snprintf(msg, msgn, "%s %s. Save to keep it.%s", what, in_which(spread()),
             can_height(jspot_at(spot_here(), G.qend), &h) ? " There's no ground under it." : "");
    G.gdirty = 1; G.leave_ask = 0; G.need = 1;
}

static void spot_grab(void)
{
    if (!spot_here() || G.qgrab || spot_snap()) return;
    G.qgrab = 1;
    if (can_height(jspot_at(spot_here(), G.qend), &G.qup)) G.qup = 0;   /* it keeps its height */
}

static void spot_ungrab(void)                   /* back where it was */
{
    if (!G.qgrab) return;
    G.qgrab = 0;
    if (G.nundo && G.undo[G.nundo - 1].spots) { jspot_set_state(&G.spots, G.undo[G.nundo - 1].spots); undo_free(&G.undo[--G.nundo]); }
    G.need = 1;
}

static void spot_drop(char *msg, size_t msgn)
{
    if (G.qgrab == 1) { spot_ungrab(); return; }
    if (!G.qgrab) return;
    G.qgrab = 0;
    spot_changed("Moved", msg, msgn);
}

static void spot_follow(float mx, float my)     /* along the surfaces under the mouse */
{
    JSpot *s = spot_here();
    float p[3];
    if (!s) { spot_ungrab(); return; }
    if (can_place(mx, my, G.qup, p) || !memcmp(p, jspot_at(s, G.qend), 12)) return;
    if (G.nundo && G.undo[G.nundo - 1].spots) jspot_set_state(&G.spots, G.undo[G.nundo - 1].spots);     /* each time from where it was: only those there go with it */
    jspot_move(&G.spots, G.mis_sel, G.qsel, G.qend, p);
    G.qgrab = 2;
    G.need = 1;
}

static void spot_edit(float up, float deg, char *msg, size_t msgn)      /* the picked one raised, or turned */
{
    JSpot *s = spot_here();
    float p[3];
    if (!s || (deg != 0 && !jspot_has(s, 0))) return;
    spot_drop(msg, msgn);
    if (spot_snap()) return;
    if (deg != 0) jspot_turn(&G.spots, G.mis_sel, G.qsel, deg);
    else {
        memcpy(p, jspot_at(s, G.qend), 12); p[1] += up;
        jspot_move(&G.spots, G.mis_sel, G.qsel, G.qend, p);
    }
    spot_changed(deg != 0 ? "Turned" : "Moved", msg, msgn);
}

static float spot_dir(const JSpot *s) { const float d = (float)(s->facing % 65536) * 360 / 65536; return d > 180 ? d - 360 : d < -180 ? d + 360 : d; }

static void spot_look(void)                     /* the view behind it, the way it faces */
{
    const JSpot *s = spot_here();
    float a;
    if (!s || !jspot_has(s, 0)) return;
    a = spot_dir(s) * 3.14159265f / 180;
    G.pos[0] = s->p[0] - 60 * sinf(a); G.pos[1] = s->p[1] + 40; G.pos[2] = s->p[2] - 60 * cosf(a);
    G.yaw = a; G.pitch = -0.25f;
    G.need = 1;
}

/* ---- m57: the mission's exits, fall-out areas, parked cars and crowd (jthings.h) ---- */

/* a car's box: about what the game's are */
static void car_corners(const JThing *t, const float *p, float deg, float c[8][3])
{
    const float a = deg * 3.14159265f / 180, tilt = (float)(int32_t)(t->rec[12] | t->rec[13] << 8 | t->rec[14] << 16 | (uint32_t)t->rec[15] << 24) * 3.14159265f / 32768;
    const float up = -tanf(tilt);                /* half a turn more or less is the same */
    int i;
    for (i = 0; i < 8; i++) {
        const float x = i & 1 ? 8.5f : -8.5f, z = i & 2 ? 18.5f : -18.5f, y = i & 4 ? 10.0f : 0;
        c[i][0] = p[0] + x * cosf(a) + z * sinf(a);
        c[i][1] = p[1] + y + z * up;
        c[i][2] = p[2] - x * sinf(a) + z * cosf(a);
    }
}

/* ---- m58: the mission's exit names and cameras (jzones.h) ---- */

/* the player's feet, were they in the middle of the box: on the ground there, or on its bottom */
static void zone_feet(const JZBox *b, float out[3])
{
    const float half = jzone_side(b, jzone_up(b)) / 2;
    float h;
    jzone_middle(b, out);
    out[1] -= can_height(out, &h) || h > half ? half : h;
}

/* its camera, or what its arrow turns to */
static void zone_end(const JZone *z, float out[3])
{
    float feet[3];
    if (z->kind == JZ_NAME) { memcpy(out, z->b.at, 12); return; }
    zone_feet(&z->b, feet);
    jzone_cam(&z->b, feet, out);
}

/* a camera at p: its lens to where it looks */
static void lens_draw(const float p[3], const float at[3], const float f[3], const float r[3], const float u[3], const uint8_t c[3], int thick)
{
    float d[3], s[3], up[3], v[4][3], l = 0;
    int i, k;
    for (k = 0; k < 3; k++) { d[k] = at[k] - p[k]; l += d[k] * d[k]; }
    l = sqrtf(l);
    if (l < 1e-3f || fabsf(p[0] - G.pos[0]) + fabsf(p[1] - G.pos[1]) + fabsf(p[2] - G.pos[2]) < 1) return;     /* the view is from it */
    for (k = 0; k < 3; k++) d[k] /= l;
    l = hypotf(d[0], d[2]);
    s[0] = l > 1e-3f ? d[2] / l : 1; s[1] = 0; s[2] = l > 1e-3f ? -d[0] / l : 0;
    up[0] = d[1] * s[2] - d[2] * s[1]; up[1] = d[2] * s[0] - d[0] * s[2]; up[2] = d[0] * s[1] - d[1] * s[0];
    for (i = 0; i < 4; i++) for (k = 0; k < 3; k++) v[i][k] = p[k] + 18 * d[k] + (i == 1 || i == 2 ? 10 : -10) * s[k] + (i > 1 ? 7 : -7) * up[k];
    for (i = 0; i < 4; i++) {
        line3(p, v[i], f, r, u, c[0], c[1], c[2], thick);
        line3(v[i], v[(i + 1) & 3], f, r, u, c[0], c[1], c[2], thick);
    }
}

static void zones_draw(const float f[3], const float r[3], const float u[3], int thick)
{
    int i, k;
    for (i = 0; G.mis_sel >= 0 && G.mis_sel < G.zones.nmis && i < G.zones.mis[G.mis_sel].n; i++) {
        const JZone *z = &G.zones.mis[G.mis_sel].z[i];
        const int on = i == G.zsel;
        const uint8_t *c = on ? s_white : zone_col[z->kind];
        float v[8][3], mid[3], end[3], feet[3];
        if (!zone_shown(i)) continue;
        jzone_corners(&z->b, v);
        box3(v, f, r, u, c[0], c[1], c[2]);
        jzone_middle(&z->b, mid);
        zone_end(z, end);
        if (z->kind == JZ_NAME) {               /* its arrow turns there; one without an arrow to nothing */
            if (z->b.what >= JZ_BACK) continue;
            line3(mid, end, f, r, u, c[0], c[1], c[2], thick);
            diamond(end, on ? 7.0f : 4.0f, f, r, u, on ? s_yellow : c);
            continue;
        }
        zone_feet(&z->b, feet);
        feet[1] += JZ_HEAD;
        line3(end, feet, f, r, u, c[0], c[1], c[2], 1);
        lens_draw(end, feet, f, r, u, on ? s_yellow : c, thick);
        if (z->b.what == JZ_SLIDES) {           /* the way it slides, as far as the box goes */
            const float x = z->b.plane[6], zz = -z->b.plane[4];
            float lo = 0, hi = 0, a[3], b[3];
            for (k = 0; k < 8; k++) { const float t = (v[k][0] - end[0]) * x + (v[k][2] - end[2]) * zz; lo = fminf(lo, t); hi = fmaxf(hi, t); }
            memcpy(a, end, 12); memcpy(b, end, 12);
            a[0] += x * lo; a[2] += zz * lo; b[0] += x * hi; b[2] += zz * hi;
            line3(a, b, f, r, u, on ? 255 : c[0], on ? 225 : c[1], on ? 60 : c[2], thick);
        }
    }
}

/* ---- m62: a way out's own spawns: where you come in, skating from it, and where you skate off to ---- */

static struct { int no, line; float pts[12], at[4][3], way[3]; JZBox cam; } s_way = { .no = -1 };    /* the picked one, as when its spawns were last put at it */
static void way_forget(void) { s_way.no = -1; }

/* the picked line's spawns, when they're its own (made here) */
static const JXPair *way_pair(void)
{
    const JThing *t = thing_here();
    const JXPair *p = t && t->kind == JT_EXIT && G.mis_sel < G.exits.nmis && G.mis_sel < G.spots.nmis ? jexit_pair(&G.exits, G.mis_sel, t->id) : NULL;
    return p && p->in >= 0 && p->in < G.spots.mis[G.mis_sel].cnt[0] && p->out < G.spots.mis[G.mis_sel].cnt[0] ? p : NULL;
}

/* the picked way out's spawns kept with it: where they'd be put, or, moved apart by hand, as far from there as they were */
static void way_follow(void)
{
    const JXPair *p = way_pair();
    const float *c;
    float way[3], at[4][3], to[3];
    JZBox cam;
    int i, k, same;
    if (!p) { way_forget(); return; }
    c = jthing_points(&G.things, G.mis_sel, G.tsel);
    same = s_way.no == G.misno[G.mis_sel] && s_way.line == thing_here()->id;
    if (same && !memcmp(c, s_way.pts, sizeof s_way.pts)) return;
    jthing_exit_way(&G.things, G.mis_sel, G.tsel, way);
    jway_places(&G.s, ct_gone, c, way, at, &cam);
    for (i = 0; same && i < 3; i++) {
        const int s = i < 2 ? p->in : p->out, end = i > 0;
        const float *now = jspot_at(&G.spots.mis[G.mis_sel].s[s], end);
        for (k = 0; k < 3; k++) to[k] = fabsf(now[0] - s_way.at[i][0]) + fabsf(now[1] - s_way.at[i][1]) + fabsf(now[2] - s_way.at[i][2]) < 1 ? at[i][k] : now[k] + at[i][k] - s_way.at[i][k];
        jspot_put(&G.spots, G.mis_sel, s, end, to);
        G.need = 1;
    }
    if (same && p->cam >= 0 && G.mis_sel < G.zones.nmis && p->cam < G.zones.mis[G.mis_sel].cnt[JZ_CAMERA]) {
        JZone *z = &G.zones.mis[G.mis_sel].z[G.zones.mis[G.mis_sel].cnt[JZ_NAME] + p->cam];
        float d[3], off = 0;
        for (i = 0; i < 6; i++) for (k = 0; k < 3; k++) off = fmaxf(off, fmaxf(fabsf(z->b.p[i][k] - s_way.cam.p[i][k]), 100 * fabsf(z->b.n[i][k] - s_way.cam.n[i][k])));
        for (k = 0; k < 3; k++) { off = fmaxf(off, fabsf(z->b.at[k] - s_way.cam.at[k])); d[k] = at[3][k] - s_way.at[3][k]; }
        if (off < 1 && z->b.what == cam.what) z->b = cam;
        else {
            const float deg = (atan2f(way[0], way[2]) - atan2f(s_way.way[0], s_way.way[2])) * 180 / 3.14159265f;
            jzone_move(&z->b, d); jzone_along(z, d);
            if (fabsf(deg) > 0.01f) {           /* round the line, not itself */
                float m0[3], m1[3], e[3];
                const float a = deg * 3.14159265f / 180;
                jzone_middle(&z->b, m0);
                m1[0] = at[3][0] + (m0[0] - at[3][0]) * cosf(a) + (m0[2] - at[3][2]) * sinf(a);
                m1[2] = at[3][2] - (m0[0] - at[3][0]) * sinf(a) + (m0[2] - at[3][2]) * cosf(a);
                e[0] = m1[0] - m0[0]; e[1] = 0; e[2] = m1[2] - m0[2];
                jzone_turn(&z->b, deg);
                jzone_move(&z->b, e);
                jzone_along_turn(z, at[3], deg);
            }
        }
        G.need = 1;
    }
    s_way.cam = cam; memcpy(s_way.way, way, 12);
    s_way.no = G.misno[G.mis_sel]; s_way.line = thing_here()->id;
    memcpy(s_way.pts, c, sizeof s_way.pts);
    memcpy(s_way.at, at, sizeof at);
}

static void things_draw(const float f[3], const float r[3], const float u[3], int thick)
{
    const JTSet *s;
    float a[3], b[3], h;
    int i, k, q;
    if (G.mis_sel < 0 || G.mis_sel >= G.things.nmis) return;
    s = G.things.mis[G.mis_sel].now;
    for (i = 0; i < s->n; i++) {
        const JThing *t = &s->t[i];
        const float *p = s->p + 3 * (size_t)t->at;
        const int on = i == G.tsel;
        const uint8_t *c = on ? s_white : thing_col[t->kind];
        if (!thing_shown(i)) continue;
        if (t->kind == JT_EXIT || t->kind == JT_FALL) {
            for (k = 0; k < 4; k++) line3(p + 3 * k, p + 3 * ((k + 1) & 3), f, r, u, c[0], c[1], c[2], thick + on);
            jthing_middle(&G.things, G.mis_sel, i, a);
            if (t->kind == JT_EXIT) {           /* an arrow the way it has to be crossed */
                jthing_exit_way(&G.things, G.mis_sel, i, b);
                if (fabsf(b[1]) < 0.5f && !can_height(a, &h)) a[1] -= h - 12;       /* near the ground, to be seen */
                for (k = 0; k < 3; k++) { a[k] -= 20 * b[k]; b[k] = a[k] + 40 * b[k]; }
                line3(a, b, f, r, u, c[0], c[1], c[2], thick + 1);
                diamond(b, 4.0f, f, r, u, c);
            } else if (t->list < G.spots.mis[G.mis_sel].cnt[1]) {   /* to where it puts you back */
                memcpy(b, G.spots.mis[G.mis_sel].s[G.spots.mis[G.mis_sel].cnt[0] + t->list].p, 12); b[1] += 30;
                line3(a, b, f, r, u, c[0], c[1], c[2], 1);
            }
        } else if (t->kind == JT_CAR) {
            static const uint8_t e[12][2] = { { 0, 1 }, { 2, 3 }, { 0, 2 }, { 1, 3 }, { 4, 5 }, { 6, 7 }, { 4, 6 }, { 5, 7 }, { 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 } };
            float v[8][3];
            car_corners(t, p, jthing_dir(&G.things, G.mis_sel, i), v);
            for (k = 0; k < 12; k++) line3(v[e[k][0]], v[e[k][1]], f, r, u, c[0], c[1], c[2], thick);
            for (k = 0; k < 3; k++) { a[k] = (v[4][k] + v[5][k] + v[6][k] + v[7][k]) / 4; b[k] = (v[6][k] + v[7][k]) / 2; }
            line3(a, b, f, r, u, c[0], c[1], c[2], thick + 1);     /* its front */
        } else {
            for (k = 0; k + 1 < t->n; k++) line3(p + 3 * k, p + 3 * k + 3, f, r, u, c[0], c[1], c[2], thick + on);
            for (k = 0; k < (on ? t->n : 1); k++) {     /* somebody, where they start; the points of the picked one */
                memcpy(a, p + 3 * k, 12); a[1] += 6;
                line3(p + 3 * k, a, f, r, u, c[0], c[1], c[2], thick + 1);
            }
            if (on && t->n == 1) {
                const float w = jthing_dir(&G.things, G.mis_sel, i) * 3.14159265f / 180;
                memcpy(b, a, 12); b[0] += 8 * sinf(w); b[2] += 8 * cosf(w);
                line3(a, b, f, r, u, c[0], c[1], c[2], thick + 1);
            }
        }
        if (!on) continue;
        for (k = 0; k < t->n && t->n > 1; k++) if (k != G.tpt) diamond(p + 3 * k, t->kind == JT_WALKER ? 1.5f : 4.0f, f, r, u, s_white);    /* what can be picked of it */
        if (G.tpt >= 0) diamond(p + 3 * G.tpt, t->kind == JT_WALKER ? 3.0f : 7.0f, f, r, u, s_yellow);
        if (t->kind != JT_FALL && t->n < 4) for (q = 0; q < t->n; q++)
            if (!can_height(p + 3 * q, &h) && h > 0.5f) { memcpy(a, p + 3 * q, 12); a[1] -= h; line3(p + 3 * q, a, f, r, u, 255, 255, 255, 1); }
    }
}

/* how far the mouse is from the line a to b, squared, in pixels, where it's seen; -1 nowhere */
static float line_dist(const float a[3], const float b[3], int steps, float mx, float my)
{
    float x0 = 0, y0 = 0, best = -1;
    int i, k, had = 0;
    for (i = 0; i <= steps; i++) {
        float p[3], x, y;
        for (k = 0; k < 3; k++) p[k] = a[k] + (b[k] - a[k]) * (float)i / (float)steps;
        if (ed_screen(p, &x, &y) || post_dist(p, 0, mx, my) < 0) { had = 0; continue; }
        if (had) {
            const float dx = x - x0, dy = y - y0, l = dx * dx + dy * dy;
            float w = l > 0 ? ((mx - x0) * dx + (my - y0) * dy) / l : 0, d;
            w = w < 0 ? 0 : w > 1 ? 1 : w;
            d = (x0 + w * dx - mx) * (x0 + w * dx - mx) + (y0 + w * dy - my) * (y0 + w * dy - my);
            if (best < 0 || d < best) best = d;
        }
        x0 = x; y0 = y; had = 1;
    }
    return best;
}

/* a point of the picked one under the mouse; -1 none */
static int thing_point_at(float mx, float my)
{
    const JThing *t = thing_here();
    float bd = 100, d;
    int k, best = -1;
    if (!t || t->n < 2) return -1;
    for (k = 0; k < t->n; k++)
        if ((d = post_dist(jthing_points(&G.things, G.mis_sel, G.tsel) + 3 * k, t->kind == JT_WALKER ? 6.0f : 0, mx, my)) >= 0 && d < bd) { bd = d; best = k; }
    return best;
}

/* the one under the mouse: a car or somebody first, then lines, within 8 pixels; -1 none */
static int thing_at(float mx, float my)
{
    const JTSet *s;
    float bd = 144, d, c[3];
    int i, k, best = -1;
    if (G.mis_sel < 0 || G.mis_sel >= G.things.nmis) return -1;
    s = G.things.mis[G.mis_sel].now;
    for (i = 0; i < s->n; i++) {
        const JThing *t = &s->t[i];
        const float *p = s->p + 3 * (size_t)t->at;
        if (!thing_mine(i) || t->kind < JT_CAR) continue;
        if (t->kind == JT_CAR) {                /* anywhere on its box */
            float v[8][3], x, y, x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
            car_corners(t, p, jthing_dir(&G.things, G.mis_sel, i), v);
            for (k = 0; k < 8 && !ed_screen(v[k], &x, &y); k++) { x0 = fminf(x0, x); x1 = fmaxf(x1, x); y0 = fminf(y0, y); y1 = fmaxf(y1, y); }
            memcpy(c, p, 12); c[1] += 10;
            if (k == 8 && mx > x0 && mx < x1 && my > y0 && my < y1 && post_dist(c, 0, mx, my) >= 0) d = 0; else d = post_dist(p, 10, mx, my);
        } else d = post_dist(p, 6, mx, my);
        if (d >= 0 && d < bd) { bd = d; best = i; }
    }
    if (best >= 0) return best;
    for (bd = 64, i = 0; i < s->n; i++) {
        const JThing *t = &s->t[i];
        const float *p = s->p + 3 * (size_t)t->at;
        const int area = t->kind == JT_EXIT || t->kind == JT_FALL;
        if (!thing_mine(i) || t->kind == JT_CAR) continue;
        for (k = 0; k < (area ? 4 : t->n - 1); k++)
            if ((d = line_dist(p + 3 * k, p + 3 * (area ? (k + 1) & 3 : k + 1), area ? 64 : 8, mx, my)) >= 0 && d < bd) { bd = d; best = i; }
        if (area) {                             /* or the middle */
            jthing_middle(&G.things, G.mis_sel, i, c);
            if ((d = post_dist(c, 0, mx, my)) >= 0 && d < bd) { bd = d; best = i; }
            if (t->kind == JT_FALL && t->list < G.spots.mis[G.mis_sel].cnt[1]) {   /* or its line to where it puts you back: the area can be under a floor */
                float to[3];
                memcpy(to, G.spots.mis[G.mis_sel].s[G.spots.mis[G.mis_sel].cnt[0] + t->list].p, 12); to[1] += 30;
                if ((d = line_dist(c, to, 64, mx, my)) >= 0 && d < bd) { bd = d; best = i; }
            }
        }
    }
    if (best >= 0) return best;
    k = (int)(G.hover >> 28);                   /* or an area anywhere, if only the stage is behind it */
    if (k != ID_STAGE && k != ID_SEE && k != ID_COLL && G.hover) return -1;
    {
        float f[3], r[3], u[3], ray[3], near = 1e9f;
        const float foc = (float)G.th * 0.5f / tanf(0.6f);
        const int px = (int)(mx * (float)G.rw / (float)G.tw), py = (int)(my * (float)G.rh / (float)G.th);
        if (px < 0 || py < 0 || px >= G.rw || py >= G.rh) return -1;
        basis(f, r, u);
        for (k = 0; k < 3; k++) ray[k] = f[k] + r[k] * ((mx - (float)G.tw * 0.5f) / foc) - u[k] * ((my - (float)G.th * 0.5f) / foc);
        for (i = 0; i < s->n; i++) {
            const float *p = s->p + 3 * (size_t)s->t[i].at;
            int j;
            if (!thing_mine(i) || s->t[i].kind > JT_FALL) continue;
            for (j = 0; j < 2; j++) {
                const float *v1 = p + 3 * (j + 1), *v2 = v1 + 3;
                float e1[3], e2[3], pv[3], tv[3], qv[3], det, x, y, z;      /* z: how far along the view, the ray being 1 long on it */
                for (k = 0; k < 3; k++) { e1[k] = v1[k] - p[k]; e2[k] = v2[k] - p[k]; tv[k] = G.pos[k] - p[k]; }
                pv[0] = ray[1] * e2[2] - ray[2] * e2[1]; pv[1] = ray[2] * e2[0] - ray[0] * e2[2]; pv[2] = ray[0] * e2[1] - ray[1] * e2[0];
                det = e1[0] * pv[0] + e1[1] * pv[1] + e1[2] * pv[2];
                if (fabsf(det) < 1e-9f) continue;
                x = (tv[0] * pv[0] + tv[1] * pv[1] + tv[2] * pv[2]) / det;
                qv[0] = tv[1] * e1[2] - tv[2] * e1[1]; qv[1] = tv[2] * e1[0] - tv[0] * e1[2]; qv[2] = tv[0] * e1[1] - tv[1] * e1[0];
                y = (ray[0] * qv[0] + ray[1] * qv[1] + ray[2] * qv[2]) / det;
                z = (e2[0] * qv[0] + e2[1] * qv[1] + e2[2] * qv[2]) / det;
                if (x < 0 || y < 0 || x + y > 1 || z <= NEAR_Z || z >= near || 1 / z < G.zb[(size_t)py * G.rw + px]) continue;
                near = z; best = i;
            }
        }
    }
    return best;
}

static void thing_pick(int i, int pt)           /* -1: none; it alone */
{
    G.tsel = i; G.tpt = pt;
    G.need = 1;
    if (i < 0) return;
    G.sel = -1; pset_clear(); rail_pick(-1); G.gsel = G.csel = G.usel = G.qsel = G.zsel = -1;
}

static const JXPair *way_pair(void);
static void way_forget(void);
static int thing_snap(void)                     /* the things as they are, before a change: 0, or -1 no memory */
{
    struct Undo *u = undo_new();
    if (!(u->things = jthing_state(&G.things))) return -1;
    if (way_pair() && (!(u->spots = jspot_state(&G.spots)) || !(u->zones = jzone_state(&G.zones)))) { undo_free(u); return -1; }     /* m62: its spawns and camera go with it */
    G.nundo++;
    return 0;
}

static void thing_changed(const char *what, char *msg, size_t msgn)
{
    snprintf(msg, msgn, "%s %s. Save to keep it.", what, in_which(spread()));
    G.gdirty = 1; G.leave_ask = 0; G.need = 1;
}

/* what's held of it: a point, a car, where somebody starts, an area's middle */
static void thing_anchor(float out[3])
{
    const JThing *t = thing_here();
    const float *p = jthing_points(&G.things, G.mis_sel, G.tsel);
    if (G.tpt >= 0) memcpy(out, p + 3 * G.tpt, 12);
    else if (t->kind == JT_EXIT || t->kind == JT_FALL) jthing_middle(&G.things, G.mis_sel, G.tsel, out);
    else memcpy(out, p, 12);
}

static void thing_hold(void)                    /* it follows the mouse from here on */
{
    const JThing *t = thing_here();
    float a[3];
    thing_anchor(a);
    G.tgrab = 1;
    G.tlevel = can_height(a, &G.tup) || (t->kind == JT_FALL);
    if (t->kind == JT_EXIT && G.tpt >= 0) G.tlevel = 0;     /* a corner of an exit can be under the ground: it goes along it all the same */
}

static void thing_grab(void)
{
    if (!thing_here() || G.tgrab || thing_snap()) return;
    thing_hold();
}

static void thing_ungrab(void)                  /* back where it was; a new one goes */
{
    int n0;
    if (!G.tgrab) return;
    n0 = G.things.mis[G.mis_sel].now->n;
    G.tgrab = 0;
    if (G.nundo && G.undo[G.nundo - 1].things) {
        jthing_set_state(&G.things, G.undo[G.nundo - 1].things);
        if (G.undo[G.nundo - 1].spots) jspot_set_state(&G.spots, G.undo[G.nundo - 1].spots);
        if (G.undo[G.nundo - 1].zones) jzone_set_state(&G.zones, G.undo[G.nundo - 1].zones);
        undo_free(&G.undo[--G.nundo]);
        way_forget();
    }
    if (G.things.mis[G.mis_sel].now->n != n0) G.tsel = -1;
    G.need = 1;
}

/* a car lies on the ground's slope, if it's even there */
static void car_settle(void)
{
    const float *p = jthing_points(&G.things, G.mis_sel, G.tsel);
    static const float at[4][2] = { { 3, 0 }, { -3, 0 }, { 0, 3 }, { 0, -3 } };
    float h[4], h0, up[3] = { 0, 1, 0 };
    int k, even = !can_height(p, &h0);
    for (k = 0; k < 4 && even; k++) {
        const float q[3] = { p[0] + at[k][0], p[1] + 2, p[2] + at[k][1] };
        even = !can_height(q, &h[k]);
    }
    if (even && fabsf(h[0] + h[1] - 2 * h0 - 4) < 0.5f && fabsf(h[2] + h[3] - 2 * h0 - 4) < 0.5f) { up[0] = (h[0] - h[1]) / 6; up[2] = (h[2] - h[3]) / 6; }
    if (up[0] * up[0] + up[2] * up[2] < 1) jthing_slope(&G.things, G.mis_sel, G.tsel, up);
}

static void thing_drop(char *msg, size_t msgn)
{
    const JThing *t = thing_here();
    int k;
    if (G.tgrab == 1 || !t) { thing_ungrab(); return; }
    if (!G.tgrab) return;
    G.tgrab = 0;
    if (t->kind == JT_CAR) car_settle();
    if (t->kind == JT_WALKER && G.tpt < 0)      /* each of their points on the ground there */
        for (k = 1; k < t->n; k++) {
            const float *p = jthing_points(&G.things, G.mis_sel, G.tsel) + 3 * k, q[3] = { p[0], p[1] + 30, p[2] };
            float d[3] = { 0, 0, 0 }, h;
            if (!can_height(q, &h) && h < 130) { d[1] = 30 - h + G.tup; jthing_move(&G.things, G.mis_sel, G.tsel, k, d); t = thing_here(); }
        }
    thing_changed(G.tpt >= 0 ? (t->kind == JT_WALKER ? "Point moved" : "Corner moved") : "Moved", msg, msgn);
}

static void thing_follow(float mx, float my)    /* along the surfaces under the mouse, or level where there are none */
{
    JThing *t = thing_here();
    float a[3], p[3], d[3];
    int k;
    if (!t) { thing_ungrab(); return; }
    thing_anchor(a);
    if (G.tlevel) {
        if (ed_ray_y(mx, my, a[1], p) || hypotf(p[0] - G.pos[0], p[2] - G.pos[2]) > 20000) return;     /* the horizon: too far to mean it */
    } else if (can_place(mx, my, G.tup, p) || s_on_wall) return;
    for (k = 0; k < 3; k++) d[k] = p[k] - a[k];
    if (t->kind == JT_EXIT && G.tpt >= 0) {     /* the corner over or under it goes along */
        const float *c = jthing_points(&G.things, G.mis_sel, G.tsel);
        int with = -1;
        float bd = 400;
        d[1] = 0;
        for (k = 0; k < 4; k++) {
            const float q = hypotf(c[3 * k] - a[0], c[3 * k + 2] - a[2]);
            if (k != G.tpt && q < 20 && q < bd) { bd = q; with = k; }
        }
        if (with >= 0 && (d[0] != 0 || d[2] != 0)) jthing_move(&G.things, G.mis_sel, G.tsel, with, d);
    }
    if (d[0] == 0 && d[1] == 0 && d[2] == 0) return;
    jthing_move(&G.things, G.mis_sel, G.tsel, G.tpt, d);
    G.tgrab = 2;
    G.need = 1;
}

static void thing_edit(float up, float deg, char *msg, size_t msgn)     /* the picked one raised, or turned */
{
    const float d[3] = { 0, up, 0 };
    if (!thing_here()) return;
    thing_drop(msg, msgn);
    if (!thing_here() || thing_snap()) return;
    if (deg != 0) jthing_turn(&G.things, G.mis_sel, G.tsel, deg);
    else jthing_move(&G.things, G.mis_sel, G.tsel, G.tpt, d);
    thing_changed(deg != 0 ? "Turned" : "Moved", msg, msgn);
}

static void thing_del(char *msg, size_t msgn)   /* the picked one, or its picked point */
{
    const JThing *t = thing_here();
    int kind;
    if (!t) return;
    if (G.tgrab) { thing_ungrab(); if (!(t = thing_here())) return; }
    kind = t->kind;
    if (kind == JT_EXIT) { snprintf(msg, msgn, "A trigger line can't be removed: the game goes by their numbers. It can be made small, or moved out of the way."); return; }
    if (thing_snap()) return;
    if (kind == JT_WALKER && G.tpt >= 0 && t->n > 1) {
        jthing_point_del(&G.things, G.mis_sel, G.tsel, G.tpt);
        G.tpt = -1;
        thing_changed("Point removed", msg, msgn);
        return;
    }
    jthing_del(&G.things, G.mis_sel, G.tsel);
    G.tsel = -1;
    thing_changed("Removed", msg, msgn);
}

static void thing_more(char *msg, size_t msgn)  /* another like it, on the mouse */
{
    int i;
    if (!thing_here() || thing_here()->kind == JT_EXIT) return;
    thing_drop(msg, msgn);
    if (!thing_here() || thing_snap()) return;
    if ((i = jthing_copy(&G.things, G.mis_sel, G.tsel)) < 0) return;
    thing_pick(i, -1);
    thing_hold();
    snprintf(msg, msgn, "Click where it goes.");
}

static void thing_new(int kind, char *msg, size_t msgn)     /* a new car or somebody, on the mouse */
{
    const float at[3] = { 0, -100000, 0 };      /* till it's over something */
    int i;
    if (thing_snap()) return;
    if ((i = jthing_make(&G.things, G.mis_sel, kind, at)) < 0) {
        undo_free(&G.undo[--G.nundo]);
        snprintf(msg, msgn, kind == JT_CAR ? "This mission puts out no cars: none can be added." : "This mission puts out no crowd: nobody can be added.");
        return;
    }
    thing_pick(i, -1);
    G.tgrab = 1; G.tlevel = 0; G.tup = kind == JT_CAR ? 1.0f : 0;
    snprintf(msg, msgn, "Click where it goes.");
}

static void thing_point_new(char *msg, size_t msgn)     /* one more on somebody's path, on the mouse */
{
    int k;
    if (!thing_here() || thing_here()->kind != JT_WALKER || G.tgrab || thing_snap()) return;
    if ((k = jthing_point_add(&G.things, G.mis_sel, G.tsel, G.tpt)) < 0) return;
    G.tpt = k;
    thing_hold();
    snprintf(msg, msgn, "Click where the point goes.");
}

/* ---- m58: the exit names and cameras: picked, moved, turned and sized; their cameras put elsewhere ---- */

/* how far the mouse is from box i's camera or arrow's point, squared, if near enough; -1 no */
static float zone_end_at(int i, float mx, float my)
{
    const JZone *z = zone_shown(i) ? &G.zones.mis[G.mis_sel].z[i] : NULL;
    float p[3], x, y, d;
    if (!z || (z->kind == JZ_NAME && z->b.what >= JZ_BACK)) return -1;
    zone_end(z, p);
    if (ed_screen(p, &x, &y)) return -1;
    d = (x - mx) * (x - mx) + (y - my) * (y - my);
    return d < 144 ? d : -1;
}

/* the one under the mouse: by its camera, its edges, then a side seen from outside; -1 none */
static int zone_at(float mx, float my)
{
    static const uint8_t e[12][2] = { { 0, 1 }, { 1, 3 }, { 3, 2 }, { 2, 0 }, { 4, 5 }, { 5, 7 }, { 7, 6 }, { 6, 4 }, { 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 } };
    const JZMis *m;
    float bd = 1e9f, d, v[8][3], f[3], r[3], u[3], ray[3], near = 1e9f;
    const float foc = (float)G.th * 0.5f / tanf(0.6f);
    const int px = (int)(mx * (float)G.rw / (float)G.tw), py = (int)(my * (float)G.rh / (float)G.th);
    int i, k, best = -1;
    if (G.mis_sel < 0 || G.mis_sel >= G.zones.nmis || px < 0 || py < 0 || px >= G.rw || py >= G.rh) return -1;
    m = &G.zones.mis[G.mis_sel];
    for (i = 0; i < m->n; i++) if (zone_mine(i) && (d = zone_end_at(i, mx, my)) >= 0 && d < bd) { bd = d; best = i; }
    if (best >= 0) return best;
    for (bd = 64, i = 0; i < m->n; i++) {
        if (!zone_mine(i)) continue;
        jzone_corners(&m->z[i].b, v);
        for (k = 0; k < 12; k++) if ((d = line_dist(v[e[k][0]], v[e[k][1]], 64, mx, my)) >= 0 && d < bd) { bd = d; best = i; }
    }
    if (best >= 0) return best;
    k = (int)(G.hover >> 28);
    if (k != ID_STAGE && k != ID_SEE && k != ID_COLL && G.hover) return -1;
    basis(f, r, u);
    for (k = 0; k < 3; k++) ray[k] = f[k] + r[k] * ((mx - (float)G.tw * 0.5f) / foc) - u[k] * ((my - (float)G.th * 0.5f) / foc);
    for (i = 0; i < m->n; i++) {
        const JZBox *b = &m->z[i].b;
        float in = 0, out = 1e9f;               /* where along the view it goes in, and out */
        if (!zone_mine(i)) continue;
        for (k = 0; k < 6 && in < out; k++) {
            const float *n = b->n[k], *p = b->p[k];
            const float at = (p[0] - G.pos[0]) * n[0] + (p[1] - G.pos[1]) * n[1] + (p[2] - G.pos[2]) * n[2], by = ray[0] * n[0] + ray[1] * n[1] + ray[2] * n[2];
            if (fabsf(by) < 1e-6f) { if (at < 0) out = -1; }
            else if (by < 0) in = fmaxf(in, at / by);
            else out = fminf(out, at / by);
        }
        if (in >= out || in <= NEAR_Z || in >= near || 1 / in < G.zb[(size_t)py * G.rw + px]) continue;     /* not in front of it; in it; behind something */
        near = in; best = i;
    }
    return best;
}

static void zone_pick(int i)                    /* -1: none; it alone */
{
    G.zsel = i;
    G.need = 1;
    if (i < 0) return;
    G.sel = -1; pset_clear(); rail_pick(-1); G.gsel = G.csel = G.usel = G.qsel = G.tsel = -1;
}

static int zone_snap(void)                      /* all as they are, before a change: 0, or -1 no memory */
{
    struct Undo *u = undo_new();
    if (!(u->zones = jzone_state(&G.zones))) return -1;
    G.nundo++;
    return 0;
}

static void zone_changed(const char *what, char *msg, size_t msgn)
{
    snprintf(msg, msgn, "%s %s. Save to keep it.", what, in_which(spread()));
    G.gdirty = 1; G.leave_ask = 0; G.need = 1;
}

static void zone_shift(const float d[3])        /* the box, and what goes with it */
{
    JZone *z = zone_here();
    jzone_move(&z->b, d);
    if (!G.zalone) jzone_along(z, d);
}

static void zone_end_set(const float p[3])      /* its camera, or its arrow's point, there */
{
    JZone *z = zone_here();
    float feet[3];
    if (z->kind == JZ_NAME) { memcpy(z->b.at, p, 12); return; }
    zone_feet(&z->b, feet);
    jzone_cam_put(&z->b, feet, p);
}

static void zone_grab(int end)                  /* the box on the mouse, or its camera */
{
    const JZone *z = zone_here();
    float a[3];
    if (!z || G.zgrab || (end && z->kind == JZ_NAME && z->b.what >= JZ_BACK) || zone_snap()) return;
    G.zgrab = 1; G.zend = end;
    jzone_middle(&z->b, a);
    G.zlevel = end || can_height(a, &G.zup);
    G.need = 1;
}

static void zone_ungrab(void)                   /* back where it was */
{
    if (!G.zgrab) return;
    G.zgrab = 0;
    if (G.nundo && G.undo[G.nundo - 1].zones) { jzone_set_state(&G.zones, G.undo[G.nundo - 1].zones); undo_free(&G.undo[--G.nundo]); }
    G.need = 1;
}

static void zone_drop(char *msg, size_t msgn)
{
    if (G.zgrab == 1 || !zone_here()) { zone_ungrab(); return; }
    if (!G.zgrab) return;
    G.zgrab = 0;
    zone_changed(!G.zend ? "Moved" : zone_here()->kind == JZ_NAME ? "Arrow turned" : "Camera moved", msg, msgn);
}

static void zone_raise(float up)                /* what's on the mouse */
{
    const float d[3] = { 0, up, 0 };
    float p[3];
    if (!G.zend) { zone_shift(d); G.need = 1; return; }
    zone_end(zone_here(), p);
    p[1] += up;
    zone_end_set(p);
    G.need = 1;
}

static void zone_follow(float mx, float my)     /* a box along the ground under the mouse; a camera level */
{
    const JZone *z = zone_here();
    float a[3], p[3], mid[3], d[3];
    int k;
    if (!z) { zone_ungrab(); return; }
    jzone_middle(&z->b, mid);
    if (G.zend) zone_end(z, a); else memcpy(a, mid, 12);
    if (G.zlevel) {
        if (ed_ray_y(mx, my, a[1], p) || hypotf(p[0] - G.pos[0], p[2] - G.pos[2]) > 20000 || (G.zend && hypotf(p[0] - mid[0], p[2] - mid[2]) > 5000)) return;     /* the horizon: too far to mean it */
    } else if (can_place(mx, my, G.zup, p) || s_on_wall) return;
    for (k = 0; k < 3; k++) d[k] = p[k] - a[k];
    if (fabsf(d[0]) + fabsf(d[1]) + fabsf(d[2]) < 1e-3f) return;
    if (G.zend) zone_end_set(p); else zone_shift(d);
    G.zgrab = 2;
    G.need = 1;
}

static void zone_edit(float up, float deg, char *msg, size_t msgn)      /* the picked one raised, or turned */
{
    const float d[3] = { 0, up, 0 };
    JZone *z;
    if (!zone_here()) return;
    zone_drop(msg, msgn);
    if (zone_snap()) return;
    z = zone_here();
    if (deg != 0) {
        float mid[3];
        jzone_middle(&z->b, mid);
        jzone_turn(&z->b, deg);
        if (!G.zalone) jzone_along_turn(z, mid, deg);
    } else zone_shift(d);
    zone_changed(deg != 0 ? "Turned" : "Moved", msg, msgn);
}

static void zone_end_put(const float p[3], char *msg, size_t msgn)      /* its camera, or its arrow's point, there in one go */
{
    if (!zone_here()) return;
    zone_drop(msg, msgn);
    if (zone_snap()) return;
    zone_end_set(p);
    zone_changed(zone_here()->kind == JZ_NAME ? "Arrow turned" : "Camera moved", msg, msgn);
}

static void zone_what(int to, char *msg, size_t msgn)       /* another sign; a camera that goes another way */
{
    JZone *z = zone_here();
    float feet[3];
    if (!z || to == z->b.what || G.zgrab || to < 0 || to > (z->kind == JZ_NAME ? JZ_BACK : JZ_HOWS - 1) || zone_snap()) return;
    if (z->kind == JZ_NAME) z->b.what = to;
    else { zone_feet(&z->b, feet); jzone_cam_how(&z->b, feet, to); }
    zone_changed("Changed", msg, msgn);
}

static void zone_look(void)                     /* the view its camera has of somebody in the middle */
{
    const JZone *z = zone_here();
    float feet[3], p[3], d[3];
    int k;
    if (!z || z->kind != JZ_CAMERA) return;
    zone_feet(&z->b, feet);
    zone_end(z, p);
    feet[1] += JZ_HEAD;
    for (k = 0; k < 3; k++) d[k] = feet[k] - p[k];
    memcpy(G.pos, p, 12);
    G.yaw = atan2f(d[0], d[2]);
    G.pitch = atan2f(d[1], hypotf(d[0], d[2]));
    G.need = 1;
}

/* mission i's files with what changed: 1 written, 0 nothing to, -1 couldn't: then neither was changed */
static int mis_save_one(int i, const char *dir)
{
    char p[LPATH], rel[64], df[24];
    JMFile f = { NULL, 0, 0, 0 };
    uint8_t *old, *d = NULL, *was = NULL;       /* its files' bytes: the .bin and the .dat as they were, the .dat to write */
    size_t osz = 0, wsz = 0, dsz = 0;
    int r = -1, g;
    for (g = G.graf.nmis - 1; g >= 0 && G.graf.mis[g].no != G.misno[i]; g--) ;     /* its number among those with graffiti */
    pjoin(p, dir, G.mfile[i].file);
    old = (uint8_t *)read_file(p, &osz);
    if (old && osz == G.mfile[i].size && !jmf_open(&f, old, G.mfile[i].size0)
            && (g < 0 || !jg_write(&G.graf, g, old, osz, &f)) && !jcan_write(&G.cans, i, old, osz, &f) && !jsoul_write(&G.souls, i, old, osz, &f)
            && !jspot_write(&G.spots, i, old, osz, &f) && !jthing_write(&G.things, i, old, osz, &f) && !jzone_write(&G.zones, i, old, osz, &f) && !jexit_write(&G.exits, i, old, osz, &f))
        r = f.n != osz || memcmp(f.b, old, osz) != 0;
    if (r > 0 && g >= 0 && jg_moved(&G.graf, g)) {      /* m46: the paint too, in its .dat */
        int q;
        jg_paint_file(&G.graf, g, df, sizeof df);
        pjoin(p, dir, df);
        was = (uint8_t *)read_file(p, &wsz);
        snprintf(rel, sizeof rel, "Mission/%s", df);
        q = was ? jg_write_paint(&G.graf, g, was, wsz, &d, &dsz) : -1;
        if (q < 0 || (q > 0 && s_saver(rel, d, dsz, s_saver_u))) r = -1;
        if (q <= 0 || r < 0) { free(was); was = NULL; }
    }
    snprintf(rel, sizeof rel, "Mission/%s", G.mfile[i].file);
    if (r > 0 && s_saver(rel, f.b, f.n, s_saver_u)) {
        r = -1;
        if (was) { snprintf(rel, sizeof rel, "Mission/%s", df); s_saver(rel, was, wsz, s_saver_u); }
    }
    if (r >= 0) {
        G.mfile[i].size = f.n;
        if (g >= 0) jg_written(&G.graf, g);
        jcan_written(&G.cans, i);
        jthing_written(&G.things, i);
    }
    free(old); free(d); free(was);
    jmf_free(&f);
    return r;
}

/* the missions with anything of theirs changed written again. 0 done, else msg says what */
static int mis_save(char *msg, size_t msgn)
{
    char md[LPATH], dir[LPATH];
    int i, n = 0, bad = 0;
    const char *badf = "";
    if (media_dir(md) || !s_saver) { snprintf(msg, msgn, "The Mission folder wasn't found: the missions aren't saved."); return -1; }
    pjoin(dir, md, "Mission");
    for (i = 0; i < G.nmis; i++) {
        const int r = mis_save_one(i, dir);
        if (r < 0) { bad++; badf = G.mfile[i].file; }
        else n += r;
    }
    if (bad) {
        snprintf(msg, msgn, "%d mission%s couldn't be saved (%s or its .dat): missing, changed by something else, or in use?", bad, bad == 1 ? "" : "s", badf);
        return -1;
    }
    G.gdirty = 0;
    snprintf(msg, msgn, "Saved in %d mission%s (the originals in mod_backups).", n, n == 1 ? "" : "s");
    return 0;
}

/* ---- m59: where trigger lines lead; new ones, and a new stage's mission in a chapter that has none ---- */

static int exits_snap(void)
{
    struct Undo *u = undo_new();
    if (!(u->exits = jexit_state(&G.exits))) return -1;
    G.nundo++;
    return 0;
}

static int stage_at(int no)                     /* the stage (11) a mission plays on; -1 there's no such mission */
{
    int i;
    for (i = 0; i < G.things.nstage; i++) if (G.things.stage[2 * i] == no) return G.things.stage[2 * i + 1];
    return -1;
}

/* mission no's file as it is */
static uint8_t *mis_bytes(int no, const char *ext, size_t *n)
{
    char md[LPATH], rel[48], p[LPATH];
    if (media_dir(md)) return NULL;
    snprintf(rel, sizeof rel, "Mission" SEP "mssn%04d.%s", no, ext);
    pjoin(p, md, rel);
    return (uint8_t *)read_file(p, n);
}

/* the missions read again, the same one shown: what's undone of theirs before is gone */
static void mis_again(void)
{
    const int no = G.misno[G.mis_sel];
    int i, k;
    for (i = k = 0; i < G.nundo; i++) {
        struct Undo *u = &G.undo[i];
        if (u->graf || u->cans || u->souls || u->spots || u->things || u->zones || u->exits) undo_free(u);
        else G.undo[k++] = *u;
    }
    G.nundo = k;
    mis_drop();
    mis_load();
    for (i = 0; i < G.nmis; i++) if (G.misno[i] == no) mis_pick(i);
    G.need = 1;
}

/* mission m of the stage's written with something added (jnewmis.h). 0 done */
static int mis_add(int m, int (*add)(JMFile *f, const void *u), const void *u)
{
    JMFile f = { NULL, 0, 0, 0 };
    char rel[64];
    size_t n = 0;
    uint8_t *b = mis_bytes(G.misno[m], "bin", &n);
    int r = -1;
    if (b && !jmf_open(&f, b, n) && !add(&f, u)) {
        snprintf(rel, sizeof rel, "Mission/%s", G.mfile[m].file);
        r = s_saver(rel, f.b, f.n, s_saver_u);
    }
    free(b); jmf_free(&f);
    return r;
}
static const char s_noadd[] = "It couldn't be done: the mission's file isn't as expected, or can't be written.";

typedef struct { float line[12], places[4][3]; JZBox cam; int at, to, spawn; } NewLine;       /* its spawns' and camera's (way_places) */
static int pair_line(JMFile *f, const void *u)          /* m62 */
{
    const NewLine *l = (const NewLine *)u;
    uint8_t cam[204];
    jzone_camera(cam, &l->cam);
    return jnm_line_spawns(f, l->at, l->places[0], l->places[1], l->places[2], cam) < 0 ? -1 : 0;
}
static int add_line(JMFile *f, const void *u)
{
    NewLine l = *(const NewLine *)u;
    if (jnm_warp(f, l.line, l.to, l.spawn)) return -1;
    l.at = (int)jmf_u32(f->b + 104) - 1;        /* the last of its lines */
    return pair_line(f, &l);
}
static int open_line(JMFile *f, const void *u) { const NewLine *l = (const NewLine *)u; return jnm_line_out(f, l->at, l->to, l->spawn) || pair_line(f, u) ? -1 : 0; }

static int shut_line(JMFile *f, const void *u) { return jnm_line_shut(f, ((const NewLine *)u)->at); }

/* the spawn to come in at in a mission */
static int way_in(int no)
{
    size_t n = 0;
    uint8_t *b = mis_bytes(no, "bin", &n);
    const int k = b ? jnm_way_in(b, n) : 0;
    free(b);
    return k;
}

/* m65: a chapter's mission on the stage mission `to` plays on: of the same number, or the first that others lead to; 0 none. The chapters'
 * numbers for a stage aren't alike: 0230, 0420, 0615 are all Stg11's */
static int there_in(int ch, int to)
{
    const int st = stage_at(to);
    int i, k, best = 0, any = 0;
    if (to / 100 == ch) return to;
    if (st < 0) return 0;
    if (stage_at(100 * ch + to % 100) == st) return 100 * ch + to % 100;
    for (i = 0; i < G.things.nstage; i++) {
        const int no = G.things.stage[2 * i];
        if (no / 100 != ch || G.things.stage[2 * i + 1] != st) continue;
        if (!any || no < any) any = no;
        for (k = 0; k < G.spots.nex && G.spots.ex[k].to != no; k++) ;
        if (k < G.spots.nex && (!best || no < best)) best = no;
    }
    return best ? best : any;
}

/* the spawn of mission `to` that's where spawn sp of `from` is; else the one to come in at */
static int spawn_there(int from, int sp, int to)
{
    size_t na = 0, nb = 0;
    uint8_t *a, *b;
    float p[3], q[3];
    int k, i, r = -1;
    if (from == to || sp < 0) return sp;
    a = mis_bytes(from, "bin", &na); b = mis_bytes(to, "bin", &nb);
    if (a && b && (k = jnm_spawn(a, na, sp, p)) >= 0)
        for (i = -1; i < 100 && r < 0; i++) {   /* its own number first */
            const int at = i < 0 ? sp : i;
            if (jnm_spawn(b, nb, at, q) == k && fabsf(p[0] - q[0]) + fabsf(p[1] - q[1]) + fabsf(p[2] - q[2]) < 1) r = at;
        }
    if (r < 0) r = b ? jnm_way_in(b, nb) : 0;
    free(a); free(b);
    return r;
}

/* a mission of a chapter for a stage that has only others': a copy of one of theirs, its ways out leading to this chapter's missions.
 * Its number, 0 not made */
static int mission_for(int stage, int ch, char *msg, size_t msgn)
{
    int from = 0, no, i, bad = 0;
    char rel[64];
    size_t n = 0;
    uint8_t *b;
    JExits x = { 0 };
    JMFile f = { NULL, 0, 0, 0 };
    for (i = 0; i < G.things.nstage; i++) if (G.things.stage[2 * i + 1] == stage && G.things.stage[2 * i] < 1000) from = G.things.stage[2 * i];
    for (no = 100 * ch + 89; no > 100 * ch && stage_at(no) >= 0; no--) ;
    if (!from || no == 100 * ch) { snprintf(msg, msgn, "Chapter %d has no mission number left.", ch); return 0; }
    b = mis_bytes(from, "dat", &n);
    snprintf(rel, sizeof rel, "Mission/mssn%04d.dat", no);
    bad = !b || s_saver(rel, b, n, s_saver_u);
    free(b);
    b = mis_bytes(from, "bin", &n);
    bad = bad || !b || jexit_mission_add(&x, b, n) || jmf_open(&f, b, n);
    for (i = 0; !bad && i < x.mis[0].n; i++) {
        JXExit *e = &x.mis[0].e[i];
        const int was = from / 100 * 100 + e->to % 100, to = there_in(ch, was);
        if (e->how < 251 || e->how > 253 || !to) continue;
        e->spawn = spawn_there(was, e->spawn, to);
        e->to = to;
    }
    snprintf(rel, sizeof rel, "Mission/mssn%04d.bin", no);
    bad = bad || jexit_write(&x, 0, b, n, &f) || s_saver(rel, f.b, f.n, s_saver_u);
    jmf_free(&f); jexit_free(&x); free(b);
    if (bad) { snprintf(msg, msgn, "Mission %04d couldn't be made.", no); return 0; }
    jthing_stage(&G.things, no, stage);
    return no;
}

static int is_made(int no) { int k; const int st = stage_at(no); for (k = 0; k < JNM_STAGES; k++) if (jnm_stages[k] == st) return 1; return 0; }

/* the same for chapter ch as `to` is for its own: one is made if a stage made here has none. 0 there's none */
static int leads_in(int ch, int to)
{
    char m[128];
    const int no = there_in(ch, to);
    return no || !is_made(to) ? no : mission_for(stage_at(to), ch, m, sizeof m);
}

/* somewhere for a new way out to lead at first: a stage made here, or any other in this chapter */
static int first_place(void)
{
    const int ch = G.misno[G.mis_sel] / 100, here = stage_at(G.misno[G.mis_sel]);
    int i, k, any = 0;
    for (i = 0; i < G.things.nstage; i++) {
        const int no = G.things.stage[2 * i], st = G.things.stage[2 * i + 1];
        if (no / 100 != ch || st == here || st == 0 || no % 100 >= 90) continue;
        for (k = 0; k < JNM_STAGES; k++) if (jnm_stages[k] == st) return no;
        if (!any) any = no;
    }
    return any;
}

/* mission `to`'s ways out to mission `from`, made to come in at its spawn `in`. How many weren't so (put: they are now); -1 it can't be read or written */
static int way_back(int from, int to, int in, int put)
{
    JExits x = { 0 };
    JMFile f = { NULL, 0, 0, 0 };
    char rel[48];
    size_t n = 0;
    uint8_t *b = mis_bytes(to, "bin", &n);
    int i, k = 0, r = b && !jexit_mission_add(&x, b, n) ? 0 : -1;
    for (i = 0; !r && i < x.mis[0].n; i++) {
        JXExit *e = &x.mis[0].e[i];
        if (e->how < 251 || e->how > 253 || e->to % 100 != from % 100 || e->spawn == in) continue;
        e->spawn = in; k++;
    }
    if (!r && k && put) {
        snprintf(rel, sizeof rel, "Mission/mssn%04d.bin", to);
        r = jmf_open(&f, b, n) || jexit_write(&x, 0, b, n, &f) || s_saver(rel, f.b, f.n, s_saver_u) ? -1 : 0;
        jmf_free(&f);
    }
    jexit_free(&x);
    free(b);
    return r ? -1 : k;
}

/* the picked way out's line, in mission m: its number there; -1 it isn't one of those a change is made in, or has none like it */
static int line_in(int m)
{
    int k;
    if (m == G.mis_sel) return thing_here()->id;
    if (!in_all() || G.misno[m] >= 1000 || G.misno[G.mis_sel] >= 1000) return -1;
    k = jthing_find(&G.things, G.mis_sel, G.tsel, m);
    return k < 0 ? -1 : G.things.mis[m].now->t[k].id;
}

/* the picked way out, made here: where it leads, if made here, leads back to it. In how many missions that's so now */
static int ways_both(void)
{
    int m, n = 0;
    for (m = 0; m < G.nmis; m++) {
        const int line = line_in(m), e = line < 0 ? -1 : jexit_of(&G.exits, m, line, 0);
        const JXPair *p = e < 0 ? NULL : jexit_pair(&G.exits, m, line);
        const int to = e < 0 ? 0 : G.misno[m] / 100 * 100 + G.exits.mis[m].e[e].to % 100;
        if (p && p->in >= 0 && is_made(to)) n += way_back(G.misno[m], to, p->in, 1) > 0;
    }
    G.back_no = -1;
    return n;
}

static int line_ready(char *msg, size_t msgn)
{
    if (G.misno[G.mis_sel] >= 1000) snprintf(msg, msgn, "Only the story's missions lead to one another.");
    else if (!first_place()) snprintf(msg, msgn, "There's no mission on another stage in chapter %d.", G.misno[G.mis_sel] / 100);
    else return 1;
    return 0;
}

/* where a new line goes: at what's in the middle of the view, or some way ahead; before a wall, square to it. way: how it's crossed */
static void line_spot(float at[3], float way[3])
{
    const uint32_t under = G.hover;             /* the mouse is on the button */
    const float *v[3];
    float d[3], e[3], f[3], n[3], h, l;
    int k, hit;
    way[0] = sinf(G.yaw); way[1] = 0; way[2] = cosf(G.yaw);
    G.hover = G.idb && G.rw > 0 ? G.idb[(size_t)(G.rh / 2) * G.rw + G.rw / 2] : 0;
    hit = !surf_hit((float)G.tw / 2, (float)G.th / 2, at, v, d) && hypotf(at[0] - G.pos[0], at[2] - G.pos[2]) < 1500;
    if (hit) {
        for (k = 0; k < 3; k++) { e[k] = v[1][k] - v[0][k]; f[k] = v[2][k] - v[0][k]; }
        n[0] = e[1] * f[2] - e[2] * f[1]; n[1] = e[2] * f[0] - e[0] * f[2]; n[2] = e[0] * f[1] - e[1] * f[0];
        l = hypotf(n[0], n[2]);
        if (l > fabsf(n[1])) {                  /* a wall: 45 before it */
            if (n[0] * d[0] + n[2] * d[2] < 0) l = -l;
            if ((n[0] * way[0] + n[2] * way[2]) / l > 0.5f) { way[0] = n[0] / l; way[2] = n[2] / l; }
            at[0] -= way[0] * 45; at[2] -= way[2] * 45;
        }
        at[1] += 2;
    } else for (k = 0; k < 3; k++) at[k] = G.pos[k] + way[k] * 300;
    if (!can_height(at, &h)) at[1] -= h;
    G.hover = under;
}

/* l put in the mission shown and, opened from Stages, in each of the story's: each leading to its own chapter's. In how many; 0 none, msg says why */
enum { LN_NEW, LN_PAIR, LN_OPEN, LN_SHUT };
static int line_write(int what, const NewLine *l, char *msg, size_t msgn)
{
    static int (*const does[4])(JMFile *f, const void *u) = { add_line, pair_line, open_line, shut_line };
    int i, n = 0;
    if (G.gdirty && mis_save(msg, msgn)) return 0;
    for (i = 0; i < G.nmis; i++) {              /* the one shown first */
        const int m = !i ? G.mis_sel : i <= G.mis_sel ? i - 1 : i;
        NewLine q = *l;
        if (m != G.mis_sel && what == LN_NEW && (!in_all() || G.misno[m] >= 1000)) continue;
        if (m != G.mis_sel && what != LN_NEW) {
            int out;
            if ((q.at = line_in(m)) < 0) continue;
            out = jexit_of(&G.exits, m, q.at, 0) >= 0;
            if (out != (what != LN_OPEN) || (what == LN_PAIR && jexit_pair(&G.exits, m, q.at))) continue;
        }
        if (m != G.mis_sel && (what == LN_NEW || what == LN_OPEN)) {
            if (!(q.to = leads_in(G.misno[m] / 100, l->to))) continue;
            q.spawn = spawn_there(l->to, l->spawn, q.to);
        }
        if (!mis_add(m, does[what], &q)) n++;
        else if (!i) { snprintf(msg, msgn, "%s", s_noadd); return 0; }
    }
    mis_again();
    return n;
}

/* an upright line there, 200 wide and high, or as wide as there's room between walls */
static void line_new(char *msg, size_t msgn)
{
    NewLine l;
    float at[3], way[3], side[2];
    int i, n;
    if (!line_ready(msg, msgn)) return;
    line_spot(at, way);
    memset(&l, 0, sizeof l);
    for (i = 0; i < 2; i++) {
        const float r[3] = { i ? -way[2] : way[2], 0, i ? way[0] : -way[0] };
        side[i] = fminf(100, fmaxf(jway_clear(&G.s, ct_gone, at, r, 100), 10) + 2);
    }
    for (i = 0; i < 4; i++) {
        const float s = i == 1 || i == 2 ? -side[1] : side[0];
        l.line[3 * i] = at[0] + s * way[2]; l.line[3 * i + 1] = at[1] + (i > 1 ? 0 : 200.0f); l.line[3 * i + 2] = at[2] - s * way[0];
    }
    l.to = first_place();
    l.spawn = way_in(l.to);
    jway_places(&G.s, ct_gone, l.line, way, l.places, &l.cam);
    if (!(n = line_write(LN_NEW, &l, msg, msgn))) return;
    G.showexit = 1;
    for (i = G.things.mis[G.mis_sel].now->n - 1; i >= 0 && G.things.mis[G.mis_sel].now->t[i].kind != JT_EXIT; i--) ;
    thing_pick(i, -1);
    i = ways_both();
    snprintf(msg, msgn, "A way out is added, and saved, %s, with its spawns and camera%s. Move it with G, and choose where it leads.", in_which(n), i ? "; the way back from there leads here" : "");
}

static void line_places(NewLine *l)             /* the picked one's */
{
    float way[3];
    jthing_exit_way(&G.things, G.mis_sel, G.tsel, way);
    jway_places(&G.s, ct_gone, jthing_points(&G.things, G.mis_sel, G.tsel), way, l->places, &l->cam);
}

/* m62: a way out without them given its spawns */
static void line_paired(char *msg, size_t msgn)
{
    NewLine l;
    const int sel = G.tsel;
    int n;
    memset(&l, 0, sizeof l);
    l.at = thing_here()->id;
    line_places(&l);
    if (!(n = line_write(LN_PAIR, &l, msg, msgn))) return;
    thing_pick(sel, -1);
    snprintf(msg, msgn, "It has its spawns and camera now%s. It's saved, %s.", ways_both() ? ", and the way back from there leads here" : "", in_which(n));
}

/* the picked line, which does something else, made a way out */
static void line_opened(char *msg, size_t msgn)
{
    NewLine l;
    const int sel = G.tsel;
    int n;
    if (!thing_here() || !line_ready(msg, msgn)) return;
    memset(&l, 0, sizeof l);
    l.at = thing_here()->id; l.to = first_place(); l.spawn = way_in(l.to);
    line_places(&l);
    if (!(n = line_write(LN_OPEN, &l, msg, msgn))) return;
    thing_pick(sel, -1);
    ways_both();
    snprintf(msg, msgn, "It's a way out now, and saved, %s. Choose where it leads.", in_which(n));
}

/* the picked way out, shut: the line stays, and does nothing */
static void line_shut(char *msg, size_t msgn)
{
    NewLine l;
    const int sel = G.tsel;
    int n;
    if (!thing_here()) return;
    memset(&l, 0, sizeof l);
    l.at = thing_here()->id;
    if (!(n = line_write(LN_SHUT, &l, msg, msgn))) return;
    thing_pick(sel, -1);
    snprintf(msg, msgn, "It leads nowhere now, and it's saved, %s.", in_which(n));
}

/* exit e of the one shown leads to mission `to`; the same line's in the others that led to the same place, to their own chapter's */
static void exit_to(int e, int to, int spawn, int first, char *msg, size_t msgn)
{
    const int ch = G.misno[G.mis_sel] / 100, was = 100 * ch + G.exits.mis[G.mis_sel].e[e].to % 100;
    int m, k, n = 1, none = 0;
    if (first && exits_snap()) return;
    for (m = 0; m < G.nmis; m++) {
        const int line = m == G.mis_sel ? -1 : line_in(m), c = G.misno[m] / 100;
        int x, dest;
        for (k = 0; line >= 0 && (x = jexit_of(&G.exits, m, line, k)) >= 0 && stage_at(100 * c + G.exits.mis[m].e[x].to % 100) != stage_at(was); k++) ;
        if (line < 0 || x < 0) continue;
        if (!(dest = leads_in(c, to))) { none++; continue; }
        jexit_set(&G.exits, m, x, dest, spawn_there(to, spawn, dest), stage_at(dest) != stage_at(G.misno[m]));
        n++;
    }
    jexit_set(&G.exits, G.mis_sel, e, to, spawn, stage_at(to) != stage_at(G.misno[G.mis_sel]));
    snprintf(msg, msgn, "It leads to mission %04d, spawn %d, now", to, spawn);
    if (n > 1) snprintf(msg + strlen(msg), msgn - strlen(msg), ", and to its like in %d other mission%s", n - 1, n == 2 ? "" : "s");
    if (none) snprintf(msg + strlen(msg), msgn - strlen(msg), " (%d of another chapter that has none of that stage: as before)", none);
    snprintf(msg + strlen(msg), msgn - strlen(msg), ". Save to keep it.");
    G.gdirty = 1; G.leave_ask = 0; G.need = 1;
}

/* the stage's files and its missions': what changed */
static int save_all(char *msg, size_t msgn)
{
    char gm[300];
    int r = 0, g;
    graf_drop(gm, sizeof gm);                   /* m46: one that's being moved stays where it is */
    can_drop(gm, sizeof gm);
    soul_drop(gm, sizeof gm);
    spot_drop(gm, sizeof gm);
    if (G.tgrab) thing_drop(gm, sizeof gm);
    zone_drop(gm, sizeof gm);
    g = G.gdirty;
    if (g) r = mis_save(gm, sizeof gm);
    if (G.dirty) {
        r |= ed_save(msg, msgn);
        if (g) { size_t l = strlen(msg); snprintf(msg + l, msgn - l, " %s", gm); }
    } else if (g) snprintf(msg, msgn, "%s", gm);
    return r;
}

/* ---- m60: the collision's shape: faces taken out, corners moved, a box cut out or put in (jshape.h) ----
 * Each change is made in the stage's files and the stage read again, so what's picked is always as in them;
 * undoing one puts the files back as they were. */

#define SHAPE_UNDO 32
typedef struct { char file[64]; uint8_t *d; size_t n; } ShapeFile;
typedef struct { ShapeFile f[66]; int n; } ShapeWas;
static ShapeWas s_swas[SHAPE_UNDO];
static int s_nswas, s_sagain;                   /* s_sagain: the same stage read again: they stay */

static void shape_free(ShapeWas *w) { int i; for (i = 0; i < w->n; i++) free(w->f[i].d); memset(w, 0, sizeof *w); }
static void shape_forget(void) { if (!s_sagain) while (s_nswas > 0) shape_free(&s_swas[--s_nswas]); }

static void shape_clear(void)                   /* nothing picked */
{
    free(G.spick); G.spick = NULL;
    G.nspick = G.scor = G.sgrab = G.sbox = G.bgrab = 0;
    G.slike = -1;
    G.need = 1;
}

/* the stage read again from its files, seen from the same place with the same things shown. 0, -1 it's closed */
static int stage_again(char *msg, size_t msgn)
{
    const float cam[6] = { G.pos[0], G.pos[1], G.pos[2], G.yaw, G.pitch, G.speed };
    const int on[] = { G.vis, G.see, G.prop, G.shadow, G.shadows, G.coll, G.rail, G.rbytype, G.showmis, G.edit, G.mistab, G.brush, G.bhow, G.shape, G.showcars };
    const int no = G.mis_done && G.mis_sel >= 0 && G.mis_sel < G.nmis ? G.misno[G.mis_sel] : -1;
    int surf[JST_NSURF], r, *const lit[2] = { G.lit[0], G.lit[1] };
    char dir[sizeof G.dir], name[sizeof G.sname];
    memcpy(surf, G.surf, sizeof surf);
    snprintf(dir, sizeof dir, "%s", G.dir);
    snprintf(name, sizeof name, "%s", G.sname);
    shape_clear();
    s_sagain = 1;
    r = s3d_open(dir, name, msg, msgn);
    s_sagain = 0;
    if (r) return -1;
    if (no >= 0) s3d_set_mission(no, 0);
    memcpy(G.surf, surf, sizeof surf);
    memcpy(G.pos, cam, 12); G.yaw = cam[3]; G.pitch = cam[4]; G.speed = cam[5];
    G.vis = on[0]; G.see = on[1]; G.prop = on[2]; G.shadow = on[3]; G.shadows = on[4]; G.coll = on[5]; G.rail = on[6]; G.rbytype = on[7];
    G.showmis = on[8]; G.edit = on[9]; G.lit[0] = lit[0]; G.lit[1] = lit[1]; G.mistab = on[10]; G.brush = on[11]; G.bhow = on[12]; G.shape = on[13]; G.showcars = on[14];
    G.need = 1;
    return 0;
}

static void shape_set(int on, char *msg, size_t msgn)
{
    if (on == G.shape) return;
    if (on) {
        if (G.dirty || G.gdirty) { snprintf(msg, msgn, "Save first (Ctrl+S): this changes the stage's files, and they have to be as shown."); return; }
        if (G.brush) brush_set(0);
        if ((G.nundo || G.split) && stage_again(msg, msgn)) return;       /* saved since: the pieces as they are in the files now */
        brush_set(1);
        G.shape = 1;
        shape_clear();
    } else {
        G.shape = 0;
        shape_clear();
        if (G.brush) brush_set(0);
    }
}

/* the picked faces' corners, each place once: how many */
static int shape_corners(float (*p)[3], int most)
{
    int i, k, j, n = 0;
    for (i = 0; G.nspick && i < G.s.nct; i++) {
        if (!G.spick[i]) continue;
        for (k = 0; k < 3; k++) {
            const float *q = G.s.cp + (size_t)G.s.cix[3 * i + k] * 3;
            for (j = 0; j < n; j++) if (fabsf(p[j][0] - q[0]) + fabsf(p[j][1] - q[1]) + fabsf(p[j][2] - q[2]) < 0.03f) break;
            if (j < n) continue;
            if (n == most) return n;
            memcpy(p[n++], q, 12);
        }
    }
    return n;
}
#define SHAPE_CORNERS 64

static void shape_pick(int t, int more)         /* what a click on triangle t takes; more: with those picked, or out of them */
{
    int i, all = 1;
    brush_mark(t);
    if (!G.nmark || !G.cmark) return;
    if (!G.spick && !(G.spick = (uint8_t *)calloc((size_t)G.s.nct + 1, 1))) return;
    for (i = 0; i < G.s.nct; i++) if (G.cmark[i] && !G.spick[i]) all = 0;
    if (!more) memset(G.spick, 0, (size_t)G.s.nct);
    for (G.nspick = i = 0; i < G.s.nct; i++) { if (G.cmark[i]) G.spick[i] = (uint8_t)(!more || !all); G.nspick += G.spick[i]; }
    G.slike = G.ctm ? G.ctm[t] : -1;
    G.scor = G.sgrab = 0;
    G.need = 1;
}

/* where the box goes for a place on a surface: a wall's foot there and into it, or on a floor and the way the view looks */
static void shape_box_at(const float at[3], const float n[3])
{
    G.sbx.at[0] = at[0]; G.sbx.at[1] = at[1]; G.sbx.at[2] = at[2];
    if (fabsf(n[1]) < 0.7f) {
        const float out[3] = { at[0] + 5 * n[0], at[1] + 1, at[2] + 5 * n[2] };
        float y;
        G.sbx.yaw = atan2f(-n[0], -n[2]) * 180 / 3.14159265f;
        G.sbx.at[1] = jg_ground(&G.s, out, 200, &y) ? at[1] - G.sbx.h / 2 : y;
    }
    G.need = 1;
}
static void shape_box_new(void)
{
    if (G.sbx.w < 1) { G.sbx.w = 80; G.sbx.h = 60; G.sbx.d = 80; G.sseen = 1; }
    G.sbx.yaw = G.yaw * 180 / 3.14159265f;
    shape_box_at(G.shit, G.snrm);
    G.sbox = 1;
}

/* the nearest visible stage face a line from a goes through within len; its triangle, -1 */
static int shape_seen_at(const float a[3], const float d[3], float len)
{
    int i, k, best = -1;
    for (i = 0; i < G.s.nt; i++) {
        const float *v[3];
        float e1[3], e2[3], pv[3], tv[3], qv[3], det, x, y, t;
        if (G.s.tkind[i] != JST_T_STAGE || !G.s.tgroup || G.s.tgroup[i] < 0) continue;
        for (k = 0; k < 3; k++) v[k] = G.s.p + (size_t)G.s.ix[3 * i + k] * 3;
        for (k = 0; k < 3; k++) { e1[k] = v[1][k] - v[0][k]; e2[k] = v[2][k] - v[0][k]; tv[k] = a[k] - v[0][k]; }
        pv[0] = d[1] * e2[2] - d[2] * e2[1]; pv[1] = d[2] * e2[0] - d[0] * e2[2]; pv[2] = d[0] * e2[1] - d[1] * e2[0];
        det = e1[0] * pv[0] + e1[1] * pv[1] + e1[2] * pv[2];
        if (fabsf(det) < 1e-6f) continue;
        x = (tv[0] * pv[0] + tv[1] * pv[1] + tv[2] * pv[2]) / det;
        qv[0] = tv[1] * e1[2] - tv[2] * e1[1]; qv[1] = tv[2] * e1[0] - tv[0] * e1[2]; qv[2] = tv[0] * e1[1] - tv[1] * e1[0];
        y = (d[0] * qv[0] + d[1] * qv[1] + d[2] * qv[2]) / det;
        t = (e2[0] * qv[0] + e2[1] * qv[1] + e2[2] * qv[2]) / det;
        if (x < 0 || y < 0 || x + y > 1 || t < 0 || t > len) continue;
        len = t; best = i;
    }
    return best;
}

/* what the box's own sides look like: the ground it's on, a passage's what's before it (made to repeat: a wall's picture often has
 * signs in it), or else the wall. Its triangle, -1 none near */
static int shape_look(int block, JSLook *l)
{
    const float a = G.sbx.yaw * 3.14159265f / 180, r[3] = { cosf(a), 0, -sinf(a) }, f[3] = { sinf(a), 0, cosf(a) }, down[3] = { 0, -1, 0 };
    static const float high[5] = { 0.5f, 0.25f, 0.75f, 0.1f, 0.9f };
    int t = -1, i, j, k, floor = 1;
    memset(l, 0, sizeof *l);
    for (i = 0; i < 30 && t < 0; i++) {
        float p[3];
        floor = i < 15;
        for (k = 0; k < 3; k++) p[k] = G.sbx.at[k] + r[k] * ((float)(i / 5 % 3 == 2 ? -1 : i / 5 % 3) * 0.35f * G.sbx.w);
        if (floor) { for (k = 0; k < 3; k++) p[k] += f[k] * (block ? high[i % 5] * G.sbx.d : -8 - 6.0f * (float)(i % 5)); p[1] += 8; t = shape_seen_at(p, down, 60); }
        else { for (k = 0; k < 3; k++) p[k] -= f[k] * 12; p[1] += high[i % 5] * G.sbx.h; t = shape_seen_at(p, f, 40); }
    }
    if (t < 0) return -1;
    {
        const uint32_t *ix = G.s.ix + 3 * (size_t)t;
        const float *p0 = G.s.p + 3 * (size_t)ix[0], *u0 = G.s.uv + 2 * (size_t)ix[0];
        float e[2][2], w[2][2], det, up[3] = { 0, 1, 0 };
        if (floor) memcpy(up, f, 12);
        for (i = 0; i < 2; i++) {
            const float *p = G.s.p + 3 * (size_t)ix[i + 1], *u = G.s.uv + 2 * (size_t)ix[i + 1];
            e[i][0] = e[i][1] = 0;
            for (k = 0; k < 3; k++) { e[i][0] += (p[k] - p0[k]) * r[k]; e[i][1] += (p[k] - p0[k]) * up[k]; }
            for (j = 0; j < 2; j++) w[i][j] = u[j] - u0[j];
        }
        det = e[0][0] * e[1][1] - e[0][1] * e[1][0];
        for (j = 0; j < 2; j++) {
            l->uv0[j] = u0[j];
            l->right[j] = fabsf(det) > 1e-3f ? (w[0][j] * e[1][1] - w[1][j] * e[0][1]) / det : j ? 0 : 1.0f / 64;
            l->up[j] = fabsf(det) > 1e-3f ? (w[1][j] * e[0][0] - w[0][j] * e[1][0]) / det : j ? -1.0f / 64 : 0;
        }
        l->group = G.s.tgroup[t];
    }
    return t;
}

static uint8_t *shape_read(const char *file, size_t *n)
{
    char p[2048];
    pjoin(p, G.dir, file);
    return (uint8_t *)read_file(p, n);
}

/* one file of a change: written, what it was kept in w. 0, -1 */
static int shape_write(ShapeWas *w, const char *file, uint8_t *was, size_t wasn, const uint8_t *now, size_t n)
{
    ShapeFile *f = &w->f[w->n];
    if (now && n == wasn && !memcmp(was, now, n)) { free(was); return 0; }
    if (!now || w->n >= 66 || !s_saver) { free(was); return -1; }
    snprintf(f->file, sizeof f->file, "%s", file);
    f->d = was; f->n = wasn;
    w->n++;
    return s_saver(file, now, n, s_saver_u) ? -1 : 0;
}
static int shape_back(ShapeWas *w)
{
    int i, bad = 0;
    for (i = w->n - 1; i >= 0; i--) bad |= s_saver(w->f[i].file, w->f[i].d, w->f[i].n, s_saver_u);
    shape_free(w);
    return bad;
}

enum { SH_DELETE, SH_MOVE, SH_BOX };
static int shape_do(int what, int sides, char *msg, size_t msgn)
{
    char err[300] = "";
    JSBin b;
    ShapeWas w;
    size_t n = 0, wn = 0;
    uint8_t *was, *now = NULL;
    int r = -1, i, t, bare = 0;
    memset(&w, 0, sizeof w);
    if (!G.shape || !G.ed_ok || !s_saver || ((G.dirty || G.gdirty) && save_all(msg, msgn))) return -1;
    if (!(was = shape_read(G.s.binfile, &n)) || jsb_parse(was, n, &b, err, sizeof err)) { free(was); snprintf(msg, msgn, "%s can't be read. %s", G.s.binfile, err); return -1; }
    if (what == SH_DELETE && G.nspick) {
        JSFace *f = (JSFace *)malloc(sizeof *f * (size_t)G.nspick);
        int nf = 0;
        for (i = 0; f && i < G.s.nct; i++) if (G.spick[i] && G.ctm && G.ctm[i] >= 0) { f[nf].model = G.ctm[i]; f[nf++].tri = G.s.ctsi[i]; }
        r = f && !jsh_delete(&b, f, nf) ? nf : -1;
        free(f);
    } else if (what == SH_MOVE && G.scor) r = jsh_move(&b, G.sfrom, G.sto);
    else if (what == SH_BOX && G.sbox) {
        r = jsh_box(&b, &G.sbx, sides, G.slike);
        if (r >= 0 && sides != JSH_BLOCK) { i = jsh_area(&b, &G.sbx); r = i < 0 ? -1 : r + i; }
    }
    if (r > 0) now = jsb_write(&b, 0, &wn);
    jsb_free(&b);
    if (now) {                                  /* read back and written again: its lists in the order of the models, as the game's */
        uint8_t *first = now;
        now = jsb_parse(first, wn, &b, err, sizeof err) ? NULL : jsb_write(&b, 0, &wn);
        if (now) jsb_free(&b);
        free(first);
    }
    if (r <= 0) {
        free(was);
        snprintf(msg, msgn, r ? "It couldn't be done: no memory, or no room left in the stage." : "Nothing there to change.");
        if (what != SH_BOX || r) return -1;
    } else r = shape_write(&w, G.s.binfile, was, n, now, wn);
    free(now);
    if (!r && what == SH_BOX && G.sseen) {
        JSLook look;
        t = sides ? shape_look(sides == JSH_BLOCK, &look) : -1;
        bare = sides && t < 0;
        for (i = 0; i < 64 && i < G.s.ndat && !r; i++) {
            JSDat d;
            int m = -1, k, c;
            if (!G.s.datfile[i][0] || !(was = shape_read(G.s.datfile[i], &n))) continue;
            if (jsd_parse(was, n, &d, err, sizeof err)) { free(was); r = -1; break; }
            for (k = 0; t >= 0 && k < G.s.nmodel; k++) if (G.s.models[k].dat == i && t >= G.s.models[k].t0 && t < G.s.models[k].t0 + G.s.models[k].nt) m = k;
            if (m >= 0) {                       /* its corner's bytes, from the file */
                const JSModel *md = &G.s.models[m];
                const uint8_t *D = was + md->doff, *mh = D + 16 + jmf_u32(D + 16);
                const uint32_t vs = jmf_u32(mh + 12);
                const size_t at = (size_t)(D + 16 - was) + jmf_u32(mh) + (size_t)(G.s.ix[3 * (size_t)t] - (uint32_t)md->v0) * vs;
                look.model = md->id;
                if (vs > 64 || at + vs > n) m = -1; else memcpy(look.vert, was + at, vs);
            }
            c = jsh_seen(&d, &G.sbx, sides, m >= 0 ? &look : NULL);
            now = c > 0 ? jsd_write(&d, &wn) : NULL;
            jsd_free(&d);
            if (c < 0) { free(was); r = -1; }
            else if (!c) free(was);
            else r = shape_write(&w, G.s.datfile[i], was, n, now, wn);
            free(now);
        }
    }
    if (r < 0) { shape_back(&w); snprintf(msg, msgn, "It couldn't be done: the stage's files are as they were. %s", err); return -1; }
    if (!w.n) return 0;
    if (s_nswas == SHAPE_UNDO) { shape_free(&s_swas[0]); memmove(&s_swas[0], &s_swas[1], sizeof s_swas[0] * (SHAPE_UNDO - 1)); s_nswas--; }
    s_swas[s_nswas++] = w;
    if (stage_again(msg, msgn)) return -1;
    snprintf(msg, msgn, "%s, and saved. Undo (Ctrl+Z) puts it back.%s", what == SH_DELETE ? "Deleted" : what == SH_MOVE ? "Moved" : sides == JSH_BLOCK ? "The block is there" : "Cut out",
             bare ? " Nothing seen was near to take a look from: its sides are there, but not seen." : "");
    return 0;
}

static int shape_undo(void)
{
    static char m[300];
    int bad;
    if (!s_nswas || !s_saver) return 0;
    if (G.dirty || G.gdirty) save_all(m, sizeof m);         /* what was undone after it */
    bad = shape_back(&s_swas[--s_nswas]);
    return !stage_again(m, sizeof m) && !bad;
}

/* the picked corner under the mouse, within 9 pixels. 1 found */
static int shape_corner_at(float mx, float my, float out[3])
{
    float p[SHAPE_CORNERS][3], x, y, bd = 81;
    int i, hit = 0;
    const int n = G.sbox ? 0 : shape_corners(p, SHAPE_CORNERS);
    for (i = 0; i < n; i++)
        if (!ed_screen(p[i], &x, &y) && (x - mx) * (x - mx) + (y - my) * (y - my) < bd) { bd = (x - mx) * (x - mx) + (y - my) * (y - my); memcpy(out, p[i], 12); hit = 1; }
    return hit;
}

static void shape_faces(const float d[3], float n[3])       /* the surface under the mouse's way, on the side it's seen from */
{
    int k;
    ct_normal((int)(G.hover & 0x0FFFFFFFu), n);
    if (n[0] * d[0] + n[1] * d[1] + n[2] * d[2] > 0) for (k = 0; k < 3; k++) n[k] = -n[k];
}

static void shape_click(float mx, float my, int more, char *msg, size_t msgn)
{
    const float *v[3];
    float d[3], at[3];
    if (G.bgrab) { G.bgrab = 0; G.need = 1; return; }
    if (G.sgrab) { G.sgrab = 0; shape_do(SH_MOVE, 0, msg, msgn); return; }
    if (!more && shape_corner_at(mx, my, at)) { G.scor = 1; memcpy(G.sfrom, at, 12); memcpy(G.sto, at, 12); G.need = 1; return; }
    if (G.sbox || (G.hover >> 28) != ID_COLL || surf_hit(mx, my, at, v, d)) return;
    memcpy(G.shit, at, 12);
    shape_faces(d, G.snrm);
    shape_pick((int)(G.hover & 0x0FFFFFFFu), more);
}

static void shape_follow(float mx, float my)    /* what's being moved, to the mouse */
{
    const float *v[3];
    float d[3], at[3], n[3];
    if (G.sgrab) {
        if (!ed_ray_y(mx, my, G.sto[1], at) && hypotf(at[0] - G.sto[0], at[2] - G.sto[2]) > 0.01f) { G.sto[0] = at[0]; G.sto[2] = at[2]; G.need = 1; }
    } else if (G.bgrab && (G.hover >> 28) == ID_COLL && !surf_hit(mx, my, at, v, d)) {
        shape_faces(d, n);
        if (fabsf(at[0] - G.shit[0]) + fabsf(at[1] - G.shit[1]) + fabsf(at[2] - G.shit[2]) < 0.05f) return;
        memcpy(G.shit, at, 12);
        G.slike = G.ctm ? G.ctm[G.hover & 0x0FFFFFFFu] : G.slike;
        shape_box_at(at, n);
    }
}

static int shape_escape(void)                   /* one step back; 0 there's none */
{
    if (G.bgrab) G.bgrab = 0;
    else if (G.sbox) G.sbox = 0;
    else if (G.sgrab) { G.sgrab = 0; memcpy(G.sto, G.sfrom, 12); }
    else if (G.scor) G.scor = 0;
    else if (G.nspick) shape_clear();
    else return 0;
    G.need = 1;
    return 1;
}

static void shape_draw(const float f[3], const float r[3], const float u[3], int thick)
{
    float p[SHAPE_CORNERS][3], v[8][3];
    int i, k, n;
    if (G.sbox) {
        jsh_corners(&G.sbx, v);
        s_line_over = 1;                        /* it's mostly in a wall */
        box3(v, f, r, u, 255, 150, 30);
        line3(v[0], v[3], f, r, u, 255, 230, 40, thick); line3(v[1], v[2], f, r, u, 255, 230, 40, thick);      /* its front */
        for (i = 0; i < 4; i++) { static const uint8_t e[4][2] = { { 0, 1 }, { 1, 3 }, { 3, 2 }, { 2, 0 } }; line3(v[e[i][0]], v[e[i][1]], f, r, u, 255, 230, 40, thick + 1); }
        s_line_over = 0;
        return;
    }
    n = shape_corners(p, SHAPE_CORNERS);
    for (i = 0; i < n; i++) diamond(p[i], 2.0f, f, r, u, G.scor && !memcmp(p[i], G.sfrom, 12) ? s_yellow : s_white);
    for (i = 0; G.scor && memcmp(G.sfrom, G.sto, 12) && i < G.s.nct; i++)      /* its faces as they'd be */
        for (k = 0; k < 3; k++) {
            const float *a = G.s.cp + (size_t)G.s.cix[3 * i + k] * 3;
            int j;
            if (fabsf(a[0] - G.sfrom[0]) + fabsf(a[1] - G.sfrom[1]) + fabsf(a[2] - G.sfrom[2]) > 0.03f) continue;
            for (j = 1; j < 3; j++) line3(G.sto, G.s.cp + (size_t)G.s.cix[3 * i + (k + j) % 3] * 3, f, r, u, 255, 230, 40, thick);
        }
}

/* mission k of the stage's, by name */
static const char *mis_label(int k, char *out, size_t n)
{
    char lb[96];
    const int no = G.misno[k], g = jp_mission_group(no);
    jp_mission_label(no, G.sname, lb, sizeof lb);
    if (g >= 1 && g <= 9) snprintf(out, n, "%04d Ch. %d: %s", no, g, lb);
    else snprintf(out, n, "%04d %s", no, lb);
    return out;
}

static const char *graf_text(int i, char *out, size_t n)
{
    const JTag *t = &G.graf.tag[i];
    char no[24] = "";
    if (t->id >= 0) snprintf(no, sizeof no, " %d", t->id);
    snprintf(out, n, "Graffiti%s: %s%s, %d spray%s", no, t->type < 5 ? "size " : "", jg_type[t->type], t->marks, t->marks == 1 ? "" : "s");
    return out;
}

/* m47 (tests): graffiti i cut again where it is, against the paint it had: the area of each, and how much of each is on the other */
static void graf_cut_test(int i)
{
    float w, h, on[2], ar[2] = { 0, 0 }, got;
    const int c = jg_copy(&G.graf, i);
    const JTag *a, *b;
    JGSpot s;
    int k;
    char gt[128];
    if (c < 0) return;
    a = &G.graf.tag[i]; b = &G.graf.tag[c];
    if (a->nv && !jg_size(a, &w, &h) && !jg_spot(&G.graf, i, &s)) {
        const uint64_t t0 = SDL_GetPerformanceCounter();
        got = jg_cut(&G.graf.tag[c], &G.s, &s);
        const float ms = (float)(1000.0 * (double)(SDL_GetPerformanceCounter() - t0) / (double)SDL_GetPerformanceFrequency());
        for (k = 0; k < 2; k++) {
            const JTag *t = k ? b : a;
            int q;
            for (q = 0; q + 2 < t->nv; q += 3) {
                const float *p = t->paint + 3 * q;
                float e[3], f[3], n[3];
                int z;
                for (z = 0; z < 3; z++) { e[z] = p[3 + z] - p[z]; f[z] = p[6 + z] - p[z]; }
                n[0] = e[1] * f[2] - e[2] * f[1]; n[1] = e[2] * f[0] - e[0] * f[2]; n[2] = e[0] * f[1] - e[1] * f[0];
                ar[k] += sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]) / 2;
            }
        }
        on[0] = jg_on(a, b, 0.1f); on[1] = jg_on(b, a, 0.1f);
        if (got >= 0) {                              /* m48: its marks laid out here again, against the game's: how far apart, at most and on average */
            float p[3], q[3], d, most = 0, sum = 0;
            jg_marks(&G.graf.tag[c], &G.s);
            for (k = 0; !jg_mark_at(a, k, p) && !jg_mark_at(b, k, q); k++) {
                d = sqrtf((p[0] - q[0]) * (p[0] - q[0]) + (p[1] - q[1]) * (p[1] - q[1]) + (p[2] - q[2]) * (p[2] - q[2]));
                sum += d; most = d > most ? d : most;
            }
            printf("marks %s: apart %.1f, at most %.1f; zone's height %.0f, the game's %.0f\n", graf_text(i, gt, sizeof gt), sum / (float)k, most,
                   fabsf(b->geo[10] - b->geo[1]), fabsf(a->geo[10] - a->geo[1]));
        }
        printf("cut %s: found %.3f, triangles %d -> %d, area %.0f -> %.0f, the game's on it %.3f, it on the game's %.3f, %.1f ms\n", graf_text(i, gt, sizeof gt), got, a->nv / 3, b->nv / 3, ar[0], ar[1], on[0], on[1], ms);
    }
    jg_drop_last(&G.graf);
}

/* m28 (tests): edits by script: "move K dx dy dz; turn K deg; del K; copy K; undo; save" */
/* (tests) the kind of what's picked, edited */
static void tool_of_pick(void)
{
    G.edit = thing_here() ? (thing_here()->kind == JT_EXIT ? ED_WAYS : thing_here()->kind == JT_FALL ? ED_SPAWNS : ED_TRAFFIC) : zone_here() ? (zone_here()->kind == JZ_NAME ? ED_WAYS : ED_CAMS)
             : spot_here() ? ED_SPAWNS : soul_here() ? ED_SOULS : G.csel >= 0 ? ED_CANS : G.gsel >= 0 ? ED_GRAF : G.rsel >= 0 || G.draw ? ED_RAILS : G.brush ? ED_COLL
             : G.sel >= 0 || G.npset ? ED_MAP : G.edit;
}

void s3d_test_edit(const char *script, char *msg, size_t msgn)
{
    char buf[8192], *tok, *save = NULL;
    snprintf(buf, sizeof buf, "%s", script);
    for (tok = strtok_r(buf, ";", &save); tok; way_follow(), tool_of_pick(), tok = strtok_r(NULL, ";", &save)) {
        int k = -1, j, k4;
        float a = 0, b2 = 0, c = 0, d = 0;
        while (*tok == ' ') tok++;
        if (sscanf(tok, "move %d %f %f %f", &k, &a, &b2, &c) == 4 && k >= 0 && k < G.s.nprop) {
            ed_snap(); G.s.props[k].r[9] += a; G.s.props[k].r[10] += b2; G.s.props[k].r[11] += c; ed_changed(k); G.sel = k;
        } else if (sscanf(tok, "turn %d %f", &k, &a) == 2 && k >= 0 && k < G.s.nprop) { ed_snap(); ed_turn(k, a); G.sel = k; }
        else if (sscanf(tok, "del %d", &k) == 1 && k >= 0 && k < G.s.nprop) ed_delete(k);
        else if (sscanf(tok, "copy %d", &k) == 1 && k >= 0 && k < G.s.nprop) ed_copy(k);
        else if (!strncmp(tok, "undo", 4)) ed_undo();
        else if (!strncmp(tok, "hon", 3)) shape_set(1, msg, msgn);      /* m60 */
        else if (sscanf(tok, "hpick %d %d %d", &k, &j, &G.bhow) == 3 && k >= 0 && k < G.s.nct) { G.bat = -1; shape_pick(k, j); printf("picked %d\n", G.nspick); }
        else if (!strncmp(tok, "hdel", 4)) shape_do(SH_DELETE, 0, msg, msgn);
        else if (sscanf(tok, "hcor %d %f %f %f", &k, &a, &b2, &c) == 4) {
            float p[SHAPE_CORNERS][3];
            const int n = shape_corners(p, SHAPE_CORNERS);
            if (k < n) { G.scor = 1; memcpy(G.sfrom, p[k], 12); G.sto[0] = p[k][0] + a; G.sto[1] = p[k][1] + b2; G.sto[2] = p[k][2] + c; shape_do(SH_MOVE, 0, msg, msgn); }
        } else if (!strncmp(tok, "hbox ", 5)) {
            JSBox *x = &G.sbx;
            G.sbox = sscanf(tok, "hbox %f %f %f %f %f %f %f %d", &x->at[0], &x->at[1], &x->at[2], &x->yaw, &x->w, &x->h, &x->d, &G.slike) == 8;
        } else if (sscanf(tok, "hcut %d %d", &k, &j) == 2) { G.sseen = j; shape_do(SH_BOX, k, msg, msgn); }
        else if (!strncmp(tok, "save", 4)) save_all(msg, msgn);
        else if (sscanf(tok, "graf %d", &k) == 1) { G.showgraf = 1; if (s3d_set_mission(k, 1)) printf("no mission %d here\n", k); }   /* (tests) m42, m43 */
        else if (sscanf(tok, "gsel %d", &k) == 1) G.gsel = k;
        else if (sscanf(tok, "gput %d %f %f %f", &k, &a, &b2, &c) == 4) {       /* m46: moved by so much, as it's turned */
            G.gsel = k;
            if (!graf_begin(msg, msgn)) {
                G.gspot.at[0] += a; G.gspot.at[1] += b2; G.gspot.at[2] += c;
                jg_place(&G.graf, G.gsel, G.gfrom, &G.gspot, &G.s); graf_changed("Moved", msg, msgn);
            }
        }
        else if (sscanf(tok, "gsize %d", &k) == 1) graf_size(k, msg, msgn);     /* m49: the picked one */
        else if (sscanf(tok, "gturn %f", &a) == 1) graf_nudge(a, 0, msg, msgn);
        else if (sscanf(tok, "gup %f", &a) == 1) graf_nudge(0, a, msg, msgn);
        else if (sscanf(tok, "csel %d", &k) == 1) can_pick(k);      /* m51 */
        else if (sscanf(tok, "cmove %f %f %f", &a, &b2, &c) == 3) { const float dv[3] = { a, b2, c }; can_edit(dv, -1, 0, msg, msgn); }
        else if (sscanf(tok, "ctype %d", &k) == 1) can_edit(NULL, k, 0, msg, msgn);
        else if (sscanf(tok, "cup %f", &a) == 1) G.cup = a;
        else if (sscanf(tok, "usel %d", &k) == 1) soul_pick(k);     /* m54 */
        else if (sscanf(tok, "uput %f %f %f", &a, &b2, &c) == 3) {
            const float at[3] = { a, b2, c };
            JSl *so = soul_here();
            if (so) { soul_grab(); k = jsoul_place(so, &G.ufrom, at, &G.s); G.ugrab = 2; soul_drop(msg, msgn); printf("soul placed: %d, seen %d\n", k, jsoul_seen(so, &G.s)); }
        }
        else if (sscanf(tok, "uturn %f", &a) == 1) soul_edit(0, a, msg, msgn);
        else if ((!strncmp(tok, "tsel", 4) || !strncmp(tok, "tnew", 4)) && G.mis_sel < 0) ;     /* no mission */
        else if (sscanf(tok, "tsel %d %d %d", &j, &k, &k4) == 3) {  /* m57: the k-th of a kind, a point of it */
            const JTSet *ts = G.things.mis[G.mis_sel].now;
            int ti;
            G.showwarp = G.showparked = G.showped = 1;
            for (ti = 0; ti < ts->n && (ts->t[ti].kind != j || k--); ti++) ;
            if (ti < ts->n) thing_pick(ti, k4 < ts->t[ti].n ? k4 : -1);
        }
        else if (sscanf(tok, "tmove %f %f %f", &a, &b2, &c) == 3) {
            const float dv[3] = { a, b2, c };
            if (thing_here() && !thing_snap()) { jthing_move(&G.things, G.mis_sel, G.tsel, G.tpt, dv); if (thing_here()->kind == JT_CAR) car_settle(); thing_changed("Moved", msg, msgn); }
        }
        else if (sscanf(tok, "tturn %f", &a) == 1) thing_edit(0, a, msg, msgn);
        else if (sscanf(tok, "tsize %d %f", &k, &a) == 2) { if (thing_here() && !thing_snap()) { jthing_size(&G.things, G.mis_sel, G.tsel, k, a); thing_changed("Resized", msg, msgn); } }
        else if (sscanf(tok, "ttype %d %d", &k, &j) == 2) { if (thing_here() && !thing_snap()) { jthing_set_type(&G.things, G.mis_sel, G.tsel, k, j); thing_changed("Changed", msg, msgn); } }
        else if (sscanf(tok, "tnew %d %f %f %f", &k, &a, &b2, &c) == 4) {
            G.showparked = G.showped = 1;
            thing_new(k, msg, msgn);
            if (G.tgrab) { const float dv[3] = { a, b2 + 100000, c }; jthing_move(&G.things, G.mis_sel, G.tsel, -1, dv); G.tgrab = 2; thing_drop(msg, msgn); }
        }
        else if (!strncmp(tok, "tcopy", 5)) { thing_more(msg, msgn); if (G.tgrab) { const float dv[3] = { 30, 0, 30 }; jthing_move(&G.things, G.mis_sel, G.tsel, -1, dv); G.tgrab = 2; thing_drop(msg, msgn); } }
        else if (!strncmp(tok, "tpoint", 6)) { thing_point_new(msg, msgn); if (G.tgrab) { G.tgrab = 2; thing_drop(msg, msgn); } }
        else if (!strncmp(tok, "tdel", 4)) thing_del(msg, msgn);
        else if (!strncmp(tok, "xnew", 4)) line_new(msg, msgn);     /* m59 */
        else if (!strncmp(tok, "xopen", 5)) line_opened(msg, msgn);
        else if (!strncmp(tok, "xshut", 5)) line_shut(msg, msgn);
        else if (!strncmp(tok, "xpair", 5)) { if (thing_here() && jexit_of(&G.exits, G.mis_sel, thing_here()->id, 0) >= 0) line_paired(msg, msgn); }
        else if (sscanf(tok, "xmis %d", &j) == 1) { if (G.mis_sel >= 0) mission_for(j, G.misno[G.mis_sel] / 100, msg, msgn); }
        else if (sscanf(tok, "xto %d %d", &j, &k) == 2) { const int ex = thing_here() ? jexit_of(&G.exits, G.mis_sel, thing_here()->id, 0) : -1; if (ex >= 0) exit_to(ex, j, k, 1, msg, msgn); }
        else if (!strncmp(tok, "zsel", 4) && G.mis_sel < 0) ;
        else if (sscanf(tok, "zsel %d %d", &j, &k) == 2) {      /* m58: the k-th of a kind */
            const JZMis *zm = &G.zones.mis[G.mis_sel];
            int zi;
            G.showname = G.showcam = 1;
            for (zi = 0; zi < zm->n && (zm->z[zi].kind != j || k--); zi++) ;
            if (zi < zm->n && zone_shown(zi)) zone_pick(zi);
        }
        else if (sscanf(tok, "zmove %f %f %f", &a, &b2, &c) == 3) {
            const float dv[3] = { a, b2, c };
            if (zone_here() && !zone_snap()) { zone_shift(dv); zone_changed("Moved", msg, msgn); }
        }
        else if (sscanf(tok, "zturn %f", &a) == 1) zone_edit(0, a, msg, msgn);
        else if (sscanf(tok, "zsize %d %f", &k, &a) == 2) { if (zone_here() && k >= 0 && k < 3 && !zone_snap()) { jzone_size(&zone_here()->b, k, fmaxf(a, 1)); zone_changed("Resized", msg, msgn); } }
        else if (sscanf(tok, "zwhat %d", &k) == 1) zone_what(k, msg, msgn);
        else if (sscanf(tok, "zcam %f %f %f", &a, &b2, &c) == 3) { const float e[3] = { a, b2, c }; zone_end_put(e, msg, msgn); }
        else if (sscanf(tok, "zsecs %f", &a) == 1) { if (zone_here() && !zone_snap()) { zone_here()->b.secs = a; zone_changed("Changed", msg, msgn); } }
        else if (sscanf(tok, "zwith %d", &k) == 1) G.zalone = !k;
        else if (!strncmp(tok, "zlook", 5)) zone_look();
        else if (sscanf(tok, "qsel %d %d", &k, &j) == 2) { G.showwarp = 1; spot_pick(k, j); }     /* m56 */
        else if (sscanf(tok, "qput %f %f %f", &a, &b2, &c) == 3) {
            const float at[3] = { a, b2, c };
            if (spot_here() && !spot_snap()) { jspot_move(&G.spots, G.mis_sel, G.qsel, G.qend, at); spot_changed("Moved", msg, msgn); }
        }
        else if (sscanf(tok, "qturn %f", &a) == 1) spot_edit(0, a, msg, msgn);
        else if (sscanf(tok, "qup %f", &a) == 1) spot_edit(a, 0, msg, msgn);
        else if (sscanf(tok, "ucam %f %f %f", &a, &b2, &c) == 3) { const float e[3] = { a, b2, c }; soul_cam_put(e, msg, msgn); }     /* m55 */
        else if (sscanf(tok, "uup %f", &a) == 1) soul_edit(a, 0, msg, msgn);
        else if (!strncmp(tok, "cdel", 4)) can_edit(NULL, -1, 1, msg, msgn);
        else if (sscanf(tok, "cadd %d %f %f %f", &k, &a, &b2, &c) == 4) {
            can_new(k, msg, msgn);
            if (G.cnew >= 0) { G.cghost[0] = a; G.cghost[1] = b2; G.cghost[2] = c; G.cok = 1; can_put(msg, msgn); can_new(-1, msg, msgn); }
        }
        else if (sscanf(tok, "gnew %d %f %f %f %f", &k, &a, &b2, &c, &d) == 5) {   /* m50: a size, a place, which way it faces (degrees) */
            JGSpot sp = { { a, b2, c }, { sinf(d * 3.14159265f / 180), 0, cosf(d * 3.14159265f / 180) }, { 0, 1, 0 } };
            graf_new(k, msg, msgn);
            if (G.gnew) { jg_place(&G.graf, G.gsel, G.gfrom, &sp, &G.s); G.ggrab = 1 + G.graf.tag[G.gsel].cut; graf_drop(msg, msgn); }
        }
        else if (!strncmp(tok, "gcut", 4))      /* m47: each cut again where it is, against the game's own: how much of its size, and the points of one off the other */
            for (j = 0; j < G.graf.ntag; j++) graf_cut_test(j);
        else if (!strncmp(tok, "glies", 5))
            for (j = 0; j < G.graf.ntag; j++) {
                char gt[128];
                if (!G.ghere[j]) continue;
                printf("%d %s:", j, graf_text(j, gt, sizeof gt));
                for (a = 0.02f; a < 5; a *= 2.5f) printf(" %.2f: %.3f", a, jg_lies(&G.graf, j, &G.s, a));
                printf("\n");
            }
        else if (sscanf(tok, "gdel %d", &k) == 1) graf_remove(k, msg, msgn);
        else if (sscanf(tok, "gid %d", &k) == 1) { G.gunused = 1; graf_refresh(); for (j = 0; j < G.graf.ntag; j++) if (G.ghere && G.graf.tag[j].id == k && G.graf.tag[j].set == 0 && G.ghere[j]) G.gsel = j; }     /* by its number */
        else if (sscanf(tok, "ghave %d", &k) == 1) graf_have(k, msg, msgn);
        else if (sscanf(tok, "gmis %d", &k) == 1) { for (j = 0; j < G.nmis; j++) if (G.misno[j] == k) { mis_pick(j); break; } }
        else if (!strncmp(tok, "gall", 4)) graf_everywhere(msg, msgn);
        else if (!strncmp(tok, "every", 5)) G.mistab = 0;       /* m65: as opened from Stages */
        else if (!strncmp(tok, "only", 4)) G.mistab = 1;
        else if (!strncmp(tok, "graffiti", 8)) {
            char gt[128];
            mis_show();
            for (j = 0; j < G.nmis; j++) {
                mis_pick(j);
                printf("%s: %d to spray, %d only shown, %d not used\n", mis_label(j, gt, sizeof gt), graf_count(-1, JG_SPRAY), graf_count(-1, JG_LOCKED), G.nunused);
            }
            for (j = 0; j < G.graf.ntag; j++)
                printf("%d set %d %s at %.0f %.0f %.0f, paint %d, in %d missions\n", j, G.graf.tag[j].set, graf_text(j, gt, sizeof gt), G.graf.tag[j].p[0],
                       G.graf.tag[j].p[1], G.graf.tag[j].p[2], G.graf.tag[j].nv / 3, jg_here(&G.graf, -1, j));
        }
        else if (sscanf(tok, "pick %d", &k) == 1) G.sel = k;
        else if (sscanf(tok, "pmove %d %f %f %f", &k, &a, &b2, &c) == 4 && k >= 0 && k < G.s.npiece) {
            float p[3], y; G.sel = -1; pset_clear(); pset_add(k); ed_snap(); obj_get(p, &y); p[0] += a; p[1] += b2; p[2] += c; obj_set(p, y);
        } else if (sscanf(tok, "pturn %d %f", &k, &a) == 2 && k >= 0 && k < G.s.npiece) { G.sel = -1; pset_clear(); pset_add(k); ed_snap(); obj_turn(a); }
        else if (sscanf(tok, "pdel %d", &k) == 1 && k >= 0 && k < G.s.npiece) { G.sel = -1; pset_clear(); pset_add(k); obj_delete(); }
        else if (sscanf(tok, "ppick %d", &k) == 1) { G.sel = -1; pset_clear(); pset_add(k); }
        else if (sscanf(tok, "padd %d", &k) == 1) pset_add(k);
        else if (!strncmp(tok, "inside", 6)) obj_add_inside();
        else if (!strncmp(tok, "touch", 5)) obj_add_touching();
        else if (!strncmp(tok, "pcopy", 5)) obj_copy_pieces();
        else if (!strncmp(tok, "near", 4)) {      /* (tests) pieces within 20 of the picked ones' box */
            float lo[3], hi[3]; int q2, kk;
            obj_box(lo, hi);
            printf("set box %.1f %.1f %.1f .. %.1f %.1f %.1f\n", lo[0], lo[1], lo[2], hi[0], hi[1], hi[2]);
            for (kk = 0; kk < G.s.npiece; kk++) {
                float plo[3], phi[3];
                if (G.inset[kk]) continue;
                piece_box_now(kk, plo, phi);
                for (q2 = 0; q2 < 3; q2++) if (phi[q2] < lo[q2] - 20 || plo[q2] > hi[q2] + 20) break;
                if (q2 == 3) printf("  piece %d model %d kind %d: %.1f %.1f %.1f .. %.1f %.1f %.1f\n", kk, G.s.models[G.s.pieces[kk].model].id,
                                    G.s.models[G.s.pieces[kk].model].kind, plo[0], plo[1], plo[2], phi[0], phi[1], phi[2]);
            }
        }
        else if (sscanf(tok, "gmove %f %f %f", &a, &b2, &c) == 3 && obj_ok()) { float p[3], y; ed_snap(); obj_get(p, &y); p[0] += a; p[1] += b2; p[2] += c; obj_set(p, y); }
        else if (sscanf(tok, "gturn %f", &a) == 1 && obj_ok()) { ed_snap(); obj_turn(a); }
        else if (!strncmp(tok, "count", 5)) {
            int nc = 0, nr = 0, j2;
            for (j2 = 0; j2 < G.npset; j2++) { nc += G.s.pieces[G.pset[j2]].ncm; nr += G.s.pieces[G.pset[j2]].nrail; }
            printf("picked: %d pieces, %d collision models, %d rails\n", G.npset, nc, nr);
        }
        else if (!strncmp(tok, "ramps", 5)) {     /* (tests) the pieces round the ramps' collision */
            int t2;
            for (t2 = 0; t2 < G.s.nct; t2++)
                if (G.s.csurf[t2] == 8192) {
                    int cmi = G.ctm[t2];
                    printf("ramp tri %d: collision model %d, piece %d, at %.0f %.0f %.0f\n", t2, cmi, cmi >= 0 ? G.s.cpiece[cmi] : -1,
                           G.s.cp[(size_t)G.s.cix[t2 * 3] * 3], G.s.cp[(size_t)G.s.cix[t2 * 3] * 3 + 1], G.s.cp[(size_t)G.s.cix[t2 * 3] * 3 + 2]);
                    t2 += 3;
                }
        }
        else if (!strncmp(tok, "stairs", 6)) {    /* (tests) the collision models with stairs, and the pieces round them */
            int ci, t2, q, q2;
            for (ci = 0; ci < G.s.ncmodel; ci++) {
                const JSCModel *cm = &G.s.cmodels[ci];
                int ns = 0, hold[8] = { 0 }, nh = 0, h, nin = 0;
                float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
                for (t2 = cm->t0; t2 < cm->t0 + cm->nt; t2++) if (G.s.csurf[t2] & 16) ns++;
                if (!ns) continue;
                for (t2 = 0; t2 < cm->nv; t2++)
                    for (q2 = 0; q2 < 3; q2++) { float v = G.s.cp0[(size_t)(cm->v0 + t2) * 3 + q2]; if (v < lo[q2]) lo[q2] = v; if (v > hi[q2]) hi[q2] = v; }
                for (t2 = cm->t0; t2 < cm->t0 + cm->nt; t2++) {   /* each triangle: the smallest piece round it */
                    int bk = -1, v2; float best = 1e38f;
                    for (q = 0; q < G.s.npiece; q++) {
                        const JSPiece *pc = &G.s.pieces[q];
                        float vol; int in = 1;
                        if (G.s.models[pc->model].kind != 1) continue;
                        for (v2 = 0; v2 < 3 && in; v2++)
                            for (q2 = 0; q2 < 3; q2++) {
                                float v = G.s.cp0[(size_t)G.s.cix[t2 * 3 + v2] * 3 + q2];
                                if (v < pc->lo[q2] - 1 || v > pc->hi[q2] + 1) { in = 0; break; }
                            }
                        if (!in) continue;
                        vol = (pc->hi[0] - pc->lo[0] + 1) * (pc->hi[1] - pc->lo[1] + 1) * (pc->hi[2] - pc->lo[2] + 1);
                        if (vol < best) { best = vol; bk = q; }
                    }
                    if (bk >= 0) nin++;
                    for (h = 0; h < nh && hold[h] != bk; h++) ;
                    if (h == nh && nh < 8) hold[nh++] = bk;
                }
                printf("cm %d: %d tris (%d stairs, %d inside a piece), owner %d, box %.0f %.0f %.0f .. %.0f %.0f %.0f; pieces:", ci, cm->nt, ns, nin,
                       G.s.cpiece[ci], lo[0], lo[1], lo[2], hi[0], hi[1], hi[2]);
                for (h = 0; h < nh; h++) printf(" %d", hold[h]);
                printf("\n");
            }
        }
        else if (!strncmp(tok, "rail ", 5)) {     /* (tests) a rail drawn through points "x y z x y z ..." */
            const char *q3 = tok + 5;
            int nch;
            float pp[3];
            G.dn = 0;
            while (G.dn < 512 && sscanf(q3, "%f %f %f%n", &pp[0], &pp[1], &pp[2], &nch) == 3) { memcpy(G.dpts[G.dn++], pp, 12); q3 += nch; }
            draw_finish();
            printf("rails: %d\n", G.s.nrail);
        }
        else if (sscanf(tok, "brush %d %d %d", &k, &j, &G.bhow) == 3) {   /* (tests) m38: triangle k painted type j (its flag) */
            brush_set(1); G.btype = jst_surf_index((uint16_t)j); brush_mark(k); printf("brush: %d triangles\n", G.nmark); brush_paint(); brush_mark(k);
        }
        /* (tests) m34: pick a rail (and point), edit it */
        else if (sscanf(tok, "rpick %d %d", &k, &j) == 2) { rail_pick(k); if (G.rsel >= 0 && j < G.s.rn[k]) G.rpt = j; printf("picked rail %d point %d\n", G.rsel, G.rpt); }
        else if (sscanf(tok, "rmove %f %f %f", &a, &b2, &c) == 3 && G.rpt >= 0) {
            float p[3];
            memcpy(p, G.s.rp + (size_t)(G.s.rs[G.rsel] + G.rpt) * 3, 12);
            p[0] += a; p[1] += b2; p[2] += c;
            ed_snap(); rail_edit(G.rsel, RE_MOVE, G.rpt, p, 0);
        }
        else if (sscanf(tok, "radd %d", &k) == 1 && G.rpt >= 0) rail_add_point(k);
        else if (sscanf(tok, "rset %x", (unsigned *)&k) == 1 && G.rsel >= 0) { ed_snap(); G.s.rflag[G.rsel] = (uint32_t)k; G.s.rstate[G.rsel] |= JST_RAIL_EDITED; rail_changed(); }
        else if (sscanf(tok, "rraise %f", &a) == 1 && G.rsel >= 0) { ed_snap(); rail_raise(G.rsel, a); }
        else if (!strncmp(tok, "rdelp", 5)) rail_delete_point();
        else if (!strncmp(tok, "rdel", 4) && G.rsel >= 0) rail_delete();
        else if (sscanf(tok, "rshow %d", &k) == 1 && k >= 0 && k < G.s.nrail) {
            char rt[96];
            printf("rail %d%s (%s), piece %d:", k, jst_rail_gone(&G.s, k) ? " GONE" : "", rail_text(rail_flags(k), rt, sizeof rt), G.s.rpiece[k]);
            for (j = 0; j < G.s.rn[k]; j++) { const float *q9 = G.s.rp + (size_t)(G.s.rs[k] + j) * 3, *n9 = G.s.rnrm + (size_t)(G.s.rs[k] + j) * 3; printf(" (%.1f %.1f %.1f / %.2f %.2f %.2f)", q9[0], q9[1], q9[2], n9[0], n9[1], n9[2]); }
            printf("\n");
        }
        else if (!strncmp(tok, "help", 4)) G.help = 1;                 /* (tests) m29t */
        else if (!strncmp(tok, "drawon", 6)) { G.draw = 1; G.dn = 2; }
        else if (!strncmp(tok, "paths", 5)) {     /* (tests) m29o: car routes and missions on this stage */
            int k3;
            cars_load(); mis_load();
            printf("car routes here: %d\n", G.cars.npath);
            for (k3 = 0; k3 < G.nmis; k3++) {
                const JMission *ms = &G.msn[k3];
                printf("mission %04d %s: crowd %d, positions %d, warps %d, exits %d, teleporters %d, cans %d, souls %d, parked %d\n", G.misno[k3],
                       jp_mission_name(G.misno[k3]), ms->ped.npath, ms->nsp, ms->ndw, ms->nexit, ms->ntp, ms->npk, ms->nsoul, ms->ncar);
            }
            mis_show(); G.showcars = G.showmarks = G.showped = G.showwarp = G.showexit = G.showpick = G.showsoul = G.showparked = G.showname = G.showcam = 1;
        }
        else if (!strncmp(tok, "rtype ", 6)) { G.drawflag = (uint32_t)strtoul(tok + 6, NULL, 16); }
        else if (!strncmp(tok, "types", 5)) { int n[RC_N], k3; rails_count(n); for (k3 = 0; k3 < RC_N; k3++) printf("rails part %d: %d\n", k3, n[k3]); }
        else if (!strncmp(tok, "hit", 3)) {       /* (tests) the surface point at the view's middle (or dx dy from it) */
            float hp[3], pr[3] = { 0, 0, 0 }, ox = 0, oy = 0; int sn = 0, ok;
            sscanf(tok + 3, "%f %f", &ox, &oy);
            if (!G.fb) {
                G.tw = 800; G.th = 600;
                G.fb = (uint8_t *)malloc((size_t)G.tw * G.th * 4); G.zb = (float *)malloc(sizeof(float) * (size_t)G.tw * G.th);
                G.idb = (uint32_t *)malloc(sizeof(uint32_t) * (size_t)G.tw * G.th); G.sb = (int8_t *)calloc((size_t)G.tw * G.th, 1);
            }
            G.rw = G.tw; G.rh = G.th; render();
            G.hover = G.idb[(size_t)(G.rh / 2 + (int)oy) * G.rw + G.rw / 2 + (int)ox];
            ok = draw_hit((float)G.tw * 0.5f + ox, (float)G.th * 0.5f + oy, hp, &sn);
            ed_ray_y((float)G.tw * 0.5f, (float)G.th * 0.5f, ok ? 0 : 0, pr);
            printf("hit %d: id %08X at %.2f %.2f %.2f snap %d; cam %.1f %.1f %.1f\n", ok, G.hover, hp[0], hp[1], hp[2], sn, G.pos[0], G.pos[1], G.pos[2]);
        }
        else if (!strncmp(tok, "rails", 5)) {
            int r3; char rt[96];
            for (r3 = 0; r3 < G.s.nrail; r3++)
                if (r3 >= G.s.nrail - 3 || rail_flags(r3) & RAIL_PIPE) printf("rail %d (%s): %d points, first %.1f %.1f %.1f nrm %.2f %.2f %.2f\n", r3, rail_text(rail_flags(r3), rt, sizeof rt), G.s.rn[r3],
                       G.s.rp[(size_t)G.s.rs[r3] * 3], G.s.rp[(size_t)G.s.rs[r3] * 3 + 1], G.s.rp[(size_t)G.s.rs[r3] * 3 + 2],
                       G.s.rnrm[(size_t)G.s.rs[r3] * 3], G.s.rnrm[(size_t)G.s.rs[r3] * 3 + 1], G.s.rnrm[(size_t)G.s.rs[r3] * 3 + 2]);
            printf("rails: %d\n", G.s.nrail);
        }
        else if (!strncmp(tok, "tris ", 5)) {     /* (tests) collision triangles (as now) inside a box; stairs ones */
            float b[6]; int t2, c2, q2, n2 = 0, ns = 0;
            if (sscanf(tok + 5, "%f %f %f %f %f %f", &b[0], &b[1], &b[2], &b[3], &b[4], &b[5]) == 6) {
                for (t2 = 0; t2 < G.s.nct; t2++) {
                    for (c2 = 0; c2 < 3; c2++) {
                        const float *v = G.s.cp + (size_t)G.s.cix[t2 * 3 + c2] * 3;
                        for (q2 = 0; q2 < 3; q2++) if (v[q2] < b[q2] || v[q2] > b[3 + q2]) break;
                        if (q2 < 3) break;
                    }
                    if (c2 == 3) { n2++; if (G.s.csurf[t2] & 16) ns++; }
                }
                printf("tris in %s: %d (%d stairs)\n", tok + 5, n2, ns);
            }
        }
        else if (!strncmp(tok, "cbox", 4)) {      /* (tests) collision triangles inside the picked pieces' box: going with them or not */
            float lo[3], hi[3]; int t2, c2, q2, go = 0, stay = 0, gonet = 0;
            obj_box(lo, hi);
            for (t2 = 0; t2 < G.s.nct; t2++) {
                int cmi = G.ctm[t2], pk = cmi >= 0 ? G.s.cpiece[cmi] : -1;
                for (c2 = 0; c2 < 3; c2++) {
                    const float *v = G.s.cp0 + (size_t)G.s.cix[t2 * 3 + c2] * 3;
                    for (q2 = 0; q2 < 3; q2++) if (v[q2] < lo[q2] - 1 || v[q2] > hi[q2] + 1) break;
                    if (q2 < 3) break;
                }
                if (pk >= 0 && G.inset[pk]) gonet++;
                if (c2 < 3) continue;
                if (pk >= 0 && G.inset[pk]) go++; else stay++;
            }
            printf("collision in the box: %d going, %d staying; %d going in all; %d models\n", go, stay, gonet, G.s.ncmodel);
        }
        else if (!strncmp(tok, "votes", 5)) {     /* (tests) each collision model: its owner, and its triangles' pieces */
            int ci, t2, h;
            for (ci = 0; ci < G.ncm0; ci++) {
                const JSCModel *cm = &G.s.cmodels[ci];
                int pk[16], pn[16], np2 = 0, none = 0, bw = -1;
                for (t2 = cm->t0; t2 < cm->t0 + cm->nt; t2++) {
                    int v = G.s.ctpiece[t2];
                    if (v < 0) { none++; continue; }
                    for (h = 0; h < np2 && pk[h] != v; h++) ;
                    if (h == np2) { if (np2 == 16) continue; pk[np2] = v; pn[np2++] = 0; }
                    pn[h]++;
                }
                for (h = 0; h < np2; h++) if (bw < 0 || pn[h] > pn[bw]) bw = h;
                printf("cm %d nt %d owner %d best %d (%d) none %d pieces %d\n", ci, cm->nt, G.s.cpiece[ci], bw >= 0 ? pk[bw] : -1, bw >= 0 ? pn[bw] : 0, none, np2);
            }
        }
        else if (!strncmp(tok, "cleft", 5)) {     /* (tests) per piece: collision triangles in its box it doesn't own */
            int q, t2, q2;
            for (q = 0; q < G.s.npiece; q++) {
                const JSPiece *pc = &G.s.pieces[q];
                int own = 0, other = 0, oc = -1, nbig = 0;
                if (G.s.models[pc->model].kind != 1) continue;
                for (t2 = 0; t2 < G.s.nct; t2++) {
                    int in = 1, v2;
                    for (v2 = 0; v2 < 3 && in; v2++)
                        for (q2 = 0; q2 < 3; q2++) {
                            float v = G.s.cp0[(size_t)G.s.cix[t2 * 3 + v2] * 3 + q2];
                            if (v < pc->lo[q2] - 0.5f || v > pc->hi[q2] + 0.5f) { in = 0; break; }
                        }
                    if (!in) continue;
                    if (G.ctm[t2] >= 0 && G.s.cpiece[G.ctm[t2]] == q) own++;
                    else { other++; if (oc != G.ctm[t2]) { oc = G.ctm[t2]; nbig++; } }
                }
                if (other >= 8)
                    printf("piece %d model %d tris %d: coll in box own %d other %d (in ~%d models, last cm %d nt %d owner %d) at %.0f %.0f %.0f size %.0f %.0f %.0f\n",
                           q, G.s.models[pc->model].id, pc->nt, own, other, nbig, oc, oc >= 0 ? G.s.cmodels[oc].nt : 0, oc >= 0 ? G.s.cpiece[oc] : -9,
                           pc->c[0], pc->c[1], pc->c[2], pc->hi[0] - pc->lo[0], pc->hi[1] - pc->lo[1], pc->hi[2] - pc->lo[2]);
            }
        }
        else if (!strncmp(tok, "plist", 5)) {     /* the biggest pieces with collision */
            int q;
            for (q = 0; q < G.s.npiece; q++)
                if (G.s.pieces[q].nrail > 0)
                    printf("piece %d rails %d model %d verts %d coll %d at %.0f %.0f %.0f size %.0f %.0f %.0f\n", q, G.s.pieces[q].nrail, G.s.models[G.s.pieces[q].model].id,
                           G.s.pieces[q].nv, G.s.pieces[q].ncm, G.s.pieces[q].c[0], G.s.pieces[q].c[1], G.s.pieces[q].c[2],
                           G.s.pieces[q].hi[0] - G.s.pieces[q].lo[0], G.s.pieces[q].hi[1] - G.s.pieces[q].lo[1], G.s.pieces[q].hi[2] - G.s.pieces[q].lo[2]);
        }
    }
    G.need = 1;
}

/* ---- the panel ---- */

static void hover_text(char *out, size_t n)
{
    uint32_t id = G.hover, l = id >> 28, i = id & 0x0FFFFFFFu;
    if (G.hrail >= 0) {                         /* m34 */
        char rt[96];
        snprintf(out, n, "Grind rail: %s (%d points long)", rail_text(rail_flags(G.hrail), rt, sizeof rt), G.s.rn[G.hrail]);
    } else if (l == ID_COLL && (int)i < G.s.nct) {
        int s = jst_surf_index(G.s.csurf[i]), cm = G.ctm ? G.ctm[i] : -1, ri = cm >= 0 && G.tset0 ? root_cm(cm) : -1, kind = -1;
        if (ri >= 0 && ri < G.ncm0 && G.s.ctsi) {   /* m38: its second word's top bits: the ground's kind (sound, dust) */
            const JBytes *ts = &G.ed.ts[G.tset0[ri]];
            size_t e = (size_t)G.s.ctsi[i] * 8;
            if (e + 8 <= ts->n) kind = ts->p[e + 7] >> 4;
        }
        snprintf(out, n, "Collision: %s (flags %u)", jst_surf[s].name, G.s.csurf[i]);
        if (kind >= 0) snprintf(out + strlen(out), n - strlen(out), ", ground kind %d", kind);
        if (G.brush && !G.shape && (kind = brush_changes()) > 0) snprintf(out + strlen(out), n - strlen(out), ".   A click makes %d face%s %s", kind, kind == 1 ? "" : "s", jst_surf[G.btype].name);
    } else if ((l == ID_STAGE || l == ID_SEE || l == ID_PROP) && (int)i < G.s.nt) {
        int t = G.s.ttex[i];
        const char *what = l == ID_STAGE ? "Stage model" : l == ID_SEE ? "Stage model (see-through)" : "Prop";
        if (t >= 0) snprintf(out, n, "%s, texture %08X (%dx%d)", what, G.s.tex[t].id, G.s.tex[t].w, G.s.tex[t].h);
        else snprintf(out, n, "%s, no texture known", what);
    } else if (l == ID_GRAF && (int)i < G.graf.ntag) graf_text((int)i, out, n);   /* m42 */
    else if (l == ID_SHADOW) snprintf(out, n, "Shadow volume (the game darkens what is inside it)");
    else out[0] = 0;
}

static int check(struct nk_context *ctx, const char *label, int *v)
{
    nk_bool b = (nk_bool)*v;
    nk_checkbox_label(ctx, label, &b);
    if ((int)b != *v) { *v = b; G.need = 1; return 1; }
    return 0;
}

/* m29t: a button that shows when its tool or state is on (an accent colour) */
static int btn_on(struct nk_context *ctx, const char *label, int on)
{
    int r;
    if (on) {
        nk_style_push_style_item(ctx, &ctx->style.button.normal, nk_style_item_color(nk_rgb(196, 140, 30)));
        nk_style_push_style_item(ctx, &ctx->style.button.hover, nk_style_item_color(nk_rgb(220, 160, 40)));
        nk_style_push_color(ctx, &ctx->style.button.text_normal, nk_rgb(20, 20, 24));
        nk_style_push_color(ctx, &ctx->style.button.text_hover, nk_rgb(20, 20, 24));
    }
    r = nk_button_label(ctx, label);
    if (on) {
        nk_style_pop_color(ctx); nk_style_pop_color(ctx);
        nk_style_pop_style_item(ctx); nk_style_pop_style_item(ctx);
    }
    return r;
}

/* m57: the picked exit, area, car or walker */
static float thing_field(struct nk_context *ctx, const char *label, float lo, float v, float hi, float step)
{
    float now = v < lo ? lo : v > hi ? hi : v;
    const float was = now;
    nk_property_float(ctx, label, lo, &now, hi, step, step / 5);
    return now == was || G.tgrab ? v : now;
}

/* m59: where the picked trigger line leads */
static void exits_panel(struct nk_context *ctx, float row, char *msg, size_t msgn)
{
    static char lb[128][72];
    const char *items[128];
    int nos[128], n = 0, i, j, k, e, at, to;
    const struct nk_color dim = nk_rgb(150, 150, 160);
    const int mine = G.misno[G.mis_sel], ch = mine / 100;
    if (mine >= 1000) return;                   /* a test run has nowhere to go */
    if (jexit_of(&G.exits, G.mis_sel, thing_here()->id, 0) < 0) {
        nk_layout_row_dynamic(ctx, row - 4, 1);
        if (nk_button_label(ctx, "Make it a way out")) line_opened(msg, msgn);
        return;
    }
    for (i = 0; i < G.things.nstage && n < 110; i++) {      /* this chapter's missions, then the made stages without one */
        const int no = G.things.stage[2 * i], st = G.things.stage[2 * i + 1];
        char nm[8];
        const char *t;
        if (no / 100 != ch) continue;
        snprintf(nm, sizeof nm, "Stg%02d", st);
        if (!(t = jp_stage_title(nm, 0))) t = jp_stage_title(nm, 1);
        snprintf(lb[n], sizeof lb[0], "%04d  %s  %s", no, nm, t ? t : "");
        items[n] = lb[n];
        nos[n++] = no;
    }
    for (i = 0; i < JNM_STAGES && n < 128; i++) {
        int has = 0, any = 0;
        for (j = 0; j < G.things.nstage; j++) if (G.things.stage[2 * j + 1] == jnm_stages[i]) { any = 1; has |= G.things.stage[2 * j] / 100 == ch; }
        if (!any || has) continue;
        snprintf(lb[n], sizeof lb[0], "Stg%02d, with a new mission for chapter %d", jnm_stages[i], ch);
        items[n] = lb[n];
        nos[n++] = -jnm_stages[i];
    }
    for (k = 0; (e = jexit_of(&G.exits, G.mis_sel, thing_here()->id, k)) >= 0; k++) {
        const JXExit *x = &G.exits.mis[G.mis_sel].e[e];
        const int full = 100 * ch + x->to % 100, who = 8000000 + 4 * e;
        int sp = x->spawn, kind;
        float p[3];
        size_t sz = 0;
        uint8_t *b;
        nk_layout_row_dynamic(ctx, row - 8, 1);
        nk_label_colored(ctx, k ? "Or, by the script, leads to:" : "Leads to:", NK_TEXT_LEFT, dim);
        for (at = 0; at < n && nos[at] != full; at++) ;
        nk_layout_row_dynamic(ctx, row - 4, 1);
        if (at == n && n < 128) { snprintf(lb[n], sizeof lb[0], "%04d, which there isn't", full); items[n] = lb[n]; nos[n++] = full; }
        to = nk_combo(ctx, items, n, at < n ? at : 0, (int)row - 6, nk_vec2(460, 380));
        if (at < n && to != at && !G.tgrab) {
            const int no = nos[to] < 0 ? mission_for(-nos[to], ch, msg, msgn) : nos[to];
            if (no) exit_to(e, no, way_in(no), 1, msg, msgn);
            return;                                 /* the rest as it is now, next time */
        }
        nk_layout_row_dynamic(ctx, row - 6, 1);
        nk_property_int(ctx, "#At spawn:", -1, &sp, 60, 1, 0.1f);
        if (sp != x->spawn && !G.tgrab) {
            if (G.spawns_no != full) {
                b = mis_bytes(full, "bin", &sz);
                for (j = 0; b && jnm_spawn(b, sz, j, p) >= 0; ) j++;
                G.spawns_no = full; G.spawns_n = b ? j : 0;
                free(b);
            }
            if (sp >= G.spawns_n) sp = G.spawns_n - 1;
            if (sp != x->spawn) exit_to(e, x->to, sp, run_first(who), msg, msgn);
        }
        if (G.spawns_at != full * 100 + x->spawn) {         /* what's there: read once */
            b = mis_bytes(full, "bin", &sz);
            kind = b ? jnm_spawn(b, sz, x->spawn, p) : -1;
            snprintf(G.spawns_is, sizeof G.spawns_is, "%s", x->spawn < 0 ? "Where you are: the same stage only" : kind == 2 ? "You skate in there" : kind == 0 ? "You stand there"
                     : kind == 1 ? "Only for skating to: not one to start at" : "It has no such spawn");
            G.spawns_at = full * 100 + x->spawn;
            free(b);
        }
        nk_layout_row_dynamic(ctx, row - 10, 1);
        nk_label_colored(ctx, G.spawns_is, NK_TEXT_LEFT, dim);
        if (jexit_lines(&G.exits, G.mis_sel, e) > 1) nk_labelf_colored(ctx, NK_TEXT_LEFT, dim, "%d trigger lines lead there by this", jexit_lines(&G.exits, G.mis_sel, e));
    }
    {                                           /* m62: its spawns */
        const JXPair *p = jexit_pair(&G.exits, G.mis_sel, thing_here()->id);
        const int ex = jexit_of(&G.exits, G.mis_sel, thing_here()->id, 0), leads = 100 * ch + G.exits.mis[G.mis_sel].e[ex].to % 100;
        if (!p) nk_layout_row_dynamic(ctx, row - 4, 1);
        if (!p) { if (nk_button_label(ctx, "Add its spawns and camera")) { line_paired(msg, msgn); return; } }
        else if (p->in >= 0) {
            nk_layout_row_dynamic(ctx, row - 10, 1);
            nk_labelf_colored(ctx, NK_TEXT_LEFT, dim, "Its spawns: in %d, out %d; camera %d", p->in, p->out, p->cam);
            if (G.back_no != leads || G.back_at != p->in) { G.back_no = leads; G.back_at = p->in; G.back_n = is_made(leads) ? way_back(mine, leads, p->in, 0) : 0; }
            if (G.back_n > 0) nk_layout_row_dynamic(ctx, row - 4, 1);
            if (G.back_n > 0 && nk_button_label(ctx, "Its way back: to here")) {
                snprintf(msg, msgn, ways_both() ? "Its way back leads here now, and it's saved." : "Mission %04d can't be written.", leads);
            }
        }
    }
    nk_layout_row_dynamic(ctx, row - 4, 1);
    if (nk_button_label(ctx, "Close this way out")) line_shut(msg, msgn);
}

static void thing_panel(struct nk_context *ctx, float row, char *msg, size_t msgn)
{
    const struct nk_color dim = nk_rgb(150, 150, 160);
    const JThing *t = thing_here();
    const int kind = t->kind, n = t->n, area = kind == JT_EXIT || kind == JT_FALL;
    const int who = 5000000 + 8 * G.tsel;
    char s[96];
    float a[3], d, v, w;
    int k, first = 0, q;
    nk_layout_row_dynamic(ctx, row - 6, 1);
    if (kind == JT_EXIT) {
        nk_label(ctx, "Trigger line", NK_TEXT_LEFT);
        for (k = 0; k < 3 && jthing_exit_use(&G.things, G.mis_sel, G.tsel, k, s, sizeof s); k++) if (strncmp(s, "Leaves", 6) && (strncmp(s, "Turns", 5) || jexit_of(&G.exits, G.mis_sel, t->id, 0) < 0)) nk_label_colored(ctx, s, NK_TEXT_LEFT, dim);
        exits_panel(ctx, row, msg, msgn);          /* m59 */
        if (!(t = thing_here())) return;            /* the mission read again */
        nk_layout_row_dynamic(ctx, row - 6, 1);
    } else if (kind == JT_FALL) nk_label(ctx, "Fall-out area", NK_TEXT_LEFT);
    else if (kind == JT_CAR) nk_label(ctx, "Parked car", NK_TEXT_LEFT);
    else if (n == 1) nk_label(ctx, "Somebody standing", NK_TEXT_LEFT);
    else nk_labelf(ctx, NK_TEXT_LEFT, "Somebody walking, %d points", n);
    if (n > 1) nk_labelf_colored(ctx, NK_TEXT_LEFT, dim, G.tpt >= 0 ? (area ? "One corner picked" : "Point %d picked") : area ? "Click a corner to pick it" : "Click a point to pick it", G.tpt + 1);
    thing_anchor(a);
    if (kind == JT_FALL) {                      /* no ground under most: where it is */
        v = thing_field(ctx, "#Y:", -100000, a[1], 100000, 1);
        d = v - a[1];
        if (d != 0) first = run_first(who);
    } else d = height_field(ctx, G.tgrab && !G.tlevel ? &G.tup : NULL, a, who, &first);
    if (d != 0 && !G.tgrab && !(first && thing_snap())) {
        const float m[3] = { 0, d, 0 };
        jthing_move(&G.things, G.mis_sel, G.tsel, G.tpt, m);
        thing_changed("Moved", msg, msgn);
    }
    if (kind == JT_CAR || (kind == JT_WALKER && n == 1)) {
        w = jthing_dir(&G.things, G.mis_sel, G.tsel);
        v = thing_field(ctx, "#Direction:", -360, w, 360, 5);
        if (v != w && !(run_first(who + 1) && thing_snap())) { jthing_turn(&G.things, G.mis_sel, G.tsel, v - w); if (kind == JT_CAR) car_settle(); thing_changed("Turned", msg, msgn); }
    }
    if (kind == JT_EXIT) {                      /* m58: the way it's crossed */
        float way[3];
        jthing_exit_way(&G.things, G.mis_sel, G.tsel, way);
        if (hypotf(way[0], way[2]) > 0.1f) {
            w = atan2f(way[0], way[2]) * 180 / 3.14159265f;
            v = thing_field(ctx, "#Crossed facing:", -360, w, 360, 5);
            if (v != w && !(run_first(who + 1) && thing_snap())) { jthing_turn(&G.things, G.mis_sel, G.tsel, v - w); thing_changed("Turned", msg, msgn); }
        }
    }
    for (q = 0; q < 2 && area; q++) {
        w = jthing_side(&G.things, G.mis_sel, G.tsel, q);
        v = thing_field(ctx, q ? (kind == JT_EXIT ? "#Side 2:" : "#Length:") : kind == JT_EXIT ? "#Side 1:" : "#Width:", 1, w, 100000, 10);
        if (v != w && !(run_first(who + 2 + q) && thing_snap())) { jthing_size(&G.things, G.mis_sel, G.tsel, q, v); thing_changed("Resized", msg, msgn); }
    }
    for (q = 0; q < 2 && !area; q++) {          /* which car; who, and what they do */
        const int is = jthing_type(&G.things, G.mis_sel, G.tsel, q), hi = kind == JT_CAR ? 11 : q ? 39 : 47;
        int to = is;
        if (kind == JT_CAR && (q || jthing_car_file(&G.things, G.mis_sel, G.tsel))) continue;       /* another file's cars: what it has isn't known */
        nk_property_int(ctx, kind == JT_CAR ? "#Model:" : q ? "#Doing:" : "#Who:", 0, &to, hi, 1, 0.1f);
        if (to == is || G.tgrab) continue;
        if (kind == JT_WALKER && !q && to == 39) to += to > is ? 1 : -1;        /* the game has none of these */
        if (kind == JT_WALKER && q && to > 31 && to < 36) to = to > is ? 36 : 31;
        if (!(run_first(who + 4 + q) && thing_snap())) { jthing_set_type(&G.things, G.mis_sel, G.tsel, q, to); thing_changed("Changed", msg, msgn); }
    }
    nk_layout_row_dynamic(ctx, row - 4, 2);
    if (btn_on(ctx, G.tgrab ? "Click to drop it" : "Move (G)", G.tgrab)) thing_grab();
    if (nk_button_label(ctx, "Deselect (Esc)")) { if (G.tgrab) thing_drop(msg, msgn); thing_pick(-1, -1); return; }
    if (kind != JT_EXIT) {
        if (nk_button_label(ctx, kind == JT_WALKER && G.tpt >= 0 ? "Cut point (Del)" : "Remove (Del)")) { thing_del(msg, msgn); return; }
        if (nk_button_label(ctx, "More (Ctrl+D)")) { thing_more(msg, msgn); return; }
    }
    nk_layout_row_dynamic(ctx, row - 4, 1);
    if (kind == JT_WALKER && nk_button_label(ctx, n == 1 ? "Make them walk" : "Add a point after it")) { thing_point_new(msg, msgn); return; }
}

/* m58: the picked exit name or camera */
static float zone_field(struct nk_context *ctx, const char *label, float lo, float v, float hi, float step)
{
    const float was = v < lo ? lo : v > hi ? hi : v;
    float now = was;
    nk_property_float(ctx, label, lo, &now, hi, step, step / 5);
    return now == was || G.zgrab ? v : now;
}

static void sign_name(int sign, char *out, size_t n)
{
    const int st = jzone_sign_stage(sign);
    const char *t = NULL;
    char nm[16];
    if (st >= 0) { snprintf(nm, sizeof nm, "Stg%02d", st); if (!(t = jp_stage_title(nm, 0))) t = jp_stage_title(nm, 1); }
    if (sign >= JZ_BACK) snprintf(out, n, "No way through (no arrow)");
    else if (t) snprintf(out, n, "%s", t);
    else snprintf(out, n, "Sign %d (the game has no use of it)", sign);
}

/* where its camera is, seen from the player: which way it looks, how far, how high */
static void zone_cam_fields(struct nk_context *ctx, int who, char *msg, size_t msgn)
{
    const float deg = 180 / 3.14159265f;
    JZone *z = zone_here();
    JZBox now = z->b;
    float feet[3], p[3], dir0, dir, far0, far, up0, up, secs0, secs;
    zone_feet(&z->b, feet);
    zone_end(z, p);
    far = far0 = hypotf(p[0] - feet[0], p[2] - feet[2]);
    dir = dir0 = far0 > 1e-2f ? atan2f(feet[0] - p[0], feet[2] - p[2]) * deg : 0;
    up = up0 = p[1] - feet[1];
    secs = secs0 = now.secs == 0 ? 1 : now.secs;
    dir = zone_field(ctx, "#Faces:", -360, dir0, 360, 5);
    far = zone_field(ctx, "#Away:", 1, far0, 5000, 5);
    if (now.what != JZ_SLIDES) up = zone_field(ctx, "#Up:", -5000, up0, 5000, 5);
    if (now.what == JZ_GLIDES) secs = zone_field(ctx, "#Seconds to get there:", 0.1f, secs0, 60, 0.1f);
    if (dir == dir0 && far == far0 && up == up0 && secs == secs0) return;
    if (dir != dir0 && far0 > 1e-2f) jzone_cam_turn(&now, feet, dir - dir0);
    if (far != far0 || up != up0 || (dir != dir0 && far0 <= 1e-2f)) {
        const float to[3] = { feet[0] - sinf(dir / deg) * far, feet[1] + up, feet[2] - cosf(dir / deg) * far };
        jzone_cam_put(&now, feet, to);
    }
    if (secs != secs0) now.secs = secs;
    if (run_first(who) && zone_snap()) return;
    zone_here()->b = now;
    zone_changed("Camera moved", msg, msgn);
}

static void zone_panel(struct nk_context *ctx, float row, char *msg, size_t msgn)
{
    static const char *const how[JZ_HOWS] = { "Stands there", "Slides along, facing you", "Keeps as far from you", "Glides there, then stands" };
    const struct nk_color dim = nk_rgb(150, 150, 160);
    const JZone *z = zone_here();
    const int name = z->kind == JZ_NAME, who = 7000000 + 8 * G.zsel, arrow = !name || z->b.what < JZ_BACK;
    const int up = jzone_up(&z->b);
    static char signs[JZ_BACK + 1][64];
    const char *items[JZ_BACK + 1];
    float mid[3], d, v, w;
    int first = 0, k, to, with = !G.zalone;
    nk_layout_row_dynamic(ctx, row - 6, 1);
    nk_label(ctx, name ? "Exit name: in here, its sign shows" : "Camera: in here, the view is from it", NK_TEXT_LEFT);
    nk_layout_row_dynamic(ctx, row - 4, 1);
    if (name) {
        for (k = 0; k <= JZ_BACK; k++) { sign_name(k, signs[k], sizeof signs[k]); items[k] = signs[k]; }
        to = nk_combo(ctx, items, JZ_BACK + 1, z->b.what < 0 || z->b.what > JZ_BACK ? JZ_BACK : z->b.what, (int)row - 6, nk_vec2(420, 380));
        if (to != z->b.what && !(to == JZ_BACK && z->b.what > JZ_BACK)) zone_what(to, msg, msgn);
    } else {
        to = nk_combo(ctx, how, JZ_HOWS, z->b.what < 0 || z->b.what >= JZ_HOWS ? 0 : z->b.what, (int)row - 6, nk_vec2(300, 200));
        if (to != z->b.what && z->b.what >= 0 && z->b.what < JZ_HOWS) zone_what(to, msg, msgn);
    }
    nk_layout_row_dynamic(ctx, row - 6, 1);
    jzone_middle(&z->b, mid);
    d = height_field(ctx, G.zgrab && !G.zend && !G.zlevel ? &G.zup : NULL, mid, who, &first);
    if (d != 0 && !G.zgrab && !(first && zone_snap())) {
        const float m[3] = { 0, d, 0 };
        zone_shift(m);
        zone_changed("Moved", msg, msgn);
    }
    w = jzone_dir(&z->b);
    v = zone_field(ctx, "#Turned:", -360, w, 360, 5);
    if (v != w && !(run_first(who + 1) && zone_snap())) {
        JZone *zz = zone_here();
        jzone_turn(&zz->b, v - w);
        if (!G.zalone) jzone_along_turn(zz, mid, v - w);
        zone_changed("Turned", msg, msgn);
    }
    for (k = 0; k < 3; k++) {
        const int way = (up + 1 + k) % 3;
        w = jzone_side(&z->b, way);
        v = zone_field(ctx, k == 0 ? "#Length:" : k == 1 ? "#Width:" : "#Tall:", 1, w, 100000, 10);
        if (v != w && !(run_first(who + 2 + k) && zone_snap())) { jzone_size(&zone_here()->b, way, v); zone_changed("Resized", msg, msgn); }
    }
    nk_layout_row_dynamic(ctx, row - 4, 2);
    if (btn_on(ctx, G.zgrab && !G.zend ? "Click to drop it" : "Move (G)", G.zgrab && !G.zend)) zone_grab(0);
    if (nk_button_label(ctx, "Deselect (Esc)")) { zone_drop(msg, msgn); zone_pick(-1); return; }
    if (arrow) {
        nk_layout_row_dynamic(ctx, row - 8, 1);
        if (check(ctx, name ? "The arrow's point moves too" : "Its camera moves with it", &with)) G.zalone = !with;
        nk_label_colored(ctx, name ? "The point its arrow turns to:" : "Its camera, with you in the middle:", NK_TEXT_LEFT, dim);
        if (!name) {
            nk_layout_row_dynamic(ctx, row - 6, 1);
            zone_cam_fields(ctx, who + 5, msg, msgn);
        }
        nk_layout_row_dynamic(ctx, row - 4, name ? 1 : 2);
        if (btn_on(ctx, G.zgrab && G.zend ? "Click to drop it" : "Move it (C)", G.zgrab && G.zend)) zone_grab(1);
        if (!name && nk_button_label(ctx, "Look from it")) zone_look();
        nk_layout_row_dynamic(ctx, row - 4, 1);
        if (nk_button_label(ctx, name ? "Put it where I am" : "Put it where I'm looking from")) zone_end_put(G.pos, msg, msgn);
    }
}

/* m64: what a spawn is, with its number, the one ways out go by (At spawn). Fall-outs are numbered apart */
static void spot_name(const JSpot *s, int end, char *out, size_t n)
{
    static const char *const name[4] = { "Spawn %d", "Spawn %d: skated to, when turned back", "Spawn %d, coming in", "After falling out, %d" };
    snprintf(out, n, s->kind == SP_ENTER && end ? "Spawn %d: skated to, coming in" : name[s->kind], s->no);
}

static void add_number(char *out, size_t n, int no)        /* "3, 5" and one more; "..." when there's no room */
{
    const size_t l = strlen(out);
    if (l + 16 < n) snprintf(out + l, n - l, "%s%d", l ? ", " : "", no);
    else if (l + 6 < n && strcmp(out + l - 3, "...")) snprintf(out + l, n - l, ", ...");
}

/* m56: the picked spawn */
static void spot_panel(struct nk_context *ctx, float row, char *msg, size_t msgn)
{
    const struct nk_color dim = nk_rgb(150, 150, 160);
    const int n = G.spots.mis[G.mis_sel].n;
    JSpot *s = spot_here();
    char t[96], said[6][64], by[6][32], here[64] = "";         /* by: the numbers it's said of; here: all on the spot */
    float d, a, a0, p[3];
    int first = 0, i, k, q, lines = 0, with = 0;
    nk_layout_row_dynamic(ctx, row - 6, 1);
    spot_name(s, G.qend, t, sizeof t);
    nk_label(ctx, t, NK_TEXT_LEFT);
    for (i = 0; i < n; i++) {                   /* what it's for, with those on the same spot */
        const JSpot *o = &G.spots.mis[G.mis_sel].s[i];
        if (!jspot_with(&G.spots, G.mis_sel, G.qsel, G.qend, i)) continue;
        add_number(here, sizeof here, o->no);
        with++;
        for (k = 0; o->kind != SP_FALL && jspot_use(&G.spots, G.mis_sel, i, k, t, sizeof t); k++) {
            if (!strncmp(t, "No use", 6) && i != G.qsel) continue;
            for (q = 0; q < lines && strcmp(said[q], t); q++) ;
            if (q == 6) continue;
            if (q == lines) { snprintf(said[lines++], sizeof said[0], "%s", t); by[q][0] = 0; }
            add_number(by[q], sizeof by[0], o->no);
        }
    }
    for (q = 0; q < lines; q++) {
        if (with > 1) nk_labelf_colored(ctx, NK_TEXT_LEFT, dim, "%s: %s", by[q], said[q]);
        else nk_label_colored(ctx, said[q], NK_TEXT_LEFT, dim);
    }
    if (with > 1) nk_labelf_colored(ctx, NK_TEXT_LEFT, dim, "Moved together: %s", here);
    d = height_field(ctx, G.qgrab ? &G.qup : NULL, jspot_at(s, G.qend), 3000000 + 2 * G.qsel + G.qend, &first);
    if (d != 0 && !G.qgrab && !(first && spot_snap())) {
        memcpy(p, jspot_at(s, G.qend), 12); p[1] += d;
        jspot_move(&G.spots, G.mis_sel, G.qsel, G.qend, p);
        spot_changed("Moved", msg, msgn);
    }
    if (jspot_has(s, 0)) {
        a = a0 = spot_dir(s);
        nk_property_float(ctx, "#Direction:", -360, &a, 360, 5, 0.5f);
        if (a != a0 && !G.qgrab && !(run_first(4000000 + G.qsel) && spot_snap())) {
            jspot_turn(&G.spots, G.mis_sel, G.qsel, a - a0);
            spot_changed("Turned", msg, msgn);
        }
    }
    nk_layout_row_dynamic(ctx, row - 4, 2);
    if (btn_on(ctx, G.qgrab ? "Click to drop it" : "Move (G)", G.qgrab)) spot_grab();
    if (nk_button_label(ctx, "Deselect (Esc)")) { spot_drop(msg, msgn); spot_pick(-1, 0); return; }
    if (jspot_has(s, 0)) {
        if (nk_button_label(ctx, "Look from it")) spot_look();
        if (nk_button_label(ctx, "Face my way") && !G.qgrab) spot_edit(0, G.yaw * 180 / 3.14159265f - spot_dir(s), msg, msgn);
    }
}

/* m54: the picked soul */
static void soul_cam_fields(struct nk_context *ctx, char *msg, size_t msgn)
{
    JSl *so = soul_here(), now = *so;
    const float x = so->cam[1][0] - so->p[0], z = so->cam[1][2] - so->p[2];
    const float dir0 = x * x + z * z > 1e-6f ? atan2f(x, z) * 180 / 3.14159265f : 0, far0 = hypotf(x, z);
    const float up0 = so->cam[1][1] - so->p[1], from0 = hypotf(so->cam[0][0] - so->p[0], so->cam[0][2] - so->p[2]);
    float dir = dir0, far = far0, up = up0, from = from0, end[3];
    nk_property_float(ctx, "#Direction:", -360, &dir, 360, 5, 0.5f);
    nk_property_float(ctx, "#Stops away:", 1, &far, fmaxf(5000, far0), 5, 1);
    nk_property_float(ctx, "#Stops up:", fminf(-5000, up0), &up, fmaxf(5000, up0), 5, 1);
    nk_property_float(ctx, "#Starts away:", 1, &from, fmaxf(5000, from0), 1, 0.5f);
    if (G.ugrab) return;                        /* on the mouse: only shown */
    if (far0 < 1 && far == 1) far = far0;       /* the least it can be: not a change by hand */
    if (from0 < 1 && from == 1) from = from0;
    if (dir == dir0 && far == far0 && up == up0 && from == from0) return;
    if (dir != dir0 || far != far0 || up != up0) {
        end[0] = so->p[0] + sinf(dir * 3.14159265f / 180) * far;
        end[1] = so->p[1] + up;
        end[2] = so->p[2] + cosf(dir * 3.14159265f / 180) * far;
        jsoul_aim(&now, end);
    }
    if (from != from0) jsoul_start(&now, from);
    if (run_first(2000000 + G.usel) && soul_snap()) return;
    *so = now;
    soul_changed("Camera moved", msg, msgn);
}

static void soul_panel(struct nk_context *ctx, float row, char *msg, size_t msgn)
{
    JSl *so = soul_here();
    char nm[32];
    float d;
    int first = 0;
    nk_layout_row_dynamic(ctx, row - 6, 1);
    jsoul_name(so->id, nm, sizeof nm);
    nk_labelf(ctx, NK_TEXT_LEFT, "Graffiti soul: gives %s", nm);
    d = height_field(ctx, G.ugrab && !G.ucam ? &G.uup : NULL, so->p, 1000000 + G.usel, &first);
    if (d != 0 && !G.ugrab && !(first && soul_snap())) {
        so->p[1] += d; so->cam[0][1] += d; so->cam[1][1] += d;
        soul_changed("Moved", msg, msgn);
    }
    nk_layout_row_dynamic(ctx, row - 4, 2);
    if (btn_on(ctx, G.ugrab && !G.ucam ? "Click to drop it" : "Move (G)", G.ugrab && !G.ucam)) soul_grab();
    if (nk_button_label(ctx, "Deselect (Esc)")) { soul_drop(msg, msgn); soul_pick(-1); return; }
    nk_layout_row_dynamic(ctx, row - 6, 1);
    nk_label_colored(ctx, "Its camera, when it appears:", NK_TEXT_LEFT, nk_rgb(150, 150, 160));
    soul_cam_fields(ctx, msg, msgn);
    nk_layout_row_dynamic(ctx, row - 4, 2);
    if (btn_on(ctx, G.ugrab && G.ucam ? "Click to drop it" : "Move it (C)", G.ugrab && G.ucam)) soul_cam_grab();
    if (nk_button_label(ctx, "Look from it")) soul_look();
    nk_layout_row_dynamic(ctx, row - 4, 1);
    if (nk_button_label(ctx, "Put it where I'm looking from")) soul_cam_put(G.pos, msg, msgn);
}

/* m32: what a rail is, a part at a time: its flags as chosen (only the part changed is touched) */
static uint32_t rail_options(struct nk_context *ctx, float row, uint32_t v)
{
    static const char *mats[4] = { "Metal", "Concrete", "Cable", "Other" }, *pts[2] = { "10 points", "500 points" };
    const int mat = v >> 16 < 3 ? (int)(v >> 16) : 3, p500 = !!(v & RAIL_500);
    int m, p, pipe = !!(v & RAIL_PIPE), side = !!(v & RAIL_SIDE);
    nk_layout_row_dynamic(ctx, row - 4, 2);
    m = nk_combo(ctx, mats, mat == 3 ? 4 : 3, mat, (int)row - 6, nk_vec2(150, 160));
    p = nk_combo(ctx, pts, 2, p500, (int)row - 6, nk_vec2(150, 120));
    if (m != mat && m < 3) v = (v & 0xFFFFu) | (uint32_t)m << 16;
    if (p != p500) v ^= RAIL_500;
    nk_layout_row_dynamic(ctx, row - 6, 1);
    if (check(ctx, "Half-pipe edge", &pipe)) v = pipe ? v | RAIL_PIPE : v & ~(RAIL_PIPE | RAIL_SIDE);
    if (pipe && check(ctx, "    Pipe on the other side", &side)) v ^= RAIL_SIDE;
    return v;
}

/* m38: the surface tool: the type to paint, and what a click takes */
static void brush_panel(struct nk_context *ctx, float row)
{
    static const char *hows[3] = { "One face", "The surface round it", "All joined to it" };
    int k, how;
    nk_layout_row_dynamic(ctx, row - 8, 1);
    nk_label_colored(ctx, "Paint it as:", NK_TEXT_LEFT, nk_rgb(150, 150, 160));
    nk_layout_row_dynamic(ctx, row - 6, 2);
    for (k = 0; k < JST_NSURF - 1; k++) {       /* every type but "Other", in its colour */
        struct nk_rect b;
        if (jst_surf[k].flag == 8) continue;    /* what it does isn't known */
        b = nk_widget_bounds(ctx);
        if (btn_on(ctx, jst_surf[k].name, G.btype == k)) { G.btype = k; G.need = 1; }
        nk_fill_rect(nk_window_get_canvas(ctx), nk_rect(b.x + 5, b.y + 6, 7, b.h - 12), 2, nk_rgb(jst_surf[k].r, jst_surf[k].g, jst_surf[k].b));
    }
    nk_layout_row_dynamic(ctx, row - 8, 1);
    nk_label_colored(ctx, "A click takes:", NK_TEXT_LEFT, nk_rgb(150, 150, 160));
    nk_layout_row_dynamic(ctx, row - 4, 1);
    how = nk_combo(ctx, hows, 3, G.bhow, (int)row - 6, nk_vec2(260, 140));
    if (how != G.bhow) { G.bhow = how; G.bat = -1; G.need = 1; }
}

/* m60 */
static void shape_panel(struct nk_context *ctx, float row, char *msg, size_t msgn)
{
    static const char *hows[3] = { "One face", "The surface round it", "All joined to it" };
    static const char *ins[3] = { "Closed, with floor and walls", "Open, with floor and walls", "Only the hole" };
    static const int sides[3] = { JSH_CLOSED, JSH_OPEN, JSH_NONE };
    const struct nk_color dim = nk_rgb(150, 150, 160);
    int how, k;
    nk_layout_row_dynamic(ctx, row - 8, 1);
    if (G.sbox) {
        JSBox *x = &G.sbx, was = *x;
        nk_label(ctx, "A box", NK_TEXT_LEFT);
        nk_layout_row_dynamic(ctx, row - 6, 2);
        nk_property_float(ctx, "#Wide:", 4, &x->w, 4000, 5, 1);
        nk_property_float(ctx, "#High:", 4, &x->h, 4000, 5, 1);
        nk_property_float(ctx, "#Deep:", 4, &x->d, 4000, 5, 1);
        nk_property_float(ctx, "#Turn:", -360, &x->yaw, 360, 5, 0.5f);
        nk_property_float(ctx, "#X:", -100000, &x->at[0], 100000, 1, 0.5f);
        nk_property_float(ctx, "#Z:", -100000, &x->at[2], 100000, 1, 0.5f);
        nk_property_float(ctx, "#Foot:", -100000, &x->at[1], 100000, 1, 0.5f);
        if (memcmp(&was, x, sizeof was)) G.need = 1;
        nk_layout_row_dynamic(ctx, row - 4, 1);
        if (btn_on(ctx, G.bgrab ? "Click to drop it" : "Move (G)", G.bgrab)) G.bgrab = !G.bgrab;
        check(ctx, "What's seen too", &G.sseen);
        nk_layout_row_dynamic(ctx, row - 8, 1);
        nk_label_colored(ctx, "Cut out, what's behind it:", NK_TEXT_LEFT, dim);
        nk_layout_row_dynamic(ctx, row - 4, 1);
        G.sin = nk_combo(ctx, ins, 3, G.sin, (int)row - 6, nk_vec2(280, 140));
        nk_layout_row_dynamic(ctx, row - 4, 2);
        if (nk_button_label(ctx, "Cut it out")) { shape_do(SH_BOX, sides[G.sin], msg, msgn); return; }
        if (nk_button_label(ctx, "Make it solid")) { shape_do(SH_BOX, JSH_BLOCK, msg, msgn); return; }
        nk_layout_row_dynamic(ctx, row - 4, 1);
        if (nk_button_label(ctx, "Cancel (Esc)")) shape_escape();
        return;
    }
    nk_label_colored(ctx, "A click takes:", NK_TEXT_LEFT, dim);
    nk_layout_row_dynamic(ctx, row - 4, 1);
    how = nk_combo(ctx, hows, 3, G.bhow, (int)row - 6, nk_vec2(260, 140));
    if (how != G.bhow) { G.bhow = how; G.bat = -1; G.need = 1; }
    nk_layout_row_dynamic(ctx, row - 8, 1);
    if (!G.nspick) { nk_label_colored(ctx, "Click a face; Shift+click for more", NK_TEXT_LEFT, dim); return; }
    nk_labelf(ctx, NK_TEXT_LEFT, "%d face%s picked", G.nspick, G.nspick == 1 ? "" : "s");
    nk_layout_row_dynamic(ctx, row - 4, 2);
    if (nk_button_label(ctx, "Delete (Del)")) { shape_do(SH_DELETE, 0, msg, msgn); return; }
    if (nk_button_label(ctx, "Deselect (Esc)")) { shape_clear(); return; }
    nk_layout_row_dynamic(ctx, row - 4, 1);
    if (nk_button_label(ctx, "A box here, to cut or fill")) { shape_box_new(); return; }
    nk_layout_row_dynamic(ctx, row - 8, 1);
    if (!G.scor) { nk_label_colored(ctx, "Click a corner to move it", NK_TEXT_LEFT, dim); return; }
    nk_label(ctx, "The corner", NK_TEXT_LEFT);
    {
        static const char *nm[3] = { "#X:", "#Y:", "#Z:" };
        const float was[3] = { G.sto[0], G.sto[1], G.sto[2] };
        nk_layout_row_dynamic(ctx, row - 6, 3);
        for (k = 0; k < 3; k++) nk_property_float(ctx, nm[k], -100000, &G.sto[k], 100000, 1, 0.5f);
        if (memcmp(was, G.sto, 12)) G.need = 1;
    }
    nk_layout_row_dynamic(ctx, row - 4, 2);
    if (btn_on(ctx, G.sgrab ? "Click to drop it" : "Move (G)", G.sgrab)) G.sgrab = !G.sgrab;
    if (nk_button_label(ctx, "Put it there") && memcmp(G.sfrom, G.sto, 12)) shape_do(SH_MOVE, 0, msg, msgn);
}

/* m34: the picked rail: what it is, its point, deleting */
static void rail_panel(struct nk_context *ctx, float row)
{
    static Uint64 typed;                        /* the last change of a number: a run of them is one undo */
    const int r = G.rsel;
    uint32_t v;
    int k;
    nk_layout_row_dynamic(ctx, row - 6, 1);
    nk_labelf(ctx, NK_TEXT_LEFT, "Grind rail, %d points long", G.s.rn[r]);
    v = rail_options(ctx, row, rail_flags(r));
    if (v != rail_flags(r)) { ed_snap(); G.s.rflag[r] = v; G.s.rstate[r] |= JST_RAIL_EDITED; rail_changed(); }
    if (G.rpt >= 0) {
        static const char *nm[3] = { "#X:", "#Y:", "#Z:" };
        float p[3], p0[3];
        memcpy(p, G.s.rp + (size_t)(G.s.rs[r] + G.rpt) * 3, 12);
        memcpy(p0, p, 12);
        nk_layout_row_dynamic(ctx, row - 8, 1);
        nk_labelf_colored(ctx, NK_TEXT_LEFT, nk_rgb(255, 170, 60), "Its point %d of %d", G.rpt + 1, G.s.rn[r]);
        nk_layout_row_dynamic(ctx, row - 6, 2);
        for (k = 0; k < 3; k++) nk_property_float(ctx, nm[k], -100000.0f, &p[k], 100000.0f, 1.0f, 0.5f);
        if (memcmp(p, p0, 12)) {
            if (!G.nundo || SDL_GetTicks64() - typed > 700) ed_snap();
            typed = SDL_GetTicks64();
            rail_edit(r, RE_MOVE, G.rpt, p, 0);
        }
        nk_layout_row_dynamic(ctx, row - 4, 2);
        if (nk_button_label(ctx, "+ Point before")) rail_add_point(0);
        if (nk_button_label(ctx, "+ Point after")) rail_add_point(1);
        if (nk_button_label(ctx, G.s.rn[r] > 2 ? "Delete (Del)" : "(needs 2 points)")) rail_delete_point();
        if (nk_button_label(ctx, "Whole rail (Esc)")) { G.rpt = -1; G.need = 1; }
    } else {
        nk_layout_row_dynamic(ctx, row - 10, 1);
        nk_label_colored(ctx, "Drag its points to move them", NK_TEXT_LEFT, nk_rgb(150, 150, 160));
        nk_layout_row_dynamic(ctx, row - 4, 2);
        if (nk_button_label(ctx, "Delete rail (Del)")) rail_delete();
        if (nk_button_label(ctx, "Deselect (Esc)")) rail_pick(-1);
    }
}

/* m29t: every key and mouse move of the stage view, in one window */
static void shortcuts_window(struct nk_context *ctx, float x, float y, float hgt, float row)
{
    static const char *rows[][2] = {
        { "#Camera", "" },
        { "Left drag", "Look around" },
        { "Right drag", "Slide sideways, up and down" },
        { "Mouse wheel", "Forward, back" },
        { "W A S D / arrows", "Move" },
        { "Q / E", "Down / up" },
        { "Shift (held)", "Move faster" },
        { "#Picking", "" },
        { "1 to 9, 0", "What's edited: the panel's buttons, in order" },
        { "Click", "Pick one of what's edited" },
        { "Shift+click", "Add or take away a map piece" },
        { "T", "Add the pieces it touches" },
        { "I", "Add the pieces inside it" },
        { "Esc", "Deselect (or drop what's moving)" },
        { "#Changing what's picked", "" },
        { "G", "Move it with the mouse, click to drop" },
        { "", "(what's a mission's: over walls and floors)" },
        { "Right click", "Put it back (while moving)" },
        { "C", "Move a picked soul's or area's camera, click to drop" },
        { "[ / ]", "Turn 15 degrees (a soul: its camera)" },
        { "Shift+[ / ]", "Turn 90 degrees" },
        { "Page Up / Down", "Raise / lower 1 (Shift: 10)" },
        { "Ctrl+D", "Copy (a graffiti or can: another like it)" },
        { "Delete", "Delete" },
        { "#Grind rails", "" },
        { "R", "Rails: start or stop drawing one" },
        { "Click", "Add a point (snaps to corners and edges)" },
        { "Backspace", "Take back a point" },
        { "Enter", "Finish this rail, start another" },
        { "Esc", "Finish and stop drawing" },
        { "#Surfaces", "" },
        { "F", "Collision: start or stop painting surface types" },
        { "H", "Collision: start or stop changing its shape" },
        { "Click", "Paint what is white" },
        { "Alt+click", "Take the type under the mouse" },
        { "Esc", "Stop painting" },
        { "#A picked rail", "" },
        { "Click", "Pick a rail, or one of its points" },
        { "Drag a point", "Move it over surfaces (snaps as drawing does)" },
        { "Shift+drag", "Move it level, at its height" },
        { "Right click", "Put it back (while dragging)" },
        { "Page Up / Down", "Raise / lower the point or rail 1 (Shift: 10)" },
        { "Delete", "Delete the point, or the rail" },
        { "#Stage", "" },
        { "Ctrl+Z", "Undo" },
        { "Ctrl+S", "Save the stage" },
        { "F1", "This list" },
    };
    size_t i;
    /* m29w: on top while the mouse is on it, so its list takes the wheel */
    {
        struct nk_window *win = nk_window_find(ctx, "Keyboard shortcuts");
        if (win && NK_INBOX(ctx->input.mouse.pos.x, ctx->input.mouse.pos.y,
                            win->bounds.x, win->bounds.y, win->bounds.w, win->bounds.h))
            nk_window_set_focus(ctx, "Keyboard shortcuts");
    }
    if (nk_begin(ctx, "Keyboard shortcuts", nk_rect(x, y, 520, hgt < 300 ? 300 : hgt),
                 NK_WINDOW_BORDER | NK_WINDOW_TITLE | NK_WINDOW_MOVABLE | NK_WINDOW_CLOSABLE)) {
        for (i = 0; i < sizeof rows / sizeof rows[0]; i++) {
            if (rows[i][0][0] == '#') {
                nk_layout_row_dynamic(ctx, row - 4, 1);
                nk_label_colored(ctx, rows[i][0] + 1, NK_TEXT_LEFT, nk_rgb(230, 180, 60));
                continue;
            }
            nk_layout_row_template_begin(ctx, row - 10);
            nk_layout_row_template_push_static(ctx, 150);
            nk_layout_row_template_push_dynamic(ctx);
            nk_layout_row_template_end(ctx);
            nk_label(ctx, rows[i][0], NK_TEXT_LEFT);
            nk_label_colored(ctx, rows[i][1], NK_TEXT_LEFT, nk_rgb(190, 190, 200));
        }
    } else G.help = 0;                            /* closed with its x */
    nk_end(ctx);
}

/* m29w: the shortcuts window lies over the view: where the mouse is on it (or
 * a press began on it), the view takes no clicks, drags or wheel (
 * scrolling the list zoomed the view, dragging in it turned the camera) */
static int over_help(struct nk_context *ctx, struct nk_vec2 p)
{
    struct nk_window *win;
    if (!G.help || !(win = nk_window_find(ctx, "Keyboard shortcuts")))
        return 0;
    if (win->flags & (NK_WINDOW_HIDDEN | NK_WINDOW_CLOSED))
        return 0;
    return NK_INBOX(p.x, p.y, win->bounds.x, win->bounds.y, win->bounds.w, win->bounds.h);
}

/* ---- m65: one kind of thing at a time ---- */

/* nothing held or picked: what's held goes back where it was */
static void tool_clear(void)
{
    if (G.grab) obj_ungrab();
    if (G.ggrab) graf_ungrab();
    if (G.cgrab) can_ungrab();
    if (G.ugrab) soul_ungrab();
    if (G.qgrab) spot_ungrab();
    if (G.tgrab) thing_ungrab();
    if (G.zgrab) zone_ungrab();
    G.sel = G.gsel = G.csel = G.cnew = G.usel = G.qsel = G.tsel = G.tpt = G.zsel = -1;
    pset_clear();
    rail_pick(-1);
    if (G.draw) { draw_finish(); G.draw = 0; }
    if (G.shape) { G.shape = 0; shape_clear(); }
    if (G.brush) brush_set(0);
    G.need = 1;
}

static int tool_ok(int k) { return k >= ED_GRAF || (in_all() && G.s.has_bin && G.ed_ok); }

/* kind k edited from here on; shown, if it wasn't, for as long */
static void tool_set(int k)
{
    int *const shows[ED_KINDS][2] = { { &G.vis, &G.prop }, { &G.rail, NULL }, { &G.coll, NULL }, { &G.showgraf, NULL }, { &G.showpick, NULL }, { &G.showsoul, NULL },
                                      { &G.showmarks, NULL }, { &G.showexit, &G.showname }, { &G.showcam, NULL }, { &G.showparked, &G.showped } };
    int i;
    if (k < 0 || k >= ED_KINDS || !tool_ok(k)) return;
    tool_clear();
    if (k >= ED_GRAF) mis_show();
    if (k != G.edit) for (i = 0; i < 2; i++) { if (G.lit[i]) *G.lit[i] = 0; G.lit[i] = NULL; }
    G.edit = k;
    for (i = 0; i < 2; i++) if (shows[k][i] && !*shows[k][i]) { *shows[k][i] = 1; G.lit[i] = shows[k][i]; }
    if (k == ED_COLL) brush_set(1);
}

static void rail_draw(int on)                   /* the grind tool */
{
    if (on) { tool_set(ED_RAILS); G.draw = 1; G.dn = 0; }
    else if (G.draw) { draw_finish(); G.draw = 0; }
    G.need = 1;
}

static void tool_paint(char *msg, size_t msgn, int on)
{
    if (G.edit != ED_COLL) { if (on) tool_set(ED_COLL); return; }
    shape_set(0, msg, msgn);
    brush_set(on);
}

static void tool_shape(char *msg, size_t msgn, int on)
{
    if (G.edit != ED_COLL) { if (!on) return; tool_set(ED_COLL); }
    shape_set(on, msg, msgn);
    if (on && !G.shape && !G.brush) brush_set(1);       /* it said why not */
}

static const char *const s_tools[ED_KINDS] = { "Map", "Rails", "Collision", "Graffiti", "Cans", "Souls", "Spawns", "Ways out", "Cameras", "Traffic" };

static void tool_row(struct nk_context *ctx, float row)
{
    int k;
    nk_layout_row_dynamic(ctx, row - 4, 3);
    for (k = 0; k < ED_KINDS; k++) if (tool_ok(k) && btn_on(ctx, s_tools[k], G.edit == k) && G.edit != k) tool_set(k);
}

/* what of the kind edited is under the mouse, picked */
static void tool_click(float mx, float my, int shift)
{
    int k, end = 0;
    if (shift && G.edit != ED_MAP) return;
    G.need = 1;
    switch (G.edit) {
    case ED_MAP: {                              /* the prop or piece under it, or none */
        const uint32_t l = G.hover >> 28, ti = G.hover & 0x0FFFFFFFu;
        int pk = -1;
        if ((l == ID_STAGE || l == ID_SEE || l == ID_SHADOW) && G.s.tpiece && (int)ti < G.s.nt) pk = G.s.tpiece[ti];
        else if (l == ID_COLL && G.ctm && G.s.cpiece && (int)ti < G.s.nct && G.ctm[ti] >= 0) {
            pk = G.s.cpiece[G.ctm[ti]];
            if (pk < 0 && G.s.ctpiece) pk = G.s.ctpiece[ti];    /* of a model that goes over several: the face's own */
        }
        if (shift && pk >= 0) {                 /* m29: more pieces, or fewer */
            G.sel = -1;
            if (G.inset[pk]) pset_remove(pk); else pset_add(pk);
        } else {
            G.sel = l == ID_PROP ? jst_prop_of_tri(&G.s, (int)ti) : -1;
            pset_clear();
            if (pk >= 0) pset_add(pk);
        }
        pset_claim();
        break;
    }
    case ED_RAILS: rail_pick(rail_at(mx, my)); break;
    case ED_GRAF: G.gsel = graf_at(mx, my); break;
    case ED_CANS: can_pick(can_at(mx, my)); break;
    case ED_SOULS: soul_pick(soul_at(mx, my)); break;
    case ED_SPAWNS:
        k = spot_at(mx, my, &end);
        spot_pick(k, end);
        thing_pick(k < 0 ? thing_at(mx, my) : -1, -1);
        break;
    case ED_WAYS:
        k = thing_at(mx, my);
        thing_pick(k, -1);
        zone_pick(k < 0 ? zone_at(mx, my) : -1);
        break;
    case ED_CAMS: zone_pick(zone_at(mx, my)); break;
    case ED_TRAFFIC: thing_pick(thing_at(mx, my), -1); break;
    default: break;
    }
}

static void hint(struct nk_context *ctx, float row, const char *t)
{
    nk_layout_row_dynamic(ctx, row - 10, 1);
    nk_label_colored(ctx, t, NK_TEXT_LEFT, nk_rgb(150, 150, 160));
}

static void object_panel(struct nk_context *ctx, float row)
{
    const struct nk_color dim = nk_rgb(150, 150, 160);
    float v[3], hd, v0[3], hd0;
    int q, ch = 0;
    if (!obj_ok()) {
        hint(ctx, row, "Click a prop or a map piece");
        hint(ctx, row, "Shift+click for more pieces");
        return;
    }
    obj_get(v, &hd);
    memcpy(v0, v, sizeof v0);
    hd0 = hd;
    nk_layout_row_dynamic(ctx, row - 6, 1);
    if (obj_ok() == 1) nk_labelf(ctx, NK_TEXT_LEFT, "Prop %d (model %d, area %d)", G.sel, G.s.props[G.sel].model_id, G.s.props[G.sel].area);
    else {
        const JSPiece *pc = &G.s.pieces[G.psel];
        int ncm = 0, nr = 0, j;
        for (j = 0; j < G.npset; j++) { ncm += G.s.pieces[G.pset[j]].ncm; nr += G.s.pieces[G.pset[j]].nrail; }
        if (G.npset == 1)
            nk_labelf(ctx, NK_TEXT_LEFT, "%c%s %d (model %d)", toupper((unsigned char)kind_name(G.psel)[0]), kind_name(G.psel) + 1,
                      G.psel, G.s.models[pc->model].id);
        else nk_labelf(ctx, NK_TEXT_LEFT, "%d map pieces", G.npset);
        nk_labelf_colored(ctx, NK_TEXT_LEFT, dim, "Takes %d collision part%s, %d rail%s with it",
                          ncm, ncm == 1 ? "" : "s", nr, nr == 1 ? "" : "s");
    }
    nk_layout_row_dynamic(ctx, row - 6, 2);
    for (q = 0; q < 3; q++) {
        static const char *nmx[3] = { "#X:", "#Y:", "#Z:" };
        nk_property_float(ctx, nmx[q], -100000.0f, &v[q], 100000.0f, 1.0f, 0.5f);
    }
    nk_property_float(ctx, "#Turn:", -360.0f, &hd, 360.0f, 15.0f, 1.0f);
    for (q = 0; q < 3; q++) ch |= v[q] != v0[q];
    if (ch || hd != hd0) { if (!G.grab) ed_snap(); obj_set(v, hd); }
    nk_layout_row_dynamic(ctx, row - 4, 2);
    if (btn_on(ctx, G.grab ? "Click to drop it" : "Move (G)", G.grab)) obj_grab();
    if (nk_button_label(ctx, "Copy (Ctrl+D)")) { if (obj_ok() == 1) ed_copy(G.sel); else obj_copy_pieces(); }
    if (nk_button_label(ctx, "Turn left ([)")) { ed_snap(); obj_turn(-15); }
    if (nk_button_label(ctx, "Turn right (])")) { ed_snap(); obj_turn(15); }
    if (obj_ok() == 2) {
        if (nk_button_label(ctx, "+ Touching (T)")) obj_add_touching();
        if (nk_button_label(ctx, "+ Inside (I)")) obj_add_inside();
    }
    if (nk_button_label(ctx, "Delete (Del)")) obj_delete();
    if (nk_button_label(ctx, "Deselect (Esc)")) obj_unpick();
}

static void rails_panel(struct nk_context *ctx, float row)
{
    const struct nk_color dim = nk_rgb(150, 150, 160);
    int n[RC_N], k;
    nk_layout_row_dynamic(ctx, row - 4, 1);
    if (btn_on(ctx, "Draw a rail (R)", G.draw)) rail_draw(!G.draw);
    if (G.draw) {                               /* m29j */
        nk_layout_row_dynamic(ctx, row - 8, 1);
        nk_labelf_colored(ctx, NK_TEXT_LEFT, nk_rgb(90, 255, 120), "This rail: %d point%s (click surfaces)", G.dn, G.dn == 1 ? "" : "s");
        G.drawflag = rail_options(ctx, row, G.drawflag);
        nk_layout_row_dynamic(ctx, row - 4, 2);
        if (nk_button_label(ctx, "Back a point")) { if (G.dn > 0) G.dn--; }
        if (nk_button_label(ctx, "Finish rail")) draw_finish();
        return;
    }
    if (rail_editable(G.rsel)) { rail_panel(ctx, row); return; }    /* m34 */
    hint(ctx, row, "Or click one to change it");
    nk_layout_row_dynamic(ctx, row - 6, 1);
    check(ctx, "Coloured by what they are", &G.rbytype);            /* m29k, m32 */
    rails_count(n);
    if (G.rbytype) {
        static const char *const nm[RC_N] = { "Metal", "Concrete", "Cable", "Other", "500 points", "Half-pipe edge" };
        for (k = 0; k < RC_N; k++) {
            struct nk_command_buffer *cv = nk_window_get_canvas(ctx);
            struct nk_rect b;
            const uint8_t *c = rail_colour((uint32_t)k << 16);
            if (!n[k]) continue;
            nk_layout_row_template_begin(ctx, row - 10);
            nk_layout_row_template_push_static(ctx, 44);
            nk_layout_row_template_push_dynamic(ctx);
            nk_layout_row_template_end(ctx);
            b = nk_widget_bounds(ctx);
            b.x += 20; b.y += b.h / 2 - 3; b.w = 20; b.h = 6;
            if (k == RC_PIPE) { nk_fill_rect(cv, nk_rect(b.x, b.y, 8, 6), 1, dim); nk_fill_rect(cv, nk_rect(b.x + 12, b.y, 8, 6), 1, dim); }
            else if (k == RC_500) { nk_fill_rect(cv, b, 1, dim); nk_fill_rect(cv, nk_rect(b.x, b.y + 2, 20, 2), 0, nk_rgb(255, 255, 255)); }
            else nk_fill_rect(cv, b, 1, nk_rgb(c[0], c[1], c[2]));
            nk_spacing(ctx, 1);
            nk_labelf(ctx, NK_TEXT_LEFT, "%s: %d", nm[k], n[k]);
        }
    }
}

static void collision_panel(struct nk_context *ctx, float row, char *msg, size_t msgn)
{
    int k;
    nk_layout_row_dynamic(ctx, row - 4, 2);
    if (btn_on(ctx, "Paint (F)", G.brush && !G.shape) && (!G.brush || G.shape)) tool_paint(msg, msgn, 1);
    if (btn_on(ctx, "Shape (H)", G.shape) && !G.shape) tool_shape(msg, msgn, 1);
    if (G.shape) shape_panel(ctx, row, msg, msgn);
    else if (G.brush) brush_panel(ctx, row);
    else hint(ctx, row, "What faces are, or their shape");
    if (G.coll) {                               /* each surface type, with its colour */
        char t[128];
        hint(ctx, row, "Shown:");
        for (k = 0; k < JST_NSURF; k++) {
            struct nk_rect b;
            if (!G.scount[k]) continue;
            nk_layout_row_template_begin(ctx, row - 10);
            nk_layout_row_template_push_static(ctx, 34);
            nk_layout_row_template_push_dynamic(ctx);
            nk_layout_row_template_end(ctx);
            b = nk_widget_bounds(ctx);
            nk_fill_rect(nk_window_get_canvas(ctx), nk_rect(b.x + 20, b.y + 5, 10, b.h - 10), 2,
                         nk_rgb(jst_surf[k].r, jst_surf[k].g, jst_surf[k].b));
            nk_spacing(ctx, 1);
            snprintf(t, sizeof t, "%s (%d)", jst_surf[k].name, G.scount[k]);
            check(ctx, t, &G.surf[k]);
        }
    }
}

static void graf_panel(struct nk_context *ctx, float row, char *msg, size_t msgn)
{
    const struct nk_color dim = nk_rgb(150, 150, 160);
    char t[256];
    int k;
    if (graf_on() && G.gsel >= 0 && G.gsel < G.graf.ntag) {     /* m42 */
        const int g = G.gsel;
        nk_layout_row_dynamic(ctx, row - 6, 1);
        nk_label(ctx, graf_text(g, t, sizeof t), NK_TEXT_LEFT);
        if (G.ghere[G.gsel] == JG_LOCKED || !jg_can_have(&G.graf, graf_mis()))      /* m44 */
            nk_label_colored(ctx, G.ghere[G.gsel] == JG_LOCKED ? "Can't be sprayed in this mission" : "Nothing is sprayed in this mission", NK_TEXT_LEFT, nk_rgb(230, 170, 90));
        else if (!G.gnew) {                         /* m67 */
            int on = G.ghere[G.gsel] == JG_SPRAY;
            const int was = on;
            snprintf(t, sizeof t, "In mission %04d", G.misno[G.mis_sel]);
            check(ctx, t, &on);
            if (on != was) graf_have(on, msg, msgn);
            if (G.gsel < 0) return;
        }
        if (G.graf.tag[g].type < 5) {               /* m49 */
            int k;
            nk_layout_row_dynamic(ctx, row - 4, 5);
            for (k = 0; k < 5; k++) if (btn_on(ctx, jg_type[k], G.gsel >= 0 && G.graf.tag[G.gsel].type == k)) graf_size(k, msg, msgn);
        }
        {   /* m46: always a row, so that the buttons don't move under the mouse */
            const JTag *t2 = &G.graf.tag[G.gsel >= 0 ? G.gsel : g];
            nk_layout_row_dynamic(ctx, row - 8, 1);
            if (graf_nowhere()) nk_label_colored(ctx, "Point at a wall", NK_TEXT_LEFT, dim);     /* m50 */
            else if (t2->moved && t2->found < GRAF_LIES)
                nk_labelf_colored(ctx, NK_TEXT_LEFT, nk_rgb(255, 110, 90), t2->type < 5 ? "%d%% of it has no wall to be on" : "%d%% of it isn't on the ground", (int)(100.5f - 100 * t2->found));
            else nk_label_colored(ctx, t2->type < 5 ? "All of it is on a wall" : "On the ground", NK_TEXT_LEFT, dim);
        }
        nk_layout_row_dynamic(ctx, row - 4, 2);
        if (btn_on(ctx, G.ggrab ? "Click to drop it" : "Move (G)", G.ggrab)) graf_grab(msg, msgn);
        if (nk_button_label(ctx, "Deselect (Esc)")) { graf_drop(msg, msgn); G.gsel = -1; G.need = 1; }
        if (nk_button_label(ctx, "Turn left ([)")) graf_nudge(15, 0, msg, msgn);
        if (nk_button_label(ctx, "Turn right (])")) graf_nudge(-15, 0, msg, msgn);
        nk_layout_row_dynamic(ctx, row - 4, 1);
        if (nk_button_label(ctx, "Remove (Del)")) { graf_remove(g, msg, msgn); return; }
        if (in_all() && !G.ggrab && G.gsel >= 0) {      /* m66 */
            const int has = jg_here(&G.graf, -1, G.gsel), of = jg_set_size(&G.graf, G.gsel);
            if (has < of) {
                hint(ctx, row, has == 1 ? "Only in this mission" : "Not in all of the missions");
                nk_layout_row_dynamic(ctx, row - 4, 1);
                snprintf(t, sizeof t, "Put it in all %d", of);
                if (nk_button_label(ctx, t)) graf_everywhere(msg, msgn);
            }
        }
        return;
    }
    if (graf_on() && graf_mis() >= 0) {         /* m50 */
        hint(ctx, row, "Add one, or click one to change it:");
        nk_layout_row_dynamic(ctx, row - 4, 5);
        for (k = 0; k < 5; k++) if (nk_button_label(ctx, jg_type[k])) graf_new(k, msg, msgn);
    } else hint(ctx, row, "None can be added in this mission");
    if (!graf_on()) return;
    if (G.gkept >= 0) graf_refresh();           /* m67: no longer picked: hidden, if they are */
    nk_layout_row_dynamic(ctx, row - 8, 1);
    nk_labelf(ctx, NK_TEXT_LEFT, "%d to spray in this mission", graf_count(-1, JG_SPRAY));
    for (k = 0; k < 6 && G.showgraf; k++) {  /* each size, with its colour */
        struct nk_rect b;
        if (!graf_count(k, JG_SPRAY)) continue;
        nk_layout_row_template_begin(ctx, row - 10);
        nk_layout_row_template_push_static(ctx, 44);
        nk_layout_row_template_push_dynamic(ctx);
        nk_layout_row_template_end(ctx);
        b = nk_widget_bounds(ctx);
        nk_fill_rect(nk_window_get_canvas(ctx), nk_rect(b.x + 30, b.y + 5, 10, b.h - 10), 2, nk_rgb(graf_col[k][0], graf_col[k][1], graf_col[k][2]));
        nk_spacing(ctx, 1);
        nk_labelf(ctx, NK_TEXT_LEFT, "%s: %d", jg_type[k], graf_count(k, JG_SPRAY));
    }
    nk_layout_row_dynamic(ctx, row - 8, 1);
    if (graf_count(-1, JG_LOCKED)) nk_labelf_colored(ctx, NK_TEXT_LEFT, dim, "Only their paint, grey: %d", graf_count(-1, JG_LOCKED));     /* m44 */
    if (G.nunused) {
        snprintf(t, sizeof t, "Those not in this mission (%d)", G.nunused);
        if (check(ctx, t, &G.gunused)) graf_refresh();
    }
}

static void cans_panel(struct nk_context *ctx, float row, char *msg, size_t msgn)
{
    if (!cans_on()) return;
    if (G.csel >= 0 || G.cnew >= 0) {           /* m51 */
        static const int ty[3] = { JC_YELLOW, JC_BLUE, JC_RED2 };
        static const char *const nm[3] = { "Yellow", "Blue", "Red" };
        const JCMission *cm = &G.cans.mis[G.mis_sel];
        const int now = G.cnew >= 0 ? G.cnew : G.csel < cm->n ? cm->can[G.csel].type : -1;
        int k;
        nk_layout_row_dynamic(ctx, row - 6, 1);
        if (G.cnew >= 0) nk_label(ctx, "Click where cans go", NK_TEXT_LEFT);
        else nk_labelf(ctx, NK_TEXT_LEFT, "%s%s", jcan_name(now), now == JC_YELLOW ? ": 1 can" : now == JC_BLUE ? ": 5 cans" : now == JC_RED || now == JC_RED2 ? ": health" : "");
        nk_layout_row_dynamic(ctx, row - 4, 3);
        for (k = 0; k < 3; k++)
            if (btn_on(ctx, nm[k], now == ty[k] || (k == 2 && now == JC_RED))) { if (G.cnew >= 0) can_new(ty[k], msg, msgn); else can_edit(NULL, ty[k], 0, msg, msgn); }
        nk_layout_row_dynamic(ctx, row - 6, 1);
        can_height_edit(ctx, msg, msgn);
        if (G.cnew >= 0) {
            nk_layout_row_dynamic(ctx, row - 4, 1);
            if (nk_button_label(ctx, "Done (Esc)")) can_new(-1, msg, msgn);
        } else if (G.csel >= 0) {
            nk_layout_row_dynamic(ctx, row - 4, 2);
            if (btn_on(ctx, G.cgrab ? "Click to drop it" : "Move (G)", G.cgrab)) can_grab();
            if (nk_button_label(ctx, "Deselect (Esc)")) { can_drop(msg, msgn); can_pick(-1); }
            if (nk_button_label(ctx, "Remove (Del)")) can_edit(NULL, -1, 1, msg, msgn);
            if (G.csel >= 0 && nk_button_label(ctx, "More (Ctrl+D)")) can_new(now, msg, msgn);
        }
        return;
    }
    if (jcan_list(&G.cans, G.mis_sel) < 0) { hint(ctx, row, "This mission puts out no cans"); return; }
    hint(ctx, row, "Add some, or click one to change it:");
    nk_layout_row_dynamic(ctx, row - 4, 3);
    if (nk_button_label(ctx, "Yellow")) can_new(JC_YELLOW, msg, msgn);
    if (nk_button_label(ctx, "Blue")) can_new(JC_BLUE, msg, msgn);
    if (nk_button_label(ctx, "Red")) can_new(JC_RED2, msg, msgn);
    nk_layout_row_dynamic(ctx, row - 8, 1);
    nk_labelf(ctx, NK_TEXT_LEFT, "%d in this mission", G.cans.mis[G.mis_sel].n);
}

/* the options of the kind edited, and what's picked of it */
static void tool_panel(struct nk_context *ctx, float row, char *msg, size_t msgn)
{
    const int on = G.edit >= ED_GRAF && G.mis_sel >= 0 && G.mis_sel < G.nmis;
    char t[96];
    if (G.edit >= ED_GRAF && !on) { hint(ctx, row, "No mission on this stage"); return; }
    if (on && !G.showmis) { hint(ctx, row, "The mission isn't shown: see View"); return; }
    if (soul_here()) { soul_panel(ctx, row, msg, msgn); return; }    /* m54 */
    if (spot_here()) { spot_panel(ctx, row, msg, msgn); return; }    /* m56 */
    if (thing_here()) { thing_panel(ctx, row, msg, msgn); return; }  /* m57 */
    if (zone_here()) { zone_panel(ctx, row, msg, msgn); return; }    /* m58 */
    switch (G.edit) {
    case ED_MAP: object_panel(ctx, row); break;
    case ED_RAILS: rails_panel(ctx, row); break;
    case ED_COLL: collision_panel(ctx, row, msg, msgn); break;
    case ED_GRAF: graf_panel(ctx, row, msg, msgn); break;
    case ED_CANS: cans_panel(ctx, row, msg, msgn); break;
    case ED_SOULS:
        hint(ctx, row, G.souls.mis[G.mis_sel].n ? "Click one, white, to change it" : "This mission has none");
        break;
    case ED_SPAWNS:
        hint(ctx, row, "Click a spawn, green, to change it");
        nk_layout_row_dynamic(ctx, row - 8, 1);
        snprintf(t, sizeof t, "Fall-out areas too, purple (%d)", jthing_count(&G.things, G.mis_sel, JT_FALL));
        check(ctx, t, &G.showwarp);
        break;
    case ED_WAYS:
        hint(ctx, row, "Click a trigger line, yellow, or the");
        hint(ctx, row, "green box of an exit's name");
        nk_layout_row_dynamic(ctx, row - 4, 1);
        if (G.misno[G.mis_sel] < 1000 && nk_button_label(ctx, "Add a way out")) line_new(msg, msgn);     /* m59 */
        break;
    case ED_CAMS: hint(ctx, row, "Click a camera, or its box"); break;
    default:
        hint(ctx, row, "Add one, or click one to change it:");
        nk_layout_row_dynamic(ctx, row - 4, 2);
        if (nk_button_label(ctx, "Add a car")) thing_new(JT_CAR, msg, msgn);
        if (nk_button_label(ctx, "Add somebody")) thing_new(JT_WALKER, msg, msgn);
        nk_layout_row_dynamic(ctx, row - 8, 1);
        snprintf(t, sizeof t, "Parked cars, blue (%d)", jthing_count(&G.things, G.mis_sel, JT_CAR));
        check(ctx, t, &G.showparked);
        snprintf(t, sizeof t, "The crowd, pink (%d)", jthing_count(&G.things, G.mis_sel, JT_WALKER));
        check(ctx, t, &G.showped);
        break;
    }
}

/* whose things a change changes */
static void whose_rows(struct nk_context *ctx, float row)
{
    const struct nk_color all = nk_rgb(230, 180, 60), one = nk_rgb(110, 200, 255);
    const int no = G.nmis > 0 && G.mis_sel >= 0 && G.mis_sel < G.nmis ? G.misno[G.mis_sel] : -1, g = no < 0 ? 0 : jp_mission_group(no);
    nk_layout_row_dynamic(ctx, row - 10, 1);
    if (!G.s.has_bin || !G.ed_ok) nk_label_colored(ctx, G.s.has_bin ? "The stage itself can't be edited" : "No .bin: no collision, rails, props", NK_TEXT_LEFT, nk_rgb(230, 170, 90));
    if (!in_all()) nk_labelf_colored(ctx, NK_TEXT_LEFT, one, "Changes only mission %04d", no);
    else if (G.edit < ED_GRAF) nk_label_colored(ctx, "Changes the stage, in every mission", NK_TEXT_LEFT, all);
    else if (g >= 1 && g <= 9) nk_label_colored(ctx, "Changes every story mission", NK_TEXT_LEFT, all);
    else nk_labelf_colored(ctx, NK_TEXT_LEFT, all, "Changes every one of its %s", g == 10 ? "test runs" : g == 11 ? "tutorials" : g == 12 ? "versus modes" : "kind");
}

/* the mission shown: m29s: the stage's by number and name (GG Notebook) */
static void mission_row(struct nk_context *ctx, float row)
{
    if (G.nmis > 0 && (G.showmis || !in_all())) {
        const char *items[128];
        static char lab[128][96];
        const int n = G.nmis < 128 ? G.nmis : 128;
        int k, sel;
        for (k = 0; k < n; k++) items[k] = mis_label(k, lab[k], sizeof lab[k]);
        if (in_all()) nk_layout_row_dynamic(ctx, row - 10, 1);
        if (in_all()) nk_label_colored(ctx, "The mission shown:", NK_TEXT_LEFT, nk_rgb(150, 150, 160));
        nk_layout_row_dynamic(ctx, row - 4, 1);
        sel = nk_combo(ctx, items, n, G.mis_sel, (int)row - 6, nk_vec2(420, 380));
        if (sel != G.mis_sel) mis_pick(sel);
    }
}

/* what's shown, whatever is edited */
static void view_rows(struct nk_context *ctx, float row)
{
    const int was = G.showcars, mis = G.showmis;
    nk_layout_row_dynamic(ctx, row - 8, 2);
    check(ctx, "Models", &G.vis);
    check(ctx, "See-through", &G.see);
    check(ctx, "Props", &G.prop);
    check(ctx, "Rails", &G.rail);
    check(ctx, "Collision", &G.coll);
    check(ctx, "Car routes", &G.showcars);
    if (G.s.nshadow) {
        check(ctx, "Shadows", &G.shadows);
        check(ctx, "Shadow mesh", &G.shadow);
    }
    if (G.showcars && (!was || !G.cars_done)) { cars_load(); G.need = 1; }      /* m29r: or a new stage opened with it on */
    nk_layout_row_dynamic(ctx, row - 8, 1);
    check(ctx, "What the mission has on it:", &G.showmis);
    if (G.showmis && !mis) mis_show();
    if (!G.showmis || G.nmis <= 0) return;
    nk_layout_row_dynamic(ctx, row - 8, 2);
    check(ctx, "Graffiti", &G.showgraf);
    check(ctx, "Cans", &G.showpick);
    check(ctx, "Souls", &G.showsoul);
    check(ctx, "Spawns", &G.showmarks);
    check(ctx, "Ways out", &G.showexit);
    check(ctx, "Exit names", &G.showname);
    check(ctx, "Fall-outs", &G.showwarp);
    check(ctx, "Cameras", &G.showcam);
    check(ctx, "Parked cars", &G.showparked);
    check(ctx, "Crowd", &G.showped);
}

int s3d_draw(struct nk_context *ctx, SDL_Renderer *ren, float x, float y, float w, float h, float row,
             char *msg, size_t msgn, const char *export_dir, void (*more)(struct nk_context *ctx, float row))
{
    const float cw = 320;
    int back = 0, k;
    if (!G.open) return 1;
    /* m65: a top bar, whose things are changed, undo and save, a button for each kind of thing with its options and what's
     * picked under them, then folding sections (View, Camera, Files) */
    if (nk_begin(ctx, "Stage", nk_rect(x, y, cw, h), NK_WINDOW_BORDER)) {
        const struct nk_color dim = nk_rgb(150, 150, 160);
        nk_layout_row_template_begin(ctx, row);
        nk_layout_row_template_push_static(ctx, 108);
        nk_layout_row_template_push_dynamic(ctx);
        nk_layout_row_template_end(ctx);
        if (nk_button_label(ctx, G.mistab ? "< Missions" : "< Stages")) {
            if ((G.dirty || G.gdirty) && !G.leave_ask) {       /* m28: not without asking */
                G.leave_ask = 1;
                snprintf(msg, msgn, "Unsaved changes to %s: Save them, or press the same button again to leave without saving.", G.s.name);
            } else back = 1;
        }
        nk_labelf(ctx, NK_TEXT_LEFT, "  %s%s", G.s.name, G.dirty || G.gdirty ? "  (unsaved)" : "");
        whose_rows(ctx, row);
        if ((G.s.has_bin && G.ed_ok) || !in_all()) {
            nk_layout_row_dynamic(ctx, row - 2, 2);
            if (nk_button_label(ctx, G.nundo || s_nswas ? "Undo (Ctrl+Z)" : "Nothing to undo")) ed_undo();
            if (btn_on(ctx, G.dirty || G.gdirty ? "Save (Ctrl+S)" : "Saved", G.dirty || G.gdirty) && (G.dirty || G.gdirty)) save_all(msg, msgn);
        }
        tool_row(ctx, row);
        mission_row(ctx, row);              /* under them, so that they stay in place when it comes */
        tool_panel(ctx, row, msg, msgn);

        if (nk_tree_push(ctx, NK_TREE_TAB, "View", NK_MAXIMIZED)) {
            view_rows(ctx, row);
            nk_tree_pop(ctx);
        }

        /* Camera */
        if (nk_tree_push(ctx, NK_TREE_TAB, "Camera", NK_MINIMIZED)) {
            nk_layout_row_dynamic(ctx, row - 4, 2);
            if (nk_button_label(ctx, "Overview")) overview();
            if (nk_button_label(ctx, "From above")) {
                float c[3] = { (G.s.lo[0] + G.s.hi[0]) * 0.5f, 0, (G.s.lo[2] + G.s.hi[2]) * 0.5f };
                float size = fmaxf(G.s.hi[0] - G.s.lo[0], G.s.hi[2] - G.s.lo[2]);
                G.pos[0] = c[0]; G.pos[1] = G.s.hi[1] + size * 0.75f; G.pos[2] = c[2];
                G.yaw = 0; G.pitch = -1.5607f;
                G.need = 1;
            }
            {
                float size = fmaxf(G.s.hi[0] - G.s.lo[0], G.s.hi[2] - G.s.lo[2]), sp = G.speed;
                nk_layout_row_dynamic(ctx, row - 8, 1);
                nk_labelf(ctx, NK_TEXT_LEFT, "Speed: %.0f a second", G.speed);
                nk_slider_float(ctx, size * 0.01f, &sp, size * 1.0f, size * 0.005f);
                G.speed = sp;
            }
            nk_layout_row_dynamic(ctx, row - 10, 1);
            nk_labelf_colored(ctx, NK_TEXT_LEFT, dim, "At %.0f, %.0f, %.0f; drawn in %.0f ms", G.pos[0], G.pos[1], G.pos[2], G.ms);
            nk_tree_pop(ctx);
        }

        /* Files */
        if (nk_tree_push(ctx, NK_TREE_TAB, "Files", NK_MINIMIZED)) {
            nk_layout_row_dynamic(ctx, row - 4, 1);
            if (nk_button_label(ctx, "Export as .obj")) {
                char dir[LPATH], err[512];
                pjoin(dir, export_dir, G.s.name);
                if (jst_write_obj(&G.s, dir, err, sizeof err)) snprintf(msg, msgn, "%s", err);
                else snprintf(msg, msgn, "%s exported to %s: %s_visual.obj (with its textures), %s_collision.obj, %s_rails.obj.",
                              G.s.name, dir, G.s.name, G.s.name, G.s.name);
            }
            if (more) more(ctx, row);
            nk_tree_pop(ctx);
        }

        nk_layout_row_dynamic(ctx, row, 1);
        if (btn_on(ctx, "Keyboard shortcuts (F1)", G.help)) G.help = !G.help;
    }
    nk_end(ctx);

    if (nk_begin(ctx, "Stage view", nk_rect(x + cw, y, w - cw, h), NK_WINDOW_BORDER | NK_WINDOW_NO_SCROLLBAR)) {
        struct nk_input *in = &ctx->input;
        struct nk_rect b;
        char hv[160];
        nk_layout_row_dynamic(ctx, row - 6, 1);
        if (G.qhover >= 0 && G.mis_sel >= 0 && G.mis_sel < G.spots.nmis && G.qhover < G.spots.mis[G.mis_sel].n)
            spot_name(&G.spots.mis[G.mis_sel].s[G.qhover], G.qhend, hv, sizeof hv);      /* m64 */
        else hover_text(hv, sizeof hv);
        nk_label(ctx, hv[0] ? hv : "Point at something to see what it is.   F1: keyboard shortcuts", NK_TEXT_LEFT);
        nk_layout_row_dynamic(ctx, h - row - 30, 1);
        if (nk_widget(&b, ctx) != NK_WIDGET_INVALID) {
            int bw = (int)b.w, bh = (int)b.h, hover = nk_input_is_mouse_hovering_rect(in, b), moved = 0, scale;
            int lfree = !over_help(ctx, in->mouse.buttons[NK_BUTTON_LEFT].clicked_pos),    /* m29w */
                rfree = !over_help(ctx, in->mouse.buttons[NK_BUTTON_RIGHT].clicked_pos);
            if (over_help(ctx, in->mouse.pos))
                hover = 0;
            uint64_t now = SDL_GetTicks64();
            float dt = G.last_t ? (float)(now - G.last_t) / 1000.0f : 0;
            float f[3], r[3], u[3];
            G.last_t = now;
            if (dt > 0.1f) dt = 0.1f;
            if (bw < 16) bw = 16;
            if (bh < 16) bh = 16;
            if (bw > 3840) bw = 3840;
            if (bh > 2160) bh = 2160;
            if (bw != G.tw || bh != G.th || !G.rt) {
                if (G.rt) SDL_DestroyTexture(G.rt);
                G.rt = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, bw, bh);
                free(G.fb); free(G.zb); free(G.idb); free(G.sb); free(G.rb);
                G.rb = (uint16_t *)calloc((size_t)bw * bh, sizeof(uint16_t));
                G.fb = (uint8_t *)malloc((size_t)bw * bh * 4);
                G.zb = (float *)malloc(sizeof(float) * (size_t)bw * bh);
                G.idb = (uint32_t *)malloc(sizeof(uint32_t) * (size_t)bw * bh);
                G.sb = (int8_t *)calloc((size_t)bw * bh, 1);
                G.tw = bw; G.th = bh;
                G.need = 1;
            }
            basis(f, r, u);
            /* m34: the picked rail's points dragged (before the look, so the view stays) */
            if (hover && lfree && G.rail && !G.draw && !G.grab && rail_editable(G.rsel) && nk_input_is_mouse_pressed(in, NK_BUTTON_LEFT)) {
                int pt = rail_point_at(in->mouse.pos.x - b.x, in->mouse.pos.y - b.y);
                if (pt >= 0) { G.rpt = pt; G.rdrag = 1; G.px0 = in->mouse.pos.x; G.py0 = in->mouse.pos.y; G.need = 1; }
            }
            if (G.rdrag && G.rsel >= 0 && G.rpt >= 0) {
                const Uint8 *ks = SDL_GetKeyboardState(NULL);
                float mx = in->mouse.pos.x - b.x, my = in->mouse.pos.y - b.y, to[3];
                const float *at = G.s.rp + (size_t)(G.s.rs[G.rsel] + G.rpt) * 3;
                int first = 0, sn;
                if (G.rdrag == 1 && (fabsf(in->mouse.pos.x - G.px0) > 3 || fabsf(in->mouse.pos.y - G.py0) > 3)) { ed_snap(); G.rdrag = 2; first = 1; }
                if (G.rdrag == 2) {
                    int none = ks[SDL_SCANCODE_LSHIFT] || ks[SDL_SCANCODE_RSHIFT] ? ed_ray_y(mx, my, at[1], to) : !hover || draw_hit(mx, my, to, &sn);
                    if (first) rail_edit(G.rsel, RE_MOVE, G.rpt, none ? at : to, 0);   /* new points: the old ones stay for undo */
                    else if (!none && memcmp(to, at, 12)) rail_edit(G.rsel, RE_MOVE, G.rpt, to, 1);
                    if (nk_input_is_mouse_pressed(in, NK_BUTTON_RIGHT)) { ed_undo(); G.press = 0; }
                }
                if (!in->mouse.buttons[NK_BUTTON_LEFT].down) G.rdrag = 0;
            }
            if (!G.grab && !G.rdrag && lfree && nk_input_has_mouse_click_down_in_rect(in, NK_BUTTON_LEFT, b, nk_true) && (in->mouse.delta.x || in->mouse.delta.y)) {
                G.yaw += in->mouse.delta.x * 0.005f;
                G.pitch -= in->mouse.delta.y * 0.005f;
                if (G.pitch > 1.56f) G.pitch = 1.56f;
                if (G.pitch < -1.56f) G.pitch = -1.56f;
                moved = 1;
            }
            if (rfree && nk_input_has_mouse_click_down_in_rect(in, NK_BUTTON_RIGHT, b, nk_true) && (in->mouse.delta.x || in->mouse.delta.y)) {
                float k2 = G.speed * 0.004f;
                for (k = 0; k < 3; k++) G.pos[k] += -in->mouse.delta.x * k2 * r[k] + in->mouse.delta.y * k2 * u[k];
                moved = 1;
            }
            if (hover && in->mouse.scroll_delta.y != 0) {
                for (k = 0; k < 3; k++) G.pos[k] += f[k] * in->mouse.scroll_delta.y * G.speed * 0.15f;
                in->mouse.scroll_delta.y = 0;
                moved = 1;
            }
            if (hover && dt > 0) {
                const Uint8 *ks = SDL_GetKeyboardState(NULL);
                float mv[3] = { 0, 0, 0 }, sp = G.speed * dt * ((ks[SDL_SCANCODE_LSHIFT] || ks[SDL_SCANCODE_RSHIFT]) ? 4.0f : 1.0f);
                float fl[3] = { f[0], 0, f[2] }, fl_l = sqrtf(f[0] * f[0] + f[2] * f[2]);
                if (fl_l > 1e-4f) { fl[0] /= fl_l; fl[2] /= fl_l; }
                int ctl = ks[SDL_SCANCODE_LCTRL] || ks[SDL_SCANCODE_RCTRL];   /* m29t: Ctrl+S / Ctrl+D don't move the camera */
                if (ctl) sp = 0;
                if (ks[SDL_SCANCODE_W] || ks[SDL_SCANCODE_UP]) for (k = 0; k < 3; k++) mv[k] += f[k];
                if (ks[SDL_SCANCODE_S] || ks[SDL_SCANCODE_DOWN]) for (k = 0; k < 3; k++) mv[k] -= f[k];
                if (ks[SDL_SCANCODE_D] || ks[SDL_SCANCODE_RIGHT]) for (k = 0; k < 3; k++) mv[k] += r[k];
                if (ks[SDL_SCANCODE_A] || ks[SDL_SCANCODE_LEFT]) for (k = 0; k < 3; k++) mv[k] -= r[k];
                if (ks[SDL_SCANCODE_E]) mv[1] += 1;
                if (ks[SDL_SCANCODE_Q]) mv[1] -= 1;
                if (mv[0] || mv[1] || mv[2]) {
                    for (k = 0; k < 3; k++) G.pos[k] += mv[k] * sp;
                    moved = 1;
                }
            }
            /* m28: the editor's keys and clicks */
            if (hover) {
                const Uint8 *ks = SDL_GetKeyboardState(NULL);
                int ctrl = ks[SDL_SCANCODE_LCTRL] || ks[SDL_SCANCODE_RCTRL], shift = ks[SDL_SCANCODE_LSHIFT] || ks[SDL_SCANCODE_RSHIFT];
                int sel_ok = obj_ok() != 0;
#define KEYHIT(sc) (ks[sc] && !G.kprev[sc])
                if (KEYHIT(SDL_SCANCODE_F1)) G.help = !G.help;   /* m29t */
                if (ctrl && KEYHIT(SDL_SCANCODE_S) && (G.dirty || G.gdirty) && G.ed_ok) save_all(msg, msgn);
                if (!ctrl && KEYHIT(SDL_SCANCODE_F) && tool_ok(ED_COLL)) tool_paint(msg, msgn, !G.brush || G.shape);     /* m38 */
                if (!ctrl && KEYHIT(SDL_SCANCODE_H) && tool_ok(ED_COLL)) tool_shape(msg, msgn, !G.shape);   /* m60 */
                for (k = 0; k < 10 && !ctrl; k++) if (KEYHIT(SDL_SCANCODE_1 + k)) {     /* m65: the buttons, by their places */
                    const int to = k + (tool_ok(ED_MAP) ? 0 : ED_GRAF);
                    if (to < ED_KINDS && to != G.edit) tool_set(to);
                }
                if (!ctrl && KEYHIT(SDL_SCANCODE_R) && tool_ok(ED_RAILS)) rail_draw(!G.draw);   /* m29j: the grind tool on, or off (the rail so far kept) */
                if (G.draw) {
                    if (KEYHIT(SDL_SCANCODE_BACKSPACE) && G.dn > 0) G.dn--;
                    if (ctrl && KEYHIT(SDL_SCANCODE_Z)) { if (G.dn > 0) G.dn--; else ed_undo(); }
                    if (KEYHIT(SDL_SCANCODE_RETURN)) draw_finish();   /* this rail done, the tool still on */
                    if (KEYHIT(SDL_SCANCODE_ESCAPE)) { draw_finish(); G.draw = 0; }
                }
                else {
                if (ctrl && KEYHIT(SDL_SCANCODE_Z)) ed_undo();
                if (ctrl && KEYHIT(SDL_SCANCODE_D)) { if (obj_ok() == 1) ed_copy(G.sel); else if (obj_ok() == 2) obj_copy_pieces(); }
                if (rail_editable(G.rsel) && !G.rdrag) {   /* m34 */
                    float up = ((KEYHIT(SDL_SCANCODE_PAGEUP) ? 1.0f : 0) - (KEYHIT(SDL_SCANCODE_PAGEDOWN) ? 1.0f : 0)) * (shift ? 10.0f : 1.0f);
                    if (up != 0) {
                        ed_snap();
                        if (G.rpt >= 0) {
                            float p2[3];
                            memcpy(p2, G.s.rp + (size_t)(G.s.rs[G.rsel] + G.rpt) * 3, 12);
                            p2[1] += up;
                            rail_edit(G.rsel, RE_MOVE, G.rpt, p2, 0);
                        } else rail_raise(G.rsel, up);
                    }
                    if (KEYHIT(SDL_SCANCODE_DELETE)) { if (G.rpt >= 0) rail_delete_point(); else rail_delete(); }
                }
                if (thing_here()) {                   /* m57 */
                    const float up = ((KEYHIT(SDL_SCANCODE_PAGEUP) ? 1.0f : 0) - (KEYHIT(SDL_SCANCODE_PAGEDOWN) ? 1.0f : 0)) * (shift ? 10.0f : 1.0f);
                    if (KEYHIT(SDL_SCANCODE_DELETE)) thing_del(msg, msgn);
                    else if (ctrl && KEYHIT(SDL_SCANCODE_D)) thing_more(msg, msgn);
                    else if (!ctrl && KEYHIT(SDL_SCANCODE_G)) thing_grab();
                    else if (up != 0 && G.tgrab && !G.tlevel) G.tup += up;
                    else if (up != 0 && !G.tgrab) thing_edit(up, 0, msg, msgn);
                    if (KEYHIT(SDL_SCANCODE_LEFTBRACKET) && !G.tgrab) thing_edit(0, shift ? -90.0f : -15.0f, msg, msgn);
                    if (KEYHIT(SDL_SCANCODE_RIGHTBRACKET) && !G.tgrab) thing_edit(0, shift ? 90.0f : 15.0f, msg, msgn);
                }
                if (zone_here()) {                    /* m58 */
                    const float up = ((KEYHIT(SDL_SCANCODE_PAGEUP) ? 1.0f : 0) - (KEYHIT(SDL_SCANCODE_PAGEDOWN) ? 1.0f : 0)) * (shift ? 10.0f : 1.0f);
                    if (KEYHIT(SDL_SCANCODE_DELETE)) snprintf(msg, msgn, "It can't be removed: the game goes by their numbers. It can be made small, or moved out of the way.");
                    if (!ctrl && KEYHIT(SDL_SCANCODE_G)) zone_grab(0);
                    if (!ctrl && KEYHIT(SDL_SCANCODE_C)) zone_grab(1);
                    if (up != 0 && G.zgrab && !G.zend && !G.zlevel) G.zup += up;
                    else if (up != 0 && G.zgrab) { zone_raise(up); G.zgrab = 2; }
                    else if (up != 0) zone_edit(up, 0, msg, msgn);
                    if (KEYHIT(SDL_SCANCODE_LEFTBRACKET) && !G.zgrab) zone_edit(0, shift ? -90.0f : -15.0f, msg, msgn);
                    if (KEYHIT(SDL_SCANCODE_RIGHTBRACKET) && !G.zgrab) zone_edit(0, shift ? 90.0f : 15.0f, msg, msgn);
                }
                if (spot_here()) {                    /* m56 */
                    const float up = ((KEYHIT(SDL_SCANCODE_PAGEUP) ? 1.0f : 0) - (KEYHIT(SDL_SCANCODE_PAGEDOWN) ? 1.0f : 0)) * (shift ? 10.0f : 1.0f);
                    if (!ctrl && KEYHIT(SDL_SCANCODE_G)) spot_grab();
                    if (up != 0 && G.qgrab) G.qup = fmaxf(G.qup + up, 0);
                    else if (up != 0) spot_edit(up, 0, msg, msgn);
                    if (KEYHIT(SDL_SCANCODE_LEFTBRACKET)) spot_edit(0, shift ? -90.0f : -15.0f, msg, msgn);
                    if (KEYHIT(SDL_SCANCODE_RIGHTBRACKET)) spot_edit(0, shift ? 90.0f : 15.0f, msg, msgn);
                }
                if (soul_here()) {                    /* m54 */
                    const float up = ((KEYHIT(SDL_SCANCODE_PAGEUP) ? 1.0f : 0) - (KEYHIT(SDL_SCANCODE_PAGEDOWN) ? 1.0f : 0)) * (shift ? 10.0f : 1.0f);
                    if (!ctrl && KEYHIT(SDL_SCANCODE_G)) soul_grab();
                    if (!ctrl && KEYHIT(SDL_SCANCODE_C)) soul_cam_grab();     /* m55 */
                    if (up != 0 && G.ugrab && G.ucam) { soul_here()->cam[1][1] += up; G.ugrab = 2; G.need = 1; }
                    else if (up != 0 && G.ugrab) G.uup = fmaxf(G.uup + up, 0);
                    else if (up != 0) soul_edit(up, 0, msg, msgn);
                    if (KEYHIT(SDL_SCANCODE_LEFTBRACKET)) soul_edit(0, shift ? 90.0f : 15.0f, msg, msgn);
                    if (KEYHIT(SDL_SCANCODE_RIGHTBRACKET)) soul_edit(0, shift ? -90.0f : -15.0f, msg, msgn);
                }
                if (cans_on() && (G.cgrab || G.cnew >= 0)) {    /* m52: while it's on the mouse */
                    float *h = G.cgrab ? &G.cfrom : &G.cup;
                    *h = fmaxf(*h + ((KEYHIT(SDL_SCANCODE_PAGEUP) ? 1.0f : 0) - (KEYHIT(SDL_SCANCODE_PAGEDOWN) ? 1.0f : 0)) * (shift ? 10.0f : 1.0f), 0);
                }
                if (cans_on() && G.csel >= 0) {       /* m51 */
                    const float up[3] = { 0, ((KEYHIT(SDL_SCANCODE_PAGEUP) ? 1.0f : 0) - (KEYHIT(SDL_SCANCODE_PAGEDOWN) ? 1.0f : 0)) * (shift ? 10.0f : 1.0f), 0 };
                    if (KEYHIT(SDL_SCANCODE_DELETE)) can_edit(NULL, -1, 1, msg, msgn);
                    else if (!ctrl && KEYHIT(SDL_SCANCODE_G)) can_grab();
                    else if (ctrl && KEYHIT(SDL_SCANCODE_D)) can_new(G.cans.mis[G.mis_sel].can[G.csel].type, msg, msgn);
                    else if (up[1] != 0 && !G.cgrab) can_edit(up, -1, 0, msg, msgn);
                }
                if (graf_on() && G.gsel >= 0) {
                    const float up = ((KEYHIT(SDL_SCANCODE_PAGEUP) ? 1.0f : 0) - (KEYHIT(SDL_SCANCODE_PAGEDOWN) ? 1.0f : 0)) * (shift ? 10.0f : 1.0f);
                    if (!G.ggrab && KEYHIT(SDL_SCANCODE_DELETE)) graf_remove(G.gsel, msg, msgn);   /* m42 */
                    if (!ctrl && KEYHIT(SDL_SCANCODE_G)) graf_grab(msg, msgn);    /* m46 */
                    if (ctrl && KEYHIT(SDL_SCANCODE_D) && G.graf.tag[G.gsel].type < 5) graf_new(G.graf.tag[G.gsel].type, msg, msgn);    /* m50: another like it */
                    if (KEYHIT(SDL_SCANCODE_LEFTBRACKET)) graf_nudge(shift ? 90.0f : 15.0f, 0, msg, msgn);
                    if (KEYHIT(SDL_SCANCODE_RIGHTBRACKET)) graf_nudge(shift ? -90.0f : -15.0f, 0, msg, msgn);
                    if (!G.ggrab && up != 0) graf_nudge(0, up, msg, msgn);
                }
                if (G.shape) {                        /* m60 */
                    if (!ctrl && KEYHIT(SDL_SCANCODE_G)) { if (G.sbox) G.bgrab = !G.bgrab; else if (G.scor) G.sgrab = !G.sgrab; }
                    if (KEYHIT(SDL_SCANCODE_DELETE) && G.nspick && !G.sbox) shape_do(SH_DELETE, 0, msg, msgn);
                    if (KEYHIT(SDL_SCANCODE_PAGEUP) || KEYHIT(SDL_SCANCODE_PAGEDOWN)) {
                        const float by = (ks[SDL_SCANCODE_PAGEUP] ? 1.0f : -1.0f) * (shift ? 10.0f : 1.0f);
                        if (G.sbox) G.sbx.at[1] += by; else if (G.scor) G.sto[1] += by;
                        G.need = 1;
                    }
                    if (G.sbox && (KEYHIT(SDL_SCANCODE_LEFTBRACKET) || KEYHIT(SDL_SCANCODE_RIGHTBRACKET))) {
                        G.sbx.yaw += (ks[SDL_SCANCODE_LEFTBRACKET] ? -1.0f : 1.0f) * (shift ? 90.0f : 15.0f);
                        G.need = 1;
                    }
                }
                if (sel_ok && !ctrl && KEYHIT(SDL_SCANCODE_G)) obj_grab();
                if (sel_ok && KEYHIT(SDL_SCANCODE_DELETE)) obj_delete();
                if (obj_ok() == 2 && !ctrl && KEYHIT(SDL_SCANCODE_I)) obj_add_inside();
                if (obj_ok() == 2 && !ctrl && KEYHIT(SDL_SCANCODE_T)) obj_add_touching();
                if (sel_ok && KEYHIT(SDL_SCANCODE_LEFTBRACKET)) { ed_snap(); obj_turn(shift ? -90.0f : -15.0f); }
                if (sel_ok && KEYHIT(SDL_SCANCODE_RIGHTBRACKET)) { ed_snap(); obj_turn(shift ? 90.0f : 15.0f); }
                if (sel_ok && (KEYHIT(SDL_SCANCODE_PAGEUP) || KEYHIT(SDL_SCANCODE_PAGEDOWN))) {
                    float pp[3], yy;
                    ed_snap();
                    obj_get(pp, &yy);
                    pp[1] += (ks[SDL_SCANCODE_PAGEUP] ? 1.0f : -1.0f) * (shift ? 10.0f : 1.0f);
                    obj_set(pp, yy);
                }
                if (KEYHIT(SDL_SCANCODE_ESCAPE)) {
                    if (G.grab) obj_ungrab();
                    else if (G.ggrab) graf_ungrab();
                    else if (G.cgrab) can_ungrab();
                    else if (G.cnew >= 0) can_new(-1, msg, msgn);
                    else if (G.csel >= 0) can_pick(-1);
                    else if (G.ugrab) soul_ungrab();
                    else if (G.usel >= 0) soul_pick(-1);
                    else if (G.qgrab) spot_ungrab();
                    else if (G.qsel >= 0) spot_pick(-1, 0);
                    else if (G.tgrab) thing_ungrab();
                    else if (G.tsel >= 0 && G.tpt >= 0) thing_pick(G.tsel, -1);
                    else if (G.tsel >= 0) thing_pick(-1, -1);
                    else if (G.zgrab) zone_ungrab();
                    else if (G.zsel >= 0) zone_pick(-1);
                    else if (G.shape) { if (!shape_escape()) shape_set(0, msg, msgn); }      /* m60 */
                    else if (G.brush) brush_set(0);
                    else if (G.rpt >= 0) G.rpt = -1;
                    else if (G.rsel >= 0) rail_pick(-1);
                    else if (G.gsel >= 0) G.gsel = -1;
                    else obj_unpick();
                    G.need = 1;
                }
                }
#undef KEYHIT
                memcpy(G.kprev, ks, sizeof G.kprev);
                if (G.grab && obj_ok()) {             /* it follows the mouse, at its height */
                    float pt[3], cur[3], yy;
                    obj_get(cur, &yy);
                    if (!ed_ray_y(in->mouse.pos.x - b.x, in->mouse.pos.y - b.y, cur[1], pt) && (pt[0] != cur[0] || pt[2] != cur[2])) {
                        cur[0] = pt[0];
                        cur[2] = pt[2];
                        obj_set(cur, yy);
                    }
                    if (nk_input_is_mouse_pressed(in, NK_BUTTON_RIGHT)) { obj_ungrab(); G.need = 1; }
                }
                if (G.sgrab || G.bgrab) {             /* m60 */
                    if (nk_input_is_mouse_pressed(in, NK_BUTTON_RIGHT)) shape_escape();
                    else if (!G.need && !G.moving) shape_follow(in->mouse.pos.x - b.x, in->mouse.pos.y - b.y);
                }
                if (G.tgrab) {                        /* m57 */
                    if (nk_input_is_mouse_pressed(in, NK_BUTTON_RIGHT)) thing_ungrab();
                    else if (!G.need && !G.moving) thing_follow(in->mouse.pos.x - b.x, in->mouse.pos.y - b.y);
                }
                if (G.zgrab) {                        /* m58 */
                    if (nk_input_is_mouse_pressed(in, NK_BUTTON_RIGHT)) zone_ungrab();
                    else if (!G.need && !G.moving) zone_follow(in->mouse.pos.x - b.x, in->mouse.pos.y - b.y);
                }
                if (G.qgrab) {                        /* m56 */
                    if (nk_input_is_mouse_pressed(in, NK_BUTTON_RIGHT)) spot_ungrab();
                    else if (!G.need && !G.moving) spot_follow(in->mouse.pos.x - b.x, in->mouse.pos.y - b.y);
                }
                if (G.ugrab) {                        /* m54 */
                    if (nk_input_is_mouse_pressed(in, NK_BUTTON_RIGHT)) soul_ungrab();
                    else if (!G.need && !G.moving) soul_follow(in->mouse.pos.x - b.x, in->mouse.pos.y - b.y);
                }
                if (G.cgrab || G.cnew >= 0) {         /* m51 */
                    if (nk_input_is_mouse_pressed(in, NK_BUTTON_RIGHT) && G.cgrab) can_ungrab();
                    else if (G.cnew >= 0 && nk_input_is_mouse_released(in, NK_BUTTON_RIGHT) && fabsf(in->mouse.pos.x - in->mouse.buttons[NK_BUTTON_RIGHT].clicked_pos.x) < 4
                             && fabsf(in->mouse.pos.y - in->mouse.buttons[NK_BUTTON_RIGHT].clicked_pos.y) < 4) can_new(-1, msg, msgn);     /* a drag slides the view */
                    else if (!G.need && !G.moving) can_follow(in->mouse.pos.x - b.x, in->mouse.pos.y - b.y);
                }
                if (G.ggrab) {                        /* m46: it goes along the surfaces under the mouse */
                    if (nk_input_is_mouse_pressed(in, NK_BUTTON_RIGHT) || !graf_on()) graf_ungrab();
                    else if (!G.need && !G.moving) graf_follow(in->mouse.pos.x - b.x, in->mouse.pos.y - b.y);
                }
                if (nk_input_is_mouse_pressed(in, NK_BUTTON_LEFT) && !G.rdrag) { G.press = 1; G.pmoved = 0; G.px0 = in->mouse.pos.x; G.py0 = in->mouse.pos.y; }
                if (G.press && (fabsf(in->mouse.pos.x - G.px0) > 4 || fabsf(in->mouse.pos.y - G.py0) > 4)) G.pmoved = 1;
                if (G.press && nk_input_is_mouse_released(in, NK_BUTTON_LEFT)) {
                    int qh;
                    G.press = 0;
                    if (G.grab) G.grab = 0;          /* dropped there */
                    else if (G.ggrab) { if (!G.pmoved) graf_drop(msg, msgn); }   /* a drag looks around */
                    else if (G.cgrab) { if (!G.pmoved) can_drop(msg, msgn); }
                    else if (G.ugrab) { if (!G.pmoved) soul_drop(msg, msgn); }
                    else if (G.qgrab) { if (!G.pmoved) spot_drop(msg, msgn); }
                    else if (G.tgrab) { if (!G.pmoved) thing_drop(msg, msgn); }
                    else if (G.zgrab) { if (!G.pmoved) zone_drop(msg, msgn); }
                    else if (!G.pmoved && !shift && (qh = thing_point_at(in->mouse.pos.x - b.x, in->mouse.pos.y - b.y)) >= 0) thing_pick(G.tsel, qh);      /* m57: a point of the picked one before all else */
                    else if (G.cnew >= 0) { if (!G.pmoved) can_put(msg, msgn); }
                    else if (G.draw) {                /* m29j: a point of the rail */
                        if (!G.pmoved && G.dok && G.dn < 512) {
                            if (!G.dn || fabsf(G.dhit[0] - G.dpts[G.dn - 1][0]) + fabsf(G.dhit[1] - G.dpts[G.dn - 1][1])
                                         + fabsf(G.dhit[2] - G.dpts[G.dn - 1][2]) > 0.01f)
                                memcpy(G.dpts[G.dn++], G.dhit, 12);
                            else draw_finish();       /* the same point twice: done, as SketchUp's double click */
                        }
                    }
                    else if (G.shape) { if (!G.pmoved) shape_click(in->mouse.pos.x - b.x, in->mouse.pos.y - b.y, shift, msg, msgn); }        /* m60 */
                    else if (G.brush) {               /* m38 */
                        if (!G.pmoved && (G.hover >> 28) == ID_COLL) {
                            int t = (int)(G.hover & 0x0FFFFFFFu), s = jst_surf_index(G.s.csurf[t]);
                            if (ks[SDL_SCANCODE_LALT] || ks[SDL_SCANCODE_RALT]) { if (s < JST_NSURF - 1) G.btype = s; }
                            else { brush_mark(t); brush_paint(); }
                        }
                    }
                    else if (!G.pmoved && !shift && zone_end_at(G.zsel, in->mouse.pos.x - b.x, in->mouse.pos.y - b.y) >= 0) zone_grab(1);    /* m58 */
                    else if (!G.pmoved && !shift && soul_cam_at(in->mouse.pos.x - b.x, in->mouse.pos.y - b.y)) soul_cam_grab();     /* m55 */
                    else if (!G.pmoved) tool_click(in->mouse.pos.x - b.x, in->mouse.pos.y - b.y, shift);     /* m65 */
                }
            } else G.press = 0;
            if (moved) { G.need = 1; G.moving = 1; G.still = 0; }
            else if (G.moving && ++G.still > 2) { G.moving = 0; G.need = 1; }   /* sharp again once it stops */
            scale = G.moving ? 2 : 1;
            if (G.need && G.fb) {
                G.rw = G.tw / scale; G.rh = G.th / scale;
                render();
                {
                    SDL_Rect ur = { 0, 0, G.rw, G.rh };
                    SDL_UpdateTexture(G.rt, &ur, G.fb, G.rw * 4);
                }
                G.need = 0;
            }
            if (G.rt) {
                struct nk_image im = nk_subimage_ptr(G.rt, (nk_ushort)G.tw, (nk_ushort)G.th, nk_rect(0, 0, (float)G.rw, (float)G.rh));
                nk_draw_image(nk_window_get_canvas(ctx), nk_rect(b.x, b.y, (float)G.tw, (float)G.th), &im, nk_rgb(255, 255, 255));
            }
            G.hover = 0;
            G.qhover = -1;
            if (hover && G.idb && G.rw > 0) {
                int mx = (int)((in->mouse.pos.x - b.x) / (float)G.tw * (float)G.rw), my = (int)((in->mouse.pos.y - b.y) / (float)G.th * (float)G.rh);
                if (mx >= 0 && my >= 0 && mx < G.rw && my < G.rh) G.hover = G.idb[(size_t)my * G.rw + mx];
            }
            G.hrail = hover && G.edit == ED_RAILS && !G.draw && !G.brush && !G.grab && !G.ggrab && !G.cgrab && !G.ugrab && !G.qgrab && !G.tgrab && !G.zgrab && G.cnew < 0 && !G.rdrag ? rail_at(in->mouse.pos.x - b.x, in->mouse.pos.y - b.y) : -1;
            if (hover && (G.edit == ED_SPAWNS || G.edit == ED_WAYS) && !G.qgrab && !G.tgrab && !G.zgrab)
                G.qhover = spot_at(in->mouse.pos.x - b.x, in->mouse.pos.y - b.y, &G.qhend);       /* m64: its number; in Ways out too, which go by it */
            if (G.brush && !G.press) brush_mark((G.hover >> 28) == ID_COLL ? (int)(G.hover & 0x0FFFFFFFu) : -1);   /* m38 */
            if (G.rail && !G.draw && rail_editable(G.rsel)) {   /* m34: the picked rail's points */
                struct nk_command_buffer *cv = nk_window_get_canvas(ctx);
                int j, over = hover && !G.rdrag ? rail_point_at(in->mouse.pos.x - b.x, in->mouse.pos.y - b.y) : -1;
                for (j = 0; j < G.s.rn[G.rsel]; j++) {
                    float px, py, s = j == G.rpt || j == over ? 5 : 4;
                    if (ed_screen(G.s.rp + (size_t)(G.s.rs[G.rsel] + j) * 3, &px, &py)) continue;
                    if (px < 0 || py < 0 || px >= (float)G.tw || py >= (float)G.th) continue;
                    nk_fill_rect(cv, nk_rect(b.x + px - s - 1, b.y + py - s - 1, 2 * s + 3, 2 * s + 3), 0, nk_rgb(20, 20, 24));
                    nk_fill_rect(cv, nk_rect(b.x + px - s, b.y + py - s, 2 * s + 1, 2 * s + 1), 0, j == G.rpt ? nk_rgb(255, 150, 30) : nk_rgb(235, 255, 255));
                }
            }
            if (G.draw) {                         /* m29j: the rail so far, to the point under the mouse */
                struct nk_command_buffer *cv = nk_window_get_canvas(ctx);
                float ax = 0, ay = 0, bx2, by2;
                int j, aok = 0;
                G.dok = hover && !draw_hit(in->mouse.pos.x - b.x, in->mouse.pos.y - b.y, G.dhit, &G.dsnap);
                for (j = 0; j < G.dn; j++) {
                    int ok = !ed_screen(G.dpts[j], &bx2, &by2);
                    if (ok) nk_fill_rect(cv, nk_rect(b.x + bx2 - 3, b.y + by2 - 3, 7, 7), 0, nk_rgb(90, 255, 120));
                    if (ok && aok) nk_stroke_line(cv, b.x + ax, b.y + ay, b.x + bx2, b.y + by2, 3, nk_rgb(90, 255, 120));
                    ax = bx2; ay = by2; aok = ok;
                }
                if (G.dok && !ed_screen(G.dhit, &bx2, &by2)) {
                    struct nk_color mc = G.dsnap == 1 ? nk_rgb(255, 80, 255) : G.dsnap == 2 ? nk_rgb(80, 200, 255) : nk_rgb(255, 255, 255);
                    if (aok) nk_stroke_line(cv, b.x + ax, b.y + ay, b.x + bx2, b.y + by2, 2, nk_rgba(90, 255, 120, 170));
                    nk_stroke_circle(cv, nk_rect(b.x + bx2 - 6, b.y + by2 - 6, 13, 13), 2, mc);
                }
            }
        }
    }
    nk_end(ctx);
    way_follow();                               /* m62 */
    if (G.help) shortcuts_window(ctx, x + cw + 20, y + 40, h - 60, row);   /* m29t: over the view */
    return back;
}
