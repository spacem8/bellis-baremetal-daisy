/*
 * BellisRhythmSection — trommer (TDM) + sekvens (TES) grundlag fra sketch_mar20b.
 * Taktmotor: step_samples / step_counter / global_step + encTempo (BPM).
 * Euclidean: isEuclideanHit + lane pages + tdm/tes encodere.
 */
#ifndef BELLIS_RHYTHM_SECTION_H
#define BELLIS_RHYTHM_SECTION_H

#include <cstddef>
#include <cstdint>
#include "BellisPlayEncoders.h"

extern int bellis_current_mode;
constexpr int MODE_FOCUS_TDM = 0;
constexpr int MODE_FOCUS_TES = 1;

/** Encoder-objekter til rytme (encTempo, tdm*, tes*) er defineret i BellisPlayEncoders.cpp (samme som mar20b-arkivering). */

#ifndef BELLIS_TDM_EUCLID_STEPS
#define BELLIS_TDM_EUCLID_STEPS 32
#endif
#ifndef BELLIS_EUCLID_ROT_MAX
#define BELLIS_EUCLID_ROT_MAX (BELLIS_TDM_EUCLID_STEPS - 1)
#endif

bool isEuclideanHit(uint32_t step, int pulses, int steps);

extern int tdm_lane_page[4];
extern int tes_lane_page[4];
/** UI: MOM/FTG fokus — lag (1…3); i MOM/FTG/TDM/TES skifter ét tap alle kolonner (global lag). */
extern int mom_lane_page[4];
extern int ftg_lane_page[4];

extern int step_samples;
extern int step_counter;
extern volatile uint32_t global_step;

extern bool drum_active;
extern bool seq_active;

void bellisRhythmSectionInit();
void bellisRhythmSectionRecalcStepSamples();

/** Én gang pr. sample: step_counter++; ved wrap → global_step++, tap-tempo tick; returnerer true ved wrap. */
bool bellisRhythmSectionAdvanceOneSample();

/** Kald én gang pr. audio-blok når TDM/TES ikke kører pr. sample (n tap-advances). */
void bellisRhythmSectionOnAudioSamples(size_t n);

/** TES: samme formler som i sketch_mar20b MyCallback (s_steps / s_pulses fra tesDens). */
void bellisRhythmSectionComputeTesSteps(int s_steps[4], int s_pulses[4]);

/** TDM (Foundation): tap-drevet undermenu — density → designer → rotation. */
#define BELLIS_TDM_NAV_DENSITY 0
#define BELLIS_TDM_NAV_DESIGNER 1
#define BELLIS_TDM_NAV_ROTATION 2

/** TES: tap-drevet undermenu — density -> designer -> rotation. */
#define BELLIS_TES_NAV_DENSITY 0
#define BELLIS_TES_NAV_DESIGNER 1
#define BELLIS_TES_NAV_ROTATION 2

extern int bellis_tdm_nav_page;
extern int bellis_tdm_focus_lane;

extern int bellis_tes_nav_page;
extern int bellis_tes_focus_lane;

void bellisTdmNavReset(void);
/** Kald ved encoder-tryk i MODE_FOCUS_TDM. */
void bellisTdmNavOnTap(int encoder_idx);

void bellisTesNavReset(void);
/** Kald ved encoder-tryk i MODE_FOCUS_TES. */
void bellisTesNavOnTap(int encoder_idx);

#endif
