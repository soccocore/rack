#pragma once

#include "worker.hpp"

#include <algorithm>
#include <mutex>

namespace cantus {

struct PlaybackSnapshot {
    Melody melody;
    int position = -1;
    bool hasActive = false;
    bool running = false;
    bool ended = false;
    bool manualPending = false;
    bool resetPending = false;
    std::int64_t resetClocks = 0;
};

class PlaybackSnapshots {
    static constexpr unsigned kNew = 4;
    std::array<PlaybackSnapshot, 3> slots{};
    unsigned writeSlot = 0;
    std::atomic<unsigned> exchangeSlot{1};
    unsigned readSlot = 2;
    std::mutex readers;

public:
    void publish(const PlaybackSnapshot& snapshot) {
        // The writer and reader each own one slot; only the middle slot is exchanged.
        slots[writeSlot] = snapshot;
        writeSlot = exchangeSlot.exchange(writeSlot | kNew, std::memory_order_acq_rel) & ~kNew;
    }

    PlaybackSnapshot read() {
        std::lock_guard<std::mutex> lock(readers);
        if (exchangeSlot.load(std::memory_order_acquire) & kNew)
            readSlot = exchangeSlot.exchange(readSlot, std::memory_order_acq_rel) & ~kNew;
        return slots[readSlot];
    }
};

class Controller {
    Worker worker;
    PlaybackSnapshots snapshots;
    Request pending{};
    bool queued = false;
    bool waiting = false;
    bool initialized = false;
    bool manualPending = false;
    bool clockPending = false;
    bool resetPending = false;
    std::int64_t resetClocks = 0;
    std::uint64_t revision = 0;
    std::uint64_t randomState;
    int length = 12;

    void publishSnapshot() {
        PlaybackSnapshot snapshot;
        snapshot.melody = seq.active;
        snapshot.position = seq.position;
        snapshot.hasActive = seq.hasActive;
        snapshot.running = seq.running;
        snapshot.ended = seq.ended;
        snapshot.manualPending = manualPending;
        snapshot.resetPending = resetPending;
        snapshot.resetClocks = resetClocks;
        snapshots.publish(snapshot);
    }

    std::uint64_t nextSeed() {
        std::uint64_t z = (randomState += 0x9e3779b97f4a7c15ULL);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        return z ^ (z >> 31);
    }

    void request(bool manual) {
        seq.discardReady();
        if (manual)
            clockPending = false;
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

    explicit Controller(std::uint64_t seed, Worker::FailureReporter reportFailure = nullptr)
        : worker(reportFailure), randomState(seed) {}

    void process(int newLength, Mode mode, bool resetTrigger, bool clockTrigger) {
        bool wasManualPending = manualPending;
        bool playbackChanged = false;
        newLength = std::max(kMinNotes, std::min(kMaxNotes, newLength));
        if (!initialized) {
            initialized = true;
            length = newLength;
            seq.mode = mode;
            if (manualPending)
                request(true);
            else if (!failed && (!seq.hasActive || (mode == Mode::New && !seq.ended)))
                request(false);
        }
        else {
            bool lengthChanged = newLength != length;
            bool modeChanged = mode != seq.mode;
            length = newLength;
            seq.mode = mode;
            if (lengthChanged)
                request(true);
            if (modeChanged && mode != Mode::New && !manualPending && seq.hasActive)
                cancel();
            if (modeChanged && mode == Mode::New && !seq.ended &&
                !waiting && !seq.hasReady && !failed)
                request(false);
        }
        if (resetTrigger) {
            seq.rearm();
            request(true);
            resetPending = true;
            resetClocks = 0;
            playbackChanged = true;
        }
        if (queued && worker.submit(pending))
            queued = false;

        Result result;
        // Do not adopt a result from before a simultaneous Reset.
        for (int i = 0; i < 2 && !(resetTrigger && clockTrigger) && worker.receive(result); ++i) {
            if (result.request.revision != revision)
                continue;
            waiting = false;
            if (result.success)
                seq.offer(result.melody, result.request.manual);
            else {
                failed = true;
                manualPending = false;
                clockPending = false;
                if (resetPending) {
                    seq.running = false;
                    seq.cv = 0.;
                    resetPending = false;
                    resetClocks = 0;
                    playbackChanged = true;
                }
            }
        }
        if (clockTrigger || (clockPending && seq.hasReady)) {
            if (resetPending && !seq.hasReady) {
                // Count pending clocks without advancing the old melody.
                if (resetClocks < INT64_MAX)
                    ++resetClocks;
                seq.hasActive = false;
                seq.position = -1;
                seq.running = true;
                seq.ended = false;
                seq.cv = 0.;
                playbackChanged = true;
            }
            else {
                clockPending = !seq.hasActive && !seq.hasReady && !seq.ended &&
                               !manualPending && !failed;
                bool ready = seq.hasReady;
                playbackChanged |= !seq.ended && (seq.hasActive || ready);
                seq.clock();
                if (resetPending && ready) {
                    if (seq.mode == Mode::End && resetClocks >= seq.active.length) {
                        seq.position = seq.active.length - 1;
                        seq.running = false;
                        seq.ended = true;
                        seq.cv = 0.;
                    }
                    else {
                        seq.position = int(resetClocks % seq.active.length);
                        seq.cv = voltage(seq.active.pitches[seq.position]);
                    }
                    resetPending = false;
                    resetClocks = 0;
                }
                if (ready && !seq.hasReady)
                    manualPending = false;
            }
        }
        if (seq.mode == Mode::New && seq.running && !seq.hasReady && !waiting && !failed)
            request(false);
        if (playbackChanged || wasManualPending != manualPending)
            publishSnapshot();
    }

    bool busy() const { return waiting; }
    int currentStep() const {
        if (!seq.running)
            return 0;
        if (resetPending && resetClocks > 0) {
            if (seq.mode == Mode::End)
                return int(std::min<std::int64_t>(resetClocks, length));
            return int((resetClocks - 1) % length) + 1;
        }
        return seq.position + 1;
    }
    PlaybackSnapshot snapshot() { return snapshots.read(); }

    void restore(const Melody* melody, int position, bool invalid,
                 bool running = true, bool ended = false, bool replaceOnStart = false,
                 bool resetOnStart = false, std::int64_t pendingClocks = 0) {
        cancel();
        clockPending = false;
        seq = Sequencer{};
        failed = invalid;
        manualPending = replaceOnStart && !invalid;
        resetPending = resetOnStart && manualPending;
        resetClocks = resetPending ? pendingClocks : 0;
        if (melody) {
            seq.active = *melody;
            seq.hasActive = true;
            seq.position = position;
            seq.running = running && position >= 0;
            seq.ended = ended;
            seq.cv = seq.running ? voltage(melody->pitches[position]) : 0.;
        }
        if (resetPending && resetClocks > 0) {
            seq.hasActive = false;
            seq.position = -1;
            seq.running = true;
            seq.ended = false;
            seq.cv = 0.;
        }
        initialized = false;
        publishSnapshot();
    }
};

}
