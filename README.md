# Implementation and Benchmarking of Suffix Array Construction Algorithms

This repository contains a complete environment for the implementation, use, and benchmarking
of suffix array construction algorithms in C++. The core component
of this project is the implementation and benchmarking of the **SA-IS** and **Skew** algorithms
(two $O(n)$ algorithms for creating suffix arrays). Each algorithm is implemented in two versions
(as separate source files): a textbook "naive" implementation that closely matches the theoretical
steps of the algorithms without focusing on efficiency and a more optimized "opt" implemention that
improves upon the naive verion, primarily by attempting to address the core bottleneck of random memory
access. All implementations are benchmarked together with the brute force algorithm and the existing 
state-of-the-art libraries: libsais and libdivsufsort

## Why use this repository?

Custom implementations of suffix array construction algorithms from scratch will almost certainly be slower
than existing state-of-the-art libraries like libsais, an implementation which has been aggressively optimized
over the course of many years. This repository, rather, can serve as an educational tool. Someone familiar with
the basic theory of the SA-IS and Skew algorithms should be able to follow and understand the naive C++ implementations
without much difficulty. The "opt" versions and benchmarking results can highlight the severity of random memory access and
cache miss bottlenecks as well as some ways implementations can overcome this problem.

## File Layout

```
src/common/     utility features: mmap file I/O, text byte-statistics, .sa32 format,
                brute force algorithm, sa_profile.* (opt-in stage timers for SA-IS and Skew)
src/baselines/  wrapper functions over libdivsufsort and libsais libraries
src/verify/     independent O(n) suffix array verifier
src/sais/       sais_naive.* (naive implementation), sais_opt.* (optimized implementation)
src/skew/       skew_naive.* (naive implementation), skew_opt.* (optimized implementation)
external/       fetching pinned versions baseline libraries (libsais and libdivsufsort)
tools/          executable tools: text_stats, sa_build, sa_dump, sa_diff, sa_verify
scripts/        get_corpus.sh (Pizza&Chili corpus acquisition), bench.sh (benchmark timings)
tests/          five testing suites for project, wired into ctest
data/           download folder for corpus text (gitignored)
corpus.sha256   SHA-256 manifest and checksum of downloaded corpus files
```

## Project Compilation

This project uses CMake and CMake Presets for specifying the compiler and build type.
Each preset gets its own tree under `build/<preset>/` 

```sh
cmake --list-presets                      # see all presets
cmake --preset gcc-opt                    # configure -> build/gcc-opt/
cmake --build --preset gcc-opt            # build
ctest --preset gcc-opt                    # test
```

Every configure writes to a `build/<preset>/build_config.txt` file, specifying compiler id and version, effective flags,
and the pinned baseline library commits.


| preset | flags | use for |
|---|---|---|
| `gcc-dbg` / `clang-dbg` | `-g` + assertions | debugging |
| `gcc-opt` / `clang-opt` | `-O3 -DNDEBUG -march=native` | **Benchmarking** |
| `gcc-opt-asserts` / `clang-opt-asserts` | `-O3` + assertions | debugging for large inputs where a debug build is too slow |
| `gcc-prof` / `clang-prof` | `-O3` + stage timers | `sa_build --profile`; measuring runtime proportions of different phases of SA-IS and Skew |

Compiler versions are not pinned in CMake files. This project was developed on Ubuntu 24.04 with default compiler versions
(gcc 13 and clang 18)

`SAC_ASSERTS=ON` adds `-UNDEBUG` after `-DNDEBUG`, so `assert()` survives in
an optimized build. `SAC_NATIVE=OFF` drops `-march=native`. `SAC_PROFILE=ON` compiles the SA-IS and Skew stage timers in.
They sit inside the loops that account for most of the algorithm runtime, so they cost
about 9% from `-opt` versions. A `-prof` build reports *shares* of times of each stage rather than absolute times.

The first configure of each preset clones the two baseline libraries into that
tree's `_deps`, so network access is needed. The full set of the six build trees takes upp about 57 MB.

Tests: `ctest --preset <preset>` — five suites, under two seconds. They need
`dna.1MB`, `dna.5MB` and `english.1MB` fetched, and skip the parts whose input
is missing.

Executable binaries are in `build/<preset>/tools/` (e.g. `build/clang-opt/tools`)

