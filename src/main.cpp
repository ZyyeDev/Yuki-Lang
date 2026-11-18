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
    yuki::Parser parser(lexer.scan(), fs::path(input).parent_path());
    const yuki::Program program = parser.parse();
    yuki::LLVMBackend backend(program);
    return backend.generate_ir();
}

std::string cache_dir_for(const std::string& input) {
    fs::path p(input);
    return (p.parent_path() / "build").string();
}

std::string cached_object_path(const std::string& cache_dir, const std::string& input) {
    fs::path p(input);
    fs::path cache(cache_dir);
    return (cache / (p.stem().string() + ".o")).string();
}

std::string cached_ir_path(const std::string& cache_dir, const std::string& input) {
    fs::path p(input);
    fs::path cache(cache_dir);
    return (cache / (p.stem().string() + ".ll")).string();
}

bool source_newer_than(const std::string& src, const std::string& out) {
    std::error_code ec;
    auto src_time = fs::last_write_time(src, ec);
    auto out_time = fs::last_write_time(out, ec);
    if (ec)
    {
        return true;
    }
    return src_time > out_time;
}

void ensure_parent_dir(const std::string& path) {
    fs::path p(path);
    if (p.has_parent_path())
    {
        std::error_code ec;
        fs::create_directories(p.parent_path(), ec);
    }
}

void compile_object(const std::string& input, const std::string& object) {
    const std::string ir = compile_to_ir(input);
    TempFile ir_file(object + ".ll");
    ensure_parent_dir(ir_file.path);
    yuki::write_file(ir_file.path, ir);

    if (run_shell("clang -c " + shell_quote(ir_file.path) + " -o " + shell_quote(object)) != 0)
    {
        throw CompileError("clang failed to compile the generated IR "
                           "(is clang installed and on PATH?)",
                           1, 1);
    }
}

void build_object(const std::string& input, const std::string& object) {
    ensure_parent_dir(object);
    compile_object(input, object);
}

void build_executable(const std::string& input, const std::string& output) {
    std::string cache_dir = cache_dir_for(input);
    fs::create_directories(cache_dir);

    std::string object_path = cached_object_path(cache_dir, input);
    if (!fs::exists(object_path) || source_newer_than(input, object_path))
    {
        compile_object(input, object_path);
    }

    std::string net_source = R"(
int net_bind(int s, const char* addr, int port) {
    (void)s; (void)addr; (void)port;
    return 0;
}

int net_listen(int s, int backlog) {
    (void)s; (void)backlog;
    return 0;
}

int net_accept(int s) {
    (void)s;
    return -1;
}
)";

    std::string net_src_path = cache_dir + "/net_stub.c";
    std::string net_obj_path = cache_dir + "/net_stub.o";
    yuki::write_file(net_src_path, net_source);
    if (!fs::exists(net_obj_path) || source_newer_than(net_src_path, net_obj_path))
    {
        run_shell("clang -c " + shell_quote(net_src_path) + " -o " + shell_quote(net_obj_path));
    }

    ensure_parent_dir(output);
    std::string link_cmd = "clang " + shell_quote(object_path) + " " + shell_quote(net_obj_path) + " -o " + shell_quote(output);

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
        fs::path input_dir = fs::path(options.input).parent_path();
        if (input_dir.empty())
        {
            input_dir = fs::current_path();
        }
        fs::path default_out = input_dir / "build" / "app";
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
            options.output = (default_out / fs::path(stem)).string();
#ifdef _WIN32
            options.output += ".exe";
#endif
        }
    }

    return 0;
}

int execute(const Options& options) {
    if (options.command == "--emit-llvm")
    {
        ensure_parent_dir(options.output);
        yuki::write_file(options.output, compile_to_ir(options.input));
        std::cout << "Yuki: compiled " << options.input << " -> " << options.output << "\n";
        return 0;
    }

    if (options.command == "--emit-obj")
    {
        ensure_parent_dir(options.output);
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
