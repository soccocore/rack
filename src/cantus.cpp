#include "cantus.hpp"

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

namespace cantus {
namespace {

int floorDiv8(int value) {
    return value >= 0 ? value / 8 : -((-value + 7) / 8);
}

int identity(int index) {
    return 8 + index - 8 * floorDiv8(index);
}

struct Candidate {
    double score;
    Melody line;
};

double scoreLine(const Melody& melody, unsigned warnings) {
    int steps = 0;
    for (int i = 1; i < melody.length; ++i)
        steps += std::abs(melody.pitches[i] - melody.pitches[i - 1]) == 1;
    int count = 0;
    for (unsigned bits = warnings; bits; bits >>= 1)
        count += bits & 1u;
    return -10. * std::abs(double(steps) / (melody.length - 1) - .6) - count;
}

}

double voltage(int index) {
    return std::log2(double(identity(index)) / 8.) + floorDiv8(index);
}

static bool validMove(int from, int to) {
    int distance = std::abs(to - from);
    return distance >= 1 && distance <= 4 &&
           1200. * std::abs(voltage(to) - voltage(from)) <= 750.;
}

bool valid(const Melody& m) {
    if (m.length < kMinNotes || m.length > kMaxNotes ||
        m.pitches[0] != 0 || m.pitches[m.length - 1] != 0 ||
        std::abs(m.pitches[m.length - 2]) != 1)
        return false;
    int maxPitch = kLow - 1;
    int peakCount = 0;
    int peakPos = -1;
    for (int i = 0; i < m.length; ++i) {
        int p = m.pitches[i];
        if (p < kLow || p > kHigh)
            return false;
        if (p > maxPitch) {
            maxPitch = p;
            peakCount = 1;
            peakPos = i;
        }
        else if (p == maxPitch)
            ++peakCount;
        if (i && !validMove(m.pitches[i - 1], p))
            return false;
    }
    return peakCount == 1 && peakPos > 0 && peakPos < m.length - 1;
}

unsigned review(const Melody& m) {
    std::array<int, kMaxNotes - 1> moves{};
    int steps = 0, reversals = 0, peak = 0;
    unsigned warnings = 0;
    for (int i = 1; i < m.length; ++i) {
        if (m.pitches[i] > m.pitches[peak])
            peak = i;
        moves[i - 1] = m.pitches[i] - m.pitches[i - 1];
        steps += std::abs(moves[i - 1]) == 1;
        if (i >= 2) {
            int a = moves[i - 2], b = moves[i - 1];
            reversals += a * b < 0;
            if (std::abs(a) >= 3 && !(a * b < 0 && std::abs(b) == 1))
                warnings |= LEAP_RECOVERY;
            if (std::abs(a) >= 2 && std::abs(b) >= 2 && a * b > 0)
                warnings |= SUCCESSIVE_LEAPS;
            int x = identity(m.pitches[i - 2]), y = identity(m.pitches[i - 1]), z = identity(m.pitches[i]);
            if (a * b > 0 && ((x == 8 || y == 8 || z == 8) &&
                              (x == 10 || y == 10 || z == 10) &&
                              (x == 12 || y == 12 || z == 12)))
                warnings |= CHORD_OUTLINE;
        }
    }
    double ratio = double(steps) / (m.length - 1);
    if (ratio < .55 || ratio > .65)
        warnings |= STEP_PROPORTION;
    if (peak < m.length / 3 || peak > 2 * m.length / 3)
        warnings |= CLIMAX_PLACEMENT;
    if (reversals > .7 * std::max(1, m.length - 2))
        warnings |= EXCESSIVE_ZIGZAG;
    for (int i = 0; i + 5 < m.length - 1; ++i)
        if (moves[i] == moves[i + 2] && moves[i] == moves[i + 4] &&
            moves[i + 1] == moves[i + 3] && moves[i + 1] == moves[i + 5])
            warnings |= MECHANICAL_SEQUENCE;
    return warnings;
}

bool generate(int n, std::uint64_t seed, Melody& result) {
    if (n < kMinNotes || n > kMaxNotes)
        return false;
    std::mt19937_64 rng(seed);
    auto integer = [&rng](int lo, int hi) {
        return std::uniform_int_distribution<int>(lo, hi)(rng);
    };
    auto noise = [&rng]() {
        return std::uniform_real_distribution<double>(-.65, .65)(rng);
    };
    bool found = false;
    double best = 0.;
    for (int attempt = 0; attempt < 4; ++attempt) {
        int peakPos = integer(std::max(1, n / 3), std::min(n - 2, 2 * n / 3));
        int penult = n > 3 && integer(0, 1) ? -1 : 1;
        int peakMax = std::min(kHigh, std::min(4 * peakPos,
            peakPos < n - 2 ? penult + 4 * (n - 2 - peakPos) : 1));
        int peakMin = penult == 1 && peakPos != n - 2 ? 2 : 1;
        if (peakMax < peakMin)
            continue;
        int peak = integer(n < 6 ? peakMin : std::max(peakMin, std::min(5, peakMax)), peakMax);
        if (peakPos == n - 2)
            peak = penult = 1;
        Candidate initial{};
        initial.line.length = 1;
        initial.line.pitches[0] = 0;
        std::vector<Candidate> beam(1, initial);
        for (int pos = 1; pos < n && !beam.empty(); ++pos) {
            std::vector<Candidate> expanded;
            for (const Candidate& candidate : beam) {
                int prev = candidate.line.pitches[pos - 1];
                int lo = kLow, hi = peak - 1;
                if (pos == n - 1) lo = hi = 0;
                else if (pos == n - 2) lo = hi = penult;
                else if (pos == peakPos) lo = hi = peak;
                for (int idx = lo; idx <= hi; ++idx) {
                    int move = idx - prev;
                    if (idx < kLow || idx > kHigh || !validMove(prev, idx) ||
                        (pos != peakPos && idx >= peak))
                        continue;
                    int targetPos = pos < peakPos ? peakPos : n - 2;
                    int target = pos < peakPos ? peak : penult;
                    if (pos < targetPos && std::abs(target - idx) > 4 * (targetPos - pos))
                        continue;
                    Candidate next = candidate;
                    next.line.pitches[pos] = idx;
                    next.line.length = pos + 1;
                    int steps = 0;
                    for (int i = 1; i <= pos; ++i)
                        steps += std::abs(next.line.pitches[i] - next.line.pitches[i - 1]) == 1;
                    double local = -2. * std::abs(double(steps) / pos - .6)
                                   - .3 * std::max(0, std::abs(move) - 2);
                    if (pos >= 2) {
                        int before = prev - candidate.line.pitches[pos - 2];
                        if (std::abs(before) >= 3)
                            local += before * move < 0 && std::abs(move) == 1 ? .8 : -.8;
                        if (pos >= 3) {
                            int earlier = candidate.line.pitches[pos - 2] - candidate.line.pitches[pos - 3];
                            if (earlier * before < 0 && before * move < 0)
                                local -= .4;
                        }
                        if (pos >= 4 &&
                            before == candidate.line.pitches[pos - 3] - candidate.line.pitches[pos - 4] &&
                            move == candidate.line.pitches[pos - 2] - candidate.line.pitches[pos - 3])
                            local -= 1.;
                    }
                    local += (move > 0) == (pos <= peakPos) ? .15 : -.15;
                    next.score += local + noise();
                    expanded.push_back(next);
                }
            }
            std::stable_sort(expanded.begin(), expanded.end(),
                [](const Candidate& a, const Candidate& b) { return a.score > b.score; });
            if (expanded.size() > 48)
                expanded.resize(48);
            beam.swap(expanded);
        }
        for (const Candidate& candidate : beam) {
            if (!valid(candidate.line))
                continue;
            unsigned warnings = review(candidate.line);
            double score = scoreLine(candidate.line, warnings);
            if (!found || score > best) {
                found = true;
                best = score;
                result = candidate.line;
                result.warnings = warnings;
            }
        }
    }
    return found;
}

int stepCount(float knob, float cv, bool connected) {
    float value = connected ? kMinNotes + std::max(0.f, std::min(10.f, cv)) *
                                           (kMaxNotes - kMinNotes) / 10.f : knob;
    return int(std::round(std::max(float(kMinNotes), std::min(float(kMaxNotes), value))));
}

std::array<int, 4> stepDisplayDigits(int current, int total) {
    return {{current < 10 ? -1 : current / 10, current == 0 ? -2 : current % 10,
             total < 10 ? total : total / 10, total < 10 ? -1 : total % 10}};
}

void Sequencer::offer(const Melody& melody, bool manual) {
    ready = melody;
    hasReady = true;
    readyManual = manual;
}

void Sequencer::discardReady() {
    hasReady = false;
    readyManual = false;
}

void Sequencer::clock() {
    if (ended)
        return;
    bool boundary = !hasActive || position == active.length - 1;
    if (hasActive && boundary && mode == Mode::End && !(hasReady && readyManual)) {
        running = false;
        ended = true;
        cv = 0.;
        return;
    }
    if (hasReady && (!hasActive || readyManual || (mode == Mode::New && boundary))) {
        active = ready;
        hasActive = true;
        discardReady();
        position = -1;
    }
    if (hasActive) {
        position = (position + 1) % active.length;
        cv = voltage(active.pitches[position]);
        running = true;
    }
}

void Sequencer::rearm() {
    if (!running) {
        hasActive = false;
        position = -1;
        cv = 0.;
    }
    ended = false;
}

}
