#include "AudioSystem.h"

extern "C" {
#include "main.h"
#include "dma.h"
#include "sai.h"

extern DMA_HandleTypeDef hdma_sai1_a;
extern DMA_HandleTypeDef hdma_sai1_b;
}

namespace AudioSystem {

namespace {
constexpr uint32_t kRxShift = 0U;
constexpr uint32_t kTxShift = 0U;
constexpr float kScale24 = 8388608.0f;
static uint8_t s_last_error_code = 0U;
}

extern "C" {
ALIGN_32BYTES(int32_t sai_tx_buffer[kAudioDmaWords] __attribute__((section(".sram1_bss"))));
ALIGN_32BYTES(int32_t sai_rx_buffer[kAudioDmaWords] __attribute__((section(".sram1_bss"))));
}

void ConfigureAudioMPU() {
  MPU_Region_InitTypeDef MPU_InitStruct = {0};

  HAL_MPU_Disable();

  MPU_InitStruct.Enable = MPU_REGION_ENABLE;
  MPU_InitStruct.Number = MPU_REGION_NUMBER1;
  MPU_InitStruct.BaseAddress = 0x30000000;
  MPU_InitStruct.Size = MPU_REGION_SIZE_512KB;
  MPU_InitStruct.SubRegionDisable = 0x00;
  MPU_InitStruct.TypeExtField = MPU_TEX_LEVEL1;
  MPU_InitStruct.AccessPermission = MPU_REGION_FULL_ACCESS;
  MPU_InitStruct.DisableExec = MPU_INSTRUCTION_ACCESS_DISABLE;
  MPU_InitStruct.IsShareable = MPU_ACCESS_SHAREABLE;
  MPU_InitStruct.IsCacheable = MPU_ACCESS_NOT_CACHEABLE;
  MPU_InitStruct.IsBufferable = MPU_ACCESS_BUFFERABLE;
  HAL_MPU_ConfigRegion(&MPU_InitStruct);

  HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);
}

bool Init() {
  auto patch_dma = [](DMA_HandleTypeDef& hdma) {
    hdma.Init.FIFOMode = DMA_FIFOMODE_ENABLE;
    hdma.Init.FIFOThreshold = DMA_FIFO_THRESHOLD_FULL;
    hdma.Init.MemBurst = DMA_MBURST_SINGLE;
    hdma.Init.PeriphBurst = DMA_PBURST_SINGLE;
    if (HAL_DMA_DeInit(&hdma) != HAL_OK) return false;
    if (HAL_DMA_Init(&hdma) != HAL_OK) return false;
    return true;
  };

  s_last_error_code = 0U;
  if (!patch_dma(hdma_sai1_a)) {
    s_last_error_code = 1U;
    return false;
  }
  if (!patch_dma(hdma_sai1_b)) {
    s_last_error_code = 2U;
    return false;
  }

  __HAL_LINKDMA(&hsai_BlockA1, hdmatx, hdma_sai1_a);
  hsai_BlockA1.hdmatx->Parent = &hsai_BlockA1;
  __HAL_LINKDMA(&hsai_BlockB1, hdmarx, hdma_sai1_b);
  hsai_BlockB1.hdmarx->Parent = &hsai_BlockB1;

  HAL_NVIC_SetPriority(DMA1_Stream1_IRQn, 5, 0);
  HAL_NVIC_SetPriority(DMA1_Stream2_IRQn, 5, 0);
  HAL_NVIC_EnableIRQ(DMA1_Stream1_IRQn);
  HAL_NVIC_EnableIRQ(DMA1_Stream2_IRQn);
  return true;
}

bool Start() {
  if (HAL_SAI_Receive_DMA(&hsai_BlockB1, (uint8_t*)sai_rx_buffer, kAudioDmaWords) != HAL_OK) {
    s_last_error_code = 4U;
    return false;
  }
  if (HAL_SAI_Transmit_DMA(&hsai_BlockA1, (uint8_t*)sai_tx_buffer, kAudioDmaWords) != HAL_OK) {
    s_last_error_code = 3U;
    return false;
  }
  return true;
}

uint8_t GetLastErrorCode() { return s_last_error_code; }

void CleanDCacheByAddrWords(int32_t* ptr, size_t words) {
  uintptr_t addr = (uintptr_t)ptr;
  uintptr_t start = addr & ~(uintptr_t)31U;
  uintptr_t end = (addr + words * sizeof(int32_t) + 31U) & ~(uintptr_t)31U;
  SCB_CleanDCache_by_Addr((uint32_t*)start, (int32_t)(end - start));
}

void InvalidateDCacheByAddrWords(int32_t* ptr, size_t words) {
  uintptr_t addr = (uintptr_t)ptr;
  uintptr_t start = addr & ~(uintptr_t)31U;
  uintptr_t end = (addr + words * sizeof(int32_t) + 31U) & ~(uintptr_t)31U;
  SCB_InvalidateDCache_by_Addr((uint32_t*)start, (int32_t)(end - start));
}

float SampleToFloat(int32_t word) {
  /* Safely extract 24 bits and sign-extend to 32 bits.
     This works regardless of whether hardware puts data in bits 23..0 or 31..8. */
  int32_t s24 = word & 0x00FFFFFF;
  if (s24 & 0x00800000) s24 |= 0xFF000000;
  return (float)s24 / 8388608.0f;
}

int32_t FloatToSample(float x) {
  if (x >= 0.999999f) x = 0.999999f;
  if (x <= -1.0f) x = -1.0f;
  /* Scale float up to full 32-bit range, then shift arithmetic right */
  int32_t signed32 = (int32_t)(x * 2147483648.0f);
  return (signed32 >> 8) & 0x00FFFFFF;
}

void ProcessBlock(const int32_t* in_buffer, int32_t* out_buffer, size_t frames,
                  void (*processor)(float in_l, float in_r, float& out_l, float& out_r)) {
  if (!in_buffer || !out_buffer || !processor) return;
  for (size_t i = 0; i < frames; ++i) {
    const float in_l = SampleToFloat(in_buffer[i * 2U + 0U]);
    const float in_r = SampleToFloat(in_buffer[i * 2U + 1U]);
    float out_l = 0.0f;
    float out_r = 0.0f;
    processor(in_l, in_r, out_l, out_r);
    out_buffer[i * 2U + 0U] = FloatToSample(out_l);
    out_buffer[i * 2U + 1U] = FloatToSample(out_r);
  }
}

}  // namespace AudioSystem

