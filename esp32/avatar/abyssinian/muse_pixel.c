// Copyright (c) Meta Platforms, Inc. and affiliates.
/* 포동포동한 아기 아비시니안 고양이.
 * 큰 둥근 삼각 귀와 복숭아빛 귓속, 따뜻한 루디·살구빛 틱드 털, 크림색 볼과 가슴털,
 * 금빛 호박색 하이라이트가 빛나는 큰 눈, 작은 분홍 코와 :3 고양이 입, 분홍 발바닥이
 * 비치는 앞발, 부드럽게 말린 S자 꼬리를 64x64 절차형 픽셀 아트로 그린다. */

#include "muse_pixel.h"
#include "muse_speaking.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define W MUSE_PX_W
#define H MUSE_PX_H
#define TAU 6.2831853f

/* ---------------------------------------------------------------------------
 * Palette (32 entries: warm Abyssinian apricot-ruddy coat + luminous amber eyes)
 * ------------------------------------------------------------------------- */

enum {
    C_BG = 0,
    C_OUT,        /* warm espresso-cocoa outline */
    C_OUT2,       /* soft russet seam / forehead tabby / tail tip */
    C_BD,         /* fur shadow (warm terracotta-caramel) */
    C_BM,         /* fur mid (honey-apricot) */
    C_BL,         /* fur light (golden peach) */
    C_BH,         /* fur highlight (sunlit buttercream) */
    C_RIM,        /* state-tinted rim light */
    C_SKIND,      /* cream muzzle / belly shadow */
    C_SKIN,       /* warm milk-cream face & chest */
    C_SKINL,      /* fluffy ivory highlight */
    C_EAR,        /* sakura-peach inner ear */
    C_EARD,       /* deeper rose inner ear cup */
    C_IRIS,       /* glossy dark espresso eye */
    C_IRIS_GLOW,  /* luminous golden-amber Abyssinian iris gleam */
    C_SHINE,      /* pure white catchlight */
    C_BROW,       /* soft cocoa brow */
    C_NOSE,       /* delicate berry-pink nose */
    C_BLUSH,      /* soft strawberry-milk cheek blush */
    C_BLUSHD,     /* deeper rosy blush & paw pads */
    C_MOUTH,      /* warm chocolate cat mouth */
    C_TONGUE,     /* coral-pink tongue */
    C_G0,         /* state glow ramp, bright ... */
    C_G1,
    C_G2,
    C_G3,         /* ... deep */
    C_AURA1,
    C_AURA2,
    C_SPK,
    C_ACC,
    C_SHADOW,
    C_HEART,
    C_COUNT,
};

typedef struct {
    float r, g, b;
} rgb_t;

typedef struct {
    uint32_t f[4];
    uint32_t acc;
} scheme_t;

static const scheme_t SCHEMES[MUSE_MODE_COUNT] = {
    [MUSE_MODE_BOOT]      = { { 0xffffff, 0xcfe0ff, 0x8fa8ff, 0x5a5fe0 }, 0xa9c0ff },
    [MUSE_MODE_IDLE]      = { { 0xf4e8ff, 0xc7a4ff, 0x9a6bff, 0x5b3fd9 }, 0xa77dff },
    [MUSE_MODE_LISTENING] = { { 0xe8faff, 0x8fdcff, 0x3fa2ff, 0x2a5bd7 }, 0x5cb8ff },
    [MUSE_MODE_THINKING]  = { { 0xffe6ff, 0xff9cf0, 0xd35bff, 0x7a2bd9 }, 0xe07bff },
    [MUSE_MODE_SPEAKING]  = { { 0xeafff4, 0x9ff5cf, 0x3fd9a0, 0x1f9a7a }, 0x6ff0bf },
    [MUSE_MODE_ERROR]     = { { 0xffd6d6, 0xff6b6b, 0xc7304a, 0x6b1a3a }, 0xff5c5c },
    [MUSE_MODE_OFF]       = { { 0xd8d4ff, 0x8f86d9, 0x5a4fb0, 0x2e2870 }, 0x7c72d0 },
};

static const scheme_t WORKING_SCHEME = {
    { 0xfff4dc, 0xffcf7a, 0xffa23f, 0xc9651f }, 0xffb54d
};

static const uint32_t FIXED[C_COUNT] = {
    [C_BG]        = 0x000000,
    [C_OUT]       = 0x4b2a1e,
    [C_OUT2]      = 0xa35c39,
    [C_BD]        = 0xc77a44,
    [C_BM]        = 0xe69f61,
    [C_BL]        = 0xf7c285,
    [C_BH]        = 0xffe2ad,
    [C_SKIND]     = 0xf1cba3,
    [C_SKIN]      = 0xffebd0,
    [C_SKINL]     = 0xfff8ec,
    [C_EAR]       = 0xf9aeb9,
    [C_EARD]      = 0xe58697,
    [C_IRIS]      = 0x1e110d,
    [C_IRIS_GLOW] = 0xde9e38,
    [C_SHINE]     = 0xffffff,
    [C_BROW]      = 0x7b4730,
    [C_NOSE]      = 0xef7b8d,
    [C_BLUSH]     = 0xffaab7,
    [C_BLUSHD]    = 0xf48398,
    [C_MOUTH]     = 0x4c2820,
    [C_TONGUE]    = 0xf56d84,
    [C_SHADOW]    = 0x181124,
    [C_HEART]     = 0xff5a92,
};

static rgb_t s_scheme[5];
static bool s_scheme_init;
static uint32_t s_background;
static uint16_t s_pal[C_COUNT];
static uint16_t s_pal_dim[C_COUNT];

static uint8_t s_fb[W * H];
static uint8_t s_mask[W * H];

static const uint8_t BAYER4[4][4] = {
    {  0,  8,  2, 10 },
    { 12,  4, 14,  6 },
    {  3, 11,  1,  9 },
    { 15,  7, 13,  5 },
};

/* Q12 fixed point for per-pixel loops (no float/sqrt/pow/div inside inner loops). */
#define Q 12
#define ONE (1 << Q)
#define QF(v) ((int32_t)((v) * ONE))
#define SQRT_LUT_N 1024
#define CHEEK_LUT_N 64
static int16_t s_sqrt[SQRT_LUT_N + 1];
static int16_t s_cheek_scale[CHEEK_LUT_N + 1];

static void init_luts(void)
{
    for (int i = 0; i <= SQRT_LUT_N; i++) {
        s_sqrt[i] = (int16_t)(sqrtf((float)i / SQRT_LUT_N) * ONE);
    }
    for (int i = 0; i <= CHEEK_LUT_N; i++) {
        /* Maps v in [-1.2, +1.2] to precomputed cheek width multiplier (Q12). */
        float vf = -1.2f + (2.4f * (float)i) / (float)CHEEK_LUT_N;
        float d1 = vf - 0.28f;
        float d2 = vf - 0.34f;
        float cheek_bump = expf(-(d1 * d1) * 5.2f) * 0.14f;
        float fluff_spike = expf(-(d2 * d2) * 42.0f) * 0.05f;
        s_cheek_scale[i] = (int16_t)QF(0.94f + cheek_bump + fluff_spike);
    }
}

static inline int32_t sqrt_q(int32_t x)
{
    if (x <= 0) {
        return 0;
    }
    if (x >= ONE) {
        return ONE;
    }
    return s_sqrt[x >> 2];
}

static inline int32_t bayer_q(int x, int y)
{
    return BAYER4[y & 3][x & 3] * (ONE / 16) + ONE / 32;
}

static inline float bayer(int x, int y)
{
    return (BAYER4[y & 3][x & 3] + 0.5f) / 16.0f;
}

static inline rgb_t hex_rgb(uint32_t c)
{
    return (rgb_t){ (float)((c >> 16) & 0xff), (float)((c >> 8) & 0xff), (float)(c & 0xff) };
}

static inline rgb_t mix(rgb_t a, rgb_t b, float t)
{
    return (rgb_t){ a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t };
}

static inline rgb_t scale_rgb(rgb_t a, float k)
{
    return (rgb_t){ a.r * k, a.g * k, a.b * k };
}

