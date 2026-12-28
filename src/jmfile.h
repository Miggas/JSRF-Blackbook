/* m51: a mission's file (Mission/mssnNNNN.bin) being written, by each of what
 * can be edited in it in turn (its graffiti, its cans): what the file had when
 * it was read, and past it what there was no room for. That end is made again
 * at each save, so with nothing left to put there the file is as long as it was. */
#pragma once
#include <stddef.h>
#include <stdint.h>

typedef struct { uint8_t *b; size_t n, cap, size0; } JMFile;

int  jmf_open(JMFile *f, const uint8_t *was, size_t size0);      /* 0, -1 no memory */
uint32_t jmf_tail(JMFile *f, size_t n);          /* n bytes more, 0, at the end: where; 0 no memory. f->b may move */
void jmf_free(JMFile *f);

uint32_t jmf_u32(const uint8_t *b);
void jmf_w32(uint8_t *b, uint32_t v);
