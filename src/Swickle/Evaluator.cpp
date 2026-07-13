#include "Swickle/Evaluator.h"

#include "Swickle/SqlError.h"

#include <optional>
#include <string>

namespace Swickle {

int ColumnIndex(const std::vector<Column>& cols, const std::string& name)
{
    for (std::size_t i = 0; i < cols.size(); i++) {
        if (cols[i].name == name) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

namespace {

std::optional<bool> Truthy(const Value& v)
{
    switch (v.Type()) {
    case ValueType::k_Null:
        return std::nullopt;
    case ValueType::k_Integer:
        return v.AsInteger() != 0;
    case ValueType::k_Text:
        return !v.AsText().empty();
    }
    return std::nullopt;
}

// Total order used by comparisons: integers sort before text; NULL is handled
// by callers before this runs.
int Compare(const Value& a, const Value& b)
{
    auto rank = [](const Value& v) { return v.Type() == ValueType::k_Integer ? 0 : 1; };
    if (rank(a) != rank(b)) {
        return rank(a) < rank(b) ? -1 : 1;
    }
    if (a.Type() == ValueType::k_Integer) {
        if (a.AsInteger() < b.AsInteger())
            return -1;
        if (a.AsInteger() > b.AsInteger())
            return 1;
        return 0;
    }
    int c = a.AsText().compare(b.AsText());
    return c < 0 ? -1 : (c > 0 ? 1 : 0);
}

Value EvalArith(BinaryOp op, const Value& a, const Value& b)
{
    if (a.IsNull() || b.IsNull()) {
        return Value::Null();
    }
    if (a.Type() != ValueType::k_Integer || b.Type() != ValueType::k_Integer) {
        throw SqlError("arithmetic requires integer operands");
    }
    std::int64_t x = a.AsInteger();
    std::int64_t y = b.AsInteger();
    switch (op) {
    case BinaryOp::k_Add:
        return Value::Integer(x + y);
    case BinaryOp::k_Sub:
        return Value::Integer(x - y);
    case BinaryOp::k_Mul:
        return Value::Integer(x * y);
    case BinaryOp::k_Div:
        if (y == 0) {
            throw SqlError("division by zero");
        }
        return Value::Integer(x / y);
    default:
        throw SqlError("not an arithmetic operator");
    }
}

Value EvalCompare(BinaryOp op, const Value& a, const Value& b)
{
    if (a.IsNull() || b.IsNull()) {
        return Value::Null();
    }
    int c = Compare(a, b);
    bool r = false;
    switch (op) {
    case BinaryOp::k_Eq:
        r = c == 0;
        break;
    case BinaryOp::k_NotEq:
        r = c != 0;
        break;
    case BinaryOp::k_Lt:
        r = c < 0;
        break;
    case BinaryOp::k_LtEq:
        r = c <= 0;
        break;
    case BinaryOp::k_Gt:
        r = c > 0;
        break;
    case BinaryOp::k_GtEq:
        r = c >= 0;
        break;
    default:
        throw SqlError("not a comparison operator");
    }
    return Value::Integer(r ? 1 : 0);
}

Value EvalBinary(const BinaryExpr* b, const std::vector<Column>& cols,
    const std::vector<Value>& row)
{
    // Logical operators use three-valued logic and evaluate both sides.
    if (b->op == BinaryOp::k_And || b->op == BinaryOp::k_Or) {
        std::optional<bool> l = Truthy(Eval(b->left.get(), cols, row));
        std::optional<bool> r = Truthy(Eval(b->right.get(), cols, row));
        if (b->op == BinaryOp::k_And) {
            if (l == false || r == false)
                return Value::Integer(0);
            if (!l || !r)
                return Value::Null();
            return Value::Integer(1);
        }
        if (l == true || r == true)
            return Value::Integer(1);
        if (!l || !r)
            return Value::Null();
        return Value::Integer(0);
    }

    Value a = Eval(b->left.get(), cols, row);
    Value c = Eval(b->right.get(), cols, row);
    switch (b->op) {
    case BinaryOp::k_Add:
    case BinaryOp::k_Sub:
    case BinaryOp::k_Mul:
    case BinaryOp::k_Div:
        return EvalArith(b->op, a, c);
    default:
        return EvalCompare(b->op, a, c);
    }
}

} // namespace

Value Eval(const Expr* e, const std::vector<Column>& cols,
    const std::vector<Value>& row)
{
    switch (e->kind) {
    case ExprKind::k_Literal:
        return static_cast<const LiteralExpr*>(e)->value;
    case ExprKind::k_Column: {
        const auto* col = static_cast<const ColumnExpr*>(e);
        int idx = ColumnIndex(cols, col->name);
        if (idx < 0) {
            throw SqlError("no such column: " + col->name);
        }
        return row[static_cast<std::size_t>(idx)];
    }
    case ExprKind::k_Unary: {
        const auto* u = static_cast<const UnaryExpr*>(e);
        Value v = Eval(u->operand.get(), cols, row);
        if (u->op == UnaryOp::k_Neg) {
            if (v.IsNull())
                return Value::Null();
            if (v.Type() != ValueType::k_Integer) {
                throw SqlError("unary minus requires an integer");
            }
            return Value::Integer(-v.AsInteger());
        }
        std::optional<bool> t = Truthy(v);
        if (!t)
            return Value::Null();
        return Value::Integer(*t ? 0 : 1);
    }
    case ExprKind::k_Binary:
        return EvalBinary(static_cast<const BinaryExpr*>(e), cols, row);
    }
    return Value::Null();
}

bool WherePasses(const Expr* where, const std::vector<Column>& cols,
    const std::vector<Value>& row)
{
    if (where == nullptr) {
        return true;
    }
    std::optional<bool> t = Truthy(Eval(where, cols, row));
    return t.has_value() && *t;
}

} // namespace Swickle