static inline uint16_t to565(rgb_t c)
{
    int r = (int)(c.r + 0.5f);
    int g = (int)(c.g + 0.5f);
    int b = (int)(c.b + 0.5f);
    r = r < 0 ? 0 : (r > 255 ? 255 : r);
    g = g < 0 ? 0 : (g > 255 ? 255 : g);
    b = b < 0 ? 0 : (b > 255 ? 255 : b);
    return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

void muse_pixel_set_background(uint32_t rgb)
{
    s_background = rgb & 0xffffffu;
}

uint32_t muse_pixel_accent(muse_mode_t mode)
{
    return SCHEMES[(unsigned)mode < MUSE_MODE_COUNT ? mode : MUSE_MODE_IDLE].acc;
}

uint32_t muse_pixel_working_accent(void)
{
    return WORKING_SCHEME.acc;
}

static void update_palette(const scheme_t *target, float dt, float fade)
{
    rgb_t tgt[5];
    for (int i = 0; i < 4; i++) {
        tgt[i] = hex_rgb(target->f[i]);
    }
    tgt[4] = hex_rgb(target->acc);

    float k = s_scheme_init ? 1.0f - expf(-dt * 7.0f) : 1.0f;
    for (int i = 0; i < 5; i++) {
        s_scheme[i] = mix(s_scheme[i], tgt[i], k);
    }
    s_scheme_init = true;

    rgb_t bg = hex_rgb(s_background);
    rgb_t white = hex_rgb(0xffffff);
    rgb_t acc = s_scheme[4];
    float bg_luma = (bg.r * 0.299f + bg.g * 0.587f + bg.b * 0.114f) / 255.0f;

    rgb_t pal[C_COUNT];
    for (int i = 0; i < C_COUNT; i++) {
        pal[i] = hex_rgb(FIXED[i]);
    }
    pal[C_BG] = bg;
    pal[C_G0] = s_scheme[0];
    pal[C_G1] = s_scheme[1];
    pal[C_G2] = s_scheme[2];
    pal[C_G3] = s_scheme[3];
    pal[C_ACC] = acc;
    pal[C_RIM] = mix(pal[C_BL], acc, 0.36f);
    pal[C_AURA1] = mix(bg, acc, bg_luma > 0.5f ? 0.14f : 0.18f);
    pal[C_AURA2] = mix(bg, acc, bg_luma > 0.5f ? 0.28f : 0.34f);
    pal[C_SPK] = mix(acc, white, 0.48f);
    /* Floor shadow adapts softly to light or dark theme backgrounds. */
    pal[C_SHADOW] = bg_luma > 0.5f
        ? mix(bg, hex_rgb(0x6e5b52), 0.30f)
        : mix(bg, hex_rgb(0x20162c), 0.85f);

    /* Gently fade character colors toward the background when powering off. */
    float body_fade = 0.22f + 0.78f * fade;
    for (int i = 0; i < C_COUNT; i++) {
        rgb_t c = pal[i];
        if (i != C_BG && fade < 0.999f) {
            c = mix(bg, c, body_fade);
        }
        s_pal[i] = to565(c);
        /* Gentle 0.90x edge shade keeps crisp pixel charm without harsh grid lines over cream fur. */
        s_pal_dim[i] = i == C_BG ? s_pal[i] : to565(scale_rgb(c, 0.90f));
    }
}

/* ---------------------------------------------------------------------------
 * Primitive helpers
 * ------------------------------------------------------------------------- */

static inline void px(int x, int y, uint8_t c)
{
    if ((unsigned)x < W && (unsigned)y < H) {
        s_fb[y * W + x] = c;
    }
}

static inline uint8_t get_px(int x, int y)
{
    if ((unsigned)x < W && (unsigned)y < H) {
        return s_fb[y * W + x];
    }
    return C_BG;
}

uint16_t muse_pixel_cell_rgb565(int x, int y)
{
    return s_pal[get_px(x, y)];
}

static inline int iround(float v)
{
    return (int)floorf(v + 0.5f);
}

static inline float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline float fracf(float v)
{
    return v - floorf(v);
}

static uint32_t s_rng = 0x9e3779b9u;
static float frand(void)
{
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return (float)(s_rng & 0xffffffu) / (float)0x1000000;
}

static inline int32_t hash16(int x, int y)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (int32_t)((h ^ (h >> 16)) & 0xffffu);
}

static void stamp(const char *const *rows, int nrows, int x0, int y0,
                  uint8_t fill, uint8_t shine, uint8_t glow)
{
    for (int r = 0; r < nrows; r++) {
        for (int c = 0; rows[r][c]; c++) {
            char ch = rows[r][c];
            if (ch == '#') {
                px(x0 + c, y0 + r, fill);
            } else if (ch == 'o') {
                px(x0 + c, y0 + r, shine);
            } else if (ch == 'g') {
                px(x0 + c, y0 + r, glow);
            }
        }
    }
}

/* ---------------------------------------------------------------------------
 * Idle behaviour: blinking, gaze, and cute Abyssinian ear twitch
 * ------------------------------------------------------------------------- */

typedef struct {
    float next_blink;
    float blink_start;
    float next_gaze;
    float next_twitch;
    float twitch_start;
    int twitch_side;
    float gx, gy;
    float tgx, tgy;
    float last_t;
} eyes_t;

static eyes_t s_eyes = {
    .next_blink = 1.6f,
    .blink_start = -10.0f,
    .next_gaze = 1.1f,
    .next_twitch = 2.8f,
    .twitch_start = -10.0f,
    .twitch_side = 1,
};

static float eyes_update(const muse_pose_t *p, float dt, float ear_twitch[2])
{
    eyes_t *e = &s_eyes;

    if (p->t >= e->next_blink) {
        e->blink_start = p->t;
        e->next_blink = p->t + (frand() < 0.22f ? 0.26f : 2.3f + frand() * 2.9f);
    }

    if (p->t >= e->next_gaze) {
        e->next_gaze = p->t + 1.3f + frand() * 2.3f;
        if (frand() < 0.38f) {
            e->tgx = 0.0f;
            e->tgy = 0.0f;
        } else {
            e->tgx = frand() * 2.0f - 1.0f;
            e->tgy = (frand() * 2.0f - 1.0f) * 0.55f;
        }
    }

    if (p->t >= e->next_twitch) {
        e->twitch_start = p->t;
        e->twitch_side = frand() < 0.5f ? 0 : 1;
        e->next_twitch = p->t + 2.8f + frand() * 3.8f;
    }
    ear_twitch[0] = 0.0f;
    ear_twitch[1] = 0.0f;
    float tw_t = (p->t - e->twitch_start) / 0.22f;
    if (tw_t >= 0.0f && tw_t <= 1.0f && p->mode != MUSE_MODE_ERROR && p->mode != MUSE_MODE_OFF) {
        ear_twitch[e->twitch_side] = sinf(tw_t * 3.1415926f);
    }

    float tgx = e->tgx, tgy = e->tgy;
    if (p->mode == MUSE_MODE_THINKING && p->working > 0.5f) {
        tgx = 0.35f * sinf(p->mode_t * 2.2f);
        tgy = 0.50f;
    } else {
        switch (p->mode) {
        case MUSE_MODE_LISTENING:
            tgx = 0.0f;
            tgy = 0.05f;
            break;
        case MUSE_MODE_THINKING:
            tgx = 0.72f * sinf(p->mode_t * 1.25f) + 0.22f;
            tgy = -0.80f;
            break;
        case MUSE_MODE_SPEAKING:
            tgx *= 0.50f;
            tgy = 0.0f;
            break;
        default:
            break;
        }
    }

    float k = 1.0f - expf(-dt * 14.0f);
    e->gx += (tgx - e->gx) * k;
    e->gy += (tgy - e->gy) * k;

    float bt = (p->t - e->blink_start) / 0.16f;
    if (bt < 0.0f || bt > 1.0f) {
        return 0.0f;
    }
    return 1.0f - fabsf(bt * 2.0f - 1.0f);
}

/* ---------------------------------------------------------------------------
 * Scene background & effects layers
 * ------------------------------------------------------------------------- */

static void draw_aura(float cx, float cy, float radius, float strength,
                      int skip_x0, int skip_x1, int skip_y0, int skip_y1)
{
    if (strength <= 0.02f) {
        return;
    }
    int x0 = (int)(cx - radius - 1), x1 = (int)(cx + radius + 1);
    int y0 = (int)(cy - radius - 1), y1 = (int)(cy + radius + 1);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= W) x1 = W - 1;
    if (y1 >= H) y1 = H - 1;
    int32_t cx16 = (int32_t)(cx * 16.0f);
    int32_t r2 = (int32_t)(radius * radius * 256.0f);
    int32_t to_idx = (int32_t)((float)SQRT_LUT_N * 65536.0f / (float)r2);
    int32_t str = QF(strength);

    for (int y = y0; y <= y1; y++) {
        int32_t dy = (int32_t)((y + 0.5f - cy) * 1.06f * 16.0f);
        int32_t dy2 = dy * dy;
        if (dy2 >= r2) {
            continue;
        }
        bool in_skip_y = (y >= skip_y0 && y <= skip_y1);
        uint8_t *row_fb = &s_fb[y * W];
        const uint8_t *brow = BAYER4[y & 3];
        for (int x = x0; x <= x1; x++) {
            if (in_skip_y && x >= skip_x0 && x <= skip_x1) {
                x = skip_x1;
                continue;
            }
            int32_t dx = x * 16 + 8 - cx16;
            int32_t d2 = dx * dx + dy2;
            if (d2 >= r2) {
                continue;
            }
            int32_t idx = (d2 * to_idx) >> 16;
            if (idx > SQRT_LUT_N) idx = SQRT_LUT_N;
            int32_t inten = ((ONE - s_sqrt[idx]) * str) >> Q;
            int32_t b = brow[x & 3] * (ONE / 16) + ONE / 32;
            if (inten > QF(0.56f) + ((b * QF(0.36f)) >> Q)) {
                row_fb[x] = C_AURA2;
            } else if (inten > ((b * QF(0.92f)) >> Q)) {
                row_fb[x] = C_AURA1;
            }
        }
    }
}

static void draw_rings(float cx, float cy, float t, float level, float speed)
{
    for (int k = 0; k < 2; k++) {
        float ph = fracf(t * speed + k * 0.5f);
        float r = 21.0f + ph * 10.0f;
        float fade = (1.0f - ph) * (0.35f + level * 0.9f);
        int n = (int)(r * 2.2f);
        for (int i = 0; i < n; i++) {
            float a = i * TAU / n;
            int x = iround(cx + cosf(a) * r);
            int y = iround(cy + sinf(a) * r * 0.92f);
            uint8_t cur = get_px(x, y);
            if (cur == C_BG || cur == C_AURA1) {
                if (bayer(x, y) < fade) {
                    px(x, y, fade > 0.62f ? C_ACC : C_AURA2);
                }
            }
        }
    }
}

