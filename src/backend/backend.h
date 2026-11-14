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
};

class LLVMBackend
{
public:
    explicit LLVMBackend(const Program& program);

    std::string generate_ir();

private:
    const Program& program_;
    std::unordered_map<std::string, const Function*> functions_;
    std::unordered_map<std::string, std::string> slots_;
    std::unordered_set<std::string> consts_;
    std::ostringstream allocas_;
    std::ostringstream body_;
    int temp_ = 0;
    const Function* current_function_ = nullptr;

    std::string next_temp();
    std::string slot_for(const std::string& name);

    void emit_function(std::ostringstream& out, const Function& function);
    bool emit_block(const std::vector<StmtPtr>& block);
    bool emit_statement(const Stmt& statement);
    Value emit_expr(const Expr& expr);
    Value emit_call(const CallExpr& call, bool as_statement);

    std::string as_i32(const Value& value);
    std::string as_bool(const Value& value);
};

}
