/* m68: a character's stats: the block at the start of Media/Player/<Name>.bin. The game's numbers are speeds a frame, angles of
 * 65536 to a turn and tenths of a metre; here each has a name and a scale to a unit one can read. */
#pragma once
#include <stddef.h>
#include <stdint.h>

enum { JC_HEALTH, JC_SPEED, JC_JUMP, JC_DAMAGE,                      /* the short list */
       JC_MOVE, JC_AIR, JC_PIPE, JC_BODY, JC_POWER, JC_GROUPS };     /* Advanced; JC_POWER: moving with the invincible item */

typedef struct {
    uint16_t at;                    /* from the block's start */
    uint8_t isint, group;
    float scale;                    /* shown = the game's x scale */
    const char *unit, *name, *hint;
    float lo, hi, step;             /* as shown; what a file has beyond them is let be */
} JStat;

#define JC_BLOCK 0x1E0             /* as far as what is named here goes */

extern const char *const jc_groups[JC_GROUPS];
int          jc_count(void);
const JStat *jc_stat(int i);
long         jc_find(const uint8_t *b, size_t n);                    /* where the block is; -1 there's none */
float        jc_get(const uint8_t *block, const JStat *s);           /* as shown */
int          jc_same(float a, float b);                              /* alike to the two decimals they're shown with */
/* sets it, unless it's what it shows already; what orig (its block, or NULL) shows gives orig's own bytes. 1 changed */
int          jc_set(uint8_t *block, const uint8_t *orig, const JStat *s, float v);
