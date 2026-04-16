/*
 * BellisTapTempo — tap-tempo på fod (mar20b: stort set btnDrums = ring uden tip).
 *
 * BELLIS_FS2_TAP_USE_SEQ: 0 = ring uden tip (standard mar20b-kabel til btnDrums).
 *                        1 = tip+ring (hvis din “FS2” kun lukker begge).
 * Tap registreres på STIGENDE kant (stomp ned) — mere pålideligt end onPress-debounce alene.
 */
#ifndef BELLIS_TAP_TEMPO_H
#define BELLIS_TAP_TEMPO_H

#include <cstdint>

#ifndef BELLIS_FS2_TAP_USE_SEQ
#define BELLIS_FS2_TAP_USE_SEQ 0
#endif

void bellisTapTempoInit();
/** Efter bellisInputsPoll(): ramp + stigende-kant tap på valgt FS-kombi. */
void bellisTapTempoLoopPoll();
/** Kald fra lyd efter takttælling (BellisRhythmSection). */
void bellisTapTempoOnClockTick();

#endif
