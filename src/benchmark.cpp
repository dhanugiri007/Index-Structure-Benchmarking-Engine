#include <iostream>
#include <iomanip>
#include <fstream>
#include <vector>
#include <random>
#include <algorithm>
#include <chrono>
#include <string>

#include "../include/btree.h"
#include "../include/hash_index.h"
#include "../include/rtree.h"

using Clock = std::chrono::steady_clock;

// Some clocks (notably high_resolution_clock on certain Windows/MinGW
// toolchains) only tick every ~1-15ms. A single fast operation can then
// start and finish within the same tick, reporting an elapsed time of
// exactly 0.000ms even though real work happened. To get a reading that's
// accurate regardless of clock resolution, we repeat the timed operation
// until enough *total* time has accumulated, then report the average per
// repetition. minTotalMs / minReps give both a time floor and a rep floor.
template <typename Fn>
double timeRepeated(Fn&& op, double minTotalMs = 30.0, int minReps = 3, int maxReps = 200) {
    int reps = 0;
    double totalMs = 0.0;
    while (reps < maxReps && (totalMs < minTotalMs || reps < minReps)) {
        auto t0 = Clock::now();
        op();
        auto t1 = Clock::now();
        totalMs += std::chrono::duration<double, std::milli>(t1 - t0).count();
        reps++;
    }
    return totalMs / reps;
}

struct Record {
    int id;
    double x, y; // used as the spatial key for the R-tree
};

// Generates `n` records with unique random ids and random (x, y) coordinates.
std::vector<Record> generateDataset(int n, unsigned seed) {
    std::vector<Record> data;
    data.reserve(n);

    std::vector<int> ids(n);
    for (int i = 0; i < n; i++) ids[i] = i + 1; // unique ids
    std::mt19937 rng(seed);
    std::shuffle(ids.begin(), ids.end(), rng);

    std::uniform_real_distribution<double> coord(0.0, 1000000.0);
    for (int i = 0; i < n; i++) {
        data.push_back(Record{ids[i], coord(rng), coord(rng)});
    }
    return data;
}

// Picks `k` random existing records to use as search keys.
std::vector<Record> sampleSearchKeys(const std::vector<Record>& data, int k, unsigned seed) {
    std::vector<Record> pool = data;
    std::mt19937 rng(seed);
    std::shuffle(pool.begin(), pool.end(), rng);
    if ((int)pool.size() > k) pool.resize(k);
    return pool;
}

struct TimingResult {
    double btreeInsertMs, hashInsertMs, rtreeInsertMs;
    double btreeSearchMs, hashSearchMs, rtreeSearchMs;
};

TimingResult runBenchmark(int n, int searchCount) {
    std::vector<Record> data = generateDataset(n, 12345 + n);
    std::vector<Record> searchKeys = sampleSearchKeys(data, searchCount, 999 + n);

    TimingResult result{};

    // volatile sink forces the compiler to actually keep every search's
    // result instead of proving the loop has no observable effect and
    // deleting it under optimization.
    volatile long long sink = 0;

    // For big N a single insert pass already takes well over the clock's
    // tick, so one rep is enough; for small N we rebuild the structure
    // from scratch repeatedly (timeRepeated's minReps/minTotalMs) so the
    // measurement isn't lost in clock-resolution noise. Rebuilding fresh
    // each rep is intentional -- it keeps every rep's insert cost
    // comparable (no warm caches / different tree shape from prior reps).

    // ---------- B-Tree ----------
    {
        result.btreeInsertMs = timeRepeated([&]() {
            BTree<int, int> tree;
            for (const auto& r : data) tree.insert(r.id, r.id);
        });

        BTree<int, int> tree;
        for (const auto& r : data) tree.insert(r.id, r.id);
        int dummy = 0;
        result.btreeSearchMs = timeRepeated([&]() {
            for (const auto& r : searchKeys) {
                tree.search(r.id, dummy);
                sink += dummy;
            }
        });
    }

    // ---------- Hash Index ----------
    {
        result.hashInsertMs = timeRepeated([&]() {
            HashIndex<int, int> hash(16);
            for (const auto& r : data) hash.insert(r.id, r.id);
        });

        HashIndex<int, int> hash(16);
        for (const auto& r : data) hash.insert(r.id, r.id);
        int dummy = 0;
        result.hashSearchMs = timeRepeated([&]() {
            for (const auto& r : searchKeys) {
                hash.search(r.id, dummy);
                sink += dummy;
            }
        });
    }

    // ---------- R-Tree ----------
    {
        // R-Tree builds are the slowest, so cap reps lower for large N
        // to keep total run time reasonable.
        int maxReps = (n >= 100000) ? 3 : 50;
        result.rtreeInsertMs = timeRepeated([&]() {
            RTree<int> rtree;
            for (const auto& r : data) rtree.insert(r.x, r.y, r.id);
        }, 30.0, 2, maxReps);

        RTree<int> rtree;
        for (const auto& r : data) rtree.insert(r.x, r.y, r.id);
        int dummy = 0;
        result.rtreeSearchMs = timeRepeated([&]() {
            for (const auto& r : searchKeys) {
                rtree.search(r.x, r.y, dummy);
                sink += dummy;
            }
        });
    }

    return result;
}

void printRow(std::ostream& out, const std::string& label, double a, double b, double c) {
    out << std::left << std::setw(14) << label
        << std::right << std::setw(14) << std::fixed << std::setprecision(3) << a
        << std::setw(14) << b
        << std::setw(14) << c << "\n";
}

int main() {
    std::vector<std::pair<std::string, int>> sizes = {
        {"1 Thousand", 1000},
        {"10 Thousand", 10000},
        {"1 Lakh", 100000},
        {"10 Lakh", 1000000}
    };

    const int searchCount = 1000; // number of lookups timed per structure per dataset

    std::ofstream csv("benchmark_results.csv");
    csv << "DatasetSize,Structure,InsertTimeMs,SearchTimeMs(for " << searchCount << " lookups)\n";

    for (const auto& sz : sizes) {
        int n = sz.second;
        std::cout << "\n================================================\n";
        std::cout << "Dataset size: " << sz.first << " (" << n << " records)\n";
        std::cout << "================================================\n";

        TimingResult r = runBenchmark(n, searchCount);

        std::cout << std::left << std::setw(14) << "Metric"
                  << std::right << std::setw(14) << "B-Tree"
                  << std::setw(14) << "HashIndex"
                  << std::setw(14) << "R-Tree" << "\n";
        printRow(std::cout, "Insert (ms)", r.btreeInsertMs, r.hashInsertMs, r.rtreeInsertMs);
        printRow(std::cout, "Search (ms)", r.btreeSearchMs, r.hashSearchMs, r.rtreeSearchMs);

        csv << n << ",BTree," << r.btreeInsertMs << "," << r.btreeSearchMs << "\n";
        csv << n << ",HashIndex," << r.hashInsertMs << "," << r.hashSearchMs << "\n";
        csv << n << ",RTree," << r.rtreeInsertMs << "," << r.rtreeSearchMs << "\n";
    }

    csv.close();
    std::cout << "\nResults written to benchmark_results.csv\n";
    return 0;
}
