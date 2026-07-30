#ifndef HASH_INDEX_H
#define HASH_INDEX_H

#include <vector>
#include <list>
#include <cstddef>
#include <functional>

// A simple hash index built with separate chaining and dynamic rehashing,
// so we're not just calling std::unordered_map under the hood.
template <typename K, typename V, typename Hash = std::hash<K>>
class HashIndex {
private:
    struct Entry {
        K key;
        V value;
    };

    std::vector<std::list<Entry>> buckets;
    size_t bucketCount;
    size_t entryCount = 0;
    Hash hasher;
    static constexpr double MAX_LOAD_FACTOR = 0.75;

    size_t bucketFor(const K& key, size_t nBuckets) const {
        return hasher(key) % nBuckets;
    }

    void rehash(size_t newBucketCount) {
        std::vector<std::list<Entry>> newBuckets(newBucketCount);
        for (auto& bucket : buckets) {
            for (auto& e : bucket) {
                size_t idx = hasher(e.key) % newBucketCount;
                newBuckets[idx].push_back(e);
            }
        }
        buckets.swap(newBuckets);
        bucketCount = newBucketCount;
    }

public:
    explicit HashIndex(size_t initialBuckets = 16)
        : buckets(initialBuckets), bucketCount(initialBuckets) {}

    void insert(const K& key, const V& value) {
        if ((double)(entryCount + 1) / bucketCount > MAX_LOAD_FACTOR) {
            rehash(bucketCount * 2);
        }
        size_t idx = bucketFor(key, bucketCount);
        buckets[idx].push_back(Entry{key, value});
        entryCount++;
    }

    bool search(const K& key, V& outValue) const {
        size_t idx = bucketFor(key, bucketCount);
        for (const auto& e : buckets[idx]) {
            if (e.key == key) {
                outValue = e.value;
                return true;
            }
        }
        return false;
    }

    size_t size() const { return entryCount; }
};

#endif // HASH_INDEX_H
