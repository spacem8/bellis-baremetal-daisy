/*
 * BellisMenu — encoder tap / long-hold + fokus-menu (Serial).
 */
#ifndef BELLIS_MENU_H
#define BELLIS_MENU_H

#include "main.h"
#include <cstdint>
#include "BellisRhythmSection.h"

/** Efter DFU/USB-reset: ignorér fokus-taps i dette vindue så phantom tryk ikke hopper væk fra PLAY. */
#ifndef BELLIS_MENU_BOOT_FOCUS_SUPPRESS_MS
#define BELLIS_MENU_BOOT_FOCUS_SUPPRESS_MS 900u
#endif

using SystemMode = int;
constexpr int MODE_SETUP = 2;
constexpr int MODE_PLAY = 3;
constexpr int MODE_FOCUS_MOM = 4;
constexpr int MODE_FOCUS_FTG = 5;

extern int bellis_current_mode;
extern uint32_t bellis_suppress_focus_until_ms;
/** Sidste encoder (0..3) der sendte os tilbage til PLAY via long-hold; -1 hvis ukendt. */
extern int bellis_last_play_return_encoder;
/** Sidste encoder (0..3) der blev brugt via tap/hold/turn-intention i UI. */
extern int bellis_last_ui_encoder;

void bellisReturnToPlayMode();
void bellisEnterFocusMode(uint8_t target_raw);
void bellisHandleEncoderTap(int encoder_idx, uint8_t target_mode_raw);
bool bellisTapFocusSuppressed();

void bellisMenuInit();
/** Kald fra loop efter bellisInputsPoll(). */
void bellisMenuPollEncoders();

#endif
