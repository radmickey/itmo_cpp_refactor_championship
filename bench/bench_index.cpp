#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <random>
#include <string>
#include <vector>

#include <benchmark/benchmark.h>
#include <nlohmann/json.hpp>

#include "itmo_search/document.hpp"
#include "itmo_search/index.hpp"

namespace {

using json = nlohmann::json;

const char* dataPath() {
    if (const char* p = std::getenv("ITMO_SEARCH_DATA")) return p;
    return ITMO_SEARCH_DEFAULT_DATA;
}

const char* tokensPath() {
    if (const char* p = std::getenv("ITMO_SEARCH_TOKENS")) return p;
    return ITMO_SEARCH_DEFAULT_TOKENS;
}

struct Dataset {
    std::vector<itmo_search::Document> docs;
    std::vector<std::string>           popular;
    std::vector<std::string>           mid;
    std::vector<std::string>           rare;
    std::vector<std::string>           categories;
};

const Dataset& dataset() {
    static const Dataset ds = []() {
        Dataset d;
        std::ifstream in(dataPath());
        if (!in) {
            std::cerr << "FATAL: cannot open dataset " << dataPath()
                      << " — run scripts/gen_dataset.py first\n";
            std::exit(1);
        }
        std::string line;
        d.docs.reserve(120'000);
        while (std::getline(in, line)) {
            if (line.empty()) continue;
            const auto j = json::parse(line);
            itmo_search::Document doc;
            doc.id          = j.value("id", std::string{});
            doc.title       = j.value("title", std::string{});
            doc.description = j.value("description", std::string{});
            doc.category    = j.value("category", std::string{});
            doc.price       = j.value("price", 0.0);
            doc.created_at  = j.value("created_at", std::int64_t{0});
            d.docs.push_back(std::move(doc));
        }

        std::ifstream tin(tokensPath());
        if (!tin) {
            std::cerr << "FATAL: cannot open tokens sidecar " << tokensPath() << "\n";
            std::exit(1);
        }
        const auto tok = json::parse(tin);
        d.popular    = tok.at("popular").get<std::vector<std::string>>();
        d.mid        = tok.at("mid").get<std::vector<std::string>>();
        d.rare       = tok.at("rare").get<std::vector<std::string>>();
        d.categories = tok.at("categories").get<std::vector<std::string>>();
        return d;
    }();
    return ds;
}

const itmo_search::Index& warmIndex() {
    static const itmo_search::Index& idx = []() -> const itmo_search::Index& {
        static itmo_search::Index i;
        const auto& d = dataset();
        for (const auto& doc : d.docs) {
            i.add(doc);
        }
        return i;
    }();
    return idx;
}

}  // namespace

// Search by a single popular token (large posting list).
static void BM_Search_SingleWord(benchmark::State& state) {
    const auto& idx = warmIndex();
    const auto& d   = dataset();
    std::mt19937 rng(0xC0FFEE);
    std::uniform_int_distribution<std::size_t> pick(0, d.popular.size() - 1);
    for (auto _ : state) {
        const auto& q = d.popular[pick(rng)];
        auto r = idx.search(q, "", 0, 10);
        benchmark::DoNotOptimize(r);
    }
}
BENCHMARK(BM_Search_SingleWord)->Unit(benchmark::kMicrosecond);

// Search by 3 mid-frequency tokens (p50..p80 of Zipf). Posting lists are
// non-trivial, so the cost of naive union + per-doc scoring shows up honestly.
static void BM_Search_MultiWord(benchmark::State& state) {
    const auto& idx = warmIndex();
    const auto& d   = dataset();
    std::mt19937 rng(0xBEEF);
    std::uniform_int_distribution<std::size_t> pick(0, d.mid.size() - 1);
    for (auto _ : state) {
        const std::string q = d.mid[pick(rng)] + " " +
                              d.mid[pick(rng)] + " " +
                              d.mid[pick(rng)];
        auto r = idx.search(q, "", 0, 10);
        benchmark::DoNotOptimize(r);
    }
}
BENCHMARK(BM_Search_MultiWord)->Unit(benchmark::kMicrosecond);

// Single popular token + category filter.
static void BM_Search_WithCategoryFilter(benchmark::State& state) {
    const auto& idx = warmIndex();
    const auto& d   = dataset();
    std::mt19937 rng(0xCAFE);
    std::uniform_int_distribution<std::size_t> pickTok(0, d.popular.size() - 1);
    std::uniform_int_distribution<std::size_t> pickCat(0, d.categories.size() - 1);
    for (auto _ : state) {
        const auto& q   = d.popular[pickTok(rng)];
        const auto& cat = d.categories[pickCat(rng)];
        auto r = idx.search(q, cat, 0, 10);
        benchmark::DoNotOptimize(r);
    }
}
BENCHMARK(BM_Search_WithCategoryFilter)->Unit(benchmark::kMicrosecond);

// Add throughput on a fresh index.
static void BM_Add_Throughput(benchmark::State& state) {
    const auto& d = dataset();
    itmo_search::Index idx;
    std::size_t i = 0;
    for (auto _ : state) {
        // Wrap around if benchmark wants more iterations than docs we have.
        const auto& src = d.docs[i % d.docs.size()];
        itmo_search::Document doc = src;
        // New unique id per call so add isn't deduplicated.
        doc.id = "bench-" + std::to_string(i);
        idx.add(std::move(doc));
        ++i;
    }
    state.SetItemsProcessed(static_cast<int64_t>(state.iterations()));
}
BENCHMARK(BM_Add_Throughput)->Unit(benchmark::kMicrosecond);
