#include "../src/cantus.hpp"
#include "../src/quantizer.hpp"
#include "../src/registers.hpp"
#include "../src/harmony.hpp"
#include "../src/density.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>

using namespace quantizer;

namespace {

int bitCount(unsigned value) {
    int count = 0;
    for (; value; value &= value - 1)
        ++count;
    return count;
}

double chordScore(unsigned mask) {
    double score = 0.;
    for (int a = 1; a <= 15; ++a) {
        if (!(mask & (1u << a)))
            continue;
        for (int b = a + 1; b <= 15; ++b) {
            if (!(mask & (1u << b)))
                continue;
            int divisor = 1;
            for (int d = 2; d <= a; ++d)
                if (a % d == 0 && b % d == 0)
                    divisor = d;
            score += std::log2(double((a / divisor) * (b / divisor)));
        }
    }
    return score;
}

}

int main() {
    for (int i = -16; i < 24; ++i) {
        assert(std::fabs(voltage(i) - float(cantus::voltage(i))) < 1e-6f);
        assert(quantize(float(cantus::voltage(i)), 0xffu) == i);
    }
    assert(harmonicOf(-1) == 15 && degreeOf(-1) == 7);

    for (int row = 0; row < kDegrees; ++row) {
        assert(OTONAL_HARMONY[row][0] == 8 + row);
        unsigned seen = 0;
        for (int harmonic : OTONAL_HARMONY[row])
            seen |= 1u << (harmonic - 8);
        assert(seen == 0xffu);
    }
    std::array<int, kOthers> fromH8 = {4, 2, 7, 1, 6, 3, 5};
    assert(rank(0) == fromH8);
    assert(rank(8) == fromH8);
    assert(rank(-8) == fromH8);

    assert(pitchCount(3.f, 10.f, false) == 3);
    assert(pitchCount(3.f, -1.f, true) == 1);
    assert(pitchCount(3.f, 5.f, true) == 4);
    assert(pitchCount(3.f, 12.f, true) == 7);
    assert(density::count(4.f, 10.f, false, 15) == 4);
    assert(density::count(4.f, -1.f, true, 15) == 1);
    assert(density::count(4.f, 5.f, true, 15) == 8);
    assert(density::count(4.f, 10.f, true, 15) == 15);
    assert(density::count(4.f, 12.f, true, 15) == 15);

    auto order = rank(0);
    assert(enabledMask(order, 1, true, 0) == 0x11u);
    assert(enabledMask(order, 1, false, 0) == 0x10u);
    assert(enabledMask(order, 2, false, 0) == 0x14u);
    assert(enabledMask(order, 3, true, 0) == 0x95u);
    assert(enabledMask(order, 7, false, 0) == 0xfeu);
    assert(enabledMask(rank(4), 4, false, 4) == 0x87u);
    for (int count = 1; count <= 7; ++count) {
        assert(selectedMask(rank(0), count, true, 0, false) ==
               selectedMask(rank(0), count, false, 0, false));
        assert(selectedMask(rank(0), count, false, 0, false) ==
               enabledMask(rank(0), count, true, 0));
    }
    assert(selectedMask(order, 1, false, 0, true) == 0x10u);
    assert(selectedMask(order, 1, true, 0, true) == 0x11u);
    float rootlessOmit[] = {0.f};
    assert((selectedMask(order, 1, false, 0, false) & ~degreeMask(rootlessOmit, 1)) == 0x10u);
    for (int cantusIndex = -8; cantusIndex < 16; ++cantusIndex)
        assert(enabledMask(rank(cantusIndex), 7, true, degreeOf(cantusIndex)) == 0xffu);

    unsigned triad = 0x15u;
    assert(quantize(.1f, triad) == 0);
    assert(quantize(.2f, triad) == 2);
    assert(quantize(.9f, triad) == 8);
    assert(quantize(-.35f, triad) == -4);
    assert(quantize(1.47f, triad) == 12);
    float midpoint = (voltage(0) + voltage(2)) / 2.f;
    assert(quantize(midpoint - 1e-4f, triad) == 0);
    assert(quantize(midpoint + 1e-4f, triad) == 2);
    assert(quantize(NAN, triad) == 0);
    assert(quantize(.5f, 0u) == 0);

    float voices[] = {voltage(2), voltage(-4) + .01f, voltage(15)};
    assert(degreeMask(voices, 3) == ((1u << 2) | (1u << 4) | (1u << 7)));
    assert(degreeMask(voices, 0) == 0u);
    assert(quantizeOrHold(.2f, 0.f, triad, 0xffu) == 2);
    unsigned table = (1u << 4) | (1u << 2);
    assert(quantizeOrHold(.9f, voltage(12), 0u, table) == 12);
    assert(quantizeOrHold(.9f, voltage(9), 0u, table) == 10);
    assert(quantizeOrHold(.9f, voltage(-1), 0u, table) == -4);

    // Manual exclusions apply after DENSITY, without adding a replacement.
    unsigned h8h12 = selectedMask(order, 1, true, 0, false);
    assert(quantizeWithExclusions(voltage(4), 0.f, h8h12, 0xefu, 0u) == 8);
    assert(quantizeWithExclusions(voltage(4), 0.f, h8h12, 0xffu, 0u) == 4);
    // When all selected notes are unavailable, the fallback stays manually enabled.
    assert(quantizeWithExclusions(0.f, voltage(0), h8h12, 1u << 2, 0u) == 2);
    assert(quantizeWithExclusions(0.f, voltage(4), h8h12, 0xefu, 1u) == 8);
    // Without manual exclusions, existing OMIT hold behavior is unchanged.
    assert(quantizeWithExclusions(.9f, voltage(12), table, kAllDegrees, table) == 12);

    using namespace registers;
    assert(candidates(LOW) == 0x11u);
    assert(candidates(MIDDLE) == 0x55u);
    assert(candidates(UPPER) == 0xffu);
    assert(registers::density(4.f, 0.f, false, 3) == 3);
    assert(registers::density(1.f, 0.f, true, 3) == 1);
    assert(registers::density(1.f, 5.f, true, 3) == 2);
    assert(registers::density(1.f, 10.f, true, 3) == 3);
    unsigned chord = (1u << 0) | (1u << 4);
    assert(selected(MIDDLE, chord, 1, 1, true) == 0x01u);
    assert(selected(MIDDLE, chord, 1, 2, true) == 0x11u);
    assert(selected(MIDDLE, chord, 0, 1, true) == 0x11u);
    assert(selected(MIDDLE, chord, 0, 3, false) == 0x54u);
    assert(selected(LOW, chord, 1, 1, false) == 0x01u);
    assert(selected(LOW, chord, 0, 1, true) == 0x11u);
    assert(selected(LOW, chord, 0, 2, false) == 0x10u);
    assert(registers::quantizeOrHold(LOW, 5.f, 0.f, 0x11u, 0x11u) == -16);
    assert(registers::quantizeOrHold(MIDDLE, -10.f, 0.f, 0x55u, 0x55u) == -8);
    assert(registers::quantizeOrHold(UPPER, 5.f, 0.f, 0xffu, 0xffu) == 0);
    for (int octave = -4; octave <= 4; ++octave) {
        float pitch = voltage(4) + float(octave);
        assert(registers::quantizeOrHold(LOW, pitch, 0.f, 0x11u, 0x11u) == -12);
        assert(registers::quantizeOrHold(MIDDLE, pitch, 0.f, 0x55u, 0x55u) == -4);
        assert(registers::quantizeOrHold(UPPER, pitch, 0.f, 0xffu, 0xffu) == 4);
    }
    assert(registers::quantizeOrHold(UPPER, .999f, 0.f, 0xffu, 0xffu) == 7);
    assert(registers::quantizeOrHold(UPPER, 1.f, 0.f, 0xffu, 0xffu) == 0);
    assert(registers::quantizeOrHold(MIDDLE, -.001f, 0.f, 0x55u, 0x55u) == -2);
    assert(registers::quantizeOrHold(MIDDLE, 0.f, 0.f, 0x55u, 0x55u) == -8);
    assert(registers::quantizeOrHold(MIDDLE, 0.f, voltage(-4), 0, 0x11u) == -4);
    assert(registers::quantizeOrHold(MIDDLE, 0.f, voltage(-6), 0, 0x11u) == -4);
    for (int root = 0; root < 8; ++root) {
        for (int chordMask = 1; chordMask < 256; ++chordMask) {
            for (int reg = LOW; reg <= MIDDLE; ++reg) {
                Register r = static_cast<Register>(reg);
                for (int include = 0; include < 2; ++include) {
                    unsigned mask = selected(r, unsigned(chordMask), root, 1, include != 0);
                    assert(mask && !(mask & ~candidates(r)));
                    if (!include)
                        assert(!(mask & (1u << root)));
                }
            }
        }
    }

    assert(std::fabs(harmony::voltage(1) + 3.f) < 1e-6f);
    assert(harmony::rootHarmonic(false, 0.f) == 1);
    assert(harmony::rootHarmonic(true, 0.f) == 8);
    assert(harmony::rootHarmonic(true, -10.f) == 1);
    assert(harmony::rootHarmonic(true, -3.001f) == 1);
    assert(harmony::rootHarmonic(true, 1.f) == 15);
    assert(harmony::rootHarmonic(true, std::nextafter(1.f, 2.f)) == 8);
    assert(harmony::rootHarmonic(true, 2.f) == 8);
    assert(harmony::rootHarmonic(true, 10.f) == 8);
    assert(harmony::rootHarmonic(true, 1.99f) == 15);
    assert(harmony::rootHarmonic(true, NAN) == 0);
    for (int n = 1; n <= 15; ++n) {
        assert(std::fabs(harmony::voltage(n) - float(std::log2(double(n) / 8.))) < 1e-6f);
        assert(harmony::rootHarmonic(true, harmony::voltage(n)) == n);
        if (n < 15) {
            float midpoint = (harmony::voltage(n) + harmony::voltage(n + 1)) / 2.f;
            assert(harmony::rootHarmonic(true, midpoint - 1e-5f) == n);
            assert(harmony::rootHarmonic(true, midpoint + 1e-5f) == n + 1);
        }
    }
    for (int n = 8; n <= 15; ++n) {
        for (int octave = 1; octave <= 5; ++octave) {
            float input = harmony::voltage(n) + float(octave);
            if (input > 1.f)
                assert(harmony::rootHarmonic(true, input) == n);
        }
    }
    const int expectedH1Order[] = {1, 2, 4, 8, 6, 12, 3, 9, 10, 5, 15, 14, 7, 11, 13};
    unsigned expectedMask = 0;
    for (int count = 1; count <= 15; ++count) {
        expectedMask |= 1u << expectedH1Order[count - 1];
        assert(harmony::chord(1, count) == expectedMask);
    }
    assert(harmony::chord(8, 2) == ((1u << 8) | (1u << 4)));
    assert(harmony::chord(15, 2) == ((1u << 15) | (1u << 5)));
    for (int root = 1; root <= 15; ++root) {
        unsigned previous = 0;
        for (int count = 1; count <= 15; ++count) {
            unsigned mask = harmony::chord(root, count);
            assert(bitCount(mask) == count);
            assert(mask & (1u << root));
            assert((previous & mask) == previous);
            assert(bitCount(mask & ~previous) == 1);
            if (count > 1) {
                for (int n = 1; n <= 15; ++n) {
                    unsigned bit = 1u << n;
                    if (!(previous & bit))
                        assert(chordScore(mask) <= chordScore(previous | bit) + 1e-9);
                }
            }
            harmony::PolyOutput fixed = harmony::polyOutput(mask, true);
            harmony::PolyOutput compact = harmony::polyOutput(mask, false);
            assert(fixed.channels == 15);
            assert(compact.channels == count);
            int channel = 0;
            for (int n = 1; n <= 15; ++n) {
                bool active = (mask & (1u << n)) != 0;
                assert(std::fabs(fixed.pitches[n - 1] - harmony::voltage(n)) < 1e-6f);
                assert(fixed.gates[n - 1] == (active ? 10.f : 0.f));
                if (active) {
                    assert(std::fabs(compact.pitches[channel] - harmony::voltage(n)) < 1e-6f);
                    assert(compact.gates[channel] == 10.f);
                    ++channel;
                }
            }
            previous = mask;
        }
        assert(harmony::chord(root, 15) == 0xfffeu);
    }
    const unsigned selections[] = {
        0xff00u, (1u << 3), (1u << 1) | (1u << 8) | (1u << 15),
        0xaaaau, 0x5554u
    };
    for (unsigned available : selections) {
        for (int root = 1; root <= 15; ++root) {
            unsigned previous = 0;
            unsigned reference = 1u << root;
            for (int count = 1; count <= 15; ++count) {
                unsigned mask = harmony::chord(root, count, available);
                assert(!(mask & ~available));
                assert(bitCount(mask) == std::min(count, bitCount(available)));
                assert((mask & reference) == (available & reference));
                assert((previous & mask) == previous);
                if (bitCount(previous) < bitCount(available)) {
                    assert(bitCount(mask & ~previous) == 1);
                    if (count > 1 || !(available & reference)) {
                        for (int n = 1; n <= 15; ++n) {
                            unsigned bit = 1u << n;
                            if ((available & bit) && !(previous & bit)) {
                                assert(chordScore(mask | reference) <=
                                       chordScore(previous | bit | reference) + 1e-9);
                            }
                        }
                    }
                }
                previous = mask;
            }
        }
    }
    assert(harmony::chord(1, 1, 0xff00u) == (1u << 8));
    assert(harmony::chord(1, 15, 0xff00u) == 0xff00u);
    assert(harmony::polyOutput(harmony::chord(1, 15, 0xff00u), false).channels == 8);
    unsigned withoutRoot = harmony::chord(1, 4, harmony::kAllHarmonics & ~(1u << 1));
    harmony::PolyOutput dynamic = harmony::polyOutput(withoutRoot, false);
    harmony::PolyOutput fixed = harmony::polyOutput(withoutRoot, true);
    const int expectedVoices[] = {2, 4, 6, 8};
    assert(dynamic.channels == 4 && fixed.channels == 15);
    assert(fixed.gates[0] == 0.f);
    for (int c = 0; c < dynamic.channels; ++c) {
        int note = expectedVoices[c];
        assert(dynamic.pitches[c] == harmony::voltage(note));
        assert(fixed.gates[note - 1] == 10.f);
        assert(fixed.pitches[note - 1] == dynamic.pitches[c]);
    }
    assert(harmony::chord(1, 4, harmony::kAllHarmonics) == harmony::chord(1, 4));
    unsigned firstSix = 0x7eu;
    assert(std::fabs(chordScore(firstSix | (1u << 14)) - 64.6253231) < 1e-6);
    assert(std::fabs(chordScore(firstSix | (1u << 15)) - 60.2388310) < 1e-6);
    std::cout << "Quantizer tests passed.\n";
}
