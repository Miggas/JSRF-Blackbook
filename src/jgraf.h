/* m42: a stage's graffiti (the spots to spray): in its missions, not in the
 * stage. Media/Mission/mssnNNNN.bin has lists of them (block 2: an offset and
 * count each, of 12-byte entries: kind, id, where its record is) and
 * mssnNNNN.dat their paint, a mesh each on the wall. The missions of a stage
 * repeat the same ones, but for its test runs and versus modes, which have
 * sets of their own: here each is kept once, with the missions it's in. */
#pragma once
#include <stddef.h>
#include <stdint.h>

typedef struct {
    int id;                 /* its place in the save (-1: a test run's or versus mode's, not kept) */
    int type;               /* 0 SS, 1 S, 2 M, 3 L, 4 XL, 5 a graffiti stop */
    int marks;              /* how many sprays it takes */
    int dat;                /* its paint's number in the .dat */
    int set;                /* the set of missions it's in (JGraf.set) */
    float p[3];             /* where the game's arrow is */
    int v0, nv;             /* its paint: triangles, 3 points each, in JGraf.paint (nv 0: none read) */
} JTag;

typedef struct {
    char file[24];
    int no, set;
    uint32_t lists; int nlist;
    struct JGList { uint32_t off; int first, n, now; } *list;    /* its entries as read, and how many it has now */
    struct JGEnt { uint8_t b[12]; int tag; uint8_t gone; } *ent; int nent;    /* tag: in JGraf.tag (-1: not a graffiti); gone: removed (m43: in this mission) */
    int need;               /* its script waits for this many sprayed (0: none) ... */
    uint32_t spawned;       /* ... among these lists: those its script brings out (a bit each) */
    uint32_t locked;        /* m44: of these, the ones only shown: their paint stays, none can be sprayed (the fights and races) */
} JGMission;

typedef struct {
    JTag *tag; int ntag;
    JGMission *mis; int nmis;
    int *set; int nset;     /* each set's first mission */
    float *paint; int npaint;
} JGraf;

int  jg_mission_add(JGraf *g, const char *file, int no, const uint8_t *b, size_t n);   /* 0 read, -1 not one */
int  jg_paint_add(JGraf *g, int set, const uint8_t *b, size_t n);                       /* its .dat: how many read */
/* mission m: its number in JGraf.mis; -1: every mission */
int  jg_here(const JGraf *g, int m, int tag);       /* how many of them have it */
/* m44: what mission m does with it: the file lists every graffiti of the stage, its script picks the lists it uses */
enum { JG_NOT, JG_UNUSED, JG_LOCKED, JG_SPRAY };    /* not in it; listed, never brought out; its paint shown; to be sprayed */
int  jg_use(const JGraf *g, int m, int tag);
int  jg_needed(const JGraf *g, int m, int tag);     /* the number of one that couldn't be played right without it, or -1 */
void jg_remove(JGraf *g, int m, int tag);
int  jg_gone(const JGraf *g, int m);                /* how many were removed since they were read */
uint8_t *jg_state(const JGraf *g);                  /* what's removed where, to be put back with jg_set_state (malloc'd) */
void jg_set_state(JGraf *g, const uint8_t *st);
/* mission m's file (b, n) with the lists as they are now: removed ones after each list's end, so the
 * file keeps its size and the same ones back give the same file. 1 changed, 0 the same, -1 not as read */
int  jg_write(const JGraf *g, int m, uint8_t *b, size_t n);
void jg_written(JGraf *g, int m);                   /* it was saved */
void jg_free(JGraf *g);
extern const char *const jg_type[6];
