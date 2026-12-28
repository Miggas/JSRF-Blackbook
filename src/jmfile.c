/* m51: a mission's file being written: see jmfile.h */
#include "jmfile.h"
#include <stdlib.h>
#include <string.h>

int jmf_open(JMFile *f, const uint8_t *was, size_t size0)
{
    memset(f, 0, sizeof *f);
    if (!(f->b = (uint8_t *)malloc(size0 + 1))) return -1;
    memcpy(f->b, was, size0);
    f->n = f->size0 = size0;
    f->cap = size0 + 1;
    return 0;
}

uint32_t jmf_tail(JMFile *f, size_t n)
{
    const size_t gap = f->n == f->size0 ? (16 - f->n % 16) % 16 : 0, to = f->n + gap + n;
    if (to > f->cap) {
        uint8_t *nb = (uint8_t *)realloc(f->b, 2 * to);
        if (!nb) return 0;
        f->b = nb;
        f->cap = 2 * to;
    }
    memset(f->b + f->n, 0, gap + n);
    f->n = to;
    return (uint32_t)(to - n);
}

void jmf_free(JMFile *f) { free(f->b); memset(f, 0, sizeof *f); }

uint32_t jmf_u32(const uint8_t *b) { return b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24; }
void jmf_w32(uint8_t *b, uint32_t v) { b[0] = (uint8_t)v; b[1] = (uint8_t)(v >> 8); b[2] = (uint8_t)(v >> 16); b[3] = (uint8_t)(v >> 24); }
