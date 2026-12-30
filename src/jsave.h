/* m70: the game's save, JSRFDATA.SAV: three slots, scrambled, with a signature. JSRF Rewired and the JSRF recomp sign with a key of zeros, as here;
 * a console's own key isn't known, so its saves can be read but not signed. */
#pragma once
#include <stddef.h>
#include <stdint.h>

enum { JV_DATA = 0x3508, JV_CHARS = 24, JV_CHAPTERS = 9, JV_TAGS = 80, JV_STAGES = 16, JV_TAPES = 13, JV_NONE = -1 };

typedef struct {
    uint8_t *file; size_t n;                    /* as read */
    int used[3], good[3];                       /* a slot has a game; its checksum is right */
    int ours;                                   /* signed with zeros */
    uint8_t slot[3][JV_DATA];                   /* unscrambled */
} JSave;

int      jv_read(const uint8_t *b, size_t n, JSave *s);         /* 0 read, -1 not one */
void     jv_free(JSave *s);
uint8_t *jv_write(const JSave *s);                              /* the file with its slots as they are now, n bytes, malloc'd */

/* one slot's data */
uint32_t jv_u32(const uint8_t *d, int at);
void     jv_put(uint8_t *d, int at, uint32_t v);
enum { JV_CHAPTER = 0, JV_MISSION = 4, JV_SPAWN = 8, JV_FRAMES = 12, JV_UNLOCKED = 16, JV_SONG = 0x29F4, JV_PICKED = 0x34A0, JV_CUSTOM = 0x34B4 };

int  jv_soul(const uint8_t *d, int soul);                       /* 0 to 139: size x 28 + which; collected */
void jv_set_soul(uint8_t *d, int soul, int has);                /* taken away, it lies on its street again */
int  jv_char(const uint8_t *d, int who);
void jv_set_char(uint8_t *d, int who, int has);                 /* whether the story still has them to join, too */
extern const char *const jv_chars[JV_CHARS];

int  jv_tape(const uint8_t *d, int tape);
void jv_set_tape(uint8_t *d, int tape, int has);                /* with its five street challenges */

/* a graffiti's marks: type as in the missions, 0 SS to 4 XL, 5 a graffiti stop */
int  jv_stage_index(int stage);                                 /* 11: Stg11's place in the save; -1 none */
int  jv_tag(const uint8_t *d, int index, int tag, int type);    /* sprayed whole */
void jv_set_tag(uint8_t *d, int index, int tag, int type, int on);
void jv_clear_tags(uint8_t *d, int index);                      /* the rivals' over there, too */

/* test runs: run 0 Jet Graffiti, 1 Jet Tech, 2 Jet Dash, 3 Jet Flag; the best five */
typedef struct { uint32_t score; int who, rank; } JScore;       /* frames, or Jet Tech's points; rank 0 to 5 */
int    jv_has_run(int index, int run);
JScore jv_score(const uint8_t *d, int index, int run, int row);
void   jv_set_score(uint8_t *d, int index, int run, int row, JScore v);
void   jv_sort_scores(uint8_t *d);

/* to the start of a chapter, as the game has it then: its Garage (chapter 5 has none: Shibuya Terminal), or the opening before it */
int  jv_has_opening(int chapter);
void jv_go(uint8_t *d, int chapter, int opening, int clear);    /* clear: the graffiti on every stage */