## Text Corpus Acquisition

The Pizza&Chili corpus of `dna` and `english` texts is used for benchmarking algorithm runtimes. These are downloaded from the
Chile mirror. Use the `get_corpus.sh` bash script for downloading the corpus:
```sh
./scripts/get_corpus.sh ladder              # dna + english at 1,5,10,50,100,200 MB
./scripts/get_corpus.sh fetch dna 10MB      # one text
./scripts/get_corpus.sh list                # presence and hash status
./scripts/get_corpus.sh check               # assert prefix consistency
```
Downloads stream through `gunzip`. The first fetch of a file records its SHA-256 checksum in
`corpus.sha256` which every later download of the same file verifies against. Each published text is a prefix of a larger text.
File sizes below 50 MB are cut locally with `head -c` from the 50 MB file. The texts are downloaded to `${SAC_DATA_DIR:-./data}/corpus/`.

NOTE: this project was developed on a laptop with 8 GB of RAM. 200 MB input text sizes reach the upper limit of available memory especially for the custom implementations (the 32-bit suffix array result takes up 800 MB disregarding the scratch space used)

## External Libraries
The established state-of-art suffix array libraries fetched are libsais and libdivsufsort. These are pinned to exact commits in `external/`
| library | pin | note |
|---|---|---|
| libdivsufsort | `5f60d6f0` (master head) | no release since 2.0.1 in 2010 |
| libsais | `1aae6344` (tag v2.9.1) | a heavily optimized SA-IS implementation: best performance by far |

Both are built strictly single-threaded: `USE_OPENMP=OFF` and `LIBSAIS_USE_OPENMP=OFF`


## User Documentation
### Executable Binaries
There are 5 relevant executable CLI tools (in `build/<preset>/tools/`): `text_stats`, `sa_build`, `sa_dump`, `sa_diff`, `sa_verify`. All have `--help` flags that specify options

- `text_stats`: Report length, alphabet size, byte range, order-0 entropy, and the frequency distribution of characters. Importantly, checks if input text contains `0x00`, which is the value of the sentinel that SA-IS and Skew implementations reserve.
```
usage: text_stats [options] <file>

options:
  --prefix=N        inspect only the first N bytes (suffixes K/M/G are
                    binary: 1M = 1048576); 0 or absent means whole file
  --hist            print the full histogram of bytes that occur
  --json            emit machine-readable output instead of a report
  --require-nul-free  exit 1 if the text contains a 0x00 byte
  -h, --help        show this message
```

- `sa_build`: construct and (optionally) store suffix array from input text. `--algo` flag specifies algorithm used: `naive` (brute force, requires `--force` flag for inputs larger than 2^20 bytes), `sais-naive`, `sais-opt`, `skew-naive`, `skew-opt`, `divsufsort`, or
`libsais`. `--verify` independently checks the result before writing it;
`--profile` prints the stage breakdown on a `-prof` build. See `.sa32` format section for output file details
```
usage: sa_build [options] <text>

options:
  --algo=NAME     naive | sais-naive | sais-opt | skew-naive |
                  skew-opt | divsufsort | libsais   (default naive)
  --out=FILE      write the suffix array to FILE (.sa32)
  --prefix=N      build from the first N bytes only (1M = 1048576)
  --verify        independently check the result before writing it
  --profile       print the stage breakdown (needs a -prof build)
  --force         let 'naive' run on more than 2^20 bytes
  -h, --help      show this message

algorithms:
  naive        std::sort over suffix positions; the reference answer
  sais-naive   this project's SA-IS, unoptimized reference
  sais-opt     this project's SA-IS, the version being optimized
  skew-naive   this project's skew, unoptimized reference
  skew-opt     this project's skew, the version being optimized
  divsufsort   libdivsufsort, single-threaded
  libsais      libsais, single-threaded
```

- `sa_dump`: print out the contents of an output `.sa32` suffix array file. `--text=` flag will print out the corresponding suffixes
```
usage: sa_dump [options] <file.sa32>

options:
  --text=FILE     show the suffix at each entry, read from FILE
  --context=K     bytes of each suffix to show (default 32)
  --range=A:B     show entries [A,B) instead of starting at 0
  --limit=N       stop after N entries (default 40, 0 means no limit)
  --header-only   print the header and nothing else
  --no-verify     skip re-hashing the entry array on open
  -h, --help      show this message
```

