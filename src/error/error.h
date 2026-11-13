#pragma once

#include <stdexcept>
#include <string>

namespace yuki
{

struct CompileError : std::runtime_error
{
    int line;
    int column;

    CompileError(std::string message, int line, int column)
        : std::runtime_error(std::move(message)), line(line), column(column) {}
};

}
