#include <gtest/gtest.h>

#include "itmo_search/tokenizer.hpp"

using itmo_search::Tokenizer;

TEST(TokenizerTest, EmptyStringYieldsNoTokens) {
    Tokenizer t;
    EXPECT_TRUE(t.tokenize("").empty());
}

TEST(TokenizerTest, LowercasesAndSplitsOnWhitespace) {
    Tokenizer t;
    const auto r = t.tokenize("Hello World");
    ASSERT_EQ(r.size(), 2u);
    EXPECT_EQ(r[0], "hello");
    EXPECT_EQ(r[1], "world");
}

TEST(TokenizerTest, PunctuationActsAsSeparator) {
    Tokenizer t;
    const auto r = t.tokenize("foo, bar.baz!");
    ASSERT_EQ(r.size(), 3u);
    EXPECT_EQ(r[0], "foo");
    EXPECT_EQ(r[1], "bar");
    EXPECT_EQ(r[2], "baz");
}

TEST(TokenizerTest, MixedCaseAllNormalized) {
    Tokenizer t;
    const auto r = t.tokenize("AaBbCc");
    ASSERT_EQ(r.size(), 1u);
    EXPECT_EQ(r[0], "aabbcc");
}
