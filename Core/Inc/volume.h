/*
 * volume.h
 *
 *  Created on: 13 Dec 2026
 *      Author: sashs
 */

#ifndef VOLUME_H
#define VOLUME_H

#include <stdint.h>

#ifdef __cplusplus

class Volume
{
public:
    static uint32_t calculateVolume(
        const int32_t* samples,
        uint32_t length
    );
};

extern "C" {
#endif

void volumeInit(void);
void volumeUpdate(void);

#ifdef __cplusplus
}
#endif

#endif
