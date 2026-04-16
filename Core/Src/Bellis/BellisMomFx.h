/*
 * MOM — samlet stereo-lydkæde (gren A–D). ENC1…4 = kolonner; lag 1…3 = rækker i BellisMenu.
 * Grene A/B kører på hele summen (guitar + TDM + TES + freeze) når grene er tændt; slå fra med BELLIS_MOM_BRANCH_*.
 */
#ifndef BELLIS_MOM_FX_H
#define BELLIS_MOM_FX_H

#include "main.h"
#include <cstddef>
#include <cstdint>

void bellisMomFxInit(float sample_rate_hz);
/** In-place stereo: l/r typisk ens efter mono play-bus, MOM tilføjer bredde pr. gren. */
void bellisMomFxStereoProcess(float& l, float& r);
/** DSP API consistency: block stereo in-place processor (non-interleaved). */
void bellisMomFxStereoProcessBlock(float* l, float* r, size_t frames);

#endif
