// Unit tests for the expression evaluator in isolation from storage: build
// small Expr trees by hand and evaluate them against a fixed schema/row.

#include "Swickle/Ast.h"
#include "Swickle/Column.h"
#include "Swickle/Evaluator.h"
#include "Swickle/SqlError.h"
#include "Swickle/Value.h"

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace Swickle;

namespace {

ExprPtr Lit(Value v) { return std::make_unique<LiteralExpr>(std::move(v)); }
ExprPtr Int(std::int64_t i) { return Lit(Value::Integer(i)); }
ExprPtr Txt(std::string s) { return Lit(Value::Text(std::move(s))); }
ExprPtr Null() { return Lit(Value::Null()); }
ExprPtr Col(std::string n) { return std::make_unique<ColumnExpr>(std::move(n)); }
ExprPtr Bin(BinaryOp op, ExprPtr l, ExprPtr r)
{
    return std::make_unique<BinaryExpr>(op, std::move(l), std::move(r));
}
ExprPtr Un(UnaryOp op, ExprPtr e)
{
    return std::make_unique<UnaryExpr>(op, std::move(e));
}

// Schema: a INTEGER, b TEXT. Row: a = 5, b = 'hi'.
const std::vector<Column>& Schema()
{
    static const std::vector<Column> cols = {
        { "a", ColumnType::k_Integer },
        { "b", ColumnType::k_Text },
    };
    return cols;
}
std::vector<Value> Row() { return { Value::Integer(5), Value::Text("hi") }; }

Value EvalRow(const ExprPtr& e) { return Eval(e.get(), Schema(), Row()); }

} // namespace

TEST(Evaluator, ColumnIndexLookup)
{
    EXPECT_EQ(ColumnIndex(Schema(), "a"), 0);
    EXPECT_EQ(ColumnIndex(Schema(), "b"), 1);
    EXPECT_EQ(ColumnIndex(Schema(), "missing"), -1);
}

TEST(Evaluator, LiteralsAndColumns)
{
    EXPECT_EQ(EvalRow(Int(42)).AsInteger(), 42);
    EXPECT_EQ(EvalRow(Txt("x")).AsText(), "x");
    EXPECT_EQ(EvalRow(Col("a")).AsInteger(), 5);
    EXPECT_EQ(EvalRow(Col("b")).AsText(), "hi");
}

TEST(Evaluator, UnknownColumnThrows)
{
    EXPECT_THROW(EvalRow(Col("nope")), SqlError);
}

TEST(Evaluator, Arithmetic)
{
    EXPECT_EQ(EvalRow(Bin(BinaryOp::k_Add, Int(2), Int(3))).AsInteger(), 5);
    EXPECT_EQ(EvalRow(Bin(BinaryOp::k_Mul, Col("a"), Int(2))).AsInteger(), 10);
    EXPECT_EQ(EvalRow(Bin(BinaryOp::k_Div, Int(7), Int(2))).AsInteger(), 3); // integer

    EXPECT_THROW(EvalRow(Bin(BinaryOp::k_Div, Int(1), Int(0))), SqlError);   // by zero
    EXPECT_THROW(EvalRow(Bin(BinaryOp::k_Add, Txt("x"), Int(1))), SqlError); // on text
    // NULL propagates through arithmetic instead of throwing.
    EXPECT_TRUE(EvalRow(Bin(BinaryOp::k_Add, Null(), Int(1))).IsNull());
}

TEST(Evaluator, Comparison)
{
    EXPECT_EQ(EvalRow(Bin(BinaryOp::k_Lt, Int(1), Int(2))).AsInteger(), 1);
    EXPECT_EQ(EvalRow(Bin(BinaryOp::k_Eq, Col("a"), Int(5))).AsInteger(), 1);
    EXPECT_EQ(EvalRow(Bin(BinaryOp::k_Gt, Int(1), Int(2))).AsInteger(), 0);
    // A comparison involving NULL is unknown, not true/false.
    EXPECT_TRUE(EvalRow(Bin(BinaryOp::k_Eq, Col("a"), Null())).IsNull());
}

TEST(Evaluator, ThreeValuedLogic)
{
    auto T = [] { return Int(1); };
    auto F = [] { return Int(0); };

    // AND: true & unknown -> unknown; false & unknown -> false.
    EXPECT_TRUE(EvalRow(Bin(BinaryOp::k_And, T(), Null())).IsNull());
    EXPECT_EQ(EvalRow(Bin(BinaryOp::k_And, F(), Null())).AsInteger(), 0);
    // OR: true | unknown -> true; false | unknown -> unknown.
    EXPECT_EQ(EvalRow(Bin(BinaryOp::k_Or, T(), Null())).AsInteger(), 1);
    EXPECT_TRUE(EvalRow(Bin(BinaryOp::k_Or, F(), Null())).IsNull());
}

TEST(Evaluator, UnaryOps)
{
    EXPECT_EQ(EvalRow(Un(UnaryOp::k_Neg, Int(5))).AsInteger(), -5);
    EXPECT_EQ(EvalRow(Un(UnaryOp::k_Not, Int(0))).AsInteger(), 1);
    EXPECT_EQ(EvalRow(Un(UnaryOp::k_Not, Int(7))).AsInteger(), 0);
    EXPECT_TRUE(EvalRow(Un(UnaryOp::k_Not, Null())).IsNull());
    EXPECT_THROW(EvalRow(Un(UnaryOp::k_Neg, Txt("x"))), SqlError);
}

TEST(Evaluator, WherePassesOnlyOnDefiniteTrue)
{
    const std::vector<Column>& cols = Schema();
    std::vector<Value> row = Row();

    EXPECT_TRUE(WherePasses(nullptr, cols, row)); // no filter matches all

    ExprPtr t = Int(1);
    ExprPtr f = Int(0);
    ExprPtr n = Null();
    EXPECT_TRUE(WherePasses(t.get(), cols, row));
    EXPECT_FALSE(WherePasses(f.get(), cols, row));
    EXPECT_FALSE(WherePasses(n.get(), cols, row)); // unknown is not a pass
}
