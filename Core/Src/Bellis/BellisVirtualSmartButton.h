/*
 * VirtualSmartButton — samme adfærd som sketch_mar20b (tap, lang hold, hold-tick).
 */
#ifndef BELLIS_VIRTUAL_SMART_BUTTON_H
#define BELLIS_VIRTUAL_SMART_BUTTON_H

#include <stdint.h>

/** Samme som sketch_mar20b VirtualSmartButton (20 ms). */
#ifndef BELLIS_VSB_DEBOUNCE_MS
#define BELLIS_VSB_DEBOUNCE_MS 20
#endif

class VirtualSmartButton {
public:
  bool state, lastState;
  uint32_t lastDebounceTime, pressTime, releaseTime, lastHoldTick;
  int clickCount;
  bool isHolding;
  void (*onTap)();
  void (*onDoubleTap)();
  void (*onPress)();
  void (*onHoldTick)();
  void (*onTapHoldTick)();
  void (*onLongHold)();

  VirtualSmartButton();
  void hardReset();
  void update(bool isPressed);
};

#endif
