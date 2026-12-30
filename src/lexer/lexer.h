#pragma once

#include <string>
#include <utility>
#include <vector>

#include "../error/error.h"

namespace yuki
{

enum class TokenKind
{
    Identifier,
    Number,
    Float,
    Fn,
    Return,
    End,
    Void,
    I32,
    I64,
    F32,
    F64,
    Bool,
    String,
    If,
    Else,
    While,
    Var,
    Const,
    LeftParen,
    RightParen,
    LeftBracket,
    RightBracket,
    Colon,
    Comma,
    Arrow,
    MatchArrow,
    Plus,
    Minus,
    Star,
    Slash,
    Modulo,
    Equal,
    PlusEqual,
    MinusEqual,
    StarEqual,
    SlashEqual,
    ModuloEqual,
    Ampersand,
    Pipe,
    Bang,
    And,
    Or,
    Concat,
    Range,
    DotDot,
    Inc,
    Dec,
    Less,
    LessEqual,
    Greater,
    GreaterEqual, 
    EqualEqual,
    NotEqual,
    True,
    False,
    Address,
    Ptr,
    Dot,
    Struct,
    Array,
    For,
    Do,
    Null,
    Break,
    Continue,
    In,
    Include,
    Extern,
    Try,
    Catch,
    Throw,
    Enum,
    Export,
    Match,
    Case,
    LeftBrace,
    RightBrace,
    StringLiteral,
    Newline,
    Eof
};

struct Token
{
    TokenKind kind;
    std::string text;
    int line;
    int column;
};

class Lexer
{
public:
    explicit Lexer(const std::string& source);

    std::vector<Token> scan();

private:
    const std::string& source_;
    std::size_t pos_ = 0;
    int line_ = 1;
    int column_ = 1;

    bool at_end() const;
    char peek() const;
    char peek_next() const;
    char peek_next(std::size_t n) const;
    void advance();

    Token identifier();
    Token number();
};

}
