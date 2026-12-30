/* m59: the New stage window: see newstage.h */
#include <ctype.h>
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
#include <SDL.h>
#include "nuklear.h"

#include "util.h"
#include "jblank.h"
#include "jexits.h"
#include "jimport.h"
#include "jnewmis.h"
#include "jpaths.h"
#include "jzones.h"
#include "newstage.h"

static signed char known[1000];                 /* a mission can be emptied: 1, -1; 0 not looked at yet */
static struct { int on, how, from, mis, num, picked; } W;       /* on; NS_; the stage copied, its mission and the new number: places in their lists */

/* m63: the .obj file, as it's read: with its collision and rails, when they're in files of their own beside it */
static struct { int ok, hascol, hasrails; JObj o, col, rails; char why[200], path[LPATH]; JIOpt p; int made; } O;     /* path, p, made (the stage it was put in): kept, for when it's changed */

static void obj_free(void)
{
    if (O.ok) jobj_free(&O.o);
    if (O.hascol) jobj_free(&O.col);
    if (O.hasrails) jobj_free(&O.rails);
    O.ok = O.hascol = O.hasrails = 0;
    O.why[0] = 0;
}

void ns_open(void) { memset(&W, 0, sizeof W); memset(known, 0, sizeof known); W.on = 1; }
void ns_close(void) { W.on = 0; obj_free(); }

/* map_collision.obj beside map.obj or map_visual.obj, or NULL */
static int beside(const char *path, const char *what, JObj *o)
{
    char p[LPATH + 16], why[200];
    size_t n = strlen(path);
    if (n < 5) return 0;
    snprintf(p, sizeof p, "%s", path);
    p[n -= 4] = 0;
    if (n > 7 && !SDL_strcasecmp(p + n - 7, "_visual")) p[n -= 7] = 0;
    snprintf(p + n, sizeof p - n, "_%s.obj", what);
    return SDL_strcasecmp(p, path) && is_file(p) && !jobj_read(p, o, why, sizeof why);
}

static void obj_open(const char *path)
{
    const int again = O.p.texmost && !strcmp(path, O.path);      /* the same one, changed: as it was set */
    char p[LPATH];
    snprintf(p, sizeof p, "%s", path);
    obj_free();
    snprintf(O.path, sizeof O.path, "%s", p);
    if (jobj_read(p, &O.o, O.why, sizeof O.why)) return;
    O.ok = 1;
    O.hascol = beside(p, "collision", &O.col);
    O.hasrails = beside(p, "rails", &O.rails);
    if (again) return;
    memset(&O.p, 0, sizeof O.p);
    O.p.texmost = 512;
    O.p.scale = jimp_scale(&O.o);
    O.made = 0;
}

void ns_drop(const char *path, char *msg, size_t msgn)
{
    if (!W.on) ns_open();
    W.how = NS_OBJ;
    obj_open(path);
    if (O.why[0]) snprintf(msg, msgn, "%s", O.why);
}
int ns_is_open(void) { return W.on; }

int ns_is_made(const char *s)
{
    int i;
    char nm[8];
    for (i = 0; i < JNM_STAGES; i++) { snprintf(nm, sizeof nm, "Stg%02d", jnm_stages[i]); if (!strcmp(nm, s)) return 1; }
    return 0;
}

int ns_free_number(const NSGame *g, int chapter)
{
    int n, i;
    for (n = 89; n > 0; n--) {                  /* 90 on are the story's own: character choices, chapters' starts */
        for (i = 0; i < g->nmis && g->mis[i].no != 100 * chapter + n; i++) ;
        if (i == g->nmis) return 100 * chapter + n;
    }
    return 0;
}

static uint8_t *load(const NSGame *g, const char *rel, size_t *n)
{
    char p[LPATH];
    g->path(p, rel);
    return (uint8_t *)read_file(p, n);
}

/* ---- a stage's files ---- */

