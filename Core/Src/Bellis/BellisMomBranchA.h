/*
 * MOM Delay (single engine):
 * Layer 1 ENC1..4 = Delay vol / time / feedback / flutter.
 * Tempo-synced to master tempo with dotted-8th base.
 */
#ifndef BELLIS_MOM_BRANCH_A_H
#define BELLIS_MOM_BRANCH_A_H

#include "main.h"
#include <cstdint>

void bellisMomBranchAInit(float sample_rate_hz);
float bellisMomBranchAProcess(float x);

#endif
