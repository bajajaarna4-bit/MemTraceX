#include <chrono>
#include <iostream>
#include <vector>

#include "memtracex/tracker.hpp"

int main() {
    memtracex::Tracker tracker(4096);
    std::vector<std::vector<char>> retained_batches;

    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 10; ++i) {
        std::vector<char> batch(1024, static_cast<char>(i));
        tracker.on_alloc(batch.data(), batch.size(), "retained_batch");
        retained_batches.push_back(std::move(batch));
    }
    const auto t1 = std::chrono::steady_clock::now();
    const auto us = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();

    std::cout << tracker.export_json() << "\n";
    std::cout << "Benchmark: 10 tracked allocations in " << us << " us\n";

    for (const auto& b : retained_batches) {
        tracker.on_free(b.data());
    }
    return 0;
}
