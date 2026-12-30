#pragma once

#include "../ast/ast.h"
#include "../error/error.h"

#include <string>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace yuki
{

struct Value
{
    std::string ir;
    bool is_bool = false;
    Type type = Type::I32;
    Type pointee = Type::I32;
    std::string struct_name;
    Callback callback = {};
};

class LLVMBackend
{
public:
    explicit LLVMBackend(const Program& program);

    std::string generate_ir();

private:
    const Program& program_;
    std::unordered_map<std::string, Callback> functions_;
    std::unordered_map<std::string, Callback> callback_vars_;
    std::unordered_map<std::string, std::string> slots_;
    std::unordered_map<std::string, Type> types_;
    std::unordered_map<std::string, Type> pointee_types_;
    std::unordered_map<std::string, std::string> struct_names_;
    std::unordered_map<std::string, std::string> strings_;
    std::unordered_set<std::string> consts_;
    std::ostringstream allocas_;
    std::ostringstream body_;
    std::ostringstream struct_types_;
    int temp_ = 0;
    int string_temp_ = 0;
    int label_temp_ = 0;
    const Function* current_function_ = nullptr;
    std::vector<std::pair<std::string, std::string>> jmp_buf_stack_;

    std::string next_temp();
    std::string slot_for(const std::string& name, Type type, Type pointee);
    std::string llvm_type_name(Type type, Type pointee, const std::string& struct_name = "");
    std::string llvm_ptr_type(Type type, Type pointee, const std::string& struct_name = "");
    void emit_struct_types(std::ostringstream& out);
    void collect_strings(const Program& program);
    void collect_strings_from_block(const std::vector<StmtPtr>& block);
    void collect_strings_from_stmt(const Stmt& stmt);
    void collect_strings_from_expr(const Expr& expr);

    void emit_function(std::ostringstream& out, const Function& function);
    bool emit_block(const std::vector<StmtPtr>& block);
    bool emit_statement(const Stmt& statement);
    Value emit_expr(const Expr& expr, bool allow_callback = false);
    Value emit_value(const Expr& expr);
    Value member_address(const Expr& object, const std::string& member, int line, int column, bool write);
    Value load_member(const Value& address);
    std::string coerce(Value value, const TypeSpec& type, int line, int column,
                       const std::string& diagnostic, bool allow_bool = false);
    std::string coerce_field(Value value, const TypeSpec& type, int line, int column);
    Value index_address(const std::string& name, const Expr& index, int line, int column, bool write);
    Value offset_pointer(Value pointer, Value index, bool subtract, int line, int column);
    void validate_type(const TypeSpec& type, int line, int column);
    Value emit_call(const CallExpr& call, bool as_statement);
    Value emit_module_call(const CallExpr& call);

    std::string as_i32(const Value& value);
    std::string as_bool(const Value& value);
};

}
