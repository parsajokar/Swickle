#pragma once

#include "Swickle/Column.h"
#include "Swickle/Value.h"

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace Swickle {

// ---- Expressions (used in WHERE, SET, and INSERT values) ----

enum class BinaryOp {
    k_Add,
    k_Sub,
    k_Mul,
    k_Div,
    k_Eq,
    k_NotEq,
    k_Lt,
    k_LtEq,
    k_Gt,
    k_GtEq,
    k_And,
    k_Or,
};

enum class UnaryOp {
    k_Neg, // unary minus
    k_Not,
};

enum class ExprKind {
    k_Literal,
    k_Column,
    k_Unary,
    k_Binary,
};

// Expressions form a tree of owning pointers. `kind` lets the executor dispatch
// with a static_cast instead of RTTI.
struct Expr {
    explicit Expr(ExprKind k)
        : kind(k)
    {
    }
    virtual ~Expr() = default;
    ExprKind kind;
};

using ExprPtr = std::unique_ptr<Expr>;

struct LiteralExpr : Expr {
    explicit LiteralExpr(Value v)
        : Expr(ExprKind::k_Literal)
        , value(std::move(v))
    {
    }
    Value value;
};

struct ColumnExpr : Expr {
    explicit ColumnExpr(std::string n)
        : Expr(ExprKind::k_Column)
        , name(std::move(n))
    {
    }
    std::string name;
};

struct UnaryExpr : Expr {
    UnaryExpr(UnaryOp o, ExprPtr e)
        : Expr(ExprKind::k_Unary)
        , op(o)
        , operand(std::move(e))
    {
    }
    UnaryOp op;
    ExprPtr operand;
};

struct BinaryExpr : Expr {
    BinaryExpr(BinaryOp o, ExprPtr l, ExprPtr r)
        : Expr(ExprKind::k_Binary)
        , op(o)
        , left(std::move(l))
        , right(std::move(r))
    {
    }
    BinaryOp op;
    ExprPtr left;
    ExprPtr right;
};

// ---- Statements ----

struct CreateTableStmt {
    std::string table;
    std::vector<Column> columns;
    std::optional<std::string> primaryKey; // column declared INTEGER PRIMARY KEY
};

struct InsertStmt {
    std::string table;
    std::optional<std::vector<std::string>> columns; // nullopt == all columns
    std::vector<ExprPtr> values;
};

struct SelectStmt {
    bool star = false;                // SELECT *
    std::vector<std::string> columns; // used when !star
    std::string table;
    ExprPtr where; // may be null
};

struct UpdateStmt {
    std::string table;
    std::vector<std::pair<std::string, ExprPtr>> assignments;
    ExprPtr where; // may be null
};

struct DeleteStmt {
    std::string table;
    ExprPtr where; // may be null
};

struct DropTableStmt {
    std::string table;
};

using Statement = std::variant<CreateTableStmt, InsertStmt, SelectStmt,
    UpdateStmt, DeleteStmt, DropTableStmt>;

} // namespace Swickle
