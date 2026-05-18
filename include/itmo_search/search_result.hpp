#pragma once

#include <string>

namespace itmo_search {

// Результат поиска: ссылка на документ + релевантность.
struct SearchResult {
    std::string doc_id;
    double      score{};
};

}  // namespace itmo_search