- `sa_diff`: compare two different `.sa32` files. 
```
usage: sa_diff [options] <a.sa32> <b.sa32>

options:
  --text=FILE        show the suffixes involved in each mismatch
  --context=K        bytes of each suffix to show (default 32)
  --max-report=N     mismatches to print (default 5, 0 means all)
  --no-verify        skip re-hashing the entry arrays on open
  -h, --help         show this message

exit status: 0 identical, 1 differ, 2 error
```
- `sa_verify`: run independent suffix verifier to check validity of `.sa32` file against the true suffix array for input text
```
usage: sa_verify [options] <text> <file.sa32>

options:
  --prefix=N        check against the first N bytes of the text only
  --context=K       bytes of suffix to show on failure (default 48)
  --no-verify-hash  skip the .sa32 entry hash check on open
  --skip-text-hash  do not require the file's recorded text to match
  -h, --help        show this message

exit status: 0 valid, 1 invalid, 2 error
```

### `.sa32` file format
The output file format of `sa_build` consists of a 32-byte header followed by the suffix array entries:
| offset (bytes)| size (bytes) | field |
|---|---|---|
| 0 | 4 | magic `"SAIS"` |
| 4 | 2 | format version |
| 6 | 1 | index width in bytes (4; 8 reserved) |
| 7 | 1 | flags (reserved, must be zero) |
| 8 | 8 | `n`, the number of entries |
| 16 | 8 | hash of the entry array |
| 24 | 8 | hash of the text the array was built from |
| 32 | 4·n | the entries, little-endian |

- The hash values of both the suffix array and input text serve as quick checks that 1) different suffix array outputs for the same input text match 2) comparison of different `.sa32` files is meaningful only if the input text is the same
- The suffix array is 8 byte aligned so a reader memory-maps the file and uses the entries in place

### Benchmarking

`scripts/bench.sh` should be used for measuring and recording timings (NOTE: utilizes embedded Python scripts)
```sh
usage: scripts/bench.sh [options] [text...]

options:
  --preset=NAME    build directory to measure, under build/ (default clang-opt)
  --algos=LIST     comma-separated algorithms
                   (default sais-naive,sais-opt,libsais)
  --rounds=N       timed rounds after the discarded warm-up (default 3)
  --prefix=N       measure only the first N bytes of each text
  --csv=FILE       append results as CSV (text,algo,best_s,median_s,spread_pct,rss_kb)
  --no-verify      skip the agreement check between algorithms
  --force          measure even if the build looks unsuitable
  -h, --help       show this message

With no text arguments, every rung of the ladder present under
  data/corpus/
is measured, smallest first.

Reported per algorithm: best and median of N timed rounds, the spread between
them, and peak RSS.
```

The script refuses to measure a build that cannot give meaningful timings: Debug,
`SAC_PROFILE`, `SAC_ASSERTS` (unless `--force`) and warns when a laptop is on battery (clock speed may be reduced).

Example printout:
```
=== dna.50MB ===
  outputs agree
  algo              best    median   spread   peak RSS   vs ref
  sais-naive      6.210s    6.223s     0.5%   421 MiB    1.00x
  sais-opt        5.637s    5.670s     1.4%   421 MiB    0.91x
  divsufsort      3.706s    3.744s     1.5%   253 MiB    0.60x
  libsais         1.692s    1.709s     1.9%   253 MiB    0.27x
```

## Developer Documentation
### Unit Tests
There are five suites of tests for the project under the `tests/` folder. These are linked with ctest: run `ctest --preset <preset>`. Testing takes less than 5 seconds. Tests require `dna.1MB`, `dna.5MB` and `english.1MB` fetched.

- `sa_format_test.sh`: testing suite for brute force suffix array construction algorithm, .sa32 format, sa_dump, sa_diff. Error case tests: incorrect suffix arrays/hashes, missing files, etc.
- `sa_baseline_tesh.sh`: tests all SA implementations on short hand picked text and against brute force algorithm on 256 KB of corpus text. In addition checks if libsais and libdivsufsort libraries were built single threaded
- `verify_test.sh`: checks the sa_verify CLI tool for correct exit codes, behavior with missing files, hashes etc.
- `verify_exhaustive`: checks the suffix array verification algorithm with an exhaustive set of input strings (all permutations of short length and small alphabet strings, random strings, and repeated string patterns). Uses the brute force algorithm output as the reference
- `sa_exhaustive`: exhaustively checks SAIS and Skew implementations across a set of synthetically generated input strings. Exhaustive: every string over alphabets of size 2, 3 and 4, up to lengths that keep the run under a few seconds, against brute force. Structured: the shapes that test the recursive depth of the algorithms: runs of one character, periodicity, Fibonacci and Thue-Morse words, sawtooths. Random: longer strings over several alphabet sizes.

