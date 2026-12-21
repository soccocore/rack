#pragma once

#include "motive.hpp"
#include <algorithm>
#include <cmath>

namespace motive {

inline double unit(double x) {
    return std::max(0., std::min(1., x));
}

double Curve::at(double time) const {
    double t = unit(time - offset);
    int i = 1;
    while (i + 1 < count && times[i] < t)
        ++i;
    double x = (t - times[i - 1]) / (times[i] - times[i - 1]);
    x += curvature * x * (1. - x);
    double value = values[i - 1] + x * (values[i] - values[i - 1]);
    if (relation == Relation::Counter)
        value = 1. - value;
    if (relation == Relation::Transfer) {
        const double handoff = offset < 0. ? 1. - time : time;
        value *= .25 + .75 * unit(handoff);
    }
    return .5 + intensity * (value - .5);
}

inline bool operator==(const Curve& a, const Curve& b) {
    return a.family == b.family && a.relation == b.relation && a.intensity == b.intensity &&
           a.offset == b.offset && a.curvature == b.curvature && a.count == b.count &&
           std::equal(a.times.begin(), a.times.begin() + a.count, b.times.begin()) &&
           std::equal(a.values.begin(), a.values.begin() + a.count, b.values.begin());
}

inline bool operator==(const GesturePlan& a, const GesturePlan& b) {
    return a.first == b.first && a.size == b.size && a.transforms == b.transforms &&
           a.source == b.source && a.direction == b.direction && a.expansion == b.expansion &&
           a.target == b.target && a.cell == b.cell;
}

namespace {

template <typename Enum>
bool known(Enum value) {
    return int(value) >= 0 && value < Enum::Count;
}

bool validCurve(const Curve& c) {
    if (!known(c.family) || !known(c.relation) || c.count < 2 || c.count > 8 ||
        c.times[0] != 0. || c.times[c.count - 1] != 1. ||
        !(std::abs(c.offset) <= 1. && std::abs(c.curvature) <= 1. &&
          c.intensity >= 0. && c.intensity <= 1.))
        return false;
    for (int i = 0; i < c.count; ++i)
        if (!(c.values[i] >= 0. && c.values[i] <= 1.) || (i && !(c.times[i] > c.times[i - 1])))
            return false;
    return true;
}

} // namespace
} // namespace motive
