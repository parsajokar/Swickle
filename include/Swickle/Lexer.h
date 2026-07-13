#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Swickle {

enum class TokenType {
    k_Identifier,
    k_Integer,
    k_String,

    k_Create,
    k_Table,
    k_Insert,
    k_Into,
    k_Values,
    k_Select,
    k_From,
    k_Where,
    k_Update,
    k_Set,
    k_Delete,
    k_Drop,
    k_And,
    k_Or,
    k_Not,
    k_Null,
    k_KwInteger, // the INTEGER type keyword (distinct from an integer literal)
    k_KwText, // the TEXT type keyword
    k_Primary,
    k_Key,

    // Punctuation and operators.
    k_LParen,
    k_RParen,
    k_Comma,
    k_Semicolon,
    k_Star,
    k_Eq,
    k_NotEq,
    k_Lt,
    k_LtEq,
    k_Gt,
    k_GtEq,
    k_Plus,
    k_Minus,
    k_Slash,

    k_End,
};

struct Token {
    TokenType type;
    std::string text;
    std::int64_t intValue = 0; // Set for Integer tokens.
    std::size_t pos = 0;
};

std::vector<Token> Tokenize(const std::string& sql);

} // namespace Swickle
