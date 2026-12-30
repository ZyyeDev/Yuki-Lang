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
    I32, I64, F32, F64, Bool, Str, Void, Array, Ptr, Struct, Callback
};

struct Signature;
using Callback = std::shared_ptr<const Signature>;

struct TypeSpec
{
    Type type = Type::I32;
    Type pointee = Type::I32;
    std::string struct_name;
    Callback callback = {};
};

struct Signature
{
    std::vector<TypeSpec> params;
    TypeSpec result;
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

struct FloatExpr : Expr
{
    double value;
    explicit FloatExpr(double v) : value(v) { type = Type::F64; }
};

struct CastExpr : Expr
{
    ExprPtr operand;
    CastExpr(Type target, ExprPtr value) : operand(std::move(value)) { type = target; }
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

struct AddressOfExpr : Expr
{
    ExprPtr operand;

    explicit AddressOfExpr(ExprPtr operand)
        : operand(std::move(operand)) {}
};

struct DerefExpr : Expr
{
    ExprPtr pointer;
    std::string member;

    DerefExpr(ExprPtr p, std::string m)
        : pointer(std::move(p)), member(std::move(m)) {}
};

struct CallExpr : Expr
{
    std::string module;
    std::string name;
    std::string struct_name;
    std::vector<ExprPtr> args;

    CallExpr(std::string m, std::string n, std::vector<ExprPtr> a)
        : module(std::move(m)), name(std::move(n)), args(std::move(a)) {}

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

struct StructLiteralExpr : Expr
{
    std::string struct_name;
    std::vector<ExprPtr> fields;

    StructLiteralExpr(std::string n, std::vector<ExprPtr> f)
        : struct_name(std::move(n)), fields(std::move(f)) { type = Type::Struct; }
};

struct StructAccessExpr : Expr
{
    ExprPtr object;
    std::string field;

    StructAccessExpr(ExprPtr o, std::string f)
        : object(std::move(o)), field(std::move(f)) {}
};

struct MethodCallExpr : Expr
{
    ExprPtr object;
    std::string method;
    std::vector<ExprPtr> args;

    MethodCallExpr(ExprPtr o, std::string m, std::vector<ExprPtr> a)
        : object(std::move(o)), method(std::move(m)), args(std::move(a)) { type = Type::I32; }
};

struct NullExpr : Expr
{
    explicit NullExpr() { type = Type::Ptr; }
};

struct IncDecExpr : Expr
{
    enum class Op
    {
        PreInc,
        PreDec,
        PostInc,
        PostDec
    };
    ExprPtr operand;
    Op op;

    IncDecExpr(ExprPtr o, Op op) : operand(std::move(o)), op(op) { type = Type::I32; }
};

struct EnumVariant
{
    std::string name;
    int value = 0;
};

struct EnumDef
{
    std::string name;
    std::vector<EnumVariant> variants;
};

struct EnumVariantExpr : Expr
{
    std::string enum_name;
    std::string variant_name;
    int value = 0;

    EnumVariantExpr(std::string e, std::string v, int val)
        : enum_name(std::move(e)), variant_name(std::move(v)), value(val)
    {
        type = Type::I32;
    }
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

enum class AssignOp
{
    Assign,
    AddAssign,
    SubAssign,
    MulAssign,
    DivAssign,
    ModAssign
};

struct AssignStmt : Stmt
{
    std::string name;
    AssignOp op = AssignOp::Assign;
    ExprPtr value;

    AssignStmt(std::string n, AssignOp o, ExprPtr v)
        : name(std::move(n)), op(o), value(std::move(v)) {}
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
    std::string loop_label;
    std::string body_label;
    std::string end_label;

    WhileStmt(ExprPtr cond, std::vector<StmtPtr> b, std::string l, std::string bl, std::string el)
        : condition(std::move(cond)), body(std::move(b)), loop_label(std::move(l)),
          body_label(std::move(bl)), end_label(std::move(el)) {}
};

struct ForStmt : Stmt
{
    std::string var;
    ExprPtr start;
    ExprPtr end;
    ExprPtr step;
    std::vector<StmtPtr> body;
    std::string loop_label;
    std::string body_label;
    std::string end_label;
    std::string inc_label;

    ForStmt(std::string v, ExprPtr s, ExprPtr e, ExprPtr st, std::vector<StmtPtr> b,
            std::string l, std::string bl, std::string el, std::string il)
        : var(std::move(v)), start(std::move(s)), end(std::move(e)), step(std::move(st)),
          body(std::move(b)), loop_label(std::move(l)), body_label(std::move(bl)),
          end_label(std::move(el)), inc_label(std::move(il)) {}
};

struct BreakStmt : Stmt
{
    std::string break_label;
    std::string continue_label;

    BreakStmt(std::string b, std::string c)
        : break_label(std::move(b)), continue_label(std::move(c)) {}
};

struct ContinueStmt : Stmt
{
    std::string continue_label;

    explicit ContinueStmt(std::string c)
        : continue_label(std::move(c)) {}
};

struct ForInStmt : Stmt
{
    std::string var;
    std::string index_var;
    std::string array_name;
    std::vector<StmtPtr> body;
    std::string loop_label;
    std::string body_label;
    std::string end_label;
    std::string inc_label;

