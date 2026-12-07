#include "fm_views.h"

#include <furi.h>
#include <gui/gui.h>
#include <input/input.h>
#include <stdlib.h>

enum {
    FmDefaultThreshold = 35,
    FmTxPollIntervalMs = 250,
};

typedef struct {
    InputKey key;
    bool tx_confirmed;
} FmInput;

typedef struct {
    FuriMessageQueue* input;
    FuriMutex* mutex;
    ViewPort* viewport;
    FmView view;
    FmScreen settings_return;
    uint32_t last_tx_poll;
    uint32_t tx_confirm_sequence;
    bool tx_confirm_pressed;
} FmApp;

static void fm_draw(Canvas* canvas, void* context) {
    FmApp* app = context;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    fm_views_draw(canvas, &app->view);
    furi_mutex_release(app->mutex);
}

static void fm_input(InputEvent* event, void* context) {
    FmApp* app = context;
    bool tx_confirmed = false;
    if(event->key == InputKeyOk && (event->type == InputTypePress || event->type == InputTypeShort)) {
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        if(event->type == InputTypePress) {
            app->tx_confirm_pressed = app->view.screen == FmTxReady;
            app->tx_confirm_sequence = event->sequence;
        } else {
            tx_confirmed = app->view.screen == FmTxReady && app->tx_confirm_pressed &&
                           app->tx_confirm_sequence == event->sequence;
            app->tx_confirm_pressed = false;
        }
        furi_mutex_release(app->mutex);
    }
    const bool direction = event->key != InputKeyOk && event->key != InputKeyBack;
    if(event->type == InputTypeShort || (direction && event->type == InputTypeRepeat)) {
        const FmInput input = {.key = event->key, .tx_confirmed = tx_confirmed};
        furi_message_queue_put(app->input, &input, 0);
    }
}

static void fm_set_screen(FmApp* app, FmScreen screen, const char* error) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->tx_confirm_pressed = false;
    app->view.screen = screen;
    app->view.error = error;
    furi_mutex_release(app->mutex);
    view_port_update(app->viewport);
}

static const char* fm_board_error(Si4713Status status) {
    switch(status) {
    case Si4713NoAck:
        return "No ACK at 0x11";
    case Si4713WrongPart:
        return "Wrong chip ID";
    case Si4713CommandFailed:
        return "Si4713 startup failed";
    case Si4713Ready:
        return "RF measurement failed";
    }
    return "Si4713 startup failed";
}

static void fm_check_board(FmApp* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->view.find_quiet = false;
    furi_mutex_release(app->mutex);
    fm_set_screen(app, FmScanChecking, NULL);

    const Si4713Status status = si4713_start();
    uint8_t level = 0;
    const bool measured = status == Si4713Ready && si4713_measure(980, &level);
    si4713_stop();
    if(!measured) {
        fm_set_screen(app, FmScanError, fm_board_error(status));
        return;
    }
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->view.check_level = level;
    furi_mutex_release(app->mutex);
    fm_set_screen(app, FmScanReady, NULL);
}

static void fm_start_scan(FmApp* app, bool find_quiet) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    FmView* view = &app->view;
    view->find_quiet = find_quiet;
    view->quiet_frequency_100khz = 0;
    view->scanned = 0;
    furi_mutex_release(app->mutex);
    fm_set_screen(app, FmScanChecking, NULL);

    const Si4713Status status = si4713_start();
    if(status != Si4713Ready) {
        si4713_stop();
        fm_set_screen(app, FmScanError, fm_board_error(status));
        return;
    }
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    fm_map_clear(&view->map);
    view->highest_level = 0;
    view->screen = FmScanning;
    furi_mutex_release(app->mutex);
    view_port_update(app->viewport);
}

static void fm_update_peaks(FmView* view) {
    view->peak_count = fm_map_peaks(&view->map, view->threshold, view->peaks, FM_MAP_BIN_COUNT);
    view->selected_peak = 0;
}

static void fm_scan_step(FmApp* app) {
    FmView* view = &app->view;
    uint8_t level;
    if(!si4713_measure(fm_map_frequency_100khz(view->scanned), &level)) {
        si4713_stop();
        fm_set_screen(app, FmScanError, "Scan interrupted");
        return;
    }
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    fm_map_record(&view->map, view->scanned, level, true);
    view->scanned++;
    view->highest_level = MAX(view->highest_level, level);
    if(view->scanned == FM_MAP_BIN_COUNT) {
        si4713_stop();
        uint16_t quiet_frequency;
        view->quiet_frequency_100khz =
            fm_map_quiet_frequency_100khz(&view->map, &quiet_frequency) ? quiet_frequency : 0;
        if(view->find_quiet) {
            view->screen = FmTxReady;
        } else {
            fm_update_peaks(view);
            view->screen = FmScanComplete;
        }
    }
    furi_mutex_release(app->mutex);
    view_port_update(app->viewport);
}

