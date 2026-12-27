#include "strings_performer.hpp"

#include <algorithm>
#include <cmath>

namespace strings {

double kAdaptGain = .6;   // log2 force correction per observation window per unit error

namespace {
const double kPi = 3.14159265358979323846;
const double kOnsetWindow = .010;   // s after a gate rise in which a late pitch still belongs to the attack
const double kDamp = .14, kDampPeriods = 18.;   // s and periods a relaxed finger rests on the string before it lifts

inline double clampd(double x, double lo, double hi) { return x < lo ? lo : (x > hi ? hi : x); }
inline double smooth(double u) { u = clampd(u, 0., 1.); return u * u * (3. - 2. * u); }
inline double smoother(double u) { u = clampd(u, 0., 1.); return u * u * u * (u * (6. * u - 15.) + 10.); }
inline double cosine(double u) { return u <= 0. ? 0. : u >= 1. ? 1. : .5 - .5 * std::cos(kPi * u); }
const Construction kReference;

// Control voltages may be anything. A single bad value must not stay in the musician's memory.
inline double sane(double x, double otherwise = 0.) { return x > -1e6 && x < 1e6 ? x : otherwise; }
void tidy(PerformerInput& in, Construction& c) {
    if (in.construction) c = *in.construction;
    double* values[] = {&c.stiffness, &c.damping, &c.bodySize, &c.bodyResonance, &c.coupling, &c.rosin, &c.mute, &c.ring};
    for (double* v : values) *v = sane(*v);
    c.bowWidth = sane(c.bowWidth, kReference.bowWidth);
    c.finger = sane(c.finger, kReference.finger);
    for (int s = 0; s < kStrings; ++s) if (!(c.openHz[s] > 1. && c.openHz[s] < 2e4)) c.openHz[s] = kReference.openHz[s];
    in.construction = &c;
    for (GestureControl* g : {&in.force, &in.velocity, &in.position, &in.inclination}) g->intervention = sane(g->intervention);
    double* more[] = {&in.human, &in.intensity, &in.intonation, &in.portamento, &in.vibratoDepth, &in.vibratoRate, &in.vibratoDelay,
                      &in.vibratoDevelopment, &in.vibratoVariability, &in.adaptation};
    for (double* v : more) *v = sane(*v);
}
}

double forceFromVolts(double v) { return std::max(0., sane(v)); }
double velocityFromVolts(double v) { return .1 * sane(v); }
double betaFromVolts(double v) { return clampd(.5 * std::exp2(-.5 * sane(v)), kMinBeta, .5); }
double betaToVolts(double beta) { return 2. * std::log2(.5 / clampd(beta, kMinBeta, .5)); }

// ================================================================ left hand
void LeftHand::reset() {
    primed = false;
    for (int i = 0; i < kStrings; ++i) { stop[i] = StopControl(); held[i] = 0.; left[i] = 1e9; openHz[i] = 0.; }
    lastHz = -1.;
    pending = gateWas = false;
    articulating = true;
    sinceRise = since = age = 1e9;
    pendingQuiet = slideSum = slideRate = 0.;
    semis = 0.; hand = 2.; finger = 0;
    for (int i = 0; i < 5; ++i) { down[i] = false; fingerMm[i] = 0.; }
    action = FingerAction::None;
    travelling = correcting = open = false;
    x = v = xTarget = ouFast = ouSlow = involuntaryMm = 0.;
    correctIn = -1.;
    phase = amp = rateOu = depthOu = vib = 0.;
    cycleGain = ratio = 1.;
    string = 0;
    bowForceFactor = bowSpeedFactor = 1.;
    tr = HandTrace();
}

void LeftHand::updateTuning(const PerformerInput& in) {
    const Construction& c = in.construction ? *in.construction : kReference;
    for (int i = 0; i < kStrings; ++i)
        if (c.openHz[i] != openHz[i] && c.openHz[i] > 1. && c.openHz[i] < 2e4) { openHz[i] = c.openHz[i]; openLog[i] = std::log2(openHz[i]); }
}

double LeftHand::centsAt(double mm) const {
    const double L = std::max(.01, 1000. * kOpenLength * std::exp2(-semis / 12.));
    return 1200. * std::log2(L / std::max(.2 * L, L - mm));
}

// Where to play a pitch. One cost, in rough units of effort: nothing for a note under the hand, 1 plus
// 0.25 per cm for a shift, a growing amount for leaving the neck positions, and about 1 for moving the
// bow to a neighbouring string (more in legato, more for a leap). The current string is preferred, so
// notes near a boundary do not flicker between strings. An open string counts only for its own pitch,
// within kOpenTolerance: 14 cents below an open string is a different note.
LeftHand::Placement LeftHand::choose(double logHz, const PerformerInput& in, bool legato) const {
    const double tolerance = in.directPitch ? .02 : kOpenTolerance;
    auto at = [&](int i) {
        const double st = 12. * (logHz - openLog[i]);
        return Placement{i, st, std::fabs(100. * st) <= tolerance};
    };
    if (in.forcedString >= 0) return at(std::min(in.forcedString, kStrings - 1));
    int lowest = 0;
    for (int i = 1; i < kStrings; ++i) if (openLog[i] < openLog[lowest]) lowest = i;
    Placement best = at(lowest);   // below every open string: the lowest string, lengthened beyond its nut
    double least = 1e9;
    for (int i = 0; i < kStrings; ++i) {
        const Placement p = at(i);
        if (100. * p.semis < -tolerance) continue;
        double cost;
        if (p.open) cost = in.vibratoDepth > 0. ? 9. : .3;    // an open string cannot be vibrated
        else if (!primed) cost = .3 * p.semis;
        else if (p.semis >= hand - .6 && p.semis <= hand + 3.6) cost = 0.;
        else {
            const double to = std::max(.5, p.semis - 1.);
            cost = 1. + 25. * kOpenLength * std::fabs(std::exp2(-hand / 12.) - std::exp2(-to / 12.));
        }
        cost += .35 * std::max(0., p.semis - 5.) + .65 * std::max(0., p.semis - 7.);
        const int away = std::abs(i - string);
        if (primed) cost += away == 0 ? -.4 : away * (legato ? 1.1 + 2. * in.portamento : .5) + (away > 1 ? 1.5 : 0.);
        if (cost < least) { least = cost; best = p; }
    }
    return best;
}

void LeftHand::noteEvent(double from, double to, const PerformerInput& in, bool prepared) {
    const double interval = 12. * (to - from);
    ++tr.events;
    if (prepared) ++tr.preparedEvents;
    const Placement p = choose(to, in, !prepared);
    const bool crossed = p.string != string;
    const int before = crossed ? 0 : finger;
    const double L = kOpenLength * std::exp2(openLog[p.string] - to);
    const double reg = std::sqrt(clampd(L / kOpenLength, .1, 1.));
    const double scale = in.directPitch ? 0. : std::min(6., in.intonation * in.human);
    const double hurry = prepared ? 1. : 1. + .3 * std::exp(-since / .15);
    double sigma = 0., carried = 0., shiftCm = 0.;
    bool reuse = false;
    int k = 0;
    auto lift = [&]() { for (bool& d : down) d = false; };
    auto moveHand = [&]() {
        const double h = std::max(.5, p.semis - (interval > 0. ? 1. : 2.));
        shiftCm = 100. * kOpenLength * std::fabs(std::exp2(-hand / 12.) - std::exp2(-h / 12.));
        hand = h;
    };
    auto choice = [&]() { return (int)clampd(std::round(p.semis - hand) + 1., 1., 4.); };
    const bool inHand = p.semis >= hand - .6 && p.semis <= hand + 3.6;
    if (p.open) {
        action = crossed ? FingerAction::StringChange : finger > 0 ? FingerAction::LiftToOpen : FingerAction::None;
        lift();
    }
    else if (crossed || before == 0) {
        action = crossed ? FingerAction::StringChange : FingerAction::FromOpen;
        lift();
        if (!inHand) moveHand();
        k = choice();
        sigma = .5 + .04 * shiftCm;
    }
    else if (inHand) {
        k = choice();
        if (k > before) { action = FingerAction::Place; sigma = .45 * (1. + .08 * std::fabs(interval)); }
        else if (k < before) {
            if (down[k]) { action = FingerAction::Release; reuse = true; carried = fingerMm[k]; sigma = .08; }
            else { action = FingerAction::PlaceBehindRelease; sigma = .4; }
            for (int i = k + 1; i < 5; ++i) down[i] = false;
        }
        else { action = FingerAction::Slide; sigma = .25; }
    }
    else {
        action = FingerAction::Shift;
        moveHand();
        lift();
        k = choice();
        sigma = .9 + .04 * shiftCm;
        ++tr.shifts;
    }
    if (k > 0) down[k] = true;
    const double executedBefore = std::log2(std::max(1e-3, executedHz)) - (vib + tr.adaptCents) / 1200.;
    if (crossed) {
        // The finger left behind stays down until the bow has gone, so the old note is not cut or bent.
        // After that it stays only while nothing else needs it: not when the hand shifts, when the same
        // finger stops the new note, or when the player separates the notes. Going back and forth
        // between two strings, both notes are held.
        const bool free = inHand && !prepared && (p.open || k != finger);
        damps[string] = std::max(kDamp, kDampPeriods / std::max(20., stop[string].hz));
        held[string] = open ? 0. : damps[string] + (left[p.string] < alternation ? staysAlternating : free ? stays : 0.);
        left[string] = 0.;
        stop[string].slide = 0.;
        held[p.string] = 0.;
        string = p.string;
        ++tr.crossings;
    }
    open = p.open;
    semis = p.semis;
    finger = k;
    targetLog = to;
    fromLog = executedBefore;
    since = 0.;

    // Placement error in mm along the string (+ towards the bridge), softly limited to ~10 cents at
    // ordinary settings; larger only with deliberately exaggerated humanization.
    double err = 0.;
    if (k > 0) {
        const double g = clampd(rng.gaussian(), -3., 3.);
        err = reuse ? carried + sigma * reg * scale * g : sigma * reg * hurry * scale * g;
        const double bound = 10. * std::max(1., scale), mm = 1000. * L;
        double c = 1200. * std::log2(mm / std::max(.1, mm - err));
        c = bound * std::tanh(c / bound);
        err = mm * (1. - std::exp2(-c / 1200.));
        fingerMm[k] = err;
    }
    x = err; v = 0.;
    tr.placementCents = k > 0 ? centsAt(err) : 0.;
    xTarget = err * (1. - .92 * (1. - std::exp(-std::fabs(tr.placementCents) / 2.5)));
    zeta = clampd(.7 + .1 * std::min(1., scale) * clampd(rng.gaussian(), -2., 2.), .45, .95);
    omega = 4. / (zeta * (.1 + .12 * rng.uniform()));
    correctDelay = .05 + .07 * rng.uniform();
    correcting = k > 0 && err != 0.;
    correctIn = -1.;

    // Portamento is audible travel within a legato shift. At 0 the finger simply arrives.
    port = clampd(in.portamento, 0., 4.);
    travelling = !prepared && !in.directPitch && port > 0. && (action == FingerAction::Shift || action == FingerAction::Slide);
    travel = (action == FingerAction::Shift ? .025 + .006 * shiftCm : .025) * (1. + 2. * port) * std::min(1., port / .15);
    if (!travelling) {
        const double technique = 1.4 - .8 * (in.construction ? in.construction->finger : .5);
        static const double ramps[] = {.003, .003, .004, .005, .005, .003, .007, .006, .003};
        static const double knocks[] = {0., .008, -.006, -.006, -.007, .010, .004, 0., .006};   // m/s at the string
        StopControl& s = stop[string];
        s.jump = true;
        s.ramp = ramps[(int)action] * technique;
        s.impulse = prepared ? 0. : knocks[(int)action];
        s.impulseMs = s.impulse < 0. ? .8 : .6;
    }
    tr.action = action;
    tr.prepared = prepared;
    // Settled at once, so the note is right from the sample on which it was recognised.
    ratio = std::exp2(((k > 0 && !in.directPitch ? centsAt(x) : 0.) + vib + tr.adaptCents) / 1200.);
    vib = finger > 0 || in.directPitch ? vib : 0.;
}

bool LeftHand::follow(const PerformerInput& in) {
    for (StopControl& s : stop) { s.jump = false; s.impulse = 0.; }
    if (!primed) {
        updateTuning(in);
        lastHz = in.pitchHz > .01 && in.pitchHz < 1e6 ? in.pitchHz : 110.;
        lastLog = targetLog = std::log2(lastHz);
        const Placement p = choose(targetLog, in, false);
        string = p.string; semis = p.semis; open = p.open;
        hand = p.semis > 5.6 ? p.semis - 1. : open ? 2. : std::min(2., std::max(.5, p.semis));
        finger = open ? 0 : (int)clampd(std::round(semis - hand) + 1., 1., 4.);
        down[finger] = true;
        executedHz = lastHz;
        primed = true;
        publish(in);
    }
    const bool rise = in.gate && !gateWas;
    gateWas = in.gate;
    sinceRise = rise ? 0. : sinceRise + dt;
    // With the bow off the string, or only just arriving, the hand prepares: notes begin in place.
    articulating = !in.gate || sinceRise < kOnsetWindow;
    bool event = false;
    const double hz = in.pitchHz > .01 && in.pitchHz < 1e6 ? in.pitchHz : lastHz;
    double moved = 0.;
    if (hz != lastHz) {
        const double l = std::log2(hz);
        moved = l - lastLog;
        lastLog = l;
        lastHz = hz;
    }
    if (rise && travelling) {   // a new stroke never inherits an unfinished slide
        travelling = false;
        action = FingerAction::None;
        stop[string].jump = true;
        stop[string].ramp = .003;
    }
    if (rise && !open && (100. * semis < -kOpenTolerance || semis > 19.) && in.forcedString < 0 && !in.directPitch) {
        noteEvent(targetLog, targetLog, in, true);   // a glide ended out of reach: take the note properly
        event = true;
    }
    if (in.forcedString >= 0 && in.forcedString != string) {   // sul C, sul G ...
        noteEvent(targetLog, targetLog, in, articulating);
        event = true;
    }
    const bool leap = std::fabs(moved) > 20. * dt;              // faster than 20 octaves per second: a step
    auto settle = [&](bool prepared) {
        pending = false;
        if (std::fabs(1200. * (lastLog - pendingStart)) > 35.) { noteEvent(pendingStart, lastLog, in, prepared); event = true; }
        else { targetLog += lastLog - pendingStart; semis += 12. * (lastLog - pendingStart); }
    };
    if (leap && articulating && !pending && std::fabs(moved) * 1200. > 35.) {
        noteEvent(lastLog - moved, lastLog, in, true);
        event = true;
    }
    else if (leap && open && in.directPitch) {   // Direct follows everything at once, which an open string cannot
        noteEvent(lastLog - moved, lastLog, in, articulating);
        event = true;
    }
    else if (rise && pending) settle(true);      // a pitch that never rests: a new stroke takes it as it is
    else if (leap) {
        if (!pending) { pending = true; pendingStart = lastLog - moved; }
        pendingQuiet = 0.;
    }
    else if (pending) {
        pendingQuiet += dt;
        if (pendingQuiet >= .0005) settle(articulating);
    }
    else if (moved != 0.) {     // a continuous trajectory: the finger slides with it, on the same string
        targetLog += moved;
        semis += 12. * moved;
        if (semis > hand + 3.6 || semis < hand - .6) hand += 12. * moved;
        slideSum += std::fabs(moved);
        if (open) {             // leaving the open string's own pitch
            const Placement p = choose(targetLog, in, true);
            if (!p.open) { noteEvent(targetLog - moved, targetLog, in, articulating); event = true; }
        }
    }
    publish(in);
    return event;
}

void LeftHand::publish(const PerformerInput& in) {
    if (open) executedHz = openHz[string];
    else if (travelling) executedHz = path;
    else if (in.directPitch) executedHz = vib == 0. && tr.adaptCents == 0. ? lastHz : lastHz * ratio;
    else if (pending && !articulating) {}                        // the previous note sounds on until the step is recognised
    else executedHz = (targetLog == lastLog || (pending && articulating) ? lastHz : std::exp2(targetLog)) * ratio;
    StopControl& s = stop[string];
    s.open = open;
    s.hz = executedHz;
    tr.intendedHz = lastHz;
    tr.executedHz = executedHz;
    tr.string = string;
    tr.finger = finger;
}

void LeftHand::phrase(double variability) {
    age = 0.;
    if (amp < 1.) phase = variability > 0. && rng.uniform() < .5 ? kPi : 0.;
}

void LeftHand::control(const PerformerInput& in, double seconds, bool regular, bool soundOn, double adaptCents,
                       const double share[kStrings]) {
    updateTuning(in);
    since += seconds;
    if (soundOn) age += seconds;
    hScale = in.human;
    const double scale = in.directPitch ? 0. : std::min(6., in.intonation * hScale);
    // An open string retuned away from the requested pitch no longer plays it: finger the note.
    if (open && std::fabs(1200. * (targetLog - openLog[string])) > kOpenTolerance + .5 && !pending) {
        semis = 12. * (targetLog - openLog[string]);
        noteEvent(targetLog, targetLog, in, !soundOn || articulating);
    }
    else if (!open) semis = 12. * (targetLog - openLog[string]);
    slideRate += (slideSum / std::max(seconds, 1e-6) - slideRate) * std::min(1., seconds / .01);
    slideSum = 0.;

    // What the moving finger asks of the bow and of the vibrato.
    double ease = 0., allow = 1., pressure = 1.;
    tr.shift = 0.;
    switch (action) {
    case FingerAction::Place: case FingerAction::FromOpen: case FingerAction::StringChange:
        ease = .03 * (1. - cosine(since / .03));
        allow = .4 + .6 * cosine(since / .06);
        break;
    case FingerAction::Release: case FingerAction::PlaceBehindRelease: case FingerAction::LiftToOpen:
        ease = .02 * (1. - cosine(since / .03));
        allow = .5 + .5 * cosine(since / .05);
        break;
    case FingerAction::Shift: case FingerAction::Slide: {
        const bool shift = action == FingerAction::Shift;
        const double after = since - travel;
        const double w = after < 0. ? 1. : 1. - cosine(after / .06);
        const double touch = shift ? std::min(1., .12 + .7 * port) : .85;
        pressure = after < 0. ? touch : touch + (1. - touch) * cosine(after / .015);
        ease = (shift ? .15 * (1. - .6 * std::min(1., port)) : .04) * w;
        allow = after < 0. ? 0. : cosine(after / .12);
        tr.shift = shift ? w : 0.;
        break;
    }
    default: break;
    }
    if (tr.prepared) { ease = 0.; allow = 1.; pressure = 1.; }
    if (since > travel + .15 && !travelling) action = FingerAction::None;
    bowForceFactor = 1. - ease;
    bowSpeedFactor = 1. - ease / 3.;

    // Correction: the player hears where the finger landed and moves it, a little late.
    if (correcting && correctIn < 0. && soundOn && (in.gate || !tr.prepared) && !travelling) correctIn = correctDelay;
    else if (correcting && correctIn > 0.) correctIn = std::max(0., correctIn - seconds);
    if (correcting && correctIn == 0.) {
        const int n = std::max(1, (int)std::ceil(seconds / .0004));
        for (int i = 0; i < n; ++i) {
            const double h = seconds / n;
            v += (omega * omega * (xTarget - x) - 2. * zeta * omega * v) * h;
            x += v * h;
        }
        if (std::fabs(x - xTarget) < 1e-4 && std::fabs(v) < 1e-3) correcting = false;
        if (finger > 0) fingerMm[finger] = x;
    }
    if (regular) {
        const double L = kOpenLength * std::exp2(-semis / 12.), reg = std::sqrt(clampd(L / kOpenLength, .1, 1.));
        const double a = std::exp(-seconds / .3), b = std::exp(-seconds / 2.5), c = std::exp(-seconds / 1.5), d = std::exp(-seconds / 1.2);
        ouFast = clampd(ouFast * a + std::sqrt(1. - a * a) * rng.gaussian(), -4., 4.);
        ouSlow = clampd(ouSlow * b + std::sqrt(1. - b * b) * rng.gaussian(), -4., 4.);
        involuntaryMm = scale * reg * (.12 * ouFast + .28 * ouSlow);
        const double var = clampd(in.vibratoVariability, 0., 1.) * (.5 + .5 * std::min(2., hScale));
        depthOu = depthOu * c + std::sqrt(1. - c * c) * .15 * var * clampd(rng.gaussian(), -3., 3.);
        rateOu = rateOu * d + std::sqrt(1. - d * d) * .05 * var * clampd(rng.gaussian(), -3., 3.);
    }
    const bool stopped = finger > 0 && !in.directPitch;
    const double involuntary = stopped ? involuntaryMm : 0.;
    const double offset = stopped ? centsAt(x + involuntary) : 0.;

    // Vibrato: the finger rocks evenly about the requested pitch.
    const double depth = clampd(in.vibratoDepth, 0., 2400.), var = clampd(in.vibratoVariability, 0., 1.) * (.5 + .5 * std::min(2., hScale));
    double want = 0.;
    if (depth > 0. && (in.directPitch || finger > 0)) {
        if (in.vibratoContinuous) want = depth * (.3 + .7 * allow);
        else {
            const double u = age - clampd(in.vibratoDelay, 0., 10.);
            want = u <= 0. ? 0. : depth * allow * (in.vibratoDevelopment > 1e-3 ? 1. - std::exp(-u / in.vibratoDevelopment) : 1.);
        }
    }
    amp += (want - amp) * (1. - std::exp(-seconds / .06));
    phase += 2. * kPi * clampd(in.vibratoRate, 0., 400.) * (1. + rateOu) * seconds;
    if (phase >= 2. * kPi) {
        phase = std::fmod(phase, 2. * kPi);
        cycleGain = 1. + .07 * var * clampd(rng.gaussian(), -2.5, 2.5);
    }
    if (amp < 1e-9 && want == 0.) amp = 0.;
    vib = amp > 0. ? amp * (1. + depthOu) * cycleGain * (std::sin(phase) + (var > 0. ? .12 * var * std::sin(2. * phase) : 0.)) : 0.;
    tr.adaptCents = adaptCents;
    ratio = std::exp2((offset + vib + adaptCents) / 1200.);
    if (travelling) {
        const double u = travel > 0. ? since / travel : 1.;
        if (u >= 1.) travelling = false;
        path = std::exp2(fromLog + (targetLog + offset / 1200. - fromLog) * smooth(u) + (vib + adaptCents) / 1200.);
        slideRate = std::max(slideRate, std::fabs(targetLog - fromLog) / std::max(travel, 1e-3));
    }

    // A finger left on another string relaxes once the bow has gone, which damps the old note, and
    // then lifts from a nearly quiet string (lifting it at once would sound the open string). Under a
    // bow that stays there (a double stop) it goes a moment later: the neighbour sounds open.
    for (int i = 0; i < kStrings; ++i) {
        if (i == string) continue;
        left[i] += seconds;
        if (held[i] <= 0.) continue;
        if (share[i] < .01 || !soundOn || since > .25) {
            held[i] -= seconds;
            if (held[i] < damps[i]) stop[i].pressure = std::max(0., stop[i].pressure - seconds / .04);
        }
        if (held[i] <= 0.) { stop[i].open = true; stop[i].jump = true; stop[i].ramp = .02; stop[i].slide = 0.; stop[i].pressure = 1.; }
    }
    stop[string].pressure = pressure;
    stop[string].slide = slideRate;
    tr.offsetCents = offset;
    tr.involuntaryCents = stopped ? offset - centsAt(x) : 0.;
    tr.vibratoCents = vib;
    tr.vibratoAmplitude = amp;
    tr.handSemitone = hand;
    publish(in);
}

// ================================================================ bow arm
void Performer::reset() {
    travel = .5 * tuning.bowLength;
    strokeDirection = 1;
    reversals = strokesStarted = 0;
    reversing = gateWas = sustaining = primed = false;
    countdown = elapsed = 0;
    now = step = Gesture();
    lift = velocityState = 0.;
    sinceAttack = sinceRelease = sinceNote = 1e9;
    for (int i = 0; i < 3; ++i) motor[i] = slow[i] = slowRate[i] = 0.;
    strokeForce = strokeSpeed = strokeAttack = attackScale = 1.;
    strokePosition = 0.;
    compensationState = bite = grip = 0.;
    for (double& a : away) a = 1e9;
    replaceEnvelope = 1.; replaceDirection = 1; replaceReversing = false;
    crossing = leap = false;
    fromAir = true;
    crossTimer = 1e9; support = 1.; forceFrom = 0.;
    heard = -1;
    winTime = winSlips = winPeriods = winDev = pendingError = 0.;
    pendingValid = established = raucousOnset = false;
    adaptForce = withdraw = press = easing = easeLeft = 0.;
    struggling = false;
    pitchTime = pitchLog = pitchCount = adaptCents = 0.;
    for (auto& row : placed) for (double& b : row) b = 0.;
    pitchFirst = pitchSlips = 0;
    handEvents = 0;
    tr = PerformerTrace();
    rng.seed(seedValue);
    hand.seed(seedValue);
    hand.reset();
}

double& Performer::learned() {
    const double st = 12. * (std::log2(std::max(1., hand.tr.intendedHz)) - std::log2(std::max(1., hand.openPitch(hand.string))));
    return placed[hand.string][(int)clampd(st / 3., 0., 7.)];
}

// Continuous human motion (R8): motor deviations with correction times of 120-400 ms and slow drifts
// over 2.5-5 s, unit variance; nothing here touches pitch.
void Performer::updateMotor() {
    const double h = kControlStep * dt;
    const double tau[3] = {.12, .25, .4}, slowTau[3] = {2.5, 3.5, 5.};
    const double n0 = rng.gaussian(), n1 = rng.gaussian(), n2 = rng.gaussian(), noise[3] = {n0, n1, .6 * n2 + .8 * n0};
    for (int i = 0; i < 3; ++i) {
        const double r = std::exp(-h / tau[i]), w = 1. / slowTau[i];
        motor[i] = motor[i] * r + std::sqrt(1. - r * r) * noise[i];
        slowRate[i] += (-2. * w * slowRate[i] - w * w * slow[i]) * h + 2. * std::pow(w, 1.5) * std::sqrt(h) * rng.gaussian();
        slow[i] = clampd(slow[i] + slowRate[i] * h, -4., 4.);
    }
}

void Performer::newStroke() {
    auto g = [&](double s) { return s * hs * clampd(rng.gaussian(), -2.5, 2.5); };
    strokeForce = std::exp(g(.06));
    strokeSpeed = std::exp(g(.05));
    strokePosition = g(.15);
    strokeAccel = tuning.attackAcceleration[hand.string] * std::exp(g(.15));
    strokeAttack = tuning.attackForce[hand.string] * std::exp(g(.05));
}

// The bow goes to the string the left hand has chosen: through the air when it is off the strings,
// rolling across the bridge curve when it is sounding, lifting over the strings between on a leap.
void Performer::aimBow(const PerformerInput& in, bool prepared) {
    const double target = hand.string;
    if (!primed || (prepared && lift <= 0.)) {
        angle = angleTo = target;
        crossing = false;
        support = 1.;
        return;
    }
    if (target == angleTo) return;
    angleFrom = angle;
    angleTo = target;
    const double distance = std::fabs(target - angle);
    leap = distance > 1.3 && !in.inclination.replace;    // a bow held by the Maestro is not lifted
    crossTime = tuning.crossingTime * std::max(1., .5 + .5 * distance) * clampd(sinceNote / .15, .5, 1.) *
                std::exp(.1 * std::min(hs, 2.) * clampd(rng.gaussian(), -2., 2.));
    crossTimer = 0.;
    crossing = true;
    forceFrom = tr.nominalForce;
    grip = tuning.crossingBite * (1. - std::exp(-away[hand.string] / tuning.ringing));
    established = false;
    struggling = false;      // whatever the last string needed, this one starts afresh
    press = easing = easeLeft = 0.;
}

// A finger has moved to a new note. A pitch may arrive a moment after its gate (every module in the cable
// adds a sample); a bow that has just begun to land on the previous string then starts again on the right one.
void Performer::followFinger(const PerformerInput& in) {
    if (sustaining && fromAir && sinceAttack > 0. && hand.tr.prepared && hand.string != angleTo) {
        lift = velocityState = sinceAttack = withdraw = 0.;
        established = raucousOnset = false;
        newStroke();
    }
    aimBow(in, hand.tr.prepared || !sustaining);
    sinceNote = 0.;
    adaptForce *= .5;      // what the last note needed is only a hint for this one
}

Gesture Performer::process(const PerformerInput& in) {
    hs = sane(in.human);
    const bool note = hand.follow(in);
    const bool rise = in.gate && !gateWas, fall = !in.gate && gateWas;
    gateWas = in.gate;
    ++elapsed;
    sinceNote += dt;
    if (rise) {
        sustaining = true;
        fromAir = lift <= 0.;
        int dir = strokesStarted == 0 ? 1 : -strokeDirection;
        if (in.finiteBow) {
            const double remaining = dir > 0 ? tuning.bowLength - travel : travel;
            if (remaining < .25 * tuning.bowLength && tuning.bowLength - remaining > remaining) dir = -dir;
        }
        strokeDirection = dir;
        reversing = false;
        bite = 0.;
        ++strokesStarted;
        newStroke();
        attackScale = sinceRelease < .3 ? .6 + .4 * sinceRelease / .3 : 1.;   // a ringing string needs less bite
        sinceAttack = 0.;
        established = raucousOnset = false;
        withdraw = 0.;
        if (attackScale >= 1.) hand.phrase(in.vibratoVariability);
    }
    if (fall) { sustaining = false; sinceRelease = 0.; }
    if (note) followFinger(in);
    else if (rise || !primed) {
        aimBow(in, hand.tr.prepared || !sustaining);
        adaptForce *= .5;
    }
    if (rise || fall || note || !primed || --countdown <= 0) {
        control(in, elapsed * dt, elapsed >= kControlStep);
        elapsed = 0;
        countdown = kControlStep;
        primed = true;
    }
    now.force += step.force;
    now.velocity += step.velocity;
    now.distance += step.distance;
    now.inclination += step.inclination;

    // Replaced parameters belong to the Maestro: sample by sample, nothing added.
    Gesture out = now;
    if (in.force.replace) out.force = forceFromVolts(in.force.replacement);
    if (in.velocity.replace) {
        const double v = velocityFromVolts(in.velocity.replacement);
        out.velocity = v;
        if (in.finiteBow) {
            const double speed = std::fabs(v), sgn = v < 0. ? -1. : 1., current = speed * replaceEnvelope * sgn;
            const int heading = current > 0. ? 1 : current < 0. ? -1 : 0;
            const double remaining = heading > 0 ? tuning.bowLength - travel : travel;
            if (heading != 0 && !replaceReversing && remaining <= current * current / (2. * tuning.reversalAcceleration) + .004 &&
                (replaceEnvelope > 0.) == (replaceDirection > 0)) {
                replaceDirection = -replaceDirection;
                replaceReversing = true;
                ++reversals;
            }
            const double rate = tuning.reversalAcceleration / std::max(speed, .02) * dt;
            replaceEnvelope = replaceEnvelope < replaceDirection ? std::min((double)replaceDirection, replaceEnvelope + rate)
                                                                 : std::max((double)replaceDirection, replaceEnvelope - rate);
            if (replaceEnvelope == replaceDirection) replaceReversing = false;
            out.velocity = speed * replaceEnvelope * sgn;
        }
    }
    else { replaceEnvelope = replaceDirection = 1; replaceReversing = false; }
    if (in.position.replace) {
        const Construction& c = in.construction ? *in.construction : kReference;
        betaNow = betaFromVolts(in.position.replacement);
        out.distance = betaNow * kOpenLength * c.openHz[hand.string] / std::max(1., hand.executedHz);
    }
    if (in.inclination.replace) out.inclination = clampd(sane(in.inclination.replacement), -1., 4.);
    if (in.finiteBow) travel = clampd(travel + out.velocity * dt, 0., tuning.bowLength);
    return out;
}

void Performer::control(const PerformerInput& given, double seconds, bool regular) {
    const PerformerTuning& t = tuning;
    PerformerInput in = given;
    Construction c;
    tidy(in, c);
    const double Lb = t.bowLength;
    sinceAttack += seconds;
    sinceRelease += seconds;
    observe(in, seconds);
    double share[kStrings] = {0., 0., 0., 0.}, load = 0.;
    if (in.feedback) {
        for (int i = 0; i < kStrings; ++i) load += in.feedback->string[i].force;
        if (load > 1e-6) for (int i = 0; i < kStrings; ++i) share[i] = in.feedback->string[i].force / load;
    }
    if (hand.tr.events != handEvents) {   // the hand goes where the ear has learned that the note is
        handEvents = hand.tr.events;
        pitchTime = pitchLog = pitchCount = 0.;
        pitchFirst = 0;
        adaptCents = in.adaptation > 0. && !in.directPitch ? learned() : 0.;
    }
    const long fingered = hand.tr.events;
    hand.control(in, seconds, regular, lift > 0. || sustaining, adaptCents, share);
    if (hand.tr.events != fingered) followFinger(in);     // an open string that no longer fits the note
    if (regular) updateMotor();

    // ---- bow arm: which string
    for (int i = 0; i < kStrings; ++i) away[i] = share[i] > .05 && lift > 0. ? 0. : away[i] + seconds;
    if (!crossing && (established || sinceNote > t.attackHoldMax)) grip *= std::exp(-seconds / .05);
    if (crossing) {
        crossTimer += seconds;
        const double u = crossTimer / crossTime;
        angle = angleFrom + (angleTo - angleFrom) * smoother(u);
        // On a leap the bow leaves the strings while it is over the ones in between.
        const double from = std::fabs(angle - angleFrom), to = std::fabs(angle - angleTo);
        support = leap ? smooth((.32 - std::min(from, to)) / .27) : 1.;
        if (u >= 1.) { crossing = false; angle = angleTo; support = 1.; }
        tr.crossing = clampd(u, 0., 1.);
    }

    // ---- contact point: a constant fraction of the vibrating length, reached at the speed of an arm
    const double hz = std::max(1., hand.executedHz);
    const double L = kOpenLength * c.openHz[hand.string] / hz;
    const double drift = in.finiteBow ? t.contactDrift * (2. * clampd(travel / Lb, 0., 1.) - 1.) : 0.;
    const double mV = .03 * hs * motor[1], mF = .04 * hs * motor[0] + .5 * mV, mP = .08 * hs * motor[2];
    const double sV = .04 * hs * slow[1], sF = .06 * hs * slow[0] + .5 * sV, sP = .25 * hs * slow[2];
    const double wander = strokePosition + mP + sP + drift + .6 * in.intensity;   // volts: 2 V per halving
    const double wanted = t.beta * std::exp2(-.5 * wander) * L;
    // The bow slides along the string to its new place. On a leap it is in the air for a moment: it
    // leaves the old string where it was and lands where the new one wants it.
    const bool airborne = crossing && leap && support < .5, leaving = crossing && leap && !airborne && crossTimer < .5 * crossTime;
    if (!(lift > 0. && primed)) contactPoint = wanted;
    else if (!leaving) {
        const double placing = airborne ? t.flightPlacement : crossing || sinceNote < .1 ? t.crossingPlacement : t.placementTime;
        contactPoint += (wanted - contactPoint) * (1. - std::exp(-seconds / placing));
    }
    // The contact-point technique: where the bow goes, and how many times per period it lets the string
    // slip there. A string dragged at distance y from the bridge breaks away after its friction force
    // is used up, T v t / y = (mu_s - mu_d) F, which is n = Fmax / F times per period.
    const double technique = in.position.replace ? 0. : clampd(in.position.intervention, -2., 2.);
    const double ordinary = t.beta * L, near = std::min(t.bridgeDistance, .7 * ordinary);
    const double wish = technique >= 0. ? std::pow(near / ordinary, technique) : std::pow(t.tastoBeta / t.beta, -technique);
    const double closest = in.feedback ? in.feedback->string[hand.string].nearest / L : 0.;   // what the string resolves
    betaNow = clampd(contactPoint * wish / L, std::max(kMinBeta, std::min(.4, closest)), .5);
    const double reach = betaNow * L / std::max(1e-6, contactPoint);
    const double split = clampd((technique - t.splitAt) / (1. - t.splitAt), 0., t.splitMax);
    const double tempo = technique >= 0. ? 1. - t.nearSpeed * smooth(2. * technique) * (1. - smooth(2.5 * (technique - .9)))
                                         : 1. + t.farSpeed * std::min(1., -technique);
    const double partials = std::max(1., t.focusHz * std::pow(hz / 150., t.focusRise) / hz);
    const double slips = std::pow(partials, split);
    tr.technique = technique;
    tr.slipsWanted = slips;

    // ---- force: a fraction of the Schelleng maximum of the string being played
    const FrictionCurve curve = rosinFriction(c.rosin);
    const double width = clampd(c.bowWidth / .016, 0., 1.);
    const double speedNominal = t.bowSpeed * std::exp2(.8 * in.intensity);
    auto nominal = [&](int s, double f, double length) {
        const double r = smooth(s / 3.), up = clampd(12. * std::log2(f / c.openHz[s]), 0., 24.);
        const double hair = (1. - r) * t.kappaWidthLow * (width - .5) +
                            r * (t.kappaWidthHigh * (width - .5) + t.kappaWidthHigh2 * (width * width - .25));
        const double kappa = std::min(1., t.kappa[s] + t.kappaRise[s] * up + t.kappaHigh[s] * std::max(0., up - 12.)) + hair;
        if (s == hand.string) tr.kappa = kappa;
        const double Z = stringSpec(s).density * 2. * kOpenLength * c.openHz[s];
        const double b = clampd(contactPoint / length, .01, .5);
        return kappa * std::exp2(.9 * in.intensity) * schellengMaximumForce(Z, speedNominal, t.beta, curve) * std::pow(t.beta / b, 1.2);
    };
    // Two strings under the bow need the force of two; the arm adds it when contact is held, not in
    // the few milliseconds of a crossing.
    double needed = 0.;
    for (int i = 0; i < kStrings; ++i) {
        const double w = load > 1e-6 ? std::min(1., 2. * share[i]) : (i == hand.string ? 1. : 0.);
        if (w > 1e-3) needed += w * nominal(i, i == hand.string ? hz : c.openHz[i], i == hand.string ? L : kOpenLength);
    }
    // Technique: F = slipLaw Fmax(y) / n near the bridge; over the fingerboard a lighter bow.
    const double closer = t.slipLaw[hand.string] / std::max(.05, tr.kappa), blend = clampd(3. * split, 0., 1.);
    const double onTechnique = technique >= 0. ? (1. + (closer - 1.) * blend) / (reach * std::pow(slips, t.slipPower))
                                               : (1. - .3 * std::min(1., -technique)) / reach;
    // The playable range of force is proportional to speed: a faster or slower bow takes its force along,
    // also when somebody else moves it (within reason: a bow standing still is not lifted).
    // On the technique axis a little is left behind: a slower bow near the bridge presses relatively more.
    const double seen = clampd(std::fabs(velocityFromVolts(in.velocity.replacement)) / speedNominal, .35, 4.);
    const double withSpeed = std::pow(tempo, .8) * (in.velocity.replace ? std::pow(seen / tempo, t.speedForce) : std::exp2(t.speedForce * in.velocity.intervention));
    const double single = nominal(hand.string, hz, L);
    if (!(tr.nominalForce > 0.) || lift <= 0.) tr.nominalForce = single;
    // Crossing, the arm brings the weight of the new string with it: as the hair rolls over, or in the
    // air on a leap, never on the string it is still leaving. Otherwise it adjusts calmly.
    const bool arriving = crossing || sinceNote < .06;
    const double rolled = !crossing ? 1. : leap ? (leaving ? 0. : 1.) : smooth((crossTimer / crossTime - t.weightFrom) / t.weightOver);
    const double wantedForce = arriving ? forceFrom + (single - forceFrom) * rolled : needed;
    if (!leaving) tr.nominalForce += (wantedForce - tr.nominalForce) * (1. - std::exp(-seconds / (airborne ? .003 : arriving ? t.weightTime : .05)));

    // ---- stroke
    double lever = 1.;
    if (in.finiteBow) {
        const double natural = t.frogWeight * (1. - 2. * clampd(travel / Lb, 0., 1.));
        compensationState += (t.compensation * natural - compensationState) * std::min(1., seconds / t.compensationTime);
        lever = 1. + natural - compensationState;
    }
    const double vMult = in.velocity.replace ? 1. : std::exp2(in.velocity.intervention);
    const double target = speedNominal * tempo * strokeSpeed * std::exp(mV + sV) * (t.handCoordination ? hand.bowSpeedFactor : 1.);
    if (in.finiteBow && sustaining && !in.velocity.replace && !reversing) {
        const double vf = velocityState * vMult;
        const int heading = vf > 0. ? 1 : vf < 0. ? -1 : strokeDirection;
        const double remaining = heading > 0 ? Lb - travel : travel;
        if (heading == strokeDirection && remaining <= .344 * std::fabs(vf) * t.reversalTime + .004 + std::fabs(vf) * seconds && std::fabs(velocityState) > .01) {
            frogReversal = heading < 0;
            revDuration = t.reversalTime * (frogReversal ? .9 : 1.05) * std::exp(.1 * hs * clampd(rng.gaussian(), -2.5, 2.5));
            revStart = velocityState;
            revTimer = 0.;
            strokeDirection = -strokeDirection;
            reversing = true;
            ++reversals;
            newStroke();
        }
    }
    if (sustaining) lift = std::min(1., lift + seconds / t.landingTime);
    else lift = std::max(0., lift - seconds / t.liftTime);
    const double before = velocityState;
    if (reversing) {
        revTimer += seconds;
        const double u = clampd(revTimer / revDuration, 0., 1.);
        velocityState = revStart * (1. - 2. * smoother(std::pow(u, t.reversalSkew)));
        if ((before > 0.) != (velocityState > 0.))
            bite = t.reversalBite * (frogReversal ? 1.3 : .8) * std::exp(.2 * hs * clampd(rng.gaussian(), -2.5, 2.5));
        if (u >= 1. || !sustaining) reversing = false;
    }
    else {
        const double goal = sustaining ? strokeDirection * target : 0.;
        const double accel = sustaining ? (sinceAttack < 1. ? strokeAccel : 1.) : lift > 0. ? t.releaseDeceleration : 50.;
        const double d = accel * seconds;
        velocityState = velocityState < goal ? std::min(goal, velocityState + d) : std::max(goal, velocityState - d);
    }
    tr.acceleration = seconds > 0. ? (velocityState - before) / seconds : 0.;
    bite *= std::exp(-seconds / .06);
    press = struggling && sustaining ? std::min(1., press + seconds / t.leanTime) : press * std::exp(-seconds / .12);

    // ---- attack: hold the extra force until the string speaks, then withdraw it smoothly
    if (withdraw <= 0. && sustaining && (established || raucousOnset || sinceAttack >= t.attackHoldMax)) withdraw = 1e-9;
    if (withdraw > 0.) withdraw = std::min(1., withdraw + seconds / std::max(1e-3, t.attackWithdraw));
    const double envelope = withdraw <= 0. ? 1. : .5 + .5 * std::cos(kPi * withdraw);
    tr.attackExtra = (strokeAttack * attackScale - 1.) * envelope * (1. - clampd(2. * split, 0., 1.));
    const double ratio = in.velocity.replace ? 1. : std::fabs(velocityState) / std::max(1e-6, target);
    double force = tr.nominalForce * onTechnique * withSpeed * strokeForce * std::exp(mF + sF) * lever * std::sqrt(clampd(ratio, .45, 1.5)) *
                   std::exp2(adaptForce) * (t.handCoordination ? hand.bowForceFactor : 1.) * t.disturbance;
    // Whatever the arm adds for an accent or a reluctant string, it stays clear of the neighbouring strings.
    const double tension = stringSpec(hand.string).density * std::pow(2. * kOpenLength * c.openHz[hand.string], 2.);
    const double clear = .85 * forceTouchingNeighbours(contactCompliance(betaNow * L, L, tension));
    // An attack and a landing want the same thing, weight until the string speaks: the larger counts.
    const double landing = grip * (crossing ? smooth(2. * crossTimer / crossTime - 1.) : 1.);
    const double speaking = landing > 1e-3 ? std::max(landing, tr.attackExtra) : std::max(-.6, tr.attackExtra);
    const double extra = 1. + speaking + bite + t.leanIn * press * std::min(1., tr.authority / .35);
    force = extra > 1. ? std::max(force, std::min(force * extra, clear)) : force * extra;
    easeLeft = std::max(0., easeLeft - seconds);
    easing += ((easeLeft > 0. ? 1. : 0.) - easing) * (1. - std::exp(-seconds / .03));
    force *= 1. - t.relief * easing * std::min(1., tr.authority / .35);
    if (!(sustaining || lift > 0.)) force = 0.;
    force *= lift * support;

    Gesture next;
    next.force = force * (in.force.replace ? 1. : std::exp2(in.force.intervention));
    next.velocity = velocityState * vMult;
    next.distance = betaNow * L;
    next.inclination = clampd(angle + in.inclination.intervention, -1., 4.);
    if (!primed) now = next;
    if (now.force <= 0.) { now.distance = next.distance; now.inclination = next.inclination; }    // in the air
    const double n = 1. / kControlStep;
    step.force = (next.force - now.force) * n;
    step.velocity = (next.velocity - now.velocity) * n;
    step.distance = (next.distance - now.distance) * n;
    step.inclination = (next.inclination - now.inclination) * n;
    tr.motorForce = mF; tr.motorSpeed = mV; tr.motorPosition = mP;
    tr.slowForce = sF; tr.slowSpeed = sV; tr.slowPosition = sP;
    tr.lever = lever;
    tr.adaptForce = adaptForce;
    tr.established = established;
}

// The musician listens to the string under the bow over windows of at least 50 ms and eight periods.
// More than one slip per period means the tone is splitting, fewer that the string is stuck or not
// gripped; where the force sits in the Schelleng window decides which way to move. The correction
// comes one window later, is bounded by the authority and leaks away, so it cannot hunt.
void Performer::observe(const PerformerInput& in, double seconds) {
    if (!in.feedback) return;
    const Observation& o = *in.feedback;
    const int s = o.bowed;
    const StringObservation& q = o.string[s];
    if (s != heard) {
        heard = s;
        obsSlips = heardFrom = q.slipOnsets; obsTicks = o.internalTicks; obsDeviation = q.deviation; obsBroken = q.brokenSlips;
        winTime = winSlips = winPeriods = winDev = winBroken = 0.;
        pendingValid = false;
        pitchTime = pitchLog = pitchCount = 0.;
        pitchFirst = 0;
        return;
    }
    const double P = q.loopSamples;
    if (q.slipOnsets != obsSlips) {
        const std::uint64_t n = q.slipOnsets - obsSlips;
        winSlips += double(n);
        winDev += q.deviation - obsDeviation;
        winBroken += double(q.brokenSlips - obsBroken);
        obsBroken = q.brokenSlips;
        if (pitchFirst == 0) { pitchFirst = q.lastSlip; pitchSlips = q.slipOnsets; }
        obsSlips = q.slipOnsets;
        obsDeviation = q.deviation;
    }
    if (P > 0.) winPeriods += double(o.internalTicks - obsTicks) / P;
    obsTicks = o.internalTicks;
    if (q.regular >= 3 && q.slipOnsets >= heardFrom + 4 && sustaining && !established) {
        established = true;
        winTime = winSlips = winPeriods = winDev = winBroken = 0.;   // how the string started says nothing about how it sounds now
    }
    winTime += seconds;
    pitchTime += seconds;
    pitchLog += std::log2(std::max(1e-3, hand.executedHz));
    pitchCount += 1.;

    if ((winTime >= .05 && winPeriods >= 8.) || winTime >= .25) {
        // Authority after attribution: what the Maestro does on purpose is respected, not corrected.
        double own = std::exp(-1.5 * std::fabs(in.force.intervention));   // share of the deviation that is the musician's own
        // A contact point set directly near the bridge (or far over the fingerboard) is deliberate too.
        if (in.position.replace) own *= std::exp(-2. * std::fabs(std::log2(betaNow / tuning.beta)));
        if (!in.adaptInstrument && in.construction) {
            const Construction& c = *in.construction;
            const double away = .058 * std::fabs(c.stiffness) + .143 * std::fabs(c.damping) + .25 * std::fabs(c.bodySize) +
                                .167 * std::fabs(c.bodyResonance) + .2 * std::fabs(std::max(c.coupling, -6.)) + .5 * std::fabs(c.rosin) +
                                31. * std::fabs(c.bowWidth - .008);   // 1 = far from the reference cello
            own *= std::exp(-4. * away);
        }
        if (in.force.replace) own = 0.;
        const double A = own * clampd(in.adaptation, 0., 1.);
        tr.ownership = own;
        tr.authority = A;
        const double excess = winSlips - winPeriods, spp = winPeriods > 0. ? winSlips / winPeriods : 0.;
        const double irr = winSlips > 0. ? winDev / winSlips : 1.;
        tr.slipsPerPeriod = spp;
        tr.irregularity = irr;
        const bool active = sustaining && lift >= 1. && !reversing && !crossing && sinceAttack > .04 && now.force > 0.;
        double e = 0.;
        // Two kinds of doubled slip sound alike and need opposite hands. A split tone wants weight. A
        // double flyback (the string snaps back in two steps) locks under weight and lets go when eased.
        const bool broken = active && tr.slipsWanted <= 1.2 && winBroken > .3 * winSlips && spp > 1.25;
        const double patience = std::max(.25, tuning.patience / std::max(20., hand.executedHz));
        if (broken && std::min(sinceAttack, sinceNote) > patience && easing < .05) easeLeft = tuning.reliefTime;
        struggling = active && !broken && tr.slipsWanted <= 1.2 && spp > 1.25 && std::min(sinceAttack, sinceNote) > .25;
        if (active && tr.slipsWanted > 1.2) {
            // Sul ponticello: a splitting tone is the aim. Keep the slip rate near the requested one:
            // too many slips, a little more weight; falling back into ordinary motion, a little less.
            const double off = std::log2(std::max(.25, spp) / tr.slipsWanted);
            e = std::fabs(off) > .35 ? clampd(.4 * off, -.5, .5) : 0.;
        }
        else if (active) {
            if (excess >= 2. && spp > 1.12) e = std::min(.5, spp - 1.);
            else if (spp < .05) e = .25;
            else if (excess <= -2. && spp < .88) e = std::min(.5, 1. - spp);
            else if (irr > .1) e = .1;
            if (e > 0.) {
                const double filled = now.force / std::max(1e-6, tr.nominalForce / std::max(.05, tr.kappa));
                const bool tooMuch = filled > std::max(.85, tr.kappa * 1.15) || (spp < .88 && filled > tr.kappa * .8);
                if (tooMuch) e = -e;
                if (tooMuch && sinceAttack < tuning.attackHoldMax + .05) raucousOnset = true;
            }
            // Every string starts irregularly. The attack deals with that; lasting pressure is for a tone
            // that still does not hold after it had time to speak (it would flatten the note for seconds).
            if (broken || (!established && std::min(sinceAttack, sinceNote) < .25)) e = 0.;
        }
        if (pendingValid && A > 0.) {
            if (pendingError != 0.) adaptForce += A * kAdaptGain * pendingError;
            else adaptForce *= std::exp(-winTime / 4.);
            adaptForce = clampd(adaptForce, -.8 * A, .8 * A);
        }
        else adaptForce *= std::exp(-winTime / .8);
        pendingError = e;
        pendingValid = active;
        winTime = winSlips = winPeriods = winDev = winBroken = 0.;
    }
    // Intonation by ear, while every slip is regular: then the slip rate is the sounding pitch. A stopped
    // note is brought to where it sounds in tune, in about a second, and the hand remembers the place.
    if (pitchTime >= .2) {
        const double n = pitchFirst ? double(q.slipOnsets - pitchSlips) : 0.;
        if (in.directPitch || in.adaptation <= 0.) adaptCents = 0.;
        else if (!hand.open && s == hand.string && n >= 4. && q.regular >= n) {
            const double sounding = n * o.internalRate / double(q.lastSlip - pitchFirst);
            const double e = 1200. * std::log2(sounding / std::exp2(pitchLog / std::max(1., pitchCount)));
            if (std::fabs(e) < 150.) adaptCents += std::min(1., in.adaptation) * .5 * (-e * tr.ownership - adaptCents);
            adaptCents = clampd(adaptCents, -60., 60.);
            learned() = adaptCents;
        }
        pitchTime = pitchLog = pitchCount = 0.;
        pitchFirst = 0;
    }
}

} // namespace strings
