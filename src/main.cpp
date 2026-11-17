#include "error/error.h"
#include "lexer/lexer.h"
#include "parser/parser.h"
#include "backend/backend.h"
#include "cli/cli.h"
#include "utils.h"

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <system_error>

#ifndef _WIN32
#include <sys/wait.h>
#endif

namespace fs = std::filesystem;
using yuki::CompileError;

namespace
{

struct Options
{
    std::string command;
    std::string input;
    std::string output;
};

struct TempFile
{
    std::string path;

    explicit TempFile(std::string p) : path(std::move(p)) {}
    TempFile(const TempFile&) = delete;
    TempFile& operator=(const TempFile&) = delete;

    ~TempFile()
    {
        std::error_code ignored;
        fs::remove(path, ignored);
    }
};

std::string shell_quote(const std::string& text) {
#ifdef _WIN32
    return "\"" + text + "\"";
#else
    std::string quoted = "'";
    for (const char c : text)
    {
        if (c == '\'')
        {
            quoted += "'\\''";
        }
        else
        {
            quoted += c;
        }
    }
    quoted += "'";
    return quoted;
#endif
}

int run_shell(const std::string& command) {
#ifdef _WIN32
    return std::system(("\"" + command + "\"").c_str());
#else
    const int status = std::system(command.c_str());
    if (status == -1)
    {
        return -1;
    }
    if (WIFEXITED(status))
    {
        return WEXITSTATUS(status);
    }
    if (WIFSIGNALED(status))
    {
        return 128 + WTERMSIG(status);
    }
    return status;
#endif
}

std::string compile_to_ir(const std::string& input) {
    const std::string source = yuki::read_file(input);
    yuki::Lexer lexer(source);
    yuki::Parser parser(lexer.scan());
    const yuki::Program program = parser.parse();
    yuki::LLVMBackend backend(program);
    return backend.generate_ir();
}

void build_object(const std::string& input, const std::string& object) {
    const std::string ir = compile_to_ir(input);
    TempFile ir_file(object + ".ll");
    yuki::write_file(ir_file.path, ir);

    if (run_shell("clang -c " + shell_quote(ir_file.path) + " -o " + shell_quote(object)) != 0)
    {
        throw CompileError("clang failed to compile the generated IR "
                           "(is clang installed and on PATH?)",
                           1, 1);
    }
}

void build_executable(const std::string& input, const std::string& output) {
    TempFile object(output + ".o");
    build_object(input, object.path);

    std::string net_obj_path = std::filesystem::temp_directory_path().string() + "/yuki_net_stub.o";
    run_shell("clang -c " + shell_quote("src/net/net.c") + " -o " + shell_quote(net_obj_path));

    std::string link_cmd = "clang " + shell_quote(object.path) + " " + shell_quote(net_obj_path) + " -o " + shell_quote(output);

#ifdef _WIN32
    link_cmd += " -luser32 -lkernel32 -lmsvcrt -lws2_32";
#endif

    if (run_shell(link_cmd) != 0)
    {
        throw CompileError("clang failed to link the executable (is clang installed?)",
                           1, 1);
    }
}

void print_usage() {
    std::cout << "Yuki compiler " << yuki::version << "\n"
              << "Usage:\n"
              << "  yukic <file.yuki>                 # emit LLVM IR (.ll)\n"
              << "  yukic <file.yuki> -o <out.ll>     # emit LLVM IR to specific file\n"
              << "  yukic build <file.yuki>           # build binary executable\n"
              << "  yukic build <file.yuki> -o <bin>  # build binary to specific file\n"
              << "  yukic run <file.yuki>             # build and run binary\n"
              << "  yukic --emit-llvm <file.yuki>     # emit LLVM IR (.ll)\n"
              << "  yukic --emit-obj <file.yuki>      # emit object file (.o)\n"
              << "  yukic --emit-bin <file.yuki>      # emit binary executable\n"
              << "  yukic --help | --version\n";
}

bool is_command(const std::string& text) {
    return text == "build" || text == "run" || text == "--emit-llvm" ||
           text == "--emit-obj" || text == "--emit-bin";
}


int parse_options(int argc, char** argv, Options& options) {
    int first_flag = 2;

    if (is_command(argv[1]))
    {
        if (argc < 3)
        {
            std::cerr << "yukic " << argv[1] << ": missing input file\n";
            return 2;
        }
        options.command = argv[1];
        options.input = argv[2];
        first_flag = 3;
    }
    else
    {
        options.command = "--emit-llvm";
        options.input = argv[1];
    }

    if (!options.input.empty() && options.input[0] == '-')
    {
        std::cerr << "yukic: unknown option: " << options.input << "\n";
        return 2;
    }

    for (int i = first_flag; i < argc; ++i)
    {
        if (std::string(argv[i]) == "-o" && i + 1 < argc)
        {
            options.output = argv[++i];
        }
        else
        {
            std::cerr << "Unknown argument: " << argv[i] << "\n";
            return 2;
        }
    }

    if (options.output.empty())
    {
        const std::string stem = fs::path(options.input).stem().string();
        if (options.command == "--emit-llvm")
        {
            options.output = options.input + ".ll";
        }
        else if (options.command == "--emit-obj")
        {
            options.output = stem + ".o";
        }
        else
        {
            options.output = stem;
        }
    }

    return 0;
}

int execute(const Options& options) {
    if (options.command == "--emit-llvm")
    {
        yuki::write_file(options.output, compile_to_ir(options.input));
        std::cout << "Yuki: compiled " << options.input << " -> " << options.output << "\n";
        return 0;
    }

    if (options.command == "--emit-obj")
    {
        build_object(options.input, options.output);
        std::cout << "Yuki: compiled " << options.input << " -> " << options.output << "\n";
        return 0;
    }

    build_executable(options.input, options.output);
    std::cout << "Yuki: built " << options.input << " -> " << options.output << "\n";

    if (options.command == "run")
    {
        std::cout << "--- Running " << options.output << " ---\n";
        std::cout.flush();
        return run_shell(shell_quote(fs::absolute(options.output).string()));
    }

    return 0;
}

}

int main(int argc, char** argv) {
    if (argc < 2)
    {
        print_usage();
        return 0;
    }

    const std::string first = argv[1];
    if (first == "--help" || first == "-h")
    {
        print_usage();
        return 0;
    }
    if (first == "--version" || first == "-v")
    {
        std::cout << "yukic " << yuki::version << "\n";
        return 0;
    }

    Options options;
    const int parse_result = parse_options(argc, argv, options);
    if (parse_result != 0)
    {
        return parse_result;
    }

    try
    {
        return execute(options);
    }
    catch (const yuki::CompileError& error)
    {
        std::cerr << options.input << ":" << error.line << ":" << error.column
                  << ": error: " << error.what() << "\n";
        return 1;
    }
    catch (const std::exception& error)
    {
        std::cerr << "yukic: error: " << error.what() << "\n";
        return 1;
    }
}
