#pragma once

#include <array>

namespace motive {

constexpr int kMaxEvents = 256;
constexpr int kMaxExpressionPoints = 2 * kMaxEvents + 1;
constexpr double kDynamicsCenter = 5.;
constexpr double kMotiveDepth = .90;
constexpr double kGestureDepth = 1.50;
constexpr double kAccentDepth = .60;
constexpr double kExpressiveAccentDepth = 2.60;
constexpr double kR3AccentDepth = 5.;
constexpr double kDynamicsMinimum = 2.;
constexpr double kDynamicsMaximum = 8.;
constexpr double kR3DynamicsMaximum = 10.;
constexpr double kDynamicsTransitionSeconds = .01;

enum class ExpressionShape {
    Lean, Release, Swell, Delayed, Anticipation, Bloom, Withdrawal, Sustained, Inverted, Count
};

enum class Emphasis : unsigned char { None, Light, Accent, Strong, Marcato, Withdrawal, Count };

struct ExpressionPoint {
    float beat = 0.f, value = 0.f, slope = 0.f, detailBeats = 0.f;
};

struct ExpressiveAccent {
    float center = 0.f, attack = 0.f, release = 0.f, amplitude = 0.f, importance = 0.f;
    float duration = 0.f;
    bool structural = false;
    Emphasis emphasis = Emphasis::None;
};

struct GestureExpression {
    ExpressionShape shape = ExpressionShape::Sustained;
    float destination = 0.f, directionalChange = 0.f, curvature = 0.f;
    int source = -1;
};

struct ExpressionPlan {
    int motiveCount = 0, gestureCount = 0, accentCount = 0, groups = 0;
    double accentDepth = kAccentDepth;
    std::array<ExpressionPoint, 8> motive{};
    std::array<ExpressionPoint, kMaxExpressionPoints> gesture{};
    std::array<ExpressiveAccent, kMaxEvents> accents{};
    std::array<GestureExpression, kMaxEvents> gestures{};
};

struct ExpressionValue {
    double motive = 0., gesture = 0., accent = 0., voltage = kDynamicsCenter;
};

struct Score;
struct Rng;
struct VariationCorrespondence;
bool operator==(const ExpressionPlan& a, const ExpressionPlan& b);
bool validExpression(const Score& score);
void generateExpression(Score& score, Rng& rng);
void varyExpression(Score& score, const Score& base, Rng& rng, double amount,
                    const VariationCorrespondence* correspondence = nullptr);
ExpressionValue evaluateExpression(const ExpressionPlan& plan, double beat, double bpm,
                                   double width = 1., double marcato = 1.);
double accentPeakBeat(const ExpressionPlan& plan, int index, double bpm, double width = 1.);
Emphasis inferLegacyEmphasis(const ExpressiveAccent& accent, double depth);

}
