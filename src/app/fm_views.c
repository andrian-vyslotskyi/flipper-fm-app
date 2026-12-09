#include "fm_views.h"

#include <furi.h>
#include <stdio.h>

enum {
    FmPlotLeft = 4,
    FmPlotRight = 123,
    FmPlotBottom = 40,
    FmPlotHeight = 26,
    FmMinimumPlotMaximum = 60,
};

static void fm_heading(Canvas* canvas, const char* title) {
    canvas_draw_str(canvas, 4, 9, title);
    canvas_draw_line(canvas, 4, 11, 123, 11);
}

static void fm_center(Canvas* canvas, uint8_t y, const char* text) {
    canvas_draw_str_aligned(canvas, 64, y, AlignCenter, AlignBottom, text);
}

static void fm_right(Canvas* canvas, uint8_t y, const char* text) {
    canvas_draw_str_aligned(canvas, 123, y, AlignRight, AlignBottom, text);
}

static void fm_draw_home(Canvas* canvas, const FmView* view) {
    static const char* const menu_labels[] = {"Scan", "Transmit", "Settings"};
    fm_heading(canvas, "[Si4713] FM App");
    for(size_t row = 0; row < COUNT_OF(menu_labels); ++row) {
        const uint8_t y = 24 + row * 12;
        if(row == (size_t)view->menu_item) canvas_draw_str(canvas, 6, y, ">");
        canvas_draw_str(canvas, 16, y, menu_labels[row]);
    }
    canvas_draw_str(canvas, 4, 63, "OK Open");
    fm_right(canvas, 63, "Back Exit");
}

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
    if(view->screen == FmScanComplete && view->peak_count > 0) {
        for(size_t peak = 0; peak < view->peak_count; ++peak) {
            canvas_draw_dot(canvas, fm_plot_x(view->peaks[peak]), FmPlotBottom + 2);
        }
        const uint8_t x = fm_plot_x(view->peaks[view->selected_peak]);
        canvas_draw_dot(canvas, x, FmPlotBottom + 3);
        canvas_draw_line(canvas, x - 1, FmPlotBottom + 4, x + 1, FmPlotBottom + 4);
    }
    canvas_draw_str(canvas, FmPlotLeft, 53, "87.5");
    fm_center(canvas, 53, "MHz");
    fm_right(canvas, 53, "108.0");
}

static void fm_draw_scan(Canvas* canvas, const FmView* view) {
    fm_heading(canvas, view->find_quiet ? "Find quiet FM" : "FM activity");
    char text[32];
    switch(view->screen) {
    case FmScanChecking:
        fm_center(canvas, 33, "Checking Si4713");
        return;
    case FmScanReady:
        snprintf(text, sizeof(text), "98.0 MHz: %u dBuV", (unsigned)view->check_level);
        fm_center(canvas, 28, "Si4713 OK (I2C 0x11)");
        fm_center(canvas, 41, text);
        fm_center(canvas, 60, "OK Scan");
        return;
    case FmScanError:
        fm_center(canvas, 28, view->error);
        fm_center(canvas, 42, "Check wiring and power");
        fm_center(canvas, 60, "OK Retry");
        return;
    default:
        break;
    }

    if(view->screen == FmScanning) {
        snprintf(text, sizeof(text), "%u%%", (unsigned)(view->scanned * 100 / FM_MAP_BIN_COUNT));
    } else {
        snprintf(text, sizeof(text), "Min %u dBuV", (unsigned)view->threshold);
    }
    fm_right(canvas, 9, text);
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
        snprintf(
            text,
            sizeof(text),
            "%u.%u MHz  %u dBuV",
            frequency / 10,
            frequency % 10,
            (unsigned)level);
        canvas_draw_str(canvas, 4, 63, text);
        snprintf(
            text, sizeof(text), "%u/%u", (unsigned)view->selected_peak + 1, (unsigned)view->peak_count);
        fm_right(canvas, 63, text);
    }
}

static void fm_draw_settings(Canvas* canvas, const FmView* view) {
    const FmSettings* draft = &view->draft;
    const unsigned frequency = draft->frequency_100khz;
    const uint8_t first_row = 20;
    const uint8_t row_spacing = 8;
    char text[24];
    fm_heading(canvas, "Settings");
    canvas_draw_str(canvas, 5, first_row + row_spacing * view->setting_item, ">");
    canvas_draw_str(canvas, 16, first_row, "Mode");
    fm_right(canvas, first_row, draft->auto_frequency ? "Auto" : "Manual");
    canvas_draw_str(canvas, 16, first_row + row_spacing, "Frequency");
    snprintf(text, sizeof(text), "%u.%u MHz", frequency / 10, frequency % 10);
    fm_right(canvas, first_row + row_spacing, text);
    canvas_draw_str(canvas, 16, first_row + 2 * row_spacing, "TX power");
    snprintf(text, sizeof(text), "%u dBuV", (unsigned)draft->power_dbuv);
    fm_right(canvas, first_row + 2 * row_spacing, text);
    canvas_draw_str(canvas, 16, first_row + 3 * row_spacing, "Audio");
    fm_right(canvas, first_row + 3 * row_spacing, draft->mono_audio ? "Mono" : "Stereo");
    canvas_draw_str(canvas, 16, first_row + 4 * row_spacing, "Wiring diagram");
    if(view->save_failed) fm_right(canvas, 9, "Save failed");
    const char* action = view->save_failed ? "OK Retry" : "OK Save";
    if(view->setting_item == FmSettingWiring) action = "OK Open";
    canvas_draw_str(canvas, 4, 62, action);
    fm_right(canvas, 62, "Back Cancel");
}