static void draw_shadow(float cx, float y, float half_w)
{
    if (half_w < 3.0f) half_w = 3.0f;
    for (int row = 0; row < 3; row++) {
        float hw = half_w * (row == 1 ? 1.0f : 0.72f);
        for (int x = iround(cx - hw); x <= iround(cx + hw); x++) {
            float edge = fabsf(x + 0.5f - cx) / hw;
            if (bayer(x, (int)y + row) > edge * 0.78f) {
                px(x, (int)y + row, C_SHADOW);
            }
        }
    }
}

static void draw_sparkle(int x, int y, float twinkle, bool front)
{
    uint8_t arm = front ? C_ACC : C_AURA2;
    uint8_t core = front ? C_SHINE : C_SPK;
    if (twinkle > 0.80f) {
        px(x, y, core);
        for (int k = 1; k <= 2; k++) {
            uint8_t c = k == 1 ? (front ? C_SPK : arm) : arm;
            px(x + k, y, c);
            px(x - k, y, c);
            px(x, y + k, c);
            px(x, y - k, c);
        }
    } else if (twinkle > 0.45f) {
        px(x, y, front ? C_SPK : arm);
        px(x + 1, y, arm);
        px(x - 1, y, arm);
        px(x, y + 1, arm);
        px(x, y - 1, arm);
    } else if (twinkle > 0.16f) {
        px(x, y, arm);
    }
}

static void draw_sparkles(const muse_pose_t *p, float cx, float cy, bool front, float speed, int count)
{
    for (int i = 0; i < count; i++) {
        float a = p->t * speed + i * TAU / (float)(count > 0 ? count : 1);
        float s = sinf(a);
        if ((s > 0.0f) != front) {
            continue;
        }
        float rr = 25.5f + 2.0f * sinf(i * 1.9f + p->t * 0.7f);
        int x = iround(cx + cosf(a) * rr);
        int y = iround(cy - 2.0f + s * rr * 0.44f);
        float tw = 0.5f + 0.5f * sinf(p->t * 5.0f + i * 1.7f);
        draw_sparkle(x, y, tw, front);
    }
}

static void draw_waves(float cx, float cy, float rx, float level, float t)
{
    int n = 1 + (int)(clampf(level, 0.0f, 1.0f) * 3.0f);
    if (n > 3) n = 3;
    for (int k = 0; k < n; k++) {
        float r = rx + 4.5f + k * 2.8f;
        int span = 2 + k;
        float flick = 0.5f + 0.5f * sinf(t * 12.0f - k * 1.4f);
        for (int side = -1; side <= 1; side += 2) {
            for (int j = -span; j <= span; j++) {
                float xo = r - (float)(j * j) / (2.0f * r) * 3.0f;
                int x = iround(cx + side * xo);
                int y = iround(cy + j);
                if (k == 0 || bayer(x, y) < 0.35f + flick * 0.65f) {
                    px(x, y, k == 0 ? C_ACC : (k == 1 ? C_G1 : C_G2));
                }
            }
        }
    }
}

static void draw_thought_dots(float x, float y, float t)
{
    int active = (int)(fracf(t * 1.6f) * 3.0f);
    for (int i = 0; i < 3; i++) {
        int bx = iround(x + i * 3.5f);
        int by = iround(y - i * 3.0f) - (i == active ? 1 : 0);
        uint8_t c = i == active ? C_G0 : C_ACC;
        px(bx, by, c);
        px(bx + 1, by, c);
        px(bx, by + 1, c);
        px(bx + 1, by + 1, i == active ? C_G1 : C_G2);
    }
}

static void draw_spinner(float x, float y, float t)
{
    static const int8_t RING[8][2] = {
        { 0, -3 }, { 2, -2 }, { 3, 0 }, { 2, 2 },
        { 0,  3 }, { -2, 2 }, { -3, 0 }, { -2, -2 }
    };
    int head = (int)(fracf(t * 1.25f) * 8.0f);
    int cx = iround(x), cy = iround(y);
    for (int i = 0; i < 8; i++) {
        int behind = (head - i + 8) % 8;
        uint8_t c = behind == 0 ? C_G0 : behind == 1 ? C_G1 : behind == 2 ? C_G2 : C_G3;
        px(cx + RING[i][0], cy + RING[i][1], c);
    }
}

static void draw_keys(float cx, float y, float t)
{
    int x0 = iround(cx) - 8, y0 = iround(y);
    /* Tiny dark bezel makes the glowing mini-keyboard pop cleanly against the cream tummy. */
    for (int c = -1; c <= 16; c++) {
        px(x0 + c, y0 - 1, C_OUT);
        px(x0 + c, y0 + 2, C_OUT);
    }
    px(x0 - 1, y0, C_OUT);     px(x0 + 16, y0, C_OUT);
    px(x0 - 1, y0 + 1, C_OUT); px(x0 + 16, y0 + 1, C_OUT);
    for (int c = 0; c < 16; c++) {
        px(x0 + c, y0, (c & 1) ? C_G1 : C_G2);
        px(x0 + c, y0 + 1, C_G3);
    }
    int lit = sinf(t * 11.0f) > 0.0f ? 4 : 10;
    lit += (int)(fracf(t * 0.9f) * 2.0f);
    px(x0 + lit, y0, C_SHINE);
    px(x0 + lit + 1, y0, C_G0);
}

static void draw_hearts(float cx, float top, float t, float amount)
{
    static const char *const HEART[] = {
        ".#.#.",
        "#o###",
        "#####",
        ".###.",
        "..#.."
    };
    for (int i = 0; i < 2; i++) {
        float ph = fracf(t * 0.9f + i * 0.5f);
        if (ph > amount) {
            continue;
        }
        int hx = iround(cx + (i ? 15.0f : -20.0f) + sinf(ph * TAU + i) * 2.0f);
        int hy = iround(top - ph * 8.0f);
        stamp(HEART, 5, hx, hy, C_HEART, C_SHINE, C_HEART);
    }
}

static void draw_alert(int x, int y)
{
    static const char *const BANG[] = {
        ".##.",
        ".##.",
        ".##.",
        ".##.",
        "....",
        ".##."
    };
    stamp(BANG, 6, x - 2, y, C_ACC, C_SHINE, C_ACC);
}

/* ---------------------------------------------------------------------------
 * Abyssinian Kitten analytic geometry & Q12 fixed-point shading
 * ------------------------------------------------------------------------- */

enum { M_NONE = 0, M_TAIL, M_EAR, M_FOOT, M_BODY, M_HEAD, M_PAW };

typedef struct {
    float hx, hy;      /* head centre */
    float ha, hb;      /* head half-extents */
    float bx, by;      /* body centre */
    float ba, bb;      /* body half-extents */
    float ear_perk;    /* +1 perked listening, -1 airplane droop */
    float ear_tw[2];   /* subtle independent ear twitch */
    float tail_phase;  /* tail curl phase */
    float tail_amp;    /* tail sway amplitude */
    float tail_lift;   /* tail height offset */
} kitten_t;

typedef struct {
    float x, y;
    float angle;
    bool show_pad;     /* show pink paw pad when raised */
} limb_t;

typedef struct {
    int32_t x, y, c, s, inv_rx, inv_ry, r;
    bool show_pad;
} limb_q_t;

static void limb_setup(const limb_t *l, float rx, float ry, limb_q_t *q)
{
    q->x = QF(l->x);
    q->y = QF(l->y);
    q->c = QF(cosf(l->angle));
    q->s = QF(sinf(l->angle));
    q->inv_rx = QF(1.0f / rx);
    q->inv_ry = QF(1.0f / ry);
    q->r = QF(rx > ry ? rx : ry);
    q->show_pad = l->show_pad;
}

static inline bool in_limb(const limb_q_t *l, int32_t x, int32_t y, int32_t *lx, int32_t *ly)
{
    int32_t dx = x - l->x, dy = y - l->y;
    if (abs(dx) > l->r || abs(dy) > l->r) {
        return false;
    }
    int32_t u = ((((dx * l->c) >> Q) + ((dy * l->s) >> Q)) * l->inv_rx) >> Q;
    int32_t v = ((((dy * l->c) >> Q) - ((dx * l->s) >> Q)) * l->inv_ry) >> Q;
    *lx = u;
    *ly = v;
    return (u * u + v * v) <= ONE * ONE;
}

/* Warm ticked Abyssinian fur shading from surface normal + Bayer dither + stable hash. */
static uint8_t shade_fur(int32_t nx, int32_t ny, int x, int y, int ox, int oy, bool allow_rim)
{
    int32_t r2 = (nx * nx + ny * ny) >> Q;
    int32_t nz = r2 >= ONE ? 0 : sqrt_q(ONE - r2);
    /* Top-left warm key light. */
    int32_t l = (-QF(0.36f) * nx - QF(0.52f) * ny + QF(0.77f) * nz) >> Q;
    int32_t b = bayer_q(x, y);
    int rx = x - ox, ry = y - oy;
    /* Subtle ticked agouti grain that stays anchored to the kitten. */
    int32_t grain = (hash16(rx, (ry + (rx & 1)) / 2) >> 4) - ONE / 2;
    int32_t lv = l + (((b - ONE / 2) * QF(0.22f)) >> Q) + ((grain * QF(0.14f)) >> Q);

    if (allow_rim && r2 > QF(0.84f) && ((nx * QF(0.58f) + ny * QF(0.80f)) >> Q) > QF(0.68f) && b < QF(0.45f)) {
        return C_RIM;
    }
    return lv > QF(0.92f) ? C_BH : lv > QF(0.56f) ? C_BL : lv > QF(0.22f) ? C_BM : C_BD;
}

