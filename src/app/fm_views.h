#ifndef FM_VIEWS_H
#define FM_VIEWS_H

#include "src/scan/fm_map.h"
#include "src/settings/fm_settings.h"
#include "src/tuner/si4713.h"

#include <gui/canvas.h>

typedef enum {
    FmHome,
    FmScanChecking,
    FmScanReady,
    FmScanning,
    FmScanComplete,
    FmScanError,
    FmTxReady,
    FmTxStarting,
    FmTxActive,
    FmTxError,
    FmSettingsScreen,
    FmWiringScreen,
    FmWiringAccessoriesScreen,
} FmScreen;

typedef enum {
    FmMenuScan,
    FmMenuTransmit,
    FmMenuSettings,
} FmMenuItem;

typedef enum {
    FmSettingMode,
    FmSettingFrequency,
    FmSettingPower,
    FmSettingAudio,
    FmSettingWiring,
} FmSettingItem;

typedef struct {
    FmMap map;
    FmScreen screen;
    FmMenuItem menu_item;
    FmSettingItem setting_item;
    const char* error;
    uint16_t peaks[FM_MAP_BIN_COUNT];
    size_t peak_count;
    size_t selected_peak;
    size_t scanned;
    uint8_t threshold;
    uint8_t highest_level;
    uint8_t check_level;
    uint16_t quiet_frequency_100khz;
    bool find_quiet;
    bool save_failed;
    FmSettings settings;
    FmSettings draft;
    Si4713TxStatus tx_status;
} FmView;

static inline uint16_t fm_tx_frequency(const FmView* view) {
    return view->settings.auto_frequency ? view->quiet_frequency_100khz :
                                           view->settings.frequency_100khz;
}

void fm_views_draw(Canvas* canvas, const FmView* view);

#endif
