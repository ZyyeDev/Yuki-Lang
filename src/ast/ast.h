#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace yuki
{
enum class BinOp
{
    Add, Sub, Mul, Div, Mod,
    Lt, Le, Gt, Ge, Eq, Ne,
    And, Or
};

enum class UnaryOp
{
    Not
};

struct Expr
{
    int line = 0;
    int column = 0;
    virtual ~Expr() = default;
};
using ExprPtr = std::unique_ptr<Expr>;

struct IntExpr : Expr
{
    std::int32_t value;
    explicit IntExpr(std::int32_t v) : value(v) {}
};

struct BoolExpr : Expr
{
    bool value;
    explicit BoolExpr(bool v) : value(v) {}
};

struct NameExpr : Expr
{
    std::string name;
    explicit NameExpr(std::string n) : name(std::move(n)) {}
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
        : op(o), operand(std::move(operand)) {}
};

struct CallExpr : Expr
{
    std::string name;
    std::vector<ExprPtr> args;

    CallExpr(std::string n, std::vector<ExprPtr> a)
        : name(std::move(n)), args(std::move(a)) {}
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
    ExprPtr value;
    bool is_const;

    DeclStmt(std::string n, ExprPtr v, bool c)
        : name(std::move(n)), value(std::move(v)), is_const(c) {}
};

struct Function
{
    std::string name;
    std::vector<std::string> parameters;
    std::string return_type;
    std::vector<StmtPtr> body;
    int line = 1;
};

struct Program
{
    std::vector<Function> functions;
};

}
