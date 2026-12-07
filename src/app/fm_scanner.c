#include "src/scan/fm_map.h"
#include "src/tuner/si4713.h"

#include <furi.h>
#include <gui/gui.h>
#include <input/input.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    FmDefaultThreshold = 35,
    FmPlotLeft = 4,
    FmPlotRight = 123,
    FmPlotBottom = 40,
    FmPlotHeight = 26,
    FmMinimumPlotMaximum = 60,
};

typedef enum {
    FmChecking,
    FmReady,
    FmScanning,
    FmComplete,
    FmError,
} FmScreen;

typedef struct {
    FmMap map;
    FmScreen screen;
    const char* error;
    uint16_t peaks[FM_MAP_BIN_COUNT];
    size_t peak_count;
    size_t selected_peak;
    size_t scanned;
    uint8_t threshold;
    uint8_t highest_level;
    uint8_t check_level;
} FmView;

typedef struct {
    FuriMessageQueue* input;
    FuriMutex* mutex;
    ViewPort* viewport;
    FmView view;
} FmApp;

static uint8_t fm_plot_x(size_t bin) {
    return FmPlotLeft + bin * (FmPlotRight - FmPlotLeft) / (FM_MAP_BIN_COUNT - 1);
}

static void fm_draw_plot(Canvas* canvas, const FmView* view) {
    const unsigned maximum = MAX(view->highest_level, FmMinimumPlotMaximum);
    canvas_draw_line(canvas, FmPlotLeft, FmPlotBottom, FmPlotRight, FmPlotBottom);
    for(size_t bin = 0; bin < view->scanned; ++bin) {
        uint8_t level;
        if(fm_map_read(&view->map, bin, &level) && level > 0) {
            const uint8_t x = fm_plot_x(bin);
            const unsigned height = (level * FmPlotHeight + maximum - 1) / maximum;
            canvas_draw_line(canvas, x, FmPlotBottom - height, x, FmPlotBottom - 1);
        }
    }
    if(view->screen == FmComplete && view->peak_count > 0) {
        for(size_t peak = 0; peak < view->peak_count; ++peak) {
            canvas_draw_dot(canvas, fm_plot_x(view->peaks[peak]), FmPlotBottom + 2);
        }
        const uint8_t x = fm_plot_x(view->peaks[view->selected_peak]);
        canvas_draw_dot(canvas, x, FmPlotBottom + 3);
        canvas_draw_line(canvas, x - 1, FmPlotBottom + 4, x + 1, FmPlotBottom + 4);
    }
    canvas_draw_str(canvas, FmPlotLeft, 53, "87.5");
    canvas_draw_str_aligned(canvas, 64, 53, AlignCenter, AlignBottom, "MHz");
    canvas_draw_str_aligned(canvas, FmPlotRight, 53, AlignRight, AlignBottom, "108.0");
}

static void fm_draw_scan(Canvas* canvas, const FmView* view) {
    char text[32];
    if(view->screen == FmScanning) {
        snprintf(text, sizeof(text), "%u%%", (unsigned)(view->scanned * 100 / FM_MAP_BIN_COUNT));
    } else {
        snprintf(text, sizeof(text), "Min %u dBuV", (unsigned)view->threshold);
    }
    canvas_draw_str_aligned(canvas, FmPlotRight, 9, AlignRight, AlignBottom, text);
    fm_draw_plot(canvas, view);

    if(view->screen == FmScanning) {
        const unsigned frequency = fm_map_frequency_100khz(view->scanned);
        snprintf(text, sizeof(text), "Scanning %u.%u MHz", frequency / 10, frequency % 10);
        canvas_draw_str(canvas, 4, 63, text);
    } else if(view->peak_count == 0) {
        canvas_draw_str(canvas, 4, 63, "No peaks at this cutoff");
    } else {
        const size_t bin = view->peaks[view->selected_peak];
        const unsigned frequency = fm_map_frequency_100khz(bin);
        uint8_t level = 0;
        fm_map_read(&view->map, bin, &level);
        snprintf(text, sizeof(text), "%u.%u MHz  %u dBuV", frequency / 10, frequency % 10, (unsigned)level);
        canvas_draw_str(canvas, 4, 63, text);
        snprintf(text, sizeof(text), "%u/%u", (unsigned)view->selected_peak + 1, (unsigned)view->peak_count);
        canvas_draw_str_aligned(canvas, FmPlotRight, 63, AlignRight, AlignBottom, text);
    }
}

