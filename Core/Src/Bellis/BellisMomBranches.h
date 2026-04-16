#ifndef BELLIS_MOM_BRANCHES_H
#define BELLIS_MOM_BRANCHES_H

#include "main.h"
#include <cstdint>

void bellisMomBranchAInit(float sample_rate_hz);
float bellisMomBranchAProcess(float x);

void bellisMomBranchBInit(float sample_rate_hz);
float bellisMomBranchBProcess(float x);

#endif
