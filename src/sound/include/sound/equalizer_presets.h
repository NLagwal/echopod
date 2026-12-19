#pragma once

#include <stdint.h>

#include "dsp/equalizer.h"

typedef enum EqualizerPreset {
    EQUALIZER_PRESET_OFF,
    EQUALIZER_PRESET_CUSTOM,
    EQUALIZER_PRESET_PARAMETRIC,
    EQUALIZER_PRESET_FILE
} EqualizerPreset;

enum {
    EQUALIZER_PRESET_COUNT = EQUALIZER_PRESET_FILE + 1,
    EQUALIZER_CUSTOM_BANDS = 10,
    EQUALIZER_PARAMETRIC_BANDS = EQUALIZER_MAX_BANDS
};

extern const uint16_t EQUALIZER_CUSTOM_FREQUENCIES[EQUALIZER_CUSTOM_BANDS];

EqualizerCurve equalizer_presets_curve(EqualizerPreset preset, const int8_t *custom_gains);