### Independent Suffix Array Verifier
`verify/sa_verify.*` checks whether or not a given suffix array is the true suffix array for an input text. This verifier algorithm is not
dependent on any reference suffix array construction implementation. The algorithm runs in two linear passes (O(n) time) and required 4n bytes of scratch space.
1. First Pass: Check that suffix array is valid permutation of [0,..,n-1]. Done by constructing an inverse suffix array (ensuring no repeats or out of bounds indices)
1. Second Pass: Check lexicographic order of entries in the suffix array. For each pair of adjacent lexicographic suffixes a=SA[i] and b=SA[i+1]: verify that text[a] < text[b] OR if text[a] == text[b], verify that ISA[a+1] < ISA[b+1] (ISA[n] = -1 edge case)

The above argument is correct by induction.

NOTE: ISA[SA[i]] = i is a random memory access: cache misses will slow down performance
Code is not optimized to prefetch future memory addresses into caches.
Thus, this verifier takes slightly longer to run than libsais as a whole

### `src/common/` files
- `alphabet.*`: utility struct and functions for `text_stats` input text statistics: histograms, frequencies, etc
- `cli.*`: functions for CLI tools handling input sizes (KB, MB, GB) as arguments
- `hash.*`: hashing function for input text and created suffix arrays
- `mapped_file.*`: class for reading in files into memory (read only), uses `fnctl.h`, `fstat()`, `mmap(MAP_POPULATE)` to preload all pages. Data returned through `uint_8*` pointer
- `sa_bruteforce.*`: bruteforce implementation using `std::sort` with custom comparator
- `sa_io.*`: wrapper class for mapping `.sa32` (considering the 32 byte header), contains the `Index` typedef (`int32_t`) used by all SA implementations for suffix array indices
- `sa_profile.*`: Stage timing for this project's suffix array constructions: the two SA-IS implementations and the two skew ones. Compiled in only when `SAC_PROFILE` is defined (`cmake --preset clang-prof`).

All implementations of SA-IS and Skew algorithms use interal `0x00` characters to represent the sentinel and padding. Thus, the input text can not contain this character.

### SA-IS implementation
The implementations are `src/sais` is thoroughly commented. Notably, the naive version creates a separate type array to store the S-type and L-type suffixes. Optimizations focus on eliminating the type array and prefetching the random memory access reads through `__builtin_prefetch`

`sais-naive` profiling: `./build/clang-prof/tools/sa_build --algo=sais-naive ./data/corpus/english.50MB --profile`
```
stage                   seconds     share     calls
text copy                 0.002      0.0%         1
classify types            0.198      3.2%        11
char counts               0.037      0.6%        11
bucket arrays             0.018      0.3%        66
stage1 seed LMS           0.227      3.6%        11
induce1 L pass            0.561      8.9%        11
induce1 S pass            0.886     14.1%        11
compact LMS               0.448      7.1%        11
naming + compare          1.032     16.4%        11
squeeze names             0.091      1.4%        11
direct inverse            0.000      0.0%         1
LMS map back              0.446      7.1%        11
stage3 seed LMS           0.244      3.9%        11
induce2 L pass            0.941     15.0%        11
induce2 S pass            1.041     16.6%        11
fill clears               0.018      0.3%        33
strip sentinel            0.014      0.2%         1
accounted                 6.204     98.7%
construction wall         6.283
```