typedef struct { char stage[8]; char f[80][24]; int n; } Files;
static void files_cb(const char *nm, bool isdir, void *u)
{
    Files *f = (Files *)u;
    const size_t l = strlen(nm);
    if (isdir || l < 10 || l > 20 || SDL_strncasecmp(nm, f->stage, 5) || nm[5] != '_' || f->n == 80) return;
    if (SDL_strcasecmp(nm + l - 4, ".bin") && SDL_strcasecmp(nm + l - 4, ".dat")) return;
    snprintf(f->f[f->n++], sizeof f->f[0], "%s", nm);
}
static void files_of(const NSGame *g, const char *stage, int custom, Files *f)
{
    char d[LPATH];
    memset(f, 0, sizeof *f);
    snprintf(f->stage, sizeof f->stage, "%s", stage);
    g->path(d, custom ? "Media/Stage/Custom" : "Media/Stage");
    if (is_dir(d)) list_dir(d, files_cb, f);
}
static const char *file_with(const Files *f, const char *end)
{
    int i;
    for (i = 0; i < f->n; i++) if (!SDL_strcasecmp(f->f[i] + 5, end)) return f->f[i];
    return NULL;
}

static void rel_of(char *out, size_t n, int custom, const char *file) { snprintf(out, n, "Media/Stage/%s%s", custom ? "Custom/" : "", file); }

static int drop(const NSGame *g, const char *rel)
{
    char p[LPATH];
    g->path(p, rel);
    g->forget(rel);
    return is_file(p) && !remove_file(p) ? -1 : 0;
}

static int put(const NSGame *g, const char *rel, const uint8_t *b, size_t n)
{
    g->forget(rel);                             /* one deleted before it */
    return g->write(rel, b, n);
}

/* ---- made ---- */

static void mission_rel(char *out, size_t n, int no, const char *ext) { snprintf(out, n, "Media/Mission/mssn%04d.%s", no, ext); }

static const char *stage_of(const NSGame *g, int mission)
{
    int i;
    for (i = 0; i < g->nmis; i++) if (g->mis[i].no == mission) return g->mis[i].stage;
    return "";
}

static int is_custom(const NSGame *g, const char *stage)
{
    int i;
    for (i = 0; i < g->nstage; i++) if (!strcmp(g->stage[i].name, stage)) return g->stage[i].custom;
    return -1;
}

/* the blank stage's start, and its way back near the floor's edge behind it, crossed going off it */
static void blank_start(JNMStart *st)
{
    static const JNMStart s = { { 0, 1, -300 }, 0, { -100, 150, -400, 100, 150, -400, 100, 0, -400, -100, 0, -400 }, { 0, 0, -385 }, { 0, 0, -225 }, { 0, 0, -490 }, -200, { 0 } };
    const float mid[3] = { 0, 0, -400 }, way[3] = { 0, 0, -1 }, cam[3] = { 0, 30, -158 };
    JZBox b;
    *st = s;
    jzone_exit(&b, mid, way, 200, 90, cam);
    jzone_camera(st->cam, &b);
}

