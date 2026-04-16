/*
 * APA106 LED feedback — integreret med Bellis mode/lane state.
 */
#include "BellisApa106Leds.h"

#if BELLIS_APA106_ENABLE

#include "main.h"
#include "spi.h"
#include "core_cm7.h"
#include "BellisRhythmSection.h"
#include "BellisPlayEncoders.h"
#include "BellisInputs.h"
#include <math.h>

// Legacy BellisMenu fallback symbols for standalone LED driver bring-up.
#ifndef MODE_SETUP
#define MODE_SETUP 2
#endif
#ifndef MODE_PLAY
#define MODE_PLAY 3
#endif
#ifndef MODE_FOCUS_MOM
#define MODE_FOCUS_MOM 4
#endif
#ifndef MODE_FOCUS_FTG
#define MODE_FOCUS_FTG 5
#endif
#ifndef BELLIS_DRUM_SAMPLES_MODE
#define BELLIS_DRUM_SAMPLES_MODE 0
#endif

int bellis_current_mode __attribute__((weak)) = MODE_PLAY;
int bellis_last_ui_encoder __attribute__((weak)) = -1;

static uint32_t s_last_poll_show_ms = 0;
static int s_active_enc = 0;
static uint8_t s_led_rgb[APA106_NUM * 3];
// Compile-time fallback switch: 1 = bit-bang (NeoPixel-like), 0 = SPI symbol driver.
#define APA106_USE_BITBANG_FALLBACK 1
static constexpr uint32_t kApa106DataBytes = (APA106_NUM * 24U);
static constexpr uint32_t kApa106ResetBytes = 300U;
static constexpr uint32_t kApa106SpiBytes = kApa106DataBytes + kApa106ResetBytes;
#if !APA106_USE_BITBANG_FALLBACK
__attribute__((aligned(32))) static uint8_t spi_buffer[kApa106SpiBytes];
static uint8_t s_symbol0 = 0xC0;
static uint8_t s_symbol1 = 0xFC;
#endif
static bool s_data_pin_forced_gpio_low = false;
static float s_prev_enc_norm[APA106_NUM] = {0.f, 0.f, 0.f, 0.f};
static float s_prev_enc_delta[APA106_NUM] = {0.f, 0.f, 0.f, 0.f};
static bool s_prev_enc_sw_down[APA106_NUM] = {false, false, false, false};
static bool s_activity_state_initialized = false;
static int s_prev_menu_ui_encoder = -2;

static inline void apa106DelayCycles(uint32_t cycles) {
  if ((DWT->CTRL & DWT_CTRL_CYCCNTENA_Msk) == 0U) {
    // Fallback if cycle counter is unavailable: coarse delay loop.
    for (volatile uint32_t i = 0; i < (cycles / 4U); i++) {
      __NOP();
    }
    return;
  }
  const uint32_t start = DWT->CYCCNT;
  while ((uint32_t)(DWT->CYCCNT - start) < cycles) {
    __NOP();
  }
}

