/* m70: what each stage has to spray and collect: see jsavestg.h */
#include <string.h>
#include "jsave.h"
#include "jsavestg.h"

int jvs_start(JVStage *st)
{
    static const signed char stage[JVS_MAX] = { 10, 11, 12, 13, 20, 21, 22, 23, 24, 30, 31, 32, 33, 34, 0 };
    int i, tape = 0;
    for (i = 0; i < JVS_MAX; i++) {
        memset(&st[i], 0, sizeof st[i]);
        memset(st[i].type, -1, sizeof st[i].type);
        st[i].stage = stage[i];
        st[i].index = jv_stage_index(stage[i]);
        st[i].tape = stage[i] == 0 || stage[i] == 32 ? -1 : tape++;
    }
    return JVS_MAX;
}

/* a block of the mission: count things of size bytes; NULL when it goes past the end */
static const uint8_t *block(const uint8_t *b, size_t n, size_t head, size_t size, uint32_t *count)
{
    const uint32_t at = jv_u32(b, (int)head);
    *count = jv_u32(b, (int)head + 4);
    if (at > n || *count > (n - at) / size) *count = 0;
    return *count ? b + at : b;
}

/* a graffiti list is only used when a command (132) puts it out */
static int put_out(const uint8_t *b, size_t n, uint32_t list)
{
    size_t head;
    for (head = 0x174; head <= 0x18C; head += 8) {
        uint32_t i, c;
        const uint8_t *p = block(b, n, head, 0x54, &c);
        for (i = 0; i < c; i++, p += 0x54) if (jv_u32(p, 16) == 132 && jv_u32(p, 20) == list) return 1;
    }
    return 0;
}

void jvs_mission(JVStage *st, int nst, const uint8_t *b, size_t n)
{
    uint32_t i, k, c, m;
    const uint8_t *p;
    int stage;
    if (n < 0x220) return;
    stage = (b[2] | b[3] << 8) * 10 + (b[0] | b[1] << 8);
    for (; nst && st->stage != stage; nst--) st++;
    if (!nst) return;
    p = block(b, n, 0x44, 8, &c);
    for (i = 0; i < c; i++) {
        const uint8_t *e = block(b, n, (size_t)(p - b) + 8 * i, 12, &m);
        if (!m || !put_out(b, n, i)) continue;
        for (k = 0; k < m; k++, e += 12) {
            const uint32_t id = jv_u32(e, 4), at = jv_u32(e, 8);
            if (!jv_u32(e, 0) && id < JV_TAGS && n >= 0xB8 && at <= n - 0xB8 && jv_u32(b + at, 0xA4) < 6) st->type[id] = (signed char)jv_u32(b + at, 0xA4);
        }
    }
    p = block(b, n, 0xAC, 48, &c);
    for (i = 0; i < c; i++, p += 48) {
        const uint32_t id = jv_u32(p, 12);
        for (k = 0; (int)k < st->nsoul && st->soul[k] != (int)id; k++) ;
        if (id < 140 && (int)k == st->nsoul && st->nsoul < 32) st->soul[st->nsoul++] = (int)id;
    }
}

int jvs_tags(const JVStage *s, const uint8_t *slot, int *all)
{
    int k, n = 0;
    *all = 0;
    for (k = 0; k < JV_TAGS; k++) if (s->type[k] >= 0 && s->type[k] < 5) { ++*all; n += jv_tag(slot, s->index, k, s->type[k]); }
    return n;
}

void jvs_set_tags(const JVStage *s, uint8_t *slot, int on)
{
    int k;
    if (!on) { jv_clear_tags(slot, s->index); return; }
    for (k = 0; k < JV_TAGS; k++) if (s->type[k] >= 0 && s->type[k] < 5 && !jv_tag(slot, s->index, k, s->type[k])) jv_set_tag(slot, s->index, k, s->type[k], 1);
}

int  jvs_souls(const JVStage *s, const uint8_t *slot) { int k, n = 0; for (k = 0; k < s->nsoul; k++) n += jv_soul(slot, s->soul[k]); return n; }
void jvs_set_souls(const JVStage *s, uint8_t *slot, int has) { int k; for (k = 0; k < s->nsoul; k++) jv_set_soul(slot, s->soul[k], has); }