int ns_make(const NSGame *g, int from, int stage, int how, char *msg, size_t msgn)
{
    static const char *const ends[] = { "_.bin", "_t.bin", "_t.dat" };
    const int blank = how != NS_COPY;
    const int custom = is_custom(g, stage_of(g, from)), to = jnm_in_custom(stage), no = ns_free_number(g, from / 100);
    int instead = 0;                            /* m63: a mission of the stage whose map this one's goes in place of */
    const char *why = NULL;
    char rel[96], nm[24];
    Files f;
    uint8_t *b = NULL, *mb = NULL, *md = NULL, *nb = NULL, *nd = NULL;
    size_t n = 0, nm_b = 0, nm_d = 0, nn = 0, nnd = 0;
    JMFile mf = { NULL, 0, 0, 0 };
    int i, k = 0, wrote = 0;
    char done[84 + JIMP_FILES][40], err2[200];
    JIOut out;
    memset(&out, 0, sizeof out);
    if (custom < 0) { snprintf(msg, msgn, "The stage of mission %04d isn't in the game's folder.", from); return 0; }
    if (how == NS_OBJ && !O.ok) { snprintf(msg, msgn, "Choose the .obj file first."); return 0; }
    if (!no) { snprintf(msg, msgn, "Chapter %d has no mission number left.", from / 100); return 0; }
    snprintf(nm, sizeof nm, "Stg%02d", stage);
    if (how == NS_OBJ) for (i = 0; i < g->nmis; i++) if (!strcmp(g->mis[i].stage, nm)) instead = g->mis[i].no;
    if (!instead && is_custom(g, nm) >= 0) { snprintf(msg, msgn, "There's a %s already.", nm); return 0; }
    files_of(g, stage_of(g, from), custom, &f);
    for (i = 0; i < 3; i++) if (!file_with(&f, ends[i])) { snprintf(msg, msgn, "%s's file %s%s isn't there.", f.stage, f.stage, ends[i]); return 0; }

    mission_rel(rel, sizeof rel, from, "bin"); mb = load(g, rel, &nm_b);
    mission_rel(rel, sizeof rel, from, "dat"); md = load(g, rel, &nm_d);
    if (!mb || !md || nm_d < JNM_NO_PAINT) why = "its mission can't be read";
    else if (jnm_copy(&mf, mb, nm_b, stage)) why = "its mission isn't as expected";
    else if (blank) {
        JSBin like;
        char err[200];
        float eye[3] = { 0, 0, 0 };
        if (!jnm_can_empty(mb, nm_b)) why = "its mission can't be emptied: pick another";
        else {
            JNMStart st;
            rel_of(rel, sizeof rel, custom, file_with(&f, "_.bin"));
            jnm_spawn(mb, nm_b, jnm_way_in(mb, nm_b), eye);
            b = load(g, rel, &n);
            if (!b || jsb_parse(b, n, &like, err, sizeof err)) why = "its stage can't be read";
            else {
                if (how == NS_BLANK) { if (jbl_make(&like, eye, &nb, &nn, &nd, &nnd)) why = "there's no memory left"; else blank_start(&st); }
                else {
                    O.p.stage = stage;
                    if (jimp_make(&O.o, O.hascol ? &O.col : NULL, O.hasrails ? &O.rails : NULL, &O.p, &like, eye, &out, err2, sizeof err2)) why = err2;
                    else { nb = out.bin; nn = out.nbin; out.bin = NULL; st = out.start; }
                }
                jsb_free(&like);
                if (!why && jnm_empty(&mf, &st, from, jnm_way_in(mb, nm_b))) why = "its mission can't be emptied: pick another";
            }
            free(b);
            b = NULL;
            memset(md, 0, nm_d < JNM_NO_PAINT ? nm_d : JNM_NO_PAINT);
            memset(md, 0xFF, 4);
            nm_d = JNM_NO_PAINT;
        }
    }

    for (i = 0; !why && i < f.n; i++) {         /* the stage's: copied under the new number, or the sky's with the blank one's */
        const char *end = f.f[i] + 5;
        const int bin = !SDL_strcasecmp(end, "_.bin"), sky = !SDL_strcasecmp(end, "_t.bin") || !SDL_strcasecmp(end, "_t.dat");
        if ((blank && !bin && !sky) || (instead && !bin)) continue;
        snprintf(nm, sizeof nm, "Stg%02d%s", stage, end);
        for (k = 5; nm[k]; k++) nm[k] = (char)tolower((unsigned char)nm[k]);
        if (!(blank && bin)) { rel_of(rel, sizeof rel, custom, f.f[i]); if (!(b = load(g, rel, &n))) { why = "a file of its stage can't be read"; break; } }
        rel_of(rel, sizeof rel, to, nm);
        snprintf(done[wrote++], sizeof done[0], "%s", rel);
        if (blank && bin ? put(g, rel, nb, nn) : put(g, rel, b, n)) why = "a file can't be written";
        free(b);
        b = NULL;
    }
    for (i = 0; !why && blank && i < (how == NS_OBJ ? out.ndat : 1); i++) {
        snprintf(nm, sizeof nm, "Stg%02d_%02d.dat", stage, i);
        rel_of(rel, sizeof rel, to, nm);
        snprintf(done[wrote++], sizeof done[0], "%s", rel);
        if (how == NS_OBJ ? put(g, rel, out.dat[i].b, out.dat[i].n) : put(g, rel, nd, nnd)) why = "a file can't be written";
    }
    if (!why && instead) {                      /* the old map's files past the new one's */
        Files old;
        snprintf(nm, sizeof nm, "Stg%02d", stage);
        files_of(g, nm, to, &old);
        for (i = 0; i < old.n; i++) if (isdigit((unsigned char)old.f[i][6]) && atoi(old.f[i] + 6) >= out.ndat) { rel_of(rel, sizeof rel, to, old.f[i]); drop(g, rel); }
    }
    for (i = 0; !why && !instead && i < 2; i++) {       /* the mission last: with it the stage is in the game */
        mission_rel(rel, sizeof rel, no, i ? "bin" : "dat");
        snprintf(done[wrote++], sizeof done[0], "%s", rel);
        if (i ? put(g, rel, mf.b, mf.n) : put(g, rel, md, nm_d)) why = "its mission can't be written";
    }
    free(mb); free(md); free(nb); free(nd);
    jmf_free(&mf);
    if (why) {
        while (!instead && wrote > 0) drop(g, done[--wrote]);
        snprintf(msg, msgn, "The %s: %s.", instead ? "map wasn't changed, or not all of it" : "stage wasn't made", why);
        jimp_free(&out);
        return 0;
    }
    ns_close();
    if (how == NS_OBJ) {
        O.made = stage;
        const size_t l = (size_t)snprintf(msg, msgn, instead ? "Stg%02d has the new map now" : "Stg%02d is made, with mission %04d", stage, no);
        if (l < msgn) snprintf(msg + l, msgn - l, ": %d faces, %d textures, %d solid faces, %d rail%s.", out.seen, out.textures, out.solid, out.rails, out.rails == 1 ? "" : "s");
        if (out.missing) { const size_t e = strlen(msg); snprintf(msg + e, msgn - e, " %d texture%s couldn't be read (%s).", out.missing, out.missing == 1 ? "" : "s", out.lost); }
        for (i = 0, n = 0; i < out.ndat; i++) n += out.dat[i].n;
        if (n > 24u << 20) { const size_t e = strlen(msg); snprintf(msg + e, msgn - e, " Its models and textures are %d MB, where Stg11's are 15: smaller textures would help if the game can't take it.", (int)(n >> 20)); }
        if (out.dense > 500) { const size_t e = strlen(msg); snprintf(msg + e, msgn - e, " Its collision is very fine: up to %d faces in one place, where Stg11 has 350 at most. JSRF Rewired p300 and later take it; anything older can stop: a simpler one is safer.", out.dense); }
        jimp_free(&out);
        return instead ? instead : no;
    }
    snprintf(msg, msgn, "Stg%02d is made, with mission %04d. To get there in the game: open a mission of chapter %d, Add a way out (or pick one), and choose %04d.", stage, no, from / 100, no);
    return no;
}

