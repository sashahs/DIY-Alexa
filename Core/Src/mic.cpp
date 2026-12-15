/*
 * mic.cpp
 *
 * Mikrofon SPH0645LM4H-B ueber I2S2 + DMA (Aufgabe 1.5)
 *
 * Ablauf:
 *  - The DMA writes the I2S data into inputBuffer on its own (circular mode).
 *  - First half full  -> HAL_I2S_RxHalfCpltCallback -> halfReady = true
 *  - Second half full -> HAL_I2S_RxCpltCallback     -> fullReady = true
 *  - While the DMA fills one half, the other one is processed in micReadBlock().
 */

#include "mic.h"
#include "main.h"

extern "C" I2S_HandleTypeDef hi2s2;   // created by CubeMX in main.c

namespace {

  // For 24-bit data, HAL counts in 32-bit units.
  // The DMA works with 16 bit (half word) -> the buffer needs twice as many uint16_t.
  constexpr uint16_t I2S_BUF_SIZE  = 1000;              // size for HAL_I2S_Receive_DMA
  constexpr uint16_t BUF_HALFWORDS = I2S_BUF_SIZE * 2;  // 2000 x uint16_t im Speicher
  constexpr uint16_t HALF          = BUF_HALFWORDS / 2; // 1000 x uint16_t pro Haelfte

  // One sample time = 4 x uint16_t in the buffer:
  // [left high][left low][right high][right low]
  // Only "left" has data (SEL = GND), "right" is always empty.
  // -> step through the buffer in steps of 4: 1000 / 4 = 250 samples per half
  constexpr uint16_t HALFWORDS_PER_SAMPLE = 4;

  // Channel offset: SEL = GND -> the mic sends on the left channel (first in the frame).
  // If only zeros arrive: change to 2 (then the other 32-bit word is used).
  constexpr uint16_t CHANNEL_OFFSET = 0;

  uint16_t inputBuffer[BUF_HALFWORDS]; // the "tray" the DMA fills

  volatile bool     halfReady = false;   // erste Haelfte bereit
  volatile bool     fullReady = false;   // zweite Haelfte bereit
  volatile uint32_t overruns  = 0;       // Haelfte ueberschrieben, bevor sie gelesen wurde

  uint8_t nextHalf = 0;                  // welche Haelfte als naechstes gelesen wird (0 oder 1)

  // two consecutive 16-bit values -> one 18-bit sample
  inline int32_t mergeSample(uint16_t high, uint16_t low)
  {
    int32_t s = static_cast<int32_t>((static_cast<uint32_t>(high) << 16) | low);
    return s >> 14;   // drop the lower 14 bits, the sign (MSB) is kept
  }

  // wait for the next callback, so a recording starts with fresh data
  void syncToNextHalf()
  {
    halfReady = false;
    fullReady = false;
    overruns  = 0;
    while (!halfReady && !fullReady) { /* warten (max. 15,6 ms) */ }
    nextHalf = halfReady ? 0 : 1; //the recording starts exactly where fresh data begins
  }
}

/* ---------- DMA-Callbacks: kurz halten, nur Flags setzen, kein printf! (HAL already contains these functions, but empty)---------- */

extern "C" void HAL_I2S_RxHalfCpltCallback(I2S_HandleTypeDef* hi2s)
{
  if (hi2s->Instance != SPI2) return;
  if (halfReady) overruns++;   // alte Daten wurden noch nicht gelesen
  halfReady = true;
}

extern "C" void HAL_I2S_RxCpltCallback(I2S_HandleTypeDef* hi2s)
{
  if (hi2s->Instance != SPI2) return;
  if (fullReady) overruns++;
  fullReady = true;
}

/* ---------- oeffentliche Funktionen ---------- */

void micStart(void)
{
  halfReady = false;
  fullReady = false;
  overruns  = 0;
  nextHalf  = 0;
  HAL_I2S_Receive_DMA(&hi2s2, inputBuffer, I2S_BUF_SIZE);
}

void micSync(void)
{
    syncToNextHalf();
}

uint16_t micReadBlock(int32_t* out)
{
  const uint16_t* src;

  // Immer abwechselnd erste und zweite Haelfte lesen
  if (nextHalf == 0)
  {
	if (!halfReady) return 0;   // not ready → "nothing new"
	halfReady = false;          // "I've taken it"
	src = &inputBuffer[0];      // point to the start of the first half
	nextHalf = 1;               // next time: second half
  }
  else
  {
    if (!fullReady) return 0;
    fullReady = false;
    src = &inputBuffer[HALF];
    nextHalf = 0;
  }

  uint16_t n = 0;
  for (uint16_t i = CHANNEL_OFFSET; i + 1 < HALF; i += HALFWORDS_PER_SAMPLE)
  {
    out[n++] = mergeSample(src[i], src[i + 1]);
  }
  return n;   // = MIC_BLOCK_SAMPLES (250)
}

uint32_t micRecord(int32_t* dest, uint32_t numSamples)
{
  int32_t  block[MIC_BLOCK_SAMPLES]; // temporary box for 250 samples
  uint32_t count = 0;

  syncToNextHalf(); // start with fresh data
  uint32_t start = HAL_GetTick(); //start stopwatch

  while (count < numSamples)
  {
    uint16_t n = micReadBlock(block);
    for (uint16_t i = 0; i < n && count < numSamples; i++)
    {
      dest[count++] = block[i]; // copy into the recording
    }
  }

  return HAL_GetTick() - start;   // // how long it took, erwartet: ca. 1000 ms fuer 16000 Samples
}

uint32_t micOverruns(void)
{
  return overruns;
}
