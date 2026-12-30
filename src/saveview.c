/* m70: the Save game tab: see saveview.h */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define NK_INCLUDE_FIXED_TYPES
#define NK_INCLUDE_STANDARD_IO
#define NK_INCLUDE_STANDARD_VARARGS
#define NK_INCLUDE_DEFAULT_ALLOCATOR
#define NK_INCLUDE_VERTEX_BUFFER_OUTPUT
#define NK_INCLUDE_FONT_BAKING
#define NK_INCLUDE_DEFAULT_FONT
#include <SDL.h>
#include "nuklear.h"

#include "jpaths.h"
#include "jsave.h"
#include "jsavestg.h"
#include "saveview.h"
#include "util.h"

enum { UNDOS = 200, COPIES = 200, SONG0 = 0x1E, SONGS = 30 };

static const char *const songs[SONGS] = {
    "Humming the Bassline", "Aisle 10", "The Answer", "Baby T", "Birthday Cake", "Bokfresh", "Latch Brother Bounce", "Fly Like a Butterfly",
    "The Concept of Love", "Funky Dealer", "Shape Da Future", "Statement of Intent", "Koto Stomp", "Count Latchula", "Let Mom Sleep",
    "I Love Love You", "Rockin' the Mic", "I'm Not a Model", "Oldies But Happies", "Me Likey the Poom Poom", "Rock It On", "The Scrappy",
    "Sneakman", "Ill Victory Beat", "What About the Future", "Teknopathetic", "Like It Like This Like That", "Sweet Soul Brother",
    "That's Enough", "Grace and Glory" };
static const char *const sizes[5] = { "SS", "S", "M", "L", "XL" };
static const char *const runs[4] = { "Jet Graffiti", "Jet Tech", "Jet Dash", "Jet Flag" };

static JSave S;
static int is, slot, leaving;               /* a save is read; the slot shown */
static char game[LPATH], path[LPATH], folder[LPATH], why[LPATH + 100];
static JVStage T[JVS_MAX];
static int nt;
static uint8_t was[3][JV_DATA];             /* the slots as the file has them */
static struct { int slot; uint8_t d[JV_DATA]; } *U;     /* the last changes' */
static int nu, held;                        /* held: the change the mouse is still making has its step */
static char copy_name[COPIES][64];
static int ncopy, copy_at;
static struct { int chapter, opening, clear, stage, run; } P = { 1, 0, 1, 0, 0 };    /* what's picked */

static uint8_t *D(void) { return S.slot[slot]; }
static int editable(int k) { return is && S.ours && S.used[k] && S.good[k]; }
int gv_unsaved(void) { int k, n = 0; for (k = 0; is && k < 3; k++) n += memcmp(S.slot[k], was[k], JV_DATA) != 0; return n; }

/* before each change: what there was */
static void step(void)
{
    if (held && nu) return;
    if (!U) U = calloc(UNDOS, sizeof *U);
    if (nu == UNDOS) memmove(U, U + 1, sizeof *U * (size_t)--nu);
    U[nu].slot = slot;
    memcpy(U[nu++].d, D(), JV_DATA);
    leaving = 0;
}
static void dragged(struct nk_context *ctx) { held = ctx->input.mouse.buttons[NK_BUTTON_LEFT].down; }

static void undo(void)
{
    if (!nu) return;
    slot = U[--nu].slot;
    memcpy(D(), U[nu].d, JV_DATA);
    held = 0;
}

/* ---- the file ---- */

static int by_name(const void *a, const void *b) { return strcmp((const char *)b, (const char *)a); }      /* the newest first */
static void found(const char *nm, bool isdir, void *u)
{
    const size_t l = strlen(nm);
    (void)u;
    if (!isdir && ncopy < COPIES && l > 4 && l < sizeof copy_name[0] && !SDL_strcasecmp(nm + l - 4, ".sav")) snprintf(copy_name[ncopy++], sizeof copy_name[0], "%s", nm);
}
static void list_copies(void)
{
    ncopy = copy_at = 0;
    if (is_dir(folder)) list_dir(folder, found, NULL);
    qsort(copy_name, (size_t)ncopy, sizeof copy_name[0], by_name);
}

