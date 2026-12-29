/* m59: where a mission's ways out lead (block 44, 68 bytes each: how, the next mission's number, the spawn there), to
 * be changed. The script has them by their numbers: a trigger line's listener sets a flag, and a command that waits
 * for it leaves by one. New lines are jnewmis.h's. */
#pragma once
#include "jmfile.h"

typedef struct { int32_t how, to, spawn; } JXExit;      /* 251 to 253 lead to a mission */
typedef struct { uint8_t line; int8_t exit; } JXUse;    /* a trigger line leaves by an exit */
typedef struct { uint8_t line; int16_t in, out, cam; } JXPair;       /* m62: a line you skate off by: to spawn `out`; for a way out made here, `in` the one to come in at and its camera's number, else -1 */
typedef struct { uint32_t off; int n; JXExit *e; JXUse *use; int nuse; JXPair *pair; int npair; } JXMis;
typedef struct { JXMis *mis; int nmis; } JExits;

int  jexit_mission_add(JExits *c, const uint8_t *b, size_t n);      /* the next mission: 0, -1 no memory. One without any is added too */
void jexit_free(JExits *c);
int  jexit_of(const JExits *c, int m, int line, int k);             /* the k-th exit line `line` leaves by to a mission; -1 no more */
const JXPair *jexit_pair(const JExits *c, int m, int line);          /* NULL: crossing it only leaves */
int  jexit_lines(const JExits *c, int m, int e);                    /* how many lines leave by it */
void jexit_set(JExits *c, int m, int e, int to, int spawn, int other_stage);
void *jexit_state(const JExits *c);                                 /* all as they are, for jexit_set_state (malloc'd) */
void jexit_set_state(JExits *c, const void *st);
int  jexit_write(const JExits *c, int m, const uint8_t *was, size_t n, JMFile *f);  /* into its file; was: as it is now. 0, -1 not as read */
