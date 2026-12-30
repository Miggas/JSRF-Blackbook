/* m68: the Character stats window: see statview.h */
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
#include <SDL.h>
#include "nuklear.h"

#include "jstats.h"
#include "statview.h"
#include "util.h"

typedef struct {
    char rel[300], name[64];
    uint8_t *now, *disk, *orig;             /* as edited; the file; the game's own (as the file is, when it was never changed) */
    size_t n, norig;
    long at;                                /* its stats */
} Who;
typedef struct { int who, at; uint8_t was[4]; int more; } Step;     /* more: undone with the one before it */

static SVGame G;
static Who W[64];
static int nw, cur, on, leaving;
static Step *U;
static int nu, capu, held = -1;             /* held: the step the mouse is still making */

static uint8_t *file(const char *p, size_t *n) { *n = 0; return is_file(p) ? (uint8_t *)read_file(p, n) : NULL; }
static uint8_t *copy(const uint8_t *b, size_t n) { uint8_t *c = (uint8_t *)malloc(n ? n : 1); memcpy(c, b, n); return c; }
static int changed(const Who *c) { return memcmp(c->now, c->disk, c->n) != 0; }
static int modded(const Who *c) { return c->n != c->norig || memcmp(c->disk, c->orig, c->n) != 0; }
static uint8_t *block(const Who *c) { return c->now + c->at; }
/* the original's, for what a value was */
static const uint8_t *first(const Who *c) { const long a = jc_find(c->orig, c->norig); return a < 0 ? c->disk + c->at : c->orig + a; }

static void found(const char *nm, bool isdir, void *u)
{
    Who *c = &W[nw];
    char p[LPATH];
    const size_t l = strlen(nm);
    const char *label;
    (void)u;
    if (isdir || nw == 64 || l < 5 || l > 200 || SDL_strcasecmp(nm + l - 4, ".bin")) return;
    memset(c, 0, sizeof *c);
    snprintf(c->rel, sizeof c->rel, "Media/Player/%s", nm);
    G.path(p, c->rel);
    c->disk = file(p, &c->n);
    if (!c->disk) return;
    c->at = jc_find(c->disk, c->n);
    if (c->at < 0) { free(c->disk); return; }
    G.backup(p, c->rel);
    c->orig = file(p, &c->norig);
    if (!c->orig) { c->orig = copy(c->disk, c->n); c->norig = c->n; }
    c->now = copy(c->disk, c->n);
    label = G.name(nm);
    if (label) snprintf(c->name, sizeof c->name, "%s", label);
    else snprintf(c->name, sizeof c->name, "%.*s", (int)(l - 4 > 60 ? 60 : l - 4), nm);
    nw++;
}

static int by_name(const void *a, const void *b) { return SDL_strcasecmp(((const Who *)a)->name, ((const Who *)b)->name); }

static int is_who(const Who *c, const char *nm)     /* by its file, whatever its ending */
{
    const char *f = strrchr(c->rel, '/') + 1, *d = strrchr(nm, '.');
    const size_t l = d ? (size_t)(d - nm) : strlen(nm);
    return strlen(f) == l + 4 && !SDL_strncasecmp(f, nm, l);
}

int sv_open(const SVGame *g, const char *nm)
{
    char dir[LPATH];
    int i;
    sv_close();
    G = *g;
    G.path(dir, "Media/Player");
    if (is_dir(dir)) list_dir(dir, found, NULL);
    qsort(W, (size_t)nw, sizeof W[0], by_name);
    for (i = 0; nm && i < nw; i++) if (is_who(&W[i], nm)) cur = i;
    on = nw > 0;
    return nw;
}

void sv_close(void)
{
    int i;
    for (i = 0; i < nw; i++) { free(W[i].now); free(W[i].disk); free(W[i].orig); }
    nw = cur = on = leaving = nu = 0;
    held = -1;
}

int sv_is_open(void) { return on; }
int sv_unsaved(void) { int i, n = 0; for (i = 0; i < nw; i++) n += changed(&W[i]); return n; }

static void step(int who, int at, const uint8_t *was, int more)
{
    if (nu == capu) U = (Step *)realloc(U, sizeof *U * (size_t)(capu = capu ? capu * 2 : 256));
    U[nu].who = who; U[nu].at = at; U[nu].more = more;
    memcpy(U[nu++].was, was, 4);
    leaving = 0;
}

/* 1 changed. drag: more of the change the mouse is making, one step with it */
static int set(int who, const JStat *s, float v, int drag, int more)
{
    uint8_t was[4], *b = block(&W[who]);
    memcpy(was, b + s->at, 4);
    if (!jc_set(b, first(&W[who]), s, v)) return 0;
    if (drag && held >= 0 && held == nu - 1 && U[held].who == who && U[held].at == s->at) return 1;
    step(who, s->at, was, more);
    held = drag ? nu - 1 : -1;
    return 1;
}

