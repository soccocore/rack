#pragma once

#include "motive_expression.hpp"
#include "motive_time.hpp"

#include <array>
#include <cstdint>

namespace motive {

enum class VariationStrategy : std::uint8_t {
    Exact, Interpretive, Articulative, Melodic, Rhythmic, SilenceCentered,
    Elaborative, Reductive, Transformational, Independent, Count
};

// Varied side: Retained (one-to-one), Elaborated (extra attack derived from a base attack),
// Merged (one varied attack standing for several base attacks), Inserted (no base source).
// Base side: Retained, Elaborated (has derived attacks), Merged (absorbed), Removed.
enum class AttackLink : std::uint8_t { Retained, Elaborated, Merged, Inserted, Removed, Count };

enum class VariationOperation : std::uint8_t {
    None, Interpretation, Articulation, Pitch, StructuralPitch, Rotation, Reversal,
    Redistribution, FamilyReplacement, Augmentation, Diminution, RestDuration,
    RestDisplacement, RestFragmentation, RestConsolidation, RestIntroduction, RestRemoval,
    Repetition, Passing, Neighbor, Anticipation, Reduction, Inversion, Transposition,
    Independent, Count
};

enum class RestFunction : std::uint8_t {
    None, Breath, Hesitation, Interruption, Punctuation, Separation, Structural, Terminal, Count
};

struct VariationCorrespondence {
    int baseCount = 0, variedCount = 0;
    bool aligned = false; // true when inferred by bounded alignment instead of recorded
    std::array<std::int16_t, kMaxEvents> variedSource{};
    std::array<AttackLink, kMaxEvents> variedLink{};
    std::array<VariationOperation, kMaxEvents> variedOperation{};
    std::array<std::int16_t, kMaxEvents> baseTarget{};
    std::array<AttackLink, kMaxEvents> baseLink{};
};

struct VariationDistance {
    double pitch = 0., function = 0., displacement = 0., insertion = 0., duration = 0.,
           subdivision = 0., gesture = 0., silence = 0., articulation = 0., expression = 0.;
    double skeletonPitch = 0.;
    double surface = 0., gestural = 0., structural = 0., overall = 0.;
    int inserted = 0, removed = 0;
};

struct VariationMaterial {
    int low = 0, high = 0;
    double complexity = 0., attachment = 0., space = 0.;
    std::uint32_t families = 0;
    std::int32_t binaryLimit = 0;
    RationalBeat floor, baseSilence;
    std::array<float, kMaxEvents> importance{};
    std::array<bool, kMaxEvents> skeletal{};
    bool runs = false, splittable = false;
};

struct VariationBaseline {
    double quality = 0., complexity = 0., mathematical = 0., alignment = 0., coherence = 0., silence = 0.;
    VariationMaterial material;
    int mode = 0;
};

struct VariationReport {
    VariationStrategy selected = VariationStrategy::Exact;
    VariationStrategy realized = VariationStrategy::Exact;
    bool fallback = false;
    int candidates = 0;
    std::uint32_t operations = 0; // bit mask of VariationOperation values
    double cost = 0.;
    VariationDistance distance;
    VariationCorrespondence correspondence;
};

struct Score;
struct Rng;
enum class StructuralFunction : std::uint8_t;

// Rhythmic and melodic context of one attack shared by performance timing and expression
// (R5c section 44), read from the committed hierarchies, skeleton and written silence rather
// than reconstructed from adjacent duration contrast.
struct StructuralContext {
    double metric = .5;       // metrical importance of the written onset
    double syncopation = 0.;  // strength of the stronger metric position the note sustains across
    double skeleton = 0.;     // melodic-skeleton importance, zero for non-skeletal attacks
    double position = 0.;     // position within the enclosing subdivision
    double acceleration = 0.; // log ratio of the previous to the current span (> 0 accelerating)
    double importance = 0.;   // combined structural importance in [0, 1]
    int function = -1;        // StructuralFunction, or -1 when not in the skeleton
    int depth = 0, family = 0; // gestural hierarchy depth and enclosing tuplet (actual * 16 + normal)
    bool ornamental = false, gestureBeginning = false, gestureEnding = false;
    bool accelerationDestination = false, recurrence = false;
    RestFunction restBefore = RestFunction::None, restAfter = RestFunction::None;
};

const char* variationStrategyName(VariationStrategy strategy);
const char* attackLinkName(AttackLink link);
const char* variationOperationName(VariationOperation operation);
const char* restFunctionName(RestFunction function);

RestFunction classifyRest(const Score& score, int written);
double restResistance(RestFunction function);
double writtenSilence(const Score& score);
StructuralContext structuralContext(const Score& score, int attack);

void identityCorrespondence(int count, VariationCorrespondence& correspondence);
bool validCorrespondence(const Score& base, const Score& varied,
                         const VariationCorrespondence& correspondence);
// Banded ordered alignment for unrelated material (independent composition).
void alignAttacks(const Score& base, const Score& varied, VariationCorrespondence& correspondence);
VariationDistance variationDistance(const Score& base, const Score& varied,
                                    const VariationCorrespondence& correspondence);

double strategyWeight(const Score& base, VariationStrategy strategy, double variation);
VariationStrategy chooseVariationStrategy(const Score& base, double variation, Rng& rng,
                                          std::uint32_t excluded, const VariationMaterial* material = nullptr);
// Transforms the written composition of `varied` (initially a copy of base). Returns false
// when the strategy is infeasible; `varied` is then unspecified.
bool transformComposition(const Score& base, Score& varied, VariationStrategy strategy,
                          double variation, Rng& rng, VariationCorrespondence& correspondence,
                          std::uint32_t& operations, const VariationMaterial* material = nullptr);
void transformArticulation(Score& varied, Rng& rng, double variation);
// Section 9: redistributes articulation so Variation does not systematically change the overall
// degree of connection. The legato count is redrawn symmetrically around the committed
// proportion (spread grows with Variation) and notes are reconnected or detached to meet it.
void balanceArticulation(Score& varied, const Score& base, const VariationCorrespondence& correspondence,
                         Rng& rng, double variation);
// Applies exactly one named operation through the normal compilation and validation path, for
// fixture tests and diagnostics. Returns false when the operation does not apply to `base`.
bool applyVariationOperation(const Score& base, Score& varied, VariationOperation operation,
                             double variation, Rng& rng, VariationCorrespondence& correspondence,
                             std::uint32_t& operations);
VariationStrategy realizedStrategy(const Score& base, const Score& varied,
                                   const VariationCorrespondence& correspondence);
void measureVariationBaseline(const Score& score, VariationBaseline& baseline);
double variationCost(const Score& varied, VariationStrategy strategy, double variation,
                     const VariationDistance& distance, const VariationBaseline& baseline);
// Committed invariants that every variation must preserve (length, downbeat, meter, budget,
// range, settings and silence rules).
bool preservesCommittedIdentity(const Score& base, const Score& varied);

}
