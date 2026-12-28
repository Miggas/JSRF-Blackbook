/* m54: a stage's graffiti souls, mission by mission, to be moved. The .bin's
 * block 15 has them, 48 bytes each: its place, its number (which graffiti it
 * gives: the size x 28 + which), and the camera's two places when it appears
 * (it goes from the first to the second, looking at the soul). The game knows
 * each stage's numbers and the script goes by a soul's place in the list, so
 * none are added, removed or given another. */
#pragma once
#include "jmfile.h"
#include "jstage.h"

typedef struct { float p[3], cam[2][3]; int id; } JSl;
typedef struct { uint32_t off; JSl *s; int n; } JSMis;
typedef struct { JSMis *mis; int nmis; } JSouls;

int  jsoul_mission_add(JSouls *c, const uint8_t *b, size_t n);      /* the next mission: 0, -1 no memory. One without souls is added too */
void jsoul_name(int id, char *out, size_t n);       /* the graffiti it gives, as the Graffiti tab has it: "XL #10" */
/* the missions that have m's soul i too: how many; how many have it in the same place; all given m's */
int  jsoul_alike(const JSouls *c, int m, int i);
int  jsoul_same(const JSouls *c, int m, int i);
int  jsoul_to_all(JSouls *c, int m, int i);
/* s put at p, its camera as `from` had it if nothing is in the way there, else turned, else nearer too: 0, or -1 no clear view (as from's) */
int  jsoul_place(JSl *s, const JSl *from, const float p[3], const JStage *st);
void jsoul_turn(JSl *s, float deg);                 /* its camera, round it */
void jsoul_aim(JSl *s, const float end[3]);          /* m55: where its camera stops; where it starts turns with it, as far from the soul as it was */
void jsoul_start(JSl *s, float far);                /* how far along the ground it starts */
int  jsoul_seen(const JSl *s, const JStage *st);    /* nothing between it and its camera */
void *jsoul_state(const JSouls *c);                 /* all of them as they are, for jsoul_set_state (malloc'd) */
void jsoul_set_state(JSouls *c, const void *st);
int  jsoul_write(const JSouls *c, int m, const uint8_t *was, size_t n, JMFile *f);  /* into its file; was: as it is now. 0, -1 not as read */
void jsoul_free(JSouls *c);
