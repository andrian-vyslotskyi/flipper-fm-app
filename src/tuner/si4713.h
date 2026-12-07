#ifndef SI4713_H
#define SI4713_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    Si4713Ready,
    Si4713NoAck,
    Si4713WrongPart,
    Si4713CommandFailed,
} Si4713Status;

void si4713_gpio_init(void);
void si4713_gpio_release(void);
Si4713Status si4713_start(void);
void si4713_stop(void);
bool si4713_measure(uint16_t frequency_100khz, uint8_t* level_dbuv);

#endif
