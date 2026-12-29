/* m58: a mission's areas that are boxes the player walks into: those with the
 * name of the place an exit leads to on a big sign (block 18, 160 bytes each)
 * and those with a camera of their own (block 20, 204). A box is six planes, a
 * point and the way out of each, always in the order of its three ways: a side
 * and three after it the one across.
 *
 * A sign's arrow turns to a point. A camera only has where it is: the game has
 * it look at the player, 14 over their feet.
 *
 * The script goes by their numbers, so none are removed, or added but at the end (jnewmis.h). */
#pragma once
#include "jmfile.h"

enum { JZ_NAME, JZ_CAMERA, JZ_KINDS };
enum { JZ_STANDS, JZ_SLIDES, JZ_FOLLOWS, JZ_GLIDES, JZ_HOWS };   /* a camera: at its place; on a plane, across from the player; as far from the player; to its place in some time */

#define JZ_HEAD 14.0f       /* what a camera looks at, over the player's feet */
#define JZ_BACK 23          /* from this sign on: the one without an arrow */

typedef struct {
    float p[6][3], n[6][3]; /* the box */
    float at[3];            /* where the arrow turns to; where the camera is, or how far from the player */
    float plane[7];         /* a camera that slides: a point, how far along the way, the way */
    float secs;             /* one that glides; 0 is as 1 */
    int32_t what;           /* the sign; how the camera goes (JZ_STANDS ...) */
} JZBox;
typedef struct { int kind, used; JZBox b, was; } JZone;     /* used: the mission's script puts it out; was: as read */
typedef struct { uint32_t off[JZ_KINDS]; int cnt[JZ_KINDS]; JZone *z; int n; } JZMis;       /* the names first */
typedef struct { JZMis *mis; int nmis; } JZones;

int  jzone_mission_add(JZones *c, const uint8_t *b, size_t n);      /* the next mission: 0, -1 no memory. One without any is added too */
void jzone_free(JZones *c);
int  jzone_count(const JZones *c, int m, int kind);                 /* those it puts out */
int  jzone_sign_stage(int sign);                    /* the stage a sign has the name of (11), 0 the Garage, -1 not known */

/* the box */
void jzone_middle(const JZBox *b, float out[3]);
void jzone_corners(const JZBox *b, float out[8][3]);    /* by which side of each of its ways they're on (bits) */
int  jzone_up(const JZBox *b);                      /* which of its ways is up */
float jzone_side(const JZBox *b, int way);
float jzone_dir(const JZBox *b);                    /* the way its first level side faces, in degrees */
void jzone_move(JZBox *b, const float d[3]);        /* the box alone */
void jzone_turn(JZBox *b, float deg);               /* the box alone, round its middle */
void jzone_size(JZBox *b, int way, float len);      /* from its middle; upwards, from its bottom */

/* its camera, with the player's feet at `feet` */
void jzone_cam(const JZBox *b, const float feet[3], float out[3]);
void jzone_cam_put(JZBox *b, const float feet[3], const float p[3]);    /* there; one that slides: on a plane there, facing the player */
void jzone_cam_how(JZBox *b, const float feet[3], int how);             /* goes another way, from where it is */
void jzone_cam_turn(JZBox *b, const float mid[3], float deg);           /* round there */
void jzone_along(JZone *z, const float d[3]);       /* what goes with the box: its camera, or the point its arrow turns to */
void jzone_along_turn(JZone *z, const float mid[3], float deg);

/* the missions with the same one as m's i when they were read: how many; how many are still as it is; all given it */
int  jzone_alike(const JZones *c, int m, int i);
int  jzone_same(const JZones *c, int m, int i);
int  jzone_to_all(JZones *c, int m, int i);

void *jzone_state(const JZones *c);                 /* all as they are, for jzone_set_state (malloc'd) */
void jzone_set_state(JZones *c, const void *st);
/* m62: the box and camera of a way out, as the game's are: from the middle of its line on the ground, the way it's crossed (level, 1 long), how
 * wide it is, how far past it you go; the camera stands at `cam` */
void jzone_exit(JZBox *b, const float mid[3], const float way[3], float wide, float past, const float cam[3]);
void jzone_camera(uint8_t out[204], const JZBox *b);        /* as it is in a file */
int  jzone_write(const JZones *c, int m, const uint8_t *was, size_t n, JMFile *f);  /* into its file; was: as it is now. 0, -1 not as read */
