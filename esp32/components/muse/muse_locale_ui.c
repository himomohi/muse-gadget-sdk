/* Copyright (c) Meta Platforms, Inc. and affiliates. Licensed under Apache-2.0. */
/* 한국어 글꼴을 기존 글꼴의 대체 글꼴로 연결한다. */
#include "muse_locale_ui.h"

#if CONFIG_MUSE_LANGUAGE_KOREAN
LV_FONT_DECLARE(muse_font_ko_ui_20)
LV_FONT_DECLARE(muse_font_ko_24)
LV_FONT_DECLARE(muse_font_cjk_16)

const lv_font_t *muse_locale_font(const lv_font_t *font)
{
    static struct {
        const lv_font_t *source;
        lv_font_t primary;
        lv_font_t korean;
        lv_font_t original;
        lv_font_t cjk;
    } cache[24];
    if (!font) return font;
    for (size_t i = 0; i < sizeof(cache) / sizeof(cache[0]); ++i) {
        if (font == &cache[i].primary || cache[i].source == font) return &cache[i].primary;
        if (!cache[i].source) {
            cache[i].source = font;
            /* Compact 16 px UI fonts need the 26 px line, not a 30 px line
             * that overlaps the narrow-panel text field below its title. */
            cache[i].primary = font->line_height <= 20 ? muse_font_ko_ui_20 : muse_font_ko_24;
            cache[i].korean = muse_font_ko_24;
            cache[i].original = *font;
            cache[i].cjk = muse_font_cjk_16;
            cache[i].cjk.fallback = font->fallback == &muse_font_cjk_16 ? NULL : font->fallback;
            cache[i].original.fallback = &cache[i].cjk;
            cache[i].korean.fallback = &cache[i].original;
            cache[i].primary.fallback = &cache[i].korean;
            return &cache[i].primary;
        }
    }
    return font;
}
#endif
