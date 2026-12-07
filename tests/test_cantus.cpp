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
    assert(seq.cv == 0. && !seq.hasActive);
    seq.offer(a, false);
    seq.clock();
    assert(seq.position == 0 && seq.cv == 0.);
    seq.offer(b, false);
    for (int i = 0; i < 1000; ++i)
        seq.clock();
    assert(seq.active.length == 3);
    seq.newMode = true;
    while (seq.position != 2)
        seq.clock();
    seq.clock();
    assert(seq.active.length == 5 && seq.position == 0);
    seq.offer(a, true);
    double held = seq.cv;
    assert(seq.cv == held);
    seq.clock();
    assert(seq.active.length == 3 && seq.position == 0);
    Melody invalid = a;
    invalid.pitches[1] = invalid.pitches[0];
    assert(!valid(invalid));
    invalid = a;
    invalid.pitches[1] = kHigh + 1;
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
        Worker worker;
        Request request;
        request.length = 2;
        assert(worker.submit(request));
        Result output;
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (!worker.receive(output) && std::chrono::steady_clock::now() < deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        assert(!output.success);
    }
    {
        Controller controller(123);
        controller.process(3, false, false, false);
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (!controller.seq.hasReady && std::chrono::steady_clock::now() < deadline) {
            controller.process(3, false, false, false);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        assert(controller.seq.hasReady);
        controller.process(3, false, false, true);
        assert(controller.seq.position == 0 && controller.seq.cv == 0.);
        controller.process(64, false, true, true);
        assert(controller.seq.position == 1 && controller.seq.active.length == 3);
        assert(controller.seq.cv == voltage(1));
        for (int i = 0; i < 10000; ++i)
            controller.process(4, false, true, true);
        assert(controller.seq.active.length == 3);
        deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (!controller.seq.hasReady && std::chrono::steady_clock::now() < deadline) {
            controller.process(4, false, false, false);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        assert(controller.seq.hasReady && controller.seq.ready.length == 4);
        controller.process(4, false, false, true);
        assert(controller.seq.position == 0 && controller.seq.active.length == 4);
        Melody saved = controller.seq.active;
        controller.restore(&saved, 2, false);
        assert(controller.seq.position == 2 && controller.seq.cv == voltage(saved.pitches[2]));
        controller.process(4, true, false, false);
        assert(controller.busy());
        controller.restore(nullptr, -1, true);
        controller.process(4, false, false, false);
        assert(controller.failed && controller.seq.cv == 0.);
        controller.process(4, false, true, false);
        assert(!controller.failed && controller.busy());
    }
    std::cout << "Native cantus, tuning, Schmitt trigger, sequencing and worker tests passed.\n"
              << "1240 generations: "
              << std::chrono::duration<double>(generationTime).count() << " s; "
              << "1,000,000 clocks: "
              << std::chrono::duration<double>(clockTime).count() << " s.\n";
}
