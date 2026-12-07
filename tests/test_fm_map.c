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

int main(void) {
    test_frequency_range();
    test_read_and_clear_samples();
    test_adjacent_peaks_and_band_edges();
    return 0;
}
