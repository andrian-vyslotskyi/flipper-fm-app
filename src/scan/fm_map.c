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

bool fm_map_quiet_frequency_100khz(const FmMap* map, uint16_t* frequency_100khz) {
    for(size_t bin = 0; bin < FM_MAP_BIN_COUNT; ++bin) {
        if(!(map->flags[bin] & FmMapValid)) return false;
    }

    size_t quietest = 2;
    unsigned lowest_score = UINT16_MAX;
    for(size_t bin = 2; bin + 2 < FM_MAP_BIN_COUNT; ++bin) {
        // Skyworks AN307 weights the center and its four nearest channels.
        const unsigned score = map->levels[bin - 2] + 2 * map->levels[bin - 1] +
                               6 * map->levels[bin] + 2 * map->levels[bin + 1] +
                               map->levels[bin + 2];
        if(score < lowest_score) {
            quietest = bin;
            lowest_score = score;
        }
    }

    *frequency_100khz = fm_map_frequency_100khz(quietest);
    return true;
}
