#pragma once

#include "cantus.hpp"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <exception>
#include <thread>
#include <type_traits>

namespace cantus {

static_assert(ATOMIC_INT_LOCK_FREE == 2, "audio-thread queue requires lock-free atomic indices");

struct Request {
    std::uint64_t revision = 0;
    std::uint64_t seed = 0;
    int length = 12;
    bool manual = false;
};

struct Result {
    Request request;
    Melody melody;
    bool success = false;
};

template<typename T, unsigned N>
class SpscQueue {
    static_assert(N >= 2, "queue must have room for an item");
    static_assert(std::is_trivially_copyable<T>::value, "queue items must be trivial");
    std::array<T, N> items{};
    std::atomic<unsigned> writeIndex{0};
    std::atomic<unsigned> readIndex{0};

public:
    bool push(const T& item) {
        unsigned write = writeIndex.load(std::memory_order_relaxed);
        unsigned next = (write + 1) % N;
        if (next == readIndex.load(std::memory_order_acquire))
            return false;
        items[write] = item;
        writeIndex.store(next, std::memory_order_release);
        return true;
    }

    bool pop(T& item) {
        unsigned read = readIndex.load(std::memory_order_relaxed);
        if (read == writeIndex.load(std::memory_order_acquire))
            return false;
        item = items[read];
        readIndex.store((read + 1) % N, std::memory_order_release);
        return true;
    }
};

class Worker {
public:
    using FailureReporter = void (*)(const char* reason);

private:
    SpscQueue<Request, 3> requests;
    SpscQueue<Result, 3> results;
    std::atomic<bool> stop{false};
    FailureReporter reportFailure;
    std::thread thread;

    void run() {
        while (!stop.load(std::memory_order_acquire)) {
            Request request;
            if (!requests.pop(request)) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                continue;
            }
            Request newer;
            while (requests.pop(newer))
                request = newer;
            Result result;
            result.request = request;
            const char* failure = nullptr;
            try {
                result.success = generate(request.length, request.seed, result.melody) &&
                                 valid(result.melody);
                if (!result.success)
                    failure = "no valid melody was generated";
            }
            catch (const std::exception& e) {
                if (reportFailure)
                    reportFailure(e.what());
            }
            if (failure && reportFailure)
                reportFailure(failure);
            while (!stop.load(std::memory_order_acquire) && !results.push(result))
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

public:
    explicit Worker(FailureReporter reporter = nullptr)
        : reportFailure(reporter), thread(&Worker::run, this) {}
    Worker(const Worker&) = delete;
    Worker& operator=(const Worker&) = delete;

    ~Worker() {
        stop.store(true, std::memory_order_release);
        thread.join();
    }

    bool submit(const Request& request) { return requests.push(request); }
    bool receive(Result& result) { return results.pop(result); }
};

}
