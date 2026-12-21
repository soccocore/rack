#include "../src/motive_time.hpp"

#include <cassert>
#include <cstdint>
#include <limits>
#include <stdexcept>

using motive::RationalBeat;

template <typename Exception, typename F>
static void throws(F operation) {
    bool caught = false;
    try { operation(); }
    catch (const Exception&) { caught = true; }
    assert(caught);
}

int main() {
    assert(RationalBeat(0, -17) == RationalBeat(0, 1));
    assert(RationalBeat(6, -8) == RationalBeat(-3, 4));
    assert(RationalBeat(1, 3) + RationalBeat(1, 3) + RationalBeat(1, 3) == RationalBeat(1));
    assert(RationalBeat(5) * RationalBeat(1, 5) == RationalBeat(1));
    assert(RationalBeat(7) * RationalBeat(1, 7) == RationalBeat(1));
    assert(RationalBeat(1, 2) + RationalBeat(1, 3) + RationalBeat(1, 6) == RationalBeat(1));
    assert(RationalBeat(1, 3) + RationalBeat(1, 3) + RationalBeat(5) * RationalBeat(1, 15) == RationalBeat(1));
    assert(RationalBeat(7, 2) + RationalBeat(1, 2) == RationalBeat(4));
    assert(RationalBeat(2, 35) < RationalBeat(3, 14));
    assert(RationalBeat(-3, 14) < RationalBeat(-2, 35));
    assert(RationalBeat(7, 12) / RationalBeat(7, 3) == RationalBeat(1, 4));
    for (int divisor : {3, 5, 7, 9, 11, 13, 15, 21, 35})
        assert(RationalBeat(1, divisor).denominator() == divisor);
    for (int tick = -1536; tick <= 1536; ++tick) {
        int restored = 0;
        assert(RationalBeat::fromLegacyTicks(tick).legacyTicks(restored));
        assert(restored == tick);
    }
    int tick = 0;
    assert(!RationalBeat(1, 5).legacyTicks(tick));
    assert(!RationalBeat(1, 7).legacyTicks(tick));
    throws<std::invalid_argument>([] { RationalBeat(1, 0); });
    throws<std::invalid_argument>([] { RationalBeat(1) / RationalBeat(0); });
    throws<std::overflow_error>([] { RationalBeat(std::numeric_limits<std::int64_t>::min()); });
    throws<std::overflow_error>([] { RationalBeat(std::numeric_limits<std::int32_t>::max()) + RationalBeat(1); });
    throws<std::overflow_error>([] { RationalBeat(1, std::numeric_limits<std::int32_t>::max()) / RationalBeat(2); });
    assert(RationalBeat(std::numeric_limits<std::int32_t>::max(), 2) *
           RationalBeat(2, std::numeric_limits<std::int32_t>::max()) == RationalBeat(1));
}