    ForInStmt(std::string v, std::string iv, std::string a, std::vector<StmtPtr> b,
              std::string l, std::string bl, std::string el, std::string il)
        : var(std::move(v)), index_var(std::move(iv)), array_name(std::move(a)),
          body(std::move(b)), loop_label(std::move(l)), body_label(std::move(bl)),
          end_label(std::move(el)), inc_label(std::move(il)) {}
};

struct IncludeStmt : Stmt
{
    std::string path;

    explicit IncludeStmt(std::string p)
        : path(std::move(p)) {}
};

struct TryStmt : Stmt
{
    std::vector<StmtPtr> try_body;
    std::string catch_var;
    std::vector<StmtPtr> catch_body;

    TryStmt(std::vector<StmtPtr> t, std::string c, std::vector<StmtPtr> cb)
        : try_body(std::move(t)), catch_var(std::move(c)), catch_body(std::move(cb)) {}
};

struct ThrowStmt : Stmt
{
    ExprPtr value;

    explicit ThrowStmt(ExprPtr v)
        : value(std::move(v)) {}
};

struct MatchCase : Expr
{
    ExprPtr value;     // matched value (null = default/_)
    std::vector<StmtPtr> body;

    MatchCase(ExprPtr v, std::vector<StmtPtr> b)
        : value(std::move(v)), body(std::move(b)) {}
};

struct MatchStmt : Stmt
{
    ExprPtr subject;
    std::vector<MatchCase> cases;

    MatchStmt(ExprPtr s, std::vector<MatchCase> c)
        : subject(std::move(s)), cases(std::move(c)) {}
};

struct DeclStmt : Stmt
{
    std::string name;
    Type type;
    Type pointee = Type::I32;
    std::string struct_name;
    ExprPtr value;
    bool is_const;
    bool has_type = false;
    Callback callback = {};

    DeclStmt(std::string n, Type t, Type p, std::string s, ExprPtr v, bool c)
        : name(std::move(n)), type(t), pointee(p), struct_name(std::move(s)), value(std::move(v)), is_const(c) {}
};

struct ArrayDeclStmt : Stmt
{
    std::string name;
    std::int32_t size;
    bool is_const;

    ArrayDeclStmt(std::string n, std::int32_t s, bool c)
        : name(std::move(n)), size(s), is_const(c) {}
};

struct DerefAssignStmt : Stmt
{
    ExprPtr pointer;
    std::string member;
    ExprPtr value;

    DerefAssignStmt(ExprPtr p, std::string m, ExprPtr v)
        : pointer(std::move(p)), member(std::move(m)), value(std::move(v)) {}
};

struct Function
{
    std::string name;
    bool exported = false;
    struct Parameter
    {
        std::string name;
        Type type;
        Type pointee = Type::I32;
        std::string struct_name;
        Callback callback = {};
    };
    std::vector<Parameter> parameters;
    Type return_type = Type::Void;
    Type return_pointee = Type::I32;
    std::string return_struct_name;
    Callback return_callback = {};
    std::vector<StmtPtr> body;
    int line = 1;

    Function() = default;
    Function(const Function&) = delete;
    Function& operator=(const Function&) = delete;
    Function(Function&&) = default;
    Function& operator=(Function&&) = default;
};

struct ExternFuncDecl : Stmt
{
    std::string name;
    std::vector<Function::Parameter> parameters;
    Type return_type = Type::Void;
    std::string struct_name;
    Type return_pointee = Type::I32;
    Callback return_callback = {};

    ExternFuncDecl(std::string n, std::vector<Function::Parameter> p, Type t, std::string s)
        : name(std::move(n)), parameters(std::move(p)), return_type(t), struct_name(std::move(s)) {}
};

struct StructField
{
    std::string name;
    Type type;
    std::string struct_name;
    bool has_default = false;
    std::int32_t default_value = 0;
    Type pointee = Type::I32;
    double default_float = 0.0;
};

struct StructDef
{
    std::string name;
    std::vector<StructField> fields;
};

struct Program
{
    std::vector<Function> functions;
    std::vector<StructDef> structs;
    std::vector<EnumDef> enums;
    std::vector<IncludeStmt> includes;
    std::vector<ExternFuncDecl> externs;

    Program() = default;
    Program(const Program&) = delete;
    Program& operator=(const Program&) = delete;
    Program(Program&&) = default;
    Program& operator=(Program&&) = default;
};

struct ModuleFunction
{
    std::string name;
    std::vector<Type> param_types;
    Type return_type = Type::I32;
    std::string llvm_name;
};

struct Module
{
    std::string name;
    std::vector<ModuleFunction> functions;
};

bool is_builtin_module(const std::string& name);
const Module* find_module(const std::string& name);
const ModuleFunction* find_module_func(const std::string& module_name, const std::string& func_name);

bool is_builtin_struct(const std::string& name);
const StructDef* find_struct(const Program& program, const std::string& name);
const EnumDef* find_enum(const Program& program, const std::string& name);

}

