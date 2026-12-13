#include "harmony.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <limits>

namespace harmony {
namespace {

int gcd(int a, int b) {
    while (b != 0) {
        int remainder = a % b;
        a = b;
        b = remainder;
    }
    return a;
}

const std::array<float, kMaxNotes + 1>& harmonicVoltages() {
    static const std::array<float, kMaxNotes + 1> volts = [] {
        std::array<float, kMaxNotes + 1> result{};
        for (int n = 1; n <= kMaxNotes; ++n)
            result[n] = float(std::log2(double(n) / 8.));
        return result;
    }();
    return volts;
}

using PairDistances = std::array<std::array<double, kMaxNotes + 1>, kMaxNotes + 1>;

const PairDistances& pairDistances() {
    static const PairDistances pairs = [] {
        PairDistances result{};
        for (int a = 1; a <= kMaxNotes; ++a) {
            for (int b = 1; b <= kMaxNotes; ++b) {
                int divisor = gcd(a, b);
                result[a][b] = std::log2(double((a / divisor) * (b / divisor)));
            }
        }
        return result;
    }();
    return pairs;
}

int bestNext(unsigned selected, unsigned available, const PairDistances& pairs) {
    double best = std::numeric_limits<double>::infinity();
    int choice = 0;
    for (int note = 1; note <= kMaxNotes; ++note) {
        unsigned bit = 1u << note;
        if (!(available & bit) || (selected & bit))
            continue;
        double candidateScore = 0.;
        for (int other = 1; other <= kMaxNotes; ++other) {
            if (selected & (1u << other))
                candidateScore += pairs[note][other];
        }
        // Treat rounding differences between equal logarithmic sums as ties.
        if (candidateScore < best - 1e-10) {
            best = candidateScore;
            choice = note;
        }
    }
    return choice;
}

struct ChordTable {
    std::array<std::array<unsigned, kMaxNotes>, kMaxNotes + 1> masks{};

    ChordTable() {
        const auto& pairs = pairDistances();
        for (int root = 1; root <= kMaxNotes; ++root) {
            unsigned selected = 1u << root;
            masks[root][0] = selected;
            for (int count = 2; count <= kMaxNotes; ++count) {
                int choice = bestNext(selected, kAllHarmonics, pairs);
                assert(choice);
                selected |= 1u << choice;
                masks[root][count - 1] = selected;
            }
        }
    }
};

}

unsigned chord(int root, int noteCount) {
    assert(root >= 1 && root <= kMaxNotes);
    noteCount = std::max(kMinNotes, std::min(kMaxNotes, noteCount));
    static const ChordTable table;
    return table.masks[root][noteCount - 1];
}

unsigned chord(int root, int noteCount, unsigned available) {
    assert(root >= 1 && root <= kMaxNotes);
    assert(available && !(available & ~kAllHarmonics));
    if (available == kAllHarmonics)
        return chord(root, noteCount);
    noteCount = std::max(kMinNotes, std::min(kMaxNotes, noteCount));
    unsigned rootBit = 1u << root;
    unsigned selected = available & rootBit;
    int count = selected ? 1 : 0;
    const auto& pairs = pairDistances();
    while (count < noteCount && (available & ~selected)) {
        int next = bestNext(selected | rootBit, available, pairs);
        assert(next);
        selected |= 1u << next;
        ++count;
    }
    return selected;
}

float voltage(int note) {
    assert(note >= 1 && note <= kMaxNotes);
    return harmonicVoltages()[note];
}

int rootHarmonic(bool connected, float volts) {
    if (!connected)
        return 1;
    if (!std::isfinite(volts))
        return 0;
    if (volts > 1.f)
        volts = std::fmod(volts, 1.f);
    const auto& pitches = harmonicVoltages();
    if (volts <= pitches[1])
        return 1;
    if (volts >= pitches[kMaxNotes])
        return kMaxNotes;
    int best = 1;
    float bestDistance = std::fabs(volts - pitches[1]);
    for (int n = 2; n <= kMaxNotes; ++n) {
        float distance = std::fabs(volts - pitches[n]);
        if (distance < bestDistance) {
            best = n;
            bestDistance = distance;
        }
    }
    return best;
}

PolyOutput polyOutput(unsigned mask, bool fixedChannels) {
    PolyOutput result;
    for (int n = 1; n <= kMaxNotes; ++n) {
        bool active = (mask & (1u << n)) != 0;
        if (fixedChannels || active) {
            result.pitches[result.channels] = voltage(n);
            result.gates[result.channels] = active ? 10.f : 0.f;
            ++result.channels;
        }
    }
    return result;
}

}
