#ifndef BELLIS_LEDS_H
#define BELLIS_LEDS_H

#include <Arduino.h>
#if __has_include("hal_conf_extra.h")
#include "hal_conf_extra.h"
#endif

// Må ikke være samme D-pin som ENC1..4 A/B/SW (ENC3_A = D11, ENC3_B = D12, …).
// Tidligere default 11 ødelagde ENC3 drej — brug en fri GPIO (fx D10 hvis ledig på dit board).
#ifndef BELLIS_LED_PIN
#define BELLIS_LED_PIN 10
#endif

// 0..255 PWM level used at boot/idle (128 ~= 50%).
#ifndef BELLIS_LED_BOOT_LEVEL
#define BELLIS_LED_BOOT_LEVEL 0
#endif

void bellisLedsInit();
void bellisLedsLoopPoll(bool flash_limit_led);

#endif

