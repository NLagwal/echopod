#include "sound/equalizer_presets.h"

enum {
    CUSTOM_Q_HUNDREDTHS = 100,
    DB_TENTHS = 10
};

const uint16_t EQUALIZER_CUSTOM_FREQUENCIES[EQUALIZER_CUSTOM_BANDS] = {63,   160,  400,  1000,
                                                                       2500, 6300, 16000};

static EqualizerCurve custom_curve(const int8_t *gains)
{
    EqualizerCurve curve = {.band_count = EQUALIZER_CUSTOM_BANDS};
    for (int index = 0; index < EQUALIZER_CUSTOM_BANDS; index++) {
        curve.bands[index] = (EqualizerBand){.frequency_hz = EQUALIZER_CUSTOM_FREQUENCIES[index],
                                             .gain_tenths = (int16_t)(gains[index] * DB_TENTHS),
                                             .q_hundredths = CUSTOM_Q_HUNDREDTHS};
    }
    return curve;
}

EqualizerCurve equalizer_presets_curve(EqualizerPreset preset, const int8_t *custom_gains)
{
    return preset == EQUALIZER_PRESET_CUSTOM ? custom_curve(custom_gains) : (EqualizerCurve){0};
}
