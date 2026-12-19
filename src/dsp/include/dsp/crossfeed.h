#pragma once

#include <stdbool.h>
#include <stdint.h>

enum {
    CROSSFEED_CHANNELS = 2,
    CROSSFEED_FRACTION_BITS = 30,
    CROSSFEED_STATE_BITS = 6
};

typedef struct Crossfeed {
    int32_t direct;
    int32_t direct_previous;
    int32_t direct_pole;
    int32_t cross;
    int32_t cross_pole;
    int32_t input[CROSSFEED_CHANNELS];
    int32_t high[CROSSFEED_CHANNELS];
    int32_t low[CROSSFEED_CHANNELS];
    uint8_t level;
    bool running;
} Crossfeed;

void crossfeed_design(Crossfeed *crossfeed, uint8_t level, uint32_t rate);
void crossfeed_run(Crossfeed *crossfeed, int32_t *samples, uint32_t frames);
