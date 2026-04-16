/*
 * MOM gren B (ENC2): tape delay — grundtid i 1/16-noter (encTempo), flutter (wow), feedback + lavpas.
 */
#ifndef BELLIS_MOM_BRANCH_B_H
#define BELLIS_MOM_BRANCH_B_H

#include "main.h"
#include <cstdint>

void bellisMomBranchBInit(float sample_rate_hz);
float bellisMomBranchBProcess(float x);

#endif
