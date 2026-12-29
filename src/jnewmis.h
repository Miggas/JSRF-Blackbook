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
/* and emptied: nobody and nothing in it, everybody starts at `at` facing north, below the floor (y -400) is a fall-out
 * back there, and one trigger line, at `line` (four corners), leads to mission `back`, spawn `spawn` */
int  jnm_empty(JMFile *f, const float at[3], const float line[12], int back, int spawn);

#define JNM_NO_PAINT 80         /* and its .dat, with none of the paint of the graffiti it had: as many bytes, the first four 0xFF, the rest 0 */

/* one more trigger line that leads to mission `to`, on another stage, spawn `spawn`. 0, -1 no memory or no room */
int  jnm_warp(JMFile *f, const float line[12], int to, int spawn);
/* its trigger line i, made to lead there and to do nothing else; one that leads somewhere has jexits.h for that */
int  jnm_line_out(JMFile *f, int i, int to, int spawn);

/* and shut: it stays where it is and does nothing, and what only it led to is an exit no more */
int  jnm_line_shut(JMFile *f, int i);

int  jnm_leads_to(const uint8_t *b, size_t n, int no);  /* it has an exit to the mission with no's last two digits */
int  jnm_spawn(const uint8_t *b, size_t n, int k, float at[3]);     /* its spawn k: its kind (0 a place, 1 one to skate to, 2 both: on coming in), -1 none */
int  jnm_way_in(const uint8_t *b, size_t n);    /* the spawn to come in at, for want of a better: the first of kind 2, or 0 */
