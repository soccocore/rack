#include "registers.hpp"
#include "quantizer.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <limits>

namespace registers {
namespace {

// The indices identify the actual, non-repeating harmonics in each register.
const int indices[COUNT][8] = {
    {-16, -12, 0, 0, 0, 0, 0, 0},
    {-8, -6, -4, -2, 0, 0, 0, 0},
    {0, 1, 2, 3, 4, 5, 6, 7}
};
const int sizes[COUNT] = {2, 4, 8};

int preference(int chordDegree, int candidateDegree) {
    const int* row = quantizer::OTONAL_HARMONY[chordDegree];
    for (int i = 0; i < quantizer::kDegrees; ++i) {
        if (row[i] == 8 + candidateDegree)
            return i;
    }
    return quantizer::kDegrees;
}

}

unsigned candidates(Register reg) {
    unsigned mask = 0;
    for (int i = 0; i < sizes[reg]; ++i)
        mask |= 1u << quantizer::degreeOf(indices[reg][i]);
    return mask;
}

unsigned selected(Register reg, unsigned chord, int root, int count, bool includeRoot) {
    unsigned rootBit = 1u << root;
    unsigned available = candidates(reg);
    unsigned result = includeRoot ? available & rootBit : 0u;
    available &= ~rootBit;
    for (int n = 0; n < count && available; ++n) {
        int bestDegree = -1;
        int bestScore = std::numeric_limits<int>::max();
        for (int d = 0; d < quantizer::kDegrees; ++d) {
            if (!(available & (1u << d)))
                continue;
            int score = 0;
            for (int c = 0; c < quantizer::kDegrees; ++c) {
                if (chord & (1u << c))
                    score += preference(c, d);
            }
            if (score < bestScore) {
                bestScore = score;
                bestDegree = d;
            }
        }
        unsigned bit = 1u << bestDegree;
        result |= bit;
        available &= ~bit;
    }
    return result;
}

int density(float knob, float cv, bool connected, int maximum) {
    float value = connected ? 1.f + std::max(0.f, std::min(10.f, cv)) *
                                   float(maximum - 1) / 10.f : knob;
    return int(std::round(std::max(1.f, std::min(float(maximum), value))));
}

int quantizeOrHold(Register reg, float input, float previous,
                   unsigned playable, unsigned fallback) {
    unsigned mask = playable & candidates(reg);
    float target;
    if (!mask) {
        mask = fallback & candidates(reg);
        target = previous;
    }
    else {
        target = std::isfinite(input) ? input - std::floor(input) + float(reg - 2) : float(reg - 2);
    }
    assert(mask);
    if (!std::isfinite(target))
        target = 0.f;
    int best = indices[reg][0];
    float bestDistance = std::numeric_limits<float>::infinity();
    for (int i = 0; i < sizes[reg]; ++i) {
        int index = indices[reg][i];
        if (!(mask & (1u << quantizer::degreeOf(index))))
            continue;
        float distance = std::fabs(target - quantizer::voltage(index));
        if (distance < bestDistance) {
            bestDistance = distance;
            best = index;
        }
    }
    return best;
}

}
