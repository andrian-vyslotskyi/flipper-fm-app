#ifndef FM_SETTINGS_H
#define FM_SETTINGS_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool auto_frequency;
    uint16_t frequency_100khz;
    uint8_t power_dbuv;
    bool mono_audio;
} FmSettings;

FmSettings fm_settings_load(void);
bool fm_settings_save(const FmSettings* settings);

#endif
