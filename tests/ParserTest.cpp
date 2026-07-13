#include "Swickle/Parser.h"
#include "Swickle/Ast.h"
#include "Swickle/SqlError.h"

#include <gtest/gtest.h>

#include <string>
#include <variant>

using namespace Swickle;

namespace {

const char* OpText(BinaryOp op)
{
    switch (op) {
    case BinaryOp::k_Add:
        return "+";
    case BinaryOp::k_Sub:
        return "-";
    case BinaryOp::k_Mul:
        return "*";
    case BinaryOp::k_Div:
        return "/";
    case BinaryOp::k_Eq:
        return "=";
    case BinaryOp::k_NotEq:
        return "<>";
    case BinaryOp::k_Lt:
        return "<";
    case BinaryOp::k_LtEq:
        return "<=";
    case BinaryOp::k_Gt:
        return ">";
    case BinaryOp::k_GtEq:
        return ">=";
    case BinaryOp::k_And:
        return "AND";
    case BinaryOp::k_Or:
        return "OR";
    }
    return "?";
}

// Render an expression fully parenthesized, so precedence is visible.
std::string Show(const Expr* e)
{
    switch (e->kind) {
    case ExprKind::k_Literal: {
        const auto* lit = static_cast<const LiteralExpr*>(e);
        if (lit->value.Type() == ValueType::k_Text) {
            return "'" + lit->value.AsText() + "'";
        }
        return lit->value.ToString();
    }
    case ExprKind::k_Column:
        return static_cast<const ColumnExpr*>(e)->name;
    case ExprKind::k_Unary: {
        const auto* u = static_cast<const UnaryExpr*>(e);
        std::string op = u->op == UnaryOp::k_Neg ? "-" : "NOT ";
        return "(" + op + Show(u->operand.get()) + ")";
    }
    case ExprKind::k_Binary: {
        const auto* b = static_cast<const BinaryExpr*>(e);
        return "(" + Show(b->left.get()) + " " + OpText(b->op) + " "
            + Show(b->right.get()) + ")";
    }
    }
    return "?";
}

} // namespace

TEST(Parser, CreateTable)
{
    Statement s = ParseStatement("CREATE TABLE users (id INTEGER PRIMARY KEY, name TEXT)");
    const auto& c = std::get<CreateTableStmt>(s);
    EXPECT_EQ(c.table, "users");
    ASSERT_EQ(c.columns.size(), 2u);
    EXPECT_EQ(c.columns[0].name, "id");
    EXPECT_EQ(c.columns[0].type, ColumnType::k_Integer);
    EXPECT_EQ(c.columns[1].name, "name");
    EXPECT_EQ(c.columns[1].type, ColumnType::k_Text);
    ASSERT_TRUE(c.primaryKey.has_value());
    EXPECT_EQ(*c.primaryKey, "id");
}

TEST(Parser, CreateTableWithoutPrimaryKey)
{
    Statement s = ParseStatement("CREATE TABLE t (a INTEGER, b TEXT)");
    const auto& c = std::get<CreateTableStmt>(s);
    ASSERT_EQ(c.columns.size(), 2u);
    EXPECT_FALSE(c.primaryKey.has_value());
}

TEST(Parser, InsertWithoutColumnList)
{
    Statement s = ParseStatement("INSERT INTO t VALUES (1, 'hi', NULL)");
    const auto& ins = std::get<InsertStmt>(s);
    EXPECT_EQ(ins.table, "t");
    EXPECT_FALSE(ins.columns.has_value());
    ASSERT_EQ(ins.values.size(), 3u);
    EXPECT_EQ(Show(ins.values[0].get()), "1");
    EXPECT_EQ(Show(ins.values[1].get()), "'hi'");
    EXPECT_EQ(Show(ins.values[2].get()), "NULL");
}

TEST(Parser, InsertWithColumnList)
{
    Statement s = ParseStatement("INSERT INTO t (a, b) VALUES (1, 2)");
    const auto& ins = std::get<InsertStmt>(s);
    ASSERT_TRUE(ins.columns.has_value());
    EXPECT_EQ(*ins.columns, (std::vector<std::string> { "a", "b" }));
}

