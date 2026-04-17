/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.cpp
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
extern "C" {
#include "main.h"
#include "sai.h"
#include "sdmmc.h"
#include "tim.h"
#include "usb_device.h"
#include "gpio.h"
#include "dma.h"
#include "spi.h"
}

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "BellisApa106Leds.h"
#include "BellisGuitarPre.h"
#include "BellisInputs.h"
#include "BellisMenu.h"
#include "BellisMomFx.h"
#include "BellisFreeze.h"
#include "BellisPlayEncoders.h"
#include "BellisPlayBus.h"
#include "BellisRhythmSection.h"
#include "BellisStems.h"
#include "BellisBassSynth.h"
#include "BellisDrumSynth.h"
#include "AudioSystem.h"
#include "main.h"
#include <cstddef>
#include <cstring>
#include <cstdint>
/* USER CODE END Includes */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define AUDIO_BLOCK_SIZE AudioSystem::kAudioBlockSize
#define AUDIO_CHANNELS AudioSystem::kAudioChannels
#define AUDIO_DOUBLE_BUFFER AudioSystem::kAudioDoubleBuffer
#define AUDIO_DMA_WORDS AudioSystem::kAudioDmaWords
#define DEBUG_DIRECT_MONITOR 1U
#define DEBUG_SAFE_SILENCE 0U
#define DEBUG_RX_LED_METER 1U
#define DEBUG_FORCE_TEST_TONE 0U

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */
static float s_drum_block[AUDIO_BLOCK_SIZE];
static float s_seq_block[AUDIO_BLOCK_SIZE];
static float s_mono_block[AUDIO_BLOCK_SIZE];
static float s_l_block[AUDIO_BLOCK_SIZE];
static float s_r_block[AUDIO_BLOCK_SIZE];
using AudioSystem::sai_rx_buffer;
using AudioSystem::sai_tx_buffer;
static constexpr float kMasterOutputGain = 0.05f;
static volatile uint8_t s_boot_stage = 0;
static volatile uint8_t s_audio_half_pending = 0;
static volatile uint8_t s_audio_full_pending = 0;
static volatile float s_rx_meter = 0.0f;
static volatile uint32_t s_tx_cb_count = 0;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
void PeriphCommonClock_Config(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
#define ITCM_CODE __attribute__((section(".itcmtext")))

extern uint32_t _siitcmtext;
extern uint32_t _sitcmtext;
extern uint32_t _eitcmtext;

static inline void copy_itcm_text() {
  uint32_t *pSource = &_siitcmtext;
  uint32_t *pDest = &_sitcmtext;
  if (pSource != pDest) {
    while (pDest < &_eitcmtext) {
      *pDest++ = *pSource++;
    }
  }
}

ITCM_CODE static inline float clampAudio(float x) {
  if (x > 1.0f) return 1.0f;
  if (x < -1.0f) return -1.0f;
  return x;
}

ITCM_CODE static inline float sai24ToFloat(int32_t w) {
  return AudioSystem::SampleToFloat(w);
}

ITCM_CODE static float estimateRxLevel(const int32_t* in_buffer, size_t frames) {
  if (!in_buffer || frames == 0U) return 0.0f;
  float peak = 0.0f;
  for (size_t i = 0; i < frames; ++i) {
    const float in_l = fabsf(sai24ToFloat(in_buffer[i * 2U + 0U]));
    const float in_r = fabsf(sai24ToFloat(in_buffer[i * 2U + 1U]));
    const float v = (in_l > in_r) ? in_l : in_r;
    if (v > peak) peak = v;
  }
  return peak;
}

static void applyEncoderDeltas() {
  for (int i = 0; i < 4; ++i) {
    float d = enc_delta[i];
    if (d == 0.0f) continue;
    enc_delta[i] = 0.0f; /* Consume delta */
    
    if (bellis_current_mode == MODE_PLAY) {
      /* Master Volume is ENC1 (mixFX). Mixers are ENC2,3,4. */
      if (i == 0) bellisVelocityApplyDelta(mixFX, d);
      else if (i == 1) bellisMixHandleDominanceMove(0, d, mixDrums, mixSeq, mixBlend);
      else if (i == 2) bellisMixHandleDominanceMove(1, d, mixDrums, mixSeq, mixBlend);
      else if (i == 3) bellisMixHandleDominanceMove(2, d, mixDrums, mixSeq, mixBlend);
    } else if (bellis_current_mode == MODE_FOCUS_FTG) {
      if (i == 0) bellisVelocityApplyDelta(encFlanger, d);
      else if (i == 1) bellisVelocityApplyDelta(encTrem, d);
      else if (i == 2) bellisVelocityApplyDelta(encSwell, d);
      else if (i == 3) bellisVelocityApplyDelta(encFuzz, d);
    }
  }
}

ITCM_CODE static void processAudioBlock(int32_t* out_buffer, const int32_t* in_buffer, size_t frames) {
  if (!out_buffer || frames == 0U) return;
  bool drum_active = tdmSound[0].max_val > 0;
  
  bellisFreezeAudioBlockBegin(frames, mixBlend.value, encTempo.value);
  bellisPlayBusBlockBegin(frames, mixDrums.value, mixSeq.value);
  bellisStemsProcessBlock(s_drum_block, s_seq_block, frames);

  const float guitar_duck_tgt = bellisGetGuitarDominanceDuck();
  const float master_vol = (mixFX.value / mixFX.max_val) * kMasterOutputGain;

  for (size_t i = 0; i < frames; ++i) {
    if (bellisRhythmSectionAdvanceOneSample()) {
      bellisStemsOnStepBoundary();
    }

    float wf = 0.0f;
    const float freeze_sig = bellisFreezeWetLinear(wf);
    
    const float in_l = in_buffer ? sai24ToFloat(in_buffer[i * 2U + 0U]) : 0.0f;
    const float in_r = in_buffer ? sai24ToFloat(in_buffer[i * 2U + 1U]) : 0.0f;
    float mono = (in_l + in_r) * 0.5f;

    /* Write to freeze recorder. */
    bellisFreezeWriteRec(mono);

    /* Use full Bellis PlayBus for the final mix. */
    bellisPlayBusProcessMono(mono, freeze_sig, wf, encFuzz.value, encSwell.value, encTrem.value,
                             encFlanger.value, s_drum_block[i], s_seq_block[i], drum_active, guitar_duck_tgt);

    /* Apply global master volume and output. */
    const int32_t s = AudioSystem::FloatToSample(clampAudio(mono * master_vol));
    out_buffer[i * 2U + 0U] = s;
    out_buffer[i * 2U + 1U] = s;
  }
}

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{
  /* Configure MPU after HAL init to keep early startup stable. */
  s_boot_stage = 1;
  /* Stage 2 means we're about to enter HAL_Init(). */
  s_boot_stage = 2;
  HAL_Init();
  
  /* CRITICAL: Enable Flush-to-Zero (FTZ) and Denormals-Are-Zero (DAZ) in the FPU.
     This prevents the CPU from hanging when DSP filters decay to near-zero values. */
  uint32_t fpscr = __get_FPSCR();
  fpscr |= (1UL << 24); /* FZ: Flush-To-Zero */
  // The M7 FPU (FPv5-D16) might only use bit 24 for FTZ. Daisy also does this.
  __set_FPSCR(fpscr);

  /* CRITICAL: Copy ITCM text segment from FLASH to ITCM RAM before calling any code that uses it. */
  copy_itcm_text();

  AudioSystem::ConfigureAudioMPU();
  s_boot_stage = 3;
  SystemClock_Config();
  s_boot_stage = 4;
  PeriphCommonClock_Config();
  s_boot_stage = 5;
  MX_GPIO_Init();
  /* Raw early-life probe: drive both USER_LED and APA106 data pin as GPIO outputs. */
  GPIO_InitTypeDef early_gpio = {0};
  early_gpio.Pin = USER_LED_Pin;
  early_gpio.Mode = GPIO_MODE_OUTPUT_PP;
  early_gpio.Pull = GPIO_NOPULL;
  early_gpio.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(USER_LED_GPIO_Port, &early_gpio);

  early_gpio.Pin = APA106_DATA_Pin;
  early_gpio.Mode = GPIO_MODE_OUTPUT_PP;
  early_gpio.Pull = GPIO_NOPULL;
  early_gpio.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(APA106_DATA_GPIO_Port, &early_gpio);

  for (int i = 0; i < 3; ++i) {
    HAL_GPIO_WritePin(USER_LED_GPIO_Port, USER_LED_Pin, GPIO_PIN_SET);
    HAL_GPIO_WritePin(APA106_DATA_GPIO_Port, APA106_DATA_Pin, GPIO_PIN_SET);
    HAL_Delay(100);
    HAL_GPIO_WritePin(USER_LED_GPIO_Port, USER_LED_Pin, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(APA106_DATA_GPIO_Port, APA106_DATA_Pin, GPIO_PIN_RESET);
    HAL_Delay(100);
  }

  /* Force PCM3060 reset sequence: pull LOW, wait, then pull HIGH. */
  HAL_GPIO_WritePin(GPIOG, GPIO_PIN_3, GPIO_PIN_RESET);
  HAL_Delay(50);
  HAL_GPIO_WritePin(GPIOG, GPIO_PIN_3, GPIO_PIN_SET);
  HAL_Delay(50);
  HAL_GPIO_WritePin(USER_LED_GPIO_Port, USER_LED_Pin, GPIO_PIN_SET);
  s_boot_stage = 6;
  MX_DMA_Init();
  s_boot_stage = 7;
  MX_SAI1_Init();
  s_boot_stage = 8;
  MX_SPI1_Init();

  /* D2 buffer is NOLOAD; clear it explicitly after clocks/peripherals are up. */
  memset(sai_tx_buffer, 0, sizeof(sai_tx_buffer));
  memset(sai_rx_buffer, 0, sizeof(sai_rx_buffer));

#ifdef PCM3060_RST_GPIO_Port
  HAL_GPIO_WritePin(PCM3060_RST_GPIO_Port, PCM3060_RST_Pin, GPIO_PIN_SET);
#elif defined(AK4556_RST_GPIO_Port)
  HAL_GPIO_WritePin(AK4556_RST_GPIO_Port, AK4556_RST_Pin, GPIO_PIN_SET);
#elif defined(CODEC_RST_GPIO_Port)
  HAL_GPIO_WritePin(CODEC_RST_GPIO_Port, CODEC_RST_Pin, GPIO_PIN_SET);
#endif

  bellisStemsInit(48000.0f);
  bellisFreezeInit(48000.0f);
  bellisRhythmSectionInit();
  bellisBassSynthInit(48000.0f);
  bellisGuitarPreInit(48000.0f);
  bellisPlayBusInit();
  bellisPlayBusSyncTargets(mixDrums.value, mixSeq.value);
  bellisMomFxInit(48000.0f);
  bellisInputsInit();
  bellisEncoderQuadratureInit();
  bellisMenuInit();
  bellisApa106LedsInit();

  /* Prime both halves before DMA start to avoid stale cache lines at boot. */
  processAudioBlock(&sai_tx_buffer[0], &sai_rx_buffer[0], AUDIO_BLOCK_SIZE);
  processAudioBlock(&sai_tx_buffer[AUDIO_BLOCK_SIZE * AUDIO_CHANNELS],
                    &sai_rx_buffer[AUDIO_BLOCK_SIZE * AUDIO_CHANNELS], AUDIO_BLOCK_SIZE);
  s_boot_stage = 20;
  if (!AudioSystem::Init()) {
    s_boot_stage = 9 + AudioSystem::GetLastErrorCode();
    Error_Handler();
  }
  s_boot_stage = 21;
  AudioSystem::CleanDCacheByAddrWords(sai_tx_buffer, AUDIO_DMA_WORDS);
  s_boot_stage = 22;
  if (!AudioSystem::Start()) {
    s_boot_stage = 9 + AudioSystem::GetLastErrorCode();
    Error_Handler();
  }
  s_boot_stage = 23;
  s_audio_half_pending = 0;
  s_audio_full_pending = 0;

  /* Infinite loop */
  uint32_t ui_last_ms = HAL_GetTick();
  uint32_t poll_last_ms = HAL_GetTick();
  while (1)
  {
    if (s_audio_half_pending) {
      s_audio_half_pending = 0;
#if !DEBUG_DIRECT_MONITOR
      int32_t* ping = &sai_tx_buffer[0];
      int32_t* rx_ping = &sai_rx_buffer[0];
      AudioSystem::InvalidateDCacheByAddrWords(rx_ping, AUDIO_BLOCK_SIZE * AUDIO_CHANNELS);
      s_rx_meter = estimateRxLevel(rx_ping, AUDIO_BLOCK_SIZE);
      processAudioBlock(ping, rx_ping, AUDIO_BLOCK_SIZE);
      AudioSystem::CleanDCacheByAddrWords(ping, AUDIO_BLOCK_SIZE * AUDIO_CHANNELS);
#endif
    }

    if (s_audio_full_pending) {
      s_audio_full_pending = 0;
#if !DEBUG_DIRECT_MONITOR
      int32_t* pong = &sai_tx_buffer[AUDIO_BLOCK_SIZE * AUDIO_CHANNELS];
      int32_t* rx_pong = &sai_rx_buffer[AUDIO_BLOCK_SIZE * AUDIO_CHANNELS];
      AudioSystem::InvalidateDCacheByAddrWords(rx_pong, AUDIO_BLOCK_SIZE * AUDIO_CHANNELS);
      s_rx_meter = estimateRxLevel(rx_pong, AUDIO_BLOCK_SIZE);
      processAudioBlock(pong, rx_pong, AUDIO_BLOCK_SIZE);
      AudioSystem::CleanDCacheByAddrWords(pong, AUDIO_BLOCK_SIZE * AUDIO_CHANNELS);
#endif
    }

    const uint32_t now = HAL_GetTick();
    
    /* Fast poll (2ms) for encoders and physical inputs. */
    if ((now - poll_last_ms) >= 2U) {
      poll_last_ms = now;
      bellisInputsUpdate();
      bellisEncoderQuadraturePoll();
      applyEncoderDeltas();
      bellisMenuPollEncoders();
      bellisFreezeLoopPoll();
    }

    /* Slow poll (200ms) for UI and non-critical updates. */
    if ((now - ui_last_ms) >= 200U) {
      ui_last_ms = now;
      /* Heartbeat LED. */
      HAL_GPIO_TogglePin(USER_LED_GPIO_Port, USER_LED_Pin);
      
      const bool fs_active = bellisFsRawTip();
      // s_rx_meter use for LED:
      if (fs_active || s_rx_meter > 0.005f) {
          HAL_GPIO_WritePin(USER_LED_GPIO_Port, USER_LED_Pin, GPIO_PIN_SET);
      }
    }
    bellisApa106LedsPoll(false);
  }
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Supply configuration update enable
  */
  HAL_PWREx_ConfigSupply(PWR_LDO_SUPPLY);

  /** Configure the main internal regulator output voltage
  */
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE0);

  while(!__HAL_PWR_GET_FLAG(PWR_FLAG_VOSRDY)) {}

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI48|RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.HSI48State = RCC_HSI48_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 1;
  RCC_OscInitStruct.PLL.PLLN = 60;
  RCC_OscInitStruct.PLL.PLLP = 2;
  RCC_OscInitStruct.PLL.PLLQ = 20;
  RCC_OscInitStruct.PLL.PLLR = 2;
  RCC_OscInitStruct.PLL.PLLRGE = RCC_PLL1VCIRANGE_3;
  RCC_OscInitStruct.PLL.PLLVCOSEL = RCC_PLL1VCOWIDE;
  RCC_OscInitStruct.PLL.PLLFRACN = 0;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2
                              |RCC_CLOCKTYPE_D3PCLK1|RCC_CLOCKTYPE_D1PCLK1;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.SYSCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB3CLKDivider = RCC_APB3_DIV2;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_APB1_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_APB2_DIV2;
  RCC_ClkInitStruct.APB4CLKDivider = RCC_APB4_DIV2;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_4) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief Peripherals Common Clock Configuration
  * @retval None
  */
void PeriphCommonClock_Config(void)
{
  RCC_PeriphCLKInitTypeDef PeriphClkInitStruct = {0};

  /** Initializes the peripherals clock
  */
  PeriphClkInitStruct.PeriphClockSelection = RCC_PERIPHCLK_SAI1;
  /* Audio PLL for SAI1 with HSE = 25 MHz:
   * fVCO = (25 / 5) * (78 + 5269/8192) = 393.216 MHz
   * fPLL3P = 393.216 / 8 = 49.152 MHz (used by SAI kernel clock)
   * With SAI master divider set to 0 (/2), MCLK becomes 24.576 MHz for 48 kHz audio. */
  PeriphClkInitStruct.PLL3.PLL3M = 5;
  PeriphClkInitStruct.PLL3.PLL3N = 78;
  PeriphClkInitStruct.PLL3.PLL3P = 8;
  PeriphClkInitStruct.PLL3.PLL3Q = 8;
  PeriphClkInitStruct.PLL3.PLL3R = 8;
  PeriphClkInitStruct.PLL3.PLL3RGE = RCC_PLL3VCIRANGE_3;
  PeriphClkInitStruct.PLL3.PLL3VCOSEL = RCC_PLL3VCOWIDE;
  PeriphClkInitStruct.PLL3.PLL3FRACN = 5269;
  PeriphClkInitStruct.Sai1ClockSelection = RCC_SAI1CLKSOURCE_PLL3;
  if (HAL_RCCEx_PeriphCLKConfig(&PeriphClkInitStruct) != HAL_OK)
  {
    Error_Handler();
  }
}

/* USER CODE BEGIN 4 */
extern "C" void HAL_SAI_RxHalfCpltCallback(SAI_HandleTypeDef *hsai) {
  if (hsai != &hsai_BlockB1) {
    return;
  }
  ++s_tx_cb_count;
#if DEBUG_DIRECT_MONITOR
  int32_t* ping = &sai_tx_buffer[0];
  int32_t* rx_ping = &sai_rx_buffer[0];
  AudioSystem::InvalidateDCacheByAddrWords(rx_ping, AUDIO_BLOCK_SIZE * AUDIO_CHANNELS);
  processAudioBlock(ping, rx_ping, AUDIO_BLOCK_SIZE);
  AudioSystem::CleanDCacheByAddrWords(ping, AUDIO_BLOCK_SIZE * AUDIO_CHANNELS);
#else
  s_audio_half_pending = 1;
#endif
}

extern "C" void HAL_SAI_RxCpltCallback(SAI_HandleTypeDef *hsai) {
  if (hsai != &hsai_BlockB1) {
    return;
  }
  ++s_tx_cb_count;
#if DEBUG_DIRECT_MONITOR
  int32_t* pong = &sai_tx_buffer[AUDIO_BLOCK_SIZE * AUDIO_CHANNELS];
  int32_t* rx_pong = &sai_rx_buffer[AUDIO_BLOCK_SIZE * AUDIO_CHANNELS];
  AudioSystem::InvalidateDCacheByAddrWords(rx_pong, AUDIO_BLOCK_SIZE * AUDIO_CHANNELS);
  processAudioBlock(pong, rx_pong, AUDIO_BLOCK_SIZE);
  AudioSystem::CleanDCacheByAddrWords(pong, AUDIO_BLOCK_SIZE * AUDIO_CHANNELS);
#else
  s_audio_full_pending = 1;
#endif
}
/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  auto spinDelay = [](uint32_t loops) {
    for (volatile uint32_t i = 0; i < loops; ++i) {
      __NOP();
    }
  };
  __disable_irq();
  while (1)
  {
    /* Blink stage number (1..n), then pause: identifies failing init step. */
    for (uint8_t i = 0; i < s_boot_stage; ++i) {
      HAL_GPIO_WritePin(USER_LED_GPIO_Port, USER_LED_Pin, GPIO_PIN_SET);
      spinDelay(1200000U);
      HAL_GPIO_WritePin(USER_LED_GPIO_Port, USER_LED_Pin, GPIO_PIN_RESET);
      spinDelay(1200000U);
    }
    spinDelay(7000000U);
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