static void read_save(void)
{
    size_t n = 0;
    uint8_t *b = is_file(path) ? (uint8_t *)read_file(path, &n) : NULL;
    int k, r;
    jv_free(&S);
    is = nu = held = leaving = 0;
    if (!b) { snprintf(why, sizeof why, "No save at %s", path); return; }
    r = jv_read(b, n, &S);
    free(b);
    if (r) { snprintf(why, sizeof why, "Not a save of the game: %s", path); return; }
    is = 1;
    memcpy(was, S.slot, sizeof was);
    if (!S.used[slot]) for (k = 0; k < 3; k++) if (S.used[k]) { slot = k; break; }
}

static int same_on_disk(void)
{
    size_t n = 0;
    uint8_t *b = is_file(path) ? (uint8_t *)read_file(path, &n) : NULL;
    const int same = b && is && n == S.n && !memcmp(b, S.file, n);
    free(b);
    return same;
}

/* the file as it is now, kept by its time; 0 it couldn't be */
static int keep_copy(void)
{
    char to[LPATH], nm[64];
    const time_t now = time(NULL);
    int k;
    strftime(nm, 40, "JSRFDATA %Y-%m-%d %H.%M.%S", localtime(&now));
    make_dirs(folder);
    pjoin(to, folder, nm);
    strcat(to, ".SAV");
    for (k = 2; is_file(to) && k < 100; k++) { char b[80]; snprintf(b, sizeof b, "%s_%02d.SAV", nm, k); pjoin(to, folder, b); }
    if (!copy_file(path, to)) return 0;
    list_copies();
    return 1;
}

static void save(char *msg, size_t msgn)
{
    uint8_t *b;
    int k, ok;
    if (!gv_unsaved()) { snprintf(msg, msgn, "Nothing to save."); return; }
    if (!S.ours) { snprintf(msg, msgn, "It's signed with a key that isn't known: nothing written."); return; }
    if (!same_on_disk()) { snprintf(msg, msgn, "The game has saved since this was read: nothing written. Press Read it again, and make the changes on that."); return; }
    if (!keep_copy()) { snprintf(msg, msgn, "Couldn't keep a copy in %s: nothing written.", folder); return; }
    for (k = 0; k < 3; k++) if (memcmp(S.slot[k], was[k], JV_DATA)) jv_sort_scores(S.slot[k]);
    b = jv_write(&S);
    ok = write_file(path, b, S.n);
    if (ok) { memcpy(S.file, b, S.n); memcpy(was, S.slot, sizeof was); }
    free(b);
    if (ok) snprintf(msg, msgn, "Saved in %s. What it was is in the copies.", path);
    else snprintf(msg, msgn, "Couldn't write %s: is it read-only?", path);
}

static void put_copy_back(char *msg, size_t msgn)
{
    char from[LPATH], nm[64];
    JSave t;
    size_t n = 0;
    uint8_t *b;
    int bad;
    snprintf(nm, sizeof nm, "%s", copy_name[copy_at]);
    pjoin(from, folder, nm);
    b = (uint8_t *)read_file(from, &n);
    bad = !b || jv_read(b, n, &t);
    if (!bad) jv_free(&t);
    if (bad) snprintf(msg, msgn, "%s isn't a save.", nm);
    else if (is_file(path) && !keep_copy()) snprintf(msg, msgn, "Couldn't keep a copy in %s: nothing written.", folder);
    else if (!write_file(path, b, n)) snprintf(msg, msgn, "Couldn't write %s.", path);
    else { snprintf(msg, msgn, "%s is the game's save again. The one it replaced is in the copies too.", nm); read_save(); }
    free(b);
}

void gv_close(void)
{
    jv_free(&S);
    is = nt = nu = held = leaving = 0;
    game[0] = path[0] = 0;
}

void gv_open(const GVGame *g)
{
    int i;
    if (strcmp(game, g->game)) {
        char d[LPATH];
        gv_close();
        snprintf(game, sizeof game, "%s", g->game);
        snprintf(folder, sizeof folder, "%s", g->copies);
        pjoin(d, game, "Savegame");
        pjoin(path, d, "JSRFDATA.SAV");
        list_copies();
        read_save();
        P.chapter = is ? (int)jv_u32(D(), JV_CHAPTER) : 1;
        if (P.chapter < 1 || P.chapter > 9) P.chapter = 1;
    } else if (!gv_unsaved() && !same_on_disk()) read_save();
    if (nt) return;
    nt = jvs_start(T);
    for (i = 0; i < g->nmission; i++) {
        char rel[64], p[LPATH];
        size_t n = 0;
        char *b;
        if (g->mission[i] < 100 || g->mission[i] > 999) continue;
        snprintf(rel, sizeof rel, "Media/Mission/mssn%04d.bin", g->mission[i]);
        g->path(p, rel);
        if (!(b = read_file(p, &n))) continue;
        jvs_mission(T, nt, (const uint8_t *)b, n);
        free(b);
    }
}

