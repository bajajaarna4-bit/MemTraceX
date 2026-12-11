#pragma once

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace memtracex {

struct AllocationRecord {
    std::uint64_t id{0};
    std::uintptr_t address{0};
    std::size_t bytes{0};
    std::int64_t timestamp_ns{0};
    std::string tag;
};

struct TimelinePoint {
    std::int64_t timestamp_ns{0};
    std::size_t live_bytes{0};
    std::size_t live_count{0};
};

struct GrowthReport {
    std::size_t total_allocations{0};
    std::size_t total_deallocations{0};
    std::size_t peak_live_bytes{0};
    std::size_t current_live_bytes{0};
    bool suspicious_growth{false};
    std::vector<AllocationRecord> retained_allocations;
    std::map<std::string, std::size_t> retained_by_tag;
};

struct RunComparison {
    std::ptrdiff_t peak_delta_bytes{0};
    std::ptrdiff_t retained_delta_bytes{0};
};

/// Thread-safe RAII-friendly memory behaviour tracker.
/// Note: Tracks explicit/allocator-hooked allocations for retention & growth analysis;
/// does not claim to detect arbitrary untracked OS/C-library leaks.
class Tracker {
public:
    explicit Tracker(std::size_t suspicious_growth_bytes = 64 * 1024)
        : suspicious_threshold_(suspicious_growth_bytes) {}

    void on_alloc(const void* ptr, std::size_t bytes, std::string tag = "default") {
        if (!ptr || bytes == 0) {
            return;
        }
        const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
        const auto addr = reinterpret_cast<std::uintptr_t>(ptr);
        std::lock_guard<std::mutex> lock(mu_);
        ++total_allocs_;
        ++next_id_;
        live_[addr] = AllocationRecord{next_id_, addr, bytes, now, std::move(tag)};
        current_bytes_ += bytes;
        peak_bytes_ = std::max(peak_bytes_, current_bytes_);
        timeline_.push_back(TimelinePoint{now, current_bytes_, live_.size()});
    }

    void on_free(const void* ptr) {
        if (!ptr) {
            return;
        }
        const auto addr = reinterpret_cast<std::uintptr_t>(ptr);
        const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
        std::lock_guard<std::mutex> lock(mu_);
        auto it = live_.find(addr);
        if (it == live_.end()) {
            return;
        }
        ++total_frees_;
        current_bytes_ -= it->second.bytes;
        live_.erase(it);
        timeline_.push_back(TimelinePoint{now, current_bytes_, live_.size()});
    }

    [[nodiscard]] GrowthReport report() const {
        std::lock_guard<std::mutex> lock(mu_);
        GrowthReport rep;
        rep.total_allocations = total_allocs_;
        rep.total_deallocations = total_frees_;
        rep.peak_live_bytes = peak_bytes_;
        rep.current_live_bytes = current_bytes_;
        rep.suspicious_growth = current_bytes_ >= suspicious_threshold_;
        for (const auto& [_, rec] : live_) {
            rep.retained_allocations.push_back(rec);
            rep.retained_by_tag[rec.tag] += rec.bytes;
        }
        std::sort(rep.retained_allocations.begin(), rep.retained_allocations.end(),
                  [](const AllocationRecord& a, const AllocationRecord& b) {
                      return a.id < b.id;
                  });
        return rep;
    }

    [[nodiscard]] std::vector<TimelinePoint> timeline() const {
        std::lock_guard<std::mutex> lock(mu_);
        return timeline_;
    }

    [[nodiscard]] std::string export_json() const {
        const auto rep = report();
        std::ostringstream os;
        os << "{\n"
           << "  \"total_allocations\": " << rep.total_allocations << ",\n"
           << "  \"total_deallocations\": " << rep.total_deallocations << ",\n"
           << "  \"peak_live_bytes\": " << rep.peak_live_bytes << ",\n"
           << "  \"current_live_bytes\": " << rep.current_live_bytes << ",\n"
           << "  \"suspicious_growth\": " << (rep.suspicious_growth ? "true" : "false") << "\n"
           << "}";
        return os.str();
    }

    static RunComparison compare(const GrowthReport& baseline, const GrowthReport& candidate) {
        return RunComparison{
            static_cast<std::ptrdiff_t>(candidate.peak_live_bytes) -
                static_cast<std::ptrdiff_t>(baseline.peak_live_bytes),
            static_cast<std::ptrdiff_t>(candidate.current_live_bytes) -
                static_cast<std::ptrdiff_t>(baseline.current_live_bytes),
        };
    }

private:
    std::size_t suspicious_threshold_;
    mutable std::mutex mu_;
    std::uint64_t next_id_{0};
    std::size_t total_allocs_{0};
    std::size_t total_frees_{0};
    std::size_t current_bytes_{0};
    std::size_t peak_bytes_{0};
    std::unordered_map<std::uintptr_t, AllocationRecord> live_;
    std::vector<TimelinePoint> timeline_;
};

/// C++20 STL-compatible allocator forwarding allocations into a `Tracker`.
template <typename T>
class TrackingAllocator {
public:
    using value_type = T;

    TrackingAllocator(Tracker& tracker, std::string tag = "stl") noexcept
        : tracker_(&tracker), tag_(std::move(tag)) {}

    template <typename U>
    TrackingAllocator(const TrackingAllocator<U>& other) noexcept
        : tracker_(other.tracker()), tag_(other.tag()) {}

    [[nodiscard]] T* allocate(std::size_t n) {
        T* ptr = static_cast<T*>(::operator new(n * sizeof(T)));
        tracker_->on_alloc(ptr, n * sizeof(T), tag_);
        return ptr;
    }

    void deallocate(T* ptr, std::size_t) noexcept {
        tracker_->on_free(ptr);
        ::operator delete(ptr);
    }

    [[nodiscard]] Tracker* tracker() const noexcept { return tracker_; }
    [[nodiscard]] const std::string& tag() const noexcept { return tag_; }

    template <typename U>
    bool operator==(const TrackingAllocator<U>& other) const noexcept {
        return tracker_ == other.tracker_;
    }

private:
    Tracker* tracker_;
    std::string tag_;
};

/// RAII scope guard that asserts net retained bytes in a block do not exceed `max_retained_bytes`.
class ScopedBudget {
public:
    ScopedBudget(Tracker& tracker, std::size_t max_retained_bytes)
        : tracker_(tracker),
          start_bytes_(tracker.report().current_live_bytes),
          max_retained_(max_retained_bytes) {}

    [[nodiscard]] bool within_budget() const {
        const auto cur = tracker_.report().current_live_bytes;
        return cur <= start_bytes_ || (cur - start_bytes_) <= max_retained_;
    }

private:
    Tracker& tracker_;
    std::size_t start_bytes_;
    std::size_t max_retained_;
};

}  // namespace memtracex
