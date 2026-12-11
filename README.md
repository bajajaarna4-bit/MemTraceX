# MemTraceX

**Modern C++20 RAII memory behaviour analyzer for allocation tracking, retention analysis, and run-to-run growth comparison.**

## Allocation Tracking vs. Leak Detection

MemTraceX tracks explicit and `TrackingAllocator<T>` allocations in-process to identify **memory growth**, **peak usage**, and **retained allocations by tag**. It does **not** claim to detect arbitrary untracked OS/third-party C-library leaks (use ASan/Valgrind for full process-wide leak detection).

## Build & Test

```bash
cmake -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

## License

MIT — see [LICENSE](LICENSE).
