#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include "motive_expression.hpp"
#include "motive_performance.hpp"
#include "motive_written.hpp"
#include "motive_hierarchy.hpp"
#include "motive_variation.hpp"

namespace motive {

namespace composer { struct Workspace; }

constexpr int kModeCount = 8;

enum class Trajectory { Arch, Ascending, Descending, Inverted, Double, Interrupted, Plateau,
                        Oscillating, Fragmenting, Converging, Count };
enum class Form { A, AA, AAprime, AB, ABA, ABAprime, AAprimeB, ABBprime, ABC, AAprimeAdouble,
                  ABAprimeBprime, Fragment, Expand, Sequence, Continuous, Count };
enum class Climax { Unified, Distributed, Secondary, Multiple, Initial, Terminal, Absent, Count };
enum class Closure { Complete, Partial, Motivic, Suspended, Open, Abrupt, Liquidation, Count };
enum class Relation { Reinforce, Counter, Independent, Displace, Transfer, Count };
enum class Expectation { Strong, Moderate, Delayed, Redirect, Violate, Count };
enum Dimension { Register, Harmony, Interval, Density, Rhythm, Accent, Surprise, Instability, Dimensions };
enum class Cell { Regular, LongShort, ShortLong, Accelerate, Decelerate, Arch, Inverted,
                  Additive, Interrupted, Palindrome, Harmonic, Count };
enum class RhythmCharacter { RegularMetric, SyncopatedMetric, Additive, Proportional,
    WellFormed, BalancedIrregular, Gestural, Fragmented, Nonmetrical, Count };
enum class MetricHierarchy { Binary, Ternary, Mixed, Additive223, Additive232,
    Additive322, Additive34, Additive43, Count };
enum class TemporalConstruction { Divisive, Additive, Proportional, WellFormed, Balanced, Mixed, Count };
enum class MetricRelationship { Reinforcing, Syncopating, Displacing, CrossGrouping, Independent, Count };
enum class RhythmicDevelopment { Stable, Elaborating, Simplifying, Accelerating, Decelerating,
    Alternating, Fragmenting, Accumulating, DepartingReturning, Symmetrical, Count };
enum class ComplexityTrajectory { Stable, Increasing, Decreasing, Arch, InvertedArch,
    DelayedDisruption, Interruption, Alternating, DepartureReturn, Count };
enum Transform { Transpose = 1, Invert = 2, Reverse = 4, Augment = 8, Diminish = 16,
                 Fragment = 32, Extend = 64, Widen = 128, Narrow = 256, Redistribute = 512,
                 Reaccent = 1024, Substitute = 2048 };

struct Curve {
    Trajectory family = Trajectory::Plateau;
    Relation relation = Relation::Reinforce;
    double intensity = 1., offset = 0., curvature = 0.;
    int count = 2;
    std::array<double, 8> times{{0., 1.}}, values{{.5, .5}};
    double at(double t) const;
};

struct GesturePlan {
    std::uint16_t first = 0, size = 0, transforms = 0;
    std::int16_t source = -1; // Earlier gesture index, not an event index.
    std::int8_t direction = 1, expansion = 1, target = 0;
    Cell cell = Cell::Regular;
};

enum class StructuralFunction : std::uint8_t {
    Anchor, GestureBeginning, GestureLandmark, PrincipalArrival,
    CharacteristicInterval, LocalClimax, Resolution, Destination, Count
};

struct MelodicSkeletonNote {
    std::uint16_t attack = 0;
    std::int16_t gesture = 0;
    std::int8_t degree = 0;
    StructuralFunction function = StructuralFunction::GestureLandmark;
    float position = 0.f, importance = 0.f;
};

inline bool operator==(const MelodicSkeletonNote& a, const MelodicSkeletonNote& b) {
    return a.attack == b.attack && a.gesture == b.gesture && a.degree == b.degree &&
           a.function == b.function && a.position == b.position && a.importance == b.importance;
}

struct RhythmPlan {
    RhythmCharacter character = RhythmCharacter::RegularMetric;
    MetricHierarchy hierarchy = MetricHierarchy::Binary;
    TemporalConstruction construction = TemporalConstruction::Divisive;
    MetricRelationship relationship = MetricRelationship::Reinforcing;
    RhythmicDevelopment development = RhythmicDevelopment::Stable;
    ComplexityTrajectory complexityTrajectory = ComplexityTrajectory::Stable;
    double metricStrength = 1.;
    double complexity = 0.;
    double targetComplexity = 0.;
    double localComplexityCeiling = 0.;
    std::uint32_t metricSeed = 1;
};

struct MotivePlan {
    Curve primary;
    Form form = Form::A;
    Climax climax = Climax::Absent;
    Closure closure = Closure::Open;
    Expectation expectation = Expectation::Moderate;
    double strength = 0., peak = .5, secondary = .25, fulfillment = .5;
    int direction = 1, groups = 0;
    bool inferred = false;
    RhythmPlan rhythm;
    int skeletonCount = 0;
    bool skeletonInferred = false;
    std::array<MelodicSkeletonNote, kMaxEvents> skeleton{};
    std::array<Curve, Dimensions> dimensions{};
    std::array<GesturePlan, kMaxEvents> gestures{};
};

struct Distance {
    double note = 0., gesture = 0., motive = 0.;
};

struct Event {
    double onset = 0.;
    double span = 0.;
    double available = 0.;
    double duration = 0.;
    int degree = 0;
    double accent = 0.;
    int group = 0;
};

inline bool operator==(const Event& a, const Event& b) {
    return a.onset == b.onset && a.span == b.span && a.available == b.available &&
           a.duration == b.duration && a.degree == b.degree &&
           a.accent == b.accent && a.group == b.group;
}

struct CharacterSettings {
    double connectedness = .6;
    double accentFrequency = 1.;
    double punctuation = 1.;
    double articulationContrast = 1.;
    double consistency = .75;
    double harmonicSensitivity = 1.;
    double metricAttachment = .6;
    double space = .3;
};

struct Settings {
    double length = 4.;
    double density = 0.;
    double complexity = 0.;
    int range = 8;
    int mode = 0;
    CharacterSettings character;
};

struct RenderingSettings {
    double gateSeparation = 1.;
    double minimumGapSeconds = .01;
    bool forceRetrigger = false;
    double velocityCenter = 70.;
    double velocityDepth = 1.;
    double dynamicsDepth = 1.;
    double accentStrength = 1.;
    double accentWidth = 1.;
    double marcatoStrength = 1.;
    double motiveDepth = 1.;
    double gestureDepth = 1.;
    double rubato = 1.;
};

struct AttackBudget {
    int minimum = 0, target = 0, maximum = 0, realized = 0;
};

inline bool operator==(const AttackBudget& a, const AttackBudget& b) {
    return a.minimum == b.minimum && a.target == b.target &&
           a.maximum == b.maximum && a.realized == b.realized;
}

AttackBudget densityBudget(double density, double length);

struct Score {
    double length = 4.;
    int mode = 0;
    int count = 0;
    Settings settings;
    MotivePlan plan;
    ExpressionPlan expression;
    PerformancePlan interpretation;
    std::array<Event, kMaxEvents> events{};
    WrittenTimeline written;
    AttackBudget budget;
    MetricStructure metric;
    GesturalStructure gestural;
};

bool operator==(const Score& a, const Score& b);
bool validWrittenTimeline(const Score& score);
bool compileWrittenTimeline(Score& score);
bool writtenFromLegacy(Score& score);
bool validMetricStructure(const Score& score);
bool validGesturalStructure(const Score& score);
bool buildMetricStructure(Score& score, bool inferred);
bool buildGesturalStructure(Score& score, bool inferred);
// Building blocks of the gestural hierarchy shared by composition, Variation and inference.
int appendGestureGroup(Score& score, int gesture, int firstWritten, int endWritten, int& previousGroup);
bool appendGestureSegments(Score& score, int group, int firstWritten, int endWritten, int gesture);
int metricContaining(const Score& score, const RationalBeat& position);
double metricImportanceAt(const Score& score, const RationalBeat& position);
bool metricBoundaryAt(const Score& score, const RationalBeat& position);
bool distanceToMetricBoundary(const Score& score, const RationalBeat& position, RationalBeat& distance);
bool operator==(const MotivePlan& a, const MotivePlan& b);
void inferPlan(Score& score);
void inferRhythmPlan(Score& score);
bool validPlan(const Score& score);
bool buildMelodicSkeleton(Score& score, bool inferred);
bool validMelodicSkeleton(const Score& score);
bool structural(const Score& score, int index);
double realized(const Score& score, int index, Dimension dimension);
Distance perceptualDistance(const Score& score, const Score& base);
// Melodic coherence plus agreement with the plan curves (higher is better, usually negative).
double compositionQuality(const Score& score);
bool operator==(const Settings& a, const Settings& b);
double harmonicVoltage(int degree);
double modePitch(int mode, int degree);
double tenneyHeight(int mode, int from, int to);
bool validScore(const Score& score);
void quantizeRhythm(Score& score);
double velocityForNote(const Score& score, int index, double bpm, const RenderingSettings& rendering);

struct Rng {
    std::uint32_t state = 1;
    std::uint32_t next();
    double unit();
    std::uint32_t bounded(std::uint32_t bound);
};

class Engine {
public:
    Score base;
    Score performance;
    Rng rng;
    bool playing = false;
    bool gate = false;
    bool noteOn = false;
    bool end = false;
    bool resting = false;
    double position = 0.;
    double pitch = 0.;
    double accent = 0.;
    double dynamics = kDynamicsCenter;
    double velocity = 70. * 10. / 127.;
    RenderingSettings rendering;
    VariationReport variationReport;
    double scorePosition() const;
    int currentEvent() const { return playing && !resting && nextEvent > 0 ? nextEvent - 1 : -1; }

