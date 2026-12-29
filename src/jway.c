/* m62: where a way out's own spawns and camera go: see jway.h */
#include "jway.h"
#include "jgmarks.h"
#include "jgraf.h"
#include <math.h>
#include <string.h>

/* a wall between two places, at the height of a chest: how far there (len when none) */
float jway_clear(const JStage *st, int (*gone)(int), const float p[3], const float d[3], float len)
{
    int i, k;
    for (i = 0; i < st->nct; i++) {
        const float *v[3];
        float e1[3], e2[3], q[3], tv[3], n[3], det, x, y, t;
        for (k = 0; k < 3; k++) v[k] = st->cp + (size_t)st->cix[3 * i + k] * 3;
        for (k = 0; k < 3; k++) { e1[k] = v[1][k] - v[0][k]; e2[k] = v[2][k] - v[0][k]; tv[k] = p[k] + (k == 1 ? 12.0f : 0) - v[0][k]; }
        n[0] = e1[1] * e2[2] - e1[2] * e2[1]; n[1] = e1[2] * e2[0] - e1[0] * e2[2]; n[2] = e1[0] * e2[1] - e1[1] * e2[0];
        if (fabsf(n[1]) > 0.7f * sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]) || (gone && gone(i))) continue;
        det = d[0] * n[0] + d[1] * n[1] + d[2] * n[2];
        if (fabsf(det) < 1e-6f) continue;
        t = -(tv[0] * n[0] + tv[1] * n[1] + tv[2] * n[2]) / det;
        if (t < 0 || t >= len) continue;
        for (k = 0; k < 3; k++) q[k] = tv[k] + d[k] * t;
        det = n[0] * n[0] + n[1] * n[1] + n[2] * n[2];
#define WAY_IN(a, b) (((a)[1] * (b)[2] - (a)[2] * (b)[1]) * n[0] + ((a)[2] * (b)[0] - (a)[0] * (b)[2]) * n[1] + ((a)[0] * (b)[1] - (a)[1] * (b)[0]) * n[2])
        x = WAY_IN(q, e2) / det; y = WAY_IN(e1, q) / det;
#undef WAY_IN
        if (x >= 0 && y >= 0 && x + y <= 1) len = t;
    }
    return len;
}

/* along the ground from p, up to len: short of a wall, and of where there's no ground */
void jway_along(const JStage *st, int (*gone)(int), const float p[3], const float d[3], float len, float out[3])
{
    const float clear = jway_clear(st, gone, p, d, len + 12);
    float s, y;
    len = fminf(len, fmaxf(clear - 12, 0));
    memcpy(out, p, 12);
    for (s = 0; s < len; ) {
        const float step = fminf(10, len - s);
        const float at[3] = { out[0] + d[0] * step, out[1] + 12, out[2] + d[2] * step };
        if (jg_ground(st, at, 40, &y)) break;
        out[0] = at[0]; out[1] = y; out[2] = at[2];
        s += step;
    }
}

/* where the spawns of a line go (its corners, the way it's crossed): to come in at, to skate to from there, to skate off to; then its middle, on
 * the ground. And its camera. As the game's are, about: 15 from it, then 160, and 156 past it; the camera 242 before it, 30 up */
void jway_places(const JStage *st, int (*gone)(int), const float c[12], const float way[3], float at[4][3], JZBox *cam)
{
    const float l = hypotf(way[0], way[2]), in[3] = { l > 0 ? -way[0] / l : 0, 0, l > 0 ? -way[2] / l : 1 }, off[3] = { -in[0], 0, -in[2] };
    float m[3], y, far;
    int k;
    for (k = 0; k < 3; k++) m[k] = (c[k] + c[3 + k] + c[6 + k] + c[9 + k]) / 4;
    m[1] = fminf(fminf(c[1], c[4]), fminf(c[7], c[10])) + 12;
    if (jg_ground(st, m, 80, &y)) { float hi[3] = { m[0], fmaxf(fmaxf(c[1], c[4]), fmaxf(c[7], c[10])), m[2] }; y = jg_ground(st, hi, hi[1] - m[1] + 80, &y) ? m[1] - 12 : y; }
    m[1] = y;
    jway_along(st, gone, m, in, 15, at[0]);
    far = fminf(242, fmaxf(jway_clear(st, gone, m, in, 254) - 12, 5));
    jway_along(st, gone, at[0], in, fminf(160, fmaxf(far - 65, 20)), at[1]);     /* not under the camera */
    jway_along(st, gone, m, off, 156, at[2]);
    for (k = 0; k < 3; k += 2) {                /* no room: still two places, for the way to be known */
        if (hypotf(at[1][0] - at[0][0], at[1][2] - at[0][2]) < 5) { at[1][0] = at[0][0] + in[0] * 5; at[1][2] = at[0][2] + in[2] * 5; }
        if (hypotf(at[2][0] - m[0], at[2][2] - m[2]) < 5) { at[2][0] = m[0] + off[0] * 5; at[2][2] = m[2] + off[2] * 5; }
    }
    memcpy(at[3], m, 12);
    {
        const float past = hypotf(at[2][0] - m[0], at[2][2] - m[2]);
        const float eye[3] = { m[0] + in[0] * far, m[1] + (far < 200 ? 50.0f : 30.0f), m[2] + in[2] * far };       /* near: over them */
        float wide = 0;
        for (k = 3; k < 12; k += 3) wide = fmaxf(wide, hypotf(c[k] - c[0], c[k + 2] - c[2]));
        jzone_exit(cam, m, off, wide, past, eye);
    }
}
