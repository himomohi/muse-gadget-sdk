/* Copyright (c) Meta Platforms, Inc. and affiliates. Licensed under Apache-2.0. */
#pragma once
#include "lvgl.h"
#include "muse_locale.h"

#if CONFIG_MUSE_LANGUAGE_KOREAN
const lv_font_t *muse_locale_font(const lv_font_t *font);
#else
static inline const lv_font_t *muse_locale_font(const lv_font_t *font) { return font; }
#endif
