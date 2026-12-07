#include "si4713.h"

#include <furi.h>
#include <furi_hal.h>

// Silicon Labs AN332, FM transmitter command reference. This driver sends
// only the commands required for receive noise measurement after a hard reset.
enum {
    Si4713Address = 0x11 << 1,
    Si4713PartNumber = 0x0D,
    Si4713PowerUp = 0x01,
    Si4713GetRevision = 0x10,
    Si4713GetInterruptStatus = 0x14,
    Si4713TuneMeasure = 0x32,
    Si4713TuneStatus = 0x33,
    Si4713ClearToSend = 0x80,
    Si4713Error = 0x40,
    Si4713TuneComplete = 0x01,
    Si4713I2cTimeoutMs = 10,
    Si4713CommandTimeoutMs = 50,
    Si4713StartupTimeoutMs = 500,
    Si4713MeasureTimeoutMs = 300,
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

static bool si4713_wait_measurement(void) {
    const uint8_t command[] = {Si4713GetInterruptStatus};
    const uint32_t start = furi_get_tick();
    const uint32_t timeout = furi_ms_to_ticks(Si4713MeasureTimeoutMs);
    do {
        uint8_t status;
        if(!si4713_command(command, sizeof(command), &status)) return false;
        if(status & Si4713TuneComplete) return true;
        furi_delay_ms(5);
    } while(furi_get_tick() - start < timeout);
    return false;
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

    if(!si4713_command(measure, sizeof(measure), &status) || !si4713_wait_measurement() ||
       !si4713_command(get_result, sizeof(get_result), &status) ||
       !si4713_read(result, sizeof(result))) {
        return false;
    }

    const uint16_t measured_frequency = (uint16_t)(result[2] << 8) | result[3];
    if(measured_frequency != frequency_10khz || result[5] != 0) return false;
    *level_dbuv = result[7];
    return true;
}