/* ---- the window ---- */

static const struct nk_color DIM = { 150, 150, 160, 255 };

static void hint(struct nk_context *ctx, float row, const char *s)
{
    nk_layout_row_dynamic(ctx, row - 8, 1);
    nk_label_colored(ctx, s, NK_TEXT_LEFT, DIM);
}

static const char *stage_name(int stage) { char nm[8]; snprintf(nm, sizeof nm, "Stg%02d", stage); return jp_stage_title(nm, 0); }

static void story(struct nk_context *ctx, float row)
{
    static const char *const nm[JV_CHAPTERS] = { "Chapter 1", "Chapter 2", "Chapter 3", "Chapter 4", "Chapter 5", "Chapter 6", "Chapter 7", "Chapter 8", "Chapter 9" };
    const int ch = (int)jv_u32(D(), JV_CHAPTER), last = (int)(jv_u32(D(), JV_MISSION) % 100), song = (int)jv_u32(D(), JV_SONG) - SONG0;
    const uint32_t frames = jv_u32(D(), JV_FRAMES);
    int h = (int)(frames / 216000), m = (int)(frames / 3600 % 60), s = (int)(frames / 60 % 60), to;
    char lb[100];
    nk_bool b;
    if (last == 96) snprintf(lb, sizeof lb, "its opening");
    else jp_mission_label(ch * 100 + last, last ? "" : "Stg00", lb, sizeof lb);
    if (!lb[0]) snprintf(lb, sizeof lb, "mission %04d", ch * 100 + last);
    nk_layout_row_static(ctx, row - 4, 900, 1);
    nk_labelf(ctx, NK_TEXT_LEFT, "Chapter %d, goes on from: %s", ch, lb);

    nk_layout_row_begin(ctx, NK_STATIC, row - 4, 6);
    nk_layout_row_push(ctx, 150); nk_label(ctx, "Time played", NK_TEXT_LEFT);
    {
        int c = 0;
        const int h0 = h, m0 = m, s0 = s;
        nk_layout_row_push(ctx, 120); nk_property_int(ctx, "#h", 0, &h, h0 > 9999 ? h0 : 9999, 1, 0.2f);
        nk_layout_row_push(ctx, 120); nk_property_int(ctx, "#min", 0, &m, 59, 1, 0.2f);
        nk_layout_row_push(ctx, 120); nk_property_int(ctx, "#s", 0, &s, 59, 1, 0.2f);
        c = h != h0 || m != m0 || s != s0;
        if (c) { step(); jv_put(D(), JV_FRAMES, (uint32_t)(h * 3600 + m * 60 + s) * 60 + frames % 60); dragged(ctx); }
    }
    nk_layout_row_end(ctx);

    nk_layout_row_begin(ctx, NK_STATIC, row - 4, 2);
    nk_layout_row_push(ctx, 150); nk_label(ctx, "The Garage's song", NK_TEXT_LEFT);
    nk_layout_row_push(ctx, 368);
    to = nk_combo(ctx, songs, SONGS, song < 0 || song >= SONGS ? 0 : song, (int)row - 6, nk_vec2(368, 380));
    if (to != song && song >= 0 && song < SONGS) { step(); jv_put(D(), JV_SONG, (uint32_t)(to + SONG0)); }
    nk_layout_row_end(ctx);

    nk_layout_row_begin(ctx, NK_STATIC, row - 4, 3);
    nk_layout_row_push(ctx, 150); nk_label(ctx, "To the start of", NK_TEXT_LEFT);
    nk_layout_row_push(ctx, 244);
    to = 1 + nk_combo(ctx, nm, JV_CHAPTERS, P.chapter - 1, (int)row - 6, nk_vec2(244, 380));
    if (to != P.chapter) { P.chapter = to; P.clear = to <= ch; }
    nk_layout_row_push(ctx, 120);
    if (nk_button_label(ctx, "Go there")) { step(); jv_go(D(), P.chapter, P.opening, P.clear); }
    nk_layout_row_end(ctx);
    nk_layout_row_static(ctx, row - 6, 520, 1);
    if (jv_has_opening(P.chapter)) { b = P.opening != 0; if (nk_checkbox_label(ctx, "With its opening scenes first", &b)) P.opening = b; }
    b = P.clear != 0;
    if (nk_checkbox_label(ctx, "Clear the graffiti on every stage, the rivals' too", &b)) P.clear = b;
    hint(ctx, row, "Whoever has joined by then joins. Souls, tapes, characters and records stay.");
    hint(ctx, row, "To play a chapter again, clear the graffiti: what's sprayed counts for its missions.");
}

