#include "../src/cantus.hpp"
#include "../src/controller.hpp"
#include <dsp/digital.hpp>

#include <cassert>
#include <chrono>
#include <cmath>
#include <iostream>
#include <thread>

using namespace cantus;

int main() {
    assert(stepCount(12.f, 10.f, false) == 12);
    assert(stepCount(12.f, -1.f, true) == 3);
    assert(stepCount(12.f, 0.f, true) == 3);
    assert(stepCount(12.f, 5.f, true) == 34);
    assert(stepCount(12.f, 10.f, true) == 64);
    assert(stepCount(12.f, 12.f, true) == 64);
    assert((stepDisplayDigits(4, 32) == std::array<int, 4>{{-1, 4, 3, 2}}));
    assert((stepDisplayDigits(4, 3) == std::array<int, 4>{{-1, 4, 3, -1}}));
    assert((stepDisplayDigits(12, 64) == std::array<int, 4>{{1, 2, 6, 4}}));
    assert((stepDisplayDigits(0, 3) == std::array<int, 4>{{-1, -2, 3, -1}}));
    rack::dsp::SchmittTrigger trigger;
    assert(!trigger.process(0.f, .1f, 1.f));
    assert(!trigger.process(.99f, .1f, 1.f));
    assert(trigger.process(1.f, .1f, 1.f));
    assert(!trigger.process(10.f, .1f, 1.f));
    assert(!trigger.process(.2f, .1f, 1.f));
    assert(!trigger.process(1.f, .1f, 1.f));
    assert(!trigger.process(.1f, .1f, 1.f));
    assert(trigger.process(1.f, .1f, 1.f));
    for (int i = -8; i < 16; ++i) {
        int oct = i < 0 ? -1 : i / 8;
        int h = 8 + i - 8 * oct;
        assert(std::abs(std::exp2(voltage(i)) - std::ldexp(double(h) / 8., oct)) < 1e-12);
    }
    assert(voltage(-1) < 0);
    bool upper = false, lower = false;
    auto generationStart = std::chrono::steady_clock::now();
    for (int n = 3; n <= 64; ++n) {
        for (std::uint64_t seed = 0; seed < 10; ++seed) {
            Melody m, same;
            assert(generate(n, seed, m));
            assert(valid(m));
            assert(m.length == n);
            assert(generate(n, seed, same));
            assert(m.pitches == same.pitches);
            upper |= m.pitches[n - 2] == 1;
            lower |= m.pitches[n - 2] == -1;
            if (n == 3)
                assert(m.pitches[0] == 0 && m.pitches[1] == 1 && m.pitches[2] == 0);
        }
    }
    assert(upper && lower);
    auto generationTime = std::chrono::steady_clock::now() - generationStart;
    Melody a, b;
    assert(generate(3, 1, a) && generate(5, 2, b));
    Sequencer seq;
    seq.clock();
    assert(seq.cv == 0. && !seq.hasActive && !seq.running);
    seq.offer(a, false);
    seq.clock();
    assert(seq.position == 0 && seq.cv == 0. && seq.running);
    seq.offer(b, false);
    for (int i = 0; i < 1000; ++i)
        seq.clock();
    assert(seq.active.length == 3);
    seq.mode = Mode::New;
    while (seq.position != 2)
        seq.clock();
    seq.clock();
    assert(seq.active.length == 5 && seq.position == 0);
    seq.offer(a, true);
    double held = seq.cv;
    assert(seq.cv == held);
    seq.clock();
    assert(seq.active.length == 3 && seq.position == 0);
    {
        Sequencer ending;
        ending.mode = Mode::End;
        ending.offer(a, false);
        ending.clock();
        assert(ending.running && ending.position == 0);
        ending.clock();
        assert(ending.running && ending.cv == voltage(1));
        ending.clock();
        assert(ending.running && !ending.ended && ending.position == 2 && ending.cv == 0.);
        ending.clock();
        assert(!ending.running && ending.ended && ending.cv == 0.);
        ending.offer(b, true);
        ending.mode = Mode::Loop;
        for (int i = 0; i < 10; ++i)
            ending.clock();
        assert(ending.ended && !ending.running && ending.active.length == 3);
        ending.rearm();
        ending.clock();
        assert(ending.running && ending.active.length == 5 && ending.position == 0);
    }
    Melody invalid = a;
    invalid.pitches[1] = invalid.pitches[0];
    assert(!valid(invalid));
    invalid = a;
    invalid.pitches[1] = kHigh + 1;
    assert(!valid(invalid));
    invalid.length = 6;
    invalid.pitches = {{0, 3, 8, 5, 1, 0}};
    assert(1200. * (voltage(8) - voltage(3)) < 750.);
    assert(!valid(invalid));
    auto clockStart = std::chrono::steady_clock::now();
    for (int i = 0; i < 1000000; ++i)
        seq.clock();
    auto clockTime = std::chrono::steady_clock::now() - clockStart;
    {
        Worker worker;
        Request request;
        request.revision = 42;
        request.length = 64;
        request.seed = 123;
        assert(worker.submit(request));
        Result output;
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (!worker.receive(output) && std::chrono::steady_clock::now() < deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        assert(output.request.revision == 42 && output.success && valid(output.melody));
    }
    {
        static std::atomic<bool> reported{false};
        Worker worker([](const char*) { reported.store(true, std::memory_order_relaxed); });
        Request request;
        request.revision = 43;
        request.length = 2;
        assert(worker.submit(request));
        Result output;
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (!worker.receive(output) && std::chrono::steady_clock::now() < deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        assert(output.request.revision == 43 && !output.success);
        assert(reported.load(std::memory_order_relaxed));
    }
    {
        Controller controller(123);
        controller.process(3, Mode::Loop, false, false);
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (!controller.seq.hasReady && std::chrono::steady_clock::now() < deadline) {
            controller.process(3, Mode::Loop, false, false);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        assert(controller.seq.hasReady && !controller.seq.running && controller.seq.cv == 0.);
        controller.process(3, Mode::Loop, false, true);
        assert(controller.seq.position == 0 && controller.seq.cv == 0. && controller.seq.running);
        assert(controller.currentStep() == 1);
        controller.process(64, Mode::Loop, true, true);
        assert(controller.seq.position == -1 && !controller.seq.hasActive);
        assert(controller.seq.cv == 0. && controller.seq.running);
        for (int i = 0; i < 10000; ++i)
            controller.process(4, Mode::Loop, true, true);
        assert(!controller.seq.hasActive && controller.seq.cv == 0.);
        deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (!controller.seq.hasReady && std::chrono::steady_clock::now() < deadline) {
            controller.process(4, Mode::Loop, false, false);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        assert(controller.seq.hasReady && controller.seq.ready.length == 4);
        controller.process(4, Mode::Loop, false, true);
        assert(controller.seq.position == 1 && controller.seq.active.length == 4);
        Melody saved = controller.seq.active;
        controller.restore(&saved, 2, false);
        assert(controller.seq.position == 2 && controller.seq.cv == voltage(saved.pitches[2]));
        controller.process(4, Mode::New, false, false);
        assert(controller.busy());
        controller.restore(nullptr, -1, true);
        controller.process(4, Mode::Loop, false, false);
        assert(controller.failed && controller.seq.cv == 0.);
        controller.process(4, Mode::Loop, true, false);
        assert(!controller.failed && controller.busy());
    }
    auto awaitReady = [](Controller& controller, int length, Mode mode) {
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (!controller.seq.hasReady && std::chrono::steady_clock::now() < deadline) {
            controller.process(length, mode, false, false);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        assert(controller.seq.hasReady);
    };
    {
        Controller controller(123);
        controller.process(64, Mode::Loop, false, true);
        assert(!controller.seq.running);
        controller.process(3, Mode::Loop, false, false);
        awaitReady(controller, 3, Mode::Loop);
        auto state = controller.snapshot();
        assert(state.manualPending && !state.hasActive && !state.running);
        controller.process(3, Mode::Loop, false, true);
        state = controller.snapshot();
        assert(!state.manualPending && state.running && state.position == 0);
    }
    for (int replacementLength : {a.length, b.length}) {
        Controller original(234);
        original.restore(&a, 1, false);
        original.process(a.length, Mode::Loop, false, false);
        original.process(replacementLength, Mode::Loop, replacementLength == a.length, false);
        awaitReady(original, replacementLength, Mode::Loop);
        auto saved = original.snapshot();
        assert(saved.manualPending && saved.running && saved.position == 1);
        assert(saved.melody.length == a.length);
        Controller reopened(345);
        reopened.restore(&saved.melody, saved.position, false, saved.running,
                         saved.ended, saved.manualPending);
        awaitReady(reopened, replacementLength, Mode::Loop);
        assert(reopened.seq.active.length == a.length && reopened.seq.position == 1);
        reopened.process(replacementLength, Mode::Loop, false, true);
        auto replacement = reopened.snapshot();
        assert(replacement.running && replacement.position == 0 && !replacement.manualPending);
        assert(replacement.melody.length == replacementLength);
    }
    {
        Controller reopened(345);
        reopened.restore(nullptr, -1, false, false, false, true);
        reopened.process(64, Mode::Loop, false, true);
        awaitReady(reopened, 64, Mode::Loop);
        assert(!reopened.snapshot().running);
        reopened.process(64, Mode::Loop, false, true);
        assert(reopened.snapshot().running);
    }
    {
        PlaybackSnapshots snapshots;
        std::atomic<bool> done{false};
        auto verifySnapshots = [&] {
            do {
                auto state = snapshots.read();
                if (state.hasActive) {
                    const auto& expected = state.manualPending ? a : b;
                    assert(state.melody.pitches == expected.pitches);
                    assert(state.melody.length == expected.length);
                    assert(state.position == expected.length - 1);
                }
            } while (!done.load(std::memory_order_acquire));
        };
        std::thread first(verifySnapshots), second(verifySnapshots);
        PlaybackSnapshot state;
        state.hasActive = true;
        for (int i = 0; i < 100000; ++i) {
            state.manualPending = i % 2 != 0;
            state.melody = state.manualPending ? a : b;
            state.position = state.melody.length - 1;
            snapshots.publish(state);
        }
        done.store(true, std::memory_order_release);
        first.join();
        second.join();
        auto last = snapshots.read();
        assert(last.manualPending && last.melody.length == a.length);
    }
    {
        Controller controller(234);
        controller.process(3, Mode::Loop, false, true);
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (!controller.seq.running && std::chrono::steady_clock::now() < deadline) {
            controller.process(3, Mode::Loop, false, false);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        assert(controller.seq.running && controller.seq.position == 0);
        controller.process(5, Mode::Loop, false, false);
        awaitReady(controller, 5, Mode::Loop);
        assert(controller.seq.active.length == 3 && controller.seq.position == 0);
        controller.process(5, Mode::Loop, false, true);
        assert(controller.seq.active.length == 5 && controller.seq.position == 0);
    }
    {
        Controller controller(345);
        controller.process(3, Mode::End, true, false);
        awaitReady(controller, 3, Mode::End);
        assert(!controller.seq.running && !controller.seq.hasActive);
        for (int i = 0; i < 3; ++i)
            controller.process(3, Mode::End, false, true);
        assert(controller.seq.running && controller.seq.position == 2);
        controller.process(3, Mode::End, false, true);
        assert(controller.seq.ended && !controller.seq.running && controller.seq.cv == 0.);
        controller.process(5, Mode::End, false, false);
        awaitReady(controller, 5, Mode::End);
        controller.process(5, Mode::New, false, true);
        assert(controller.seq.ended && !controller.seq.running);
        Melody saved = controller.seq.active;
        controller.restore(&saved, 2, false, false, true);
        controller.process(5, Mode::End, false, true);
        assert(controller.seq.ended && !controller.seq.running && controller.seq.cv == 0.);
        controller.process(5, Mode::End, true, false);
        awaitReady(controller, 5, Mode::End);
        assert(!controller.seq.running && !controller.seq.ended);
        controller.process(5, Mode::End, false, true);
        assert(controller.seq.running && controller.seq.active.length == 5 && controller.seq.position == 0);
    }
    {
        Controller controller(456);
        controller.process(64, Mode::Loop, true, true);
        awaitReady(controller, 64, Mode::Loop);
        assert(controller.seq.running && !controller.seq.hasActive && controller.seq.cv == 0.);
        controller.process(64, Mode::Loop, false, true);
        assert(controller.seq.running && controller.seq.position == 1);
    }
    for (Mode mode : {Mode::Loop, Mode::New, Mode::End}) {
        for (int clocks : {1, 2, 5, 1000000}) {
            Controller controller(567);
            // Restoring a pending reset makes clock accounting independent of worker timing.
            controller.restore(nullptr, -1, false, false, false, true, true, clocks);
            controller.process(5, mode, false, false);
            assert(controller.seq.running && controller.seq.cv == 0.);
            assert(controller.currentStep() == (mode == Mode::End ? std::min(clocks, 5) : (clocks - 1) % 5 + 1));
            controller.seq.offer(b, true);
            controller.process(5, mode, false, true);
            if (mode == Mode::End && clocks >= b.length) {
                assert(controller.seq.ended && !controller.seq.running && controller.seq.cv == 0.);
                assert(controller.currentStep() == 0);
            }
            else {
                assert(controller.seq.running && controller.seq.position == clocks % b.length);
                assert(controller.currentStep() == clocks % b.length + 1);
                assert(controller.seq.cv == voltage(b.pitches[clocks % b.length]));
            }
            assert(!controller.snapshot().resetPending);
        }
    }
    {
        Controller controller(678);
        controller.restore(&a, 1, false);
        controller.process(3, Mode::Loop, true, false);
        assert(controller.seq.cv == voltage(1));
        // A second reset and simultaneous clock cannot consume a background result.
        controller.process(3, Mode::Loop, true, true);
        assert(controller.seq.running && controller.seq.cv == 0.);
        auto saved = controller.snapshot();
        assert(saved.resetPending && saved.resetClocks == 1 && !saved.hasActive);
        Controller reopened(789);
        reopened.restore(nullptr, -1, false, false, false, true, saved.resetPending, saved.resetClocks);
        awaitReady(reopened, 3, Mode::Loop);
        assert(reopened.seq.cv == 0.);
        reopened.process(3, Mode::Loop, false, true);
        assert(reopened.seq.position == 1 && reopened.seq.cv == voltage(1));
    }
    std::cout << "Native cantus, tuning, Schmitt trigger, sequencing and worker tests passed.\n"
              << "1240 generations: "
              << std::chrono::duration<double>(generationTime).count() << " s; "
              << "1,000,000 clocks: "
              << std::chrono::duration<double>(clockTime).count() << " s.\n";
}
