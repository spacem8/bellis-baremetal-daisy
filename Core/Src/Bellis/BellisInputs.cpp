#include "BellisInputs.h"
#include "main.h"

static bool s_tip_down = false;
static bool s_ring_down = false;

static bool readActiveLow(GPIO_TypeDef* port, uint16_t pin) {
  return HAL_GPIO_ReadPin(port, pin) == GPIO_PIN_RESET;
}

void bellisInputsInit() {
  // GPIO init is owned by CubeMX-generated MX_GPIO_Init().
}

void bellisInputsPoll() {
  s_tip_down = readActiveLow(FOOTSWITCH_TIP_PORT, FOOTSWITCH_TIP_PIN);
  s_ring_down = readActiveLow(FOOTSWITCH_RING_PORT, FOOTSWITCH_RING_PIN);
}

void bellisInputsUpdate() {
  bellisInputsPoll();
}

bool bellisFsRawTip() {
#if BELLIS_FS_SWAP_TIP_RING
  return s_ring_down;
#else
  return s_tip_down;
#endif
}

bool bellisFsRawRing() {
#if BELLIS_FS_SWAP_TIP_RING
  return s_tip_down;
#else
  return s_ring_down;
#endif
}

bool bellisFsComboFreeze() {
  const bool tip = bellisFsRawTip();
  const bool ring = bellisFsRawRing();
  return tip && !ring;
}

bool bellisFsComboDrums() {
  const bool tip = bellisFsRawTip();
  const bool ring = bellisFsRawRing();
  return ring && !tip;
}

bool bellisFsComboSeq() {
  return bellisFsRawTip() && bellisFsRawRing();
}

bool bellisEncSwDown(unsigned idx) {
  switch (idx) {
    case 0: return readActiveLow(ENCODER1_SW_PORT, ENCODER1_SW_PIN);
    case 1: return readActiveLow(ENCODER2_SW_PORT, ENCODER2_SW_PIN);
    case 2: return readActiveLow(ENCODER3_SW_PORT, ENCODER3_SW_PIN);
    case 3: return readActiveLow(ENCODER4_SW_PORT, ENCODER4_SW_PIN);
    default: return false;
  }
}
