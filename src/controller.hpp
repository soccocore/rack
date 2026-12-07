#pragma once

#include "worker.hpp"

#include <algorithm>

namespace cantus {

class Controller {
    Worker worker;
    Request pending{};
    bool queued = false;
    bool waiting = false;
    bool initialized = false;
    bool manualPending = false;
    std::uint64_t revision = 0;
    std::uint64_t randomState;
    int length = 12;

    std::uint64_t nextSeed() {
        std::uint64_t z = (randomState += 0x9e3779b97f4a7c15ULL);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        return z ^ (z >> 31);
    }

    void request(bool manual) {
        seq.discardReady();
        pending.revision = ++revision;
        pending.seed = nextSeed();
        pending.length = length;
        pending.manual = manual;
        queued = true;
        waiting = true;
        manualPending = manual;
        failed = false;
    }

    void cancel() {
        ++revision;
        queued = false;
        waiting = false;
        manualPending = false;
        seq.discardReady();
    }

public:
    Sequencer seq;
    bool failed = false;

    explicit Controller(std::uint64_t seed) : randomState(seed) {}

    void process(int newLength, bool newMode, bool newTrigger, bool clockTrigger) {
        newLength = std::max(kMinNotes, std::min(kMaxNotes, newLength));
        if (!initialized) {
            initialized = true;
            length = newLength;
            seq.newMode = newMode;
            if (!failed && (!seq.hasActive || newMode))
                request(false);
        }
        else {
            bool lengthChanged = newLength != length;
            bool modeChanged = newMode != seq.newMode;
            length = newLength;
            seq.newMode = newMode;
            if (lengthChanged) {
                if (!seq.hasActive || manualPending || newMode)
                    request(manualPending);
                else {
                    cancel();
                    failed = false;
                }
            }
            if (modeChanged && !newMode && !manualPending && seq.hasActive)
                cancel();
            if (modeChanged && newMode && !waiting && !seq.hasReady && !failed)
                request(false);
        }
        if (newTrigger)
            request(true);
        if (queued && worker.submit(pending))
            queued = false;

        Result result;
        for (int i = 0; i < 2 && worker.receive(result); ++i) {
            if (result.request.revision != revision)
                continue;
            waiting = false;
            if (result.success && valid(result.melody))
                seq.offer(result.melody, result.request.manual);
            else {
                failed = true;
                manualPending = false;
            }
        }
        if (clockTrigger) {
            bool ready = seq.hasReady;
            seq.clock();
            if (ready && !seq.hasReady)
                manualPending = false;
        }
        if (seq.newMode && seq.hasActive && !seq.hasReady && !waiting && !failed)
            request(false);
    }

    bool busy() const { return waiting; }

    void restore(const Melody* melody, int position, bool invalid) {
        cancel();
        seq = Sequencer{};
        failed = invalid;
        if (melody) {
            seq.active = *melody;
            seq.hasActive = true;
            seq.position = position;
            seq.cv = position < 0 ? 0. : voltage(melody->pitches[position]);
        }
        initialized = false;
    }
};

}