static void apa106EnableCycleCounter() {
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  // Cortex-M7 may lock DWT writes unless LAR is unlocked first.
  *((volatile uint32_t *)0xE0001FB0UL) = 0xC5ACCE55UL;
  DWT->CYCCNT = 0;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

static inline void apa106BitBangWriteBit(bool one) {
  // Tuned for -Og build overhead on H750: keep '0' HIGH very short
  // so it cannot be misread as '1' (white-lock symptom).
  static constexpr uint32_t kT0H = 36U;
  static constexpr uint32_t kT0L = 564U;
  static constexpr uint32_t kT1H = 228U;
  static constexpr uint32_t kT1L = 372U;

  APA106_DATA_GPIO_Port->BSRR = (uint32_t)APA106_DATA_Pin; // HIGH
  if (one) {
    apa106DelayCycles(kT1H);
    APA106_DATA_GPIO_Port->BSRR = ((uint32_t)APA106_DATA_Pin << 16U); // LOW
    apa106DelayCycles(kT1L);
  } else {
    apa106DelayCycles(kT0H);
    APA106_DATA_GPIO_Port->BSRR = ((uint32_t)APA106_DATA_Pin << 16U); // LOW
    apa106DelayCycles(kT0L);
  }
}

#if !APA106_USE_BITBANG_FALLBACK
static void apa106SetDataPinSpiMode() {
  if (!s_data_pin_forced_gpio_low) {
    return;
  }

  GPIO_InitTypeDef gpio_init = {0};
  gpio_init.Pin = APA106_DATA_Pin;
  gpio_init.Mode = GPIO_MODE_AF_PP;
  gpio_init.Pull = GPIO_PULLDOWN;
  gpio_init.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  gpio_init.Alternate = GPIO_AF5_SPI1;
  HAL_GPIO_Init(APA106_DATA_GPIO_Port, &gpio_init);
  s_data_pin_forced_gpio_low = false;
}
#endif

static void apa106ForceDataPinLowAsGpio() {
  GPIO_InitTypeDef gpio_init = {0};
  gpio_init.Pin = APA106_DATA_Pin;
  gpio_init.Mode = GPIO_MODE_OUTPUT_PP;
  gpio_init.Pull = GPIO_NOPULL;
  gpio_init.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  HAL_GPIO_Init(APA106_DATA_GPIO_Port, &gpio_init);
  HAL_GPIO_WritePin(APA106_DATA_GPIO_Port, APA106_DATA_Pin, GPIO_PIN_RESET);
  s_data_pin_forced_gpio_low = true;
}

static void apa106SetPixelColor(int idx, uint8_t r, uint8_t g, uint8_t b) {
  if (idx < 0 || idx >= APA106_NUM) {
    return;
  }
  const int base = idx * 3;
  s_led_rgb[base + 0] = r;
  s_led_rgb[base + 1] = g;
  s_led_rgb[base + 2] = b;
}

static float norm_vel(const VelocityEncoder& e) {
  float span = e.max_val - e.min_val;
  if (span < 1e-9f) {
    return 0.f;
  }
  float t = (e.value - e.min_val) / span;
  if (t < 0.f) {
    return 0.f;
  }
  if (t > 1.f) {
    return 1.f;
  }
  return t;
}

static float norm_int(const IntegerEncoder& e) {
  float span = (float)(e.max_val - e.min_val);
  if (span < 1e-9f) {
    return 0.f;
  }
  float t = ((float)(e.value - e.min_val)) / span;
  if (t < 0.f) {
    return 0.f;
  }
  if (t > 1.f) {
    return 1.f;
  }
  return t;
}

/** squared gamma + cap + per-kanal MIN_GLOW når base > 0 */
static void bellisApa106RgbFromBaseAndValue(int active_enc_idx, uint8_t base_r, uint8_t base_g, uint8_t base_b, float v01,
                                           uint8_t* out_r, uint8_t* out_g, uint8_t* out_b) {
  if (v01 < 0.f) {
    v01 = 0.f;
  } else if (v01 > 1.f) {
    v01 = 1.f;
  }
  const float g = v01 * v01;
  const float mn = (float)BELLIS_APA106_MIN_GLOW / 255.f;
  float max_global = (BELLIS_APA106_MAX_BRIGHTNESS < 0.60f) ? BELLIS_APA106_MAX_BRIGHTNESS : 0.60f;
  /* MOM reverb-layer (pink/cyan prompt): 20% lavere max for mindre strøm / DAC-dip. */
  if (bellis_current_mode == MODE_FOCUS_MOM) {
    int ei = active_enc_idx;
    if (ei < 0) ei = 0;
    if (ei > 3) ei = 3;
    if (mom_lane_page[ei] == 2) {
      max_global *= 0.80f;
    }
  }
  if (bellis_current_mode == MODE_PLAY) {
    /* PLAY: lavt loft — mindre strøm → mindre hørbar forsyningsspændings-dip på udgangen. */
    const float play_cap = 0.22f;
    if (max_global > play_cap) {
      max_global = play_cap;
    }
    /* PLAY: ved nul værdi skal LED være helt slukket (ingen min-glow). */
    if (v01 <= 0.0001f) {
      *out_r = 0;
      *out_g = 0;
      *out_b = 0;
      return;
    }
  }
  const float s = mn + g * (max_global - mn);

  auto ch = [s](uint8_t base) -> uint8_t {
    if (base == 0) {
      return 0;
    }
    float x = (float)base * s;
    if (x < (float)BELLIS_APA106_MIN_GLOW) {
      x = (float)BELLIS_APA106_MIN_GLOW;
    }
    if (x > 255.f) {
      x = 255.f;
    }
    return (uint8_t)lrintf(x);
  };

  *out_r = ch(base_r);
  *out_g = ch(base_g);
  *out_b = ch(base_b);
}

static void base_rgb_for_mode(int ui_mode, int active_enc_idx, uint8_t* br, uint8_t* bg, uint8_t* bb) {
  switch (ui_mode) {
    case MODE_SETUP:
      *br = 255;
      *bg = 180;
      *bb = 120;
      return;
    case MODE_PLAY:
      *br = 168;
      *bg = 124;
      *bb = 88;
      return;
    case MODE_FOCUS_MOM: {
      /* Samme layer for alle encodere — brug aktiv kolonne så farve matcher den du kigger på. */
      int ei = active_enc_idx;
      if (ei < 0) ei = 0;
      if (ei > 3) ei = 3;
      int p = mom_lane_page[ei];
      if (p == 1) {
        *br = 0;
        *bg = 0;
        *bb = 255;
      } else if (p == 2) {
        *br = 0;
        *bg = 150;
        *bb = 255;
      } else {
        *br = 0;
        *bg = 255;
        *bb = 255;
      }
      return;
    }
    /* ENC2 → TDM. Undermenu: density / designer / rotation (tre trin — samme progression som før TES-block). */
    case MODE_FOCUS_TDM: {
      switch (bellis_tdm_nav_page) {
        case BELLIS_TDM_NAV_DENSITY:
          *br = 0;
          *bg = 255;
          *bb = 0;
          return;
        case BELLIS_TDM_NAV_DESIGNER:
          *br = 120;
          *bg = 255;
          *bb = 0;
          return;
        case BELLIS_TDM_NAV_ROTATION:
        default:
          *br = 255;
          *bg = 0;
          *bb = 255;
          return;
      }
    }
    /* ENC3 → TES. Lag 1 / 2 / 3 (density / designer / rotation). */
    case MODE_FOCUS_TES: {
      switch (bellis_tes_nav_page) {
        case BELLIS_TES_NAV_DENSITY:
          *br = 255;
          *bg = 0;
          *bb = 0;
          return;
        case BELLIS_TES_NAV_DESIGNER:
          *br = 255;
          *bg = 80;
          *bb = 0;
          return;
        case BELLIS_TES_NAV_ROTATION:
        default:
          *br = 255;
          *bg = 0;
          *bb = 255;
          return;
      }
    }
    case MODE_FOCUS_FTG: {
      int p = ftg_lane_page[0];
      if (p == 1) {
        *br = 150;
        *bg = 0;
        *bb = 255;
      } else if (p == 2) {
        *br = 180;
        *bg = 0;
        *bb = 255;
      } else {
        *br = 255;
        *bg = 0;
        *bb = 255;
      }
      return;
    }
    default:
      *br = 60;
      *bg = 60;
      *bb = 60;
      return;
  }
}

static float norm_for_enc(int i) {
  switch (bellis_current_mode) {
    case MODE_SETUP:
    case MODE_PLAY:
      if (i == 0) {
        return norm_vel(mixFX);
      }
      if (i == 1) {
        return norm_vel(mixDrums);
      }
      if (i == 2) {
        return norm_vel(mixSeq);
      }
      return norm_vel(mixBlend);
    case MODE_FOCUS_MOM: {
      int L = mom_lane_page[i];
      if (L == 1) {
        if (i == 0) {
          return norm_vel(momS1e1);
        }
        if (i == 1) {
          return norm_vel(momS1e2);
        }
        if (i == 2) {
          return norm_vel(momS1e3);
        }
        return norm_vel(momS1e4);
      }
      if (L == 2) {
        if (i == 0) {
          return norm_vel(momS2e1);
        }
        if (i == 1) {
          return norm_vel(momS2e2);
        }
        if (i == 2) {
          return norm_vel(momS2e3);
        }
        return norm_vel(momS2e4);
      }
      if (i == 0) {
        return norm_vel(momS3e1);
      }
      if (i == 1) {
        return norm_vel(momS3e2);
      }
      if (i == 2) {
        return norm_vel(momS3e3);
      }
      return norm_vel(momS3e4);
    }
    case MODE_FOCUS_TDM:
      if (bellis_tdm_nav_page == BELLIS_TDM_NAV_DENSITY) {
        return norm_vel(tdmDens[i]);
      }
      if (bellis_tdm_nav_page == BELLIS_TDM_NAV_DESIGNER) {
        int L = bellis_tdm_focus_lane;
        if (L < 0) {
          L = 0;
        }
        if (L > 3) {
          L = 3;
        }
        if (i == 0) {
          return norm_vel(drumParam[L]);
        }
        if (i == 1) {
          return norm_vel(tdmSynthNoise[L]);
        }
        if (i == 2) {
          return norm_vel(tdmSynthDecay[L]);
        }
        return norm_int(tdmPulses[L]);
      }
      /* Rotation: hver ENC viser sin egen banes tdmRot — kun den drejede kolonne ændrer sig. */
      return norm_int(tdmRot[i]);
    case MODE_FOCUS_TES: {
      if (bellis_tes_nav_page == BELLIS_TES_NAV_DENSITY) {
        return norm_vel(tesDens[i]);
      }
      if (bellis_tes_nav_page == BELLIS_TES_NAV_DESIGNER) {
        int L = bellis_tes_focus_lane;
        if (L < 0) L = 0;
        if (L > 3) L = 3;
        if (i == 0) return norm_int(tesPitchShift[L]);
        if (i == 1) return norm_vel(tesEnvMod[L]);
        if (i == 2) return norm_vel(tesDecay[L]);
        return norm_vel(tesCutoff[L]);
      }
      return norm_int(tesRot[i]);
    }
    case MODE_FOCUS_FTG: {
      int L = ftg_lane_page[i];
      if (i == 0) {
        if (L == 1) {
          return norm_vel(encFlanger);
        }
        if (L == 2) {
          return norm_vel(encGliss);
        }
        return 0.35f;
      }
      if (i == 1) {
        if (L == 1) {
          return norm_vel(encTrem);
        }
        if (L == 2) {
          return norm_vel(encWow);
        }
        return 0.35f;
      }
      if (i == 2) {
        if (L == 1) {
          return norm_vel(encSwell);
        }
        if (L == 2) {
          return norm_vel(encComp);
        }
        return 0.35f;
      }
      if (L == 1) {
        return norm_vel(encFuzz);
      }
      if (L == 2) {
        return norm_vel(encTempo);
      }
      return 0.35f;
    }
    default:
      return 0.f;
  }
}

static void show_strip() {
#if APA106_USE_BITBANG_FALLBACK
  apa106ForceDataPinLowAsGpio();
  apa106EnableCycleCounter();

  __disable_irq();
  for (int led = 0; led < APA106_NUM; led++) {
    const int base = led * 3;
    const uint8_t r = s_led_rgb[base + 0];
    const uint8_t g = s_led_rgb[base + 1];
    const uint8_t b = s_led_rgb[base + 2];
    const uint8_t grb[3] = {g, r, b};

    for (int c = 0; c < 3; c++) {
      const uint8_t v = grb[c];
      for (int8_t bit = 7; bit >= 0; bit--) {
        apa106BitBangWriteBit(((v >> bit) & 0x01U) != 0U);
      }
    }
  }
  __enable_irq();

  APA106_DATA_GPIO_Port->BSRR = ((uint32_t)APA106_DATA_Pin << 16U);
  apa106DelayCycles(48000U); // ~100us @ 480MHz
  return;
#else
  apa106SetDataPinSpiMode();
  __HAL_SPI_ENABLE(&hspi1);

  // 8-bit SPI symbol encoding @ 6.0Mbit/s (runtime-selectable in sweep mode).
  uint32_t out = 0;
  for (int led = 0; led < APA106_NUM; led++) {
    const int base = led * 3;
    const uint8_t r = s_led_rgb[base + 0];
    const uint8_t g = s_led_rgb[base + 1];
    const uint8_t b = s_led_rgb[base + 2];
    const uint8_t grb[3] = {g, r, b};

    for (int c = 0; c < 3; c++) {
      const uint8_t v = grb[c];
      for (int8_t bit = 7; bit >= 0; bit--) {
        spi_buffer[out++] = ((v >> bit) & 0x01U) ? s_symbol1 : s_symbol0;
      }
    }
  }
  while (out < kApa106SpiBytes) {
    spi_buffer[out++] = 0x00;
  }

  // Clean full DMA payload (encoded data + 300-byte reset tail).
  const uint32_t cache_aligned_len = (sizeof(spi_buffer) + 31U) & ~31U;
  SCB_CleanDCache_by_Addr((uint32_t *)spi_buffer, cache_aligned_len);
  // Fallback test path: blocking SPI transmit removes DMA/callback uncertainty.
  (void)HAL_SPI_Transmit(&hspi1, spi_buffer, sizeof(spi_buffer), 50U);
  // Force deterministic idle low after frame to guarantee reset pause.
  __HAL_SPI_DISABLE(&hspi1);
  apa106ForceDataPinLowAsGpio();
#endif
}

extern "C" void HAL_SPI_TxCpltCallback(SPI_HandleTypeDef* hspi) {
#if !APA106_USE_BITBANG_FALLBACK
  if (hspi == &hspi1) {
    __HAL_SPI_DISABLE(&hspi1);
    // Hold the data line low between frames for maximum APA106 reset stability.
    apa106ForceDataPinLowAsGpio();
  }
#else
  (void)hspi;
#endif
}

void bellisApa106LedsInit() {
  // Hard reset: hold PB5 low for 10ms before SPI activity.
  apa106ForceDataPinLowAsGpio();
  HAL_Delay(10);

  // Start from deterministic all-off state; runtime poll updates active LED.
  for (int i = 0; i < APA106_NUM; i++) {
    apa106SetPixelColor(i, 0, 0, 0);
  }
  show_strip();
  for (int i = 0; i < APA106_NUM; i++) {
    s_prev_enc_norm[i] = norm_for_enc(i);
    s_prev_enc_delta[i] = enc_delta[i];
    s_prev_enc_sw_down[i] = bellisEncSwDown((unsigned)i);
  }
  s_prev_menu_ui_encoder = bellis_last_ui_encoder;
  s_activity_state_initialized = true;
  s_last_poll_show_ms = 0;
}

void bellisApa106LedsPoll(bool limit_hit_flash) {
  (void)limit_hit_flash;
  uint32_t now = HAL_GetTick();
  if ((now - s_last_poll_show_ms) < (uint32_t)BELLIS_APA106_POLL_MIN_MS) return;

  if (!s_activity_state_initialized) {
    for (int i = 0; i < APA106_NUM; i++) {
      s_prev_enc_norm[i] = norm_for_enc(i);
      s_prev_enc_delta[i] = enc_delta[i];
      s_prev_enc_sw_down[i] = bellisEncSwDown((unsigned)i);
    }
    s_prev_menu_ui_encoder = bellis_last_ui_encoder;
    s_activity_state_initialized = true;
  }

  /* Helt simpel/sticky regel:
   * Kun sidste berørte encoder (tryk eller reel drej) er aktiv.
   * Ingen fallback/adaptive adfaerd. */
  int touched = -1;
  const float kDeltaActThresh = 0.5f;

  /* 1) Brug menuens autoritative encoder-event ved tryk/tap/hold. */
  if (bellis_last_ui_encoder != s_prev_menu_ui_encoder) {
    if (bellis_last_ui_encoder >= 0 && bellis_last_ui_encoder < APA106_NUM) {
      touched = bellis_last_ui_encoder;
    }
    s_prev_menu_ui_encoder = bellis_last_ui_encoder;
  }
  for (int i = 0; i < APA106_NUM; i++) {
    s_prev_enc_sw_down[i] = bellisEncSwDown((unsigned)i);
  }

  /* 2) Hvis ingen menu-event: find reel drejebevaegelse fra raw enc_delta. */
  if (touched < 0) {
    float best_delta = 0.0f;
    for (int i = 0; i < APA106_NUM; i++) {
      const float curr = enc_delta[i];
      const float step = curr - s_prev_enc_delta[i];
      const float a = fabsf(step);
      s_prev_enc_delta[i] = curr;
      s_prev_enc_norm[i] = norm_for_enc(i);
      if (a >= kDeltaActThresh && a > best_delta) {
        best_delta = a;
        touched = i;
      }
    }
  } else {
    for (int i = 0; i < APA106_NUM; i++) {
      s_prev_enc_norm[i] = norm_for_enc(i);
      s_prev_enc_delta[i] = enc_delta[i];
    }
  }

  if (touched >= 0) s_active_enc = touched;

  uint8_t br = 255, bg = 180, bb = 120;
  base_rgb_for_mode(bellis_current_mode, s_active_enc, &br, &bg, &bb);

  for (int i = 0; i < APA106_NUM; i++) {
    if (i != s_active_enc) {
      apa106SetPixelColor(i, 0, 0, 0);
      continue;
    }
    float v = norm_for_enc(i);
    if (bellis_current_mode == MODE_PLAY && v < 0.20f) v = 0.20f;
    uint8_t r, g, b;
    bellisApa106RgbFromBaseAndValue(s_active_enc, br, bg, bb, v, &r, &g, &b);
    apa106SetPixelColor(i, r, g, b);
  }
  show_strip();
  s_last_poll_show_ms = HAL_GetTick();
}

#endif /* BELLIS_APA106_ENABLE */

#if !BELLIS_APA106_ENABLE
void bellisApa106LedsInit() {}
void bellisApa106LedsPoll(bool limit_hit_flash) {
  (void)limit_hit_flash;
}
#endif
