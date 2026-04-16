#pragma once

#include <cstddef>
#include <cstdint>

namespace AudioSystem {

constexpr size_t kAudioBlockSize = 48U;
constexpr size_t kAudioChannels = 2U;
constexpr size_t kAudioDoubleBuffer = 2U;
constexpr size_t kAudioDmaWords = kAudioBlockSize * kAudioChannels * kAudioDoubleBuffer;

extern "C" {
extern int32_t sai_tx_buffer[kAudioDmaWords];
extern int32_t sai_rx_buffer[kAudioDmaWords];
}

void ConfigureAudioMPU();
bool Init();
bool Start();
uint8_t GetLastErrorCode();

void CleanDCacheByAddrWords(int32_t* ptr, size_t words);
void InvalidateDCacheByAddrWords(int32_t* ptr, size_t words);

float SampleToFloat(int32_t word);
int32_t FloatToSample(float x);

void ProcessBlock(const int32_t* in_buffer, int32_t* out_buffer, size_t frames,
                  void (*processor)(float in_l, float in_r, float& out_l, float& out_r));

}  // namespace AudioSystem