int ns_delete(const NSGame *g, const char *stage, int custom, char *msg, size_t msgn)
{
    char rel[96], from[120] = "";
    Files f;
    int i, j, nf = 0, bad = 0;
    if (!ns_is_made(stage)) return -1;
    for (i = 0; i < g->nmis; i++) {             /* who leads there */
        uint8_t *b = NULL;
        size_t n = 0;
        int leads = 0;
        if (!strcmp(g->mis[i].stage, stage)) continue;
        for (j = 0; j < g->nmis && !leads; j++) {
            if (strcmp(g->mis[j].stage, stage) || g->mis[j].no / 100 != g->mis[i].no / 100) continue;
            if (!b) { mission_rel(rel, sizeof rel, g->mis[i].no, "bin"); if (!(b = load(g, rel, &n))) break; }
            leads = jnm_leads_to(b, n, g->mis[j].no);
        }
        free(b);
        if (leads && nf++ < 5) snprintf(from + strlen(from), sizeof from - strlen(from), "%s%04d", from[0] ? ", " : "", g->mis[i].no);
    }
    if (nf) {
        snprintf(msg, msgn, "%s can't be deleted yet: mission%s %s%s lead%s to it, and the game would stop there. Change where their ways out lead first.", stage, nf == 1 ? "" : "s",
                 from, nf > 5 ? "..." : "", nf == 1 ? "s" : "");
        return -1;
    }
    for (i = 0; i < g->nmis; i++) if (!strcmp(g->mis[i].stage, stage)) for (j = 0; j < 2; j++) {
        mission_rel(rel, sizeof rel, g->mis[i].no, j ? "dat" : "bin");
        bad |= drop(g, rel);
    }
    files_of(g, stage, custom, &f);
    for (i = 0; i < f.n; i++) { rel_of(rel, sizeof rel, custom, f.f[i]); bad |= drop(g, rel); }
    snprintf(msg, msgn, bad ? "Some of %s's files couldn't be deleted." : "%s is deleted, with its missions.", stage);
    return bad;
}

