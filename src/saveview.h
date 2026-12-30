/* m70: the Save game tab: the game's save read, changed and written back (jsave.h). */
#pragma once
#include <stddef.h>
#include <stdint.h>

struct nk_context;
typedef struct {
    const char *game;                                       /* its folder */
    void (*path)(char *out, const char *rel);               /* "Media/Mission/mssn0230.bin": where it is (LPATH) */
    const int *mission; int nmission;                       /* the missions' numbers */
    const char *copies;                                     /* the folder for what a save was before it's changed */
} GVGame;

void gv_open(const GVGame *g);                              /* the tab is shown: the save is read, or read again when the game has written it since */
void gv_close(void);                                        /* another game folder */
int  gv_unsaved(void);
void gv_draw(struct nk_context *ctx, float x, float y, float w, float h, float row, char *msg, size_t msgn);
void gv_test(const char *edits, char *msg, size_t msgn);    /* (tests) see its end */