/* Soft cream fur shading for lower cheeks, muzzle, chest bib, and paws. */
static uint8_t shade_cream(int32_t nx, int32_t ny, int x, int y)
{
    int32_t r2 = (nx * nx + ny * ny) >> Q;
    int32_t nz = r2 >= ONE ? 0 : sqrt_q(ONE - r2);
    int32_t l = (-QF(0.30f) * nx - QF(0.44f) * ny + QF(0.84f) * nz) >> Q;
    int32_t b = bayer_q(x, y);
    int32_t lv = l + (((b - ONE / 2) * QF(0.24f)) >> Q);
    return lv > QF(0.72f) ? C_SKINL : lv > QF(0.30f) ? C_SKIN : C_SKIND;
}

/* Draw the curling Abyssinian S-curve tail into fb & mask (behind body), tip-to-base to avoid overdraw. */
static void draw_tail(const kitten_t *k, int ox, int oy, int bbox[4])
{
    float x0 = k->bx + k->ba * 0.72f;
    float y0 = k->by + k->bb * 0.34f;
    float sway = sinf(k->tail_phase) * k->tail_amp;
    float sway2 = cosf(k->tail_phase * 0.9f) * (k->tail_amp * 0.65f);

    float p1x = x0 + 6.0f + sway * 0.35f;
    float p1y = y0 + 1.0f - k->tail_lift * 0.3f;
    float p2x = x0 + 11.0f + sway * 0.95f;
    float p2y = y0 - 7.5f - k->tail_lift;
    float p3x = x0 + 7.5f + sway * 1.15f + sway2;
    float p3y = y0 - 14.5f - k->tail_lift * 1.15f;

    const int steps = 12;
    for (int i = steps; i >= 0; i--) {
        float u = (float)i / (float)steps;
        float inv = 1.0f - u;
        float tx = inv * inv * inv * x0
                 + 3.0f * inv * inv * u * p1x
                 + 3.0f * inv * u * u * p2x
                 + u * u * u * p3x;
        float ty = inv * inv * inv * y0
                 + 3.0f * inv * inv * u * p1y
                 + 3.0f * inv * u * u * p2y
                 + u * u * u * p3y;
        float rad = 2.65f - u * 0.45f;
        int r_i = (int)ceilf(rad);
        int cx = iround(tx), cy = iround(ty);
        int32_t txq = QF(tx), tyq = QF(ty), inv_r = QF(1.0f / rad);
        bool dark_tip = u > 0.72f;

        int yy0 = cy - r_i < 0 ? 0 : cy - r_i;
        int yy1 = cy + r_i >= H ? H - 1 : cy + r_i;
        int xx0 = cx - r_i < 0 ? 0 : cx - r_i;
        int xx1 = cx + r_i >= W ? W - 1 : cx + r_i;
        if (xx0 < bbox[0]) bbox[0] = xx0;
        if (yy0 < bbox[1]) bbox[1] = yy0;
        if (xx1 > bbox[2]) bbox[2] = xx1;
        if (yy1 > bbox[3]) bbox[3] = yy1;

        for (int yy = yy0; yy <= yy1; yy++) {
            int32_t ny = (((yy * ONE + ONE / 2 - tyq) * inv_r) >> Q);
            int32_t ny2 = ny * ny;
            uint8_t *mrow = &s_mask[yy * W];
            uint8_t *frow = &s_fb[yy * W];
            for (int xx = xx0; xx <= xx1; xx++) {
                if (mrow[xx] == M_TAIL) {
                    continue;
                }
                int32_t nx = (((xx * ONE + ONE / 2 - txq) * inv_r) >> Q);
                if (nx * nx + ny2 <= ONE * ONE) {
                    mrow[xx] = M_TAIL;
                    if (dark_tip) {
                        int32_t b = bayer_q(xx, yy);
                        frow[xx] = (ny < -QF(0.25f) && b < QF(0.55f)) ? C_BD : C_OUT2;
                    } else {
                        frow[xx] = shade_fur(nx, ny, xx, yy, ox, oy, false);
                    }
                }
            }
        }
    }
}

/* Draw large cupped Abyssinian ears with soft rounded tips, pink insides & cream ear-tufts. */
static void draw_ears(const kitten_t *k, int ox, int oy, int bbox[4])
{
    for (int side = -1; side <= 1; side += 2) {
        int idx = side < 0 ? 0 : 1;
        float tw = k->ear_tw[idx];
        float base_x = k->hx + side * (k->ha * 0.62f);
        float base_y = k->hy - k->hb * 0.56f;
        float angle = side * (0.44f - k->ear_perk * 0.16f + tw * 0.24f);
        float ear_h = 11.8f + k->ear_perk * 1.1f - tw * 0.6f;
        float ear_w = 5.9f;

        float ca = cosf(angle), sa = sinf(angle);
        int x0 = iround(base_x - 11.0f), x1 = iround(base_x + 11.0f);
        int y0 = iround(base_y - 13.0f), y1 = iround(base_y + 3.0f);
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 >= W) x1 = W - 1;
        if (y1 >= H) y1 = H - 1;
        if (x0 < bbox[0]) bbox[0] = x0;
        if (y0 < bbox[1]) bbox[1] = y0;
        if (x1 > bbox[2]) bbox[2] = x1;
        if (y1 > bbox[3]) bbox[3] = y1;

        int32_t bxq = QF(base_x), byq = QF(base_y);
        int32_t caq = QF(ca), saq = QF(sa);
        int32_t inv_w = QF(1.0f / ear_w), inv_h = QF(1.0f / ear_h);

        for (int y = y0; y <= y1; y++) {
            int32_t dy = (y * ONE + ONE / 2) - byq;
            int32_t dy_sa = (dy * saq) >> Q;
            int32_t dy_ca = (dy * caq) >> Q;
            uint8_t *mrow = &s_mask[y * W];
            uint8_t *frow = &s_fb[y * W];
            for (int x = x0; x <= x1; x++) {
                int32_t dx = (x * ONE + ONE / 2) - bxq;
                int32_t ry = ((dx * saq) >> Q) - dy_ca;
                int32_t v = (ry * inv_h) >> Q;
                if (v < -QF(0.18f) || v > ONE) {
                    continue;
                }
                int32_t rx = ((dx * caq) >> Q) + dy_sa;
                int32_t u = (rx * inv_w) >> Q;
                int32_t vc = v < 0 ? 0 : v;
                int32_t hw = (sqrt_q(ONE - vc) * (ONE - ((vc * QF(0.10f)) >> Q))) >> Q;
                if (abs(u) <= hw) {
                    mrow[x] = M_EAR;
                    int32_t inner_u = u + side * QF(0.06f);
                    int32_t inner_hw = (hw * QF(0.56f)) >> Q;
                    if (v > QF(0.08f) && v < QF(0.72f) && abs(inner_u) < inner_hw) {
                        bool tuft = (v < QF(0.29f)) && (side * u < -QF(0.04f));
                        if (tuft) {
                            frow[x] = C_SKINL;
                        } else {
                            int32_t depth = abs(inner_u) + ((ONE - v) >> 2);
                            frow[x] = depth < QF(0.34f) ? C_EARD : C_EAR;
                        }
                    } else if (v > QF(0.84f)) {
                        frow[x] = C_BD;
                    } else {
                        /* Division-free directional ear fur shading. */
                        int32_t nx = u + (u >> 2);
                        if (nx > ONE) nx = ONE;
                        if (nx < -ONE) nx = -ONE;
                        frow[x] = shade_fur(nx, -v, x, y, ox, oy, true);
                    }
                }
            }
        }
    }
}

