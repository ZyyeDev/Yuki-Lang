#include "lexer.h"

#include <cctype>
#include <stdexcept>
#include <string>

namespace yuki
{

Lexer::Lexer(const std::string& source) : source_(source) {}

std::vector<Token> Lexer::scan()
{
    std::vector<Token> result;

    while (!at_end())
    {
        const char c = peek();

        if (c == ' ' || c == '\t' || c == '\r')
        {
            advance();
            continue;
        }

        if (c == '\n')
        {
            result.push_back({TokenKind::Newline, "\n", line_, column_});
            advance();
            ++line_;
            column_ = 1;
            continue;
        }

        if (c == '-' && peek_next() == '-')
        {
            while (!at_end() && peek() != '\n')
            {
                advance();
            }
            continue;
        }

        if (c == '/' && peek_next() == '*')
        {
            advance();
            advance();
            bool closed = false;
            while (!at_end())
            {
                if (peek() == '*' && peek_next() == '/')
                {
                    advance();
                    advance();
                    closed = true;
                    break;
                }
                if (peek() == '\n')
                {
                    result.push_back({TokenKind::Newline, "\n", line_, column_});
                    advance();
                    ++line_;
                    column_ = 1;
                    continue;
                }
                advance();
            }
            if (!closed)
            {
                throw CompileError("unterminated block comment", line_, column_);
            }
            continue;
        }

        if (std::isalpha(static_cast<unsigned char>(c)) || c == '_')
        {
            result.push_back(identifier());
            continue;
        }

        if (std::isdigit(static_cast<unsigned char>(c)))
        {
            result.push_back(number());
            continue;
        }

        const int start_line = line_;
        const int start_column = column_;

        if (c == '-' && peek_next() == '>')
        {
            advance();
            advance();
            result.push_back({TokenKind::Arrow, "->", start_line, start_column});
            continue;
        }

        if (c == '=' && peek_next() == '>')
        {
            advance();
            advance();
            result.push_back({TokenKind::MatchArrow, "=>", start_line, start_column});
            continue;
        }

        if (c == '<' && peek_next() == '=')
        {
            advance();
            advance();
            result.push_back({TokenKind::LessEqual, "<=", start_line, start_column});
            continue;
        }

        if (c == '>' && peek_next() == '=')
        {
            advance();
            advance();
            result.push_back({TokenKind::GreaterEqual, ">=", start_line, start_column});
            continue;
        }

        if (c == '=' && peek_next() == '=')
        {
            advance();
            advance();
            result.push_back({TokenKind::EqualEqual, "==", start_line, start_column});
            continue;
        }

        if (c == '!' && peek_next() == '=')
        {
            advance();
            advance();
            result.push_back({TokenKind::NotEqual, "!=", start_line, start_column});
            continue;
        }

        if (c == '!')
        {
            advance();
            result.push_back({TokenKind::Bang, "!", start_line, start_column});
            continue;
        }

        if (c == '&' && peek_next() == '&')
        {
            advance();
            advance();
            result.push_back({TokenKind::And, "&&", start_line, start_column});
            continue;
        }

        if (c == '|' && peek_next() == '|')
        {
            advance();
            advance();
            result.push_back({TokenKind::Or, "||", start_line, start_column});
            continue;
        }

        if (c == '<')
        {
            advance();
            result.push_back({TokenKind::Less, "<", start_line, start_column});
            continue;
        }

        if (c == '>')
        {
            advance();
            result.push_back({TokenKind::Greater, ">", start_line, start_column});
            continue;
        }

        if (c == '"')
        {
            const int start_line = line_;
            const int start_column = column_;
            std::string text;
            advance();
            while (!at_end() && peek() != '"')
            {
                if (peek() == '\\')
                {
                    advance();
                    if (at_end())
                    {
                        break;
                    }
                    char next = peek();
                    switch (next)
                    {
                        case 'n': text += '\n'; break;
                        case 't': text += '\t'; break;
                        case 'r': text += '\r'; break;
                        case '\\': text += '\\'; break;
                        case '"': text += '"'; break;
                        default: text += next; break;
                    }
                    advance();
                    continue;
                }
                text += peek();
                advance();
            }
            if (at_end())
            {
                throw CompileError("unterminated string literal", start_line, start_column);
            }
            advance();
            result.push_back({TokenKind::StringLiteral, text, start_line, start_column});
            continue;
        }

        if (c == '.' && peek_next() == '.')
        {
            if (peek_next(2) == '=')
            {
                advance();
                advance();
                advance();
                result.push_back({TokenKind::Range, "...", start_line, start_column});
            }
            else
            {
                advance();
                advance();
                result.push_back({TokenKind::Concat, "..", start_line, start_column});
            }
            continue;
        }

        if (c == '.')
        {
            advance();
            result.push_back({TokenKind::Dot, ".", start_line, start_column});
            continue;
        }

        TokenKind kind;
        switch (c)
        {
            case '(': kind = TokenKind::LeftParen; break;
            case ')': kind = TokenKind::RightParen; break;
            case '[': kind = TokenKind::LeftBracket; break;
            case ']': kind = TokenKind::RightBracket; break;
            case ':': kind = TokenKind::Colon; break;
            case ',': kind = TokenKind::Comma; break;
            case '+':
                if (peek_next() == '+')
                {
                    result.push_back({TokenKind::Inc, "++", line_, column_});
                    advance();
                    advance();
                    continue;
                }
                if (peek_next() == '=')
                {
                    result.push_back({TokenKind::PlusEqual, "+=", line_, column_});
                    advance();
                    advance();
                    continue;
                }
                kind = TokenKind::Plus;
                break;
            case '-':
                if (peek_next() == '-')
                {
                    result.push_back({TokenKind::Dec, "--", line_, column_});
                    advance();
                    advance();
                    continue;
                }
                if (peek_next() == '=')
                {
                    result.push_back({TokenKind::MinusEqual, "-=", line_, column_});
                    advance();
                    advance();
                    continue;
                }
                kind = TokenKind::Minus;
                break;
            case '*':
                if (peek_next() == '=')
                {
                    result.push_back({TokenKind::StarEqual, "*=", line_, column_});
                    advance();
                    advance();
                    continue;
                }
                kind = TokenKind::Star;
                break;
            case '/':
                if (peek_next() == '=')
                {
                    result.push_back({TokenKind::SlashEqual, "/=", line_, column_});
                    advance();
                    advance();
                    continue;
                }
                kind = TokenKind::Slash;
                break;
            case '%':
                if (peek_next() == '=')
                {
                    result.push_back({TokenKind::ModuloEqual, "%=", line_, column_});
                    advance();
                    advance();
                    continue;
                }
                kind = TokenKind::Modulo;
                break;
            case '=':
                kind = TokenKind::Equal;
                break;
            case '&': kind = TokenKind::Ampersand; break;
            case '|': kind = TokenKind::Pipe; break;
            case '!': kind = TokenKind::Bang; break;
            case '{': kind = TokenKind::LeftBrace; break;
            case '}': kind = TokenKind::RightBrace; break;
            default:
                throw CompileError(std::string("unexpected character '") + c + "'",
                                   line_, column_);
        }

        result.push_back({kind, std::string(1, c), line_, column_});
        advance();
    }

    result.push_back({TokenKind::Eof, "", line_, column_});
    return result;
}

bool Lexer::at_end() const {
    return pos_ >= source_.size();
}

char Lexer::peek() const {
    if (at_end())
    {
        return '\0';
    }
    return source_[pos_];
}

char Lexer::peek_next() const {
    return peek_next(1);
}

char Lexer::peek_next(std::size_t n) const {
    if (pos_ + n >= source_.size())
    {
        return '\0';
    }
    return source_[pos_ + n];
}

void Lexer::advance() {
    if (!at_end())
    {
        ++pos_;
        ++column_;
    }
}

Token Lexer::identifier() {
    const int line = line_;
    const int column = column_;
    const std::size_t start = pos_;

    while (std::isalnum(static_cast<unsigned char>(peek())) || peek() == '_')
    {
        advance();
    }

    std::string text = source_.substr(start, pos_ - start);
    TokenKind kind = TokenKind::Identifier;

    if (text == "function")
    {
        kind = TokenKind::Fn;
    }
    else if (text == "return")
    {
        kind = TokenKind::Return;
    }
    else if (text == "end")
    {
        kind = TokenKind::End;
    }
    else if (text == "void")
    {
        kind = TokenKind::Void;
    }
    else if (text == "i32")
    {
        kind = TokenKind::I32;
    }
    else if (text == "i64")
    {
        kind = TokenKind::I64;
    }
    else if (text == "f32")
    {
        kind = TokenKind::F32;
    }
    else if (text == "f64")
    {
        kind = TokenKind::F64;
    }
    else if (text == "bool")
    {
        kind = TokenKind::Bool;
    }
    else if (text == "string")
    {
        kind = TokenKind::String;
    }
    else if (text == "if")
    {
        kind = TokenKind::If;
    }
    else if (text == "else")
    {
        kind = TokenKind::Else;
    }
    else if (text == "while")
    {
        kind = TokenKind::While;
    }
    else if (text == "var")
    {
        kind = TokenKind::Var;
    }
    else if (text == "const")
    {
        kind = TokenKind::Const;
    }
    else if (text == "true")
    {
        kind = TokenKind::True;
    }
    else if (text == "false")
    {
        kind = TokenKind::False;
    }
    else if (text == "address")
    {
        kind = TokenKind::Address;
    }
    else if (text == "ptr")
    {
        kind = TokenKind::Ptr;
    }
    else if (text == "struct")
    {
        kind = TokenKind::Struct;
    }
    else if (text == "array")
    {
        kind = TokenKind::Array;
    }
    else if (text == "for")
    {
        kind = TokenKind::For;
    }
    else if (text == "do")
    {
        kind = TokenKind::Do;
    }
    else if (text == "null")
    {
        kind = TokenKind::Null;
    }
    else if (text == "in")
    {
        kind = TokenKind::In;
    }
    else if (text == "include")
    {
        kind = TokenKind::Include;
    }
    else if (text == "extern")
    {
        kind = TokenKind::Extern;
    }
    else if (text == "try")
    {
        kind = TokenKind::Try;
    }
    else if (text == "catch")
    {
        kind = TokenKind::Catch;
    }
    else if (text == "throw")
    {
        kind = TokenKind::Throw;
    }
    else if (text == "enum")
    {
        kind = TokenKind::Enum;
    }
    else if (text == "export")
    {
        kind = TokenKind::Export;
    }
    else if (text == "match")
    {
        kind = TokenKind::Match;
    }
    else if (text == "case")
    {
        kind = TokenKind::Case;
    }
    else if (text == "break")
    {
        kind = TokenKind::Break;
    }
    else if (text == "continue")
    {
        kind = TokenKind::Continue;
    }

    return {kind, text, line, column};
}

Token Lexer::number() {
    const int line = line_;
    const int column = column_;
    const std::size_t start = pos_;

    while (std::isdigit(static_cast<unsigned char>(peek())))
    {
        advance();
    }

    bool floating = false;
    if (peek() == '.' && std::isdigit(static_cast<unsigned char>(peek_next())))
    {
        floating = true;
        advance();
        while (std::isdigit(static_cast<unsigned char>(peek())))
        {
            advance();
        }
    }

    if (peek() == 'e' || peek() == 'E')
    {
        std::size_t offset = (peek_next() == '+' || peek_next() == '-') ? 2 : 1;
        if (std::isdigit(static_cast<unsigned char>(peek_next(offset))))
        {
            floating = true;
            advance();
            if (offset == 2) advance();
            while (std::isdigit(static_cast<unsigned char>(peek()))) advance();
        }
    }

    return {floating ? TokenKind::Float : TokenKind::Number, source_.substr(start, pos_ - start), line, column};
}

}
