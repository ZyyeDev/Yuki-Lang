#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace yuki
{
enum class Type
{
    I32, I64, F64, Bool, Str, Void,
    Array
};

enum class BinOp
{
    Add, Sub, Mul, Div, Mod,
    Lt, Le, Gt, Ge, Eq, Ne,
    And, Or,
    Concat
};

enum class UnaryOp
{
    Not
};

struct Expr
{
    int line = 0;
    int column = 0;
    Type type = Type::I32;
    virtual ~Expr() = default;
};
using ExprPtr = std::unique_ptr<Expr>;

struct IntExpr : Expr
{
    std::int32_t value;
    explicit IntExpr(std::int32_t v) : value(v) { type = Type::I32; }
};

struct BoolExpr : Expr
{
    bool value;
    explicit BoolExpr(bool v) : value(v) { type = Type::Bool; }
};

struct StringExpr : Expr
{
    std::string value;
    explicit StringExpr(std::string v) : value(std::move(v)) { type = Type::Str; }
};

struct NameExpr : Expr
{
    std::string name;
    explicit NameExpr(std::string n) : name(std::move(n)) { type = Type::I32; }
};

struct BinaryExpr : Expr
{
    BinOp op;
    ExprPtr left;
    ExprPtr right;

    BinaryExpr(BinOp op, ExprPtr l, ExprPtr r)
        : op(op), left(std::move(l)), right(std::move(r)) {}
};

struct UnaryExpr : Expr
{
    UnaryOp op;
    ExprPtr operand;

    UnaryExpr(UnaryOp o, ExprPtr operand)
        : op(o), operand(std::move(operand)) { type = Type::Bool; }
};

struct CallExpr : Expr
{
    std::string name;
    std::vector<ExprPtr> args;

    CallExpr(std::string n, std::vector<ExprPtr> a)
        : name(std::move(n)), args(std::move(a)) {}
};

struct ArrayLiteralExpr : Expr
{
    std::vector<ExprPtr> elements;
    Type element_type = Type::I32;

    explicit ArrayLiteralExpr(std::vector<ExprPtr> elems)
        : elements(std::move(elems))
    {
        if (!elements.empty())
        {
            element_type = elements[0]->type;
            type = Type::Array;
        }
    }
};

struct ArrayAccessExpr : Expr
{
    std::string name;
    ExprPtr index;

    ArrayAccessExpr(std::string n, ExprPtr i)
        : name(std::move(n)), index(std::move(i)) { type = Type::I32; }
};

struct RangeExpr : Expr
{
    ExprPtr start;
    ExprPtr end;
    bool inclusive = false;

    RangeExpr(ExprPtr s, ExprPtr e, bool inc)
        : start(std::move(s)), end(std::move(e)), inclusive(inc) {}
};

struct Stmt
{
    int line = 0;
    int column = 0;
    virtual ~Stmt() = default;
};
using StmtPtr = std::unique_ptr<Stmt>;

struct ReturnStmt : Stmt
{
    ExprPtr value;
    explicit ReturnStmt(ExprPtr v) : value(std::move(v)) {}
};

struct AssignStmt : Stmt
{
    std::string name;
    ExprPtr value;

    AssignStmt(std::string n, ExprPtr v)
        : name(std::move(n)), value(std::move(v)) {}
};

struct ArrayAssignStmt : Stmt
{
    std::string name;
    ExprPtr index;
    ExprPtr value;

    ArrayAssignStmt(std::string n, ExprPtr i, ExprPtr v)
        : name(std::move(n)), index(std::move(i)), value(std::move(v)) {}
};

struct ExprStmt : Stmt
{
    ExprPtr value;
    explicit ExprStmt(ExprPtr v) : value(std::move(v)) {}
};

struct IfStmt : Stmt
{
    ExprPtr condition;
    std::vector<StmtPtr> then_branch;
    std::vector<StmtPtr> else_branch;

    IfStmt(ExprPtr cond, std::vector<StmtPtr> then_b, std::vector<StmtPtr> else_b)
        : condition(std::move(cond)), then_branch(std::move(then_b)), else_branch(std::move(else_b)) {}
};

struct WhileStmt : Stmt
{
    ExprPtr condition;
    std::vector<StmtPtr> body;

    WhileStmt(ExprPtr cond, std::vector<StmtPtr> b)
        : condition(std::move(cond)), body(std::move(b)) {}
};

struct DeclStmt : Stmt
{
    std::string name;
    Type type;
    ExprPtr value;
    bool is_const;

    DeclStmt(std::string n, Type t, ExprPtr v, bool c)
        : name(std::move(n)), type(t), value(std::move(v)), is_const(c) {}
};

struct ArrayDeclStmt : Stmt
{
    std::string name;
    std::int32_t size;
    bool is_const;

    ArrayDeclStmt(std::string n, std::int32_t s, bool c)
        : name(std::move(n)), size(s), is_const(c) {}
};

struct Function
{
    std::string name;
    std::vector<std::pair<std::string, Type>> parameters;
    Type return_type = Type::Void;
    std::vector<StmtPtr> body;
    int line = 1;
};

struct Program
{
    std::vector<Function> functions;
};

}

