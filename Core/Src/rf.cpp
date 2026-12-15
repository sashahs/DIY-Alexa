/*
 * rf.cpp
 *
 *
 */

#include "main.h"
#include "rf.h"
#include "timing.h"

extern "C" TIM_HandleTypeDef htim6;

static volatile uint8_t rfBusy = 0;

static uint16_t rfSequence = 0;

static uint8_t rfRepeat = 0;

static uint8_t rfBit = 0;

static uint8_t rfPhase = 0;

static uint8_t rfTicksRemaining = 0;



void transmit(uint32_t highPulses, uint32_t lowPulses){
	HAL_GPIO_WritePin(RF_SEND_GPIO_Port, RF_SEND_Pin, GPIO_PIN_RESET);
	delay350Microseconds(highPulses);

	HAL_GPIO_WritePin(RF_SEND_GPIO_Port, RF_SEND_Pin, GPIO_PIN_SET);
	delay350Microseconds(lowPulses);
}


void sendSequence(uint16_t bitSequence){

	for(int i = 0; i<10 ; i++){

		for(int j = 0 ; j < 12 ; j++){

			transmit(1, 3);

			uint8_t currentBit = (bitSequence >> (11 - j)) & 1U;

			if(currentBit == 1) {
				transmit(1, 3);
			}
			else{
				transmit(3, 1);
			}

		}

		transmit(1,31);


	}

}

uint8_t rfIsBusy(void)
{
    return rfBusy;
}

static void rfApplyPhase(void);

void sendSequenceAsync(uint16_t bitSequence)
{
    if (rfBusy)
    {
        return;
    }

    rfSequence = bitSequence;
    rfRepeat = 0;
    rfBit = 0;
    rfPhase = 0;
    rfApplyPhase();

    rfBusy = 1;

    __HAL_TIM_SET_COUNTER(&htim6, 0);

    __HAL_TIM_CLEAR_FLAG(&htim6, TIM_FLAG_UPDATE);

    if (HAL_TIM_Base_Start_IT(&htim6) != HAL_OK)
    {
        rfBusy = 0;
        HAL_GPIO_WritePin(
            RF_SEND_GPIO_Port,
            RF_SEND_Pin,
            GPIO_PIN_SET);
    }
}

static uint8_t rfGetPhaseTicks(void)
{
    if (rfBit == 12)
    {
        return rfPhase == 0 ? 1 : 31;
    }

    bool bit = (rfSequence >> (11 - rfBit)) & 1;

    switch (rfPhase)
    {
        case 0:
            return 1;

        case 1:
            return 3;

        case 2:
            return bit ? 1 : 3;

        case 3:
            return bit ? 3 : 1;

        default:
            return 1;
    }
}

static void rfApplyPhase(void)
{
    if (rfPhase % 2 == 0)
    {
        HAL_GPIO_WritePin(
            RF_SEND_GPIO_Port,
            RF_SEND_Pin,
            GPIO_PIN_RESET);
    }
    else
    {
        HAL_GPIO_WritePin(
            RF_SEND_GPIO_Port,
            RF_SEND_Pin,
            GPIO_PIN_SET);
    }

    rfTicksRemaining = rfGetPhaseTicks();
}

static void rfNextPhase(void)
{
    rfPhase++;

    if (rfBit < 12)
    {
        if (rfPhase >= 4)
        {
            rfPhase = 0;
            rfBit++;
        }
    }
    else
    {
        if (rfPhase >= 2)
        {
            rfPhase = 0;
            rfBit = 0;
            rfRepeat++;
        }
    }

    if (rfRepeat >= 10)
    {
        HAL_TIM_Base_Stop_IT(&htim6);

        HAL_GPIO_WritePin(
            RF_SEND_GPIO_Port,
            RF_SEND_Pin,
            GPIO_PIN_SET);

        rfBusy = 0;
        return;
    }

    rfApplyPhase();
}

extern "C" void HAL_TIM_PeriodElapsedCallback(
    TIM_HandleTypeDef* htim)
{
    if (htim->Instance != TIM6 || !rfBusy)
    {
        return;
    }

    if (--rfTicksRemaining == 0)
    {
        rfNextPhase();
    }
}