static void fm_results_input(FmApp* app, InputKey key) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    FmView* view = &app->view;
    if(key == InputKeyLeft && view->selected_peak > 0) view->selected_peak--;
    if(key == InputKeyRight && view->selected_peak + 1 < view->peak_count) view->selected_peak++;
    if(key == InputKeyUp && view->threshold < UINT8_MAX) {
        view->threshold++;
        fm_update_peaks(view);
    }
    if(key == InputKeyDown && view->threshold > 1) {
        view->threshold--;
        fm_update_peaks(view);
    }
    furi_mutex_release(app->mutex);
    view_port_update(app->viewport);
}

static void fm_tx_fail(FmApp* app, const char* message) {
    si4713_stop();
    fm_set_screen(app, FmTxError, message);
}

static bool fm_read_transmit(FmApp* app) {
    Si4713TxStatus status;
    if(!si4713_read_tx_status(&status) || status.frequency_100khz != fm_tx_frequency(&app->view) ||
       status.power_dbuv != app->view.settings.power_dbuv) {
        return false;
    }
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->view.tx_status = status;
    app->view.screen = FmTxActive;
    furi_mutex_release(app->mutex);
    app->last_tx_poll = furi_get_tick();
    view_port_update(app->viewport);
    return true;
}

static void fm_start_transmit(FmApp* app) {
    const uint16_t frequency = fm_tx_frequency(&app->view);
    if(frequency == 0) {
        fm_start_scan(app, true);
        return;
    }
    fm_set_screen(app, FmTxStarting, NULL);
    const Si4713Status status = si4713_start();
    const FmSettings* settings = &app->view.settings;
    if(status != Si4713Ready) {
        fm_tx_fail(app, fm_board_error(status));
    } else if(!si4713_transmit(frequency, settings->power_dbuv, settings->mono_audio) ||
              !fm_read_transmit(app)) {
        fm_tx_fail(app, "Could not start FM output");
    }
}

static uint32_t fm_tx_wait(const FmApp* app) {
    const uint32_t interval = furi_ms_to_ticks(FmTxPollIntervalMs);
    const uint32_t elapsed = furi_get_tick() - app->last_tx_poll;
    return elapsed < interval ? interval - elapsed : 0;
}

static void fm_open_settings(FmApp* app, FmScreen return_screen) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->view.setting_item = FmSettingMode;
    app->view.draft = app->view.settings;
    app->view.save_failed = false;
    app->settings_return = return_screen;
    furi_mutex_release(app->mutex);
    fm_set_screen(app, FmSettingsScreen, NULL);
}

static void fm_commit_settings(FmApp* app) {
    const bool saved = fm_settings_save(&app->view.draft);
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->view.save_failed = !saved;
    if(saved) {
        app->view.settings = app->view.draft;
        app->view.screen = app->settings_return;
    }
    furi_mutex_release(app->mutex);
    view_port_update(app->viewport);
}

static void fm_edit_setting(FmView* view, int step) {
    FmSettings* draft = &view->draft;
    switch(view->setting_item) {
    case FmSettingMode:
        draft->auto_frequency = step < 0;
        break;
    case FmSettingFrequency: {
        const int frequency = draft->frequency_100khz + step;
        if(frequency >= FM_MAP_FIRST_100KHZ && frequency <= FM_MAP_LAST_100KHZ) {
            draft->frequency_100khz = (uint16_t)frequency;
        }
        break;
    }
    case FmSettingPower: {
        const int power = draft->power_dbuv + step;
        if(power >= SI4713_TX_MIN_POWER_DBUV && power <= SI4713_TX_MAX_POWER_DBUV) {
            draft->power_dbuv = (uint8_t)power;
        }
        break;
    }
    case FmSettingAudio:
        draft->mono_audio = step > 0;
        break;
    case FmSettingWiring:
        return;
    }
    view->save_failed = false;
}

static void fm_settings_input(FmApp* app, InputKey key) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    FmView* view = &app->view;
    if(key == InputKeyUp && view->setting_item > FmSettingMode) view->setting_item--;
    if(key == InputKeyDown && view->setting_item < FmSettingWiring) view->setting_item++;
    if(key == InputKeyLeft || key == InputKeyRight) {
        fm_edit_setting(view, key == InputKeyRight ? 1 : -1);
    }
    furi_mutex_release(app->mutex);
    view_port_update(app->viewport);
}

