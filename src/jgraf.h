/* m42: a stage's graffiti (the spots to spray): in its missions, not in the
 * stage. Media/Mission/mssnNNNN.bin has lists of them (block 2: an offset and
 * count each, of 12-byte entries: kind, id, where its record is) and
 * mssnNNNN.dat their paint, a mesh each on the wall. The missions of a stage
 * repeat the same ones, but for its test runs and versus modes, which have
 * sets of their own: here each is kept once, with the missions it's in.
 * m46: one moved (jgplace.h) is another JTag: its missions' entries say which
 * of the two they have, so undoing it, or saving it undone, gives the game's
 * own bytes again. m49: its size too: one with more marks than it had has
 * them at the end of its mission's file, which grows by them. m50: and new
 * ones, which are all there: their records, marks, and their list, longer. */
#pragma once
#include "jmfile.h"

typedef struct {
    float at[3];            /* the middle of its paint */
    float n[3];             /* the way it faces */
    float up[3];            /* its top, on the surface */
} JGSpot;

typedef struct {
    int id;                 /* its place in the save (-1: a test run's or versus mode's, not kept) */
    int type;               /* 0 SS, 1 S, 2 M, 3 L, 4 XL, 5 a graffiti stop */
    int marks;              /* how many sprays it takes */
    int dat;                /* its paint's number in the .dat */
    int set;                /* the set of missions it's in (JGraf.set) */
    float p[3];             /* where the game's arrow is */
    float *paint; int nv;   /* its paint in the world: triangles, 3 points each (nv 0: none read) */
    /* m46: all of its record that is a place in the world: see jgraf.c, `places` */
    float *geo; int ngeo;
    uint8_t has;            /* its other parts: 1 the outline, 2 the second box, 4 the matrix */
    float mat[16];          /* its paint's matrix (rows, the place in the last) */
    uint8_t cut;            /* m50: jg_place cut its paint from a wall */
    uint8_t moved;          /* since the files were read (jg_copy) */
    uint8_t *model; uint32_t nmodel;    /* m47: its paint's shape, as the .dat has it (after the matrix) */
    JGSpot spot; uint8_t placed; float found;   /* m47: where jg_place put it, how much of its size has paint there */
    float ss;               /* m49: an SS's height when it was given that size (0: as its paint shows) */
} JTag;

typedef struct {
    char file[24];
    int no, set;
    uint8_t *dat0; size_t ndat0;        /* m67: its .dat as read (NULL: not written yet) ... */
    uint32_t datsum, datnext;           /* ... and the sum of what's there now, and of what's being written */
    int npaint, addfiled;   /* m50: how many paints it was read with; whether its files have new ones */
    uint32_t lists; int nlist;
    struct JGList { uint32_t off; int first, n, now; uint32_t at, next; } *list;     /* its entries as read, how many it has now; m50: where it is
                             * now, where jg_write put it */
    struct JGEnt {
        uint8_t b[12];
        int tag;            /* in JGraf.tag (-1: not a graffiti): m46: another one once moved ... */
        int filed;          /* ... than the one its file has */
        uint8_t gone;       /* removed (m43: in this mission) */
        int tag0;           /* the one it was read as */
        int into;           /* m67: the list it was put in since, + 1 (0: where it was) */
        int list; uint8_t added;            /* m50: the list it's in as read; a new one: not among those read (at the end of ent) */
        uint32_t marks0; int nmarks0;       /* m49: where its marks were read, how many fit there */
    } *ent; int nent;
    int need;               /* its script waits for this many sprayed (0: none) ... */
    uint32_t spawned;       /* ... among these lists: those its script brings out (a bit each) */
    uint32_t locked;        /* m44: of these, the ones only shown: their paint stays, none can be sprayed (the fights and races) */
} JGMission;

typedef struct {
    JTag *tag; int ntag;
    JGMission *mis; int nmis;
    int *set; int nset;     /* each set's first mission */
} JGraf;

