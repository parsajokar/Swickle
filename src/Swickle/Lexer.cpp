#include "Swickle/Lexer.h"

#include "Swickle/SqlError.h"

#include <cctype>
#include <string>
#include <unordered_map>

namespace Swickle {

namespace {

    // Lowercased keyword -> token type. Anything not here is an identifier.
    const std::unordered_map<std::string, TokenType>& Keywords()
    {
        static const std::unordered_map<std::string, TokenType> s_Keywords = {
            { "create", TokenType::k_Create },
            { "table", TokenType::k_Table },
            { "insert", TokenType::k_Insert },
            { "into", TokenType::k_Into },
            { "values", TokenType::k_Values },
            { "select", TokenType::k_Select },
            { "from", TokenType::k_From },
            { "where", TokenType::k_Where },
            { "update", TokenType::k_Update },
            { "set", TokenType::k_Set },
            { "delete", TokenType::k_Delete },
            { "drop", TokenType::k_Drop },
            { "and", TokenType::k_And },
            { "or", TokenType::k_Or },
            { "not", TokenType::k_Not },
            { "null", TokenType::k_Null },
            { "integer", TokenType::k_KwInteger },
            { "text", TokenType::k_KwText },
            { "primary", TokenType::k_Primary },
            { "key", TokenType::k_Key },
        };
        return s_Keywords;
    }

    std::string ToLower(const std::string& s)
    {
        std::string out = s;
        for (char& c : out) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        return out;
    }

    bool IsIdentStart(char c)
    {
        return std::isalpha(static_cast<unsigned char>(c)) || c == '_';
    }

    bool IsIdentPart(char c)
    {
        return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
    }

} // namespace

std::vector<Token> Tokenize(const std::string& sql)
{
    std::vector<Token> tokens;
    std::size_t i = 0;
    const std::size_t n = sql.size();

    auto push = [&](TokenType type, std::string text, std::size_t pos) {
        tokens.push_back(Token { type, std::move(text), 0, pos });
    };

    while (i < n) {
        char c = sql[i];

        if (std::isspace(static_cast<unsigned char>(c))) {
            ++i;
            continue;
        }

        std::size_t start = i;

        // Identifiers and keywords.
        if (IsIdentStart(c)) {
            while (i < n && IsIdentPart(sql[i])) {
                ++i;
            }
            std::string word = sql.substr(start, i - start);
            auto it = Keywords().find(ToLower(word));
            if (it != Keywords().end()) {
                push(it->second, std::move(word), start);
            } else {
                push(TokenType::k_Identifier, std::move(word), start);
            }
            continue;
        }

        // Integer literals.
        if (std::isdigit(static_cast<unsigned char>(c))) {
            while (i < n && std::isdigit(static_cast<unsigned char>(sql[i]))) {
                ++i;
            }
            std::string digits = sql.substr(start, i - start);
            Token tok { TokenType::k_Integer, digits, 0, start };
            try {
                tok.intValue = std::stoll(digits);
            } catch (const std::out_of_range&) {
                throw SqlError("integer literal out of range: " + digits);
            }
            tokens.push_back(std::move(tok));
            continue;
        }

        // String literals: '...', with '' meaning a literal single quote.
        if (c == '\'') {
            ++i;
            std::string value;
            bool closed = false;
            while (i < n) {
                if (sql[i] == '\'') {
                    if (i + 1 < n && sql[i + 1] == '\'') {
                        value.push_back('\'');
                        i += 2;
                        continue;
                    }
                    ++i;
                    closed = true;
                    break;
                }
                value.push_back(sql[i]);
                ++i;
            }
            if (!closed) {
                throw SqlError("unterminated string literal");
            }
            push(TokenType::k_String, std::move(value), start);
            continue;
        }

        // Operators and punctuation.
        switch (c) {
        case '(':
            push(TokenType::k_LParen, "(", start);
            ++i;
            continue;
        case ')':
            push(TokenType::k_RParen, ")", start);
            ++i;
            continue;
        case ',':
            push(TokenType::k_Comma, ",", start);
            ++i;
            continue;
        case ';':
            push(TokenType::k_Semicolon, ";", start);
            ++i;
            continue;
        case '*':
            push(TokenType::k_Star, "*", start);
            ++i;
            continue;
        case '+':
            push(TokenType::k_Plus, "+", start);
            ++i;
            continue;
        case '-':
            push(TokenType::k_Minus, "-", start);
            ++i;
            continue;
        case '/':
            push(TokenType::k_Slash, "/", start);
            ++i;
            continue;
        case '=':
            push(TokenType::k_Eq, "=", start);
            ++i;
            continue;
        case '<':
            if (i + 1 < n && sql[i + 1] == '=') {
                push(TokenType::k_LtEq, "<=", start);
                i += 2;
            } else if (i + 1 < n && sql[i + 1] == '>') {
                push(TokenType::k_NotEq, "<>", start);
                i += 2;
            } else {
                push(TokenType::k_Lt, "<", start);
                ++i;
            }
            continue;
        case '>':
            if (i + 1 < n && sql[i + 1] == '=') {
                push(TokenType::k_GtEq, ">=", start);
                i += 2;
            } else {
                push(TokenType::k_Gt, ">", start);
                ++i;
            }
            continue;
        case '!':
            if (i + 1 < n && sql[i + 1] == '=') {
                push(TokenType::k_NotEq, "!=", start);
                i += 2;
                continue;
            }
            throw SqlError(std::string("unexpected character: '!'"));
        default:
            throw SqlError(std::string("unexpected character: '") + c + "'");
        }
    }

    tokens.push_back(Token { TokenType::k_End, "", 0, n });
    return tokens;
}

} // namespace Swickle