static void characters(struct nk_context *ctx, float row)
{
    int k, n = 0;
    for (k = 0; k < JV_CHARS; k++) n += jv_char(D(), k);
    nk_layout_row_static(ctx, row - 6, 180, 4);
    for (k = 0; k < JV_CHARS; k++) {
        nk_bool b = jv_char(D(), k);
        if (nk_checkbox_label(ctx, jv_chars[k], &b) && (b || n > 1)) { step(); jv_set_char(D(), k, b); n += b ? 1 : -1; }      /* the game looks for one until it finds it */
    }
    nk_layout_row_static(ctx, row - 4, 180, 1);
    if (n < JV_CHARS && nk_button_label(ctx, "All of them")) { step(); for (k = 0; k < JV_CHARS; k++) if (!jv_char(D(), k)) jv_set_char(D(), k, 1); }
    if (jv_u32(D(), JV_CHAPTER) >= 4 && jv_u32(D(), JV_CHAPTER) < 8) hint(ctx, row, "Yoyo is away from chapter 4 to the end of 7: the story takes him out again.");
}

static void stages(struct nk_context *ctx, float row)
{
    int i, k, n, all, sn = 0, sall = 0, tn = 0, tall = 0;
    char lb[40];
    for (i = -1; i < nt; i++) {
        const JVStage *s = &T[i < 0 ? 0 : i];
        if (i >= 0 && !jvs_tags(s, D(), &all) && !all && !s->nsoul) continue;       /* the stadium: nothing there */
        nk_layout_row_begin(ctx, NK_STATIC, row - 5, 8);
        nk_layout_row_push(ctx, 325);
        if (i < 0) {
            nk_label_colored(ctx, "", NK_TEXT_LEFT, DIM);
            nk_layout_row_push(ctx, 236); nk_label_colored(ctx, "Graffiti", NK_TEXT_LEFT, DIM);
            nk_layout_row_push(ctx, 218); nk_label_colored(ctx, "Souls", NK_TEXT_LEFT, DIM);
            nk_layout_row_push(ctx, 110); nk_label_colored(ctx, "Tape", NK_TEXT_LEFT, DIM);
            nk_layout_row_end(ctx);
            continue;
        }
        nk_label(ctx, stage_name(s->stage), NK_TEXT_LEFT);
        n = jvs_tags(s, D(), &all);
        tn += n; tall += all;
        snprintf(lb, sizeof lb, "%d of %d", n, all);
        nk_layout_row_push(ctx, 90); nk_label(ctx, all ? lb : "", NK_TEXT_LEFT);
        nk_layout_row_push(ctx, 60);
        if (n < all) { if (nk_button_label(ctx, "All")) { step(); jvs_set_tags(s, D(), 1); } } else nk_label(ctx, "", NK_TEXT_LEFT);
        nk_layout_row_push(ctx, 70);
        if (n) { if (nk_button_label(ctx, "None")) { step(); jvs_set_tags(s, D(), 0); } } else nk_label(ctx, "", NK_TEXT_LEFT);
        n = jvs_souls(s, D());
        sn += n; sall += s->nsoul;
        snprintf(lb, sizeof lb, "%d of %d", n, s->nsoul);
        nk_layout_row_push(ctx, 72); nk_label(ctx, s->nsoul ? lb : "", NK_TEXT_LEFT);
        nk_layout_row_push(ctx, 60);
        if (n < s->nsoul) { if (nk_button_label(ctx, "All")) { step(); jvs_set_souls(s, D(), 1); } } else nk_label(ctx, "", NK_TEXT_LEFT);
        nk_layout_row_push(ctx, 70);
        if (n) { if (nk_button_label(ctx, "None")) { step(); jvs_set_souls(s, D(), 0); } } else nk_label(ctx, "", NK_TEXT_LEFT);
        nk_layout_row_push(ctx, 110);
        if (s->tape >= 0) {
            nk_bool b = jv_tape(D(), s->tape);
            if (nk_checkbox_label(ctx, "Found", &b)) { step(); jv_set_tape(D(), s->tape, b); }
        } else nk_label(ctx, "", NK_TEXT_LEFT);
        nk_layout_row_end(ctx);
    }
    nk_layout_row_static(ctx, row, 220, 4);
    nk_labelf(ctx, NK_TEXT_LEFT, "In all: %d of %d, %d of %d souls", tn, tall, sn, sall);
    if (nk_button_label(ctx, "Every graffiti")) { step(); for (i = 0; i < nt; i++) jvs_set_tags(&T[i], D(), 1); }
    if (nk_button_label(ctx, "Every soul and tape")) {
        step();
        for (i = 0; i < nt; i++) { jvs_set_souls(&T[i], D(), 1); if (T[i].tape >= 0) jv_set_tape(D(), T[i].tape, 1); }
    }
    if (nk_button_label(ctx, "No graffiti")) { step(); for (i = 0; i < nt; i++) jvs_set_tags(&T[i], D(), 0); }
    hint(ctx, row, "Graffiti stops aren't counted. A soul taken away lies on its street again. A tape found opens its five street challenges.");
    if (nk_tree_push(ctx, NK_TREE_NODE, "One soul at a time", getenv("MT_OPEN") ? NK_MAXIMIZED : NK_MINIMIZED)) {
        for (i = 0; i < 5; i++) {
            nk_layout_row_static(ctx, row - 8, 58, 14);
            nk_label(ctx, sizes[i], NK_TEXT_LEFT);
            for (k = 0; k < 28; k++) {
                nk_bool b = jv_soul(D(), i * 28 + k);
                snprintf(lb, sizeof lb, "%d", k + 1);
                if (k && k % 13 == 0) nk_label(ctx, "", NK_TEXT_LEFT);
                if (nk_checkbox_label(ctx, lb, &b)) { step(); jv_set_soul(D(), i * 28 + k, b); }
            }
        }
        hint(ctx, row, "The numbers are those of the Graffiti tab. 1 to 4 of each size are there from the start.");
        nk_tree_pop(ctx);
    }
}

