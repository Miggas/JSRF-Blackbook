/* m51: a stage's spray cans, mission by mission, to be edited. The .bin's block
 * 10 has lists of them (an offset and count each), of 16 bytes: a place, a type.
 * The script puts a list out with command 94. The missions of a stage have the
 * same ones, but for its versus modes. */
#pragma once
#include "jmfile.h"

enum { JC_YELLOW, JC_BLUE, JC_RED, JC_RED2, JC_GREEN, JC_ITEM };   /* 1 can, 5 cans, health (both), nothing, a versus mode's item */

typedef struct { float p[3]; int type, list; } JCan;

typedef struct {
    int kind;               /* missions that may have the same: story, test runs ... */
    int set;                /* the first mission alike */
    uint32_t lists; int nlist;
    struct JCList { uint32_t off, at, next; int n0, now, nnext; } *list;    /* where it was read and how many fit there; where it is, how many it has; where jcan_write put it */
    uint32_t spawned;       /* the lists its script puts out (a bit each) */
    JCan *can; int n;       /* as they are now, each list's in order */
    JCan *was; int nwas;    /* as read */
} JCMission;

typedef struct { JCMission *mis; int nmis; } JCans;

int  jcan_mission_add(JCans *c, int kind, const uint8_t *b, size_t n);    /* the next mission: 0, -1 no memory. One without cans is added too */
int  jcan_list(const JCans *c, int m);                /* the list new ones go in: the longest it puts out; -1 none */
int  jcan_add(JCans *c, int m, int list, const float p[3], int type);     /* its number, -1 no memory */
void jcan_del(JCans *c, int m, int i);
/* the missions alike (of a kind, their lists mostly the same when they were read): how many; how many have just m's cans; m's given to all */
int  jcan_alike(const JCans *c, int m);
int  jcan_same(const JCans *c, int m);
int  jcan_to_all(JCans *c, int m);
void *jcan_state(const JCans *c);                     /* all of them as they are, for jcan_set_state (malloc'd) */
void jcan_set_state(JCans *c, const void *st);
int  jcan_write(JCans *c, int m, const uint8_t *was, size_t n, JMFile *f);    /* into its file; was: as it is now. 0, -1 not as read */
void jcan_written(JCans *c, int m);
void jcan_free(JCans *c);
const char *jcan_name(int type);
