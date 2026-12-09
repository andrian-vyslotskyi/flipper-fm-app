#include "fm_map.h"

#include <string.h>

enum {
    FmMapSampled = 1 << 0,
    FmMapValid = 1 << 1,
    FmQuietGuardBins = 4,
    FmQuietCenterRise = 5,
    FmQuietGuardRise = 12,
    FmQuietCenterLimit = 25,
    FmQuietGuardLimit = 32,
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

static bool fm_map_noise_floor(const FmMap* map, uint8_t* floor) {
    uint16_t level_counts[UINT8_MAX + 1] = {0};
    for(size_t bin = 0; bin < FM_MAP_BIN_COUNT; ++bin) {
        if(!(map->flags[bin] & FmMapValid)) return false;
        ++level_counts[map->levels[bin]];
    }

    size_t count = 0;
    for(unsigned level = 0; level <= UINT8_MAX; ++level) {
        count += level_counts[level];
        if(count > FM_MAP_BIN_COUNT / 4) {
            *floor = (uint8_t)level;
            return true;
        }
    }
    return false;
}

bool fm_map_quiet_frequency_100khz(const FmMap* map, uint16_t* frequency_100khz) {
    uint8_t floor;
    if(!fm_map_noise_floor(map, &floor)) return false;

    // Keep absolute ceilings even when the entire band has an elevated noise floor.
    const unsigned center_limit =
        floor + FmQuietCenterRise < FmQuietCenterLimit ? floor + FmQuietCenterRise :
                                                        FmQuietCenterLimit;
    const unsigned guard_limit =
        floor + FmQuietGuardRise < FmQuietGuardLimit ? floor + FmQuietGuardRise : FmQuietGuardLimit;

    size_t quietest = FM_MAP_BIN_COUNT;
    unsigned lowest_peak = UINT16_MAX;
    unsigned lowest_score = UINT16_MAX;
    for(size_t bin = FmQuietGuardBins; bin + FmQuietGuardBins < FM_MAP_BIN_COUNT; ++bin) {
        if(map->levels[bin] > center_limit) continue;

        unsigned peak = 0;
        for(size_t neighbor = bin - FmQuietGuardBins; neighbor <= bin + FmQuietGuardBins;
            ++neighbor) {
            if(map->levels[neighbor] > peak) peak = map->levels[neighbor];
        }
        if(peak >= guard_limit || peak > lowest_peak) continue;

        // Use the Skyworks AN307 adjacent-channel score after checking the whole guard.
        const unsigned score = map->levels[bin - 2] + 2 * map->levels[bin - 1] +
                               6 * map->levels[bin] + 2 * map->levels[bin + 1] +
                               map->levels[bin + 2];
        if(peak < lowest_peak || score < lowest_score) {
            quietest = bin;
            lowest_peak = peak;
            lowest_score = score;
        }
    }

    if(quietest == FM_MAP_BIN_COUNT) return false;
    *frequency_100khz = fm_map_frequency_100khz(quietest);
    return true;
}
