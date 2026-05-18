#pragma once

#include <cstdint>
#include <string>

namespace itmo_search {

// POD-структура объявления. Используется как на входе (POST /v1/ads),
// так и внутри индекса.
struct Document {
    std::string id;
    std::string title;
    std::string description;
    std::string category;
    double      price{};
    std::int64_t created_at{};  // unix timestamp (seconds)
};

}  // namespace itmo_search
