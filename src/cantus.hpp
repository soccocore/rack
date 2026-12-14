#pragma once

#include <array>
#include <cstdint>

namespace cantus {

constexpr int kMinNotes = 3;
constexpr int kMaxNotes = 64;
constexpr int kLow = -1;
constexpr int kHigh = 9;

struct Melody {
    int length = 0;
    std::array<int, kMaxNotes> pitches{};
    unsigned warnings = 0;
};

enum Warning : unsigned {
    STEP_PROPORTION = 1u << 0,
    CLIMAX_PLACEMENT = 1u << 1,
    LEAP_RECOVERY = 1u << 2,
    SUCCESSIVE_LEAPS = 1u << 3,
    MECHANICAL_SEQUENCE = 1u << 4,
    EXCESSIVE_ZIGZAG = 1u << 5,
    CHORD_OUTLINE = 1u << 6
};

double voltage(int index);
bool valid(const Melody& melody);
unsigned review(const Melody& melody);
bool generate(int length, std::uint64_t seed, Melody& result);
int stepCount(float knob, float cv, bool connected);
// Negative digit codes: -1 is blank; -2 is a dash for stopped playback.
std::array<int, 4> stepDisplayDigits(int current, int total);

enum class Mode { Loop, New, End };

class Sequencer {
public:
    Melody active{};
    Melody ready{};
    bool hasActive = false;
    bool hasReady = false;
    bool readyManual = false;
    Mode mode = Mode::Loop;
    bool running = false;
    bool ended = false;
    int position = -1;
    double cv = 0.;

    void offer(const Melody& melody, bool manual);
    void discardReady();
    void clock();
    void rearm();
};

}