static void picked(struct nk_context *ctx, float row)
{
    int i, k;
    for (i = 0; i < 5; i++) {
        char lb[32][40];
        const char *items[32];
        int id[32], n = 0, at = -1, to;
        const int now = (int)jv_u32(D(), JV_PICKED + 4 * i), own = jv_u32(D(), JV_CUSTOM + 4 * i) != 0;
        if (own) { snprintf(lb[n], sizeof lb[0], "One you made, number %d", now + 1); id[n] = -1; at = n++; }
        for (k = 0; k < 28; k++) if (jv_soul(D(), i * 28 + k) || (!own && now == i * 28 + k)) {
            snprintf(lb[n], sizeof lb[0], "#%d", k + 1);
            if (!own && now == i * 28 + k) at = n;
            id[n++] = i * 28 + k;
        }
        if (at < 0) { snprintf(lb[n], sizeof lb[0], "(number %d)", now); id[n] = -1; at = n++; }
        for (k = 0; k < n; k++) items[k] = lb[k];
        nk_layout_row_begin(ctx, NK_STATIC, row - 4, 2);
        nk_layout_row_push(ctx, 60); nk_label(ctx, sizes[i], NK_TEXT_LEFT);
        nk_layout_row_push(ctx, 260);
        to = nk_combo(ctx, items, n, at, (int)row - 6, nk_vec2(260, 340));
        if (to != at && id[to] >= 0) { step(); jv_put(D(), JV_PICKED + 4 * i, (uint32_t)id[to]); jv_put(D(), JV_CUSTOM + 4 * i, 0); }
        nk_layout_row_end(ctx);
    }
    hint(ctx, row, "Those whose soul is collected, by their number in the Graffiti tab. Pick one you made in the game's own editor.");
}

