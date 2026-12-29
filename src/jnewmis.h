/* m59: a mission's file (Mission/mssnNNNN.bin) made into another: for a new stage, emptied for a blank one, or with a
 * new way out. What's added goes at the file's end, as jmfile.h's; the script's commands that go by a list are moved
 * there with it. An exit names the next mission by its number (231), and only its
 * last two digits count: the chapter is always the one being played. */
#pragma once
#include "jmfile.h"

/* stage numbers the game can take and has none of: those whose place in its tables (Hud/CSpriteChild.cpp's StageIndex,
 * SaveData.cpp's by stage) is in them. The most like the game's first: read from Media/Stage, the others from its Custom */
#define JNM_STAGES 13
extern const uint8_t jnm_stages[JNM_STAGES];
int  jnm_in_custom(int stage);                  /* read from Media/Stage/Custom: the 40s, and those that end in 6 to 9 */

int  jnm_stage(const uint8_t *b, size_t n);     /* the stage it plays on (11), -1 not a mission */
int  jnm_can_empty(const uint8_t *b, size_t n); /* it has all an empty one needs: it starts a player the plain way, and an end */

/* its copy, for stage `stage` (11). The area's map isn't loaded with it: the game would look for the new stage's in it, past its
 * end, on the pause screen; without it, it draws none. 0, -1 */
int  jnm_copy(JMFile *f, const uint8_t *b, size_t n, int stage);
/* and emptied: nobody and nothing in it, but a way out to mission `back`, spawn `spawn`, with its spawns and camera; everybody starts
 * at `at`, or comes in from the way out, and falling below `under` puts them back at `at` */
typedef struct { float at[3], facing /* degrees */, line[12], in[3], to[3], out[3], under; uint8_t cam[204]; } JNMStart;
int  jnm_empty(JMFile *f, const JNMStart *st, int back, int spawn);

#define JNM_NO_PAINT 80         /* and its .dat, with none of the paint of the graffiti it had: as many bytes, the first four 0xFF, the rest 0 */

/* one more trigger line that leads to mission `to`, on another stage, spawn `spawn`. 0, -1 no memory or no room */
int  jnm_warp(JMFile *f, const float line[12], int to, int spawn);
/* its trigger line i, made to lead there and to do nothing else; one that leads somewhere has jexits.h for that */
int  jnm_line_out(JMFile *f, int i, int to, int spawn);

/* m62: a way out's own spawns, as the game's have: one to come in at, `in`, skating to `to`, and the place `out` you skate off
 * to on crossing line i (the script's command 74, with the first one's number noted on it: jexits.h); and the camera round it (jzone_camera's bytes),
 * its number noted there too. The first spawn's number; -1 */
#define JNM_PAIR 0x5A0000u
#define JNM_CAM  0x5B0000u
int  jnm_line_spawns(JMFile *f, int i, const float in[3], const float to[3], const float out[3], const uint8_t cam[204]);

/* and shut: it stays where it is and does nothing, and what only it led to is an exit no more */
int  jnm_line_shut(JMFile *f, int i);

int  jnm_leads_to(const uint8_t *b, size_t n, int no);  /* it has an exit to the mission with no's last two digits */
int  jnm_spawn(const uint8_t *b, size_t n, int k, float at[3]);     /* its spawn k: its kind (0 a place, 1 one to skate to, 2 both: on coming in), -1 none */
int  jnm_way_in(const uint8_t *b, size_t n);    /* the spawn to come in at, for want of a better: the first of kind 2, or 0 */
