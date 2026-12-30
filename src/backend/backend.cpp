#include "backend.h"

#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>

#include "../error/error.h"

namespace yuki
{

Module fs_module()
{
    Module m;
    m.name = "fs";
    m.functions = {
        {"read", {Type::Str}, Type::Str, "fs_read"},
        {"write", {Type::Str, Type::Str}, Type::I32, "fs_write"},
        {"exists", {Type::Str}, Type::Bool, "fs_exists"},
        {"mkdir", {Type::Str}, Type::I32, "fs_mkdir"},
    };
    return m;
}

Module math_module()
{
    Module m;
    m.name = "math";
    m.functions = {
        {"sqrt", {Type::F64}, Type::F64, "math_sqrt"},
        {"sin", {Type::F64}, Type::F64, "math_sin"},
        {"cos", {Type::F64}, Type::F64, "math_cos"},
        {"abs", {Type::I32}, Type::I32, "math_abs"},
        {"pow", {Type::F64, Type::F64}, Type::F64, "math_pow"},
    };
    return m;
}

Module net_module()
{
    Module m;
    m.name = "net";
    m.functions = {
        {"socket", {Type::I32, Type::I32, Type::I32}, Type::I32, "net_socket"},
        {"connect", {Type::I32, Type::Str, Type::I32}, Type::I32, "net_connect"},
        {"send", {Type::I32, Type::Str, Type::I64, Type::I32}, Type::I64, "net_send"},
        {"recv", {Type::I32, Type::Str, Type::I64, Type::I32}, Type::I64, "net_recv"},
        {"close", {Type::I32}, Type::I32, "net_close"},
        {"http_get", {Type::Str}, Type::Str, "net_http_get"},
        {"http_post", {Type::Str, Type::Str}, Type::Str, "net_http_post"},
        {"bind", {Type::I32, Type::Str, Type::I32}, Type::I32, "net_bind"},
        {"listen", {Type::I32, Type::I32}, Type::I32, "net_listen"},
        {"accept", {Type::I32}, Type::I32, "net_accept"},
    };
    return m;
}

const std::vector<Module>& builtin_modules()
{
    static const std::vector<Module> mods = {fs_module(), math_module(), net_module()};
    return mods;
}

bool is_builtin_module(const std::string& name)
{
    for (const auto& mod : builtin_modules())
    {
        if (mod.name == name)
        {
            return true;
        }
    }
    return false;
}

const Module* find_module(const std::string& name)
{
    for (const auto& mod : builtin_modules())
    {
        if (mod.name == name)
        {
            return &mod;
        }
    }
    return nullptr;
}

const ModuleFunction* find_module_func(const std::string& module_name, const std::string& func_name)
{
    const Module* mod = find_module(module_name);
    if (!mod)
    {
        return nullptr;
    }
    for (const auto& fn : mod->functions)
    {
        if (fn.name == func_name)
        {
            return &fn;
        }
    }
    return nullptr;
}

bool is_builtin_struct(const std::string& name)
{
    return false;
}

const StructDef* find_struct(const Program& program, const std::string& name)
{
    for (const auto& s : program.structs)
    {
        if (s.name == name)
        {
            return &s;
        }
    }
    return nullptr;
}

const EnumDef* find_enum(const Program& program, const std::string& name)
{
    for (const auto& e : program.enums)
    {
        if (e.name == name)
        {
            return &e;
        }
    }
    return nullptr;
}

static bool same_type(const TypeSpec& a, const TypeSpec& b) {
    if (a.type != b.type) return false;
    if (a.type == Type::Ptr || a.type == Type::Array) {
        if (a.pointee != b.pointee) return false;
        if (a.pointee == Type::Struct && a.struct_name != b.struct_name) return false;
    }
    if (a.type == Type::Struct) return a.struct_name == b.struct_name;
    if (a.type != Type::Callback) return true;
    if (!a.callback || !b.callback) return false;
    if (!same_type(a.callback->result, b.callback->result)) return false;
    if (a.callback->params.size() != b.callback->params.size()) return false;
    for (std::size_t i = 0; i < a.callback->params.size(); ++i)
        if (!same_type(a.callback->params[i], b.callback->params[i])) return false;
    return true;
}

static TypeSpec value_type(const Value& v) {
    return {v.type, v.pointee, v.struct_name, v.callback};
}

static bool accepts(const TypeSpec& type, const Value& value) {
    return same_type(type, value_type(value)) ||
           (type.type == Type::Ptr && value.type == Type::Ptr && value.ir == "null");
}

void LLVMBackend::validate_type(const TypeSpec& type, int line, int column) {
    if ((type.type == Type::Struct ||
         ((type.type == Type::Ptr || type.type == Type::Array) && type.pointee == Type::Struct)) &&
        !find_struct(program_, type.struct_name))
        throw CompileError("unknown struct '" + type.struct_name + "'", line, column);
    if (type.callback) {
        for (const auto& param : type.callback->params)
            validate_type(param, line, column);
        validate_type(type.callback->result, line, column);
    }
}

LLVMBackend::LLVMBackend(const Program& program) : program_(program) {
    auto add = [&](const std::string& name, const std::vector<Function::Parameter>& params,
                   TypeSpec result, int line) {
        if (name == "print" || name == "printf" || name == "input")
            throw CompileError("'" + name + "' is a reserved name", line, 1);
        auto sig = std::make_shared<Signature>();
        for (const auto& p : params) {
            TypeSpec type{p.type, p.pointee, p.struct_name, p.callback};
            validate_type(type, line, 1);
            sig->params.push_back(std::move(type));
        }
        validate_type(result, line, 1);
        sig->result = std::move(result);
        if (!functions_.emplace(name, std::move(sig)).second)
            throw CompileError("duplicate function '" + name + "'", line, 1);
    };
    for (const auto& def : program_.structs)
        for (const auto& field : def.fields)
            validate_type({field.type, field.pointee, field.struct_name}, 1, 1);
    for (const auto& f : program_.functions)
        add(f.name, f.parameters, {f.return_type, f.return_pointee, f.return_struct_name, f.return_callback}, f.line);
    for (const auto& f : program_.externs)
        add(f.name, f.parameters, {f.return_type, f.return_pointee, f.struct_name, f.return_callback}, f.line);
}

std::string LLVMBackend::generate_ir() {
    std::ostringstream out;
    out << "; Generated by Yuki. Edit the .yuki source, not this file.\n";
    out << "source_filename = \"yuki-module\"\n\n";

    collect_strings(program_);
    for (const auto& [name, value] : strings_)
    {
        std::string escaped;
        std::size_t ir_size = 0;
        for (char c : value)
        {
            switch (c)
            {
                case '\\': escaped += "\\\\"; ir_size += 1; break;
                case '"': escaped += "\\22"; ir_size += 1; break;
                case '\n': escaped += "\\0A"; ir_size += 1; break;
                case '\t': escaped += "\\09"; ir_size += 1; break;
                case '\r': escaped += "\\0D"; ir_size += 1; break;
                case '\0': escaped += "\\00"; ir_size += 1; break;
                default: escaped += c; ir_size += 1; break;
            }
        }
        ir_size += 1;
        out << "  " << name << " = private unnamed_addr constant [" << ir_size << " x i8] c\""
            << escaped << "\\00\"\n";
    }

    out << "\n@.yuki_fmt_i32 = private unnamed_addr constant [4 x i8] c\"%d\\0A\\00\"\n";
    out << "@.yuki_fmt_i64 = private unnamed_addr constant [6 x i8] c\"%lld\\0A\\00\"\n";
    out << "@.yuki_fmt_f64 = private unnamed_addr constant [4 x i8] c\"%f\\0A\\00\"\n";
    out << "@.yuki_fmt_str = private unnamed_addr constant [4 x i8] c\"%s\\0A\\00\"\n";
    out << "declare i32 @printf(i8*, ...)\n";
    out << "declare i64 @strlen(i8*)\n";
    out << "declare i32 @strcmp(i8*, i8*)\n";
    out << "declare i8* @malloc(i64)\n";
    out << "declare i32 @sprintf(i8*, i8*, ...)\n";
    out << "declare i8* @yuki_tostring(i32)\n";
    out << "declare i8* @fgets(i8*, i32, i8*)\n";
    out << "@.stdin = external global i8*\n";
    out << "@.yuki_fmt_input = private unnamed_addr constant [3 x i8] c\"%s\\00\"\n";
    out << "declare i32 @scanf(i8*, ...)\n";
    out << "declare i32 @net_socket(i32, i32, i32)\n";
    out << "declare i32 @net_connect(i32, i8*, i32)\n";
    out << "declare i64 @net_send(i32, i8*, i64, i32)\n";
    out << "declare i64 @net_recv(i32, i8*, i64, i32)\n";
    out << "declare i32 @net_close(i32)\n";
    out << "declare i8* @net_http_get(i8*)\n";
    out << "declare i8* @net_http_post(i8*, i8*)\n";
    out << "declare i32 @net_bind(i32, i8*, i32)\n";
    out << "declare i32 @net_listen(i32, i32)\n";
    out << "declare i32 @net_accept(i32)\n";
    out << "declare i8* @fopen(i8*, i8*)\n";
    out << "declare i32 @fclose(i8*)\n";
    out << "declare i32 @fs_exists(i8*)\n";
    out << "declare i64 @fread(i8*, i64, i64, i8*)\n";
    out << "declare i64 @fwrite(i8*, i64, i64, i8*)\n";
    out << "declare i32 @fseek(i8*, i64, i32)\n";
    out << "declare i64 @ftell(i8*)\n";
    out << "declare void @rewind(i8*)\n";
    out << "declare i32 @fs_mkdir(i8*)\n";
    out << "declare double @sqrt(double)\n";
    out << "declare double @sin(double)\n";
    out << "declare double @cos(double)\n";
    out << "declare i32 @abs(i32)\n";
    out << "declare double @pow(double, double)\n";
    out << "declare i32 @atoi(i8*)\n";
    out << "declare i8* @realloc(i8*, i64)\n";
    out << "declare void @memcpy(i8*, i8*, i64)\n";
    out << "@.yuki_fs_mode_r = private unnamed_addr constant [2 x i8] c\"r\\00\"\n";
    out << "@.yuki_fs_mode_w = private unnamed_addr constant [2 x i8] c\"w\\00\"\n";
    out << "@.yuki_fmt_cat = private unnamed_addr constant [5 x i8] c\"%s%s\\00\"\n";
    out << "@.yuki_fmt_tostring = private unnamed_addr constant [3 x i8] c\"%d\\00\"\n\n";

    emit_struct_types(out);

    for (const auto& ext : program_.externs)
    {
        out << "declare " << llvm_type_name(ext.return_type, ext.return_pointee, ext.struct_name) << " @" << ext.name << "(";
        for (std::size_t i = 0; i < ext.parameters.size(); ++i)
        {
            if (i)
            {
                out << ", ";
            }
            out << llvm_type_name(ext.parameters[i].type, ext.parameters[i].pointee, ext.parameters[i].struct_name);
        }
        out << ")\n";
    }
    out << "\n";

    for (const auto& function : program_.functions)
    {
        emit_function(out, function);
    }

    return out.str();
}

std::string LLVMBackend::next_temp() {
    return "%v" + std::to_string(temp_++);
}

std::string LLVMBackend::slot_for(const std::string& name, Type type, Type pointee) {
    auto it = slots_.find(name);
    if (it != slots_.end())
    {
        return it->second;
    }

    std::string struct_name = struct_names_[name];
    std::string llvm_type = llvm_type_name(type, pointee, struct_name);

    const std::string slot = "%" + name + ".addr";
    allocas_ << "  " << slot << " = alloca " << llvm_type << "\n";
    if (type == Type::Str || type == Type::Array || type == Type::Ptr || type == Type::Callback)
    {
        allocas_ << "  store " << llvm_type_name(type, pointee, struct_name) << " null, " << llvm_ptr_type(type, pointee, struct_name) << " " << slot << "\n";
    }
    else if (type == Type::Struct)
    {
        allocas_ << "  store " << llvm_type_name(type, pointee, struct_name) << " zeroinitializer, " << llvm_ptr_type(type, pointee, struct_name) << " " << slot << "\n";
    }
    else
    {
        if (type == Type::F64)
        {
            allocas_ << "  store " << llvm_type << " 0.0, " << llvm_ptr_type(type, pointee, struct_name) << " " << slot << "\n";
        }
        else
        {
            allocas_ << "  store " << llvm_type << " 0, " << llvm_ptr_type(type, pointee, struct_name) << " " << slot << "\n";
        }
    }
    slots_[name] = slot;
    return slot;
}

std::string LLVMBackend::llvm_type_name(Type type, Type pointee, const std::string& struct_name) {
    switch (type)
    {
        case Type::I32: return "i32";
        case Type::I64: return "i64";
        case Type::F64: return "double";
        case Type::Bool: return "i1";
        case Type::Str: return "i8*";
        case Type::Array: return "i8*";
        case Type::Ptr: return llvm_type_name(pointee, pointee, struct_name) + "*";
        case Type::Callback: return "ptr";
        case Type::Struct: return "%" + struct_name;
        case Type::Void: return "void";
    }
    return "i32";
}

std::string LLVMBackend::llvm_ptr_type(Type type, Type pointee, const std::string& struct_name) {
    switch (type)
    {
        case Type::I32: return "i32*";
        case Type::I64: return "i64*";
        case Type::F64: return "double*";
        case Type::Bool: return "i1*";
        case Type::Str: return "i8**";
        case Type::Array: return "i8**";
        case Type::Ptr: return llvm_type_name(pointee, pointee, struct_name) + "*" + "*";
        case Type::Callback: return "ptr";
        case Type::Struct: return "%" + struct_name + "*";
        case Type::Void: return "void*";
    }
    return "i32*";
}

void LLVMBackend::emit_struct_types(std::ostringstream& out) {
    for (const auto& def : program_.structs)
    {
        out << "  %" << def.name << " = type { ";
        for (std::size_t i = 0; i < def.fields.size(); ++i)
        {
            if (i)
            {
                out << ", ";
            }
            const auto& field = def.fields[i];
            out << llvm_type_name(field.type, field.pointee, field.struct_name);
        }
        out << " }\n";
    }
    out << "\n";
}

std::string LLVMBackend::as_i32(const Value& value) {
    if (value.is_bool || value.type == Type::Bool)
    {
        const std::string result = next_temp();
        body_ << "  " << result << " = zext i1 " << value.ir << " to i32\n";
        return result;
    }
    if (value.type == Type::I64)
    {
        const std::string result = next_temp();
        body_ << "  " << result << " = trunc i64 " << value.ir << " to i32\n";
        return result;
    }
    return value.ir;
}

std::string LLVMBackend::as_bool(const Value& value) {
    if (value.is_bool)
    {
        return value.ir;
    }
    const std::string result = next_temp();
    if (value.type == Type::Ptr)
        body_ << "  " << result << " = icmp ne ptr " << value.ir << ", null\n";
    else
        body_ << "  " << result << " = icmp ne i32 " << value.ir << ", 0\n";
    return result;
}

void LLVMBackend::collect_strings(const Program& program) {
    for (const auto& function : program.functions)
    {
        collect_strings_from_block(function.body);
    }
}

void LLVMBackend::collect_strings_from_block(const std::vector<StmtPtr>& block) {
    for (const auto& stmt : block)
    {
        collect_strings_from_stmt(*stmt);
    }
}

void LLVMBackend::collect_strings_from_stmt(const Stmt& stmt) {
    if (const auto* decl = dynamic_cast<const DeclStmt*>(&stmt))
    {
        collect_strings_from_expr(*decl->value);
    }
    else if (const auto* assign = dynamic_cast<const AssignStmt*>(&stmt))
    {
        collect_strings_from_expr(*assign->value);
    }
    else if (const auto* arr_assign = dynamic_cast<const ArrayAssignStmt*>(&stmt))
    {
        collect_strings_from_expr(*arr_assign->index);
        collect_strings_from_expr(*arr_assign->value);
    }
    else if (const auto* deref_assign = dynamic_cast<const DerefAssignStmt*>(&stmt))
    {
        collect_strings_from_expr(*deref_assign->pointer);
        collect_strings_from_expr(*deref_assign->value);
    }
    else if (const auto* expr = dynamic_cast<const ExprStmt*>(&stmt))
    {
        collect_strings_from_expr(*expr->value);
    }
    else if (const auto* ret = dynamic_cast<const ReturnStmt*>(&stmt))
    {
        if (ret->value)
        {
            collect_strings_from_expr(*ret->value);
        }
    }
    else if (const auto* if_stmt = dynamic_cast<const IfStmt*>(&stmt))
    {
        collect_strings_from_expr(*if_stmt->condition);
        collect_strings_from_block(if_stmt->then_branch);
        collect_strings_from_block(if_stmt->else_branch);
    }
    else if (const auto* while_stmt = dynamic_cast<const WhileStmt*>(&stmt))
    {
        collect_strings_from_expr(*while_stmt->condition);
        collect_strings_from_block(while_stmt->body);
    }
    else if (const auto* for_stmt = dynamic_cast<const ForStmt*>(&stmt))
    {
        collect_strings_from_expr(*for_stmt->start);
        collect_strings_from_expr(*for_stmt->end);
        collect_strings_from_expr(*for_stmt->step);
        collect_strings_from_block(for_stmt->body);
    }
    else if (const auto* for_in_stmt = dynamic_cast<const ForInStmt*>(&stmt))
    {
        collect_strings_from_block(for_in_stmt->body);
    }
    else if (const auto* try_stmt = dynamic_cast<const TryStmt*>(&stmt))
    {
        collect_strings_from_block(try_stmt->try_body);
        collect_strings_from_block(try_stmt->catch_body);
    }
    else if (const auto* throw_stmt = dynamic_cast<const ThrowStmt*>(&stmt))
    {
        collect_strings_from_expr(*throw_stmt->value);
    }
    else if (const auto* match_stmt = dynamic_cast<const MatchStmt*>(&stmt))
    {
        collect_strings_from_expr(*match_stmt->subject);
        for (const auto& match_case : match_stmt->cases)
        {
            if (match_case.value)
            {
                collect_strings_from_expr(*match_case.value);
            }
            for (const auto& stmt : match_case.body)
            {
                collect_strings_from_stmt(*stmt);
            }
        }
    }
}

void LLVMBackend::collect_strings_from_expr(const Expr& expr) {
    if (const auto* str = dynamic_cast<const StringExpr*>(&expr))
    {
        const std::string global_name = "@.str" + std::to_string(string_temp_++);
        strings_[global_name] = str->value;
    }
    else if (const auto* binary = dynamic_cast<const BinaryExpr*>(&expr))
    {
        collect_strings_from_expr(*binary->left);
        collect_strings_from_expr(*binary->right);
    }
    else if (const auto* unary = dynamic_cast<const UnaryExpr*>(&expr))
    {
        collect_strings_from_expr(*unary->operand);
    }
    else if (const auto* call = dynamic_cast<const CallExpr*>(&expr))
    {
        for (const auto& arg : call->args)
        {
            collect_strings_from_expr(*arg);
        }
    }
    else if (const auto* array_access = dynamic_cast<const ArrayAccessExpr*>(&expr))
    {
        collect_strings_from_expr(*array_access->index);
    }
    else if (const auto* addr = dynamic_cast<const AddressOfExpr*>(&expr))
    {
        collect_strings_from_expr(*addr->operand);
    }
    else if (const auto* deref = dynamic_cast<const DerefExpr*>(&expr))
    {
        collect_strings_from_expr(*deref->pointer);
    }
    else if (const auto* method_call = dynamic_cast<const MethodCallExpr*>(&expr))
    {
        collect_strings_from_expr(*method_call->object);
        for (const auto& arg : method_call->args)
        {
            collect_strings_from_expr(*arg);
        }
    }
}

void LLVMBackend::emit_function(std::ostringstream& out, const Function& function) {
    current_function_ = &function;
    slots_.clear();
    types_.clear();
    pointee_types_.clear();
    struct_names_.clear();
    callback_vars_.clear();
    consts_.clear();
    allocas_.str("");
    allocas_.clear();
    body_.str("");
    body_.clear();
    temp_ = 0;

    for (std::size_t i = 0; i < function.parameters.size(); ++i)
    {
        const auto& param = function.parameters[i];
        if (slots_.count(param.name))
        {
            throw CompileError("duplicate parameter '" + param.name + "'", function.line, 1);
        }
        types_[param.name] = param.type;
        if (param.callback) callback_vars_[param.name] = param.callback;
        pointee_types_[param.name] = param.pointee;
        struct_names_[param.name] = param.struct_name;
        const std::string slot = slot_for(param.name, param.type, param.pointee);
        body_ << "  store " << llvm_type_name(param.type, param.pointee, param.struct_name) << " %arg" << i << ", " << llvm_ptr_type(param.type, param.pointee, param.struct_name) << " " << slot << "\n";
    }

    bool returned = emit_block(function.body);

    if (!returned)
    {
        if (function.return_type == Type::Void)
        {
            body_ << "  ret void\n";
        }
        else
        {
            throw CompileError("function '" + function.name +
                               "' must return an " + std::string(function.return_type == Type::I32 ? "i32" : "value") + " value on every path", function.line, 1);
        }
    }

    out << "define ";
    if (function.exported)
    {
        out << "ccc ";
    }
    out << llvm_type_name(function.return_type, function.return_pointee, function.return_struct_name);
    out << " @" << function.name << "(";

    for (std::size_t i = 0; i < function.parameters.size(); ++i)
    {
        if (i)
        {
            out << ", ";
        }
        out << llvm_type_name(function.parameters[i].type, function.parameters[i].pointee, function.parameters[i].struct_name) << " %arg" << i;
    }

    out << ") {\nentry:\n" << allocas_.str() << body_.str() << "}\n\n";
}

bool LLVMBackend::emit_block(const std::vector<StmtPtr>& block) {
    bool terminated = false;
    for (const auto& statement : block)
    {
        if (terminated)
        {
            throw CompileError("unreachable statement after return",
                               statement->line, statement->column);
        }
        terminated = emit_statement(*statement);
    }
    return terminated;
}

bool LLVMBackend::emit_statement(const Stmt& statement) {
    if (const auto* ret = dynamic_cast<const ReturnStmt*>(&statement))
    {
        if (current_function_->return_type == Type::Void)
        {
            if (ret->value)
            {
                throw CompileError("void function cannot return a value",
                                   ret->line, ret->column);
            }
            body_ << "  ret void\n";
        }
        else
        {
            if (!ret->value)
            {
                throw CompileError("function must return a value",
                                   ret->line, ret->column);
            }
            Value value = emit_expr(*ret->value, true);
            Type ret_type = current_function_->return_type;
            if ((ret_type == Type::Callback || value.type == Type::Callback) &&
                !same_type(value_type(value), {ret_type, current_function_->return_pointee,
                                              current_function_->return_struct_name, current_function_->return_callback}))
                throw CompileError("callback return type mismatch", ret->line, ret->column);
            if ((ret_type == Type::Ptr || value.type == Type::Ptr) &&
                !accepts({ret_type, current_function_->return_pointee, current_function_->return_struct_name}, value))
                throw CompileError("pointer return type mismatch", ret->line, ret->column);
            if ((ret_type == Type::Struct || value.type == Type::Struct) &&
                !same_type({ret_type, Type::I32, current_function_->return_struct_name}, value_type(value)))
                throw CompileError("struct return type mismatch", ret->line, ret->column);
            std::string ret_ir = value.ir;
            if (ret_type == Type::I64 && value.type == Type::I32)
            {
                const std::string coerced = next_temp();
                body_ << "  " << coerced << " = sext i32 " << value.ir << " to i64\n";
                ret_ir = coerced;
            }
            else if (ret_type == Type::I32 && value.type == Type::I64)
            {
                const std::string coerced = next_temp();
                body_ << "  " << coerced << " = trunc i64 " << value.ir << " to i32\n";
                ret_ir = coerced;
            }
            if (ret_type == Type::I32 && value.type == Type::Bool)
            {
                const std::string coerced = next_temp();
                body_ << "  " << coerced << " = zext i1 " << value.ir << " to i32\n";
                ret_ir = coerced;
            }
            body_ << "  ret " << llvm_type_name(ret_type, current_function_->return_pointee, current_function_->return_struct_name) << " " << ret_ir << "\n";
        }
        return true;
    }

    if (const auto* decl = dynamic_cast<const DeclStmt*>(&statement)){
        Value value = emit_expr(*decl->value, true);
        if (decl->type == Type::Callback || value.type == Type::Callback) {
            if (value.type != Type::Callback || (decl->has_type &&
                !same_type(value_type(value), {decl->type, decl->pointee, decl->struct_name, decl->callback})))
                throw CompileError("callback initializer type mismatch", decl->line, decl->column);
            if (slots_.count(decl->name))
                throw CompileError("duplicate local '" + decl->name + "'", decl->line, decl->column);
            types_[decl->name] = Type::Callback;
            callback_vars_[decl->name] = value.callback;
            const auto slot = slot_for(decl->name, Type::Callback, Type::I32);
            body_ << "  store ptr " << value.ir << ", ptr " << slot << "\n";
            if (decl->is_const) consts_.insert(decl->name);
            return false;
        }
        if (callback_vars_.count(decl->name))
            throw CompileError("duplicate local '" + decl->name + "'", decl->line, decl->column);
        // A callback or a forward call has its real result type here, not in the parser.
        bool infer_result = !decl->has_type && (value.type == Type::Ptr ||
                                                dynamic_cast<const CallExpr*>(decl->value.get()) ||
                                                dynamic_cast<const NameExpr*>(decl->value.get()) ||
                                                dynamic_cast<const StructAccessExpr*>(decl->value.get()));
        Type type = infer_result ? value.type : decl->type;
        Type pointee = infer_result ? value.pointee : decl->pointee;
        const auto& struct_name = infer_result ? value.struct_name : decl->struct_name;
        validate_type({type, pointee, struct_name}, decl->line, decl->column);
        if (type == Type::Ptr || value.type == Type::Ptr) {
            if (!accepts({type, pointee, struct_name}, value))
                throw CompileError("pointer initializer type mismatch", decl->line, decl->column);
            if (slots_.count(decl->name))
                throw CompileError("duplicate local '" + decl->name + "'", decl->line, decl->column);
        }
        if (type == Type::Struct || value.type == Type::Struct) {
            if (!same_type({type, pointee, struct_name}, value_type(value)))
                throw CompileError("struct initializer type mismatch", decl->line, decl->column);
            if (slots_.count(decl->name))
                throw CompileError("duplicate local '" + decl->name + "'", decl->line, decl->column);
        }
        types_[decl->name] = type;
        pointee_types_[decl->name] = pointee;
        struct_names_[decl->name] = struct_name;
        const std::string slot = slot_for(decl->name, type, pointee);
        std::string store_val = value.ir;
        Type store_type = value.type;
        if (value.type != type)
        {
            std::string coerced = next_temp();
            bool coerced_ok = false;
            if (type == Type::I64 && value.type == Type::I32)
            {
                body_ << "  " << coerced << " = sext i32 " << value.ir << " to i64\n";
                store_type = type;
                coerced_ok = true;
            }
            else if (type == Type::I64 && value.type == Type::Bool)
            {
                body_ << "  " << coerced << " = zext i1 " << value.ir << " to i64\n";
                store_type = type;
                coerced_ok = true;
            }
            else if (type == Type::F64 && value.type == Type::I32)
            {
                body_ << "  " << coerced << " = sitofp i32 " << value.ir << " to double\n";
                store_type = type;
                coerced_ok = true;
            }
            else if (type == Type::F64 && value.type == Type::I64)
            {
                body_ << "  " << coerced << " = sitofp i64 " << value.ir << " to double\n";
                store_type = type;
                coerced_ok = true;
            }
            else if (type == Type::F64 && value.type == Type::Bool)
            {
                const std::string zext = next_temp();
                body_ << "  " << zext << " = zext i1 " << value.ir << " to i64\n";
                body_ << "  " << coerced << " = sitofp i64 " << zext << " to double\n";
                store_type = type;
                coerced_ok = true;
            }
            else if (type == Type::I32 && value.type == Type::I64)
            {
                body_ << "  " << coerced << " = trunc i64 " << value.ir << " to i32\n";
                store_type = type;
                coerced_ok = true;
            }
            if (coerced_ok)
            {
                store_val = coerced;
            }
            else
            {
                store_type = value.type;
                types_[decl->name] = value.type;
                pointee_types_[decl->name] = value.pointee;
                struct_names_[decl->name] = value.struct_name;
            }
        }

        body_ << "  store " << llvm_type_name(store_type, pointee, struct_name) << " " << store_val << ", " << llvm_ptr_type(store_type, pointee, struct_name) << " " << slot << "\n";
        if (decl->is_const)
        {
            consts_.insert(decl->name);
        }
        return false;
    }

    if (const auto* arr_decl = dynamic_cast<const ArrayDeclStmt*>(&statement))
    {
        if (arr_decl->size < 0)
        {
            throw CompileError("array size cannot be negative", arr_decl->line, arr_decl->column);
        }
        types_[arr_decl->name] = Type::Array;
        pointee_types_[arr_decl->name] = Type::I32;
        const std::string slot = slot_for(arr_decl->name, Type::Array, Type::I32);
        // Arrays are heap blocks, the slot stores the address of the first element, so existing indexing
        // syntax remains unchanged while realloc always receives heap memory
        const std::int64_t bytes = (static_cast<std::int64_t>(arr_decl->size) + 1) * 4;
        const std::string allocation = next_temp();
        body_ << "  " << allocation << " = call i8* @malloc(i64 " << bytes << ")\n";
        const std::string base = next_temp();
        body_ << "  " << base << " = bitcast i8* " << allocation << " to i32*\n";
        body_ << "  store i32 " << arr_decl->size << ", i32* " << base << "\n";
        const std::string data = next_temp();
        body_ << "  " << data << " = getelementptr i32, i32* " << base << ", i32 1\n";
        const std::string data_i8 = next_temp();
        body_ << "  " << data_i8 << " = bitcast i32* " << data << " to i8*\n";
        body_ << "  store i8* " << data_i8 << ", i8** " << slot << "\n";
        if (arr_decl->is_const)
        {
            consts_.insert(arr_decl->name);
        }
        return false;
    }

    if (const auto* assign = dynamic_cast<const AssignStmt*>(&statement))
    {
        if (consts_.count(assign->name))
        {
            throw CompileError("cannot assign to const variable '" + assign->name + "'",
                               assign->line, assign->column);
        }
        auto cb = callback_vars_.find(assign->name);
        if (cb != callback_vars_.end()) {
            if (assign->op != AssignOp::Assign)
                throw CompileError("callbacks cannot be used with compound assignment", assign->line, assign->column);
            Value v = emit_expr(*assign->value, true);
            if (!same_type(value_type(v), {Type::Callback, Type::I32, "", cb->second}))
                throw CompileError("callback assignment type mismatch", assign->line, assign->column);
            body_ << "  store ptr " << v.ir << ", ptr " << slots_.at(assign->name) << "\n";
            return false;
        }
        Type var_type = types_[assign->name];
        Type var_pointee = pointee_types_[assign->name];
        const auto& var_struct_name = struct_names_[assign->name];
        const std::string slot = slot_for(assign->name, var_type, var_pointee);
        if (var_type == Type::Ptr || var_type == Type::Struct) {
            const std::string kind = var_type == Type::Ptr ? "pointer" : "struct";
            if (assign->op != AssignOp::Assign)
                throw CompileError(kind + " cannot be used with compound assignment", assign->line, assign->column);
            Value value = emit_expr(*assign->value);
            if (!accepts({var_type, var_pointee, var_struct_name}, value))
                throw CompileError(kind + " assignment type mismatch", assign->line, assign->column);
            body_ << "  store " << llvm_type_name(var_type, var_pointee, var_struct_name) << " " << value.ir
                  << ", " << llvm_ptr_type(var_type, var_pointee, var_struct_name) << " " << slot << "\n";
            return false;
        }

        const std::string load_val = next_temp();
        body_ << "  " << load_val << " = load " << llvm_type_name(var_type, var_pointee)
              << ", " << llvm_ptr_type(var_type, var_pointee) << " " << slot << "\n";

        std::string result_ir = load_val;
        Type result_type = var_type;
        if (assign->op != AssignOp::Assign)
        {
            Value value = emit_expr(*assign->value);

            if (assign->op == AssignOp::AddAssign)
            {
                const std::string result = next_temp();
                body_ << "  " << result << " = add " << llvm_type_name(var_type, var_pointee)
                      << " " << load_val << ", " << value.ir << "\n";
                result_ir = result;
            }
            else if (assign->op == AssignOp::SubAssign)
            {
                const std::string result = next_temp();
                body_ << "  " << result << " = sub " << llvm_type_name(var_type, var_pointee)
                      << " " << load_val << ", " << value.ir << "\n";
                result_ir = result;
            }
            else if (assign->op == AssignOp::MulAssign)
            {
                const std::string result = next_temp();
                body_ << "  " << result << " = mul " << llvm_type_name(var_type, var_pointee)
                      << " " << load_val << ", " << value.ir << "\n";
                result_ir = result;
            }
            else if (assign->op == AssignOp::DivAssign)
            {
                const std::string result = next_temp();
                body_ << "  " << result << " = sdiv " << llvm_type_name(var_type, var_pointee)
                      << " " << load_val << ", " << value.ir << "\n";
                result_ir = result;
            }
            else if (assign->op == AssignOp::ModAssign)
            {
                const std::string result = next_temp();
                body_ << "  " << result << " = srem " << llvm_type_name(var_type, var_pointee)
                      << " " << load_val << ", " << value.ir << "\n";
                result_ir = result;
            }
        }
        else
        {
            Value value = emit_expr(*assign->value);
            if (value.type == Type::Callback)
                throw CompileError("declare a callback with var or const first", assign->line, assign->column);
            if (value.type == Type::Ptr || value.type == Type::Struct)
                throw CompileError(value.type == Type::Ptr ? "pointer assignment type mismatch" : "struct assignment type mismatch",
                                   assign->line, assign->column);
            result_ir = value.ir;
            result_type = value.type;
        }

        std::string store_val = result_ir;
        if (result_type != var_type)
        {
            std::string coerced = next_temp();
            if (var_type == Type::I64 && result_type == Type::I32)
            {
                body_ << "  " << coerced << " = sext i32 " << result_ir << " to i64\n";
            }
            else if (var_type == Type::I32 && result_type == Type::I64)
            {
                body_ << "  " << coerced << " = trunc i64 " << result_ir << " to i32\n";
            }
            else if (var_type == Type::I32 && result_type == Type::Bool)
            {
                body_ << "  " << coerced << " = zext i1 " << result_ir << " to i32\n";
            }
            else
            {
                body_ << "  " << coerced << " = " << result_ir << "\n";
            }
            store_val = coerced;
        }
        body_ << "  store " << llvm_type_name(var_type, var_pointee) << " " << store_val
              << ", " << llvm_ptr_type(var_type, var_pointee) << " " << slot << "\n";
        return false;
    }

    if (const auto* arr_assign = dynamic_cast<const ArrayAssignStmt*>(&statement))
    {
        if (consts_.count(arr_assign->name))
        {
            throw CompileError("cannot assign to const array '" + arr_assign->name + "'",
                               arr_assign->line, arr_assign->column);
        }
        Value index_val = emit_expr(*arr_assign->index);
        const std::string index_ir = index_val.ir;
        Type index_type = index_val.type;
        Value value_val = emit_expr(*arr_assign->value);
        std::string value_ir = value_val.ir;
        Type value_type = value_val.type;
        const std::string slot = slot_for(arr_assign->name, Type::Array, Type::I32);
        const std::string ptr_slot = next_temp();
        body_ << "  " << ptr_slot << " = load i8*, i8** " << slot << "\n";
        const std::string data = next_temp();
        body_ << "  " << data << " = bitcast i8* " << ptr_slot << " to i32*\n";
        const std::string ptr = next_temp();
        std::string index_final = index_ir;
        if (index_type == Type::I64)
        {
            std::string truncated = next_temp();
            std::string trunc_line = "  " + truncated + " = trunc i64 " + index_ir + " to i32\n";
            body_ << trunc_line;
            index_final = truncated;
        }
        if (value_type == Type::I64)
        {
            std::string truncated = next_temp();
            std::string trunc_line = "  " + truncated + " = trunc i64 " + value_ir + " to i32\n";
            body_ << trunc_line;
            value_ir = truncated;
        }
        body_ << "  " << ptr << " = getelementptr i32, i32* " << data << ", i32 " << index_final << "\n";
        body_ << "  store i32 " << value_ir << ", i32* " << ptr << "\n";
        return false;
    }

    if (const auto* deref_assign = dynamic_cast<const DerefAssignStmt*>(&statement))
    {
        Value value = emit_expr(*deref_assign->value);
        Value field = member_address(*deref_assign->pointer, deref_assign->member,
                                     deref_assign->line, deref_assign->column, true);
        const auto store_val = coerce_field(value, value_type(field), deref_assign->line, deref_assign->column);
        body_ << "  store " << llvm_type_name(field.type, field.pointee, field.struct_name)
              << " " << store_val << ", " << llvm_ptr_type(field.type, field.pointee, field.struct_name)
              << " " << field.ir << "\n";
        return false;
    }

    if (const auto* expr = dynamic_cast<const ExprStmt*>(&statement))
    {
        if (const auto* call = dynamic_cast<const CallExpr*>(expr->value.get()))
        {
            if (call->name == "print")
            {
                if (call->args.size() != 1)
                {
                    throw CompileError("print expects exactly one argument",
                                       call->line, call->column);
                }
                const Value arg_value = emit_expr(*call->args[0]);
                Type arg_type = arg_value.type;
                if (arg_type == Type::I32 || arg_type == Type::Bool)
                {
                    const std::string print_value = as_i32(arg_value);
                    body_ << "  call i32 (i8*, ...) @printf("
                          << "i8* bitcast ([4 x i8]* @.yuki_fmt_i32 to i8*), i32 " << print_value << ")\n";
                }
                else if (arg_type == Type::I64)
                {
                    body_ << "  call i32 (i8*, ...) @printf("
                          << "i8* bitcast ([6 x i8]* @.yuki_fmt_i64 to i8*), i64 " << arg_value.ir << ")\n";
                }
                else if (arg_type == Type::F64)
                {
                    body_ << "  call i32 (i8*, ...) @printf("
                          << "i8* bitcast ([4 x i8]* @.yuki_fmt_f64 to i8*), double " << arg_value.ir << ")\n";
                }
                else if (arg_type == Type::Str)
                {
                    body_ << "  call i32 (i8*, ...) @printf("
                          << "i8* bitcast ([4 x i8]* @.yuki_fmt_str to i8*), i8* " << arg_value.ir << ")\n";
                }
                return false;
            }
            emit_call(*call, true);
            return false;
        }
        (void)emit_expr(*expr->value);
        return false;
    }

    if (const auto* if_stmt = dynamic_cast<const IfStmt*>(&statement))
    {
        const std::string cond = as_bool(emit_expr(*if_stmt->condition));
        const std::string then_label = "then_" + std::to_string(temp_++);
        const std::string else_label = "else_" + std::to_string(temp_++);
        const std::string end_label = "end_" + std::to_string(temp_++);

        body_ << "  br i1 " << cond << ", label %" << then_label << ", label %" << else_label << "\n";

        body_ << then_label << ":\n";
        const bool then_returns = emit_block(if_stmt->then_branch);
        if (!then_returns)
        {
            body_ << "  br label %" << end_label << "\n";
        }

        body_ << else_label << ":\n";
        const bool else_returns = emit_block(if_stmt->else_branch);
        if (!else_returns)
        {
            body_ << "  br label %" << end_label << "\n";
        }

        if (then_returns && else_returns)
        {
            return true;
        }

        body_ << end_label << ":\n";
        return false;
    }

    if (const auto* while_stmt = dynamic_cast<const WhileStmt*>(&statement))
    {
        const std::string loop_label = while_stmt->loop_label;
        const std::string body_label = while_stmt->body_label;
        const std::string end_label = while_stmt->end_label;

        body_ << "  br label %" << loop_label << "\n";

        body_ << loop_label << ":\n";
        const std::string cond = as_bool(emit_expr(*while_stmt->condition));
        body_ << "  br i1 " << cond << ", label %" << body_label << ", label %" << end_label << "\n";

        body_ << body_label << ":\n";
        const bool body_returns = emit_block(while_stmt->body);
        if (!body_returns)
        {
            body_ << "  br label %" << loop_label << "\n";
        }

        body_ << end_label << ":\n";
        return false;
    }

    if (const auto* for_stmt = dynamic_cast<const ForStmt*>(&statement))
    {
        const std::string loop_label = for_stmt->loop_label;
        const std::string body_label = for_stmt->body_label;
        const std::string end_label = for_stmt->end_label;
        const std::string inc_label = for_stmt->inc_label;

        const std::string start_val = emit_expr(*for_stmt->start).ir;
        const std::string end_val = emit_expr(*for_stmt->end).ir;
        const std::string step_val = emit_expr(*for_stmt->step).ir;

        
        const std::string slot = slot_for(for_stmt->var, Type::I32, Type::I32);
        types_[for_stmt->var] = Type::I32;
        pointee_types_[for_stmt->var] = Type::I32;
        body_ << "  store i32 " << start_val << ", i32* " << slot << "\n";
        body_ << "  br label %" << loop_label << "\n";

        body_ << loop_label << ":\n";
        const std::string var_val = next_temp();
        body_ << "  " << var_val << " = load i32, i32* " << slot << "\n";
        const std::string cond = next_temp();
        body_ << "  " << cond << " = icmp sle i32 " << var_val << ", " << end_val << "\n";
        body_ << "  br i1 " << cond << ", label %" << body_label << ", label %" << end_label << "\n";

        body_ << body_label << ":\n";
        const bool body_returns = emit_block(for_stmt->body);
        if (!body_returns)
        {
            body_ << "  br label %" << inc_label << "\n";
        }

        body_ << inc_label << ":\n";
        const std::string next_val = next_temp();
        body_ << "  " << next_val << " = add i32 " << var_val << ", " << step_val << "\n";
        body_ << "  store i32 " << next_val << ", i32* " << slot << "\n";
        body_ << "  br label %" << loop_label << "\n";

        body_ << end_label << ":\n";
        return false;
    }

    if (const auto* for_in_stmt = dynamic_cast<const ForInStmt*>(&statement))
    {
        const std::string loop_label = for_in_stmt->loop_label;
        const std::string body_label = for_in_stmt->body_label;
        const std::string end_label = for_in_stmt->end_label;
        const std::string inc_label = for_in_stmt->inc_label;

        if (!types_.count(for_in_stmt->array_name) || types_[for_in_stmt->array_name] != Type::Array)
        {
            throw CompileError("cannot iterate over non-array '" + for_in_stmt->array_name + "'",
                               for_in_stmt->line, for_in_stmt->column);
        }
        const std::string slot = slot_for(for_in_stmt->array_name, Type::Array, Type::I32);

        
        std::string index_slot;
        bool binds_index = !for_in_stmt->index_var.empty();
        if (binds_index)
        {
            index_slot = slot_for(for_in_stmt->var, Type::I32, Type::I32);
            types_[for_in_stmt->var] = Type::I32;
            pointee_types_[for_in_stmt->var] = Type::I32;
        }
        else
        {
            index_slot = "%" + for_in_stmt->array_name + ".idx";
            allocas_ << "  " << index_slot << " = alloca i32\n";
        }
        body_ << "  store i32 0, i32* " << index_slot << "\n";
        body_ << "  br label %" << loop_label << "\n";

        body_ << loop_label << ":\n";
        const std::string i_val = next_temp();
        body_ << "  " << i_val << " = load i32, i32* " << index_slot << "\n";
        const std::string data_i8 = next_temp();
        body_ << "  " << data_i8 << " = load i8*, i8** " << slot << "\n";
        const std::string data = next_temp();
        body_ << "  " << data << " = bitcast i8* " << data_i8 << " to i32*\n";
        const std::string header = next_temp();
        body_ << "  " << header << " = getelementptr i32, i32* " << data << ", i32 -1\n";
        const std::string len = next_temp();
        body_ << "  " << len << " = load i32, i32* " << header << "\n";
        const std::string cond = next_temp();
        body_ << "  " << cond << " = icmp slt i32 " << i_val << ", " << len << "\n";
        body_ << "  br i1 " << cond << ", label %" << body_label << ", label %" << end_label << "\n";

        body_ << body_label << ":\n";
        const std::string elem_ptr = next_temp();
        body_ << "  " << elem_ptr << " = getelementptr i32, i32* " << data << ", i32 " << i_val << "\n";
        const std::string elem_val = next_temp();
        body_ << "  " << elem_val << " = load i32, i32* " << elem_ptr << "\n";

        if (binds_index)
        {
            
            const std::string elem_slot = slot_for(for_in_stmt->index_var, Type::I32, Type::I32);
            types_[for_in_stmt->index_var] = Type::I32;
            pointee_types_[for_in_stmt->index_var] = Type::I32;
            body_ << "  store i32 " << elem_val << ", i32* " << elem_slot << "\n";
        }
        else
        {
            
            const std::string elem_slot = slot_for(for_in_stmt->var, Type::I32, Type::I32);
            types_[for_in_stmt->var] = Type::I32;
            pointee_types_[for_in_stmt->var] = Type::I32;
            body_ << "  store i32 " << elem_val << ", i32* " << elem_slot << "\n";
        }

        const bool body_returns = emit_block(for_in_stmt->body);
        if (!body_returns)
        {
            body_ << "  br label %" << inc_label << "\n";
        }

        body_ << inc_label << ":\n";
        const std::string next_i = next_temp();
        body_ << "  " << next_i << " = add i32 " << i_val << ", 1\n";
        body_ << "  store i32 " << next_i << ", i32* " << index_slot << "\n";
        body_ << "  br label %" << loop_label << "\n";

        body_ << end_label << ":\n";
        return false;
    }

    if (const auto* try_stmt = dynamic_cast<const TryStmt*>(&statement))
    {
        const std::string flag_var = "%try_flag_" + std::to_string(temp_++);
        allocas_ << "  " << flag_var << " = alloca i32\n";
        body_ << "  store i32 0, i32* " << flag_var << "\n";

        const std::string try_start_label = "try_start_" + std::to_string(label_temp_++);
        const std::string try_body_label = "try_body_" + std::to_string(label_temp_++);
        const std::string catch_label = "catch_" + std::to_string(label_temp_++);
        const std::string end_label = "end_try_" + std::to_string(label_temp_++);

        jmp_buf_stack_.push_back({flag_var, catch_label});

        body_ << "  br label %" << try_start_label << "\n";

        body_ << try_start_label << ":\n";
        const std::string flag_val = next_temp();
        body_ << "  " << flag_val << " = load i32, i32* " << flag_var << "\n";
        const std::string skip = next_temp();
        body_ << "  " << skip << " = icmp ne i32 " << flag_val << ", 0\n";
        body_ << "  br i1 " << skip << ", label %" << catch_label << ", label %" << try_body_label << "\n";

        body_ << try_body_label << ":\n";
        const bool try_returns = emit_block(try_stmt->try_body);
        if (!try_returns)
        {
            body_ << "  br label %" << end_label << "\n";
        }

        body_ << catch_label << ":\n";
        const std::string catch_slot = slot_for(try_stmt->catch_var, Type::I32, Type::I32);
        if (types_.count(try_stmt->catch_var) == 0)
        {
            types_[try_stmt->catch_var] = Type::I32;
            pointee_types_[try_stmt->catch_var] = Type::I32;
        }
        const std::string catch_flag_val = next_temp();
        body_ << "  " << catch_flag_val << " = load i32, i32* " << flag_var << "\n";
        body_ << "  store i32 " << catch_flag_val << ", i32* " << catch_slot << "\n";

        const bool catch_returns = emit_block(try_stmt->catch_body);
        if (!catch_returns)
        {
            body_ << "  br label %" << end_label << "\n";
        }

        body_ << end_label << ":\n";
        jmp_buf_stack_.pop_back();
        return false;
    }

    if (const auto* throw_stmt = dynamic_cast<const ThrowStmt*>(&statement))
    {
        Value val = emit_expr(*throw_stmt->value);
        if (jmp_buf_stack_.empty())
        {
            throw CompileError("throw outside of try/catch", throw_stmt->line, throw_stmt->column);
        }
        body_ << "  store i32 " << val.ir << ", i32* " << jmp_buf_stack_.back().first << "\n";
        body_ << "  br label %" << jmp_buf_stack_.back().second << "\n";
        body_ << "  unreachable\n";
        return false;
    }

    if (const auto* match_stmt = dynamic_cast<const MatchStmt*>(&statement))
    {
        const std::string match_done = "match_done_" + std::to_string(label_temp_++);
        Value subject_val = emit_expr(*match_stmt->subject);
        const std::string subject_ir = subject_val.ir;
        Type subject_type = subject_val.type;

        // precompute case labels so jumps reference them right
        std::vector<std::string> case_labels(match_stmt->cases.size());
        for (std::size_t i = 0; i < match_stmt->cases.size(); ++i)
        {
            case_labels[i] = "match_case_" + std::to_string(label_temp_++);
        }

        // jump to first case to end previous block
        body_ << "  br label %" << case_labels[0] << "\n";

        for (std::size_t i = 0; i < match_stmt->cases.size(); ++i)
        {
            const auto& match_case = match_stmt->cases[i];
            const std::string case_label = case_labels[i];
            const std::string body_label = case_label + "_body";
            const std::string next_case_label = (i + 1 < match_stmt->cases.size()) ? case_labels[i + 1] : match_done;

            body_ << case_label << ":\n";

            if (match_case.value)
            {
                Value case_val = emit_expr(*match_case.value);
                std::string case_ir = case_val.ir;
                Type case_type = case_val.type;

                std::string cmp_left = subject_ir;
                std::string cmp_right = case_ir;
                std::string cmp_type = llvm_type_name(subject_type, Type::I32);

                if (case_type == Type::I64 && subject_type == Type::I32)
                {
                    const std::string sexted = next_temp();
                    body_ << "  " << sexted << " = sext i32 " << subject_ir << " to i64\n";
                    cmp_left = sexted;
                    cmp_type = "i64";
                }
                else if (case_type == Type::I32 && subject_type == Type::I64)
                {
                    const std::string sexted = next_temp();
                    body_ << "  " << sexted << " = sext i32 " << case_ir << " to i64\n";
                    cmp_right = sexted;
                    cmp_type = "i64";
                }

                const std::string cmp_res = next_temp();
                body_ << "  " << cmp_res << " = icmp eq " << cmp_type << " " << cmp_left << ", " << cmp_right << "\n";
                body_ << "  br i1 " << cmp_res << ", label %" << body_label << ", label %" << next_case_label << "\n";

                body_ << body_label << ":\n";
                for (const auto& stmt : match_case.body)
                {
                    emit_statement(*stmt);
                }
                body_ << "  br label %" << match_done << "\n";
            }
            else
            {
                for (const auto& stmt : match_case.body)
                {
                    emit_statement(*stmt);
                }
                body_ << "  br label %" << match_done << "\n";
            }
        }

        body_ << match_done << ":\n";
        return false;
    }

    if (const auto* break_stmt = dynamic_cast<const BreakStmt*>(&statement))
    {
        body_ << "  br label %" << break_stmt->break_label << "\n";
        return false;
    }

    if (const auto* continue_stmt = dynamic_cast<const ContinueStmt*>(&statement))
    {
        body_ << "  br label %" << continue_stmt->continue_label << "\n";
        return false;
    }

    if (const auto* inc = dynamic_cast<const IncludeStmt*>(&statement))
    {
        return false;
    }

    throw CompileError("internal compiler error: unknown statement",
                       statement.line, statement.column);
}

Value LLVMBackend::emit_call(const CallExpr& call, bool as_statement) {
    Callback sig;
    std::string callee;
    auto local = slots_.find(call.name);
    if (local != slots_.end()) {
        auto cb = callback_vars_.find(call.name);
        if (cb == callback_vars_.end())
            throw CompileError("'" + call.name + "' is not callable", call.line, call.column);
        sig = cb->second;
        callee = next_temp();
        body_ << "  " << callee << " = load ptr, ptr " << local->second << "\n";
    } else {
        auto f = functions_.find(call.name);
        if (f == functions_.end())
            throw CompileError("unknown function '" + call.name + "'", call.line, call.column);
        sig = f->second;
        callee = "@" + call.name;
    }

    const auto& ret = sig->result;
    if (ret.type == Type::Void && !as_statement)
        throw CompileError("void function '" + call.name + "' cannot be used as an expression", call.line, call.column);
    if (sig->params.size() != call.args.size())
        throw CompileError("wrong number of arguments for '" + call.name + "'", call.line, call.column);

    std::ostringstream args;
    for (std::size_t i = 0; i < sig->params.size(); ++i) {
        const auto& p = sig->params[i];
        Value v = emit_expr(*call.args[i], true);
        if ((p.type == Type::I64 && v.type == Type::I32) || (p.type == Type::I32 && v.type == Type::I64)) {
            const auto cast = next_temp();
            body_ << "  " << cast << (p.type == Type::I64 ? " = sext i32 " : " = trunc i64 ")
                  << v.ir << (p.type == Type::I64 ? " to i64\n" : " to i32\n");
            v.ir = cast;
            v.type = p.type;
        }
        if (p.type == Type::Ptr && v.type == Type::Ptr && v.ir == "null") {
            v.pointee = p.pointee;
            v.struct_name = p.struct_name;
        }
        if (!same_type(p, value_type(v)))
            throw CompileError("type mismatch in call argument " + std::to_string(i + 1) + " to '" + call.name + "'",
                               call.args[i]->line, call.args[i]->column);
        if (i) args << ", ";
        args << llvm_type_name(p.type, p.pointee, p.struct_name) << " " << v.ir;
    }
    std::string result;
    body_ << "  ";
    if (ret.type != Type::Void) {
        result = next_temp();
        body_ << result << " = ";
    }
    body_ << "call " << llvm_type_name(ret.type, ret.pointee, ret.struct_name) << " " << callee
          << "(" << args.str() << ")\n";
    return {result, ret.type == Type::Bool, ret.type, ret.pointee, ret.struct_name, ret.callback};
}

Value LLVMBackend::emit_expr(const Expr& expr, bool allow_callback) {
    auto v = emit_value(expr);
    if (v.type == Type::Callback && !allow_callback)
        throw CompileError("callback value is not valid here", expr.line, expr.column);
    return v;
}

Value LLVMBackend::load_member(const Value& address) {
    const auto result = next_temp();
    body_ << "  " << result << " = load " << llvm_type_name(address.type, address.pointee, address.struct_name)
          << ", " << llvm_ptr_type(address.type, address.pointee, address.struct_name) << " " << address.ir << "\n";
    return {result, address.type == Type::Bool, address.type, address.pointee, address.struct_name};
}

Value LLVMBackend::member_address(const Expr& object, const std::string& member, int line, int column, bool write) {
    Value base;
    bool location = false;
    if (const auto* name = dynamic_cast<const NameExpr*>(&object))
    {
        auto slot = slots_.find(name->name);
        if (slot != slots_.end() && types_[name->name] == Type::Struct)
        {
            if (write && consts_.count(name->name))
                throw CompileError("cannot assign to const variable '" + name->name + "'", line, column);
            base = {slot->second, false, Type::Struct, Type::I32, struct_names_[name->name]};
            location = true;
        }
    }
    else if (const auto* field = dynamic_cast<const StructAccessExpr*>(&object))
    {
        base = member_address(*field->object, field->field, line, column, write);
        if (base.type == Type::Struct)
            location = true;
        else
            base = load_member(base);
        if (!location && base.type != Type::Ptr)
            throw CompileError("cannot access field of non-struct", line, column);
    }

    if (!location)
    {
        if (!dynamic_cast<const StructAccessExpr*>(&object))
            base = emit_expr(object);
        if (base.type == Type::Ptr)
        {
            if (base.pointee != Type::Struct)
            {
                if (member != "value")
                    throw CompileError("scalar pointer can only access 'value'", line, column);
                return {base.ir, false, base.pointee};
            }
        }
        else if (base.type == Type::Struct)
        {
            if (write)
                throw CompileError("cannot assign to a temporary struct", line, column);
            const auto slot = next_temp();
            const auto type = llvm_type_name(base.type, base.pointee, base.struct_name);
            body_ << "  " << slot << " = alloca " << type << "\n"
                  << "  store " << type << " " << base.ir << ", ptr " << slot << "\n";
            base.ir = slot;
        }
        else
            throw CompileError("cannot access field of non-struct", line, column);
    }

    const StructDef* def = find_struct(program_, base.struct_name);
    if (!def)
        throw CompileError("unknown struct '" + base.struct_name + "'", line, column);
    for (std::size_t i = 0; i < def->fields.size(); ++i)
    {
        const auto& field = def->fields[i];
        if (field.name != member)
            continue;
        const auto ptr = next_temp();
        body_ << "  " << ptr << " = getelementptr %" << def->name << ", ptr " << base.ir
              << ", i32 0, i32 " << i << "\n";
        return {ptr, false, field.type, field.pointee, field.struct_name};
    }
    throw CompileError("unknown field '" + member + "' in struct '" + def->name + "'", line, column);
}

std::string LLVMBackend::coerce_field(Value value, const TypeSpec& type, int line, int column) {
    if (accepts(type, value))
        return value.ir;

    const auto result = next_temp();
    if (type.type == Type::I32 && value.type == Type::I64)
        body_ << "  " << result << " = trunc i64 " << value.ir << " to i32\n";
    else if (type.type == Type::I64 && value.type == Type::I32)
        body_ << "  " << result << " = sext i32 " << value.ir << " to i64\n";
    else if (type.type == Type::F64 && (value.type == Type::I32 || value.type == Type::I64))
        body_ << "  " << result << " = sitofp " << llvm_type_name(value.type, value.pointee)
              << " " << value.ir << " to double\n";
    else
        throw CompileError("field type mismatch", line, column);
    return result;
}

Value LLVMBackend::emit_value(const Expr& expr) {
    if (const auto* integer = dynamic_cast<const IntExpr*>(&expr))
    {
        return {std::to_string(integer->value), false, Type::I32};
    }

    if (const auto* floating = dynamic_cast<const FloatExpr*>(&expr))
    {
        return {std::to_string(floating->value), false, Type::F64};
    }

    if (const auto* boolean = dynamic_cast<const BoolExpr*>(&expr))
    {
        std::string bool_str;
        if (boolean->value)
        {
            bool_str = "true";
        }
        else
        {
            bool_str = "false";
        }
        return {bool_str, true, Type::Bool};
    }

    if (dynamic_cast<const NullExpr*>(&expr))
    {
        return {"null", false, Type::Ptr};
    }

    if (const auto* enum_variant = dynamic_cast<const EnumVariantExpr*>(&expr))
    {
        return {std::to_string(enum_variant->value), false, Type::I32};
    }

    if (const auto* str = dynamic_cast<const StringExpr*>(&expr))
    {
        std::string global_name;
        for (const auto& [gn, val] : strings_)
        {
            if (val == str->value)
            {
                global_name = gn;
                break;
            }
        }
if (global_name.empty())
        {
            global_name = "@.str" + std::to_string(string_temp_++);
            strings_[global_name] = str->value;
        }
        const std::string result = next_temp();
        const std::string ptr_result = next_temp();
        body_ << "  " << ptr_result << " = bitcast [" << str->value.size() + 1 << " x i8]* " << global_name << " to i8*\n";
        body_ << "  " << result << " = getelementptr i8, i8* " << ptr_result << ", i32 0\n";
        return {result, false, Type::Str};
    }

    if (const auto* arr_literal = dynamic_cast<const ArrayLiteralExpr*>(&expr))
    {
        if (arr_literal->elements.empty())
        {
            throw CompileError("array literal must have at least one element to infer type",
                               arr_literal->line, arr_literal->column);
        }
        Type element_type = arr_literal->elements[0]->type;
        for (const auto& elem : arr_literal->elements)
        {
            if (elem->type != element_type)
            {
                throw CompileError("array literal elements must all have the same type",
                                   arr_literal->line, arr_literal->column);
            }
        }

        if (element_type != Type::I32 && element_type != Type::I64 && element_type != Type::Bool)
        {
            throw CompileError("array literals currently support integer elements only",
                               arr_literal->line, arr_literal->column);
        }
        const std::string allocation = next_temp();
        const std::int64_t bytes = (static_cast<std::int64_t>(arr_literal->elements.size()) + 1) * 4;
        body_ << "  " << allocation << " = call i8* @malloc(i64 " << bytes << ")\n";
        const std::string base = next_temp();
        body_ << "  " << base << " = bitcast i8* " << allocation << " to i32*\n";
        body_ << "  store i32 " << arr_literal->elements.size() << ", i32* " << base << "\n";
        const std::string result = next_temp();
        body_ << "  " << result << " = getelementptr i32, i32* " << base << ", i32 1\n";
        for (std::size_t i = 0; i < arr_literal->elements.size(); ++i)
        {
            const Value element = emit_expr(*arr_literal->elements[i]);
            const std::string value = as_i32(element);
            const std::string index = std::to_string(i);
            const std::string ptr = next_temp();
            body_ << "  " << ptr << " = getelementptr i32, i32* " << result << ", i32 " << index << "\n";
            body_ << "  store i32 " << value << ", i32* " << ptr << "\n";
        }
        const std::string result_i8 = next_temp();
        body_ << "  " << result_i8 << " = bitcast i32* " << result << " to i8*\n";
        return {result_i8, false, Type::Array};
    }

    if (const auto* struct_lit = dynamic_cast<const StructLiteralExpr*>(&expr))
    {
        const StructDef* def = find_struct(program_, struct_lit->struct_name);
        if (!def)
        {
            throw CompileError("unknown struct '" + struct_lit->struct_name + "'",
                               struct_lit->line, struct_lit->column);
        }
        if (struct_lit->fields.size() > def->fields.size())
        {
            throw CompileError("struct literal field count mismatch",
                               struct_lit->line, struct_lit->column);
        }
        const std::string result = next_temp();
        std::string struct_type_str = "%" + struct_lit->struct_name;
        body_ << "  " << result << " = alloca " << struct_type_str << "\n";
        for (std::size_t i = 0; i < def->fields.size(); ++i)
        {
            const std::string index = std::to_string(i);
            const std::string field_ptr = next_temp();
            body_ << "  " << field_ptr << " = getelementptr " << struct_type_str << ", " << struct_type_str << "* " << result << ", i32 0, i32 " << index << "\n";
            
            const auto& field = def->fields[i];
            std::string value;
            if (field.type == Type::Array)
                value = "null";
            else if (i < struct_lit->fields.size())
                value = coerce_field(emit_expr(*struct_lit->fields[i]),
                                     {field.type, field.pointee, field.struct_name},
                                     struct_lit->line, struct_lit->column);
            else if (field.type == Type::Struct)
                value = "zeroinitializer";
            else if (field.type == Type::Str || field.type == Type::Ptr)
                value = "null";
            else if (field.type == Type::F64)
                value = std::to_string(static_cast<double>(field.default_value));
            else
                value = std::to_string(field.default_value);
            body_ << "  store " << llvm_type_name(field.type, field.pointee, field.struct_name)
                  << " " << value << ", " << llvm_ptr_type(field.type, field.pointee, field.struct_name)
                  << " " << field_ptr << "\n";
        }
        const std::string loaded = next_temp();
        body_ << "  " << loaded << " = load " << struct_type_str << ", " << struct_type_str << "* " << result << "\n";
        return {loaded, false, Type::Struct, Type::I32, struct_lit->struct_name};
    }

    if (const auto* struct_access = dynamic_cast<const StructAccessExpr*>(&expr))
    {
        return load_member(member_address(*struct_access->object, struct_access->field,
                                         struct_access->line, struct_access->column, false));
    }

    if (const auto* incdec = dynamic_cast<const IncDecExpr*>(&expr))
    {
        if (const auto* name = dynamic_cast<const NameExpr*>(incdec->operand.get()))
        {
            auto it = slots_.find(name->name);
            if (it == slots_.end())
            {
                throw CompileError("unknown variable '" + name->name + "'",
                                   incdec->line, incdec->column);
            }
            Type var_type = types_[name->name];
            Type var_pointee = pointee_types_[name->name];
            std::string var_struct_name = struct_names_[name->name];
            const std::string slot = it->second;
            const std::string load_val = next_temp();
            body_ << "  " << load_val << " = load " << llvm_type_name(var_type, var_pointee, var_struct_name)
                  << ", " << llvm_ptr_type(var_type, var_pointee, var_struct_name) << " " << slot << "\n";

            const std::string new_val = next_temp();
            bool is_add = (incdec->op == IncDecExpr::Op::PreInc || incdec->op == IncDecExpr::Op::PostInc);
            if (is_add)
            {
                body_ << "  " << new_val << " = add " << llvm_type_name(var_type, var_pointee, var_struct_name)
                      << " " << load_val << ", 1\n";
            }
            else
            {
                body_ << "  " << new_val << " = sub " << llvm_type_name(var_type, var_pointee, var_struct_name)
                      << " " << load_val << ", 1\n";
            }
            body_ << "  store " << llvm_type_name(var_type, var_pointee, var_struct_name) << " " << new_val
                  << ", " << llvm_ptr_type(var_type, var_pointee, var_struct_name) << " " << slot << "\n";

            std::string result_ir;
            if (incdec->op == IncDecExpr::Op::PreInc || incdec->op == IncDecExpr::Op::PreDec)
            {
                result_ir = new_val;
            }
            else
            {
                result_ir = load_val;
            }
            return {result_ir, false, Type::I32};
        }
        throw CompileError("cannot increment/decrement non-variable", incdec->line, incdec->column);
    }

    if (const auto* name = dynamic_cast<const NameExpr*>(&expr))
    {
        auto it = slots_.find(name->name);
        if (it == slots_.end())
        {
            auto f = functions_.find(name->name);
            if (f != functions_.end())
                return {"@" + name->name, false, Type::Callback, Type::I32, "", f->second};
            throw CompileError("unknown variable '" + name->name + "'",
                               name->line, name->column);
        }
        Type var_type = types_[name->name];
        Type var_pointee = pointee_types_[name->name];
        std::string var_struct_name = struct_names_[name->name];
        const std::string result = next_temp();
        body_ << "  " << result << " = load " << llvm_type_name(var_type, var_pointee, var_struct_name) << ", " << llvm_ptr_type(var_type, var_pointee, var_struct_name) << " " << it->second << "\n";
        return {result, var_type == Type::Bool, var_type, var_pointee, var_struct_name,
                var_type == Type::Callback ? callback_vars_.at(name->name) : Callback{}};
    }

if (const auto* array_access = dynamic_cast<const ArrayAccessExpr*>(&expr))
    {
        const Value index_value = emit_expr(*array_access->index);
        const std::string index = as_i32(index_value);
        Type var_type = types_[array_access->name];
        std::string var_struct_name = struct_names_[array_access->name];
        if (var_type == Type::Str)
        {
            const std::string slot = slot_for(array_access->name, Type::Str, Type::I32);
            const std::string ptr_slot = next_temp();
            body_ << "  " << ptr_slot << " = load i8*, i8** " << slot << "\n";
            const std::string ptr = next_temp();
            body_ << "  " << ptr << " = getelementptr i8, i8* " << ptr_slot << ", i32 " << index << "\n";
            const std::string result = next_temp();
            body_ << "  " << result << " = load i8, i8* " << ptr << "\n";
            const std::string result_i32 = next_temp();
            body_ << "  " << result_i32 << " = zext i8 " << result << " to i32\n";
            return {result_i32, false, Type::I32};
        }
        const std::string slot = slot_for(array_access->name, Type::Array, Type::I32);
        const std::string ptr_slot = next_temp();
        body_ << "  " << ptr_slot << " = load i8*, i8** " << slot << "\n";
        const std::string data = next_temp();
        body_ << "  " << data << " = bitcast i8* " << ptr_slot << " to i32*\n";
        const std::string ptr = next_temp();
        body_ << "  " << ptr << " = getelementptr i32, i32* " << data << ", i32 " << index << "\n";
        const std::string result = next_temp();
        body_ << "  " << result << " = load i32, i32* " << ptr << "\n";
        return {result, false, Type::I32};
    }

    if (const auto* deref = dynamic_cast<const DerefExpr*>(&expr))
    {
        return load_member(member_address(*deref->pointer, deref->member, deref->line, deref->column, false));
    }

    if (const auto* addr = dynamic_cast<const AddressOfExpr*>(&expr))
    {
        if (const auto* name = dynamic_cast<const NameExpr*>(addr->operand.get()))
        {
            auto it = slots_.find(name->name);
            if (it == slots_.end())
            {
                throw CompileError("unknown variable '" + name->name + "'",
                                   name->line, name->column);
            }
            Type var_type = types_[name->name];
            if (var_type == Type::Callback)
                throw CompileError("pass the callback itself, not its address", addr->line, addr->column);
            if (var_type == Type::Ptr)
                throw CompileError("pointer to pointer types are not supported", addr->line, addr->column);
            return {it->second, false, Type::Ptr, var_type, struct_names_[name->name]};
        }
        if (const auto* field = dynamic_cast<const StructAccessExpr*>(addr->operand.get()))
        {
            Value location = member_address(*field->object, field->field, addr->line, addr->column, true);
            if (location.type == Type::Ptr)
                throw CompileError("pointer to pointer types are not supported", addr->line, addr->column);
            return {location.ir, false, Type::Ptr, location.type, location.struct_name};
        }
        throw CompileError("address-of requires a variable or field", addr->line, addr->column);
    }

    if (const auto* unary = dynamic_cast<const UnaryExpr*>(&expr))
    {
        const std::string operand = as_bool(emit_expr(*unary->operand));
        const std::string result = next_temp();
        body_ << "  " << result << " = xor i1 " << operand << ", 1\n";
        return {result, true, Type::Bool};
    }

if (const auto* binary = dynamic_cast<const BinaryExpr*>(&expr))
    {
    if (binary->op == BinOp::And || binary->op == BinOp::Or)
    {
        const std::string left = as_bool(emit_expr(*binary->left));

        const std::string result_slot = next_temp();
        body_ << "  " << result_slot << " = alloca i1\n";

        const std::string default_val = (binary->op == BinOp::And) ? "false" : "true";
        body_ << "  store i1 " << default_val << ", i1* " << result_slot << "\n";

        const std::string right_label = "and_or_right_" + std::to_string(label_temp_++);
        const std::string done_label = "and_or_done_" + std::to_string(label_temp_++);

        if (binary->op == BinOp::And)
        {
            body_ << "  br i1 " << left << ", label %" << right_label << ", label %" << done_label << "\n";
        }
        else
        {
            body_ << "  br i1 " << left << ", label %" << done_label << ", label %" << right_label << "\n";
        }

        body_ << right_label << ":\n";
        const std::string right_val = as_bool(emit_expr(*binary->right));
        body_ << "  store i1 " << right_val << ", i1* " << result_slot << "\n";
        body_ << "  br label %" << done_label << "\n";

        body_ << done_label << ":\n";
        const std::string result = next_temp();
        body_ << "  " << result << " = load i1, i1* " << result_slot << "\n";
        return {result, true, Type::Bool};
    }

if (binary->op == BinOp::Concat)
        {
            const std::string left = emit_expr(*binary->left).ir;
            const std::string right = emit_expr(*binary->right).ir;
            const std::string len_left = next_temp();
            const std::string len_right = next_temp();
            const std::string sum = next_temp();
            const std::string total_len = next_temp();
            const std::string malloc_result = next_temp();
            body_ << "  " << len_left << " = call i64 @strlen(i8* " << left << ")\n";
            body_ << "  " << len_right << " = call i64 @strlen(i8* " << right << ")\n";
            body_ << "  " << sum << " = add i64 " << len_left << ", " << len_right << "\n";
            body_ << "  " << total_len << " = add i64 " << sum << ", 1\n";
            body_ << "  " << malloc_result << " = call i8* @malloc(i64 " << total_len << ")\n";
            body_ << "  call i32 @sprintf(i8* " << malloc_result << ", i8* getelementptr inbounds ([5 x i8], i8* @.yuki_fmt_cat, i32 0, i32 0), i8* " << left << ", i8* " << right << ")\n";
            return {malloc_result, false, Type::Str};
        }

        Value left_val = emit_expr(*binary->left);
        Value right_val = emit_expr(*binary->right);

        if (left_val.type == Type::Ptr || right_val.type == Type::Ptr)
        {
            if (left_val.type != Type::Ptr || right_val.type != Type::Ptr ||
                (binary->op != BinOp::Eq && binary->op != BinOp::Ne) ||
                (!accepts(value_type(left_val), right_val) && !accepts(value_type(right_val), left_val)))
                throw CompileError("invalid pointer comparison", binary->line, binary->column);
            const auto result = next_temp();
            body_ << "  " << result << " = icmp " << (binary->op == BinOp::Eq ? "eq" : "ne")
                  << " ptr " << left_val.ir << ", " << right_val.ir << "\n";
            return {result, true, Type::Bool};
        }

        Type left_orig = left_val.type;
        Type right_orig = right_val.type;

        Type result_type = Type::I32;
        if (left_val.type == Type::F64 || right_val.type == Type::F64)
        {
            result_type = Type::F64;
        }
        else if (left_val.type == Type::I64 || right_val.type == Type::I64)
        {
            result_type = Type::I64;
        }

        auto promote_to = [&](Value& v, Type target) -> std::string {
            if (v.type == target)
            {
                return v.ir;
            }
            if (v.type == Type::Ptr || v.type == Type::Str)
            {
                return v.ir;
            }
            const std::string result = next_temp();
            if (target == Type::F64 && v.type == Type::I32)
            {
                body_ << "  " << result << " = sitofp i32 " << v.ir << " to double\n";
            }
            else if (target == Type::F64 && v.type == Type::I64)
            {
                body_ << "  " << result << " = sitofp i64 " << v.ir << " to double\n";
            }
            else if (target == Type::I64 && v.type == Type::I32)
            {
                body_ << "  " << result << " = sext i32 " << v.ir << " to i64\n";
            }
            else if (target == Type::I32 && v.type == Type::I64)
            {
                body_ << "  " << result << " = trunc i64 " << v.ir << " to i32\n";
            }
            else
            {
                body_ << "  " << result << " = " << v.ir << "\n";
            }
            v.ir = result;
            v.type = target;
            return v.ir;
        };

        const std::string left = promote_to(left_val, result_type);
        const std::string right = promote_to(right_val, result_type);

        std::string llvm_type;
        if (result_type == Type::F64)
        {
            llvm_type = "double";
        }
        else if (result_type == Type::I64)
        {
            llvm_type = "i64";
        }
        else
        {
            llvm_type = "i32";
        }

        const std::string cmp_type = llvm_type;
        const std::string left_cmp = left;
        const std::string right_cmp = right;

        std::string instruction;
        bool is_comparison = false;
        bool is_str_cmp = false;
        bool is_float_cmp = false;
        switch (binary->op)
        {
            case BinOp::Add:
                if (result_type == Type::F64)
                {
                    instruction = "fadd";
                }
                else
                {
                    instruction = "add";
                }
                break;
            case BinOp::Sub:
                if (result_type == Type::F64)
                {
                    instruction = "fsub";
                }
                else
                {
                    instruction = "sub";
                }
                break;
            case BinOp::Mul:
                if (result_type == Type::F64)
                {
                    instruction = "fmul";
                }
                else
                {
                    instruction = "mul";
                }
                break;
            case BinOp::Div:
                if (result_type == Type::F64)
                {
                    instruction = "fdiv";
                }
                else
                {
                    instruction = "sdiv";
                }
                break;
            case BinOp::Lt:
                if (result_type == Type::F64)
                {
                    instruction = "fcmp olt";
                }
                else
                {
                    instruction = "icmp slt";
                }
                is_comparison = true;
                if (result_type == Type::F64)
                {
                    is_float_cmp = true;
                }
                else
                {
                    is_float_cmp = false;
                }
                break;
            case BinOp::Le:
                if (result_type == Type::F64)
                {
                    instruction = "fcmp oeq";
                }
                else
                {
                    instruction = "icmp sle";
                }
                is_comparison = true;
                if (result_type == Type::F64)
                {
                    is_float_cmp = true;
                }
                else
                {
                    is_float_cmp = false;
                }
                break;
            case BinOp::Gt:
                if (result_type == Type::F64)
                {
                    instruction = "fcmp ogt";
                }
                else
                {
                    instruction = "icmp sgt";
                }
                is_comparison = true;
                if (result_type == Type::F64)
                {
                    is_float_cmp = true;
                }
                else
                {
                    is_float_cmp = false;
                }
                break;
            case BinOp::Ge:
                if (result_type == Type::F64)
                {
                    instruction = "fcmp oge";
                }
                else
                {
                    instruction = "icmp sge";
                }
                is_comparison = true;
                if (result_type == Type::F64)
                {
                    is_float_cmp = true;
                }
                else
                {
                    is_float_cmp = false;
                }
                break;
            case BinOp::Eq:
                if (left_orig == Type::Str && right_orig == Type::Str)
                {
                    is_comparison = true;
                    is_str_cmp = true;
                }
                else
                {
                    if (result_type == Type::F64)
                    {
                        instruction = "fcmp oeq";
                    }
                    else
                    {
                        instruction = "icmp eq";
                    }
                    is_comparison = true;
                    if (result_type == Type::F64)
                    {
                        is_float_cmp = true;
                    }
                    else
                    {
                        is_float_cmp = false;
                    }
                    break;
                }
                break;
            case BinOp::Ne:
                if (left_orig == Type::Str && right_orig == Type::Str)
                {
                    is_comparison = true;
                    is_str_cmp = true;
                }
                else
                {
                    if (result_type == Type::F64)
                    {
                        instruction = "fcmp one";
                    }
                    else
                    {
                        instruction = "icmp ne";
                    }
                    is_comparison = true;
                    if (result_type == Type::F64)
                    {
                        is_float_cmp = true;
                    }
                    else
                    {
                        is_float_cmp = false;
                    }
                    break;
                }
                break;
            case BinOp::Mod:
                instruction = "srem";
                break;
            case BinOp::And:
            case BinOp::Or:
                throw CompileError("internal compiler error: logical op handled earlier",
                                   binary->left->line, binary->left->column);
        }

        const std::string result = next_temp();
        Type return_type = Type::Bool;
        if (!is_comparison)
        {
            return_type = result_type;
        }
        if (is_str_cmp)
        {
            body_ << "  " << result << " = call i32 @strcmp(i8* " << left << ", i8* " << right << ")\n";
            const std::string cmp_result = next_temp();
            std::string icmp_op;
            if (binary->op == BinOp::Eq)
            {
                icmp_op = "eq";
            }
            else
            {
                icmp_op = "ne";
            }
            body_ << "  " << cmp_result << " = icmp " << icmp_op
                  << " i32 " << result << ", 0\n";
            return {cmp_result, true, Type::Bool};
        }
        body_ << "  " << result << " = " << instruction
              << " " << cmp_type << " " << left_cmp << ", " << right_cmp << "\n";
        return {result, is_comparison, return_type};
    }

    if (const auto* method_call = dynamic_cast<const MethodCallExpr*>(&expr))
    {
        Value obj_value = emit_expr(*method_call->object);
        if (obj_value.type == Type::Str)
        {
            if (method_call->method == "length")
            {
                if (method_call->args.size() != 0)
                {
                    throw CompileError("string.length expects no arguments",
                                       method_call->line, method_call->column);
                }
                const std::string len = next_temp();
                body_ << "  " << len << " = call i64 @strlen(i8* " << obj_value.ir << ")\n";
                const std::string len_i32 = next_temp();
                body_ << "  " << len_i32 << " = trunc i64 " << len << " to i32\n";
                return {len_i32, false, Type::I32};
            }
            throw CompileError("unknown string method '" + method_call->method + "'",
                               method_call->line, method_call->column);
        }
        if (obj_value.type == Type::Array)
        {
            if (method_call->method == "len")
            {
                if (method_call->args.size() != 0)
                {
                    throw CompileError("array.len expects no arguments",
                                       method_call->line, method_call->column);
                }
                if (const auto* name = dynamic_cast<const NameExpr*>(method_call->object.get()))
                {
                    if (!types_.count(name->name) || types_[name->name] != Type::Array)
                    {
                        throw CompileError("unknown array '" + name->name + "'",
                                           method_call->line, method_call->column);
                    }
                    const std::string data = next_temp();
                    body_ << "  " << data << " = bitcast i8* " << obj_value.ir << " to i32*\n";
                    const std::string header = next_temp();
                    body_ << "  " << header << " = getelementptr i32, i32* " << data << ", i32 -1\n";
                    const std::string length = next_temp();
                    body_ << "  " << length << " = load i32, i32* " << header << "\n";
                    return {length, false, Type::I32};
                }
                throw CompileError("array.len expects a variable", method_call->line, method_call->column);
            }
            if (method_call->method == "push")
            {
                if (method_call->args.size() != 1)
                {
                    throw CompileError("array.push expects one argument",
                                       method_call->line, method_call->column);
                }
                if (const auto* name = dynamic_cast<const NameExpr*>(method_call->object.get()))
                {
                    if (!types_.count(name->name) || types_[name->name] != Type::Array)
                    {
                        throw CompileError("unknown array '" + name->name + "'",
                                           method_call->line, method_call->column);
                    }
                    Value arg_value = emit_expr(*method_call->args[0]);
                    const std::string arg_ir = as_i32(arg_value);
                    const std::string slot = slot_for(name->name, Type::Array, Type::I32);
                    const std::string loaded_ptr = next_temp();
                    body_ << "  " << loaded_ptr << " = load i8*, i8** " << slot << "\n";
                    const std::string data = next_temp();
                    body_ << "  " << data << " = bitcast i8* " << loaded_ptr << " to i32*\n";
                    const std::string header = next_temp();
                    body_ << "  " << header << " = getelementptr i32, i32* " << data << ", i32 -1\n";
                    const std::string current_len = next_temp();
                    body_ << "  " << current_len << " = load i32, i32* " << header << "\n";
                    const std::string new_len = next_temp();
                    body_ << "  " << new_len << " = add i32 " << current_len << ", 1\n";
                    const std::string total_words = next_temp();
                    body_ << "  " << total_words << " = add i32 " << new_len << ", 1\n";
                    const std::string total_words_i64 = next_temp();
                    body_ << "  " << total_words_i64 << " = zext i32 " << total_words << " to i64\n";
                    const std::string new_size = next_temp();
                    body_ << "  " << new_size << " = mul i64 " << total_words_i64 << ", 4\n";
                    const std::string header_i8 = next_temp();
                    body_ << "  " << header_i8 << " = bitcast i32* " << header << " to i8*\n";
                    const std::string new_ptr = next_temp();
                    body_ << "  " << new_ptr << " = call i8* @realloc(i8* " << header_i8 << ", i64 " << new_size << ")\n";
                    const std::string new_base = next_temp();
                    body_ << "  " << new_base << " = bitcast i8* " << new_ptr << " to i32*\n";
                    body_ << "  store i32 " << new_len << ", i32* " << new_base << "\n";
                    const std::string new_data = next_temp();
                    body_ << "  " << new_data << " = getelementptr i32, i32* " << new_base << ", i32 1\n";
                    const std::string new_data_i8 = next_temp();
                    body_ << "  " << new_data_i8 << " = bitcast i32* " << new_data << " to i8*\n";
                    body_ << "  store i8* " << new_data_i8 << ", i8** " << slot << "\n";
                    const std::string elem_ptr = next_temp();
                    body_ << "  " << elem_ptr << " = getelementptr i32, i32* " << new_data << ", i32 " << current_len << "\n";
                    body_ << "  store i32 " << arg_ir << ", i32* " << elem_ptr << "\n";
                    return {new_len, false, Type::I32};
                }
                throw CompileError("array.push expects a variable", method_call->line, method_call->column);
            }
            throw CompileError("unknown array method '" + method_call->method + "'",
                               method_call->line, method_call->column);
        }
        throw CompileError("method call on non-string/non-array", method_call->line, method_call->column);
    }

    if (const auto* call = dynamic_cast<const CallExpr*>(&expr))
    {
        if (!call->module.empty())
        {
            return emit_module_call(*call);
        }
        if (call->name == "input")
        {
            if (call->args.size() != 0)
            {
                throw CompileError("input expects no arguments",
                                   call->line, call->column);
            }
            const std::string buf = next_temp();
            const std::string buf_ptr = next_temp();
            body_ << "  " << buf << " = alloca [1024 x i8]\n";
            body_ << "  " << buf_ptr << " = getelementptr [1024 x i8], [1024 x i8]* " << buf << ", i32 0, i32 0\n";
            body_ << "  call i32 (i8*, ...) @scanf(i8* bitcast ([3 x i8]* @.yuki_fmt_input to i8*), i8* " << buf_ptr << ")\n";
            return {buf_ptr, false, Type::Str};
        }
        if (call->name == "tonumber")
        {
            if (call->args.size() != 1)
            {
                throw CompileError("tonumber expects exactly one argument",
                                   call->line, call->column);
            }
            Value arg = emit_expr(*call->args[0]);
            if (arg.type != Type::Str)
            {
                throw CompileError("tonumber expects a string argument",
                                   call->line, call->column);
            }
            const std::string result = next_temp();
            body_ << "  " << result << " = call i32 @atoi(i8* " << arg.ir << ")\n";
            return {result, false, Type::I32};
        }
        if (call->name == "tostring")
        {
            if (call->args.size() != 1)
            {
                throw CompileError("tostring expects exactly one argument",
                                   call->line, call->column);
            }
            Value arg = emit_expr(*call->args[0]);
            if (arg.type != Type::I32)
            {
                throw CompileError("tostring expects an integer argument",
                                   call->line, call->column);
            }
            const std::string result = next_temp();
            body_ << "  " << result << " = call i8* @yuki_tostring(i32 " << arg.ir << ")\n";
            return {result, false, Type::Str};
        }
        if (call->name == "print")
        {
            throw CompileError("print cannot be used as an expression",
                               call->line, call->column);
        }
        return emit_call(*call, false);
    }

    throw CompileError("internal compiler error: unknown expression", expr.line, expr.column);
}

Value LLVMBackend::emit_module_call(const CallExpr& call) {
    const ModuleFunction* mfn = find_module_func(call.module, call.name);
    if (!mfn)
    {
        throw CompileError("unknown module function '" + call.module + "." + call.name + "'",
                           call.line, call.column);
    }

    
    if (call.args.size() != mfn->param_types.size())
    {
        throw CompileError("wrong number of arguments for '" + call.module + "." + call.name + "'",
                           call.line, call.column);
    }

    
    std::vector<std::string> arg_ir;
    for (std::size_t i = 0; i < call.args.size(); ++i)
    {
        Value arg_value = emit_expr(*call.args[i]);
        if (arg_value.type != mfn->param_types[i])
        {
            throw CompileError("type mismatch in module call argument", call.line, call.column);
        }
        arg_ir.push_back(arg_value.ir);
    }

    std::string result = next_temp();
    body_ << "  ";

    if (call.module == "fs" && call.name == "read")
    {
        
        
        const std::string file = next_temp();
        const std::string mode_r = next_temp();
        body_ << "  " << mode_r << " = getelementptr [2 x i8], [2 x i8]* @.yuki_fs_mode_r, i32 0, i32 0\n";
        body_ << "  " << file << " = call i8* @fopen(i8* " << arg_ir[0] << ", i8* " << mode_r << ")\n";
        
        body_ << "  call void @fseek(i8* " << file << ", i64 0, i32 2)\n";
        
        const std::string size = next_temp();
        body_ << "  " << size << " = call i64 @ftell(i8* " << file << ")\n";
        
        body_ << "  call void @rewind(i8* " << file << ")\n";
        
        const std::string buf = next_temp();
        body_ << "  " << buf << " = call i8* @malloc(i64 " << size << ")\n";
        
        const std::string one = next_temp();
        body_ << "  " << one << " = add i64 0, 1\n";
        body_ << "  call i64 @fread(i8* " << buf << ", i64 1, i64 " << size << ", i8* " << file << ")\n";
        
        body_ << "  call i32 @fclose(i8* " << file << ")\n";
        return {buf, false, Type::Str};
    }

    if (call.module == "fs" && call.name == "write")
    {
        
        const std::string file = next_temp();
        const std::string mode_w = next_temp();
        body_ << "  " << mode_w << " = getelementptr [2 x i8], [2 x i8]* @.yuki_fs_mode_w, i32 0, i32 0\n";
        body_ << "  " << file << " = call i8* @fopen(i8* " << arg_ir[0] << ", i8* " << mode_w << ")\n";
        
        const std::string len = next_temp();
        body_ << "  " << len << " = call i64 @strlen(i8* " << arg_ir[1] << ")\n";
        
        const std::string written = next_temp();
        const std::string one = next_temp();
        body_ << "  " << one << " = add i64 0, 1\n";
        body_ << "  " << written << " = call i64 @fwrite(i8* " << arg_ir[1] << ", i64 1, i64 " << len << ", i8* " << file << ")\n";
        
        body_ << "  call i32 @fclose(i8* " << file << ")\n";
        
        const std::string written_i32 = next_temp();
        body_ << "  " << written_i32 << " = trunc i64 " << written << " to i32\n";
        return {written_i32, false, Type::I32};
    }

    if (call.module == "fs" && call.name == "exists")
    {
        const std::string result = next_temp();
        body_ << "  " << result << " = call i32 @fs_exists(i8* " << arg_ir[0] << ")\n";
        const std::string exists = next_temp();
        body_ << "  " << exists << " = icmp ne i32 " << result << ", 0\n";
        return {exists, true, Type::Bool};
    }

    if (call.module == "fs" && call.name == "mkdir")
    {
        
        const std::string result = next_temp();
        body_ << "  " << result << " = call i32 @fs_mkdir(i8* " << arg_ir[0] << ")\n";
        return {result, false, Type::I32};
    }

    if (call.module == "math" && call.name == "sqrt")
    {
        body_ << "  " << result << " = call double @sqrt(double " << arg_ir[0] << ")\n";
        return {result, false, Type::F64};
    }

    if (call.module == "math" && call.name == "sin")
    {
        body_ << "  " << result << " = call double @sin(double " << arg_ir[0] << ")\n";
        return {result, false, Type::F64};
    }

    if (call.module == "math" && call.name == "cos")
    {
        body_ << "  " << result << " = call double @cos(double " << arg_ir[0] << ")\n";
        return {result, false, Type::F64};
    }

    if (call.module == "math" && call.name == "abs")
    {
        body_ << "  " << result << " = call i32 @abs(i32 " << arg_ir[0] << ")\n";
        return {result, false, Type::I32};
    }

    if (call.module == "math" && call.name == "pow")
    {
        body_ << "  " << result << " = call double @pow(double " << arg_ir[0] << ", double " << arg_ir[1] << ")\n";
        return {result, false, Type::F64};
    }

    if (call.module == "net" && call.name == "socket")
    {
        body_ << "  " << result << " = call i32 @net_socket(i32 " << arg_ir[0] << ", i32 " << arg_ir[1] << ", i32 " << arg_ir[2] << ")\n";
        return {result, false, Type::I32};
    }

    if (call.module == "net" && call.name == "connect")
    {
        body_ << "  " << result << " = call i32 @net_connect(i32 " << arg_ir[0] << ", i8* " << arg_ir[1] << ", i32 " << arg_ir[2] << ")\n";
        return {result, false, Type::I32};
    }

    if (call.module == "net" && call.name == "send")
    {
        body_ << "  " << result << " = call i64 @net_send(i32 " << arg_ir[0] << ", i8* " << arg_ir[1] << ", i64 " << arg_ir[2] << ", i32 " << arg_ir[3] << ")\n";
        return {result, false, Type::I64};
    }

    if (call.module == "net" && call.name == "recv")
    {
        body_ << "  " << result << " = call i64 @net_recv(i32 " << arg_ir[0] << ", i8* " << arg_ir[1] << ", i64 " << arg_ir[2] << ", i32 " << arg_ir[3] << ")\n";
        return {result, false, Type::I64};
    }

    if (call.module == "net" && call.name == "close")
    {
        body_ << "  " << result << " = call i32 @net_close(i32 " << arg_ir[0] << ")\n";
        return {result, false, Type::I32};
    }

    if (call.module == "net" && call.name == "bind")
    {
        body_ << "  " << result << " = call i32 @net_bind(i32 " << arg_ir[0] << ", i8* " << arg_ir[1] << ", i32 " << arg_ir[2] << ")\n";
        return {result, false, Type::I32};
    }

    if (call.module == "net" && call.name == "listen")
    {
        body_ << "  " << result << " = call i32 @net_listen(i32 " << arg_ir[0] << ", i32 " << arg_ir[1] << ")\n";
        return {result, false, Type::I32};
    }

    if (call.module == "net" && call.name == "accept")
    {
        body_ << "  " << result << " = call i32 @net_accept(i32 " << arg_ir[0] << ")\n";
        return {result, false, Type::I32};
    }

    if (call.module == "net" && call.name == "http_get")
    {
        body_ << "  " << result << " = call i8* @net_http_get(i8* " << arg_ir[0] << ")\n";
        return {result, false, Type::Str};
    }

    if (call.module == "net" && call.name == "http_post")
    {
        body_ << "  " << result << " = call i8* @net_http_post(i8* " << arg_ir[0] << ", i8* " << arg_ir[1] << ")\n";
        return {result, false, Type::Str};
    }

    throw CompileError("unsupported module function '" + call.module + "." + call.name + "'",
                       call.line, call.column);
}

}

