#ifndef FM_MAP_H
#define FM_MAP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    FM_MAP_FIRST_100KHZ = 875,
    FM_MAP_LAST_100KHZ = 1080,
    FM_MAP_BIN_COUNT = FM_MAP_LAST_100KHZ - FM_MAP_FIRST_100KHZ + 1,
};

typedef struct {
    uint8_t levels[FM_MAP_BIN_COUNT];
    uint8_t flags[FM_MAP_BIN_COUNT];
} FmMap;

void fm_map_clear(FmMap* map);
void fm_map_record(FmMap* map, size_t bin, uint8_t level, bool valid);

/* Returns false for a bin that has no sample. Writes the level in the original measurement units. */
bool fm_map_read(const FmMap* map, size_t bin, uint8_t* level);

/* Returns zero for a bin outside the FM band. */
uint16_t fm_map_frequency_100khz(size_t bin);

/*
 * Returns the total number of peaks and writes up to capacity bin indices in frequency order.
 * Within each run of adjacent valid bins at or above min_level, the strongest bin wins.
 * Equal-strength bins favor the lower frequency.
 */
size_t fm_map_peaks(const FmMap* map, uint8_t min_level, uint16_t* bins, size_t capacity);

/*
 * Selects a quiet center with a clear 400 kHz guard on each side.
 * Returns false if the sweep is incomplete, invalid, or has no qualifying frequency.
 */
bool fm_map_quiet_frequency_100khz(const FmMap* map, uint16_t* frequency_100khz);

#endif