static void records(struct nk_context *ctx, float row)
{
    static const char *const rank[6] = { "Pedal", "Motor", "Engine", "Turbo", "Nitro", "Jet" };
    const char *st[JVS_MAX], *rn[4];
    int si[JVS_MAX], ri[4], n = 0, nr = 0, i, to, index;
    for (i = 0; i < nt; i++) if (jv_has_run(T[i].index, 0)) { st[n] = stage_name(T[i].stage); si[n++] = T[i].index; }
    if (!n) return;
    if (P.stage >= n) P.stage = 0;
    nk_layout_row_begin(ctx, NK_STATIC, row - 4, 2);
    nk_layout_row_push(ctx, 420);
    P.stage = nk_combo(ctx, st, n, P.stage, (int)row - 6, nk_vec2(420, 420));
    index = si[P.stage];
    for (i = 0; i < 4; i++) if (jv_has_run(index, i)) { rn[nr] = runs[i]; ri[nr++] = i; }
    if (P.run >= nr) P.run = 0;
    nk_layout_row_push(ctx, 180);
    P.run = nk_combo(ctx, rn, nr, P.run, (int)row - 6, nk_vec2(180, 200));
    nk_layout_row_end(ctx);
    for (i = 0; i < 5; i++) {
        const int run = ri[P.run];
        JScore v = jv_score(D(), index, run, i);
        const JScore old = v;
        int c = 0;
        nk_layout_row_begin(ctx, NK_STATIC, row - 4, 5);
        nk_layout_row_push(ctx, 30); nk_labelf(ctx, NK_TEXT_LEFT, "%d", i + 1);
        if (run == 1) {
            int p = (int)v.score;
            nk_layout_row_push(ctx, 274);
            nk_property_int(ctx, "#Points:", 0, &p, p > 9999999 ? p : 9999999, 1000, 200);
            if (p != (int)v.score) { v.score = (uint32_t)p; c = 1; }
        } else {
            int m = (int)(v.score / 3600);
            const int m0 = m;
            const double s0 = floor(v.score % 3600 / 60.0 * 100 + 0.5) / 100;
            double s = s0;
            nk_layout_row_push(ctx, 120); nk_property_int(ctx, "#min", 0, &m, m0 > 59 ? m0 : 59, 1, 0.2f);
            nk_layout_row_push(ctx, 150); nk_property_double(ctx, "#s", 0, &s, 59.98, 1, 0.1f);
            if (m != m0 || fabs(s - s0) > 0.004) { v.score = (uint32_t)(m * 3600) + (fabs(s - s0) > 0.004 ? (uint32_t)floor(s * 60 + 0.5) : v.score % 3600); c = 1; }
        }
        if (c) { step(); jv_set_score(D(), index, run, i, v); dragged(ctx); }
        nk_layout_row_push(ctx, 200);
        to = nk_combo(ctx, (const char **)jv_chars, JV_CHARS, v.who < JV_CHARS ? v.who : 0, (int)row - 6, nk_vec2(200, 380));
        if (to != v.who && v.who < JV_CHARS) v.who = to;
        nk_layout_row_push(ctx, 110);
        to = nk_combo(ctx, (const char **)rank, 6, v.rank < 6 ? v.rank : 0, (int)row - 6, nk_vec2(110, 220));
        if (to != v.rank && v.rank < 6) v.rank = to;
        if (v.who != old.who || v.rank != old.rank) { step(); jv_set_score(D(), index, run, i, v); }
        nk_layout_row_end(ctx);
    }
    hint(ctx, row, "They're put in order when saved.");
    hint(ctx, row, "In chapter 9, a Jet as the best in each of a stage's test runs is what brings you its character.");
}

static void section(struct nk_context *ctx, const char *nm, int open, float row, void (*f)(struct nk_context *, float))
{
    if (!nk_tree_push_hashed(ctx, NK_TREE_TAB, nm, open || getenv("MT_OPEN") ? NK_MAXIMIZED : NK_MINIMIZED, nm, (int)strlen(nm), 0)) return;
    f(ctx, row);
    nk_tree_pop(ctx);
}

