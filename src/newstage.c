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
#include "jnewmis.h"
#include "jpaths.h"
#include "newstage.h"

static signed char known[1000];                 /* a mission can be emptied: 1, -1; 0 not looked at yet */
static struct { int on, blank, from, mis, num; } W;     /* on; blank; the stage copied, its mission and the new number: places in their lists */

void ns_open(void) { memset(&W, 0, sizeof W); memset(known, 0, sizeof known); W.on = 1; }
void ns_close(void) { W.on = 0; }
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

int ns_make(const NSGame *g, int from, int stage, int blank, char *msg, size_t msgn)
{
    static const char *const ends[] = { "_.bin", "_t.bin", "_t.dat" };
    static const float line[12] = { -100, 150, -480, 100, 150, -480, 100, 0, -480, -100, 0, -480 };     /* near the floor's edge behind the start, crossed going off it */
    const int custom = is_custom(g, stage_of(g, from)), to = jnm_in_custom(stage), no = ns_free_number(g, from / 100);
    const char *why = NULL;
    char rel[96], nm[24];
    Files f;
    uint8_t *b = NULL, *mb = NULL, *md = NULL, *nb = NULL, *nd = NULL;
    size_t n = 0, nm_b = 0, nm_d = 0, nn = 0, nnd = 0;
    JMFile mf = { NULL, 0, 0, 0 };
    int i, k = 0, wrote = 0;
    char done[84][40];
    if (custom < 0) { snprintf(msg, msgn, "The stage of mission %04d isn't in the game's folder.", from); return 0; }
    if (!no) { snprintf(msg, msgn, "Chapter %d has no mission number left.", from / 100); return 0; }
    snprintf(nm, sizeof nm, "Stg%02d", stage);
    if (is_custom(g, nm) >= 0) { snprintf(msg, msgn, "There's a %s already.", nm); return 0; }
    files_of(g, stage_of(g, from), custom, &f);
    for (i = 0; i < 3; i++) if (!file_with(&f, ends[i])) { snprintf(msg, msgn, "%s's file %s%s isn't there.", f.stage, f.stage, ends[i]); return 0; }

    mission_rel(rel, sizeof rel, from, "bin"); mb = load(g, rel, &nm_b);
    mission_rel(rel, sizeof rel, from, "dat"); md = load(g, rel, &nm_d);
    if (!mb || !md || nm_d < JNM_NO_PAINT) why = "its mission can't be read";
    else if (jnm_copy(&mf, mb, nm_b, stage)) why = "its mission isn't as expected";
    else if (blank) {
        const float at[3] = { 0, 1, -300 };
        JSBin like;
        char err[200];
        float eye[3] = { 0, 0, 0 };
        if (!jnm_can_empty(mb, nm_b) || jnm_empty(&mf, at, line, from, jnm_way_in(mb, nm_b))) why = "its mission can't be emptied: pick another";
        else {
            rel_of(rel, sizeof rel, custom, file_with(&f, "_.bin"));
            jnm_spawn(mb, nm_b, jnm_way_in(mb, nm_b), eye);
            b = load(g, rel, &n);
            if (!b || jsb_parse(b, n, &like, err, sizeof err)) why = "its stage can't be read";
            else {
                if (jbl_make(&like, eye, &nb, &nn, &nd, &nnd)) why = "there's no memory left";
                jsb_free(&like);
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
        if (blank && !bin && !sky) continue;
        snprintf(nm, sizeof nm, "Stg%02d%s", stage, end);
        for (k = 5; nm[k]; k++) nm[k] = (char)tolower((unsigned char)nm[k]);
        if (!(blank && bin)) { rel_of(rel, sizeof rel, custom, f.f[i]); if (!(b = load(g, rel, &n))) { why = "a file of its stage can't be read"; break; } }
        rel_of(rel, sizeof rel, to, nm);
        snprintf(done[wrote++], sizeof done[0], "%s", rel);
        if (blank && bin ? put(g, rel, nb, nn) : put(g, rel, b, n)) why = "a file can't be written";
        free(b);
        b = NULL;
    }
    if (!why && blank) {
        snprintf(nm, sizeof nm, "Stg%02d_00.dat", stage);
        rel_of(rel, sizeof rel, to, nm);
        snprintf(done[wrote++], sizeof done[0], "%s", rel);
        if (put(g, rel, nd, nnd)) why = "a file can't be written";
    }
    for (i = 0; !why && i < 2; i++) {           /* the mission last: with it the stage is in the game */
        mission_rel(rel, sizeof rel, no, i ? "bin" : "dat");
        snprintf(done[wrote++], sizeof done[0], "%s", rel);
        if (i ? put(g, rel, mf.b, mf.n) : put(g, rel, md, nm_d)) why = "its mission can't be written";
    }
    free(mb); free(md); free(nb); free(nd);
    jmf_free(&mf);
    if (why) {
        while (wrote > 0) drop(g, done[--wrote]);
        snprintf(msg, msgn, "The stage wasn't made: %s.", why);
        return 0;
    }
    W.on = 0;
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

int ns_draw(struct nk_context *ctx, const NSGame *g, float x, float y, float w, float h, float row, char *msg, size_t msgn)
{
    static char lb[1000][96];
    const char *items[1000];
    int st[200], ms[1000], nst = 0, nms = 0, i, j, num[JNM_STAGES], nnum = 0, made = 0;
    const struct nk_color dim = nk_rgb(150, 150, 160);
    if (!nk_begin_titled(ctx, "New stage", "New stage", nk_rect(x, y, w, h), NK_WINDOW_BORDER | NK_WINDOW_TITLE)) { nk_end(ctx); return 0; }
    nk_layout_row_static(ctx, row, 220, 2);
    if (nk_option_label(ctx, "Blank stage", W.blank) && !W.blank) { W.blank = 1; W.mis = 0; }
    if (nk_option_label(ctx, "Copy one there is", !W.blank) && W.blank) { W.blank = 0; W.mis = 0; }
    nk_layout_row_static(ctx, row - 8, 900, 1);
    nk_label_colored(ctx, W.blank ? "A floor, with a box, a low box, a wall, a ramp and a quarter pipe on it to copy and move." : "All of a stage: its map, props, rails and collision.", NK_TEXT_LEFT, dim);

    for (i = 0; i < g->nstage && nst < 200; i++) {          /* those the story plays on */
        for (j = 0; j < g->nmis; j++) if (g->mis[j].no < 1000 && !strcmp(g->mis[j].stage, g->stage[i].name) && (!W.blank || can_empty(g, g->mis[j].no))) break;
        if (j == g->nmis) continue;
        stage_label(g->stage[i].name, g->stage[i].custom, lb[nst], sizeof lb[0]);
        items[nst] = lb[nst];
        st[nst++] = i;
    }
    if (W.from >= nst) W.from = 0;
    nk_layout_row_static(ctx, row - 4, 620, 1);
    nk_label(ctx, W.blank ? "Its sky and light are those of:" : "The stage to copy:", NK_TEXT_LEFT);
    if (!nst) nk_label_colored(ctx, "None: Media/Stage and Media/Mission are needed.", NK_TEXT_LEFT, dim);
    else {
        i = nk_combo(ctx, items, nst, W.from, (int)row - 4, nk_vec2(620, 400));
        if (i != W.from) { W.from = i; W.mis = 0; }
    }

    for (j = 0; nst && j < g->nmis && nms < 1000; j++) {
        char nm[80];
        if (g->mis[j].no >= 1000 || strcmp(g->mis[j].stage, g->stage[st[W.from]].name) || (W.blank && !can_empty(g, g->mis[j].no))) continue;
        snprintf(lb[nms], sizeof lb[0], "%04d  %s", g->mis[j].no, jp_mission_label(g->mis[j].no, g->mis[j].stage, nm, sizeof nm));
        items[nms] = lb[nms];
        ms[nms++] = g->mis[j].no;
    }
    if (W.mis >= nms) W.mis = 0;
    nk_label(ctx, W.blank ? "Its music is that of mission:" : "The mission to copy, with all that's in it:", NK_TEXT_LEFT);
    if (nms) W.mis = nk_combo(ctx, items, nms, W.mis, (int)row - 4, nk_vec2(620, 400));

    for (i = 0; i < JNM_STAGES; i++) {
        char nm[8];
        snprintf(nm, sizeof nm, "Stg%02d", jnm_stages[i]);
        if (is_custom(g, nm) >= 0) continue;
        snprintf(lb[nnum], sizeof lb[0], "%s%s", nm, jnm_in_custom(jnm_stages[i]) ? "  (in Stage/Custom)" : "");
        items[nnum] = lb[nnum];
        num[nnum++] = jnm_stages[i];
    }
    if (W.num >= nnum) W.num = 0;
    nk_label(ctx, "Its number:", NK_TEXT_LEFT);
    if (nnum) W.num = nk_combo(ctx, items, nnum, W.num, (int)row - 4, nk_vec2(620, 400));
    else nk_label_colored(ctx, "None is free: delete a stage made before.", NK_TEXT_LEFT, dim);

    if (nms) {
        const int ch = ms[W.mis] / 100, no = ns_free_number(g, ch);
        nk_layout_row_static(ctx, row - 8, 900, 1);
        nk_labelf_colored(ctx, NK_TEXT_LEFT, dim, "Its mission will be %04d, for chapter %d: going to another stage never changes the chapter.", no, ch);
        nk_label_colored(ctx, "For other chapters, it gets more missions when a way out there is made to lead to it.", NK_TEXT_LEFT, dim);
        nk_label_colored(ctx, "The pause screen has no map of it, and may name another place.", NK_TEXT_LEFT, dim);
    }
    nk_layout_row_static(ctx, 8, 1, 1);
    nk_spacer(ctx);
    nk_layout_row_static(ctx, row, 200, 2);
    if (nms && nnum && nk_button_label(ctx, "Make it")) made = ns_make(g, ms[W.mis], num[W.num], W.blank, msg, msgn);
    if (nk_button_label(ctx, "Cancel")) W.on = 0;
    nk_end(ctx);
    return made;
}
