#pragma once

#include <cstddef>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "itmo_search/document.hpp"
#include "itmo_search/search_result.hpp"
#include "itmo_search/tokenizer.hpp"

namespace itmo_search {

// Инвертированный индекс по объявлениям.
// API менять нельзя — соответствует трём HTTP-ручкам.
class Index {
public:
    Index();
    ~Index();

    Index(const Index&)            = delete;
    Index& operator=(const Index&) = delete;

    // POST /v1/ads
    void add(Document doc);

    // DELETE /v1/ads/{id}
    void remove(std::string_view id);

    // GET /v1/search?q=...&category=...&page=...&page_size=...
    std::vector<SearchResult> search(std::string_view query,
                                     std::string_view category,
                                     std::size_t      page,
                                     std::size_t      page_size) const;

private:
    Tokenizer tokenizer_;

    std::unordered_map<std::string, std::vector<std::string>> postings_;
    std::unordered_map<std::string, Document> docs_;
    std::unordered_set<std::string> deleted_;

    mutable std::mutex mu_;
};

}  // namespace itmo_search