static void undo(void)
{
    int more = 1;
    while (nu && more) {
        const Step *u = &U[--nu];
        memcpy(block(&W[u->who]) + u->at, u->was, 4);
        cur = u->who;
        more = u->more;
    }
    held = -1;
    leaving = 0;
}

/* the whole block, what isn't listed too */
static void reset(int who)
{
    uint8_t *b = block(&W[who]);
    const uint8_t *o = first(&W[who]);
    int at, n = 0;
    for (at = 0; at < JC_BLOCK; at += 4) if (memcmp(b + at, o + at, 4)) {
        step(who, at, b + at, n++ > 0);
        memcpy(b + at, o + at, 4);
    }
    held = -1;
}

static void save(char *msg, size_t msgn)
{
    int i, n = 0, bad = 0;
    for (i = 0; i < nw; i++) {
        Who *c = &W[i];
        char p[LPATH];
        int r;
        if (!changed(c)) continue;
        G.backup(p, c->rel);
        if (is_file(p) && c->n == c->norig && !memcmp(c->now, c->orig, c->n)) r = G.put_back(c->rel) == 1 ? 0 : -1;   /* the game's own again */
        else r = G.write(c->rel, c->now, c->n);
        if (r) { bad++; continue; }
        memcpy(c->disk, c->now, c->n);
        n++;
    }
    held = -1;
    if (bad) snprintf(msg, msgn, "%d character%s couldn't be written: is the game running, or the file read-only?", bad, bad == 1 ? "" : "s");
    else if (n) snprintf(msg, msgn, "Saved: the stats of %d character%s. The originals are in mod_backups.", n, n == 1 ? "" : "s");
    else snprintf(msg, msgn, "Nothing to save.");
}

static void stat_row(struct nk_context *ctx, int i, float row)
{
    const JStat *s = jc_stat(i);
    const float v = jc_get(block(&W[cur]), s), v0 = jc_get(first(&W[cur]), s);
    const int is = !jc_same(v, v0);
    const struct nk_color dim = nk_rgb(150, 150, 160), amber = nk_rgb(240, 175, 30);
    const double two = floor(v * 100.0 + 0.5) / 100, shown = two == floor(two) ? two : two + 1e-6;   /* the box cuts at two decimals: 1.42999 is 1.42 */
    double to = shown;
    struct nk_rect at;
    nk_layout_row_template_begin(ctx, row - 4);
    nk_layout_row_template_push_static(ctx, 290);
    nk_layout_row_template_push_static(ctx, 150);
    nk_layout_row_template_push_static(ctx, 150);
    nk_layout_row_template_push_variable(ctx, 200);
    nk_layout_row_template_end(ctx);
    at = nk_widget_bounds(ctx);
    if (is) nk_label_colored(ctx, s->name, NK_TEXT_LEFT, amber);
    else nk_label(ctx, s->name, NK_TEXT_LEFT);
    /* what a file has beyond the limits stays as it is */
    ctx->current->property.seq = (unsigned)(cur * 1000 + i);       /* a name for each character's: what's typed stays with it */
    nk_property_double(ctx, "#", v < s->lo ? shown : s->lo, &to, v > s->hi ? shown : s->hi, s->step, s->step < 0.1f ? 0.01f : s->step / 5);
    if (!jc_same((float)to, v)) set(cur, s, (float)to, ctx->input.mouse.buttons[NK_BUTTON_LEFT].down, 0);
    if (is) nk_labelf_colored(ctx, NK_TEXT_LEFT, dim, "%s%swas %.4g", s->unit, s->unit[0] ? ", " : "", floor(v0 * 100.0 + 0.5) / 100);
    else nk_label_colored(ctx, s->unit, NK_TEXT_LEFT, dim);
    nk_label_colored(ctx, s->hint, NK_TEXT_LEFT, dim);
    /* the hint whole, where it's cut in a narrow window */
    if (s->hint[0] && nk_input_is_mouse_hovering_rect(&ctx->input, nk_rect(at.x, at.y, 280, at.h)) && nk_window_is_hovered(ctx)) nk_tooltip(ctx, s->hint);
}

static void group(struct nk_context *ctx, int g, float row)
{
    int i;
    if (!nk_tree_push_id(ctx, NK_TREE_TAB, jc_groups[g], g < JC_DAMAGE || getenv("MT_OPEN") ? NK_MAXIMIZED : NK_MINIMIZED, g)) return;
    for (i = 0; i < jc_count(); i++) if (jc_stat(i)->group == g) stat_row(ctx, i, row);
    nk_tree_pop(ctx);
}

static void leave(char *msg, size_t msgn)
{
    if (!sv_unsaved() || leaving) { sv_close(); msg[0] = 0; return; }
    leaving = 1;
    snprintf(msg, msgn, "Not saved yet: Save (Ctrl+S), or Back again to leave the changes.");
}