int  jg_mission_add(JGraf *g, const char *file, int no, const uint8_t *b, size_t n);   /* 0 read, -1 not one */
int  jg_paint_add(JGraf *g, int m, const uint8_t *b, size_t n);                         /* its .dat, for those not read yet: how many */
const char *jg_paint_file(const JGraf *g, int m, char *out, size_t n);                  /* m46: its .dat's name */
int  jg_paint_wanted(const JGraf *g, int m);        /* m46: whether mission m has any whose paint isn't read */
/* mission m: its number in JGraf.mis; -1: every mission */
int  jg_here(const JGraf *g, int m, int tag);       /* how many of them have it, wherever it is there */
int  jg_placed(const JGraf *g, int tag);            /* m46: how many have it just where this one is */
int  jg_was(const JGraf *g, int m, int tag);         /* m49: the one mission m had when it was read, or -1 */
int  jg_same(const JGraf *g, int a, int b);         /* m46: the same graffiti, moved or not, of any size */
/* m44: what mission m does with it: the file lists every graffiti of the stage, its script picks the lists it uses */
enum { JG_NOT, JG_UNUSED, JG_LOCKED, JG_SPRAY };    /* not in it; listed, never brought out; its paint shown; to be sprayed */
int  jg_use(const JGraf *g, int m, int tag);
int  jg_needed(const JGraf *g, int m, int tag);     /* the number of one that couldn't be played right without it, or -1 */
void jg_remove(JGraf *g, int m, int tag);
/* m46: moved: a second one like tag, its number (-1 no memory); then the missions given it. jg_drop_last takes back the
 * last made, once no mission has it */
int  jg_copy(JGraf *g, int tag);
void jg_drop_last(JGraf *g);
void jg_put(JGraf *g, int m, int tag);              /* mission m has it where tag is (the ones it was removed from stay without) */
int  jg_gone(const JGraf *g, int m);                /* how many were removed since they were read */
/* m50: a new graffiti of a size (0 to 4) for mission m, in the list it brings out to be sprayed that most missions do:
 * its number; -1 it brings out none, -2 no room in the save, -3 none there to go by, -4 no memory. It has no place yet: a
 * jg_copy of it does, for jg_place to put somewhere and jg_add to give the mission */
int  jg_new(JGraf *g, int m, int type, int *list);
int  jg_add(JGraf *g, int m, int list, int tag);    /* 0, -1 no memory or no such list */
int  jg_add_all(JGraf *g, int m, int tag);          /* to the missions of its set that don't have it, in mission m's list for it: how many */
int  jg_set_size(const JGraf *g, int tag);          /* how many missions its set has */
/* m67: whether mission m has it to be sprayed. Out of it: in a list it never brings out, as the game's own, or in none if it brings out all */
int  jg_can_have(const JGraf *g, int m);            /* whether anything is sprayed there */
int  jg_have(JGraf *g, int m, int tag, int on);     /* 0, -1 it can't */
int  jg_elsewhere(const JGraf *g, int m, int tag);  /* it isn't in m but in others of its set, just as this one: how many */
typedef struct { int tag, into; uint8_t gone; } JGWas;
JGWas *jg_state(const JGraf *g);                    /* what's removed and what's where, to be put back with jg_set_state (malloc'd) */
void jg_set_state(JGraf *g, const JGWas *st);
/* mission m's graffiti as they are now, into its file (jmfile.h); was: as it is now. Removed ones go after each list's end;
 * more marks than there were, and new ones, at the file's; the same ones back give the same file. 0, -1 not as read */
int  jg_write(JGraf *g, int m, const uint8_t *was, size_t n, JMFile *f);
void jg_paint_place(JTag *t);                       /* m47: t's paint in the world again, from its shape and matrix */
/* m46: the same for its .dat, which only the moved ones change (m47: a new file in *out, *outn, malloc'd: a paint cut
 * again is of another size); jg_moved: whether it may have any to write */
int  jg_moved(const JGraf *g, int m);
int  jg_write_paint(JGraf *g, int m, const uint8_t *b, size_t n, uint8_t **out, size_t *outn);
void jg_written(JGraf *g, int m);                   /* it was saved */
void jg_free(JGraf *g);
extern const char *const jg_type[6];
