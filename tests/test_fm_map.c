#include "src/scan/fm_map.h"

#include <assert.h>

static void test_frequency_range(void) {
    assert(FM_MAP_BIN_COUNT == 206);
    assert(fm_map_frequency_100khz(0) == 875);
    assert(fm_map_frequency_100khz(1) == 876);
    assert(fm_map_frequency_100khz(100) == 975);
    assert(fm_map_frequency_100khz(205) == 1080);
    assert(fm_map_frequency_100khz(206) == 0);
    assert(fm_map_frequency_100khz(SIZE_MAX) == 0);
}

static void test_read_and_clear_samples(void) {
    FmMap map;
    uint8_t level = 0;

    fm_map_clear(&map);
    assert(!fm_map_read(&map, 0, &level));
    assert(fm_map_peaks(&map, 0, NULL, 0) == 0);

    fm_map_record(&map, 0, 0, false);
    assert(fm_map_read(&map, 0, &level));
    assert(level == 0);
    fm_map_record(&map, 0, 72, true);
    assert(fm_map_read(&map, 0, &level));
    assert(level == 72);
    assert(fm_map_peaks(&map, 72, NULL, 0) == 1);

    fm_map_record(&map, 0, 100, false);
    assert(fm_map_read(&map, 0, &level));
    assert(level == 100);
    assert(fm_map_peaks(&map, 72, NULL, 0) == 0);

    fm_map_record(&map, FM_MAP_BIN_COUNT, 255, true);
    assert(!fm_map_read(&map, FM_MAP_BIN_COUNT, &level));
    assert(!fm_map_read(&map, FM_MAP_BIN_COUNT - 1, &level));

    fm_map_clear(&map);
    assert(!fm_map_read(&map, 0, &level));
}

static void test_adjacent_peaks_and_band_edges(void) {
    FmMap map;
    uint16_t bins[5] = {UINT16_MAX, UINT16_MAX, UINT16_MAX, UINT16_MAX, UINT16_MAX};

    fm_map_clear(&map);
    fm_map_record(&map, 0, 31, true);
    fm_map_record(&map, 1, 21, true);
    fm_map_record(&map, 2, 10, true);
    fm_map_record(&map, 3, 31, true);
    fm_map_record(&map, 4, 33, true);
    fm_map_record(&map, 5, 33, true);
    fm_map_record(&map, 6, 90, false);
    fm_map_record(&map, 7, 20, true);
    fm_map_record(&map, 8, 99, false);
    fm_map_record(&map, 204, 23, true);
    fm_map_record(&map, 205, 24, true);

    assert(fm_map_peaks(&map, 20, bins, 5) == 4);
    assert(bins[0] == 0);
    assert(bins[1] == 4);
    assert(bins[2] == 7);
    assert(bins[3] == 205);
    assert(bins[4] == UINT16_MAX);

    bins[1] = UINT16_MAX;
    assert(fm_map_peaks(&map, 20, bins, 1) == 4);
    assert(bins[0] == 0);
    assert(bins[1] == UINT16_MAX);
    assert(fm_map_peaks(&map, 34, NULL, 0) == 0);
}

static void test_quiet_selection_needs_complete_valid_sweep(void) {
    FmMap map;
    uint16_t frequency = 0;

    fm_map_clear(&map);
    assert(!fm_map_quiet_frequency_100khz(&map, &frequency));
    for(size_t bin = 0; bin < FM_MAP_BIN_COUNT - 1; ++bin) {
        fm_map_record(&map, bin, 15, true);
    }
    assert(!fm_map_quiet_frequency_100khz(&map, &frequency));
    fm_map_record(&map, FM_MAP_BIN_COUNT - 1, 15, false);
    assert(!fm_map_quiet_frequency_100khz(&map, &frequency));
    assert(frequency == 0);

    fm_map_record(&map, FM_MAP_BIN_COUNT - 1, 15, true);
    assert(fm_map_quiet_frequency_100khz(&map, &frequency));
    assert(frequency == 879);

    for(size_t bin = FM_MAP_BIN_COUNT - 9; bin < FM_MAP_BIN_COUNT; ++bin) {
        fm_map_record(&map, bin, 0, true);
    }
    assert(fm_map_quiet_frequency_100khz(&map, &frequency));
    assert(frequency == 1076);
}

static void test_quiet_selection_skips_elevated_guard_bins(void) {
    FmMap map;
    uint16_t frequency = 0;

    fm_map_clear(&map);
    for(size_t bin = 0; bin < FM_MAP_BIN_COUNT; ++bin) {
        fm_map_record(&map, bin, 15, true);
    }
    // A peak on the first bin is outside the old weighted window, but inside the guard.
    fm_map_record(&map, 0, 40, true);
    assert(fm_map_quiet_frequency_100khz(&map, &frequency));
    assert(frequency == 880);
    // A less prominent peak still blocks when it rises 12 dB above the measured floor.
    fm_map_record(&map, 0, 27, true);
    assert(fm_map_quiet_frequency_100khz(&map, &frequency));
    assert(frequency == 880);
}

static void test_quiet_selection_prefers_lowest_guard_peak(void) {
    FmMap map;
    uint16_t frequency = 0;

    fm_map_clear(&map);
    for(size_t bin = 0; bin < FM_MAP_BIN_COUNT; ++bin) {
        fm_map_record(&map, bin, 38, true);
    }
    for(size_t bin = 16; bin <= 24; ++bin) {
        fm_map_record(&map, bin, 19, true);
    }
    fm_map_record(&map, 16, 30, true);
    fm_map_record(&map, 20, 10, true);
    for(size_t bin = 88; bin <= 96; ++bin) {
        fm_map_record(&map, bin, 20, true);
    }
    assert(fm_map_quiet_frequency_100khz(&map, &frequency));
    assert(frequency == 967);

    // When the guard peaks match, the quieter center and nearest neighbors win.
    fm_map_record(&map, 16, 20, true);
    assert(fm_map_quiet_frequency_100khz(&map, &frequency));
    assert(frequency == 895);
}

static void test_quiet_selection_rejects_noisy_band(void) {
    FmMap map;
    uint16_t frequency = 0;

    fm_map_clear(&map);
    for(size_t bin = 0; bin < FM_MAP_BIN_COUNT; ++bin) {
        fm_map_record(&map, bin, 38, true);
    }
    assert(!fm_map_quiet_frequency_100khz(&map, &frequency));

    // A very quiet center cannot make occupied neighbors acceptable.
    fm_map_record(&map, 100, 8, true);
    assert(!fm_map_quiet_frequency_100khz(&map, &frequency));

    // High background can still permit a quiet pocket, but it does not raise the ceiling.
    for(size_t bin = 96; bin <= 104; ++bin) {
        fm_map_record(&map, bin, 26, true);
    }
    assert(!fm_map_quiet_frequency_100khz(&map, &frequency));
    assert(frequency == 0);
}

int main(void) {
    test_frequency_range();
    test_read_and_clear_samples();
    test_adjacent_peaks_and_band_edges();
    test_quiet_selection_needs_complete_valid_sweep();
    test_quiet_selection_skips_elevated_guard_bins();
    test_quiet_selection_prefers_lowest_guard_peak();
    test_quiet_selection_rejects_noisy_band();
    return 0;
}
