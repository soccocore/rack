#pragma once

#include <algorithm>
#include <cmath>

namespace density {

inline int count(float knob, float cv, bool connected, int maximum) {
    float value = connected ? 1.f + std::max(0.f, std::min(10.f, cv)) *
                                   float(maximum - 1) / 10.f : knob;
    return int(std::round(std::max(1.f, std::min(float(maximum), value))));
}

}