/* as in statview.c: what's clicked is done after everything is drawn, so that a number still being typed goes in first */
void gv_draw(struct nk_context *ctx, float x, float y, float w, float h, float row, char *msg, size_t msgn)
{
    enum { NOTHING, SAVE, UNDO, AGAIN, OTHER, BACK } act = NOTHING;
    static int s_was;
    const Uint8 *ks = SDL_GetKeyboardState(NULL);
    const int s_now = ks[SDL_SCANCODE_S] && (SDL_GetModState() & KMOD_CTRL);
    int k, pick = slot;
    if (!ctx->input.mouse.buttons[NK_BUTTON_LEFT].down) held = 0;
    if (s_now && !s_was) { struct nk_key *enter = &ctx->input.keyboard.keys[NK_KEY_ENTER]; enter->down = 1; enter->clicked = 1; act = SAVE; }
    s_was = s_now;
    if (nk_begin(ctx, "Save game", nk_rect(x, y, w, h), NK_WINDOW_BORDER | NK_WINDOW_TITLE | NK_WINDOW_NO_SCROLLBAR)) {
        nk_layout_row_template_begin(ctx, nk_window_get_content_region(ctx).h - 10);
        nk_layout_row_template_push_static(ctx, 290);
        nk_layout_row_template_push_dynamic(ctx);
        nk_layout_row_template_end(ctx);
        if (nk_group_begin(ctx, "slots", 0)) {
            nk_layout_row_dynamic(ctx, row - 4, 1);
            for (k = 0; is && k < 3; k++) {
                const uint32_t s = jv_u32(S.slot[k], JV_FRAMES) / 60;
                char lb[80];
                nk_bool sel = k == slot;
                if (!S.used[k]) { nk_labelf_colored(ctx, NK_TEXT_LEFT, DIM, "Slot %d: empty", k + 1); continue; }
                if (!S.good[k]) { nk_labelf_colored(ctx, NK_TEXT_LEFT, DIM, "Slot %d: damaged", k + 1); continue; }
                snprintf(lb, sizeof lb, "Slot %d: chapter %u, %u:%02u:%02u%s", k + 1, jv_u32(S.slot[k], JV_CHAPTER), s / 3600, s / 60 % 60, s % 60,
                         memcmp(S.slot[k], was[k], JV_DATA) ? " *" : "");
                if (nk_selectable_label(ctx, lb, NK_TEXT_LEFT, &sel) && sel) pick = k;
            }
            nk_layout_row_dynamic(ctx, row, 1);
            if (is && nk_button_label(ctx, gv_unsaved() ? "Save (Ctrl+S)" : "Saved")) act = SAVE;
            if (is && nk_button_label(ctx, "Undo (Ctrl+Z)")) act = UNDO;
            if (nk_button_label(ctx, "Read it again")) act = AGAIN;
            if (nk_button_label(ctx, "Open another...")) act = OTHER;
            if (ncopy) {
                const char *items[COPIES];
                for (k = 0; k < ncopy; k++) items[k] = copy_name[k] + (strlen(copy_name[k]) > 9 ? 9 : 0);
                nk_label_colored(ctx, "Copies from before a change:", NK_TEXT_LEFT, DIM);
                copy_at = nk_combo(ctx, items, ncopy, copy_at, (int)row - 6, nk_vec2(270, 340));
                if (nk_button_label(ctx, "Put this copy back")) act = BACK;
            }
            nk_layout_row_dynamic(ctx, 3 * (row - 6), 1);
            nk_label_colored_wrap(ctx, "Close the game before you save here: it could write its own over it.", DIM);
            nk_group_end(ctx);
        }
        if (nk_group_begin(ctx, "save", NK_WINDOW_BORDER)) {
            hint(ctx, row, is ? path : why);
            if (!is) hint(ctx, row, "JSRF Rewired keeps it in the Savegame folder, beside the game. Open another... finds it anywhere else.");
            else if (!S.ours) hint(ctx, row, "Signed by a console or an emulator with a key that isn't known: the game wouldn't take it back changed.");
            else if (!editable(slot)) hint(ctx, row, "No game in this slot.");
            else {
                if (!ctx->current->property.active && nk_input_is_key_pressed(&ctx->input, NK_KEY_TEXT_UNDO)) act = UNDO;
                ctx->current->property.seq = (unsigned)(slot * 1000);
                section(ctx, "Story", 1, row, story);
                section(ctx, "Characters", 1, row, characters);
                ctx->current->property.seq = (unsigned)(slot * 1000 + 100);
                section(ctx, "Stages", 0, row, stages);
                section(ctx, "Graffiti you spray", 0, row, picked);
                ctx->current->property.seq = (unsigned)(slot * 1000 + 200 + P.stage * 40 + P.run * 20);
                section(ctx, "Test runs", 0, row, records);
            }
            nk_group_end(ctx);
        }
    }
    nk_end(ctx);
    if (pick != slot && editable(pick)) { slot = pick; P.chapter = (int)jv_u32(D(), JV_CHAPTER); P.clear = 1; if (P.chapter < 1 || P.chapter > 9) P.chapter = 1; }
    if (act == SAVE && is) save(msg, msgn);
    else if (act == UNDO) undo();
    else if ((act == AGAIN || act == OTHER || act == BACK) && gv_unsaved() && !leaving) { leaving = 1; snprintf(msg, msgn, "Not saved yet: Save (Ctrl+S), or press it again to leave the changes."); }
    else if (act == AGAIN) { read_save(); snprintf(msg, msgn, "%s", is ? "Read again." : ""); }
    else if (act == OTHER) {
        char p[LPATH];
        if (pick_file("Choose the save, JSRFDATA.SAV", "JSRF save", "*.SAV", path, p)) { snprintf(path, sizeof path, "%s", p); read_save(); msg[0] = 0; }
    } else if (act == BACK && ncopy) put_copy_back(msg, msgn);
}

