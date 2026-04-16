/*
 * APA106 (NeoPixel/WS2812) — menu-farve + encoder-lysstyrke (foundation).
 *
 * NeoPixel-opsætning matcher sketch_apa106_buf_test: samme makroer i hal_conf_extra.h
 * (APA106_DATA_PIN, APA106_NUM, APA106_COLOR_ORDER, APA106_TRY_KHZ400, APA106_POST_SHOW_DELAY_US).
 */
#ifndef BELLIS_APA106_LEDS_H
#define BELLIS_APA106_LEDS_H

#if __has_include("hal_conf_extra.h")
#include "hal_conf_extra.h"
#endif

#ifndef BELLIS_APA106_ENABLE
#define BELLIS_APA106_ENABLE 1
#endif

/* Legacy navne — mappes til sketch_apa106-konfig hvis APA106_* ikke er sat. */
#ifdef BELLIS_APA106_PIN
#ifndef APA106_DATA_PIN
#define APA106_DATA_PIN BELLIS_APA106_PIN
#endif
#endif
#ifdef BELLIS_APA106_NUM
#ifndef APA106_NUM
#define APA106_NUM BELLIS_APA106_NUM
#endif
#endif

#ifndef APA106_DATA_PIN
#define APA106_DATA_PIN 10
#endif
#ifndef APA106_NUM
#define APA106_NUM 4
#endif
#ifndef APA106_TRY_KHZ400
#define APA106_TRY_KHZ400 0
#endif
#ifndef APA106_POST_SHOW_DELAY_US
#define APA106_POST_SHOW_DELAY_US 300
#endif

/** 0.70 → maks ~70% af fuld kanal (menu-prompt). */
#ifndef BELLIS_APA106_MAX_BRIGHTNESS
#define BELLIS_APA106_MAX_BRIGHTNESS 0.70f
#endif

/** Gulv (0–255) for kanaler der er “på” i basis-farven. */
#ifndef BELLIS_APA106_MIN_GLOW
#define BELLIS_APA106_MIN_GLOW 5
#endif

/** Min. ms mellem strip.show() i loop (foundation kalder loop ofte — undgå at spamme WS2812). */
#ifndef BELLIS_APA106_POLL_MIN_MS
#define BELLIS_APA106_POLL_MIN_MS 20
#endif

void bellisApa106LedsInit();
/** Ved encoder min/max: kort “drop” (alle LED slukket), ikke hvid blink. */
void bellisApa106LedsPoll(bool limit_hit_flash);

#endif
