#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

#include "itmo_search/document.hpp"
#include "itmo_search/index.hpp"
#include "itmo_search/search_result.hpp"

using itmo_search::Document;
using itmo_search::Index;

namespace {

Document makeDoc(std::string id,
                 std::string title,
                 std::string description = {},
                 std::string category    = "default",
                 double      price       = 100.0,
                 std::int64_t created_at = 0) {
    Document d;
    d.id          = std::move(id);
    d.title       = std::move(title);
    d.description = std::move(description);
    d.category    = std::move(category);
    d.price       = price;
    d.created_at  = created_at;
    return d;
}

}  // namespace

// -----------------------------------------------------------------------------
// Тесты, которые должны проходить на baseline.
// -----------------------------------------------------------------------------

TEST(IndexTest, AddThenSearchFindsDocument) {
    Index idx;
    idx.add(makeDoc("1", "red apple"));
    const auto r = idx.search("apple", "", 0, 10);
    ASSERT_EQ(r.size(), 1u);
    EXPECT_EQ(r[0].doc_id, "1");
}

TEST(IndexTest, RemoveExcludesFromSearch) {
    Index idx;
    idx.add(makeDoc("1", "red apple"));
    idx.remove("1");
    const auto r = idx.search("apple", "", 0, 10);
    EXPECT_TRUE(r.empty());
}

TEST(IndexTest, CategoryFilterOnlyReturnsMatching) {
    Index idx;
    idx.add(makeDoc("1", "apple", "", "fruits"));
    idx.add(makeDoc("2", "apple", "", "tech"));
    idx.add(makeDoc("3", "apple", "", "fruits"));
    const auto r = idx.search("apple", "fruits", 0, 10);
    ASSERT_EQ(r.size(), 2u);
    for (const auto& sr : r) {
        EXPECT_TRUE(sr.doc_id == "1" || sr.doc_id == "3");
    }
}

TEST(IndexTest, PaginationSplitsResults) {
    Index idx;
    for (int i = 0; i < 5; ++i) {
        idx.add(makeDoc(std::to_string(i), "apple"));
    }
    EXPECT_EQ(idx.search("apple", "", 0, 2).size(), 2u);
    EXPECT_EQ(idx.search("apple", "", 1, 2).size(), 2u);
    EXPECT_EQ(idx.search("apple", "", 2, 2).size(), 1u);
    EXPECT_EQ(idx.search("apple", "", 3, 2).size(), 0u);
}

TEST(IndexTest, IdempotentAddBySameId) {
    Index idx;
    idx.add(makeDoc("1", "apple"));
    idx.add(makeDoc("1", "apple"));  // тот же id — игнорируется
    const auto r = idx.search("apple", "", 0, 10);
    EXPECT_EQ(r.size(), 1u);
}

TEST(IndexTest, ConcurrentAddAndSearchIsSafe) {
    // 4 writer + 4 reader потоков; стресс-тест на data race / падения под TSan.
    Index idx;
    constexpr int kPerThread = 5000;

    std::vector<std::thread> threads;
    threads.reserve(8);

    for (int t = 0; t < 4; ++t) {
        threads.emplace_back([&, t]() {
            for (int i = 0; i < kPerThread; ++i) {
                idx.add(makeDoc("t" + std::to_string(t) + "-" + std::to_string(i),
                                "apple banana cherry"));
            }
        });
    }
    std::atomic<int> total_seen{0};
    for (int t = 0; t < 4; ++t) {
        threads.emplace_back([&]() {
            for (int i = 0; i < kPerThread; ++i) {
                const auto r = idx.search("apple", "", 0, 50);
                total_seen.fetch_add(static_cast<int>(r.size()),
                                     std::memory_order_relaxed);
            }
        });
    }
    for (auto& th : threads) {
        th.join();
    }

    const auto final_r = idx.search("apple", "", 0, 4 * kPerThread);
    EXPECT_EQ(final_r.size(), static_cast<std::size_t>(4 * kPerThread));
}

TEST(IndexTest, ConcurrentSearchUnderHighContention) {
    // 16 read-only потоков + 1 writer, ~5 секунд. Стресс-тест на гонки под TSan.
    Index idx;
    constexpr int kSeed = 200;
    for (int i = 0; i < kSeed; ++i) {
        idx.add(makeDoc("seed-" + std::to_string(i),
                        "apple banana cherry date", "lorem ipsum dolor sit amet"));
    }

    std::atomic<bool> stop{false};
    std::atomic<std::uint64_t> reads{0};
    std::atomic<std::uint64_t> writes{0};

    std::vector<std::thread> readers;
    readers.reserve(16);
    for (int t = 0; t < 16; ++t) {
        readers.emplace_back([&]() {
            while (!stop.load(std::memory_order_relaxed)) {
                const auto r = idx.search("apple banana", "", 0, 20);
                reads.fetch_add(1, std::memory_order_relaxed);
                (void)r;
            }
        });
    }
    std::thread writer([&]() {
        std::uint64_t i = 0;
        while (!stop.load(std::memory_order_relaxed)) {
            idx.add(makeDoc("w-" + std::to_string(i++), "apple banana"));
            writes.fetch_add(1, std::memory_order_relaxed);
        }
    });

    std::this_thread::sleep_for(std::chrono::seconds(5));
    stop.store(true, std::memory_order_relaxed);
    for (auto& th : readers) th.join();
    writer.join();

    EXPECT_GT(reads.load(), 1000u);
    EXPECT_GT(writes.load(), 10u);
}

// -----------------------------------------------------------------------------
// Помечены DISABLED_ — должны включиться и проходить после доработки сервиса.
// Снять префикс DISABLED_ нельзя: это часть зафиксированного контракта тестов.
// -----------------------------------------------------------------------------

TEST(IndexTest, DISABLED_TwoWordQueryReturnsOnlyDocsWithBothWords) {
    Index idx;
    idx.add(makeDoc("1", "red apple"));
    idx.add(makeDoc("2", "red banana"));
    idx.add(makeDoc("3", "yellow apple"));
    const auto r = idx.search("red apple", "", 0, 10);
    ASSERT_EQ(r.size(), 1u);
    EXPECT_EQ(r[0].doc_id, "1");
}

TEST(IndexTest, DISABLED_CaseInsensitiveSearch) {
    Index idx;
    idx.add(makeDoc("1", "Hello World"));
    const auto r = idx.search("Hello", "", 0, 10);
    ASSERT_EQ(r.size(), 1u);
    EXPECT_EQ(r[0].doc_id, "1");
}
