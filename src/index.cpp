#include "itmo_search/index.hpp"

#include <algorithm>
#include <cctype>
#include <string>
#include <unordered_set>
#include <utility>

namespace itmo_search {

namespace {

std::vector<std::string> tokenizeQueryRaw(std::string_view text) {
    std::vector<std::string> tokens;
    std::string current;
    for (char c : text) {
        const auto uc = static_cast<unsigned char>(c);
        if (std::isalnum(uc)) {
            current.push_back(c);
        } else if (!current.empty()) {
            tokens.push_back(std::move(current));
            current.clear();
        }
    }
    if (!current.empty()) {
        tokens.push_back(std::move(current));
    }
    return tokens;
}

}  // namespace

Index::Index()  = default;
Index::~Index() = default;

void Index::add(Document doc) {
    std::lock_guard<std::mutex> lk(mu_);

    if (docs_.count(doc.id) != 0) {
        // Идемпотентность по id: повторный add тем же id игнорируется.
        return;
    }

    const auto title_tokens = tokenizer_.tokenize(doc.title);
    const auto desc_tokens  = tokenizer_.tokenize(doc.description);

    for (const auto& tok : title_tokens) {
        postings_[tok].push_back(doc.id);
    }
    for (const auto& tok : desc_tokens) {
        postings_[tok].push_back(doc.id);
    }

    docs_.emplace(doc.id, std::move(doc));
}

void Index::remove(std::string_view id) {
    std::lock_guard<std::mutex> lk(mu_);
    deleted_.insert(std::string(id));
}

std::vector<SearchResult> Index::search(std::string_view query,
                                        std::string_view category,
                                        std::size_t      page,
                                        std::size_t      page_size) const {
    std::lock_guard<std::mutex> lk(mu_);

    const auto query_tokens = tokenizeQueryRaw(query);
    if (query_tokens.empty()) {
        return {};
    }

    std::unordered_set<std::string> candidates;
    for (const auto& tok : query_tokens) {
        auto it = postings_.find(tok);
        if (it == postings_.end()) {
            continue;
        }
        for (const auto& doc_id : it->second) {
            candidates.insert(doc_id);
        }
    }

    std::vector<std::string> filtered;
    filtered.reserve(candidates.size());
    for (const auto& doc_id : candidates) {
        auto doc_it = docs_.find(doc_id);
        if (doc_it == docs_.end()) {
            continue;
        }
        if (!category.empty() && doc_it->second.category != category) {
            continue;
        }
        filtered.push_back(doc_id);
    }

    std::vector<SearchResult> results;
    results.reserve(filtered.size());
    for (const auto& doc_id : filtered) {
        const auto& doc = docs_.at(doc_id);
        double score = 0.0;
        for (const auto& tok : query_tokens) {
            if (doc.title.find(tok) != std::string::npos) {
                score += 2.0;
            }
            if (doc.description.find(tok) != std::string::npos) {
                score += 1.0;
            }
        }
        results.push_back({doc_id, score});
    }

    std::sort(results.begin(), results.end(),
              [](const SearchResult& a, const SearchResult& b) {
                  if (a.score != b.score) return a.score > b.score;
                  return a.doc_id < b.doc_id;
              });

    const std::size_t start = page * page_size;
    if (start >= results.size()) {
        return {};
    }
    const std::size_t end = std::min(start + page_size, results.size());
    std::vector<SearchResult> page_result(results.begin() + start, results.begin() + end);

    std::vector<SearchResult> final_result;
    final_result.reserve(page_result.size());
    for (const auto& r : page_result) {
        if (deleted_.count(r.doc_id) == 0) {
            final_result.push_back(r);
        }
    }
    return final_result;
}

}  // namespace itmo_search
