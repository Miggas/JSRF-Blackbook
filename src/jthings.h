/* m57: the rest of what a mission places on its stage, to be edited: its exits
 * and other lines that do something when crossed (block 6), the areas that put
 * you back when you fall out (block 24's), the parked cars (block 12) and the
 * crowd (block 13). Each is some points and, for a car or somebody, a record.
 *
 * The script goes by an exit's number, so none are added or removed. The others
 * are lists that can be of any length.
 *
 * A mission's things are a set that's shared until it's changed: an undo keeps
 * the sets as they were, not copies of all. */
#pragma once
#include "jmfile.h"

enum { JT_EXIT, JT_FALL, JT_CAR, JT_WALKER, JT_KINDS };

typedef struct {
    int kind, list;         /* its list: an area's is the number of the fall-out point that has it */
    int id;                 /* its number in the list as read; a new one's is over JT_NEW */
    int at, n;              /* its points in the set's, how many: four corners, a car's place, somebody's path */
    uint8_t rec[48];        /* a car's record, or somebody's (20) */
} JThing;
#define JT_NEW 1000000

typedef struct { int ref; JThing *t; int n; float *p; int np, cap; } JTSet;

typedef struct { uint32_t off, at, next; int n0, now, nnext, end; } JTList;  /* where it was read, how many fit there (and one that ends it); where it is, how many it has; where jthing_write put it */
typedef struct { int spot, what, a; } JTUse;
typedef struct {
    int no, group;                      /* its number; missions that may have the same: story, test runs ... */
    int set[JT_KINDS];                  /* the first mission alike */
    uint32_t table[JT_KINDS];
    JTList *list[JT_KINDS]; int nlist[JT_KINDS];
    uint32_t out[JT_KINDS];             /* the lists its script puts out (a bit each) */
    uint32_t *path; int npath;          /* where each walker's points were read: by list, then number */
    JTSet *now, *was;
    JTUse *use; int nuse;
    int cars;                           /* m59: the parked cars' file it loads: 0 the first; -1 none */
} JTMis;
typedef struct { JTMis *mis; int nmis; int next; int *stage; int nstage; } JThings;     /* stage: number, stage of every mission */

int  jthing_mission_add(JThings *c, int no, int group, const uint8_t *b, size_t n);     /* the next mission: 0, -1 no memory */
void jthing_stage(JThings *c, int no, int stage);       /* any mission's stage (11), for where an exit leads */
void jthing_free(JThings *c);

int  jthing_count(const JThings *c, int m, int kind);
float *jthing_points(const JThings *c, int m, int i);   /* only to be read: a change goes through those below */
void jthing_middle(const JThings *c, int m, int i, float out[3]);
int  jthing_exit_use(const JThings *c, int m, int i, int k, char *out, size_t n);       /* what crossing it does, line k: 1, or 0 no more */
void jthing_exit_way(const JThings *c, int m, int i, float out[3]);     /* the way it has to be crossed */

/* the changes. pt: one point, or -1 all. They return 0, or -1 no memory */
int  jthing_move(JThings *c, int m, int i, int pt, const float d[3]);
int  jthing_turn(JThings *c, int m, int i, float deg);
int  jthing_size(JThings *c, int m, int i, int side, float len);        /* an area's sides: 0 its first, 1 the other */
float jthing_side(const JThings *c, int m, int i, int side);
float jthing_dir(const JThings *c, int m, int i);       /* the way it faces, in degrees (a car, somebody) */
int  jthing_slope(JThings *c, int m, int i, const float up[3]);         /* a car on ground of that normal */
int  jthing_type(const JThings *c, int m, int i, int which);            /* a car's model (0); who somebody is (0), what they do (1) */
int  jthing_car_file(const JThings *c, int m, int i);       /* which file its model is in: 0 the one for all */
int  jthing_set_type(JThings *c, int m, int i, int which, int v);
int  jthing_copy(JThings *c, int m, int i);             /* another like it, in the same list: its number, -1 */
int  jthing_make(JThings *c, int m, int kind, const float p[3]);        /* a new car or somebody: its number; -1 none can be, no list is put out */
int  jthing_del(JThings *c, int m, int i);
int  jthing_point_add(JThings *c, int m, int i, int pt);                /* one more on somebody's path, after pt: its number, -1 */
int  jthing_point_del(JThings *c, int m, int i, int pt);

/* the missions with the same of a kind: how many; how many have them as m does; all given m's */
int  jthing_alike(const JThings *c, int m, int kind);
int  jthing_same(const JThings *c, int m, int kind);
int  jthing_to_all(JThings *c, int m, int kind);

void *jthing_state(JThings *c);                         /* all as they are, for jthing_set_state */
void jthing_set_state(JThings *c, const void *st);
void jthing_state_free(void *st);

int  jthing_write(JThings *c, int m, const uint8_t *was, size_t n, JMFile *f);  /* into its file; was: as it is now. 0, -1 not as read */
void jthing_written(JThings *c, int m);