static void fm_home_input(FmApp* app, InputKey key) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    FmView* view = &app->view;
    if(key == InputKeyUp && view->menu_item > FmMenuScan) view->menu_item--;
    if(key == InputKeyDown && view->menu_item < FmMenuSettings) view->menu_item++;
    furi_mutex_release(app->mutex);
    view_port_update(app->viewport);
}

static void fm_ok(FmApp* app) {
    switch(app->view.screen) {
    case FmHome:
        switch(app->view.menu_item) {
        case FmMenuScan:
            fm_check_board(app);
            break;
        case FmMenuTransmit:
            fm_set_screen(app, FmTxReady, NULL);
            break;
        case FmMenuSettings:
            fm_open_settings(app, FmHome);
            break;
        }
        break;
    case FmScanReady:
    case FmScanComplete:
        fm_start_scan(app, false);
        break;
    case FmScanError:
        if(app->view.find_quiet) {
            fm_start_scan(app, true);
        } else {
            fm_check_board(app);
        }
        break;
    case FmTxReady:
        fm_start_transmit(app);
        break;
    case FmTxActive:
        si4713_stop();
        fm_set_screen(app, FmTxReady, NULL);
        break;
    case FmTxError:
        fm_set_screen(app, FmTxReady, NULL);
        break;
    case FmSettingsScreen:
        if(app->view.setting_item == FmSettingWiring) {
            fm_set_screen(app, FmWiringScreen, NULL);
        } else {
            fm_commit_settings(app);
        }
        break;
    default:
        break;
    }
}

static bool fm_handle_input(FmApp* app, const FmInput* input) {
    const FmScreen screen = app->view.screen;
    const InputKey key = input->key;
    if(screen == FmWiringScreen || screen == FmWiringAccessoriesScreen) {
        if(key == InputKeyBack) fm_set_screen(app, FmSettingsScreen, NULL);
        if(key == InputKeyRight && screen == FmWiringScreen) {
            fm_set_screen(app, FmWiringAccessoriesScreen, NULL);
        }
        if(key == InputKeyLeft && screen == FmWiringAccessoriesScreen) {
            fm_set_screen(app, FmWiringScreen, NULL);
        }
        return true;
    }
    if(key == InputKeyBack) {
        if(screen == FmHome) return false;
        si4713_stop();
        FmScreen next = FmHome;
        if(screen == FmSettingsScreen) {
            next = app->settings_return;
        } else if((screen == FmScanning || screen == FmScanError) && app->view.find_quiet) {
            next = FmTxReady;
        }
        fm_set_screen(app, next, NULL);
    } else if(key == InputKeyOk) {
        // A press that began during a sweep cannot start RF on the ready screen.
        if(screen != FmTxReady || input->tx_confirmed) fm_ok(app);
    } else if(screen == FmHome) {
        fm_home_input(app, key);
    } else if(screen == FmScanComplete) {
        fm_results_input(app, key);
    } else if(screen == FmSettingsScreen) {
        fm_settings_input(app, key);
    } else if(screen == FmTxReady && key == InputKeyRight) {
        fm_open_settings(app, FmTxReady);
    }
    return true;
}

int32_t flipper_fm_scanner_app(void* context) {
    UNUSED(context);
    FmApp* app = calloc(1, sizeof(FmApp));
    app->input = furi_message_queue_alloc(8, sizeof(FmInput));
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->viewport = view_port_alloc();
    app->view.screen = FmHome;
    app->view.threshold = FmDefaultThreshold;
    app->view.settings = fm_settings_load();
    view_port_draw_callback_set(app->viewport, fm_draw, app);
    view_port_input_callback_set(app->viewport, fm_input, app);

    Gui* gui = furi_record_open(RECORD_GUI);
    si4713_gpio_init();
    gui_add_view_port(gui, app->viewport, GuiLayerFullscreen);

    while(true) {
        FmInput input;
        uint32_t wait = FuriWaitForever;
        if(app->view.screen == FmScanning) wait = 0;
        if(app->view.screen == FmTxActive) wait = fm_tx_wait(app);
        if(furi_message_queue_get(app->input, &input, wait) == FuriStatusOk &&
           !fm_handle_input(app, &input)) {
            break;
        }
        if(app->view.screen == FmScanning) fm_scan_step(app);
        if(app->view.screen == FmTxActive && fm_tx_wait(app) == 0 && !fm_read_transmit(app)) {
            fm_tx_fail(app, "Si4713 connection lost");
        }
    }

    si4713_gpio_release();
    view_port_enabled_set(app->viewport, false);
    gui_remove_view_port(gui, app->viewport);
    furi_record_close(RECORD_GUI);
    view_port_free(app->viewport);
    furi_mutex_free(app->mutex);
    furi_message_queue_free(app->input);
    free(app);
    return 0;
}
