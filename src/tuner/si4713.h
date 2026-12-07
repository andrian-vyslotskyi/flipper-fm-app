#ifndef SI4713_H
#define SI4713_H

#include <stdbool.h>
#include <stdint.h>

#define SI4713_TX_MIN_POWER_DBUV 88
#define SI4713_TX_MAX_POWER_DBUV 115

typedef enum {
    Si4713Ready,
    Si4713NoAck,
    Si4713WrongPart,
    Si4713CommandFailed,
} Si4713Status;

typedef struct {
    uint16_t frequency_100khz;
    uint8_t power_dbuv;
    int8_t input_dbfs;
    bool audio_silent;
} Si4713TxStatus;

void si4713_gpio_init(void);
void si4713_gpio_release(void);
Si4713Status si4713_start(void);
void si4713_stop(void);
bool si4713_measure(uint16_t frequency_100khz, uint8_t* level_dbuv);

// Start analog transmission after si4713_start returns Si4713Ready.
// Failure asserts reset. Call si4713_stop to end transmission normally.
bool si4713_transmit(uint16_t frequency_100khz, uint8_t power_dbuv, bool mono_audio);

// Read the active carrier and input level. Failure asserts reset.
bool si4713_read_tx_status(Si4713TxStatus* status);

#endif
