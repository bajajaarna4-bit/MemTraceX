#include <cassert>
#include <iostream>
#include <vector>

#include "memtracex/tracker.hpp"

int main() {
    memtracex::Tracker tracker(1024);

    // 1. Scoped allocation & deallocation via TrackingAllocator
    {
        memtracex::ScopedBudget budget(tracker, 0);
        std::vector<int, memtracex::TrackingAllocator<int>> buf(
            128, memtracex::TrackingAllocator<int>(tracker, "scratch"));
        assert(tracker.report().peak_live_bytes >= 128 * sizeof(int));
        (void)buf;
    }
    assert(tracker.report().current_live_bytes == 0);
    assert(tracker.report().suspicious_growth == false);

    // 2. Simulated retention / growth
    int a = 1, b = 2;
    tracker.on_alloc(&a, 2048, "cache");
    tracker.on_alloc(&b, 512, "session");
    const auto rep = tracker.report();
    assert(rep.suspicious_growth == true);
    assert(rep.retained_by_tag.at("cache") == 2048);
    assert(tracker.timeline().size() >= 4);

    // 3. Run-to-run comparison
    memtracex::Tracker base;
    base.on_alloc(&a, 1024, "cache");
    const auto cmp = memtracex::Tracker::compare(base.report(), rep);
    assert(cmp.retained_delta_bytes == 1536);

    tracker.on_free(&a);
    tracker.on_free(&b);
    assert(tracker.report().current_live_bytes == 0);

    std::cout << "MemTraceX tests passed.\n";
    return 0;
}