    explicit Engine(std::uint32_t seed = 1);
    void reset(const Settings& settings);
    void commit(const Score& score);
    void start(double variation, double bpm = 120.);
    void advance(double bpm, double sampleRate);
    void stop();

private:
    int nextEvent = 0;
    double gateEnd = 0.;
    double positionError = 0.;
    double dynamicsFrom = kDynamicsCenter, transitionElapsed = 0., detailBpm = 120.;
    double gateSeparation = 1., minimumGapSeconds = .01;
    bool forceRetrigger = false;
    std::array<double, kMaxEvents> noteEnd{};
    std::array<bool, kMaxEvents> followedByRest{};
    RenderingSettings smoothedRendering;
    bool transitioning = false, resetDetail = false;
    // Composition and variation working copies, allocated once at construction so neither
    // composing nor varying places a full Score on the (audio-thread) stack. `trial` holds an
    // independent recomposition while `scratch` serves as compose()'s own working copy.
    std::unique_ptr<Score> scratch, trial;
    // R6 composer working memory, allocated with the engine.
    std::unique_ptr<composer::Workspace, void (*)(composer::Workspace*)> workspace;
    VariationBaseline baseline;
    bool baselineReady = false;
    void compose(Score& score, const Settings& settings,
                 const Score* metricReference = nullptr, int attempts = 3);
    void render(double bpm);
};

}
