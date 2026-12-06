#pragma once

#include <cstdio>

/*
    Stage timing for this project's suffix array constructions: the two SA-IS
    implementations and the two skew ones.

    Compiled in only when SAC_PROFILE is defined (`cmake --preset clang-prof`, or
    -DSAC_PROFILE=ON). Otherwise every macro below expands to nothing, so the
    measured builds carry no instrumentation at all -- which matters, because the
    timers sit inside loops that account for most of the runtime.

    Usage inside an implementation:
    {
        SAC_PROF_SCOPE(kInduceL);
        for (...) { ... }
    }

    The scope must not nest with another timed scope, or the time is counted
    twice. SAC_PROF_PHASE(2) switches the two induce calls onto separate slots so
    the first and second induced sorts can be told apart.

    Slots accumulate over every level of the recursion, so the call count is how
    many times a stage ran rather than how many levels there were. report() skips
    any slot that was never entered, so each algorithm prints only its own rows
    and the two families can share one enum without either seeing the other's.
*/

namespace sac::prof {

// Stages, in roughly the order a single recursion level executes them.
// Implementations of the same algorithm report into the same slots so their
// profiles line up; an optimized version that fuses two stages simply leaves
// one slot empty.
enum Slot {
    // SA-IS.
    kTextCopy,
    kClassify,
    kCharCounts,
    kBucketArrays,
    kSeedLmsStage1,
    kInduce1L,
    kInduce1S,
    kCompactLms,
    kLmsLengths,
    kNaming,
    kSqueezeNames,
    kDirectInverse,
    kLmsMapBack,
    kSeedLmsStage3,
    kInduce2L,
    kInduce2S,
    kClears,
    kStripSentinel,

    // Skew (DC3). The three triple passes are separate slots because they are
    // not alike: the first reads the text in position order, the second and
    // third read it in the order the previous pass produced, which is random.
    kSkewTextCopy,
    kSkewSample,
    kSkewTriple3,
    kSkewTriple2,
    kSkewTriple1,
    kSkewNaming,
    kSkewRanks,
    kSkewMod0Collect,
    kSkewMod0Radix,
    kSkewMerge,

    kSlotCount
};

// True when the build carries instrumentation.
bool enabled();

// Clears all accumulators. Call before a run that is going to be reported.
void reset();

// Writes the breakdown, scaled against `wall` seconds of total construction
// time. Prints a one-line explanation instead when the build has no
// instrumentation, so a caller never has to guard the call.
void report(std::FILE* out, double wall);

#ifdef SAC_PROFILE

void add(Slot slot, double seconds);
void set_phase(int phase);
int phase();

// Resolves to the first or second slot depending on the current phase, so one
// instrumented function serves both induced sorts.
Slot phased(Slot first, Slot second);

class Scope {
public:
    explicit Scope(Slot slot);
    ~Scope();
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;

private:
    Slot slot_;
    double start_;
};

// One fixed name, so two timers in the same scope are a compile error rather
// than a silent double count.
#define SAC_PROF_SCOPE(slot) ::sac::prof::Scope sac_prof_scope_(::sac::prof::slot)
#define SAC_PROF_SCOPE_PHASED(first, second) \
    ::sac::prof::Scope sac_prof_scope_(      \
        ::sac::prof::phased(::sac::prof::first, ::sac::prof::second))
#define SAC_PROF_PHASE(n) ::sac::prof::set_phase(n)

#else

#define SAC_PROF_SCOPE(slot) ((void)0)
#define SAC_PROF_SCOPE_PHASED(first, second) ((void)0)
#define SAC_PROF_PHASE(n) ((void)0)

#endif

}  // namespace sac::prof
