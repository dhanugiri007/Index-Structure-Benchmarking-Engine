# 📊 Index Structure Benchmarking Engine

A from-scratch **C++ benchmarking suite** that implements three classic indexing data structures — a **B-Tree**, a **Hash Index**, and an **R-Tree** — and measures their insert/search performance across dataset sizes ranging from 1,000 to 1,000,000 records.

No `std::map`, no `std::unordered_map`, no third-party spatial library. Every structure here is hand-built from the ground up so the benchmark reflects the real algorithmic trade-offs of each design, not a wrapper around the STL.

---

## Why this exists

Database engines pick different index types for different access patterns — a B-Tree for ordered/range queries, a hash table for O(1) exact-match lookups, an R-Tree for spatial/2D queries. This project answers a concrete question with data instead of intuition:

> **How do these three structures actually compare, in the same process, on the same hardware, as data scales by three orders of magnitude?**

---

## Data structures implemented

| Structure | File | Backing scheme | Key idea |
|---|---|---|---|
| **B-Tree** | `include/btree.h` | Multi-way search tree, configurable minimum degree (`t = 64` by default) | Keeps keys sorted; splits full nodes on insert so height stays `O(log n)` even with wide branching |
| **Hash Index** | `include/hash_index.h` | Separate chaining (`std::vector<std::list<Entry>>`) | Dynamic rehashing once load factor exceeds `0.75`, doubling bucket count each time |
| **R-Tree** | `include/rtree.h` | Bounding-rectangle tree, `MAX_ENTRIES = 8` per node | Guttman-style linear split + least-enlargement subtree selection for 2D point/rectangle data |

All three are implemented as **header-only C++ templates**, so they're generic over key/value types and drop-in reusable outside this benchmark.

### How each structure works

<table>
<tr><td width="33%" valign="top">

**B-Tree** — insert-with-split

Keys stay sorted inside each node. Once a node overflows past `2t - 1` keys, it splits in half and pushes its median key up to the parent, keeping the tree balanced from the root down.

![B-Tree insertion animation](assets/btree_algorithm.gif)

</td><td width="33%" valign="top">

**Hash Index** — chaining + rehash

Each key is hashed to a bucket (`key % bucketCount`) and appended to that bucket's chain. Once the load factor passes `0.75`, every entry is rehashed into a doubled bucket array.

![Hash Index insertion animation](assets/hashindex_algorithm.gif)

</td><td width="33%" valign="top">

**R-Tree** — bounding-box growth & split

Each point is routed into the child whose bounding rectangle needs the *least enlargement*. Once a node exceeds `MAX_ENTRIES`, it splits via Guttman's linear-split into two new bounding groups.

![R-Tree insertion animation](assets/rtree_algorithm.gif)

</td></tr>
</table>

*(These are simplified visualizations — smaller branching factors than the real code, `t = 2` / `MAX_ENTRIES = 3` — so the splitting behavior is easy to follow frame by frame. The actual `include/` headers use `t = 64` / `MAX_ENTRIES = 8` for production-scale performance.)*

### Complexity at a glance

| Operation | B-Tree | Hash Index | R-Tree |
|---|---|---|---|
| Insert (avg) | `O(log n)` | `O(1)` amortized | `O(log n)` (branching factor–dependent) |
| Exact search | `O(log n)` | `O(1)` avg, `O(n)` worst-case (collisions) | `O(log n)` avg, degrades with overlapping rectangles |
| Ordered range query | Native | Not supported | Supported via rectangle intersection, not linear order |
| Spatial (2D) query | Not supported | Not supported | Native |

---

## Project structure

```
Index-Structure-Benchmarking-Engine/
├── include/
│   ├── btree.h          # Template B-Tree (search / insert)
│   ├── hash_index.h      # Template hash table with chaining + rehashing
│   └── rtree.h            # Template R-Tree (point insert / exact search)
├── src/
│   ├── benchmark.cpp             # Benchmark driver — generates data, times, reports
│   └── benchmark_results.csv     # Latest benchmark run output (auto-generated)
├── assets/
│   ├── btree_algorithm.gif
│   ├── hashindex_algorithm.gif
│   └── rtree_algorithm.gif
└── README.md
```

---

## How the benchmark works

`src/benchmark.cpp` runs each structure through the same workload for four dataset sizes: **1K, 10K, 1 Lakh (100K), and 10 Lakh (1M)** records.

**Workload per structure, per dataset size:**
1. Generate `n` records with unique shuffled integer IDs and random `(x, y)` coordinates in `[0, 1,000,000)`.
2. **Insert** all `n` records from scratch and time it.
3. Sample 1,000 existing records at random as **search keys**.
4. Run all 1,000 lookups and time it.
5. Write results to `benchmark_results.csv` and print a formatted table to stdout.

### Timing methodology (the part that actually makes the numbers trustworthy)

