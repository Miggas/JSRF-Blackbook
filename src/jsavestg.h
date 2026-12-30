/* m70: what each stage has to spray and collect, for the save: read from the story's missions, so what was added here counts too. */
#pragma once
#include <stddef.h>
#include <stdint.h>

typedef struct {
    int stage, index, tape;                     /* 11: Stg11; its place in the save; its mystery tape, -1 none */
    signed char type[80];                       /* each graffiti's: 0 SS to 4 XL, 5 a graffiti stop; -1 there's none */
    int soul[32], nsoul;
} JVStage;

enum { JVS_MAX = 15 };
int  jvs_start(JVStage *st);                    /* the game's stages, with nothing in them yet; how many */
void jvs_mission(JVStage *st, int n, const uint8_t *b, size_t size);     /* one more of the story's missions: its .bin */
/* sprayed of how many (graffiti stops not counted), and all of it done or undone */
int  jvs_tags(const JVStage *s, const uint8_t *slot, int *all);
void jvs_set_tags(const JVStage *s, uint8_t *slot, int on);
int  jvs_souls(const JVStage *s, const uint8_t *slot);
void jvs_set_souls(const JVStage *s, uint8_t *slot, int has);
