#pragma once

#include <array>

namespace harmony {

constexpr int kMinNotes = 1;
constexpr int kMaxNotes = 15;
constexpr unsigned kAllHarmonics = 0xfffeu;

// Bits 1–15 represent harmonics 1–15; bit 0 is unused.
unsigned chord(int root, int noteCount);
unsigned chord(int root, int noteCount, unsigned available);
float voltage(int note);
int rootHarmonic(bool connected, float volts);

struct PolyOutput {
    std::array<float, kMaxNotes> pitches{};
    std::array<float, kMaxNotes> gates{};
    int channels = 0;
};

PolyOutput polyOutput(unsigned mask, bool fixedChannels);

}