/* Draw the kitten's plump sitting body, chibi mochi head, paws, feet, and unified outline. */
static void draw_kitten(const kitten_t *k, const limb_t paws[2], const limb_t feet[2])
{
    memset(s_mask, M_NONE, sizeof(s_mask));

    int ox = iround(k->hx), oy = iround(k->hy);
    int bbox[4] = { W - 1, H - 1, 0, 0 };

    /* 1. Tail behind everything. */
    draw_tail(k, ox, oy, bbox);

    /* 2. Big cupped Abyssinian ears behind the head crown. */
    draw_ears(k, ox, oy, bbox);

    /* 3. Feet behind/under the sitting body. */
    limb_q_t foot_q[2], paw_q[2];
    for (int i = 0; i < 2; i++) {
        limb_setup(&feet[i], 3.8f, 2.3f, &foot_q[i]);
        limb_setup(&paws[i], 2.75f, 3.15f, &paw_q[i]);
    }
    for (int f = 0; f < 2; f++) {
        int x0 = iround(feet[f].x - 5), x1 = iround(feet[f].x + 5);
        int y0 = iround(feet[f].y - 4), y1 = iround(feet[f].y + 4);
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 >= W) x1 = W - 1;
        if (y1 >= H) y1 = H - 1;
        if (x0 < bbox[0]) bbox[0] = x0;
        if (y0 < bbox[1]) bbox[1] = y0;
        if (x1 > bbox[2]) bbox[2] = x1;
        if (y1 > bbox[3]) bbox[3] = y1;
        for (int y = y0; y <= y1; y++) {
            int32_t fy = y * ONE + ONE / 2;
            uint8_t *mrow = &s_mask[y * W];
            uint8_t *frow = &s_fb[y * W];
            for (int x = x0; x <= x1; x++) {
                int32_t lx, ly;
                if (in_limb(&foot_q[f], x * ONE + ONE / 2, fy, &lx, &ly)) {
                    mrow[x] = M_FOOT;
                    frow[x] = ly > QF(0.32f) ? C_BLUSH : (ly < -QF(0.20f) ? C_SKINL : C_SKIN);
                }
            }
        }
    }

    /* 4. Plump sitting body with fluffy cream chest bib. */
    {
        int x0 = iround(k->bx - k->ba - 3), x1 = iround(k->bx + k->ba + 3);
        int y0 = iround(k->by - k->bb - 2), y1 = iround(k->by + k->bb + 2);
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 >= W) x1 = W - 1;
        if (y1 >= H) y1 = H - 1;
        if (x0 < bbox[0]) bbox[0] = x0;
        if (y0 < bbox[1]) bbox[1] = y0;
        if (x1 > bbox[2]) bbox[2] = x1;
        if (y1 > bbox[3]) bbox[3] = y1;

        int32_t bxq = QF(k->bx), byq = QF(k->by);
        int32_t inv_bb = QF(1.0f / k->bb);
        int32_t belly_y = QF(k->by + k->bb * 0.14f);
        int32_t inv_bel_x = QF(1.0f / (k->ba * 0.62f));
        int32_t inv_bel_y = QF(1.0f / (k->bb * 0.72f));

        for (int y = y0; y <= y1; y++) {
            int32_t fy = y * ONE + ONE / 2;
            int32_t v = ((fy - byq) * inv_bb) >> Q;
            if (abs(v) > QF(1.12f)) continue;
            float vf = (float)v / ONE;
            float row_a = k->ba * (1.0f + 0.14f * clampf(vf, -1.0f, 1.0f));
            int32_t inv_a = QF(1.0f / row_a);
            int32_t v2 = (v * v) >> Q;
            int32_t bv = ((fy - belly_y) * inv_bel_y) >> Q;
            int32_t bv2 = (bv * bv) >> Q;
            uint8_t *mrow = &s_mask[y * W];
            uint8_t *frow = &s_fb[y * W];

            for (int x = x0; x <= x1; x++) {
                int32_t fx = x * ONE + ONE / 2;
                int32_t u = ((fx - bxq) * inv_a) >> Q;
                if (abs(u) > QF(1.12f)) continue;
                int32_t u2 = (u * u) >> Q;
                if (u2 + v2 <= ONE) {
                    mrow[x] = M_BODY;
                    int32_t bu = ((fx - bxq) * inv_bel_x) >> Q;
                    int32_t bd = ((bu * bu) >> Q) + bv2;
                    int32_t b = bayer_q(x, y);
                    if (bd < QF(0.84f) || (bd < QF(1.16f) && b < ((QF(1.16f) - bd) * 3))) {
                        frow[x] = shade_cream(bu, bv, x, y);
                    } else {
                        frow[x] = shade_fur(u, v, x, y, ox, oy, true);
                    }
                }
            }
        }
    }

    /* 5. Big squishy mochi chibi kitten head with puffy cheek tufts & cream lower face! */
    {
        int x0 = iround(k->hx - k->ha - 4), x1 = iround(k->hx + k->ha + 4);
        int y0 = iround(k->hy - k->hb - 3), y1 = iround(k->hy + k->hb + 3);
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 >= W) x1 = W - 1;
        if (y1 >= H) y1 = H - 1;
        if (x0 < bbox[0]) bbox[0] = x0;
        if (y0 < bbox[1]) bbox[1] = y0;
        if (x1 > bbox[2]) bbox[2] = x1;
        if (y1 > bbox[3]) bbox[3] = y1;

        int32_t hxq = QF(k->hx), hyq = QF(k->hy);
        int32_t inv_hb = QF(1.0f / k->hb);
        int32_t mzy = QF(k->hy + k->hb * 0.34f);
        int32_t inv_mzx = QF(1.0f / (k->ha * 0.88f));
        int32_t inv_mzy = QF(1.0f / (k->hb * 0.62f));

        for (int y = y0; y <= y1; y++) {
            int32_t fy = y * ONE + ONE / 2;
            int32_t v = ((fy - hyq) * inv_hb) >> Q;
            if (abs(v) > QF(1.16f)) continue;

            /* Fast LUT cheek profile (zero expf calls per frame). */
            int ci = (int)(((v + QF(1.2f)) * CHEEK_LUT_N) / QF(2.4f));
            if (ci < 0) ci = 0;
            if (ci > CHEEK_LUT_N) ci = CHEEK_LUT_N;
            float row_a = k->ha * ((float)s_cheek_scale[ci] / (float)ONE);
            int32_t inv_a = QF(1.0f / row_a);
            int32_t v2 = (v * v) >> Q;
            int32_t mv = ((fy - mzy) * inv_mzy) >> Q;
            int32_t mv2 = (mv * mv) >> Q;
            bool in_muzzle_y = (v > -QF(0.12f));
            bool in_tabby_y = (v > -QF(0.76f) && v < -QF(0.46f));
            uint8_t *mrow = &s_mask[y * W];
            uint8_t *frow = &s_fb[y * W];

            for (int x = x0; x <= x1; x++) {
                int32_t fx = x * ONE + ONE / 2;
                int32_t u = ((fx - hxq) * inv_a) >> Q;
                if (abs(u) > QF(1.14f)) continue;
                int32_t u2 = (u * u) >> Q;
                int32_t au = abs(u);

                int32_t crown_tuft = (v < -QF(0.84f) && au < QF(0.14f)) ? QF(0.12f) : 0;
                if (u2 + v2 <= ONE + crown_tuft) {
                    mrow[x] = M_HEAD;

                    if (in_muzzle_y) {
                        int32_t mu = ((fx - hxq) * inv_mzx) >> Q;
                        int32_t bridge = au < QF(0.28f) ? ((QF(0.28f) - au) >> 1) : 0;
                        int32_t md = ((mu * mu) >> Q) + mv2 - bridge;
                        int32_t b = bayer_q(x, y);
                        if (md < QF(0.76f) || (md < QF(1.10f) && b < ((QF(1.10f) - md) * 3))) {
                            frow[x] = shade_cream(mu, mv, x, y);
                            continue;
                        }
                    }
                    uint8_t c = shade_fur(u, v, x, y, ox, oy, true);
                    if (in_tabby_y) {
                        bool center_tick = au < QF(0.055f) && v > -QF(0.70f) && v < -QF(0.48f);
                        bool side_tick = au > QF(0.15f) && au < QF(0.22f) && v > -QF(0.68f) && v < -QF(0.50f);
                        if (center_tick || side_tick) {
                            c = C_BD;
                        }
                    }
                    frow[x] = c;
                }
            }
        }
    }

    /* 6. Front paws sit in front of the torso (and cheeks when raised!). */
    for (int a = 0; a < 2; a++) {
        int x0 = iround(paws[a].x - 5), x1 = iround(paws[a].x + 5);
        int y0 = iround(paws[a].y - 5), y1 = iround(paws[a].y + 5);
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 >= W) x1 = W - 1;
        if (y1 >= H) y1 = H - 1;
        if (x0 < bbox[0]) bbox[0] = x0;
        if (y0 < bbox[1]) bbox[1] = y0;
        if (x1 > bbox[2]) bbox[2] = x1;
        if (y1 > bbox[3]) bbox[3] = y1;

        for (int y = y0; y <= y1; y++) {
            int32_t fy = y * ONE + ONE / 2;
            uint8_t *mrow = &s_mask[y * W];
            uint8_t *frow = &s_fb[y * W];
            for (int x = x0; x <= x1; x++) {
                int32_t lx, ly;
                if (in_limb(&paw_q[a], x * ONE + ONE / 2, fy, &lx, &ly)) {
                    mrow[x] = M_PAW;
                    if (paw_q[a].show_pad && abs(lx) < QF(0.55f) && ly < QF(0.15f) && ly > -QF(0.58f)) {
                        frow[x] = (abs(lx) < QF(0.32f) && ly > -QF(0.30f)) ? C_BLUSHD : C_BLUSH;
                    } else if (ly > QF(0.20f)) {
                        frow[x] = shade_cream(lx, ly, x, y);
                    } else {
                        frow[x] = shade_fur(lx, ly, x, y, ox, oy, false);
                    }
                }
            }
        }
    }

    /* 7. Unified 1 px warm espresso outline bounded tightly to the kitten's bbox. */
    int ox0 = bbox[0], oy0 = bbox[1], ox1 = bbox[2], oy1 = bbox[3];
    for (int y = oy0; y <= oy1; y++) {
        const uint8_t *mrow = &s_mask[y * W];
        uint8_t *frow = &s_fb[y * W];
        for (int x = ox0; x <= ox1; x++) {
            uint8_t m = mrow[x];
            if (m == M_NONE) {
                continue;
            }
            uint8_t nb0 = (x + 1 < W) ? mrow[x + 1] : M_NONE;
            uint8_t nb1 = (x > 0) ? mrow[x - 1] : M_NONE;
            uint8_t nb2 = (y + 1 < H) ? mrow[x + W] : M_NONE;
            uint8_t nb3 = (y > 0) ? mrow[x - W] : M_NONE;
            if (nb0 == M_NONE || nb1 == M_NONE || nb2 == M_NONE || nb3 == M_NONE) {
                frow[x] = C_OUT;
                continue;
            }
            if (m == M_PAW) {
                if (nb0 == M_BODY || nb0 == M_HEAD || nb1 == M_BODY || nb1 == M_HEAD ||
                    nb2 == M_BODY || nb2 == M_HEAD || nb3 == M_BODY || nb3 == M_HEAD) {
                    frow[x] = C_OUT;
                }
            } else if (m == M_BODY) {
                if (nb0 == M_FOOT || nb0 == M_TAIL || nb1 == M_FOOT || nb1 == M_TAIL ||
                    nb2 == M_FOOT || nb2 == M_TAIL || nb3 == M_FOOT || nb3 == M_TAIL) {
                    frow[x] = C_OUT;
                }
            } else if (m == M_HEAD) {
                if (abs(x - ox) > 12 &&
                    (nb0 == M_EAR || nb1 == M_EAR || nb2 == M_EAR || nb3 == M_EAR)) {
                    frow[x] = C_OUT;
                } else if (y > oy + 7 &&
                           (nb0 == M_BODY || nb1 == M_BODY || nb2 == M_BODY || nb3 == M_BODY)) {
                    frow[x] = C_OUT2;
                }
            }
        }
    }
}

