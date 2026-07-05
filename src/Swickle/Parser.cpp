#include "Swickle/Parser.h"

#include "Swickle/Lexer.h"
#include "Swickle/SqlError.h"

#include <memory>
#include <utility>

namespace Swickle {

namespace {

class Parser {
public:
    explicit Parser(std::vector<Token> tokens)
        : m_Tokens(std::move(tokens))
    {
    }

    Statement ParseStatement()
    {
        switch (Peek().type) {
        case TokenType::k_Create:
            return ParseCreateTable();
        case TokenType::k_Insert:
            return ParseInsert();
        case TokenType::k_Select:
            return ParseSelect();
        case TokenType::k_Update:
            return ParseUpdate();
        case TokenType::k_Delete:
            return ParseDelete();
        case TokenType::k_Drop:
            return ParseDropTable();
        default:
            throw SqlError("expected a statement, found '" + Peek().text + "'");
        }
    }

    bool Match(TokenType type)
    {
        if (Check(type)) {
            ++m_Pos;
            return true;
        }
        return false;
    }

    const Token& Expect(TokenType type, const char* what)
    {
        if (!Check(type)) {
            throw SqlError(std::string("expected ") + what + ", found '"
                + Peek().text + "'");
        }
        return m_Tokens[m_Pos++];
    }

private:
    const Token& Peek() const { return m_Tokens[m_Pos]; }
    bool Check(TokenType type) const { return Peek().type == type; }

    // ---- Statements ----

    CreateTableStmt ParseCreateTable()
    {
        Expect(TokenType::k_Create, "CREATE");
        Expect(TokenType::k_Table, "TABLE");
        CreateTableStmt stmt;
        stmt.table = Expect(TokenType::k_Identifier, "table name").text;
        Expect(TokenType::k_LParen, "'('");
        do {
            Column col;
            col.name = Expect(TokenType::k_Identifier, "column name").text;
            if (Match(TokenType::k_KwInteger)) {
                col.type = ColumnType::k_Integer;
            } else if (Match(TokenType::k_KwText)) {
                col.type = ColumnType::k_Text;
            } else {
                throw SqlError("expected a column type (INTEGER or TEXT), found '"
                    + Peek().text + "'");
            }
            if (Match(TokenType::k_Primary)) {
                Expect(TokenType::k_Key, "KEY");
                stmt.primaryKey = col.name;
            }
            stmt.columns.push_back(std::move(col));
        } while (Match(TokenType::k_Comma));
        Expect(TokenType::k_RParen, "')'");
        return stmt;
    }

    InsertStmt ParseInsert()
    {
        Expect(TokenType::k_Insert, "INSERT");
        Expect(TokenType::k_Into, "INTO");
        InsertStmt stmt;
        stmt.table = Expect(TokenType::k_Identifier, "table name").text;

        if (Match(TokenType::k_LParen)) {
            std::vector<std::string> cols;
            do {
                cols.push_back(Expect(TokenType::k_Identifier, "column name").text);
            } while (Match(TokenType::k_Comma));
            Expect(TokenType::k_RParen, "')'");
            stmt.columns = std::move(cols);
        }

        Expect(TokenType::k_Values, "VALUES");
        Expect(TokenType::k_LParen, "'('");
        do {
            stmt.values.push_back(ParseExpr());
        } while (Match(TokenType::k_Comma));
        Expect(TokenType::k_RParen, "')'");
        return stmt;
    }

    SelectStmt ParseSelect()
    {
        Expect(TokenType::k_Select, "SELECT");
        SelectStmt stmt;
        if (Match(TokenType::k_Star)) {
            stmt.star = true;
        } else {
            do {
                stmt.columns.push_back(
                    Expect(TokenType::k_Identifier, "column name").text);
            } while (Match(TokenType::k_Comma));
        }
        Expect(TokenType::k_From, "FROM");
        stmt.table = Expect(TokenType::k_Identifier, "table name").text;
        if (Match(TokenType::k_Where)) {
            stmt.where = ParseExpr();
        }
        return stmt;
    }

    UpdateStmt ParseUpdate()
    {
        Expect(TokenType::k_Update, "UPDATE");
        UpdateStmt stmt;
        stmt.table = Expect(TokenType::k_Identifier, "table name").text;
        Expect(TokenType::k_Set, "SET");
        do {
            std::string col = Expect(TokenType::k_Identifier, "column name").text;
            Expect(TokenType::k_Eq, "'='");
            stmt.assignments.emplace_back(std::move(col), ParseExpr());
        } while (Match(TokenType::k_Comma));
        if (Match(TokenType::k_Where)) {
            stmt.where = ParseExpr();
        }
        return stmt;
    }

    DeleteStmt ParseDelete()
    {
        Expect(TokenType::k_Delete, "DELETE");
        Expect(TokenType::k_From, "FROM");
        DeleteStmt stmt;
        stmt.table = Expect(TokenType::k_Identifier, "table name").text;
        if (Match(TokenType::k_Where)) {
            stmt.where = ParseExpr();
        }
        return stmt;
    }

