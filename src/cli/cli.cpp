#include "cli.h"

#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace yuki
{

std::string read_file(const std::string& path) {
    std::ifstream file(path);
    if (!file)
    {
        throw std::runtime_error("cannot open input file: " + path);
    }
    std::ostringstream contents;
    contents << file.rdbuf();
    return contents.str();
}

void write_file(const std::string& path, const std::string& contents) {
    std::ofstream file(path);
    if (!file)
    {
        throw std::runtime_error("cannot write output file: " + path);
    }
    file << contents;
}

}
