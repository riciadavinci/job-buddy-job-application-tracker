#include <gtest/gtest.h>

#include <memory>
#include <thread>
#include <string>
#include <atomic>
#include <barrier>
#include <array>
#include <vector>
#include <thread_safe_cache/thread_safe_cache.hpp>

namespace jobbuddy::testing {

class ThreadSafeCacheTest : public ::testing::Test {
protected:
    void SetUp() {
        cache = std::make_unique<thread_safe_cache<int, uint64_t>>();
    }
    
    std::unique_ptr<thread_safe_cache<int, uint64_t>> cache;
};

// === Core CRUD & Lookup Tests === //

TEST_F(ThreadSafeCacheTest, PushNewItemReturnsTrueAndStoresValue) {
    auto push_res = cache->push(1, uint64_t{45});
    EXPECT_TRUE(push_res);

    auto get_res = cache->get(1);
    EXPECT_TRUE(get_res.has_value());
    EXPECT_EQ(get_res.value(), uint64_t{45});
}

TEST_F(ThreadSafeCacheTest, PushDuplicateKeyUpdatesValue) {
    auto push_res_1 = cache->push(5, uint64_t{19});
    ASSERT_TRUE(push_res_1);
    auto get_res_1 = cache->get(5);
    ASSERT_TRUE(get_res_1.has_value());
    ASSERT_EQ(get_res_1.value(), uint64_t{19});

    auto push_res_2 = cache->push(5, uint64_t{50});
    EXPECT_FALSE(push_res_2);

    auto get_res_2 = cache->get(5);
    EXPECT_TRUE(get_res_2.has_value());
    EXPECT_EQ(get_res_2.value(), uint64_t{50});
}

TEST_F(ThreadSafeCacheTest, GetExistingKeyReturnsValue) {
    [[maybe_unused]] const auto inserted = cache->push(9, uint64_t{100});
    const auto val = cache->get(9);
    ASSERT_TRUE(val.has_value());
    EXPECT_EQ(val.value(), uint64_t{100});
}

TEST_F(ThreadSafeCacheTest, GetMissingKeyReturnNullopt) {
    // No value exists for key `int {5}`; 
    const auto val = cache->get(5);
    EXPECT_FALSE(val.has_value());
    EXPECT_EQ(val, std::nullopt);
}

TEST_F(ThreadSafeCacheTest, RemoveExistingKeyReturnsTrueAndDeletesItem) {
    const auto inserted = cache->push(99, uint64_t{1000});
    ASSERT_TRUE(inserted);
    const auto val = cache->get(99);
    ASSERT_TRUE(val.has_value());
    ASSERT_EQ(val.value(), uint64_t{1000});

    const auto removed = cache->remove(99);
    EXPECT_TRUE(removed);
    EXPECT_EQ(cache->get(99), std::nullopt);
}

TEST_F(ThreadSafeCacheTest, RemoveMissingKeyReturnsFalse) {
    // No value exists for key `int {10}`
    const auto removed = cache->remove(10);
    EXPECT_FALSE(removed);
}



// === Predicate `find()` Tests === //

struct TestItem {
    int id;
    std::string name;
    uint64_t timestamp;

    bool operator==(const TestItem& other) const {
        return (id == other.id) &&
               (name == other.name) &&
               (timestamp == other.timestamp);
    }
};


class ThreadSafeCachePredicateTest : public ::testing::Test {
protected:
    void SetUp() {
        cache = std::make_unique<thread_safe_cache<int, TestItem>>();
        ASSERT_TRUE(cache->push(1, {1, "One", 10000}));
        ASSERT_TRUE(cache->push(2, {2, "Two", 10005}));
        ASSERT_TRUE(cache->push(3, {3, "Three", 10010}));
    }