static void fm_draw(Canvas* canvas, void* context) {
    FmApp* app = context;
    canvas_clear(canvas);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 4, 9, "FM activity");
    canvas_draw_line(canvas, 4, 11, 123, 11);

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    const FmView* view = &app->view;
    switch(view->screen) {
    case FmChecking:
        canvas_draw_str_aligned(canvas, 64, 33, AlignCenter, AlignBottom, "Checking Si4713");
        break;
    case FmReady: {
        char text[25];
        snprintf(text, sizeof(text), "98.0 MHz: %u dBuV", (unsigned)view->check_level);
        canvas_draw_str_aligned(canvas, 64, 28, AlignCenter, AlignBottom, "Si4713 OK (I2C 0x11)");
        canvas_draw_str_aligned(canvas, 64, 41, AlignCenter, AlignBottom, text);
        canvas_draw_str_aligned(canvas, 64, 60, AlignCenter, AlignBottom, "OK Scan");
        break;
    }
    case FmScanning:
    case FmComplete:
        fm_draw_scan(canvas, view);
        break;
    case FmError:
        canvas_draw_str_aligned(canvas, 64, 28, AlignCenter, AlignBottom, view->error);
        canvas_draw_str_aligned(canvas, 64, 42, AlignCenter, AlignBottom, "Check wiring and power");
        canvas_draw_str_aligned(canvas, 64, 60, AlignCenter, AlignBottom, "OK Retry");
        break;
    }
    furi_mutex_release(app->mutex);
}

static void fm_input(InputEvent* event, void* context) {
    FmApp* app = context;
    if(event->type == InputTypeShort || event->type == InputTypeRepeat) {
        furi_message_queue_put(app->input, event, 0);
    }
}

static void fm_set_screen(FmApp* app, FmScreen screen, const char* error) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->view.screen = screen;
    app->view.error = error;
    furi_mutex_release(app->mutex);
    view_port_update(app->viewport);
}

static void fm_check_board(FmApp* app) {
    fm_set_screen(app, FmChecking, NULL);
    const Si4713Status status = si4713_start();
    uint8_t level = 0;
    const bool measured = status == Si4713Ready && si4713_measure(980, &level);
    si4713_stop();

    if(measured) {
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        app->view.check_level = level;
        furi_mutex_release(app->mutex);
        fm_set_screen(app, FmReady, NULL);
    } else {
        const char* error = "RF measurement failed";
        if(status == Si4713NoAck) error = "No ACK at 0x11";
        if(status == Si4713WrongPart) error = "Wrong chip ID";
        if(status == Si4713CommandFailed) error = "Si4713 startup failed";
        fm_set_screen(app, FmError, error);
    }
}

static void fm_start_scan(FmApp* app) {
    fm_set_screen(app, FmChecking, NULL);
    if(si4713_start() != Si4713Ready) {
        si4713_stop();
        fm_set_screen(app, FmError, "Si4713 startup failed");
        return;
    }
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    FmView* view = &app->view;
    fm_map_clear(&view->map);
    view->scanned = 0;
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
        fm_set_screen(app, FmError, "Scan interrupted");
        return;
    }
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    fm_map_record(&view->map, view->scanned, level, true);
    view->scanned++;
    view->highest_level = MAX(view->highest_level, level);
    if(view->scanned == FM_MAP_BIN_COUNT) {
        si4713_stop();
        fm_update_peaks(view);
        view->screen = FmComplete;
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

int32_t flipper_fm_scanner_app(void* context) {
    UNUSED(context);
    FmApp* app = calloc(1, sizeof(FmApp));
    app->input = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->viewport = view_port_alloc();
    app->view.screen = FmChecking;
    app->view.threshold = FmDefaultThreshold;
    view_port_draw_callback_set(app->viewport, fm_draw, app);
    view_port_input_callback_set(app->viewport, fm_input, app);

    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, app->viewport, GuiLayerFullscreen);
    si4713_gpio_init();
    fm_check_board(app);

    while(true) {
        InputEvent event;
        const FmScreen screen = app->view.screen;
        const uint32_t wait = screen == FmScanning ? 0 : FuriWaitForever;
        if(furi_message_queue_get(app->input, &event, wait) == FuriStatusOk) {
            if(event.key == InputKeyBack && event.type == InputTypeShort) break;
            if(event.key == InputKeyOk && event.type == InputTypeShort) {
                if(screen == FmError) fm_check_board(app);
                if(screen == FmReady || screen == FmComplete) fm_start_scan(app);
            } else if(screen == FmComplete) {
                fm_results_input(app, event.key);
            }
        }
        if(app->view.screen == FmScanning) fm_scan_step(app);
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
