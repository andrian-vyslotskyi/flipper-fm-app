#include "si4713.h"

#include <furi.h>
#include <furi_hal.h>

// Silicon Labs AN332, FM transmitter commands, properties, and timing.
enum {
    Si4713Address = 0x11 << 1,
    Si4713PartNumber = 0x0D,
    Si4713PowerUp = 0x01,
    Si4713GetRevision = 0x10,
    Si4713SetProperty = 0x12,
    Si4713GetInterruptStatus = 0x14,
    Si4713TuneFrequency = 0x30,
    Si4713TunePower = 0x31,
    Si4713TuneMeasure = 0x32,
    Si4713TuneStatus = 0x33,
    Si4713AudioStatus = 0x34,
    Si4713TxComponentEnable = 0x2100,
    Si4713TxPreemphasis = 0x2106,
    Si4713MonoWithoutRds = 0x0000,
    Si4713StereoWithoutRds = 0x0003,
    Si4713Preemphasis50Us = 0x0001,
    Si4713ClearToSend = 0x80,
    Si4713Error = 0x40,
    Si4713TuneComplete = 0x01,
    Si4713MinFrequency100Khz = 760,
    Si4713MaxFrequency100Khz = 1080,
    Si4713SilenceThresholdDbfs = -55,
    Si4713I2cTimeoutMs = 10,
    Si4713CommandTimeoutMs = 50,
    Si4713StartupTimeoutMs = 500,
    Si4713TuneTimeoutMs = 300,
    Si4713PropertySettlingMs = 10,
};

static bool si4713_write(const uint8_t* bytes, size_t count) {
    const FuriHalI2cBusHandle* bus = &furi_hal_i2c_handle_external;
    furi_hal_i2c_acquire(bus);
    const bool success = furi_hal_i2c_tx(bus, Si4713Address, bytes, count, Si4713I2cTimeoutMs);
    furi_hal_i2c_release(bus);
    return success;
}

static bool si4713_read(uint8_t* bytes, size_t count) {
    const FuriHalI2cBusHandle* bus = &furi_hal_i2c_handle_external;
    furi_hal_i2c_acquire(bus);
    const bool success = furi_hal_i2c_rx(bus, Si4713Address, bytes, count, Si4713I2cTimeoutMs);
    furi_hal_i2c_release(bus);
    return success;
}

static bool si4713_wait_cts(uint32_t timeout_ms, uint8_t* status) {
    const uint32_t start = furi_get_tick();
    const uint32_t timeout = furi_ms_to_ticks(timeout_ms);
    do {
        if(!si4713_read(status, 1)) return false;
        if(*status & Si4713Error) return false;
        if(*status & Si4713ClearToSend) return true;
        furi_delay_ms(2);
    } while(furi_get_tick() - start < timeout);
    return false;
}

static bool si4713_command(const uint8_t* bytes, size_t count, uint8_t* status) {
    return si4713_write(bytes, count) && si4713_wait_cts(Si4713CommandTimeoutMs, status);
}

static bool si4713_wait_tune_complete(void) {
    const uint8_t command[] = {Si4713GetInterruptStatus};
    const uint32_t start = furi_get_tick();
    const uint32_t timeout = furi_ms_to_ticks(Si4713TuneTimeoutMs);
    do {
        uint8_t status;
        if(!si4713_command(command, sizeof(command), &status)) return false;
        if(status & Si4713TuneComplete) return true;
        furi_delay_ms(5);
    } while(furi_get_tick() - start < timeout);
    return false;
}

static bool si4713_command_response(
    const uint8_t* command,
    size_t command_size,
    uint8_t* response,
    size_t response_size) {
    uint8_t status;
    return si4713_command(command, command_size, &status) &&
           si4713_read(response, response_size) &&
           (response[0] & (Si4713ClearToSend | Si4713Error)) == Si4713ClearToSend;
}

static bool si4713_set_property(uint16_t property, uint16_t value) {
    const uint8_t command[] = {
        Si4713SetProperty,
        0,
        (uint8_t)(property >> 8),
        (uint8_t)property,
        (uint8_t)(value >> 8),
        (uint8_t)value,
    };
    uint8_t status;
    if(!si4713_command(command, sizeof(command), &status)) return false;
    // SET_PROPERTY can still be applying the value after CTS is set.
    furi_delay_ms(Si4713PropertySettlingMs);
    return true;
}

static bool si4713_read_tune_status(uint8_t result[8]) {
    const uint8_t command[] = {Si4713TuneStatus, 1};
    return si4713_command_response(command, sizeof(command), result, 8);
}

static bool si4713_apply_tx_tune(const uint8_t* command, size_t count, uint8_t result[8]) {
    uint8_t status;
    return si4713_command(command, count, &status) && si4713_wait_tune_complete() &&
           si4713_read_tune_status(result);
}

static bool si4713_tx_frequency_valid(uint16_t frequency_100khz) {
    return frequency_100khz >= Si4713MinFrequency100Khz &&
           frequency_100khz <= Si4713MaxFrequency100Khz;
}

static bool si4713_tx_power_valid(uint8_t power_dbuv) {
    return power_dbuv >= SI4713_TX_MIN_POWER_DBUV && power_dbuv <= SI4713_TX_MAX_POWER_DBUV;
}

