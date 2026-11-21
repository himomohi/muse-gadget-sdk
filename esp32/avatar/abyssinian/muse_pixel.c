/* 포동포동한 아기 아비시니안. 작은 점눈과 둥근 볼, 짧은 발을 그린다. */
#include "muse_pixel.h"

#include <math.h>
#include <string.h>

enum {
    BACKGROUND, OUTLINE, FUR, GOLD, CREAM, MUZZLE, EAR, NOSE, BLUSH, MOUTH, HALO, COLORS
};

static const uint32_t coat[COLORS] = {
    [OUTLINE] = 0x805648, [FUR] = 0xe4ae85, [GOLD] = 0xffd1a3,
    [CREAM] = 0xffe5c6, [MUZZLE] = 0xfff1da, [EAR] = 0xf5b1b1,
    [NOSE] = 0xa4666b, [BLUSH] = 0xf3a4ac, [MOUTH] = 0x5b3b38,
};

static const uint32_t accent[MUSE_MODE_COUNT] = {
    [MUSE_MODE_BOOT] = 0xa9c0ff, [MUSE_MODE_IDLE] = 0xa77dff,
    [MUSE_MODE_LISTENING] = 0x5cb8ff, [MUSE_MODE_THINKING] = 0xe07bff,
    [MUSE_MODE_SPEAKING] = 0x6ff0bf, [MUSE_MODE_ERROR] = 0xff5c5c,
    [MUSE_MODE_OFF] = 0x7c72d0,
};

static uint8_t pixels[MUSE_PX_H][MUSE_PX_W];
static uint8_t map[512];
static uint16_t palette[COLORS];
static uint32_t background;

void muse_pixel_set_background(uint32_t rgb)
{
    background = rgb;
}

uint32_t muse_pixel_accent(muse_mode_t mode)
{
    return accent[(unsigned)mode < MUSE_MODE_COUNT ? mode : MUSE_MODE_IDLE];
}

static void pixel(int x, int y, uint8_t color)
{
    if ((unsigned)x < MUSE_PX_W && (unsigned)y < MUSE_PX_H) pixels[y][x] = color;
}

static void span(int x, int y, int half, uint8_t color)
{
    if ((unsigned)y >= MUSE_PX_H) return;
    int first = x - half < 0 ? 0 : x - half;
    int last = x + half >= MUSE_PX_W ? MUSE_PX_W - 1 : x + half;
    if (last >= first) memset(&pixels[y][first], color, (size_t)(last - first + 1));
}

static void ellipse(int x, int y, int rx, int ry, uint8_t color)
{
    const int xx = rx * rx;
    const int yy = ry * ry;
    const int limit = xx * yy;
    int half = rx;

    /* 중앙에서 끝으로 갈수록 폭이 줄어든다. 같은 폭을 위아래에 채운다. */
    span(x, y, half, color);
    for (int dy = 1; dy <= ry; ++dy) {
        int remaining = limit - dy * dy * xx;
        while (half * half * yy > remaining) --half;
        span(x, y - dy, half, color);
        span(x, y + dy, half, color);
    }
}

static void ear(int center, int side, int y)
{
    static const uint8_t width[] = { 1, 3, 4, 5, 5, 6, 6, 7, 7, 8, 8, 8, 9, 9, 9, 9 };
    for (int row = 0; row < (int)sizeof(width); ++row) {
        int x = center + side * (15 - row) / 4;
        int half = width[row];
        for (int dx = -half; dx <= half; ++dx) {
            uint8_t color = dx == -half || dx == half || row == 0 ? OUTLINE : GOLD;
            if (row >= 3 && dx > -half + 1 && dx < half - 1) {
                color = EAR;
            }
            pixel(x + dx, y + row, color);
        }
    }
}

static void eye(int x, int y, int look, bool closed)
{
    if (closed) {
        for (int i = -3; i <= 3; ++i) pixel(x + i, y - 1 + i * i / 5, MOUTH);
        return;
    }
    for (int row = -2; row <= 2; ++row) {
        int half = row * row < 4 ? 1 : 0;
        for (int col = -half; col <= half; ++col) pixel(x + look + col, y + row, MOUTH);
    }
}

static void heart(int x, int y)
{
    pixel(x - 1, y, BLUSH);
    pixel(x + 1, y, BLUSH);
    for (int i = -2; i <= 2; ++i) pixel(x + i, y + 1, BLUSH);
    for (int i = -1; i <= 1; ++i) pixel(x + i, y + 2, BLUSH);
    pixel(x, y + 3, BLUSH);
}

static uint16_t rgb565(uint32_t rgb, float light)
{
    unsigned r = (unsigned)(((rgb >> 16) & 255) * light);
    unsigned g = (unsigned)(((rgb >> 8) & 255) * light);
    unsigned b = (unsigned)((rgb & 255) * light);
    return (uint16_t)((r >> 3) << 11 | (g >> 2) << 5 | (b >> 3));
}

