#ifndef BELLIS_DRUM_SYNTH_H
#define BELLIS_DRUM_SYNTH_H

#include <cstddef>
#include <cstdint>

/** Kald én gang efter kendt sample rate (fx fra bellisStemsInit). */
void bellisDrumSynthInit(float sample_rate_hz);

/** Trigges fra samme sted som bellisDrumSdTrig* (lane 0..3). */
void bellisDrumSynthTrig(int lane);

/** Én sample for én bane (0..3) — kald fire gange pr. sample som bellisDrumSdStep*. */
float bellisDrumSynthStepLane(int lane);
/** DSP API consistency: render all 4 lanes for one frame. */
void bellisDrumSynthProcessFrame(float out_lanes[4]);
/** DSP API consistency: render all 4 lanes for a frame block (interleaved lanes). */
void bellisDrumSynthProcessBlock(float* out_interleaved_lanes, size_t frames);

#endif
