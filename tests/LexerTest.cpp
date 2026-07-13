#include "Swickle/Lexer.h"
#include "Swickle/SqlError.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

using namespace Swickle;

namespace {

// Token types only (drops the trailing End), for concise stream comparisons.
std::vector<TokenType> Types(const std::string& sql)
{
    std::vector<TokenType> out;
    for (const Token& t : Tokenize(sql)) {
        if (t.type == TokenType::k_End) {
            break;
        }
        out.push_back(t.type);
    }
    return out;
}

} // namespace

TEST(Lexer, StreamAlwaysEndsWithEnd)
{
    std::vector<Token> tokens = Tokenize("");
    ASSERT_EQ(tokens.size(), 1u);
    EXPECT_EQ(tokens.back().type, TokenType::k_End);
}

TEST(Lexer, SelectStatement)
{
    EXPECT_EQ(Types("SELECT * FROM users;"),
        (std::vector<TokenType> { TokenType::k_Select, TokenType::k_Star,
            TokenType::k_From, TokenType::k_Identifier, TokenType::k_Semicolon }));
}

TEST(Lexer, KeywordsAreCaseInsensitiveButIdentifiersPreserved)
{
    std::vector<Token> tokens = Tokenize("SeLeCt Users");
    ASSERT_EQ(tokens.size(), 3u);
    EXPECT_EQ(tokens[0].type, TokenType::k_Select);
    EXPECT_EQ(tokens[1].type, TokenType::k_Identifier);
    EXPECT_EQ(tokens[1].text, "Users");
}

TEST(Lexer, IntegerLiteralCarriesValue)
{
    std::vector<Token> tokens = Tokenize("12345");
    ASSERT_EQ(tokens[0].type, TokenType::k_Integer);
    EXPECT_EQ(tokens[0].intValue, 12345);
}

TEST(Lexer, MinusIsSeparateFromInteger)
{
    // Unary/binary minus is the parser's job; the lexer emits two tokens.
    EXPECT_EQ(Types("-5"),
        (std::vector<TokenType> { TokenType::k_Minus, TokenType::k_Integer }));
}

TEST(Lexer, StringLiteralWithEscapedQuote)
{
    std::vector<Token> tokens = Tokenize("'it''s a test'");
    ASSERT_EQ(tokens[0].type, TokenType::k_String);
    EXPECT_EQ(tokens[0].text, "it's a test");
}

TEST(Lexer, EmptyStringLiteral)
{
    std::vector<Token> tokens = Tokenize("''");
    ASSERT_EQ(tokens[0].type, TokenType::k_String);
    EXPECT_EQ(tokens[0].text, "");
}

TEST(Lexer, ComparisonAndPunctuationOperators)
{
    EXPECT_EQ(Types("<= >= <> != = < > ( ) , ; * + - /"),
        (std::vector<TokenType> {
            TokenType::k_LtEq, TokenType::k_GtEq, TokenType::k_NotEq, TokenType::k_NotEq,
            TokenType::k_Eq, TokenType::k_Lt, TokenType::k_Gt, TokenType::k_LParen,
            TokenType::k_RParen, TokenType::k_Comma, TokenType::k_Semicolon,
            TokenType::k_Star, TokenType::k_Plus, TokenType::k_Minus, TokenType::k_Slash }));
}

TEST(Lexer, CreateTableStatement)
{
    EXPECT_EQ(Types("CREATE TABLE t (id INTEGER, name TEXT)"),
        (std::vector<TokenType> { TokenType::k_Create, TokenType::k_Table,
            TokenType::k_Identifier, TokenType::k_LParen, TokenType::k_Identifier,
            TokenType::k_KwInteger, TokenType::k_Comma, TokenType::k_Identifier,
            TokenType::k_KwText, TokenType::k_RParen }));
}

TEST(Lexer, InsertStatement)
{
    EXPECT_EQ(Types("INSERT INTO t VALUES (1, 'x')"),
        (std::vector<TokenType> { TokenType::k_Insert, TokenType::k_Into,
            TokenType::k_Identifier, TokenType::k_Values, TokenType::k_LParen,
            TokenType::k_Integer, TokenType::k_Comma, TokenType::k_String,
            TokenType::k_RParen }));
}

TEST(Lexer, WhitespaceVariantsAreSkippedBetweenTokens)
{
    EXPECT_EQ(Types("SELECT\t*\nFROM\r\nusers"),
        (std::vector<TokenType> { TokenType::k_Select, TokenType::k_Star,
            TokenType::k_From, TokenType::k_Identifier }));
}

TEST(Lexer, WhitespaceOnlyInputYieldsOnlyEnd)
{
    std::vector<Token> tokens = Tokenize("   \t\n  ");
    ASSERT_EQ(tokens.size(), 1u);
    EXPECT_EQ(tokens.back().type, TokenType::k_End);
}

TEST(Lexer, UnterminatedStringThrows)
{
    EXPECT_THROW(Tokenize("'oops"), SqlError);
}

TEST(Lexer, UnknownCharacterThrows)
{
    EXPECT_THROW(Tokenize("SELECT @"), SqlError);
}