    DropTableStmt ParseDropTable()
    {
        Expect(TokenType::k_Drop, "DROP");
        Expect(TokenType::k_Table, "TABLE");
        DropTableStmt stmt;
        stmt.table = Expect(TokenType::k_Identifier, "table name").text;
        return stmt;
    }

    // ---- Expressions, lowest precedence first ----

    ExprPtr ParseExpr() { return ParseOr(); }

    ExprPtr ParseOr()
    {
        ExprPtr left = ParseAnd();
        while (Match(TokenType::k_Or)) {
            left = std::make_unique<BinaryExpr>(BinaryOp::k_Or, std::move(left),
                ParseAnd());
        }
        return left;
    }

    ExprPtr ParseAnd()
    {
        ExprPtr left = ParseNot();
        while (Match(TokenType::k_And)) {
            left = std::make_unique<BinaryExpr>(BinaryOp::k_And, std::move(left),
                ParseNot());
        }
        return left;
    }

    ExprPtr ParseNot()
    {
        if (Match(TokenType::k_Not)) {
            return std::make_unique<UnaryExpr>(UnaryOp::k_Not, ParseNot());
        }
        return ParseComparison();
    }

    ExprPtr ParseComparison()
    {
        ExprPtr left = ParseAdditive();
        for (;;) {
            BinaryOp op;
            switch (Peek().type) {
            case TokenType::k_Eq:
                op = BinaryOp::k_Eq;
                break;
            case TokenType::k_NotEq:
                op = BinaryOp::k_NotEq;
                break;
            case TokenType::k_Lt:
                op = BinaryOp::k_Lt;
                break;
            case TokenType::k_LtEq:
                op = BinaryOp::k_LtEq;
                break;
            case TokenType::k_Gt:
                op = BinaryOp::k_Gt;
                break;
            case TokenType::k_GtEq:
                op = BinaryOp::k_GtEq;
                break;
            default:
                return left;
            }
            ++m_Pos;
            left = std::make_unique<BinaryExpr>(op, std::move(left),
                ParseAdditive());
        }
    }

    ExprPtr ParseAdditive()
    {
        ExprPtr left = ParseMultiplicative();
        for (;;) {
            if (Match(TokenType::k_Plus)) {
                left = std::make_unique<BinaryExpr>(BinaryOp::k_Add,
                    std::move(left), ParseMultiplicative());
            } else if (Match(TokenType::k_Minus)) {
                left = std::make_unique<BinaryExpr>(BinaryOp::k_Sub,
                    std::move(left), ParseMultiplicative());
            } else {
                return left;
            }
        }
    }

    ExprPtr ParseMultiplicative()
    {
        ExprPtr left = ParseUnary();
        for (;;) {
            if (Match(TokenType::k_Star)) {
                left = std::make_unique<BinaryExpr>(BinaryOp::k_Mul,
                    std::move(left), ParseUnary());
            } else if (Match(TokenType::k_Slash)) {
                left = std::make_unique<BinaryExpr>(BinaryOp::k_Div,
                    std::move(left), ParseUnary());
            } else {
                return left;
            }
        }
    }

    ExprPtr ParseUnary()
    {
        if (Match(TokenType::k_Minus)) {
            return std::make_unique<UnaryExpr>(UnaryOp::k_Neg, ParseUnary());
        }
        if (Match(TokenType::k_Plus)) {
            return ParseUnary(); // Unary plus is a no-op.
        }
        return ParsePrimary();
    }

    ExprPtr ParsePrimary()
    {
        const Token& tok = Peek();
        switch (tok.type) {
        case TokenType::k_Integer:
            ++m_Pos;
            return std::make_unique<LiteralExpr>(Value::Integer(tok.intValue));
        case TokenType::k_String:
            ++m_Pos;
            return std::make_unique<LiteralExpr>(Value::Text(tok.text));
        case TokenType::k_Null:
            ++m_Pos;
            return std::make_unique<LiteralExpr>(Value::Null());
        case TokenType::k_Identifier:
            ++m_Pos;
            return std::make_unique<ColumnExpr>(tok.text);
        case TokenType::k_LParen: {
            ++m_Pos;
            ExprPtr inner = ParseExpr();
            Expect(TokenType::k_RParen, "')'");
            return inner;
        }
        default:
            throw SqlError("expected an expression, found '" + tok.text + "'");
        }
    }

    std::vector<Token> m_Tokens;
    std::size_t m_Pos = 0;
};

} // namespace

Statement ParseStatement(const std::string& sql)
{
    Parser parser(Tokenize(sql));
    Statement stmt = parser.ParseStatement();
    parser.Match(TokenType::k_Semicolon); // Optional trailing ';'.
    parser.Expect(TokenType::k_End, "end of statement");
    return stmt;
}

} // namespace Swickle