/* ---------------------------------------------------------------------------
 * Facial features: jeweled kawaii Abyssinian eyes, pink nose, :3 mouth, blush
 * ------------------------------------------------------------------------- */

typedef enum {
    EYES_NORMAL,
    EYES_WIDE,
    EYES_HAPPY,
    EYES_X,
} eye_style_t;

static void draw_eye(float ex, float ey, float openness, eye_style_t style,
                     float gx, float gy, bool right_eye)
{
    int cx = iround(ex + gx * 0.85f);
    int cy = iround(ey + gy * 0.65f);

    if (style == EYES_HAPPY) {
        static const char *const HAPPY[] = {
            ".####.",
            "##..##",
            "#....#"
        };
        stamp(HAPPY, 3, iround(ex) - 3, iround(ey) - 1, C_IRIS, C_SHINE, C_IRIS_GLOW);
        return;
    }

    if (style == EYES_X) {
        static const char *const FLUSTER_L[] = {
            "##...",
            "..##.",
            "...#.",
            "..##.",
            "##..."
        };
        static const char *const FLUSTER_R[] = {
            "...##",
            ".##..",
            ".#...",
            ".##..",
            "...##"
        };
        stamp(right_eye ? FLUSTER_R : FLUSTER_L, 5, iround(ex) - 2, iround(ey) - 2,
              C_IRIS, C_SHINE, C_IRIS_GLOW);
        return;
    }

    if (openness < 0.55f) {
        /* Gentle sleepy curved lids during blinks, boot wakeup, and goodbye fade. */
        static const char *const SHUT[] = {
            "#....#",
            ".####."
        };
        stamp(SHUT, 2, iround(ex) - 3, iround(ey) + 1, C_IRIS, C_SHINE, C_IRIS_GLOW);
        return;
    }

    if (openness < 0.84f) {
        /* Soft rounded half-lidded drowsy eye (never looks grumpy mid-blink or during OFF). */
        static const char *const SOFT[] = {
            ".####.",
            "#oo###",
            "#ggo##",
            ".#gg#."
        };
        stamp(SOFT, 4, cx - 3, cy - 1, C_IRIS, C_SHINE, C_IRIS_GLOW);
        return;
    }

    /* Big glossy jeweled Abyssinian kitten eyes with warm golden-amber lower iris gleam! */
    static const char *const NORMAL_L[] = {
        "..###.",
        "##oo##",
        ".#oo##",
        ".#####",
        ".#ggo#",
        "..#g#."
    };
    static const char *const NORMAL_R[] = {
        ".###..",
        "#oo###",
        "#oo##.",
        "#####.",
        "#ggo#.",
        ".#g#.."
    };
    static const char *const WIDE_L[] = {
        "..###.",
        "##oo##",
        ".#oo##",
        ".#####",
        ".#gg##",
        ".#ggo#",
        "..#g#."
    };
    static const char *const WIDE_R[] = {
        ".###..",
        "#oo###",
        "#oo##.",
        "#####.",
        "#gg##.",
        "#ggo#.",
        ".#g#.."
    };

    const char *const *rows = (style == EYES_WIDE)
        ? (right_eye ? WIDE_R : WIDE_L)
        : (right_eye ? NORMAL_R : NORMAL_L);
    int n = style == EYES_WIDE ? 7 : 6;
    int skip = iround((1.0f - openness) * (float)(n - 2));
    if (skip < 0) skip = 0;
    if (skip > n - 2) skip = n - 2;
    int top_y = cy - n / 2 + skip;
    stamp(rows + skip, n - skip, cx - 3, top_y, C_IRIS, skip > 1 ? C_IRIS : C_SHINE, C_IRIS_GLOW);
}

static void draw_blush(int x, int y, float strength, bool sparkly)
{
    static const char *const CHEEK[] = {
        ".###.",
        "#####",
        ".###."
    };
    for (int j = 0; j < 3; j++) {
        for (int i = 0; i < 5; i++) {
            if (CHEEK[j][i] != '#') {
                continue;
            }
            float b = bayer(x + i, y + j);
            if (b < strength) {
                uint8_t c = (j == 1 && i >= 1 && i <= 3 && b < strength * 0.55f) ? C_BLUSHD : C_BLUSH;
                px(x - 2 + i, y + j, c);
            }
        }
    }
    if (sparkly && strength > 0.72f) {
        /* Tiny soft white gloss pixel on rosy cheek for extra kawaii polish! */
        px(x - 1, y, C_SKINL);
    }
}

typedef enum {
    MOUTH_SMILE,
    MOUTH_O,
    MOUTH_HMM,
    MOUTH_TALK,
    MOUTH_GRIN,
    MOUTH_FLAT,
} mouth_t;

static void draw_nose_and_mouth(int x, int y, mouth_t m, float open)
{
    /* Cute tiny rose-pink inverted-triangle kitten nose! */
    px(x - 1, y - 2, C_NOSE);
    px(x,     y - 2, C_NOSE);
    px(x + 1, y - 2, C_NOSE);
    px(x,     y - 1, C_BLUSHD);

    switch (m) {
    case MOUTH_SMILE: {
        /* Classic adorable :3 / ω kitty smile! */
        static const char *const CAT_W[] = {
            "#.#.#",
            ".#.#."
        };
        stamp(CAT_W, 2, x - 2, y, C_MOUTH, C_MOUTH, C_MOUTH);
        break;
    }
    case MOUTH_O: {
        static const char *const O[] = {
            ".##.",
            "#oo#",
            ".##."
        };
        stamp(O, 3, x - 2, y, C_MOUTH, C_TONGUE, C_MOUTH);
        break;
    }
    case MOUTH_HMM: {
        static const char *const HMM[] = {
            "..##",
            "##.."
        };
        stamp(HMM, 2, x - 2, y, C_MOUTH, C_MOUTH, C_MOUTH);
        break;
    }
    case MOUTH_TALK: {
        if (open < 0.08f) {
            static const char *const CAT_W[] = {
                "#.#.#",
                ".#.#."
            };
            stamp(CAT_W, 2, x - 2, y, C_MOUTH, C_MOUTH, C_MOUTH);
            break;
        }
        int h = 2 + iround(clampf(open, 0.0f, 0.45f) * 4.2f);
        if (h > 4) h = 4;
        int w = h >= 3 ? 5 : 4;
        for (int j = 0; j < h; j++) {
            int inset = (j == 0 || j == h - 1) && h >= 3 ? 1 : 0;
            for (int i = inset; i < w - inset; i++) {
                bool tongue = h >= 3 && j >= h - 2 && j < h - 1 && i > inset && i < w - inset - 1;
                px(x - w / 2 + i, y + j, tongue ? C_TONGUE : C_MOUTH);
            }
        }
        break;
    }
    case MOUTH_GRIN: {
        /* Big joyful kitty open grin with pink tongue! */
        static const char *const GRIN[] = {
            "#.#.#",
            "#ooo#",
            ".###."
        };
        stamp(GRIN, 3, x - 2, y, C_MOUTH, C_TONGUE, C_MOUTH);
        break;
    }
    case MOUTH_FLAT: {
        static const char *const FLAT[] = {
            ".###.",
            "#...#"
        };
        stamp(FLAT, 2, x - 2, y, C_MOUTH, C_MOUTH, C_MOUTH);
        break;
    }
    }
}

/* ---------------------------------------------------------------------------
 * Scaling (nearest-neighbor with subtle pixel grid edge & repeated-row memcpy)
 * ------------------------------------------------------------------------- */

#define MAP_MAX 512
static uint8_t s_map[MAP_MAX];
static int s_size;

void muse_pixel_set_size(int px)
{
    if (px < 1) px = 1;
    s_size = px < MAP_MAX ? px : MAP_MAX;
    bool grid = s_size >= 3 * W;
    for (int i = 0; i < s_size; i++) {
        int cell = i * W / s_size;
        bool edge = grid && (i + 1) * W / s_size != cell;
        s_map[i] = (uint8_t)(cell | (edge ? 0x80u : 0u));
    }
}

