/* m59: the New stage window: a blank stage, a copy of one, or one from an .obj file (m63), under a number the game has none of, with a mission of
 * its own to play it in; and such a stage deleted. The files go in the game's folder, through what the caller gives. */
#pragma once
#include <stddef.h>
#include <stdint.h>

struct nk_context;
typedef struct { char name[8]; int custom; } NSStage;       /* "Stg11"; in Stage/Custom */
typedef struct { int no; char stage[8]; } NSMission;

typedef struct {
    const NSStage *stage; int nstage;
    const NSMission *mis; int nmis;
    void (*path)(char *out, const char *rel);               /* "Media/Stage/Stg11_.bin": where it is (LPATH) */
    int (*write)(const char *rel, const uint8_t *b, size_t n);      /* 0 done */
    void (*forget)(const char *rel);                        /* a file is gone, or a new one is coming: what else was kept of it */
} NSGame;

void ns_open(void);
void ns_close(void);
int  ns_is_open(void);
int  ns_draw(struct nk_context *ctx, const NSGame *g, float x, float y, float w, float h, float row, char *msg, size_t msgn);   /* the mission made, 0 none yet */

enum { NS_COPY, NS_BLANK, NS_OBJ };
void ns_drop(const char *path, char *msg, size_t msgn);     /* m63: an .obj file for the window, opened with it if it isn't */
/* from mission `from`, stage `stage` (14): a copy of from's, a blank one, or one from the .obj file read, with from's light and music; that last also in place of the
 * map of a stage made here, whose missions stay. The mission made, or one it has; 0 with why in msg */
int  ns_make(const NSGame *g, int from, int stage, int how, char *msg, size_t msgn);
int  ns_is_made(const char *stage);                         /* one of those numbers: not the game's own */
int  ns_delete(const NSGame *g, const char *stage, int custom, char *msg, size_t msgn);        /* with its missions; not while others lead to them. 0 done */
int  ns_free_number(const NSGame *g, int chapter);          /* a mission number of that chapter that isn't used; 0 none */
