#include "parser.h"

#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>

namespace yuki
{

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

Parser::Parser(std::vector<Token> tokens) : tokens_(std::move(tokens)) {}

Program Parser::parse() {
    Program program;
    skip_newlines();

    while (!check(TokenKind::Eof))
    {
        program.functions.push_back(parse_function());
        skip_newlines();
    }

    if (program.functions.empty())
    {
        fail(peek(), "expected at least one function");
    }

    return program;
}

const Token& Parser::peek() const {
    return tokens_[current_];
}

const Token& Parser::previous() const {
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
            function.parameters.push_back(
                consume(TokenKind::Identifier, "expected parameter name").text);
            consume(TokenKind::Colon, "expected ':' after parameter name");
            if (!match(TokenKind::I32))
            {
                fail(peek(), "only i32 parameters are supported");
            }
        } while (match(TokenKind::Comma));
    }

    consume(TokenKind::RightParen, "expected ')' after parameters");
    consume(TokenKind::Arrow, "function return types are required; expected '->'");

    if (match(TokenKind::I32))
    {
        function.return_type = "i32";
    }
    else if (match(TokenKind::Void))
    {
        function.return_type = "void";
    }
    else
    {
        fail(peek(), "expected return type 'i32' or 'void'");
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

    if (check(TokenKind::Var) || check(TokenKind::Const)){
        return parse_decl();
    }

    if (check(TokenKind::Identifier) &&
        current_ + 1 < tokens_.size() &&
        tokens_[current_ + 1].kind == TokenKind::Equal){
        std::string name = tokens_[current_++].text;
        ++current_;
        return at(std::make_unique<AssignStmt>(name, parse_expression()), first);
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

    consume(TokenKind::End, "expected 'end' to close while loop");
    return at(std::make_unique<WhileStmt>(std::move(condition), std::move(body)), first);
}

StmtPtr Parser::parse_decl() {
    const Token& first = peek();
    bool is_const = match(TokenKind::Const);
    match(TokenKind::Var);
    std::string name = consume(TokenKind::Identifier, "expected variable name").text;
    consume(TokenKind::Equal, "expected '=' after variable name");
    ExprPtr value = parse_expression();
    return at(std::make_unique<DeclStmt>(name, std::move(value), is_const), first);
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

ExprPtr Parser::parse_expression() {
    return parse_logical_or();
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
        expr = at(std::make_unique<BinaryExpr>(op, std::move(expr), parse_multiplication()), op_token);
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

    return parse_primary();
}

ExprPtr Parser::parse_primary() {
    const Token& token = peek();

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

    if (match(TokenKind::LeftParen))
    {
        ExprPtr expr = parse_expression();
        consume(TokenKind::RightParen, "expected ')'");
        return expr;
    }

    if (match(TokenKind::Identifier))
    {
        std::string name = token.text;

        if (!match(TokenKind::LeftParen))
        {
            return at(std::make_unique<NameExpr>(name), token);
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
        return at(std::make_unique<CallExpr>(name, std::move(args)), token);
    }

    fail(peek(), "expected an expression");
}

}
