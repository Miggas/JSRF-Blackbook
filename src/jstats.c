/* m68: a character's stats: see jstats.h */
#include <math.h>
#include <string.h>
#include "jstats.h"

#define KMH 21.6f               /* a speed of 1 is 0.1 m a frame, 60 a second */
#define DEG (360.0f / 65536.0f)

const char *const jc_groups[JC_GROUPS] = {
    "Health and cans", "Speed", "Jumping, turning and rails", "Damage taken",
    "Slopes and turning", "In the air and falling", "Half-pipes", "Walls and size", "With the invincible item" };

/* what's in both blocks of moving: the normal one, and the invincible item's 0x98 further on */
#define MOVE(at, isint, group, scale, unit, name, hint, lo, hi, step) \
    { at, isint, group, scale, unit, name, hint, lo, hi, step }, { at + 0x98, isint, JC_POWER, scale, unit, name, hint, lo, hi, step }

static const JStat S[] = {
    { 0x00, 1, JC_HEALTH, 1, "", "Stamina", "Health when full.", 1, 999, 5 },
    { 0x0C, 1, JC_HEALTH, 1, "", "Most cans", "How many spray cans they can carry.", 1, 99, 1 },
    { 0x4C, 1, JC_HEALTH, 1, "cans", "Boost dash costs", "", 0, 99, 1 },
    { 0x10, 0, JC_HEALTH, 1, "s", "Time between sprays", "Lower sprays faster.", 0.02f, 5, 0.01f },
    { 0x1DC, 0, JC_HEALTH, 1, "", "Graffiti stamina", "How much spray it takes to beat them, when their back is the target.", 0.1f, 100, 0.5f },
    { 0x20, 1, JC_HEALTH, 1, "", "Tired below", "With less stamina than this they move as if tired.", 0, 999, 1 },

    MOVE(0xB0, 0, JC_SPEED, KMH, "km/h", "Skating speed", "On level ground.", 1, 500, 1),
    MOVE(0xB8, 0, JC_SPEED, KMH, "km/h", "Top speed", "Without a boost, downhill too. Higher makes speeding up slower.", 1, 500, 1),
    MOVE(0xAC, 0, JC_SPEED, KMH, "km/h", "Boost dash speed", "", 1, 500, 1),
    MOVE(0xB4, 0, JC_SPEED, KMH, "", "Acceleration", "Higher speeds up, and slows down, faster.", 0.05f, 100, 0.1f),
    { 0x64, 0, JC_SPEED, 1, "x", "Speed onto a rail or wall", "Their speed is multiplied by this as a grind or wallride starts.", 0.1f, 10, 0.05f },
    { 0x54, 0, JC_SPEED, KMH, "km/h", "Speed with police on them", "While they hang on.", 1, 500, 1 },

    /* the jump itself is a curve in the program (g_jumpCurvePoints, 2 m high), stretched over the time below; 0x5C, 20 in the game's
     * files, only sets the drop once it's over, or off an edge: over 0x60's frames less 0x78's share */
    { 0x5C, 0, JC_JUMP, 5, "%", "Fall strength", "How hard they drop after a jump or off an edge.", 5, 1000, 5 },
    { 0x60, 1, JC_JUMP, 1 / 60.0f, "s", "Jump time", "Up and down, always 2 m high. Longer falls softer too. A trick jump lasts as its trick does.", 0.2f, 10, 0.05f },
    MOVE(0x108, 0, JC_JUMP, 1, "", "Turning when slow", "Added to the turning at top speed, the more the slower they go.", 0, 10, 0.05f),
    MOVE(0x104, 0, JC_JUMP, 1, "", "Turning at top speed", "", 0, 10, 0.05f),
    MOVE(0x128, 1, JC_JUMP, DEG * 60, "deg/s", "Turning in the air", "", 0, 720, 1),
    MOVE(0x13C, 0, JC_JUMP, 0.1f, "m", "Rail reach", "How near a rail has to be for them to land on it.", 0.05f, 10, 0.05f),

    { 0x24, 1, JC_DAMAGE, 1, "", "Hit or rammed", "By most enemies and rivals.", 0, 999, 1 },
    { 0x28, 1, JC_DAMAGE, 1, "", "Held by police", "", 0, 999, 1 },
    { 0x38, 1, JC_DAMAGE, 1, "", "Shot", "", 0, 999, 1 },
    { 0x3C, 1, JC_DAMAGE, 1, "", "Explosion", "", 0, 999, 1 },
    { 0x34, 1, JC_DAMAGE, 1, "", "Fire", "", 0, 999, 1 },
    { 0x30, 1, JC_DAMAGE, 1, "", "Electric fence", "", 0, 999, 1 },
    { 0x40, 1, JC_DAMAGE, 1, "", "Falling from high up", "Landing hard.", 0, 999, 1 },
    { 0x44, 1, JC_DAMAGE, 1, "", "Knocked back hard", "", 0, 999, 1 },
    { 0x48, 1, JC_DAMAGE, 1, "", "Falling off the stage", "", 0, 999, 1 },
    { 0x2C, 1, JC_DAMAGE, 1, "", "Other hits", "", 0, 999, 1 },

    MOVE(0xC4, 0, JC_MOVE, KMH, "km/h", "Speed lost uphill", "On the steepest slope.", 0, 500, 1),
    MOVE(0xC8, 1, JC_MOVE, DEG, "deg", "Uphill: slower from", "", 0, 29, 1),
    MOVE(0xC0, 1, JC_MOVE, DEG, "deg", "Uphill: slowest from", "Steeper than this, they slide back down.", 30, 89, 1),
    MOVE(0xD0, 0, JC_MOVE, KMH, "km/h", "Speed gained downhill", "On the steepest slope, up to the top speed.", 0, 500, 1),
    MOVE(0xD4, 1, JC_MOVE, DEG, "deg", "Downhill: faster from", "", 0, 29, 1),
    MOVE(0xCC, 1, JC_MOVE, DEG, "deg", "Downhill: fastest from", "", 30, 89, 1),
    MOVE(0x110, 0, JC_MOVE, 1, "", "Boosting: turning when slow", "Added to the next one.", 0, 10, 0.05f),
    MOVE(0x10C, 0, JC_MOVE, 1, "", "Boosting: turning at full speed", "", 0, 10, 0.05f),
    MOVE(0x100, 1, JC_MOVE, DEG, "deg", "Skid from", "The stick this far off the way they go stops them in place of turning them.", 1, 179, 1),

    { 0xA8, 0, JC_AIR, KMH, "km/h", "Trick jump from", "At this speed or more a jump can be a trick.", 0, 500, 1 },
    { 0x84, 0, JC_AIR, KMH, "km/h", "Pushing off in the air", "The speed the stick gives in a jump from a standstill.", 0, 500, 1 },
    { 0x88, 0, JC_AIR, KMH * 60, "km/h a s", "Braking in the air", "The stick held backwards.", 0, 2000, 1 },
    MOVE(0x12C, 1, JC_AIR, DEG, "deg", "Air brake from", "The stick this far off the way they go brakes.", 1, 179, 1),
    MOVE(0x124, 1, JC_AIR, DEG, "deg", "Air turn from", "Less than this off, they don't turn.", 0, 90, 1),
    { 0x80, 0, JC_AIR, KMH, "km/h", "Fastest fall", "", 1, 500, 1 },
    { 0x7C, 1, JC_AIR, 1 / 60.0f, "s", "Shortest jump", "The button let go sooner still rises for this long.", 0, 10, 0.02f },
    { 0x8C, 1, JC_AIR, 1 / 60.0f, "s", "Jump with police on them", "How long it rises.", 0, 10, 0.02f },
    { 0x6C, 0, JC_AIR, KMH, "km/h", "Knocked back: fastest fall", "", 1, 1000, 1 },
    { 0x90, 0, JC_AIR, 0.1f, "m", "Knocked back: how high", "", 0, 50, 0.1f },
    { 0x94, 1, JC_AIR, 1 / 60.0f, "s", "Knocked back: how long", "", 0.1f, 10, 0.05f },
    { 0x14, 0, JC_AIR, 1, "s", "Time down", "On the floor after being knocked down.", 0.05f, 60, 0.1f },

    { 0x98, 0, JC_PIPE, KMH, "km/h", "Air trick from", "Out of the top at this speed or more, it's a trick.", 0, 500, 0.5f },
    MOVE(0xDC, 0, JC_PIPE, KMH, "km/h", "Half-pipe: steering from", "Slower than this on the steep part, they turn down it.", 0, 500, 1),
    MOVE(0xEC, 0, JC_PIPE, KMH, "km/h", "Half-pipe: steering near the top from", "", 0, 500, 1),
    MOVE(0xE0, 1, JC_PIPE, DEG, "deg/s", "Half-pipe: turning down", "", 0, 720, 5),
    MOVE(0xF0, 1, JC_PIPE, DEG, "deg/s", "Half-pipe: turning down near the top", "", 0, 720, 5),
    MOVE(0x118, 0, JC_PIPE, 1, "", "Half-pipe: turning when slow", "Added to the next one.", 0, 10, 0.05f),
    MOVE(0x114, 0, JC_PIPE, 1, "", "Half-pipe: turning at top speed", "", 0, 10, 0.05f),
    MOVE(0x120, 0, JC_PIPE, 1, "", "Half-pipe boost: turning when slow", "Added to the next one.", 0, 10, 0.05f),
    MOVE(0x11C, 0, JC_PIPE, 1, "", "Half-pipe boost: turning at full speed", "", 0, 10, 0.05f),
    MOVE(0x140, 0, JC_PIPE, 0.1f, "m", "Handplant reach", "How near the edge has to be.", 0.05f, 10, 0.05f),

    MOVE(0x130, 0, JC_BODY, 0.1f, "m", "Body size", "What bumps into walls. Much bigger or smaller can get them stuck.", 0.1f, 5, 0.05f),
    MOVE(0x134, 0, JC_BODY, 0.1f, "m", "Wallride reach", "How near a wall has to be.", 0.1f, 10, 0.05f),
    MOVE(0x138, 0, JC_BODY, 0.1f, "m", "Away from the wall", "Where they ride, off the wall.", 0, 5, 0.05f),
};