TEST(Parser, SelectStar)
{
    Statement s = ParseStatement("SELECT * FROM t");
    const auto& sel = std::get<SelectStmt>(s);
    EXPECT_TRUE(sel.star);
    EXPECT_EQ(sel.table, "t");
    EXPECT_EQ(sel.where, nullptr);
}

TEST(Parser, SelectColumnsWithWhere)
{
    Statement s = ParseStatement("SELECT a, b FROM t WHERE a = 5");
    const auto& sel = std::get<SelectStmt>(s);
    EXPECT_FALSE(sel.star);
    EXPECT_EQ(sel.columns, (std::vector<std::string> { "a", "b" }));
    ASSERT_NE(sel.where, nullptr);
    EXPECT_EQ(Show(sel.where.get()), "(a = 5)");
}

TEST(Parser, Update)
{
    Statement s = ParseStatement("UPDATE t SET a = 1, b = a + 2 WHERE a > 0");
    const auto& up = std::get<UpdateStmt>(s);
    EXPECT_EQ(up.table, "t");
    ASSERT_EQ(up.assignments.size(), 2u);
    EXPECT_EQ(up.assignments[0].first, "a");
    EXPECT_EQ(Show(up.assignments[0].second.get()), "1");
    EXPECT_EQ(up.assignments[1].first, "b");
    EXPECT_EQ(Show(up.assignments[1].second.get()), "(a + 2)");
    ASSERT_NE(up.where, nullptr);
    EXPECT_EQ(Show(up.where.get()), "(a > 0)");
}

TEST(Parser, DeleteAndDrop)
{
    EXPECT_EQ(std::get<DeleteStmt>(ParseStatement("DELETE FROM t WHERE a <> 1")).table, "t");
    EXPECT_EQ(std::get<DropTableStmt>(ParseStatement("DROP TABLE t")).table, "t");
}

TEST(Parser, DeleteWithoutWhereMatchesEveryRow)
{
    Statement s = ParseStatement("DELETE FROM t");
    const auto& del = std::get<DeleteStmt>(s);
    EXPECT_EQ(del.table, "t");
    EXPECT_EQ(del.where, nullptr);
}

TEST(Parser, ArithmeticPrecedence)
{
    // Multiplication binds tighter than addition.
    Statement s = ParseStatement("SELECT * FROM t WHERE a + b * c = 10");
    const auto& sel = std::get<SelectStmt>(s);
    EXPECT_EQ(Show(sel.where.get()), "((a + (b * c)) = 10)");
}

TEST(Parser, BooleanPrecedence)
{
    // AND binds tighter than OR; comparisons tighter than both.
    Statement s = ParseStatement("SELECT * FROM t WHERE a = 1 OR b = 2 AND c = 3");
    const auto& sel = std::get<SelectStmt>(s);
    EXPECT_EQ(Show(sel.where.get()), "((a = 1) OR ((b = 2) AND (c = 3)))");
}

TEST(Parser, NotAndUnaryMinus)
{
    Statement s = ParseStatement("SELECT * FROM t WHERE NOT a = -5");
    const auto& sel = std::get<SelectStmt>(s);
    EXPECT_EQ(Show(sel.where.get()), "(NOT (a = (-5)))");
}

TEST(Parser, Parentheses)
{
    Statement s = ParseStatement("SELECT * FROM t WHERE (a + b) * c = 10");
    const auto& sel = std::get<SelectStmt>(s);
    EXPECT_EQ(Show(sel.where.get()), "(((a + b) * c) = 10)");
}

TEST(Parser, TrailingSemicolonAllowed)
{
    EXPECT_NO_THROW(ParseStatement("SELECT * FROM t;"));
}

TEST(Parser, RejectsGarbageAndTrailingTokens)
{
    EXPECT_THROW(ParseStatement("SELCT * FROM t"), SqlError);
    EXPECT_THROW(ParseStatement("SELECT * FROM t EXTRA"), SqlError);
    EXPECT_THROW(ParseStatement("INSERT INTO t VALUES ("), SqlError);
    EXPECT_THROW(ParseStatement("CREATE TABLE t (a FLOAT)"), SqlError);
}