void muse_pixel_scale(uint16_t *dst, int stride_px, int x0, int x1, int y0, int y1)
{
    int n = x1 - x0 + 1;
    if (n <= 0 || y1 < y0) {
        return;
    }
    const uint8_t *xmap = &s_map[x0];
    const uint16_t *prev = NULL;
    uint8_t prev_m = 0;
    for (int y = y0; y <= y1; y++, dst += stride_px) {
        uint8_t m = s_map[y];
        if (prev && m == prev_m) {
            memcpy(dst, prev, (size_t)n * sizeof(uint16_t));
            continue;
        }
        const uint8_t *row = &s_fb[(m & 0x7fu) * W];
        if (m & 0x80u) {
            for (int i = 0; i < n; i++) {
                dst[i] = s_pal_dim[row[xmap[i] & 0x7fu]];
            }
        } else {
            for (int i = 0; i < n; i++) {
                uint8_t xm = xmap[i];
                uint8_t c = row[xm & 0x7fu];
                dst[i] = (xm & 0x80u) ? s_pal_dim[c] : s_pal[c];
            }
        }
        prev = dst;
        prev_m = m;
    }
}

/* ---------------------------------------------------------------------------
 * Frame render
 * ------------------------------------------------------------------------- */

void muse_pixel_render(const muse_pose_t *p)
{
    static muse_speaking_t speech;
    static bool s_luts;
    if (!s_luts) {
        init_luts();
        s_luts = true;
    }

    float dt = s_eyes.last_t > 0.0f ? clampf(p->t - s_eyes.last_t, 0.0f, 0.2f) : 0.04f;
    s_eyes.last_t = p->t;

    muse_mode_t mode = (unsigned)p->mode < MUSE_MODE_COUNT ? p->mode : MUSE_MODE_IDLE;
    float fade = mode == MUSE_MODE_OFF ? clampf(1.0f - p->mode_t / 1.3f, 0.0f, 1.0f) : 1.0f;
    /* Ignore pet reaction in ERROR so error stays unmistakable. */
    float happy = mode == MUSE_MODE_ERROR ? 0.0f : clampf(p->happy, 0.0f, 1.0f);
    float level = clampf(p->level, 0.0f, 1.0f);
    float t = p->t;
    bool working = mode == MUSE_MODE_THINKING && p->working > 0.5f;

    muse_speaking_update(&speech, mode == MUSE_MODE_SPEAKING, dt, p->mode_t, level);
    update_palette(working ? &WORKING_SCHEME : &SCHEMES[mode], dt, fade);

    float ear_tw[2] = { 0.0f, 0.0f };
    float blink = eyes_update(p, dt, ear_tw);

    memset(s_fb, C_BG, sizeof(s_fb));

    /* ---- body motion & breathing ---- */
    float bob = 0.0f, lean = 0.0f, hop = 0.0f;
    float ear_perk = 0.0f;
    float tail_speed = 1.8f, tail_amp = 2.6f, tail_lift = 0.0f;

    switch (mode) {
    case MUSE_MODE_LISTENING:
        bob = sinf(t * 3.0f) * 0.55f - level * 0.8f;
        ear_perk = 0.95f + level * 0.35f;
        tail_speed = 2.8f;
        tail_amp = 1.6f;
        tail_lift = -0.8f;
        break;
    case MUSE_MODE_THINKING:
        if (working) {
            bob = sinf(t * 4.4f) * 0.45f;
            ear_perk = 0.35f;
            tail_speed = 2.5f;
            tail_amp = 1.6f;
        } else {
            bob = sinf(t * 2.2f) * 0.70f;
            lean = sinf(t * 1.25f) * 1.35f;
            ear_perk = 0.15f;
            ear_tw[1] += 0.35f;
            tail_speed = 1.4f;
            tail_amp = 3.0f;
        }
        break;
    case MUSE_MODE_SPEAKING:
        bob = sinf(t * 2.6f) * 0.28f - speech.energy * 0.65f;
        lean = (speech.lift[1] - speech.lift[0]) * 0.70f;
        ear_perk = 0.25f + speech.brow * 0.55f;
        tail_speed = 3.2f;
        tail_amp = 2.8f;
        tail_lift = 1.2f;
        break;
    case MUSE_MODE_ERROR:
        bob = 0.8f;
        lean = sinf(t * 20.0f) * (p->mode_t < 0.6f ? 1.4f : 0.0f);
        ear_perk = -1.0f;
        tail_speed = 0.8f;
        tail_amp = 0.6f;
        tail_lift = -3.8f;
        break;
    case MUSE_MODE_OFF:
        bob = 0.6f * (1.0f - fade);
        ear_perk = -0.65f * (1.0f - fade);
        tail_speed = 1.0f * fade;
        tail_amp = 1.2f * fade;
        tail_lift = -4.2f;
        break;
    default:
        bob = sinf(t * 1.9f) * 0.75f;
        break;
    }

    if (happy > 0.0f) {
        hop = fabsf(sinf(t * 9.0f)) * 3.4f * happy;
        ear_perk += 0.55f * happy * sinf(t * 9.0f);
        tail_speed = 8.5f;
        tail_amp = 3.8f;
        tail_lift = 2.6f * happy;
    }

    float boot = mode == MUSE_MODE_BOOT ? clampf(p->mode_t / 1.4f, 0.0f, 1.0f) : 1.0f;
    float pop = mode == MUSE_MODE_BOOT ? clampf(p->mode_t / 0.6f, 0.0f, 1.0f) : 1.0f;
    float squash = 1.0f - (1.0f - pop) * 0.34f + sinf(pop * 3.1415926f) * 0.06f;
    float breathe = sinf(t * 2.1f + 0.8f) * 0.03f;

    /* Chibi kitten proportions: big plush head (~31px wide) over petite plump body (~22px wide). */
    kitten_t k;
    k.ba = 11.2f * (1.0f + breathe) * (2.0f - squash);
    k.bb = 9.4f * (1.0f - breathe) * squash;
    k.bx = 30.5f + lean * 0.7f;
    k.by = 54.6f - k.bb + bob * 0.45f - hop;

    k.ha = 15.6f * (1.0f + breathe * 0.6f) * (2.0f - squash) + level * 0.45f;
    k.hb = 12.2f * (1.0f - breathe * 0.5f) * squash;
    k.hx = k.bx + lean * 0.45f;
    k.hy = k.by - k.bb - k.hb * 0.56f + bob * 0.35f;
    if (mode == MUSE_MODE_SPEAKING) {
        k.hy += speech.nod * 0.85f;
    }
    k.ear_perk = ear_perk;
    k.ear_tw[0] = ear_tw[0];
    k.ear_tw[1] = ear_tw[1];
    k.tail_phase = t * tail_speed;
    k.tail_amp = tail_amp;
    k.tail_lift = tail_lift;

    /* ---- background aura, rings, shadow, back sparkles ---- */
    float aura_r = 29.0f + level * 3.6f + sinf(t * 1.5f) * 1.0f;
    float aura_s = (0.72f * boot + level * 0.36f + happy * 0.25f) * fade;
    /* Skip the inner opaque head/body core to save aura cycles with zero visual change. */
    int skip_x0 = iround(k.bx - k.ba * 0.65f);
    int skip_x1 = iround(k.bx + k.ba * 0.65f);
    int skip_y0 = iround(k.hy - k.hb * 0.55f);
    int skip_y1 = iround(k.by + k.bb * 0.55f);
    draw_aura(32.0f, 35.0f, aura_r, aura_s, skip_x0, skip_x1, skip_y0, skip_y1);
    if (mode == MUSE_MODE_LISTENING) {
        draw_rings(k.hx, k.hy + 3.0f, t, level, 0.9f);
    } else if (mode == MUSE_MODE_SPEAKING) {
        draw_rings(k.hx, k.hy + 3.0f, t, level, 0.6f);
    }
    draw_shadow(k.bx + 1.0f, 57.5f, 12.5f - hop * 0.85f);

    float spk_speed = working ? 1.8f
                    : mode == MUSE_MODE_THINKING ? 2.6f
                    : mode == MUSE_MODE_LISTENING ? 1.2f
                    : mode == MUSE_MODE_SPEAKING ? 1.5f
                    : 0.6f;
    int spk_count = mode == MUSE_MODE_BOOT ? (int)(boot * 6.0f)
                  : working ? 3
                  : (int)(6.0f * fade);
    draw_sparkles(p, 32.0f, 34.0f, false, spk_speed, spk_count);

    /* ---- paws & feet ---- */
    float foot_y = k.by + k.bb - 0.6f + (happy > 0.0f ? hop * 0.28f : 0.0f);
    limb_t feet[2] = {
        { k.bx - 5.8f, foot_y, -0.14f, false },
        { k.bx + 5.8f, foot_y,  0.14f, false },
    };

    limb_t paws[2];
    float paw_rest_x = 6.8f;
    float paw_rest_y = k.by - 0.5f;
    float sway = sinf(t * 1.9f + 0.5f) * 0.08f;

    switch (mode) {
    case MUSE_MODE_LISTENING:
        /* Both paws lifted eagerly by the fluffy cheeks, showing pink paw pads! */
        paws[0] = (limb_t){ k.hx - k.ha + 1.4f, k.hy + 8.4f,  0.55f, true };
        paws[1] = (limb_t){ k.hx + k.ha - 1.4f, k.hy + 8.4f, -0.55f, true };
        break;
    case MUSE_MODE_THINKING:
        if (working) {
            /* Busy tapping on the mini keyboard in front! */
            float tap_l = fmaxf(0.0f, sinf(t * 11.0f)) * 1.7f;
            float tap_r = fmaxf(0.0f, -sinf(t * 11.0f)) * 1.7f;
            paws[0] = (limb_t){ k.bx - 4.6f, k.by + 0.6f - tap_l,  0.90f, false };
            paws[1] = (limb_t){ k.bx + 4.6f, k.by + 0.6f - tap_r, -0.90f, false };
        } else {
            /* One paw thoughtfully lifted to the chin. */
            paws[0] = (limb_t){ k.bx - paw_rest_x, paw_rest_y + 0.4f, -0.45f, false };
            paws[1] = (limb_t){ k.hx + 5.2f, k.hy + k.hb - 0.4f, -0.95f, true };
        }
        break;
    case MUSE_MODE_OFF: {
        float wave = sinf(t * 11.0f) * 0.35f * fade;
        paws[0] = (limb_t){ k.bx - paw_rest_x, paw_rest_y + 0.4f, -0.40f, false };
        paws[1] = (limb_t){ k.hx + k.ha + 0.4f, k.hy + 2.8f, -2.15f - wave, true };
        break;
    }
    case MUSE_MODE_SPEAKING:
        for (int i = 0; i < 2; i++) {
            float side = i ? 1.0f : -1.0f;
            float px_pos = k.bx + side * (paw_rest_x + 2.4f * speech.lift[i]
                         + 4.2f * speech.extend[i] - 2.6f * speech.inward[i]);
            float py_pos = paw_rest_y - speech.lift[i] * 7.5f - speech.extend[i] * 2.0f;
            float ang = side * (0.42f + speech.lift[i] * 0.95f) + speech.wrist[i];
            bool pad = speech.lift[i] > 0.35f || speech.extend[i] > 0.45f;
            paws[i] = (limb_t){ px_pos, py_pos, ang, pad };
        }
        break;
    case MUSE_MODE_ERROR:
        /* Flustered little startle paws pulled up near chest. */
        paws[0] = (limb_t){ k.bx - 7.4f, k.by - 2.8f,  0.65f, true };
        paws[1] = (limb_t){ k.bx + 7.4f, k.by - 2.8f, -0.65f, true };
        break;
    default:
        if (happy > 0.0f) {
            /* Joyful raised wiggling kitty paws clear of the rosy cheeks, showing pink beans! */
            float wig = sinf(t * 14.0f) * 0.28f;
            paws[0] = (limb_t){ k.hx - k.ha - 0.5f, k.hy + 5.2f - happy * 1.4f,  2.20f + wig, true };
            paws[1] = (limb_t){ k.hx + k.ha + 0.5f, k.hy + 5.2f - happy * 1.4f, -2.20f - wig, true };
        } else {
            /* Polite loafing/sitting kitten mittens tucked softly beside the cream chest. */
            paws[0] = (limb_t){ k.bx - paw_rest_x, paw_rest_y, -0.52f + sway, false };
            paws[1] = (limb_t){ k.bx + paw_rest_x, paw_rest_y,  0.52f - sway, false };
        }
        break;
    }

    /* Smooth paw transitions entering/leaving speaking (matches SDK choreography). */
    static limb_t previous_paws[2], from_paws[2];
    static muse_mode_t previous_mode;
    static float previous_t, arm_transition = 1.0f;
    if (previous_t > 0.0f && p->t - previous_t < 0.25f && mode != previous_mode &&
        (mode == MUSE_MODE_SPEAKING || previous_mode == MUSE_MODE_SPEAKING)) {
        memcpy(from_paws, previous_paws, sizeof(from_paws));
        arm_transition = 0.0f;
    }
    if (p->t - previous_t > 0.25f) {
        arm_transition = 1.0f;
    }
    if (arm_transition < 1.0f) {
        arm_transition = clampf(arm_transition + dt / 0.28f, 0.0f, 1.0f);
        float blend = muse_speak_ease(arm_transition);
        for (int i = 0; i < 2; i++) {
            paws[i].x = from_paws[i].x + (paws[i].x - from_paws[i].x) * blend;
            paws[i].y = from_paws[i].y + (paws[i].y - from_paws[i].y) * blend;
            paws[i].angle = from_paws[i].angle + (paws[i].angle - from_paws[i].angle) * blend;
        }
    }
    memcpy(previous_paws, paws, sizeof(previous_paws));
    previous_mode = mode;
    previous_t = p->t;

    /* Draw the kitten silhouette + shading + outlines. */
    draw_kitten(&k, paws, feet);

    /* ---- facial expression ---- */
    float eye_y = k.hy + 0.6f;
    float eye_dx = k.ha * 0.43f;
    eye_style_t style = EYES_NORMAL;
    float open = 1.0f - blink;
    mouth_t mouth = MOUTH_SMILE;
    float mouth_open = 0.0f;

    switch (mode) {
    case MUSE_MODE_BOOT:
        open = p->mode_t < 0.85f ? 0.0f : clampf((p->mode_t - 0.85f) / 0.30f, 0.0f, 1.0f);
        break;
    case MUSE_MODE_LISTENING:
        style = EYES_WIDE;
        mouth = MOUTH_O;
        break;
    case MUSE_MODE_THINKING:
        open *= working ? 1.0f : 0.88f;
        mouth = working ? MOUTH_SMILE : MOUTH_HMM;
        break;
    case MUSE_MODE_SPEAKING:
        mouth = MOUTH_TALK;
        mouth_open = clampf(speech.mouth * (speech.heard_voice ? 2.0f / 3.0f : 0.50f), 0.0f, 0.45f);
        if (speech.heard_voice && speech.quiet > 0.52f) {
            style = EYES_HAPPY;
            mouth = MOUTH_GRIN;
            mouth_open = 0.0f;
        } else if (mouth_open > 0.17f &&
                   (!speech.heard_voice || level < speech.energy * 0.8f)) {
            mouth = MOUTH_O;
        }
        if (speech.eye_wide > 0.4f) {
            style = EYES_WIDE;
        }
        break;
    case MUSE_MODE_ERROR:
        style = EYES_X;
        mouth = MOUTH_FLAT;
        break;
    case MUSE_MODE_OFF:
        open = clampf((1.0f - p->mode_t / 0.95f) * 1.4f, 0.0f, 1.0f);
        mouth = MOUTH_SMILE;
        break;
    default:
        break;
    }

    if (happy > 0.2f && mode != MUSE_MODE_ERROR) {
        style = EYES_HAPPY;
        mouth = MOUTH_GRIN;
    }

    float gaze_x = s_eyes.gx;
    if (mode == MUSE_MODE_SPEAKING) {
        gaze_x = clampf(gaze_x + speech.gaze, -1.0f, 1.0f);
    }

    draw_eye(k.hx - eye_dx, eye_y, open, style, gaze_x, s_eyes.gy, false);
    draw_eye(k.hx + eye_dx, eye_y, open, style, gaze_x, s_eyes.gy, true);

    /* Delicate expressive eyebrows for listening / thinking / working / speaking. */
    int bl = iround(k.hx - eye_dx), br = iround(k.hx + eye_dx), by = iround(eye_y) - 5;
    if (working) {
        px(bl - 1, by, C_BROW); px(bl, by, C_BROW);
        px(br, by, C_BROW);     px(br + 1, by, C_BROW);
    } else if (mode == MUSE_MODE_THINKING) {
        px(bl - 1, by + 1, C_BROW); px(bl, by + 1, C_BROW);
        px(br, by, C_BROW);         px(br + 1, by - 1, C_BROW);
    } else if (mode == MUSE_MODE_LISTENING) {
        px(bl - 1, by - 1, C_BROW); px(bl, by - 1, C_BROW);
        px(br, by - 1, C_BROW);     px(br + 1, by - 1, C_BROW);
    } else if (mode == MUSE_MODE_SPEAKING && speech.brow > 0.2f) {
        int raise = iround(speech.brow * 1.5f);
        px(bl - 1, by - raise, C_BROW); px(bl, by - raise, C_BROW);
        px(br, by - raise, C_BROW);     px(br + 1, by - raise, C_BROW);
    }

    /* Soft rosy strawberry-milk cheeks. */
    float blush = 0.62f + happy * 0.38f + (mode == MUSE_MODE_SPEAKING ? 0.14f : 0.0f);
    if (mode == MUSE_MODE_ERROR) {
        blush = 0.35f;
    }
    int blush_y = iround(eye_y + 3.0f);
    draw_blush(iround(k.hx - k.ha * 0.66f), blush_y, blush, happy > 0.2f || mode == MUSE_MODE_IDLE);
    draw_blush(iround(k.hx + k.ha * 0.66f), blush_y, blush, happy > 0.2f || mode == MUSE_MODE_IDLE);

    /* Cute pink nose & cat mouth. */
    draw_nose_and_mouth(iround(k.hx), iround(eye_y + 4.0f), mouth, mouth_open);

    /* ---- foreground sparkles & mode indicators ---- */
    draw_sparkles(p, 32.0f, 34.0f, true, spk_speed, spk_count);

    float top = k.hy - k.hb - 4.0f;
    if (mode == MUSE_MODE_LISTENING || mode == MUSE_MODE_SPEAKING) {
        draw_waves(k.hx, k.hy + 3.0f, k.ha, level, t);
    }
    if (working) {
        draw_keys(k.bx, k.by + 3.8f, t);
        draw_spinner(k.hx + 18.0f, top + 3.0f, t);
    } else if (mode == MUSE_MODE_THINKING) {
        draw_thought_dots(k.hx + 16.0f, top + 4.0f, t);
    }
    if (happy > 0.0f) {
        draw_hearts(k.hx, top + 3.0f, t, happy);
    }
    if (mode == MUSE_MODE_ERROR) {
        draw_alert(iround(k.hx + 19.0f), iround(top + 2.0f));
    }
}