/* m68: one window, and what's clicked done after its numbers are drawn: a number still being typed goes in first, where it belongs */
void sv_draw(struct nk_context *ctx, float x, float y, float w, float h, float row, char *msg, size_t msgn)
{
    enum { NOTHING, BACK, SAVE, UNDO, RESET } act = NOTHING;
    const struct nk_color dim = nk_rgb(150, 150, 160);
    static int s_was;
    const Uint8 *ks = SDL_GetKeyboardState(NULL);
    const int s_now = ks[SDL_SCANCODE_S] && (SDL_GetModState() & KMOD_CTRL);
    int i, pick = cur;
    if (!ctx->input.mouse.buttons[NK_BUTTON_LEFT].down) held = -1;
    if (s_now && !s_was) {
        struct nk_key *enter = &ctx->input.keyboard.keys[NK_KEY_ENTER];
        enter->down = 1; enter->clicked = 1;
        act = SAVE;
    }
    s_was = s_now;
    if (nk_begin(ctx, "Character stats", nk_rect(x, y, w, h), NK_WINDOW_BORDER | NK_WINDOW_TITLE | NK_WINDOW_NO_SCROLLBAR)) {
        nk_layout_row_template_begin(ctx, nk_window_get_content_region(ctx).h - 10);
        nk_layout_row_template_push_static(ctx, 220);
        nk_layout_row_template_push_dynamic(ctx);
        nk_layout_row_template_end(ctx);
        if (nk_group_begin(ctx, "who", 0)) {
            nk_layout_row_dynamic(ctx, row, 1);
            if (nk_button_label(ctx, "Back")) act = BACK;
            nk_layout_row_dynamic(ctx, row - 6, 1);
            for (i = 0; i < nw; i++) {
                char lb[100];
                nk_bool sel = i == cur;
                snprintf(lb, sizeof lb, "%s%s", W[i].name, changed(&W[i]) ? "  (not saved)" : modded(&W[i]) ? "  (modded)" : "");
                if (nk_selectable_label(ctx, lb, NK_TEXT_LEFT, &sel) && sel) pick = i;
            }
            nk_group_end(ctx);
        }
        if (nk_group_begin(ctx, "stats", NK_WINDOW_BORDER)) {
            nk_layout_row_static(ctx, row, 190, 4);
            nk_label(ctx, W[cur].name, NK_TEXT_LEFT);
            if (nk_button_label(ctx, sv_unsaved() ? "Save (Ctrl+S)" : "Saved")) act = SAVE;
            if (nk_button_label(ctx, "Undo (Ctrl+Z)")) act = UNDO;
            if (nk_button_label(ctx, "All as in the game")) act = RESET;
            if (!ctx->current->property.active && nk_input_is_key_pressed(&ctx->input, NK_KEY_TEXT_UNDO)) act = UNDO;
            nk_layout_row_dynamic(ctx, row - 8, 1);
            nk_label_colored(ctx, "Drag a number, or click it to type one. What's changed is amber, with what the game had beside it.", NK_TEXT_LEFT, dim);
            for (i = 0; i <= JC_DAMAGE; i++) group(ctx, i, row);
            if (nk_tree_push(ctx, NK_TREE_TAB, "Advanced", getenv("MT_OPEN") ? NK_MAXIMIZED : NK_MINIMIZED)) {
                for (; i < JC_GROUPS; i++) group(ctx, i, row);
                nk_tree_pop(ctx);
            }
            nk_group_end(ctx);
        }
    }
    nk_end(ctx);
    if (act == SAVE) save(msg, msgn);
    else if (act == UNDO) undo();
    else if (act == RESET) reset(cur);
    else if (act == BACK) leave(msg, msgn);
    else cur = pick;
}

void sv_test(const char *edits, char *msg, size_t msgn)
{
    char t[1024], *s, *e;
    snprintf(t, sizeof t, "%s", edits);
    for (s = t; s && *s; s = e) {
        char a[64];
        int i, at;
        float v;
        if ((e = strchr(s, ';'))) *e++ = 0;
        if (sscanf(s, "who %63s", a) == 1) { for (i = 0; i < nw; i++) if (is_who(&W[i], a)) cur = i; }
        else if (sscanf(s, "set %i %f", &at, &v) == 2) { for (i = 0; i < jc_count(); i++) if (jc_stat(i)->at == at) set(cur, jc_stat(i), v, 0, 0); }
        else if (!strcmp(s, "undo")) undo();
        else if (!strcmp(s, "reset")) reset(cur);
        else if (!strcmp(s, "save")) { save(msg, msgn); printf("%s\n", msg); }
        else if (!strcmp(s, "list")) for (i = 0; i < jc_count(); i++)
            printf("%s 0x%X %d %s = %.4f %s\n", W[cur].name, jc_stat(i)->at, jc_stat(i)->group, jc_stat(i)->name, jc_get(block(&W[cur]), jc_stat(i)), jc_stat(i)->unit);
    }
}