void si4713_gpio_init(void) {
    furi_hal_gpio_write(&gpio_ext_pa4, false);
    furi_hal_gpio_init(&gpio_ext_pa4, GpioModeOutputPushPull, GpioPullNo, GpioSpeedLow);
}

void si4713_gpio_release(void) {
    si4713_stop();
    furi_hal_gpio_init(&gpio_ext_pa4, GpioModeAnalog, GpioPullNo, GpioSpeedLow);
}

Si4713Status si4713_start(void) {
    const uint8_t power_up[] = {Si4713PowerUp, 0x12, 0x50};
    const uint8_t get_revision[] = {Si4713GetRevision};
    uint8_t status;
    uint8_t revision[9];

    si4713_stop();
    furi_delay_ms(10);
    furi_hal_gpio_write(&gpio_ext_pa4, true);
    furi_delay_ms(100);

    if(!si4713_write(power_up, sizeof(power_up))) return Si4713NoAck;
    if(!si4713_wait_cts(Si4713StartupTimeoutMs, &status) ||
       !si4713_command(get_revision, sizeof(get_revision), &status) ||
       !si4713_read(revision, sizeof(revision))) {
        return Si4713CommandFailed;
    }
    return revision[1] == Si4713PartNumber ? Si4713Ready : Si4713WrongPart;
}

void si4713_stop(void) {
    furi_hal_gpio_write(&gpio_ext_pa4, false);
}

bool si4713_measure(uint16_t frequency_100khz, uint8_t* level_dbuv) {
    const uint16_t frequency_10khz = frequency_100khz * 10U;
    const uint8_t measure[] = {
        Si4713TuneMeasure,
        0,
        (uint8_t)(frequency_10khz >> 8),
        (uint8_t)frequency_10khz,
        0,
    };
    const uint8_t get_result[] = {Si4713TuneStatus, 1};
    uint8_t status;
    uint8_t result[8];

    if(!si4713_command(measure, sizeof(measure), &status) || !si4713_wait_tune_complete() ||
       !si4713_command(get_result, sizeof(get_result), &status) ||
       !si4713_read(result, sizeof(result))) {
        return false;
    }

    const uint16_t measured_frequency = (uint16_t)(result[2] << 8) | result[3];
    if(measured_frequency != frequency_10khz || result[5] != 0) return false;
    *level_dbuv = result[7];
    return true;
}

bool si4713_transmit(uint16_t frequency_100khz, uint8_t power_dbuv, bool mono_audio) {
    if(!si4713_tx_frequency_valid(frequency_100khz) || !si4713_tx_power_valid(power_dbuv)) {
        si4713_stop();
        return false;
    }

    const uint16_t frequency_10khz = frequency_100khz * 10U;
    const uint16_t components = mono_audio ? Si4713MonoWithoutRds : Si4713StereoWithoutRds;
    const uint8_t power_off[] = {Si4713TunePower, 0, 0, 0, 0};
    const uint8_t tune_frequency[] = {
        Si4713TuneFrequency,
        0,
        (uint8_t)(frequency_10khz >> 8),
        (uint8_t)frequency_10khz,
    };
    const uint8_t tune_power[] = {Si4713TunePower, 0, 0, power_dbuv, 0};
    uint8_t result[8];

    // Verify that the output is off before tuning to the selected frequency.
    // Tune that same frequency again with the requested power set to apply the carrier state.
    if(!si4713_apply_tx_tune(power_off, sizeof(power_off), result) || result[5] != 0 ||
       !si4713_set_property(Si4713TxComponentEnable, components) ||
       !si4713_set_property(Si4713TxPreemphasis, Si4713Preemphasis50Us) ||
       !si4713_apply_tx_tune(tune_frequency, sizeof(tune_frequency), result) ||
       ((uint16_t)(result[2] << 8) | result[3]) != frequency_10khz || result[5] != 0 ||
       !si4713_apply_tx_tune(tune_power, sizeof(tune_power), result) ||
       !si4713_apply_tx_tune(tune_frequency, sizeof(tune_frequency), result)) {
        si4713_stop();
        return false;
    }

    Si4713TxStatus active;
    if(!si4713_read_tx_status(&active) || active.frequency_100khz != frequency_100khz ||
       active.power_dbuv != power_dbuv) {
        si4713_stop();
        return false;
    }
    return true;
}

bool si4713_read_tx_status(Si4713TxStatus* status) {
    const uint8_t get_audio[] = {Si4713AudioStatus, 0};
    uint8_t tune[8];
    uint8_t audio[5];

    if(!status || !si4713_read_tune_status(tune) || !si4713_tx_power_valid(tune[5]) ||
       !si4713_command_response(get_audio, sizeof(get_audio), audio, sizeof(audio))) {
        si4713_stop();
        return false;
    }

    const uint16_t frequency_10khz = (uint16_t)(tune[2] << 8) | tune[3];
    const uint16_t frequency_100khz = frequency_10khz / 10;
    if(frequency_10khz % 10 || !si4713_tx_frequency_valid(frequency_100khz)) {
        si4713_stop();
        return false;
    }

    const int8_t input_dbfs = (int8_t)audio[4];
    *status = (Si4713TxStatus){
        .frequency_100khz = frequency_100khz,
        .power_dbuv = tune[5],
        .input_dbfs = input_dbfs,
        .audio_silent = input_dbfs <= Si4713SilenceThresholdDbfs,
    };
    return true;
}
