#include "parser.h"

#include "../cli/cli.h"
#include <cstdint>
#include <filesystem>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string>
#include <unordered_map>

namespace yuki
{

namespace fs = std::filesystem;

namespace
{

template <typename T>
std::unique_ptr<T> at(std::unique_ptr<T> node, const Token& token)
{
    node->line = token.line;
    node->column = token.column;
    return node;
}

}

Parser::Parser(std::vector<Token> tokens) : tokens_(std::move(tokens)), base_dir_(fs::current_path()) {}

Parser::Parser(std::vector<Token> tokens, const fs::path& base_dir) : tokens_(std::move(tokens)), base_dir_(base_dir) {}

Program Parser::parse(bool header) {
    program_.functions.clear();
    program_.structs.clear();
    program_.includes.clear();
    skip_newlines();

    while (!check(TokenKind::Eof))
    {
        if (check(TokenKind::Struct))
        {
            program_.structs.push_back(parse_struct_def());
        }
        else if (check(TokenKind::Enum))
        {
            program_.enums.push_back(parse_enum_def());
        }
        else if (match(TokenKind::Include))
        {
            auto include_ptr = parse_include();
            auto* inc = dynamic_cast<IncludeStmt*>(include_ptr.get());
            if (!inc)
            {
                fail(peek(), "expected include statement");
            }
            program_.includes.push_back(std::move(*inc));
        }
        else if (match(TokenKind::Export))
        {
            auto fn = parse_function();
            fn.exported = true;
            program_.functions.push_back(std::move(fn));
        }
        else if (match(TokenKind::Extern))
        {
            auto extern_ptr = parse_extern();
            auto* ext = dynamic_cast<ExternFuncDecl*>(extern_ptr.get());
            if (!ext)
            {
                fail(peek(), "expected extern declaration");
            }
            program_.externs.push_back(std::move(*ext));
        }
        else
        {
            break;
        }
        skip_newlines();
    }

    
    std::vector<Function> included_functions;
    std::vector<StructDef> included_structs;
    for (const auto& inc : program_.includes)
    {
        Program included = parse_from_file(inc.path);
        program_.externs.insert(program_.externs.end(),
                                std::make_move_iterator(included.externs.begin()),
                                std::make_move_iterator(included.externs.end()));
        program_.enums.insert(program_.enums.end(),
                              std::make_move_iterator(included.enums.begin()),
                              std::make_move_iterator(included.enums.end()));
        included_structs.insert(included_structs.end(),
                                std::make_move_iterator(included.structs.begin()),
                                std::make_move_iterator(included.structs.end()));
        included_functions.insert(included_functions.end(),
                                  std::make_move_iterator(included.functions.begin()),
                                  std::make_move_iterator(included.functions.end()));
    }

    
    program_.structs.insert(program_.structs.begin(),
                            std::make_move_iterator(included_structs.begin()),
                            std::make_move_iterator(included_structs.end()));
    program_.functions.insert(program_.functions.begin(),
                              std::make_move_iterator(included_functions.begin()),
                              std::make_move_iterator(included_functions.end()));

    
    while (!check(TokenKind::Eof))
    {
        program_.functions.push_back(parse_function());
        skip_newlines();
    }

    if (!header && program_.functions.empty())
    {
        fail(peek(), "expected at least one function");
    }

    return std::move(program_);
}

Program Parser::parse_from_file(const std::string& path) {
    std::string resolved = resolve_include_path(path);
    const std::string source = yuki::read_file(resolved);
    yuki::Lexer lexer(source);
    Parser included_parser(lexer.scan());
    included_parser.base_dir_ = fs::path(resolved).parent_path();
    return included_parser.parse(true);
}

std::string Parser::resolve_include_path(const std::string& path) {
    if (path.size() >= 2 && path[1] == ':')
    {
        return path;
    }
    if (!path.empty() && path[0] == '/')
    {
        return path;
    }
    fs::path resolved = base_dir_ / path;
    if (fs::exists(resolved))
    {
        return resolved.string();
    }
    fs::path cwd_resolved = fs::current_path() / path;
    if (fs::exists(cwd_resolved))
    {
        return cwd_resolved.string();
    }
    return resolved.string();
}

const Token& Parser::peek() const {
    if (current_ >= tokens_.size())
    {
        static const Token eof{TokenKind::Eof, "", 0, 0};
        return eof;
    }
    return tokens_[current_];
}

const Token& Parser::previous() const {
    if (current_ == 0 || current_ > tokens_.size())
    {
        static const Token eof{TokenKind::Eof, "", 0, 0};
        return eof;
    }
    return tokens_[current_ - 1];
}

bool Parser::check(TokenKind kind) const {
    return peek().kind == kind;
}

bool Parser::match(TokenKind kind) {
    if (!check(kind))
    {
        return false;
    }
    ++current_;
    return true;
}

const Token& Parser::consume(TokenKind kind, const std::string& message) {
    if (check(kind))
    {
        return tokens_[current_++];
    }
    fail(peek(), message);
}

void Parser::fail(const Token& token, const std::string& message) const {
    throw CompileError(message, token.line, token.column);
}

void Parser::skip_newlines() {
    while (match(TokenKind::Newline))
    {
    }
}

void Parser::statement_end() {
    if (check(TokenKind::Newline))
    {
        skip_newlines();
        return;
    }
    if (check(TokenKind::End) || check(TokenKind::Eof))
    {
        return;
    }
    fail(peek(), "expected end of line");
}

Function Parser::parse_function() {
    const Token& fn_token = consume(TokenKind::Fn, "expected 'function'");
    Function function;
    function.line = fn_token.line;
    function.name = consume(TokenKind::Identifier, "expected function name").text;

    consume(TokenKind::LeftParen, "expected '(' after function name");

    if (!check(TokenKind::RightParen))
    {
        do
        {
            const std::string& param_name = consume(TokenKind::Identifier, "expected parameter name").text;
            consume(TokenKind::Colon, "expected ':' after parameter name");
            Type param_pointee = Type::I32;
            std::string param_struct_name;
            Callback callback;
            Type param_type = parse_type(param_pointee, param_struct_name, &callback);
            function.parameters.push_back(Function::Parameter{param_name, param_type, param_pointee, param_struct_name, callback});
        } while (match(TokenKind::Comma));
    }

    consume(TokenKind::RightParen, "expected ')' after parameters");

    bool has_return_type = match(TokenKind::Arrow);
    if (has_return_type)
    {
        Type return_pointee = Type::I32;
        std::string return_struct_name;
        function.return_type = parse_type(return_pointee, return_struct_name, &function.return_callback);
        function.return_pointee = return_pointee;
        function.return_struct_name = return_struct_name;
    }

    statement_end();

    while (!check(TokenKind::End) && !check(TokenKind::Eof))
    {
        skip_newlines();
        if (check(TokenKind::End) || check(TokenKind::Eof))
        {
            break;
        }
        function.body.push_back(parse_statement());
        statement_end();
    }

    consume(TokenKind::End, "expected 'end' to close function");

    if (!has_return_type)
    {
        for (const auto& stmt : function.body)
        {
            if (const auto* ret = dynamic_cast<const ReturnStmt*>(stmt.get()))
            {
                if (ret->value)
                {
                    function.return_type = ret->value->type;
                    if (function.return_type == Type::Struct)
                    {
                        if (const auto* sl = dynamic_cast<const StructLiteralExpr*>(ret->value.get()))
                        {
                            function.return_struct_name = sl->struct_name;
                        }
            //else if (const auto* name = dynamic_cast<const NameExpr*>(ret->value.get())) {}
                    }
                    break;
                }
            }
        }
    }

    return function;
}

StmtPtr Parser::parse_statement() {
    const Token& first = peek();

    if (match(TokenKind::Return)){
        if (check(TokenKind::Newline) || check(TokenKind::End) ||
            check(TokenKind::Else) || check(TokenKind::Eof)){
            return at(std::make_unique<ReturnStmt>(nullptr), first);
        }
        return at(std::make_unique<ReturnStmt>(parse_expression()), first);
    }

    if (match(TokenKind::If)){
        return parse_if();
    }

    if (match(TokenKind::While)){
        return parse_while();
    }

    if (match(TokenKind::Include)){
        return parse_include();
    }

    if (match(TokenKind::Try)){
        return parse_try();
    }

    if (match(TokenKind::Throw)){
        return parse_throw();
    }

    if (match(TokenKind::Match)){
        return parse_match();
    }

    if (match(TokenKind::Extern)){
        return parse_extern();
    }

    if (match(TokenKind::For)){
        
        bool is_for_in = false;
        if (check(TokenKind::Identifier))
        {
            std::size_t probe = current_;
            while (probe < tokens_.size() &&
                   tokens_[probe].kind != TokenKind::Equal &&
                   tokens_[probe].kind != TokenKind::In)
            {
                probe++;
            }
            if (probe < tokens_.size() && tokens_[probe].kind == TokenKind::In)
            {
                is_for_in = true;
            }
        }
        if (is_for_in)
        {
            return parse_for_in();
        }
        return parse_for();
    }

    if (match(TokenKind::Break)){
        return at(std::make_unique<BreakStmt>(break_label_, continue_label_), previous());
    }

    if (match(TokenKind::Continue)){
        return at(std::make_unique<ContinueStmt>(continue_label_), previous());
    }

    if (check(TokenKind::Var) || check(TokenKind::Const)){
        if (current_ + 2 < tokens_.size() &&
            tokens_[current_ + 1].kind == TokenKind::Identifier &&
            tokens_[current_ + 2].kind == TokenKind::LeftBracket)
        {
            return parse_array_decl();
        }
        return parse_decl();
    }

    if (check(TokenKind::Identifier) &&
        current_ + 1 < tokens_.size()){
        std::string name = tokens_[current_].text;
        std::size_t member_end = current_ + 1;
        while (member_end + 1 < tokens_.size() &&
               tokens_[member_end].kind == TokenKind::Dot &&
               tokens_[member_end + 1].kind == TokenKind::Identifier)
        {
            member_end += 2;
        }
        if (member_end > current_ + 1 && member_end < tokens_.size() &&
            tokens_[member_end].kind == TokenKind::Equal)
        {
            return parse_deref_assign();
        }
        if (tokens_[current_ + 1].kind == TokenKind::Equal)
        {
            ++current_;
            ++current_;
            return at(std::make_unique<AssignStmt>(name, AssignOp::Assign, parse_expression()), first);
        }
        if (tokens_[current_ + 1].kind == TokenKind::PlusEqual)
        {
            ++current_;
            ++current_;
            return at(std::make_unique<AssignStmt>(name, AssignOp::AddAssign, parse_expression()), first);
        }
        if (tokens_[current_ + 1].kind == TokenKind::MinusEqual)
        {
            ++current_;
            ++current_;
            return at(std::make_unique<AssignStmt>(name, AssignOp::SubAssign, parse_expression()), first);
        }
        if (tokens_[current_ + 1].kind == TokenKind::StarEqual)
        {
            ++current_;
            ++current_;
            return at(std::make_unique<AssignStmt>(name, AssignOp::MulAssign, parse_expression()), first);
        }
        if (tokens_[current_ + 1].kind == TokenKind::SlashEqual)
        {
            ++current_;
            ++current_;
            return at(std::make_unique<AssignStmt>(name, AssignOp::DivAssign, parse_expression()), first);
        }
        if (tokens_[current_ + 1].kind == TokenKind::ModuloEqual)
        {
            ++current_;
            ++current_;
            return at(std::make_unique<AssignStmt>(name, AssignOp::ModAssign, parse_expression()), first);
        }
        if (tokens_[current_ + 1].kind == TokenKind::LeftBracket){
            ++current_;
            consume(TokenKind::LeftBracket, "expected '['");
            ExprPtr index = parse_expression();
            consume(TokenKind::RightBracket, "expected ']'");
            consume(TokenKind::Equal, "expected '=' after array index");
            ExprPtr value = parse_expression();
            return at(std::make_unique<ArrayAssignStmt>(name, std::move(index), std::move(value)), first);
        }
    }

    return at(std::make_unique<ExprStmt>(parse_expression()), first);
}

StmtPtr Parser::parse_if() {
    match(TokenKind::If);
    const Token& first = previous();
    ExprPtr condition = parse_expression();
    statement_end();

    std::vector<StmtPtr> then_branch;
    while (!check(TokenKind::End) && !check(TokenKind::Else) && !check(TokenKind::Eof))
    {
        skip_newlines();
        if (check(TokenKind::End) || check(TokenKind::Else) || check(TokenKind::Eof))
        {
            break;
        }
        then_branch.push_back(parse_statement());
        statement_end();
    }

    std::vector<StmtPtr> else_branch;
    if (match(TokenKind::Else))
    {
        statement_end();
        while (!check(TokenKind::End) && !check(TokenKind::Eof))
        {
            skip_newlines();
            if (check(TokenKind::End) || check(TokenKind::Eof))
            {
                break;
            }
            else_branch.push_back(parse_statement());
            statement_end();
        }
    }

    consume(TokenKind::End, "expected 'end' to close if statement");
    return at(std::make_unique<IfStmt>(std::move(condition), std::move(then_branch),
                                       std::move(else_branch)), first);
}

StmtPtr Parser::parse_while() {
    const Token& first = previous();
    ExprPtr condition = parse_expression();
    statement_end();

    const std::string loop_label = "loop_" + std::to_string(temp_++);
    const std::string body_label = "body_" + std::to_string(temp_++);
    const std::string end_label = "end_" + std::to_string(temp_++);

    const std::string old_break = break_label_;
    const std::string old_continue = continue_label_;
    break_label_ = end_label;
    continue_label_ = loop_label;

    std::vector<StmtPtr> body;
    while (!check(TokenKind::End) && !check(TokenKind::Eof))
    {
        skip_newlines();
        if (check(TokenKind::End) || check(TokenKind::Eof))
        {
            break;
        }
        body.push_back(parse_statement());
        statement_end();
    }

    break_label_ = old_break;
    continue_label_ = old_continue;

    consume(TokenKind::End, "expected 'end' to close while loop");
    return at(std::make_unique<WhileStmt>(std::move(condition), std::move(body),
                                          loop_label, body_label, end_label), first);
}

StmtPtr Parser::parse_include() {
    const Token& first = previous();
    consume(TokenKind::LeftParen, "expected '(' after 'include'");
    std::string path = consume(TokenKind::StringLiteral, "expected string path after 'include('").text;
    consume(TokenKind::RightParen, "expected ')' after include path");
    statement_end();
    return at(std::make_unique<IncludeStmt>(std::move(path)), first);
}

StmtPtr Parser::parse_try() {
    const Token& first = previous();
    statement_end();

    std::vector<StmtPtr> try_body;
    while (!check(TokenKind::Catch) && !check(TokenKind::End) && !check(TokenKind::Eof))
    {
        skip_newlines();
        if (check(TokenKind::Catch) || check(TokenKind::End) || check(TokenKind::Eof))
        {
            break;
        }
        try_body.push_back(parse_statement());
        statement_end();
    }

    consume(TokenKind::Catch, "expected 'catch' after try block");
    std::string catch_var = consume(TokenKind::Identifier, "expected variable name after 'catch'").text;
    statement_end();

    std::vector<StmtPtr> catch_body;
    while (!check(TokenKind::End) && !check(TokenKind::Eof))
    {
        skip_newlines();
        if (check(TokenKind::End) || check(TokenKind::Eof))
        {
            break;
        }
        catch_body.push_back(parse_statement());
        statement_end();
    }

    consume(TokenKind::End, "expected 'end' to close try/catch");
    return at(std::make_unique<TryStmt>(std::move(try_body), std::move(catch_var), std::move(catch_body)), first);
}

StmtPtr Parser::parse_throw() {
    const Token& first = previous();
    ExprPtr value = parse_expression();
    return at(std::make_unique<ThrowStmt>(std::move(value)), first);
}

StmtPtr Parser::parse_match() {
    const Token& first = previous();
    ExprPtr subject = parse_expression();
    
    std::vector<MatchCase> cases;
    while (!check(TokenKind::End) && !check(TokenKind::Eof))
    {
        skip_newlines();
        if (check(TokenKind::End) || check(TokenKind::Eof))
        {
            break;
        }
        match(TokenKind::Case);
        
        ExprPtr case_value = nullptr;
        if (!check(TokenKind::MatchArrow))
        {
            if (check(TokenKind::Identifier) && peek().text == "_")
            {
                consume(TokenKind::Identifier, "expected identifier");
            }
            else
            {
                case_value = parse_expression();
            }
        }
        consume(TokenKind::MatchArrow, "expected '=>' after case value");
        
        std::vector<StmtPtr> body;
        while (!check(TokenKind::Case) && !check(TokenKind::End) && !check(TokenKind::Eof))
        {
            skip_newlines();
            if (check(TokenKind::Case) || check(TokenKind::End) || check(TokenKind::Eof))
            {
                break;
            }
            body.push_back(parse_statement());
            statement_end();
        }
        cases.push_back(MatchCase(std::move(case_value), std::move(body)));
    }
    consume(TokenKind::End, "expected 'end' to close match");
    return at(std::make_unique<MatchStmt>(std::move(subject), std::move(cases)), first);
}

StmtPtr Parser::parse_extern() {
    const Token& first = previous();
    std::string name = consume(TokenKind::Identifier, "expected function name after 'extern'").text;
    consume(TokenKind::LeftParen, "expected '(' after extern function name");
    std::vector<Function::Parameter> params;
    if (!check(TokenKind::RightParen))
    {
        do
        {
            std::string param_name = consume(TokenKind::Identifier, "expected parameter name").text;
            consume(TokenKind::Colon, "expected ':' after parameter name");
            Type param_pointee = Type::I32;
            std::string param_struct_name;
            Callback callback;
            Type param_type = parse_type(param_pointee, param_struct_name, &callback);
            params.push_back(Function::Parameter{param_name, param_type, param_pointee, param_struct_name, callback});
        } while (match(TokenKind::Comma));
    }
    consume(TokenKind::RightParen, "expected ')' after parameters");
    consume(TokenKind::Colon, "expected ':' after parameters");
    Type return_pointee = Type::I32;
    std::string return_struct_name;
    Callback callback;
    Type return_type = parse_type(return_pointee, return_struct_name, &callback);
    statement_end();
    auto decl = std::make_unique<ExternFuncDecl>(name, std::move(params), return_type, return_struct_name);
    decl->return_pointee = return_pointee;
    decl->return_callback = callback;
    return at(std::move(decl), first);
}

StmtPtr Parser::parse_for() {
    const Token& first = previous();
    std::string var = consume(TokenKind::Identifier, "expected loop variable name").text;
    consume(TokenKind::Equal, "expected '=' after loop variable");
    ExprPtr start = parse_expression();
    consume(TokenKind::Comma, "expected ',' after loop start");
    ExprPtr end = parse_expression();
    ExprPtr step = at(std::make_unique<IntExpr>(1), first);
    if (match(TokenKind::Comma))
    {
        step = parse_expression();
    }
    consume(TokenKind::Do, "expected 'do' after loop end");
    statement_end();

    const std::string loop_label = "loop_" + std::to_string(temp_++);
    const std::string body_label = "body_" + std::to_string(temp_++);
    const std::string end_label = "end_" + std::to_string(temp_++);
    const std::string inc_label = "inc_" + std::to_string(temp_++);

    const std::string old_break = break_label_;
    const std::string old_continue = continue_label_;
    break_label_ = end_label;
    continue_label_ = inc_label;

    std::vector<StmtPtr> body;
    while (!check(TokenKind::End) && !check(TokenKind::Eof))
    {
        skip_newlines();
        if (check(TokenKind::End) || check(TokenKind::Eof))
        {
            break;
        }
        body.push_back(parse_statement());
        statement_end();
    }

    break_label_ = old_break;
    continue_label_ = old_continue;

    consume(TokenKind::End, "expected 'end' to close for loop");
    return at(std::make_unique<ForStmt>(std::move(var), std::move(start), std::move(end),
                                        std::move(step), std::move(body), loop_label, body_label,
                                        end_label, inc_label), first);
}

StmtPtr Parser::parse_for_in() {
    const Token& first = previous();
    std::string var = consume(TokenKind::Identifier, "expected variable name").text;
    std::string index_var;
    if (match(TokenKind::Comma))
    {
        index_var = consume(TokenKind::Identifier, "expected variable name").text;
    }
    consume(TokenKind::In, "expected 'in' after loop variable(s)");
    std::string array_name = consume(TokenKind::Identifier, "expected array name").text;
    consume(TokenKind::Do, "expected 'do' after array name");
    statement_end();

    const std::string loop_label = "loop_" + std::to_string(temp_++);
    const std::string body_label = "body_" + std::to_string(temp_++);
    const std::string end_label = "end_" + std::to_string(temp_++);
    const std::string inc_label = "inc_" + std::to_string(temp_++);

    const std::string old_break = break_label_;
    const std::string old_continue = continue_label_;
    break_label_ = end_label;
    continue_label_ = inc_label;

    std::vector<StmtPtr> body;
    while (!check(TokenKind::End) && !check(TokenKind::Eof))
    {
        skip_newlines();
        if (check(TokenKind::End) || check(TokenKind::Eof))
        {
            break;
        }
        body.push_back(parse_statement());
        statement_end();
    }

    break_label_ = old_break;
    continue_label_ = old_continue;

    consume(TokenKind::End, "expected 'end' to close for loop");
    return at(std::make_unique<ForInStmt>(std::move(var), std::move(index_var),
                                          std::move(array_name), std::move(body),
                                          loop_label, body_label, end_label, inc_label), first);
}

StmtPtr Parser::parse_decl() {
    const Token& first = peek();
    bool is_const = match(TokenKind::Const);
    match(TokenKind::Var);
    std::string name = consume(TokenKind::Identifier, "expected variable name").text;
    Type type = Type::I32;
    Type pointee = Type::I32;
    std::string struct_name;
    Callback callback;
    bool has_type = false;
    if (match(TokenKind::Colon))
    {
        has_type = true;
        type = parse_type(pointee, struct_name, &callback);
    }
    consume(TokenKind::Equal, "expected '=' after variable name");
    ExprPtr value = parse_expression();
    if (!has_type)
    {
        if (value->type == Type::F64)
        {
            type = Type::F64;
        }
        else if (value->type == Type::I32)
        {
            bool is_call = dynamic_cast<const CallExpr*>(value.get()) != nullptr
                        || dynamic_cast<const MethodCallExpr*>(value.get()) != nullptr
                        || dynamic_cast<const EnumVariantExpr*>(value.get()) != nullptr;
            if (!is_call)
            {
                type = Type::I64;
            }
            else
            {
                type = value->type;
            }
        }
        else if (auto* bin = dynamic_cast<const BinaryExpr*>(value.get()))
        {
            if (bin->op == BinOp::Add || bin->op == BinOp::Sub || bin->op == BinOp::Mul ||
                bin->op == BinOp::Div || bin->op == BinOp::Mod)
            {
                type = Type::I64;
            }
            else
            {
                type = value->type;
            }
        }
        else
        {
            type = value->type;
        }
        if (type == Type::Struct)
        {
            if (const auto* sl = dynamic_cast<const StructLiteralExpr*>(value.get()))
            {
                struct_name = sl->struct_name;
            }
            else if (const auto* call = dynamic_cast<const CallExpr*>(value.get()))
            {
                struct_name = call->struct_name;
            }
        }
    }
    auto decl = std::make_unique<DeclStmt>(name, type, pointee, struct_name, std::move(value), is_const);
    decl->has_type = has_type;
    decl->callback = callback;
    return at(std::move(decl), first);
}

StmtPtr Parser::parse_array_decl() {
    const Token& first = peek();
    bool is_const = match(TokenKind::Const);
    match(TokenKind::Var);
    std::string name = consume(TokenKind::Identifier, "expected array name").text;
    consume(TokenKind::LeftBracket, "expected '[' after array name");
    ExprPtr size_expr = parse_expression();
    consume(TokenKind::RightBracket, "expected ']' after array size");
    auto* int_expr = dynamic_cast<const IntExpr*>(size_expr.get());
    if (!int_expr)
    {
        fail(peek(), "array size must be an integer literal");
    }
    std::int32_t size = int_expr->value;
    return at(std::make_unique<ArrayDeclStmt>(name, size, is_const), first);
}

ExprPtr Parser::parse_array_access() {
    const Token& token = peek();
    std::string name = consume(TokenKind::Identifier, "expected array name").text;
    consume(TokenKind::LeftBracket, "expected '[' after array name");
    ExprPtr index = parse_expression();
    consume(TokenKind::RightBracket, "expected ']' after index");
    return at(std::make_unique<ArrayAccessExpr>(name, std::move(index)), token);
}

ExprPtr Parser::parse_logical_or() {
    ExprPtr expr = parse_logical_and();

    while (check(TokenKind::Or))
    {
        const Token& op_token = peek();
        ++current_;
        expr = at(std::make_unique<BinaryExpr>(BinOp::Or, std::move(expr), parse_logical_and()), op_token);
    }

    return expr;
}

ExprPtr Parser::parse_logical_and() {
    ExprPtr expr = parse_logical_not();

    while (check(TokenKind::And))
    {
        const Token& op_token = peek();
        ++current_;
        expr = at(std::make_unique<BinaryExpr>(BinOp::And, std::move(expr), parse_logical_not()), op_token);
    }

    return expr;
}

ExprPtr Parser::parse_logical_not() {
    return parse_comparison();
}

ExprPtr Parser::parse_concat() {
    ExprPtr expr = parse_logical_or();

    while (check(TokenKind::Concat))
    {
        const Token& op_token = peek();
        ++current_;
        ExprPtr right = parse_logical_or();
        auto bin = std::make_unique<BinaryExpr>(BinOp::Concat, std::move(expr), std::move(right));
        bin->type = Type::Str;
        expr = at(std::move(bin), op_token);
    }

    return expr;
}

ExprPtr Parser::parse_expression() {
    return parse_concat();
}

ExprPtr Parser::parse_comparison() {
    ExprPtr expr = parse_addition();

    while (check(TokenKind::Less) || check(TokenKind::LessEqual) ||
           check(TokenKind::Greater) || check(TokenKind::GreaterEqual) ||
           check(TokenKind::EqualEqual) || check(TokenKind::NotEqual))
    {
        BinOp op;
        if (peek().kind == TokenKind::Less)
        {
            op = BinOp::Lt;
        }
        else if (peek().kind == TokenKind::LessEqual)
        {
            op = BinOp::Le;
        }
        else if (peek().kind == TokenKind::Greater)
        {
            op = BinOp::Gt;
        }
        else if (peek().kind == TokenKind::GreaterEqual)
        {
            op = BinOp::Ge;
        }
        else if (peek().kind == TokenKind::EqualEqual)
        {
            op = BinOp::Eq;
        }
        else
        {
            op = BinOp::Ne;
        }
        const Token& op_token = peek();
        ++current_;
        expr = at(std::make_unique<BinaryExpr>(op, std::move(expr), parse_addition()), op_token);
    }

    return expr;
}

ExprPtr Parser::parse_addition() {
    ExprPtr expr = parse_multiplication();

    while (check(TokenKind::Plus) || check(TokenKind::Minus))
    {
        BinOp op;
        if (peek().kind == TokenKind::Plus)
        {
            op = BinOp::Add;
        }
        else
        {
            op = BinOp::Sub;
        }
        const Token& op_token = peek();
        ++current_;
        ExprPtr right = parse_multiplication();
        if (op == BinOp::Add && expr->type == Type::Str && right->type == Type::Str)
        {
            fail(op_token, "cannot concatenate strings with +. use .. instead");
        }
        expr = at(std::make_unique<BinaryExpr>(op, std::move(expr), std::move(right)), op_token);
    }

    return expr;
}

ExprPtr Parser::parse_multiplication() {
    ExprPtr expr = parse_unary();

    while (check(TokenKind::Star) || check(TokenKind::Slash) || check(TokenKind::Modulo))
    {
        BinOp op;
        if (peek().kind == TokenKind::Star)
        {
            op = BinOp::Mul;
        }
        else if (peek().kind == TokenKind::Slash)
        {
            op = BinOp::Div;
        }
        else if (peek().kind == TokenKind::Modulo)
        {
            op = BinOp::Mod;
        }
        const Token& op_token = peek();
        ++current_;
        expr = at(std::make_unique<BinaryExpr>(op, std::move(expr), parse_unary()), op_token);
    }

    return expr;
}

ExprPtr Parser::parse_unary() {
    const Token& token = peek();
    if (match(TokenKind::Bang))
    {
        return at(std::make_unique<UnaryExpr>(UnaryOp::Not, parse_unary()), token);
    }

    if (match(TokenKind::Minus))
    {
        auto zero = at(std::make_unique<IntExpr>(0), token);
        return at(std::make_unique<BinaryExpr>(BinOp::Sub, std::move(zero), parse_unary()), token);
    }

    if (match(TokenKind::Address))
    {
        const Token& addr_token = previous();
        ExprPtr operand = parse_unary();
        return at(std::make_unique<AddressOfExpr>(std::move(operand)), addr_token);
    }

    if (match(TokenKind::Inc))
    {
        const Token& op_token = previous();
        ExprPtr operand = parse_unary();
        return at(std::make_unique<IncDecExpr>(std::move(operand), IncDecExpr::Op::PreInc), op_token);
    }

    if (match(TokenKind::Dec))
    {
        const Token& op_token = previous();
        ExprPtr operand = parse_unary();
        return at(std::make_unique<IncDecExpr>(std::move(operand), IncDecExpr::Op::PreDec), op_token);
    }

    return parse_primary();
}

ExprPtr Parser::parse_primary() {
    const Token& token = peek();

    if (check(TokenKind::I32) || check(TokenKind::I64) || check(TokenKind::F32) || check(TokenKind::F64))
    {
        Type target = Type::I32;
        if (check(TokenKind::I64)) target = Type::I64;
        else if (check(TokenKind::F32)) target = Type::F32;
        else if (check(TokenKind::F64)) target = Type::F64;
        ++current_;
        consume(TokenKind::LeftParen, "expected '(' after cast type");
        auto operand = parse_expression();
        consume(TokenKind::RightParen, "expected ')' after cast");
        return at(std::make_unique<CastExpr>(target, std::move(operand)), token);
    }

    if (match(TokenKind::StringLiteral))
    {
        return at(std::make_unique<StringExpr>(token.text), token);
    }

    if (match(TokenKind::Float))
    {
        double value = 0.0;
        try
        {
            value = std::stod(token.text);
        }
        catch (const std::exception&)
        {
            fail(token, "floating point literal is outside the supported range");
        }
        return at(std::make_unique<FloatExpr>(value), token);
    }

    if (match(TokenKind::Number))
    {
        long long value = 0;
        try
        {
            value = std::stoll(token.text);
        }
        catch (const std::exception&)
        {
            value = std::numeric_limits<long long>::max();
        }
        if (value > std::numeric_limits<std::int32_t>::max())
        {
            fail(token, "integer literal is outside the supported range");
        }
        return at(std::make_unique<IntExpr>(static_cast<std::int32_t>(value)), token);
    }

    if (match(TokenKind::True))
    {
        return at(std::make_unique<BoolExpr>(true), token);
    }

    if (match(TokenKind::False))
    {
        return at(std::make_unique<BoolExpr>(false), token);
    }

    if (match(TokenKind::Null))
    {
        return at(std::make_unique<NullExpr>(), token);
    }

    if (match(TokenKind::LeftBracket))
    {
        return parse_array_literal();
    }

    if (match(TokenKind::LeftParen))
    {
        ExprPtr expr = parse_expression();
        consume(TokenKind::RightParen, "expected ')'");
        return expr;
    }

    if (match(TokenKind::Identifier))
    {
        std::string name = token.text;

        if (check(TokenKind::Dot) && is_builtin_module(name))
        {
            consume(TokenKind::Dot, "expected '.'");
            std::string func_name = consume(TokenKind::Identifier, "expected function name").text;
            consume(TokenKind::LeftParen, "expected '(' after module function");
            std::vector<ExprPtr> args;
            if (!check(TokenKind::RightParen))
            {
                do
                {
                    args.push_back(parse_expression());
                } while (match(TokenKind::Comma));
            }
            consume(TokenKind::RightParen, "expected ')' after module call arguments");
            auto call = std::make_unique<CallExpr>(name, func_name, std::move(args));
            const ModuleFunction* mfn = find_module_func(name, func_name);
            if (mfn)
            {
                call->type = mfn->return_type;
            }
            return at(std::move(call), token);
        }

    if (check(TokenKind::LeftBrace) && find_struct(program_, name))
    {
        return parse_struct_literal(name);
    }

    if (const auto* ed = find_enum(program_, name))
    {
        if (match(TokenKind::Dot))
        {
            std::string variant = consume(TokenKind::Identifier, "expected variant name").text;
            int val = 0;
            bool found = false;
            for (const auto& var : ed->variants)
            {
                if (var.name == variant)
                {
                    val = var.value;
                    found = true;
                    break;
                }
            }
            if (!found)
            {
                fail(peek(), "unknown variant '" + variant + "' in enum '" + name + "'");
            }
            return at(std::make_unique<EnumVariantExpr>(name, variant, val), token);
        }
        fail(peek(), "expected '.' after enum name '" + name + "'");
    }

        if (check(TokenKind::LeftBracket))
        {
            consume(TokenKind::LeftBracket, "expected '['");
            ExprPtr index = parse_expression();
            consume(TokenKind::RightBracket, "expected ']'");
            return at(std::make_unique<ArrayAccessExpr>(name, std::move(index)), token);
        }

        if (!match(TokenKind::LeftParen))
        {
            ExprPtr expr = at(std::make_unique<NameExpr>(name), token);
            if (match(TokenKind::Inc))
            {
                expr = at(std::make_unique<IncDecExpr>(std::move(expr), IncDecExpr::Op::PostInc), token);
            }
            else if (match(TokenKind::Dec))
            {
                expr = at(std::make_unique<IncDecExpr>(std::move(expr), IncDecExpr::Op::PostDec), token);
            }
            while (check(TokenKind::Dot))
            {
                consume(TokenKind::Dot, "expected '.'");
                std::string member = consume(TokenKind::Identifier, "expected member name after '.'").text;
                if (check(TokenKind::LeftParen))
                {
                    consume(TokenKind::LeftParen, "expected '(' after method name");
                    std::vector<ExprPtr> args;
                    if (!check(TokenKind::RightParen))
                    {
                        do
                        {
                            args.push_back(parse_expression());
                        } while (match(TokenKind::Comma));
                    }
                    consume(TokenKind::RightParen, "expected ')' after method call arguments");
                    expr = at(std::make_unique<MethodCallExpr>(std::move(expr), std::move(member), std::move(args)), token);
                }
                else
                {
                    expr = at(std::make_unique<StructAccessExpr>(std::move(expr), std::move(member)), token);
                }
            }
            return expr;
        }

        std::vector<ExprPtr> args;
        if (!check(TokenKind::RightParen))
        {
            do
            {
                args.push_back(parse_expression());
            } while (match(TokenKind::Comma));
        }
        consume(TokenKind::RightParen, "expected ')' after call arguments");
        auto call = std::make_unique<CallExpr>(name, std::move(args));
        if (name == "input")
        {
            call->type = Type::Str;
        }
        for (const auto& fn : program_.functions)
        {
            if (fn.name == name)
            {
                call->struct_name = fn.return_struct_name;
                if (fn.return_type == Type::Struct)
                {
                    call->type = Type::Struct;
                }
                break;
            }
        }
        ExprPtr result = at(std::move(call), token);
        while (match(TokenKind::Dot))
        {
            std::string field = consume(TokenKind::Identifier, "expected member name after '.'").text;
            result = at(std::make_unique<StructAccessExpr>(std::move(result), std::move(field)), token);
        }
        return result;
    }

    fail(peek(), "expected an expression");
}

ExprPtr Parser::parse_array_literal() {
    std::vector<ExprPtr> elements;
    
    if (check(TokenKind::RightBracket)) {
        return at(std::make_unique<ArrayLiteralExpr>(std::move(elements)), peek());
    }

    do {
        elements.push_back(parse_expression());
    } while (match(TokenKind::Comma));

    consume(TokenKind::RightBracket, "expected ']' after array literal");
    return at(std::make_unique<ArrayLiteralExpr>(std::move(elements)), peek());
}

Type Parser::parse_type(Type& out_pointee, std::string& out_struct_name, Callback* callback) {
    Type type = Type::I32;
    out_pointee = Type::I32;
    out_struct_name = "";

    if (match(TokenKind::Fn))
    {
        if (!callback) fail(previous(), "callback type not supported here");
        auto sig = std::make_shared<Signature>();
        consume(TokenKind::LeftParen, "expected '(' in callback type");
        if (!check(TokenKind::RightParen))
        {
            do {
                TypeSpec param;
                param.type = parse_type(param.pointee, param.struct_name, &param.callback);
                if (param.type == Type::Void) fail(previous(), "callback parameter cannot be void");
                sig->params.push_back(std::move(param));
            } while (match(TokenKind::Comma));
        }
        consume(TokenKind::RightParen, "expected ')' in callback type");
        consume(TokenKind::Arrow, "expected '->' in callback type");
        sig->result.type = parse_type(sig->result.pointee, sig->result.struct_name, &sig->result.callback);
        *callback = std::move(sig);
        return Type::Callback;
    }

    if (match(TokenKind::Ptr))
    {
        type = Type::Ptr;
        if (match(TokenKind::I32)) out_pointee = Type::I32;
        else if (match(TokenKind::I64)) out_pointee = Type::I64;
        else if (match(TokenKind::F32)) out_pointee = Type::F32;
        else if (match(TokenKind::F64)) out_pointee = Type::F64;
        else if (match(TokenKind::Bool)) out_pointee = Type::Bool;
        else if (match(TokenKind::String)) out_pointee = Type::Str;
        else if (match(TokenKind::Struct) || check(TokenKind::Identifier))
        {
            out_pointee = Type::Struct;
            out_struct_name = consume(TokenKind::Identifier, "expected struct name").text;
        }
        else fail(peek(), "expected pointee type after 'ptr'");
        return type;
    }

    if (match(TokenKind::Array))
    {
        type = Type::Array;
        if (check(TokenKind::F32)) fail(peek(), "managed f32 arrays are not supported; use ptr f32");
        if (match(TokenKind::I32)) out_pointee = Type::I32;
        else if (match(TokenKind::I64)) out_pointee = Type::I64;
        else if (match(TokenKind::F64)) out_pointee = Type::F64;
        else if (match(TokenKind::Bool)) out_pointee = Type::Bool;
        else if (match(TokenKind::String)) out_pointee = Type::Str;
        else if (match(TokenKind::Struct))
        {
            out_pointee = Type::Struct;
            out_struct_name = consume(TokenKind::Identifier, "expected struct name").text;
        }
        else fail(peek(), "expected element type after 'array'");
        return type;
    }

    if (match(TokenKind::I32)) type = Type::I32;
    else if (match(TokenKind::I64)) type = Type::I64;
    else if (match(TokenKind::F32)) type = Type::F32;
    else if (match(TokenKind::F64)) type = Type::F64;
    else if (match(TokenKind::Bool)) type = Type::Bool;
    else if (match(TokenKind::String)) type = Type::Str;
    else if (match(TokenKind::Void)) type = Type::Void;
    else if (match(TokenKind::Struct))
    {
        type = Type::Struct;
        out_struct_name = consume(TokenKind::Identifier, "expected struct name").text;
    }
    else if (find_struct(program_, peek().text))
    {
        type = Type::Struct;
        out_struct_name = consume(TokenKind::Identifier, "expected struct name").text;
    }
    else if (find_enum(program_, peek().text))
    {
        type = Type::I32;  // enums are stored as i32
        out_struct_name = consume(TokenKind::Identifier, "expected enum name").text;
    }
    else fail(peek(), "expected type");

    return type;
}

ExprPtr Parser::parse_address() {
    const Token& token = consume(TokenKind::Address, "expected 'address'");
    ExprPtr operand = parse_unary();
    return at(std::make_unique<AddressOfExpr>(std::move(operand)), token);
}

ExprPtr Parser::parse_deref(ExprPtr base) {
    const Token& token = peek();
    consume(TokenKind::Dot, "expected '.'");
    std::string member = consume(TokenKind::Identifier, "expected member name after '.'").text;
    return at(std::make_unique<DerefExpr>(std::move(base), std::move(member)), token);
}

StmtPtr Parser::parse_deref_assign() {
    const Token& first = peek();
    std::string name = consume(TokenKind::Identifier, "expected pointer name").text;
    ExprPtr object = at(std::make_unique<NameExpr>(name), first);
    consume(TokenKind::Dot, "expected '.'");
    std::string member = consume(TokenKind::Identifier, "expected member name after '.'").text;
    while (match(TokenKind::Dot))
    {
        object = at(std::make_unique<StructAccessExpr>(std::move(object), member), first);
        member = consume(TokenKind::Identifier, "expected member name after '.'").text;
    }
    consume(TokenKind::Equal, "expected '=' after member");
    ExprPtr value = parse_expression();
    return at(std::make_unique<DerefAssignStmt>(
        std::move(object), member, std::move(value)), first);
}

StructDef Parser::parse_struct_def() {
    consume(TokenKind::Struct, "expected 'struct'");
    std::string name = consume(TokenKind::Identifier, "expected struct name").text;
    StructDef def;
    def.name = name;

    if (match(TokenKind::LeftBrace))
    {
        while (!check(TokenKind::RightBrace) && !check(TokenKind::Eof))
        {
            skip_newlines();
            if (check(TokenKind::RightBrace) || check(TokenKind::Eof))
            {
                break;
            }
            std::string field_name = consume(TokenKind::Identifier, "expected field name").text;
            consume(TokenKind::Colon, "expected ':' after field name");
            Type field_type = Type::I32;
            Type field_pointee = Type::I32;
            std::string field_struct_name;
            field_type = parse_type(field_pointee, field_struct_name);
            bool has_default = false;
            std::int32_t default_value = 0;
            double default_float = 0.0;
            if (match(TokenKind::Equal))
            {
                auto expr = parse_expression();
                if (auto* int_expr = dynamic_cast<const IntExpr*>(expr.get()))
                {
                    default_value = int_expr->value;
                    default_float = int_expr->value;
                }
                else if (auto* float_expr = dynamic_cast<const FloatExpr*>(expr.get());
                         float_expr && (field_type == Type::F32 || field_type == Type::F64))
                    default_float = float_expr->value;
                else
                    fail(peek(), "default value must be a compatible numeric literal");
                has_default = true;
            }
            def.fields.push_back(StructField{field_name, field_type, field_struct_name, has_default, default_value, field_pointee, default_float});
            statement_end();
        }
        consume(TokenKind::RightBrace, "expected '}' to close struct");
    }
    else
    {
        while (!check(TokenKind::End) && !check(TokenKind::Eof))
        {
            skip_newlines();
            if (check(TokenKind::End) || check(TokenKind::Eof))
            {
                break;
            }
            std::string field_name = consume(TokenKind::Identifier, "expected field name").text;
            consume(TokenKind::Colon, "expected ':' after field name");
            Type field_type = Type::I32;
            Type field_pointee = Type::I32;
            std::string field_struct_name;
            field_type = parse_type(field_pointee, field_struct_name);
            bool has_default = false;
            std::int32_t default_value = 0;
            double default_float = 0.0;
            if (match(TokenKind::Equal))
            {
                auto expr = parse_expression();
                if (auto* int_expr = dynamic_cast<const IntExpr*>(expr.get()))
                {
                    default_value = int_expr->value;
                    default_float = int_expr->value;
                }
                else if (auto* float_expr = dynamic_cast<const FloatExpr*>(expr.get());
                         float_expr && (field_type == Type::F32 || field_type == Type::F64))
                    default_float = float_expr->value;
                else
                    fail(peek(), "default value must be a compatible numeric literal");
                has_default = true;
            }
            def.fields.push_back(StructField{field_name, field_type, field_struct_name, has_default, default_value, field_pointee, default_float});
            statement_end();
        }
        consume(TokenKind::End, "expected 'end' to close struct");
    }

    return def;
}

ExprPtr Parser::parse_struct_literal(std::string struct_name) {
    consume(TokenKind::LeftBrace, "expected '{' after struct name");
    std::vector<ExprPtr> fields;
    if (!check(TokenKind::RightBrace))
    {
        do
        {
            fields.push_back(parse_expression());
        } while (match(TokenKind::Comma));
    }
    consume(TokenKind::RightBrace, "expected '}' after struct fields");
    return at(std::make_unique<StructLiteralExpr>(struct_name, std::move(fields)), peek());
}

EnumDef Parser::parse_enum_def() {
    consume(TokenKind::Enum, "expected 'enum'");
    std::string name = consume(TokenKind::Identifier, "expected enum name").text;
    EnumDef def;
    def.name = name;

    if (match(TokenKind::LeftBrace))
    {
        int value = 0;
        while (!check(TokenKind::RightBrace) && !check(TokenKind::Eof))
        {
            skip_newlines();
            if (check(TokenKind::RightBrace) || check(TokenKind::Eof))
            {
                break;
            }
            std::string variant_name = consume(TokenKind::Identifier, "expected variant name").text;
            if (match(TokenKind::Equal))
            {
                value = std::stoi(consume(TokenKind::Number, "expected integer value").text);
            }
            def.variants.push_back(EnumVariant{variant_name, value});
            value++;
            statement_end();
        }
        consume(TokenKind::RightBrace, "expected '}' to close enum");
    }
    else
    {
        int value = 0;
        while (!check(TokenKind::End) && !check(TokenKind::Eof))
        {
            skip_newlines();
            if (check(TokenKind::End) || check(TokenKind::Eof))
            {
                break;
            }
            std::string variant_name = consume(TokenKind::Identifier, "expected variant name").text;
            if (match(TokenKind::Equal))
            {
                value = std::stoi(consume(TokenKind::Number, "expected integer value").text);
            }
            def.variants.push_back(EnumVariant{variant_name, value});
            value++;
            statement_end();
        }
        consume(TokenKind::End, "expected 'end' to close enum");
    }
    return def;
}

}