A single insert or search on a small dataset can complete faster than the system clock's tick resolution — on some Windows/MinGW toolchains, `std::chrono` clocks only tick every few milliseconds, which would report a fast real operation as `0.000ms`. This project handles that with a **repeat-until-stable timing harness** (`timeRepeated`):

- The timed operation is repeated until **at least 30ms of total wall time** has accumulated (and at least 3 reps), then the result is the **average per repetition**.
- For large datasets (≥100,000 records), a single rep is already well above clock resolution, so the rep count is naturally capped low — this keeps total benchmark runtime reasonable while keeping small-N results accurate.
- Every structure is **rebuilt from scratch each repetition** rather than reused, so insert timings aren't polluted by a warm cache or an already-shaped tree from the previous rep.
- A `volatile` sink variable accumulates every search result so the compiler can't prove the search loop has no observable effect and optimize it away entirely.

This is the same class of technique (`repeat until threshold`) used by micro-benchmark libraries like Google Benchmark, hand-rolled for this project.

---

## Building & running

No external dependencies — just a C++17 compiler.

```bash
# From the project root
g++ -O2 -std=c++17 src/benchmark.cpp -o benchmark
./benchmark
```

> ⚠️ Build with optimizations on (`-O2` or higher). At `-O0`, the tree/hash overhead dominates and the numbers won't reflect realistic performance.

Running it prints a live table per dataset size and writes the full results to `src/benchmark_results.csv`.

---

## Results (latest run)

| Dataset Size | B-Tree Insert | Hash Insert | R-Tree Insert | B-Tree Search | Hash Search | R-Tree Search |
| ------------ | ------------: | ----------: | ------------: | ------------: | -----------: | ------------: |
| 1K           |         0.880 |       1.056 |         3.769 |         0.344 |        0.051 |         0.331 |
| 10K          |         7.853 |       7.875 |        50.383 |         0.631 |        0.025 |         0.760 |
| 100K         |        86.672 |     118.536 |       799.319 |         0.727 |        0.078 |         3.969 |
| 1M           |      1983.497 |    1944.678 |     12833.876 |         2.116 |        0.106 |        28.681 |

*(All times in milliseconds. Insert = time to build the full structure from empty; Search = time for 1,000 random lookups. Re-run `./benchmark` on your own machine — these numbers are hardware-dependent.)*

### Reading the results

- **Hash Index wins on search at every scale** — lookup time for 1,000 keys stays under 0.11ms all the way from 1K to 1M records, the flat signature of O(1) average-case hashing. It stays at least 6.5x faster than B-Tree search and the gap widens with N (270x faster than R-Tree search at 1M).
- **B-Tree is the fastest insert at three of the four sizes** — it beats Hash Index at 1K, 10K, and 100K records. Only at 1M does Hash Index edge ahead, and only by about 2% (1944.678ms vs 1983.497ms) — close enough to call it a tie at that scale rather than a clear win. The B-Tree's advantage below 1M is that it does less overhead per insert than the hash index's chaining + periodic rehash pattern, while still keeping keys sorted — a property Hash Index doesn't have at all.
- **R-Tree is the most expensive structure to build and query, at every size tested** — insert time is consistently 4-9x slower than B-Tree, with the gap not shrinking as N grows (9.2x slower at 100K, 6.5x slower at 1M). Search degrades the worst of the three: R-Tree search is roughly on par with B-Tree at 1K records (0.331ms vs 0.344ms) but 13.6x slower than B-Tree by 1M records (28.681ms vs 2.116ms). This is the expected cost of 2D bounding-box maintenance — choosing a subtree requires area/enlargement comparisons rather than a single key comparison, and overlapping bounding rectangles mean a search may have to descend multiple branches instead of one.
- **B-Tree search itself is not perfectly flat** — it grows from 0.344ms (1K) to 2.116ms (1M), a larger increase than pure `O(log n)` would suggest on its own, most likely reflecting cache-locality effects as the tree no longer fits comfortably in cache at large N.

---

## Design notes & trade-offs

- **Header-only templates**: every structure is templated on key/value type (and R-Tree on branching factor), so they can be dropped into another project without a build system change.
- **B-Tree stores values alongside keys at every level** (not just leaves), trading a bit of memory for simpler split logic.
- **Hash Index uses chaining, not open addressing** — simpler to reason about and rehash safely, at the cost of extra pointer indirection per bucket.
- **R-Tree uses point-as-degenerate-rectangle** (`minX == maxX`, `minY == maxY`) so the same `Rect` machinery handles both point and range data without a separate code path.

## Potential extensions

- Add **range query** benchmarks for the B-Tree and **spatial range/kNN queries** for the R-Tree (currently only exact-match point search is benchmarked).
- Add a **delete** benchmark — all three structures currently only support insert/search.
- Parameter sweep on `MIN_DEGREE` (B-Tree) and `MAX_ENTRIES` (R-Tree) to show how branching factor affects the curves.
- Plot `benchmark_results.csv` (e.g. with matplotlib or a spreadsheet) for a visual insert/search-time-vs-N chart instead of the raw table.

