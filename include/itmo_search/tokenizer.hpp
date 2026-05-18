#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace itmo_search {

class Tokenizer {
public:
    Tokenizer() = default;

    std::vector<std::string> tokenize(std::string_view text) const;
};

}  // namespace itmo_search