/* "slot 0;char 4 1;tape 3 1;soul 30 1;souls 10 1;tags 10 1;go 4 0 1;frames 3600;song 40;pick 1 30;score 11 0 0 3600 2 5;undo;save;back;list": stages by number */
void gv_test(const char *edits, char *msg, size_t msgn)
{
    char t[2048], *s, *e;
    int i, a, b, c, d, f, g;
    snprintf(t, sizeof t, "%s", edits);
    for (s = t; s && *s; s = e) {
        if ((e = strchr(s, ';'))) *e++ = 0;
        held = 0;
        if (!is) { printf("%s\n", why); return; }
        if (sscanf(s, "slot %d", &a) == 1) { if (a >= 0 && a < 3 && editable(a)) slot = a; else printf("no slot %d\n", a); }
        else if (!strcmp(s, "undo")) undo();
        else if (!strcmp(s, "save")) { save(msg, msgn); printf("%s\n", msg); }
        else if (!strcmp(s, "back")) { if (ncopy) put_copy_back(msg, msgn); printf("%s\n", msg); }
        else if (!strcmp(s, "list")) {
            for (i = 0; i < nt; i++) { a = jvs_tags(&T[i], D(), &b); printf("Stg%02d index %d tags %d of %d souls %d of %d tape %d\n", T[i].stage, T[i].index, a, b, jvs_souls(&T[i], D()), T[i].nsoul, T[i].tape < 0 ? -1 : jv_tape(D(), T[i].tape)); }
            printf("chapter %u mission %u frames %u chars %X ours %d\n", jv_u32(D(), 0), jv_u32(D(), 4), jv_u32(D(), 12), jv_u32(D(), 16), S.ours);
        } else {
            step();
            if (sscanf(s, "char %d %d", &a, &b) == 2) jv_set_char(D(), a, b);
            else if (sscanf(s, "tape %d %d", &a, &b) == 2) jv_set_tape(D(), a, b);
            else if (sscanf(s, "soul %d %d", &a, &b) == 2) jv_set_soul(D(), a, b);
            else if (sscanf(s, "souls %d %d", &a, &b) == 2) { for (i = 0; i < nt; i++) if (T[i].stage == a) jvs_set_souls(&T[i], D(), b); }
            else if (sscanf(s, "tags %d %d", &a, &b) == 2) { for (i = 0; i < nt; i++) if (T[i].stage == a) jvs_set_tags(&T[i], D(), b); }
            else if (sscanf(s, "go %d %d %d", &a, &b, &c) == 3) jv_go(D(), a, b, c);
            else if (sscanf(s, "frames %d", &a) == 1) jv_put(D(), JV_FRAMES, (uint32_t)a);
            else if (sscanf(s, "song %d", &a) == 1) jv_put(D(), JV_SONG, (uint32_t)a);
            else if (sscanf(s, "pick %d %d", &a, &b) == 2) { jv_put(D(), JV_PICKED + 4 * a, (uint32_t)b); jv_put(D(), JV_CUSTOM + 4 * a, 0); }
            else if (sscanf(s, "score %d %d %d %d %d %d", &a, &b, &c, &d, &f, &g) == 6) { const JScore v = { (uint32_t)d, f, g }; jv_set_score(D(), jv_stage_index(a), b, c, v); }
            else printf("? %s\n", s);
        }
    }
}
