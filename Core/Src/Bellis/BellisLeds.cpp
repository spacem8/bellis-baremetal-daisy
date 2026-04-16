#include "BellisLeds.h"

static unsigned long s_flash_off_at = 0;

static inline void setIdleLevel() {
  analogWrite(BELLIS_LED_PIN, BELLIS_LED_BOOT_LEVEL);
}

void bellisLedsInit() {
  pinMode(BELLIS_LED_PIN, OUTPUT);
  setIdleLevel();
}

void bellisLedsLoopPoll(bool flash_limit_led) {
  unsigned long now = millis();
  if (flash_limit_led) {
    analogWrite(BELLIS_LED_PIN, 255);
    s_flash_off_at = now + 40u;
  }
  if (s_flash_off_at != 0 && now >= s_flash_off_at) {
    s_flash_off_at = 0;
    setIdleLevel();
  }
}