/* ---- the window ---- */

static void stage_label(const char *stage, int custom, char *out, size_t n)
{
    const char *t = jp_stage_title(stage, custom);
    snprintf(out, n, "%s  %s", stage, t ? t : ns_is_made(stage) ? "(made here)" : "");
}

/* can the mission be emptied (looked at once each) */
static int can_empty(const NSGame *g, int no)
{
    if (no < 0 || no > 999) return 0;
    if (!known[no]) {
        char rel[96];
        size_t n = 0;
        uint8_t *b;
        mission_rel(rel, sizeof rel, no, "bin");
        b = load(g, rel, &n);
        known[no] = b && jnm_can_empty(b, n) ? 1 : -1;
        free(b);
    }
    return known[no] > 0;
}

/* m63: the .obj file's part of the window */
static void obj_rows(struct nk_context *ctx, float row, int wide)
{
    const struct nk_color dim = nk_rgb(150, 150, 160), warn = nk_rgb(230, 170, 90);
    float lo[3], hi[3];
    static char tx[3][16] = { "256", "512", "1024" };
    const char *tn[3] = { tx[0], tx[1], tx[2] };
    int i;
    nk_layout_row_static(ctx, row, 200, 2);
    if (nk_button_label(ctx, "Choose the file...")) {
        char p[LPATH];
        if (pick_file("Choose the .obj file", "3D model", "*.obj", O.path, p)) obj_open(p);
    }
    if (O.path[0] && nk_button_label(ctx, "Read it again")) { char p[LPATH]; snprintf(p, sizeof p, "%s", O.path); obj_open(p); }
    nk_layout_row_static(ctx, row - 8, wide > 940 ? 1200 : 900, 1);
    if (!O.ok) {
        nk_label_colored(ctx, O.why[0] ? O.why : "Or drop it on the window. Its textures are found by its .mtl file; its collision is made from it, or from name_collision.obj beside it.", NK_TEXT_LEFT, O.why[0] ? warn : dim);
        return;
    }
    nk_labelf(ctx, NK_TEXT_LEFT, "%s: %d faces, %d materials%s%s", O.path, O.o.nt, O.o.nm, O.hascol ? ", its collision from its own file" : "", O.hasrails ? ", and its rails" : O.o.nl ? ", with lines for rails" : "");
    if (O.o.nomtl) nk_label_colored(ctx, "Its .mtl file isn't there: it will have no textures.", NK_TEXT_LEFT, warn);
    jimp_box(&O.o, &O.p, lo, hi);
    nk_labelf_colored(ctx, NK_TEXT_LEFT, dim, "In the game: %.0f x %.0f, and %.0f high. Somebody is 18 high, a street about 130 wide.", hi[0] - lo[0], hi[2] - lo[2], hi[1] - lo[1]);
    nk_layout_row_static(ctx, row - 4, 200, 4);
    nk_property_float(ctx, "#Scale:", 0.001f, &O.p.scale, 10000, 1, 0.05f);
    nk_checkbox_label(ctx, "Z is up in it", &O.p.zup);
    nk_checkbox_label(ctx, "Mirror it", &O.p.mirror);
    nk_checkbox_label(ctx, "Seen from both sides", &O.p.both);
    nk_layout_row_static(ctx, row - 4, 200, 2);
    nk_label(ctx, "Textures up to:", NK_TEXT_LEFT);
    i = nk_combo(ctx, tn, 3, O.p.texmost > 512 ? 2 : O.p.texmost > 256 ? 1 : 0, (int)row - 4, nk_vec2(200, 140));
    O.p.texmost = 256 << i;
}

