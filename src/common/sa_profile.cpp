#include "common/sa_profile.hpp"

#include <algorithm>
#include <array>
#include <chrono>

namespace sac::prof {
namespace {

#ifdef SAC_PROFILE

constexpr std::array<const char*, kSlotCount> kNames = {
    // SA-IS.
    "text copy",        "classify types",  "char counts",     "bucket arrays",
    "stage1 seed LMS",  "induce1 L pass",  "induce1 S pass",  "compact LMS",
    "LMS lengths",      "naming + compare", "squeeze names",  "direct inverse",
    "LMS map back",     "stage3 seed LMS", "induce2 L pass",  "induce2 S pass",
    "fill clears",      "strip sentinel",
    // Skew.
    "skew text copy",   "skew collect sample", "skew triple pass 3",
    "skew triple pass 2", "skew triple pass 1", "skew naming",
    "skew sample ranks", "skew mod0 collect",   "skew mod0 radix",
    "skew merge",
};

std::array<double, kSlotCount> g_seconds{};
std::array<long long, kSlotCount> g_calls{};
int g_phase = 1;

#endif

}  // namespace

#ifdef SAC_PROFILE

bool enabled() { return true; }

void add(Slot slot, double seconds) {
    g_seconds[slot] += seconds;
    ++g_calls[slot];
}

void set_phase(int phase) { g_phase = phase; }
int phase() { return g_phase; }
Slot phased(Slot first, Slot second) { return g_phase == 1 ? first : second; }

Scope::Scope(Slot slot)
    : slot_(slot),
      start_(std::chrono::duration<double>(
                 std::chrono::steady_clock::now().time_since_epoch())
                 .count()) {}

Scope::~Scope() {
    const double now = std::chrono::duration<double>(
                           std::chrono::steady_clock::now().time_since_epoch())
                           .count();
    add(slot_, now - start_);
}

void reset() {
    g_seconds.fill(0.0);
    g_calls.fill(0);
    g_phase = 1;
}

void report(std::FILE* out, double wall) {
    std::fprintf(out, "\n%-20s %10s %9s %9s\n", "stage", "seconds", "share", "calls");
    double accounted = 0.0;
    for (int i = 0; i < kSlotCount; ++i) {
        if (g_calls[i] == 0) continue;
        accounted += g_seconds[i];
        std::fprintf(out, "%-20s %10.3f %8.1f%% %9lld\n", kNames[i], g_seconds[i],
                     wall > 0.0 ? 100.0 * g_seconds[i] / wall : 0.0, g_calls[i]);
    }
    std::fprintf(out, "%-20s %10.3f %8.1f%%\n", "accounted", accounted,
                 wall > 0.0 ? 100.0 * accounted / wall : 0.0);
    std::fprintf(out, "%-20s %10.3f\n", "construction wall", wall);
    std::fprintf(out,
                 "\nUnaccounted time is allocation, free and the timer calls "
                 "themselves.\n");
}

#else

bool enabled() { return false; }
void reset() {}

void report(std::FILE* out, double wall) {
    (void)wall;
    std::fprintf(out,
                 "\nThis build carries no stage instrumentation. Configure with\n"
                 "  cmake --preset clang-prof     (or gcc-prof, or -DSAC_PROFILE=ON)\n"
                 "and rerun with --profile.\n");
}

#endif

}  // namespace sac::prof
