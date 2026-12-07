#include "fm_settings.h"

#include "src/scan/fm_map.h"
#include "src/tuner/si4713.h"

#include <flipper_format/flipper_format.h>
#include <furi.h>
#include <storage/storage.h>

static const char settings_path[] = APP_DATA_PATH("settings.txt");
static const char temporary_path[] = APP_DATA_PATH("settings.tmp");
static const char backup_path[] = APP_DATA_PATH("settings.bak");
static const char file_type[] = "Flipper FM App Settings";
static const char auto_key[] = "Auto frequency";
static const char frequency_key[] = "Frequency 100 kHz";
static const char power_key[] = "Power dBuV";
static const char mono_key[] = "Mono audio";

enum {
    FmSettingsLegacyFormatVersion = 1,
    FmSettingsFormatVersion = 2,
};

static bool fm_settings_in_range(uint32_t frequency, uint32_t power) {
    return frequency >= FM_MAP_FIRST_100KHZ && frequency <= FM_MAP_LAST_100KHZ &&
           power >= SI4713_TX_MIN_POWER_DBUV && power <= SI4713_TX_MAX_POWER_DBUV;
}

static bool fm_settings_read(Storage* storage, const char* path, FmSettings* settings) {
    FlipperFormat* file = flipper_format_file_alloc(storage);
    FuriString* header = furi_string_alloc();
    uint32_t version;
    uint32_t automatic;
    uint32_t frequency;
    uint32_t power;
    uint32_t mono = 0;

    flipper_format_set_strict_mode(file, true);
    const bool opened = flipper_format_file_open_existing(file, path);
    const bool read = opened && flipper_format_read_header(file, header, &version) &&
                      furi_string_cmp_str(header, file_type) == 0 &&
                      (version == FmSettingsLegacyFormatVersion ||
                       version == FmSettingsFormatVersion) &&
                      flipper_format_read_uint32(file, auto_key, &automatic, 1) &&
                      flipper_format_read_uint32(file, frequency_key, &frequency, 1) &&
                      flipper_format_read_uint32(file, power_key, &power, 1) && automatic <= 1 &&
                      fm_settings_in_range(frequency, power) &&
                      (version == FmSettingsLegacyFormatVersion ||
                       (flipper_format_read_uint32(file, mono_key, &mono, 1) && mono <= 1));
    const bool closed = opened && flipper_format_file_close(file);
    furi_string_free(header);
    flipper_format_free(file);
    if(!read || !closed) return false;

    *settings = (FmSettings){
        .auto_frequency = automatic != 0,
        .frequency_100khz = (uint16_t)frequency,
        .power_dbuv = (uint8_t)power,
        .mono_audio = mono != 0,
    };
    return true;
}

static bool fm_settings_write(Storage* storage, const char* path, const FmSettings* settings) {
    FlipperFormat* file = flipper_format_file_alloc(storage);
    const uint32_t automatic = settings->auto_frequency;
    const uint32_t frequency = settings->frequency_100khz;
    const uint32_t power = settings->power_dbuv;
    const uint32_t mono = settings->mono_audio;

    const bool opened = flipper_format_file_open_always(file, path);
    const bool written =
        opened && flipper_format_write_header_cstr(file, file_type, FmSettingsFormatVersion) &&
        flipper_format_write_uint32(file, auto_key, &automatic, 1) &&
        flipper_format_write_uint32(file, frequency_key, &frequency, 1) &&
        flipper_format_write_uint32(file, power_key, &power, 1) &&
        flipper_format_write_uint32(file, mono_key, &mono, 1);
    const bool closed = opened && flipper_format_file_close(file);
    flipper_format_free(file);
    return written && closed;
}

FmSettings fm_settings_load(void) {
    FmSettings settings = {
        .auto_frequency = true,
        .frequency_100khz = 995,
        .power_dbuv = SI4713_TX_MIN_POWER_DBUV,
        .mono_audio = false,
    };
    Storage* storage = furi_record_open(RECORD_STORAGE);
    if(!fm_settings_read(storage, settings_path, &settings)) {
        fm_settings_read(storage, backup_path, &settings);
    }
    furi_record_close(RECORD_STORAGE);
    return settings;
}

bool fm_settings_save(const FmSettings* settings) {
    if(!fm_settings_in_range(settings->frequency_100khz, settings->power_dbuv)) return false;

    Storage* storage = furi_record_open(RECORD_STORAGE);
    bool saved = false;
    if(fm_settings_write(storage, temporary_path, settings)) {
        // The firmware rename may remove the current file before copying the replacement.
        // Preserve the last valid settings until the new primary record can be read back.
        FmSettings previous;
        if(!fm_settings_read(storage, settings_path, &previous) ||
           fm_settings_write(storage, backup_path, &previous)) {
            storage_common_rename(storage, temporary_path, settings_path);
            FmSettings persisted;
            saved = fm_settings_read(storage, settings_path, &persisted) &&
                    persisted.auto_frequency == settings->auto_frequency &&
                    persisted.frequency_100khz == settings->frequency_100khz &&
                    persisted.power_dbuv == settings->power_dbuv &&
                    persisted.mono_audio == settings->mono_audio;
        }
    }
    storage_common_remove(storage, temporary_path);
    furi_record_close(RECORD_STORAGE);
    return saved;
}