int ns_draw(struct nk_context *ctx, const NSGame *g, float x, float y, float w, float h, float row, char *msg, size_t msgn)
{
    static char lb[1000][96];
    const char *items[1000];
    int st[200], ms[1000], nst = 0, nms = 0, i, j, num[2 * JNM_STAGES], nnum = 0, made = 0, blank;
    const struct nk_color dim = nk_rgb(150, 150, 160);
    if (!nk_begin_titled(ctx, "New stage", "New stage", nk_rect(x, y, w, h), NK_WINDOW_BORDER | NK_WINDOW_TITLE)) { nk_end(ctx); return 0; }
    nk_layout_row_static(ctx, row, 220, 3);
    for (i = 0; i < 3; i++) {
        static const char *const nm[3] = { "Blank stage", "Copy one there is", "From an .obj file" };
        static const int is[3] = { NS_BLANK, NS_COPY, NS_OBJ };
        if (nk_option_label(ctx, nm[i], W.how == is[i]) && W.how != is[i]) {
            W.how = is[i]; W.mis = W.num = W.picked = 0;
            if (is[i] == NS_OBJ && !O.ok && O.path[0]) obj_open(O.path);    /* the last one, as it is now */
        }
    }
    blank = W.how != NS_COPY;
    if (W.how == NS_OBJ) obj_rows(ctx, row, (int)w);
    else nk_layout_row_static(ctx, row - 8, 900, 1), nk_label_colored(ctx, blank ? "A floor, with a box, a low box, a wall, a ramp and a quarter pipe on it to copy and move." : "All of a stage: its map, props, rails and collision.", NK_TEXT_LEFT, dim);

    for (i = 0; i < g->nstage && nst < 200; i++) {          /* those the story plays on */
        for (j = 0; j < g->nmis; j++) if (g->mis[j].no < 1000 && !strcmp(g->mis[j].stage, g->stage[i].name) && (!blank || can_empty(g, g->mis[j].no))) break;
        if (j == g->nmis) continue;
        stage_label(g->stage[i].name, g->stage[i].custom, lb[nst], sizeof lb[0]);
        items[nst] = lb[nst];
        st[nst++] = i;
    }
    if (W.from >= nst) W.from = 0;
    nk_layout_row_static(ctx, row - 4, 620, 1);
    nk_label(ctx, blank ? "Its sky and light are those of:" : "The stage to copy:", NK_TEXT_LEFT);
    if (!nst) nk_label_colored(ctx, "None: Media/Stage and Media/Mission are needed.", NK_TEXT_LEFT, dim);
    else {
        i = nk_combo(ctx, items, nst, W.from, (int)row - 4, nk_vec2(620, 400));
        if (i != W.from) { W.from = i; W.mis = 0; }
    }

    for (j = 0; nst && j < g->nmis && nms < 1000; j++) {
        char nm[80];
        if (g->mis[j].no >= 1000 || strcmp(g->mis[j].stage, g->stage[st[W.from]].name) || (blank && !can_empty(g, g->mis[j].no))) continue;
        snprintf(lb[nms], sizeof lb[0], "%04d  %s", g->mis[j].no, jp_mission_label(g->mis[j].no, g->mis[j].stage, nm, sizeof nm));
        items[nms] = lb[nms];
        ms[nms++] = g->mis[j].no;
    }
    if (W.mis >= nms) W.mis = 0;
    nk_label(ctx, blank ? "Its music is that of mission:" : "The mission to copy, with all that's in it:", NK_TEXT_LEFT);
    if (nms) W.mis = nk_combo(ctx, items, nms, W.mis, (int)row - 4, nk_vec2(620, 400));

    for (i = 0; i < JNM_STAGES; i++) {
        char nm[8];
        snprintf(nm, sizeof nm, "Stg%02d", jnm_stages[i]);
        if (is_custom(g, nm) >= 0) continue;
        snprintf(lb[nnum], sizeof lb[0], "%s%s", nm, jnm_in_custom(jnm_stages[i]) ? "  (in Stage/Custom)" : "");
        items[nnum] = lb[nnum];
        num[nnum++] = jnm_stages[i];
    }
    for (i = 0; W.how == NS_OBJ && i < JNM_STAGES; i++) {     /* m63: or in place of one's */
        char nm[8];
        snprintf(nm, sizeof nm, "Stg%02d", jnm_stages[i]);
        for (j = 0; j < g->nmis && strcmp(g->mis[j].stage, nm); j++) ;
        if (is_custom(g, nm) < 0 || j == g->nmis) continue;
        snprintf(lb[nnum], sizeof lb[0], "%s: in place of its map; its missions stay", nm);
        items[nnum] = lb[nnum];
        num[nnum++] = jnm_stages[i];
        if (O.made == jnm_stages[i] && !W.picked) W.num = nnum - 1;     /* the one it was put in last */
    }
    W.picked = W.how == NS_OBJ && O.ok;
    if (W.num >= nnum) W.num = 0;
    nk_label(ctx, "Its number:", NK_TEXT_LEFT);
    if (nnum) W.num = nk_combo(ctx, items, nnum, W.num, (int)row - 4, nk_vec2(620, 400));
    else nk_label_colored(ctx, "None is free: delete a stage made before.", NK_TEXT_LEFT, dim);

    for (j = 0; nnum && j < g->nstage && atoi(g->stage[j].name + 3) != num[W.num]; j++) ;
    if (nms && nnum && j < g->nstage) {
        nk_layout_row_static(ctx, row - 8, 900, 1);
        nk_label_colored(ctx, "What its missions have on it stays where it is: spawns, ways out, graffiti. Changes made to the map here are gone.", NK_TEXT_LEFT, dim);
    } else if (nms) {
        const int ch = ms[W.mis] / 100, no = ns_free_number(g, ch);
        nk_layout_row_static(ctx, row - 8, 900, 1);
        nk_labelf_colored(ctx, NK_TEXT_LEFT, dim, "Its mission will be %04d, for chapter %d: going to another stage never changes the chapter.", no, ch);
        nk_label_colored(ctx, "For other chapters, it gets more missions when a way out there is made to lead to it.", NK_TEXT_LEFT, dim);
        nk_label_colored(ctx, "The pause screen has no map of it, and may name another place.", NK_TEXT_LEFT, dim);
    }
    nk_layout_row_static(ctx, 8, 1, 1);
    nk_spacer(ctx);
    nk_layout_row_static(ctx, row, 200, 2);
    if (nms && nnum && nk_button_label(ctx, "Make it")) made = ns_make(g, ms[W.mis], num[W.num], W.how, msg, msgn);
    if (nk_button_label(ctx, "Cancel")) ns_close();
    nk_end(ctx);
    return made;
}