`sais-opt` profiling: `./build/clang-prof/tools/sa_build --algo=sais-opt ./data/corpus/english.50MB --profile`
```
stage                   seconds     share     calls
text copy                 0.003      0.1%         1
classify types            0.242      6.3%        11
bucket arrays             0.016      0.4%        66
stage1 seed LMS           0.209      5.4%        11
induce1 L pass            0.349      9.0%        11
induce1 S pass            0.375      9.7%        11
compact LMS               0.052      1.4%        11
LMS lengths               0.202      5.2%        11
naming + compare          0.663     17.1%        11
squeeze names             0.093      2.4%        11
direct inverse            0.000      0.0%         1
LMS map back              0.365      9.4%        11
stage3 seed LMS           0.245      6.3%        11
induce2 L pass            0.444     11.5%        11
induce2 S pass            0.499     12.9%        11
fill clears               0.020      0.5%        33
strip sentinel            0.014      0.4%         1
accounted                 3.793     98.0%
construction wall         3.870
```

### Skew Algorithm
The implementations are `src/sais` is thoroughly commented. A key difference from the `sais-naive` is that `skew-naive` does not use a template function for top level (`uint8_t`) alphabet and the lower recursion layer `Index` alphabet. Thus, the naive verion first has to copy the input text to a 32-bit representation. The template function is reintroduced in the optimized version. The optimized version improves random memory access through software prefetching in the radix sorting, type12 triple naming, and merging phases as wells as modifying the order of iteration of items within the radix scattering phases.

`skew-naive` profiling: `./build/clang-prof/tools/sa_build --algo=skew-naive ./data/corpus/english.50MB --profile`
```
stage                   seconds     share     calls
skew text copy            0.018      0.1%         1
skew collect sample       0.086      0.4%        11
skew triple pass 3        1.714      8.7%        11
skew triple pass 2        3.149     16.0%        11
skew triple pass 1        3.455     17.5%        11
skew naming               2.358     12.0%        11
skew sample ranks         0.864      4.4%        11
skew mod0 collect         0.314      1.6%        11
skew mod0 radix           1.861      9.4%        11
skew merge                5.402     27.4%        11
accounted                19.222     97.6%
construction wall        19.703
```
`skew-opt` profiling: `./build/clang-prof/tools/sa_build --algo=skew-opt ./data/corpus/english.50MB --profile`
```
stage                   seconds     share     calls
skew text copy            0.003      0.0%         1
skew collect sample       0.083      0.7%        11
skew triple pass 3        1.669     13.3%        11
skew triple pass 2        1.972     15.7%        11
skew triple pass 1        2.027     16.1%        11
skew naming               1.663     13.2%        11
skew sample ranks         0.832      6.6%        11
skew mod0 radix           1.127      9.0%        11
skew merge                2.762     22.0%        11
accounted                12.138     96.6%
construction wall        12.565
```

### Extending the codebase
The structure of the project is well-suited for the addition of new suffix array algorithms or implementations. New header and source files should be created and added to the respective `CMakeLists.txt`. Afterwards, the `sa_build` sources need to modified to include additional options for the `--algo` flag that will call the new functions. `bench.sh` should also be modified to include the new algorithm option.

## Benchmark Results
The following benchmarked times are for `english.*MB` texts on a laptop with an Intel i7-1165G7 CPU and 8 GB DDR4 RAM using the `clang-opt` preset. Times are in seconds

| text | brute force | sais-naive | sais-opt | skew-naive | skew-opt | libdivsufsort | libsais
|---|---|---|---|---|---|---|---|
|`english.1MB`|0.161|0.038|0.038|0.087|0.076|0.035|0.018|
|`english.5MB`|1.515|0.278|0.233|1.037|0.604|0.224|0.102|
|`english.10MB`|3.103|0.791|0.527|2.765|1.625|0.523|0.237|
|`english.50MB`|27.099|6.267|3.844|19.617|12.60|3.504|1.852|
|`english.100MB`|63.375|14.102|8.490|43.582|27.848|7.514|4.055|
|`english.200MB`|231.63|31.476|18.214|97.002|60.600|16.151|8.64|


## AI Usage
Claude Code was used to build the utility components of the project. This included the reading of input text files into memory, the hash function, the `.sa32` file format, the command lines tools with robust user argument handling, CMake file configurations, bash scripts for downloading datasets, benchmarking, and unit testing. Working implementations of the naive implementation of the skew and sa-is were written by hand. The stage profiling code was injected into the implementations with the help of Claude. Software prefetching modification and tuning was done by hand. For removal of the type array in the SA-IS implementation, Claude was used for debugging as well as for explaining the logic behind the validity of modifications, such as the spurious writes during L pass induce phases.