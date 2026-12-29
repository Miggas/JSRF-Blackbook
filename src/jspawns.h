/* m56: a stage's spawns, mission by mission, to be moved and turned. The .bin
 * has them in two blocks: 1, its places (44 bytes: kind, 0, where, three
 * angles, where to), and 24, where falling out puts you back (48 bytes, with
 * the planes that do it). The script, the graffiti stops and other missions'
 * exits go by a place's number, so none are removed, or added but at the end (jnewmis.h). Many are the
 * same spot more than once: those go together. */
#pragma once
#include "jmfile.h"

enum { SP_START, SP_BACK, SP_ENTER, SP_FALL };      /* a place; where you skate to when turned back; both, on coming in; after falling out */

typedef struct { int kind, no; float p[3], to[3]; int facing; } JSpot;     /* p and facing: not SP_BACK's; to: SP_BACK's and SP_ENTER's */
typedef struct { int spot, what, a; } JSpotUse;
typedef struct {
    int no, group;                                  /* its number; missions that may have the same: story, test runs ... */
    uint32_t off[2]; int cnt[2];
    JSpot *s, *was; int n;                          /* as they are now, and as read */
    JSpotUse *use; int nuse;
} JSpotMis;
typedef struct { int to, spot, stage; } JSpotExit;  /* a mission that leads to another, at a place of its */
typedef struct { JSpotMis *mis; int nmis; JSpotExit *ex; int nex; } JSpots;

int  jspot_mission_add(JSpots *c, int no, int group, const uint8_t *b, size_t n);   /* the next mission: 0, -1 no memory */
int  jspot_exits(JSpots *c, const char *path);      /* any mission's file: where its exits lead (read apart: they're in other stages too) */
int  jspot_has(const JSpot *s, int end);            /* does it have p (0), to (1) */
float *jspot_at(JSpot *s, int end);
int  jspot_with(const JSpots *c, int m, int i, int end, int j);     /* is j on the same spot as i there: they go together */
int  jspot_use(const JSpots *c, int m, int i, int k, char *out, size_t n);  /* what the game uses it for, line k: 1, or 0 no more */
/* those of the spot moved there, or turned. One that skates to a place keeps facing it as it did */
void jspot_move(JSpots *c, int m, int i, int end, const float p[3]);
void jspot_put(JSpots *c, int m, int i, int end, const float p[3]);      /* it alone */
void jspot_turn(JSpots *c, int m, int i, float deg);
/* the missions with the same one: how many; how many have it as m does; all given m's */
int  jspot_alike(const JSpots *c, int m, int i);
int  jspot_same(const JSpots *c, int m, int i);
int  jspot_to_all(JSpots *c, int m, int i, int end);
void *jspot_state(const JSpots *c);                 /* all of them as they are, for jspot_set_state (malloc'd) */
void jspot_set_state(JSpots *c, const void *st);
int  jspot_write(const JSpots *c, int m, const uint8_t *was, size_t n, JMFile *f);  /* into its file; was: as it is now. 0, -1 not as read */
void jspot_free(JSpots *c);
