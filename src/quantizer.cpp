#include "quantizer.hpp"
#include "density.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>

namespace quantizer {
namespace {

const std::array<float, kDegrees>& degreeVolts() {
    static const std::array<float, kDegrees> table = [] {
        std::array<float, kDegrees> volts{};
        for (int d = 0; d < kDegrees; ++d)
            volts[d] = float(std::log2((8. + d) / 8.));
        return volts;
    }();
    return table;
}

int floorDiv(int value, int divisor) {
    return value >= 0 ? value / divisor : -((-value + divisor - 1) / divisor);
}

}

int degreeOf(int index) {
    return index - kDegrees * floorDiv(index, kDegrees);
}

int harmonicOf(int index) {
    return 8 + degreeOf(index);
}

float voltage(int index) {
    return float(floorDiv(index, kDegrees)) + degreeVolts()[degreeOf(index)];
}

int quantize(float volts, unsigned mask) {
    if (!(mask & ((1u << kDegrees) - 1)))
        mask = 1u;
    if (!std::isfinite(volts))
        volts = 0.f;
    int octave = int(std::floor(volts));
    int best = 0;
    float bestDistance = INFINITY;
    for (int o = octave - 1; o <= octave + 1; ++o) {
        for (int d = 0; d < kDegrees; ++d) {
            if (!(mask & (1u << d)))
                continue;
            float distance = std::fabs(volts - (float(o) + degreeVolts()[d]));
            if (distance < bestDistance) {
                bestDistance = distance;
                best = o * kDegrees + d;
            }
        }
    }
    return best;
}

unsigned degreeMask(const float* volts, int count) {
    unsigned mask = 0;
    for (int i = 0; i < count; ++i)
        mask |= 1u << degreeOf(quantize(volts[i], 0xffu));
    return mask;
}

int quantizeOrHold(float volts, float lastVolts, unsigned mask, unsigned fallbackMask) {
    if (mask & ((1u << kDegrees) - 1))
        return quantize(volts, mask);
    return quantize(lastVolts, fallbackMask);
}

int quantizeWithExclusions(float volts, float lastVolts, unsigned tableMask,
                           unsigned available, unsigned avoided) {
    assert(available && !(available & ~kAllDegrees));
    unsigned fallback = tableMask & available;
    if (!fallback)
        fallback = available;
    return quantizeOrHold(volts, lastVolts, tableMask & available & ~avoided, fallback);
}

std::array<int, kOthers> rank(int cantusIndex) {
    const int* row = OTONAL_HARMONY[degreeOf(cantusIndex)];
    std::array<int, kOthers> order{};
    for (int i = 0; i < kOthers; ++i)
        order[i] = row[i + 1] - 8;
    return order;
}

int pitchCount(float knob, float cv, bool connected) {
    return density::count(knob, cv, connected, kMaxPitches);
}

unsigned enabledMask(const std::array<int, kOthers>& order, int count,
                     bool includeCantus, int cantusDegree) {
    count = std::max(kMinPitches, std::min(kMaxPitches, count));
    unsigned mask = includeCantus ? 1u << cantusDegree : 0u;
    for (int i = 0; i < count; ++i)
        mask |= 1u << order[i];
    return mask;
}

unsigned selectedMask(const std::array<int, kOthers>& order, int count,
                      bool includeCantus, int cantusDegree, bool rootConnected) {
    return enabledMask(order, count, !rootConnected || includeCantus, cantusDegree);
}

}
