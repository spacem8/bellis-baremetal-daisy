#include "BellisVirtualSmartButton.h"
#include "main.h"

VirtualSmartButton::VirtualSmartButton()
    : state(false),
      lastState(false),
      lastDebounceTime(0U),
      pressTime(0U),
      releaseTime(0U),
      lastHoldTick(0U),
      clickCount(0),
      isHolding(false),
      onTap(nullptr),
      onDoubleTap(nullptr),
      onPress(nullptr),
      onHoldTick(nullptr),
      onTapHoldTick(nullptr),
      onLongHold(nullptr) {}

void VirtualSmartButton::hardReset() {
  state = false;
  lastState = false;
  lastDebounceTime = 0U;
  pressTime = 0U;
  releaseTime = 0U;
  lastHoldTick = 0U;
  clickCount = 0;
  isHolding = false;
}

void VirtualSmartButton::update(bool isPressed) {
  const uint32_t now = HAL_GetTick();
  if (isPressed != lastState) lastDebounceTime = now;
  if ((now - lastDebounceTime) > (uint32_t)BELLIS_VSB_DEBOUNCE_MS) {
    if (isPressed != state) {
      state = isPressed;
      if (state) {
        pressTime = now;
        isHolding = false;
        if (onPress) onPress();
      } else {
        releaseTime = now;
        if (!isHolding) clickCount++;
      }
    }
  }
  lastState = isPressed;
  if (state) {
    if (!isHolding && (now - pressTime > 400U)) {
      isHolding = true;
      lastHoldTick = now;
      if (clickCount == 0 && onLongHold)
        onLongHold();
      else if (clickCount == 0 && onHoldTick)
        onHoldTick();
      else if (clickCount == 1 && onTapHoldTick)
        onTapHoldTick();
      clickCount = 0;
    }
    if (isHolding && (now - lastHoldTick > 50U)) {
      lastHoldTick = now;
      if (onHoldTick) onHoldTick();
    }
  }
  // Efter sidste slip: ét tryk -> onTap; to hurtige slip -> onDoubleTap (kun hvis sat).
  if (!state && clickCount > 0 && (now - releaseTime > 300U)) {
    if (clickCount == 1 && onTap) onTap();
    else if (clickCount >= 2 && onDoubleTap)
      onDoubleTap();
    else if (clickCount >= 2 && !onDoubleTap && onTap)
      onTap();
    clickCount = 0;
  }
}
