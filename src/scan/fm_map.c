#include "fm_map.h"

#include <string.h>

enum {
    FmMapSampled = 1 << 0,
    FmMapValid = 1 << 1,
};

void fm_map_clear(FmMap* map) {
    memset(map, 0, sizeof(*map));
}

void fm_map_record(FmMap* map, size_t bin, uint8_t level, bool valid) {
    if(bin >= FM_MAP_BIN_COUNT) return;

    map->levels[bin] = level;
    map->flags[bin] = FmMapSampled | (valid ? FmMapValid : 0);
}

bool fm_map_read(const FmMap* map, size_t bin, uint8_t* level) {
    if(bin >= FM_MAP_BIN_COUNT || !(map->flags[bin] & FmMapSampled)) return false;

    *level = map->levels[bin];
    return true;
}

uint16_t fm_map_frequency_100khz(size_t bin) {
    return bin < FM_MAP_BIN_COUNT ? FM_MAP_FIRST_100KHZ + bin : 0;
}

static bool fm_map_qualifies(const FmMap* map, size_t bin, uint8_t min_level) {
    return (map->flags[bin] & FmMapValid) && map->levels[bin] >= min_level;
}

size_t fm_map_peaks(const FmMap* map, uint8_t min_level, uint16_t* bins, size_t capacity) {
    size_t count = 0;
    for(size_t bin = 0; bin < FM_MAP_BIN_COUNT; ++bin) {
        if(!fm_map_qualifies(map, bin, min_level)) continue;

        size_t strongest = bin;
        while(bin + 1 < FM_MAP_BIN_COUNT && fm_map_qualifies(map, bin + 1, min_level)) {
            ++bin;
            if(map->levels[bin] > map->levels[strongest]) strongest = bin;
        }

        if(count < capacity) bins[count] = strongest;
        ++count;
    }

    return count;
}