    std::unique_ptr<thread_safe_cache<int, TestItem>> cache;
};


TEST_F(ThreadSafeCachePredicateTest, FindMatchingItemReturnsFirstMatch) {
    const auto item = cache->find([](const TestItem& item){
        return item.name == "Two";
    });
    EXPECT_TRUE(item.has_value());
    EXPECT_EQ(item.value().id, int{2});
    EXPECT_EQ(item.value().name, "Two");
    EXPECT_EQ(item.value().timestamp, uint64_t{10005});
}

TEST_F(ThreadSafeCachePredicateTest, FindNoMatchReturnsNullopt) {
    // No item in cache with timestap == 10020;
    const auto item = cache->find([](const TestItem& item){
        return item.timestamp == uint64_t{10020};
    });
    EXPECT_FALSE(item.has_value());
    EXPECT_EQ(item, std::nullopt);
}

TEST_F(ThreadSafeCachePredicateTest, FindNoMatchInEmptyCacheReturnsNullopt) {
    // Creating new empty cache
    const auto empty_cache = thread_safe_cache<int, TestItem>();
    const auto item = empty_cache.find([](const TestItem& item){
        return item.name == "Five";
    });
    EXPECT_FALSE(item.has_value());
    EXPECT_EQ(item, std::nullopt);
}

TEST_F(ThreadSafeCachePredicateTest, FindSUpportsStatefulAndCapturingLambdas) {
    const std::string target_name = "Three";
    uint64_t min_timestamp = 10005;
    int visited_count = 0;

    // Capturing value + reference + mutable state
    const auto match = cache->find(
        [&target_name, min_timestamp, &visited_count](const TestItem& item) mutable {
            ++visited_count;
            return (item.name == target_name) && (item.timestamp >= min_timestamp);
        });
    
    EXPECT_GT(visited_count, 0);
    EXPECT_LE(visited_count, 3);
    ASSERT_TRUE(match.has_value());
    EXPECT_EQ(match.value().id, 3);
    EXPECT_EQ(match.value().name, "Three");
    EXPECT_EQ(match.value().timestamp, uint64_t{10010});
}

TEST_F(ThreadSafeCachePredicateTest, FindDoesNotMutateCache) {
    [[maybe_unused]] const auto found = cache->find([](const TestItem& item){
        return item.id == 2;
    });

    const auto item1 = cache->get(1);
    ASSERT_TRUE(item1.has_value());
    EXPECT_EQ(item1.value().id, 1);
    EXPECT_EQ(item1.value().name, "One");
    EXPECT_EQ(item1.value().timestamp, uint64_t{10000});

    const auto item2 = cache->get(2);
    ASSERT_TRUE(item2.has_value());
    EXPECT_EQ(item2.value().id, 2);
    EXPECT_EQ(item2.value().name, "Two");
    EXPECT_EQ(item2.value().timestamp, uint64_t{10005});

    const auto item3 = cache->get(3);
    ASSERT_TRUE(item3.has_value());
    EXPECT_EQ(item3.value().id, 3);
    EXPECT_EQ(item3.value().name, "Three");
    EXPECT_EQ(item3.value().timestamp, uint64_t{10010});
}


// === Value & Type Behaviour Tests === //

TEST(ThreadSafeCacheValueTypeTest, StoresComplexAndMoveOnlyValueTypes) {
    // 1. Complex / non-trivial value type (e.g., std::string member)
    thread_safe_cache<int, TestItem> complex_cache;
    ASSERT_TRUE(complex_cache.push(10, TestItem {10, "Senior C++ Engineer", uint64_t{170000}}));

    const auto fetched = complex_cache.get(10);
    ASSERT_TRUE(fetched.has_value());
    EXPECT_EQ(fetched.value().id, 10);
    EXPECT_EQ(fetched.value().name, "Senior C++ Engineer");
    EXPECT_EQ(fetched.value().timestamp, uint64_t{170000});

    // TODO: Implement get() for movable items (like std::unique_ptr<ValueType>)
    // // 2. Move-only value type: std::unique_ptr<TestItem>
    // thread_safe_cache<int, std::unique_ptr<TestItem>> ptr_cache;
    // auto item = std::make_unique<TestItem>(42, "Firmware Role", uint64_t{18000000});
    // ASSERT_TRUE(ptr_cache.push(42, std::move(item)));

    // // Adjust assertion style to match your get()/find() return type (e.g., pointer or reference_wrapper)
    // const auto found_ptr = ptr_cache.find([](const std::unique_ptr<TestItem>& entry){
    //     return (entry != nullptr) && (entry->id == 42);
    // });

    // ASSERT_TRUE(found_ptr.has_value());
    // ASSERT_NE(found_ptr.value(), nullptr);
    // EXPECT_EQ((found_ptr.value())->name, "Firmware Role");
    // EXPECT_EQ((found_ptr.value())->timestamp, uint64_t{18000000});
}

TEST_F(ThreadSafeCachePredicateTest, ConstCacheSupportsGetAndFind) {
    const thread_safe_cache<int, TestItem>& const_cache = *cache;

    // get() on const cache (hit and miss)
    const auto hit = const_cache.get(2);
    ASSERT_TRUE(hit.has_value());
    EXPECT_EQ(hit.value().id, 2);
    EXPECT_EQ(hit.value().name, "Two");
    EXPECT_EQ(hit.value().timestamp, uint64_t{10005});

    const auto miss = const_cache.get(999);
    EXPECT_FALSE(miss.has_value());

    // find() on const cache (hit and miss)
    const auto found = const_cache.find([](const TestItem& item){
        return item.name == "Three";
    });
    ASSERT_TRUE(found.has_value());
    EXPECT_EQ(found.value().id, 3);
    EXPECT_EQ(found.value().name, "Three");
    EXPECT_EQ(found.value().timestamp, uint64_t{10010});

    const auto not_found = const_cache.find([](const TestItem& item){
        return item.name == "NonExistent";
    });
    EXPECT_FALSE(not_found.has_value());
}


// === Concurrency & Thread-Safety Tests === //


class ThreadSafeCacheConcurrencyTestIntIntFixture : public ::testing::Test {
protected:
    thread_safe_cache<int, int> cache{};
};


TEST_F(ThreadSafeCacheConcurrencyTestIntIntFixture, ConcurrentReadersAreRaceFree) {
    constexpr int NUM_ENTRIES = 10;
    constexpr int NUM_READERS = 4;
    constexpr int ITERATIONS = 10'000;

    // Populate the cache:
    for (int i = 0; i < NUM_ENTRIES; ++i) {
        ASSERT_TRUE(cache.push(i, i*10));
    }

    std::barrier sync {NUM_READERS};
    std::atomic<bool> failed {false};

    std::vector<std::thread> readers;

    // Launch concurrent readers:
    for (int t = 0; t < NUM_READERS; ++t) {
        readers.emplace_back([&](){
            sync.arrive_and_wait();

            for (int i = 0; i < ITERATIONS; ++i) {
                const int key = i % NUM_ENTRIES;

                // Test 'thread_safe_cache.get()'
                auto result = cache.get(key);

                if ((!result.has_value()) || ((*result) != key * 10)) {
                    failed.store(true, std::memory_order_relaxed);
                }

                // Test 'thread_safe_cache.find()'
                auto found = cache.find([](const int value){
                    return value >= 0;
                });

                if (!found.has_value()) {
                    failed.store(true, std::memory_order_relaxed);
                }
            }
        });
    }

    // Wait for all readers:
    for (auto& reader: readers) {
        reader.join();
    }

    EXPECT_FALSE(failed.load());
}


TEST_F(ThreadSafeCacheConcurrencyTestIntIntFixture, ConcurrentWritersAndReadersAreThreadSafe) {
    constexpr int NUM_WRITERS = 2;
    constexpr int NUM_READERS = 2;
    constexpr int ITERATIONS = 10'000;
    
    constexpr int WRITER1_START = 100;
    constexpr int WRITER2_START = 200;
    constexpr int NUM_KEYS = 10;

    constexpr int NUM_THREADS = NUM_WRITERS + NUM_READERS;

    std::barrier sync {NUM_THREADS};
    std::atomic<bool> failed {false};

    std::vector<std::thread> threads;

    // Writer #1:
    threads.emplace_back([&](){
        sync.arrive_and_wait();

        for (int i = 0; i < ITERATIONS; ++i) {
            const int key = WRITER1_START + (i % NUM_KEYS);

            [[maybe_unused]] auto push_res = cache.push(key, key * 10);
            [[maybe_unused]] auto remove_res = cache.remove(key);
        }
    });

    // Writer #2:
    threads.emplace_back([&](){
        sync.arrive_and_wait();

        for (int i = 0; i < ITERATIONS; ++i) {
            const int key = WRITER2_START + (i % NUM_KEYS);

            [[maybe_unused]] auto push_res = cache.push(key, key * 10);
            [[maybe_unused]] auto remove_res = cache.remove(key);
        }
    });

    // Reader #1:
    threads.emplace_back([&](){
        sync.arrive_and_wait();

        for (int i = 0; i < ITERATIONS; ++i) {
            const int key = WRITER1_START + (i % NUM_KEYS);

            auto result = cache.get(key);

            // Absence is valid because writers may remove the entries.
            if (result.has_value() && (*result != (key * 10))) {
                failed.store(true, std::memory_order_relaxed);
            }
        }
    });

    // Reader #2:
    threads.emplace_back([&](){
        sync.arrive_and_wait();

        for (int i = 0; i < ITERATIONS; ++i) {
            const int key = WRITER2_START + (i % NUM_KEYS);

            auto found = cache.find(
                [](const int value){
                    return value >= 1000;
                }
            );

            // A match is not guaranteed during concurrent removal.
            if (found.has_value() && (*found < 1000)) {
                failed.store(true, std::memory_order_relaxed);
            }
        }
    });

    // Wait for all threads:
    for (auto& thread : threads) {
        thread.join();
    }

    // Verify Final State:
    for (int i = 0; i < NUM_KEYS; ++i) {
        EXPECT_FALSE(cache.get(WRITER1_START + i).has_value());
        EXPECT_FALSE(cache.get(WRITER2_START + i).has_value());
    }

    EXPECT_FALSE(failed.load());
}


// struct TechCompany {
//     int64_t id;
//     std::string name;
// };

// class ThreadSafeCacheConcurrencyAndThreadSafetyTest : public ::testing::Test {
// protected:
//     void SetUp() {
//         ASSERT_TRUE(cache.push(1, {1, "Siemens"}));
//         ASSERT_TRUE(cache.push(2, {2, "Bosch"}));
//         ASSERT_TRUE(cache.push(3, {3, "Intel"}));
//         ASSERT_TRUE(cache.push(4, {4, "Nvidia"}));
//         ASSERT_TRUE(cache.push(5, {5, "AMD"}));
//         ASSERT_TRUE(cache.push(6, {6, "Qualcomm"}));
//         ASSERT_TRUE(cache.push(7, {7, "ARM Holdings"}));
//         ASSERT_TRUE(cache.push(8, {8, "Microsoft"}));
//         ASSERT_TRUE(cache.push(9, {9, "Google"}));
//         ASSERT_TRUE(cache.push(10, {10, "Amazon"}));
//         ASSERT_TRUE(cache.push(11, {11, "Oracle"}));
//         ASSERT_TRUE(cache.push(12, {12, "Apple"}));
//         ASSERT_TRUE(cache.push(13, {13, "TSMC"}));
//         ASSERT_TRUE(cache.push(14, {14, "Meta"}));
//         ASSERT_TRUE(cache.push(15, {15, "Broadcom"}));
//     }

//     thread_safe_cache<int64_t, TechCompany> cache{};
// };

// TEST_F(ThreadSafeCacheConcurrencyAndThreadSafetyTest, ConcurrentReadersAreRaceFree){
//     auto res = cache.get(1);
//     EXPECT_TRUE(res.has_value());
//     EXPECT_EQ(res.value().id, 1);
//     EXPECT_EQ(res.value().name, "Siemens");
// }



// TEST_F(ThreadSafeCacheConcurrencyAndThreadSafetyTest, ConcurrentWritersAndReadersAreThreadSafe){}


}