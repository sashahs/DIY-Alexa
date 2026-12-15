/*
 * volume.cpp
 *
 *  Created on: 13 Dec 2026
 *      Author: sashs
 */
#include "volume.h"
#include "mic.h"
#include "main.h"
#include "leds.h"
#include "rf.h"
static uint32_t overrunsAtStart = 0;
#include <stdio.h>

static int32_t pcmBlock[MIC_BLOCK_SAMPLES];
static uint32_t currentVolume = 0;
static uint32_t lastPrint = 0;
static const uint32_t maxVolume = 500;
static const uint32_t threshold = 300;
static bool wasAboveThreshold = false;
static bool socketOn = false;
static uint32_t pendingToggles = 0;
static int32_t recording[MIC_SAMPLE_RATE];static bool isRecording = false;
static uint32_t recordedSamples = 0;
static uint32_t recordingStart = 0;

uint32_t Volume::calculateVolume(
    const int32_t* samples,
    uint32_t length)
{
    if (length == 0)
    {
        return 0;
    }

    int64_t sum = 0;

    // Calculate offset
    for (uint32_t i = 0; i < length; i++)
    {
        sum += samples[i];
    }

    int32_t offset = sum / length;

    // Calculate volume
    uint64_t volume = 0;

    for (uint32_t i = 0; i < length; i++)
    {
        int32_t value = samples[i] - offset;

        if (value < 0)
        {
            value = -value;
        }

        volume += value;
    }

    return volume / length;
}

static void startRecording(void)
{
    recordedSamples = 0;

    isRecording = true;

    recordingStart = HAL_GetTick();

    overrunsAtStart = micOverruns();

    printf("Aufnahme beginnt\r\n");
}

static void saveAudioBlock(
    const int32_t* samples,
    uint16_t length)
{
    if (!isRecording)
    {
        return;
    }

    for (uint16_t i = 0;
         i < length && recordedSamples < MIC_SAMPLE_RATE;
         i++)
    {
        recording[recordedSamples] = samples[i];

        recordedSamples++;
    }

    if (recordedSamples == MIC_SAMPLE_RATE)
    {

    	uint32_t duration =
            HAL_GetTick() - recordingStart;

    	uint32_t lostBlocks =
    	    micOverruns() - overrunsAtStart;

        isRecording = false;

        printf("Aufnahme fertig: %lu ms\r\n",
               (unsigned long)duration);

        printf("Samples: %lu\r\n",
               (unsigned long)recordedSamples);

        printf("Overruns: %lu\r\n",
               (unsigned long)lostBlocks);
    }
}

static void toggleSocket(void)
{
	if (rfIsBusy())
	{
	    pendingToggles++;
	    return;
	}

    socketOn = !socketOn;

    if (socketOn)
    {
        sendSequenceAsync(0b111111000010);
        printf("Socket ON\r\n");
    }
    else
    {
        sendSequenceAsync(0b111111000001);
        printf("Socket OFF\r\n");
    }
}

void volumeUpdate(void)
{
	if (pendingToggles > 0 && !rfIsBusy())
	{
	    pendingToggles--;
	    toggleSocket();
	}

	uint16_t length = micReadBlock(pcmBlock);

    if (length == 0)
    {
        return;
    }

    currentVolume = Volume::calculateVolume(
        pcmBlock, length
    );

    uint8_t count = volumeToLeds(
        currentVolume, maxVolume
    );

    setLeds(count);

    // Threshold detection
    bool aboveThreshold = currentVolume > threshold;

    if (aboveThreshold && !wasAboveThreshold)
    {
        toggleSocket();

        if (!isRecording)
        {
            startRecording();
        }
    }

    wasAboveThreshold = aboveThreshold;

    // Save audio samples
    saveAudioBlock(pcmBlock, length);

    // Terminal output
    if (HAL_GetTick() - lastPrint >= 200)
    {
        printf("Volume: %lu\r\n",
               (unsigned long)currentVolume);

        lastPrint = HAL_GetTick();
    }
}