int jc_count(void) { return (int)(sizeof S / sizeof S[0]); }
const JStat *jc_stat(int i) { return &S[i]; }

static uint32_t u32(const uint8_t *b) { return b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24; }

/* a container's first item: "MULT" or "NORM", how many; from 16 on, where it is, the next one, its size */
static int first(const uint8_t *b, size_t n, const char *magic, size_t *at, size_t *size)
{
    if (n < 32 || memcmp(b, magic, 4) || !u32(b + 4)) return 0;
    *at = u32(b + 16);
    *size = u32(b + 24);
    return *size && *at <= n && *size <= n - *at;
}

long jc_find(const uint8_t *b, size_t n)
{
    size_t a, an, s, sn;
    if (!first(b, n, "MULT", &a, &an) || !first(b + a, an, "NORM", &s, &sn) || sn < JC_BLOCK) return -1;
    return (long)(a + s);
}

float jc_get(const uint8_t *block, const JStat *s)
{
    int32_t i;
    float f;
    if (s->isint) {                 /* to a whole tenth of a degree, a hundredth of a second: 546 is 3 */
        const float to = s->scale == 1.0f / 60 ? 100.0f : 10.0f;
        memcpy(&i, block + s->at, 4);
        return s->scale == 1 ? (float)i : floorf((float)i * s->scale * to + 0.5f) / to;
    }
    memcpy(&f, block + s->at, 4);
    return f * s->scale;
}

int jc_same(float a, float b) { return floorf(a * 100 + 0.5f) == floorf(b * 100 + 0.5f); }

int jc_set(uint8_t *block, const uint8_t *orig, const JStat *s, float v)
{
    uint8_t to[4];
    if (jc_same(v, jc_get(block, s))) return 0;
    if (orig && jc_same(v, jc_get(orig, s))) memcpy(to, orig + s->at, 4);
    else if (s->isint) { const int32_t i = (int32_t)lroundf(v / s->scale); memcpy(to, &i, 4); }
    else { const float f = v / s->scale; memcpy(to, &f, 4); }
    if (!memcmp(to, block + s->at, 4)) return 0;
    memcpy(block + s->at, to, 4);
    return 1;
}