void muse_pixel_render(const muse_pose_t *pose)
{
    const muse_mode_t mode = pose->mode;
    float t = pose->t;
    float turn = pose->mode_t;
    float fade = mode == MUSE_MODE_OFF ? fmaxf(0, 1 - turn / 1.25f) : 1;
    int x = 31 + (mode == MUSE_MODE_THINKING ? (int)roundf(sinf(t * 1.8f) * 2) : 0);
    int y = 25 + (int)roundf(sinf(t * 2.2f)) - (int)roundf(pose->happy * fabsf(sinf(t * 9)) * 4);
    if (mode == MUSE_MODE_LISTENING) y -= (int)roundf(pose->level * 2);
    if (mode == MUSE_MODE_BOOT) y += (int)roundf(fmaxf(0, 8 - turn * 12));

    memset(pixels, BACKGROUND, sizeof(pixels));
    for (int i = 0; i < COLORS; ++i) palette[i] = rgb565(coat[i], fade);
    palette[BACKGROUND] = rgb565(background, 1);
    palette[HALO] = rgb565(muse_pixel_accent(mode), (0.34f + pose->level * 0.24f) * fade);
    for (int i = 0; i < 12; ++i) {
        float a = i * 0.5235988f + t * 0.25f;
        pixel(32 + (int)roundf(cosf(a) * 29), 32 + (int)roundf(sinf(a) * 29), HALO);
    }

    /* 말하거나 쓰다듬을 때 꼬리와 얼굴이 함께 반응한다. */
    int tip = 39 + (int)roundf(sinf(t * (2 + pose->happy * 4)) * 3);
    for (int i = 0; i <= 9; ++i) {
        ellipse(x + 14 + i, y + 25 - i * (y + 25 - tip) / 9, 3, 3, OUTLINE);
    }
    for (int i = 0; i <= 9; ++i) {
        ellipse(x + 14 + i, y + 25 - i * (y + 25 - tip) / 9, 2, 2, FUR);
    }
    ellipse(x + 23, tip, 2, 2, GOLD);
    ellipse(x, y + 19, 15, 11, OUTLINE);
    ellipse(x, y + 19, 14, 10, GOLD);
    ellipse(x, y + 22, 9, 6, MUZZLE);
    for (int side = -1; side <= 1; side += 2) {
        ellipse(x + side * 7, y + 28, 5, 3, OUTLINE);
        ellipse(x + side * 7, y + 28, 4, 2, CREAM);
        ear(x + side * 13, side, y - 19);
    }

    ellipse(x, y, 23, 17, OUTLINE);
    ellipse(x, y, 22, 16, GOLD);
    for (int i = -1; i <= 1; ++i) {
        ellipse(x + i * 4, y - 12, 1, 2, FUR);
    }
    ellipse(x, y + 6, 18, 9, CREAM);
    bool closed = mode == MUSE_MODE_OFF || (mode == MUSE_MODE_BOOT && turn < 0.45f) ||
                  pose->happy > 0.45f || fmodf(t + 0.6f, 4.2f) < 0.14f;
    int look = mode == MUSE_MODE_THINKING ? 1 : 0;
    eye(x - 9, y + 1, look, closed);
    eye(x + 9, y + 1, look, closed);
    pixel(x, y + 6, NOSE);
    if (mode == MUSE_MODE_SPEAKING) {
        ellipse(x, y + 9, 2, 1 + (int)roundf(pose->level * 2), MOUTH);
    } else {
        for (int i = -2; i <= 2; ++i) {
            pixel(x + i, y + 8 + (i == -1 || i == 1), MOUTH);
        }
    }
    for (int side = -1; side <= 1; side += 2) {
        ellipse(x + side * 14, y + 6, 4, 2, BLUSH);
    }
    if (pose->happy > 0.45f && mode != MUSE_MODE_OFF) {
        heart(x + 26, y - 3);
        heart(x - 26, y + 2);
    }
}

void muse_pixel_set_size(int size)
{
    if (size > (int)sizeof(map)) size = sizeof(map);
    for (int i = 0; i < size; ++i) map[i] = (uint8_t)(i * MUSE_PX_W / size);
}

void muse_pixel_scale(uint16_t *dst, int stride_px, int x0, int x1, int y0, int y1)
{
    for (int y = y0; y <= y1; ++y, dst += stride_px) {
        if (y > y0 && map[y] == map[y - 1]) {
            memcpy(dst, dst - stride_px, (size_t)(x1 - x0 + 1) * sizeof(*dst));
        } else {
            const uint8_t *row = pixels[map[y]];
            for (int x = x0; x <= x1; ++x) dst[x - x0] = palette[row[map[x]]];
        }
    }
}
