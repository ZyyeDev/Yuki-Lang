#pragma once

#include "../ast/ast.h"
#include "../error/error.h"
#include "../lexer/lexer.h"

#include <filesystem>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace yuki
{

namespace fs = std::filesystem;

class Parser
{
public:
    explicit Parser(std::vector<Token> tokens);
    Parser(std::vector<Token> tokens, const fs::path& base_dir);

    Program parse(bool header = false);
    Program parse_from_file(const std::string& path);

private:
    std::vector<Token> tokens_;
    std::size_t current_ = 0;
    Program program_;
    int temp_ = 0;
    std::string break_label_;
    std::string continue_label_;
    std::unordered_map<std::string, Type> var_types_;
    fs::path base_dir_;

    const Token& peek() const;
    const Token& previous() const;

    bool check(TokenKind kind) const;
    bool match(TokenKind kind);
    const Token& consume(TokenKind kind, const std::string& message);

    void fail(const Token& token, const std::string& message) const;

    void skip_newlines();
    void statement_end();

    Function parse_function();
    StmtPtr parse_statement();

    ExprPtr parse_expression();
    ExprPtr parse_logical_or();
    ExprPtr parse_logical_and();
    ExprPtr parse_logical_not();
    ExprPtr parse_concat();
    ExprPtr parse_comparison();
    ExprPtr parse_addition();
    ExprPtr parse_multiplication();
    ExprPtr parse_unary();
    ExprPtr parse_primary();

    StmtPtr parse_if();
    StmtPtr parse_while();
    StmtPtr parse_for();
    StmtPtr parse_for_in();
    StmtPtr parse_include();
    StmtPtr parse_try();
    StmtPtr parse_throw();
    StmtPtr parse_match();
    StmtPtr parse_extern();
    StmtPtr parse_decl();
    StmtPtr parse_array_decl();
    ExprPtr parse_array_access();
    ExprPtr parse_array_literal();
    ExprPtr parse_range();
    ExprPtr parse_address();
    ExprPtr parse_deref(ExprPtr base);
	ExprPtr parse_struct_literal(std::string struct_name);
	StmtPtr parse_deref_assign();
	StructDef parse_struct_def();
	EnumDef parse_enum_def();
	Type parse_type(Type& out_pointee, std::string& out_struct_name, Callback* callback = nullptr);

    std::string resolve_include_path(const std::string& path);
};

}