static void fm_draw_wire(Canvas* canvas, uint8_t x1, uint8_t x2, uint8_t y) {
    canvas_draw_line(canvas, x1, y, x2, y);
    canvas_draw_disc(canvas, x1, y, 1);
    canvas_draw_disc(canvas, x2, y, 1);
}

static void fm_draw_wiring(Canvas* canvas) {
    static const struct {
        const char* module_pin;
        const char* flipper_pin;
    } connections[] = {
        {"RST", "4  A4"},
        {"CS", "8  GND"},
        {"SCL", "16  C0"},
        {"SDA", "15  C1"},
        {"GND", "11  GND"},
        {"Vin", "9  3V3"},
    };

    fm_heading(canvas, "Si4713");
    fm_right(canvas, 9, "Flipper GPIO");
    for(size_t row = 0; row < COUNT_OF(connections); ++row) {
        const uint8_t baseline = 19 + 7 * row;
        canvas_draw_str(canvas, 4, baseline, connections[row].module_pin);
        fm_draw_wire(canvas, 31, 83, baseline - 3);
        fm_right(canvas, baseline, connections[row].flipper_pin);
    }
    canvas_draw_str(canvas, 4, 62, "Power off");
    fm_center(canvas, 62, "More >");
    fm_right(canvas, 62, "Back");
}

static void fm_draw_wiring_accessories(Canvas* canvas) {
    fm_heading(canvas, "Antenna and audio");
    canvas_draw_str(canvas, 4, 24, "Ant pad");
    fm_draw_wire(canvas, 46, 60, 21);
    fm_right(canvas, 24, "Antenna wire");
    canvas_draw_str(canvas, 4, 38, "3.5 mm jack");
    fm_draw_wire(canvas, 63, 84, 35);
    fm_right(canvas, 38, "iPhone");
    fm_center(canvas, 48, "3.5 mm stereo cable");
    canvas_draw_str(canvas, 4, 62, "< GPIO");
    fm_right(canvas, 62, "Back");
}

static void fm_draw_tx_ready(Canvas* canvas, const FmView* view) {
    const unsigned frequency = fm_tx_frequency(view);
    const bool scanned = view->scanned == FM_MAP_BIN_COUNT;
    char text[28];
    fm_heading(canvas, "Transmit");
    fm_right(canvas, 9, view->settings.mono_audio ? "Mono / RF off" : "Stereo / RF off");
    if(frequency == 0) {
        fm_center(canvas, 29, scanned ? "No clear channel" : "Find a quiet channel");
    } else {
        snprintf(
            text,
            sizeof(text),
            "%u.%u MHz  %s",
            frequency / 10,
            frequency % 10,
            view->settings.auto_frequency ? "Auto" : "Manual");
        fm_center(canvas, 29, text);
    }
    snprintf(text, sizeof(text), "TX power  %u dBuV", (unsigned)view->settings.power_dbuv);
    fm_center(canvas, 43, text);
    const char* action = "OK Start";
    if(frequency == 0) action = scanned ? "OK Rescan" : "OK Find quiet FM";
    canvas_draw_str(canvas, 4, 63, action);
    fm_right(canvas, 63, "> Settings");
}

static void fm_draw_tx_active(Canvas* canvas, const FmView* view) {
    const Si4713TxStatus* status = &view->tx_status;
    const unsigned frequency = status->frequency_100khz;
    char text[24];
    fm_heading(canvas, "Transmitting");
    fm_right(canvas, 9, view->settings.mono_audio ? "Mono" : "Stereo");
    snprintf(text, sizeof(text), "%u.%u MHz", frequency / 10, frequency % 10);
    canvas_set_font(canvas, FontPrimary);
    fm_center(canvas, 27, text);
    canvas_set_font(canvas, FontSecondary);
    snprintf(text, sizeof(text), "Set %u dBuV", (unsigned)status->power_dbuv);
    canvas_draw_str(canvas, 4, 39, text);
    fm_right(canvas, 39, status->audio_silent ? "Audio quiet" : "Audio signal");
    snprintf(text, sizeof(text), "%d dBFS", (int)status->input_dbfs);
    canvas_draw_str(canvas, 4, 51, text);
    const int level = CLAMP((int)status->input_dbfs + 60, 60, 0);
    canvas_draw_frame(canvas, 54, 43, 69, 9);
    if(level > 0) canvas_draw_box(canvas, 56, 45, (65 * level) / 60, 5);
    canvas_draw_str(canvas, 4, 63, "OK Stop");
    fm_right(canvas, 63, "Back Home");
}

void fm_views_draw(Canvas* canvas, const FmView* view) {
    canvas_clear(canvas);
    canvas_set_font(canvas, FontSecondary);
    switch(view->screen) {
    case FmHome:
        fm_draw_home(canvas, view);
        break;
    case FmScanChecking:
    case FmScanReady:
    case FmScanning:
    case FmScanComplete:
    case FmScanError:
        fm_draw_scan(canvas, view);
        break;
    case FmTxReady:
        fm_draw_tx_ready(canvas, view);
        break;
    case FmTxStarting:
        fm_heading(canvas, "Transmit");
        fm_center(canvas, 34, "Starting Si4713");
        break;
    case FmTxActive:
        fm_draw_tx_active(canvas, view);
        break;
    case FmTxError:
        fm_heading(canvas, "Transmission stopped");
        fm_center(canvas, 34, view->error);
        fm_center(canvas, 60, "OK Return");
        break;
    case FmSettingsScreen:
        fm_draw_settings(canvas, view);
        break;
    case FmWiringScreen:
        fm_draw_wiring(canvas);
        break;
    case FmWiringAccessoriesScreen:
        fm_draw_wiring_accessories(canvas);
        break;
    }
}
