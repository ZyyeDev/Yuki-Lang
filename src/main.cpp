#include "error/error.h"
#include "lexer/lexer.h"
#include "parser/parser.h"
#include "backend/backend.h"
#include "cli/cli.h"
#include "utils.h"

#include "base_embed.h"

#include <cctype>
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

int repl();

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

std::string compile_string_to_ir(const std::string& source) {
    std::string trimmed = source;
    while (!trimmed.empty() && std::isspace(static_cast<unsigned char>(trimmed.front())))
    {
        trimmed.erase(trimmed.begin());
    }

    std::string wrapped = source;
    bool starts_with_fn = trimmed.rfind("function", 0) == 0;
    bool starts_with_var = trimmed.rfind("var ", 0) == 0;
    bool starts_with_export = trimmed.rfind("export", 0) == 0;
    if (!starts_with_fn && !starts_with_var && !starts_with_export)
    {
        wrapped = "function main() -> i32\n"
                  "    " + wrapped + "\n"
                  "    return 0\nend";
    }
    yuki::Lexer lexer(wrapped);
    yuki::Parser parser(lexer.scan(), fs::current_path());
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

    fs::path net_c_path;
    fs::path search_dir = fs::current_path();
    for (int i = 0; i < 5 && net_c_path.empty(); ++i)
    {
        fs::path candidate = search_dir / "src/net/net.c";
        if (fs::exists(candidate))
        {
            net_c_path = candidate;
        }
        else
        {
            search_dir = search_dir.parent_path();
        }
    }
    if (net_c_path.empty())
    {
        throw CompileError("cannot find src/net/net.c", 1, 1);
    }

    std::string net_obj_path = cache_dir + "/net.o";
    if (!fs::exists(net_obj_path) || source_newer_than(net_c_path.string(), net_obj_path))
    {
        run_shell("clang -c " + shell_quote(net_c_path.string()) + " -o " + shell_quote(net_obj_path));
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
    std::cout << "Yuki compiler " << yuki::version << std::endl
              << "Usage:" << std::endl
              << "  yukic new <dir>                  # create a new project from base template" << std::endl
              << "  yukic <file.yuki>                 # emit LLVM IR (.ll)" << std::endl
              << "  yukic <file.yuki> -o <out.ll>     # emit LLVM IR to specific file" << std::endl
              << "  yukic build <file.yuki>           # build binary executable" << std::endl
              << "  yukic build <file.yuki> -o <bin>  # build binary to specific file" << std::endl
              << "  yukic run <file.yuki>             # build and run binary" << std::endl
              << "  yukic --emit-llvm <file.yuki>     # emit LLVM IR (.ll)" << std::endl
              << "  yukic --emit-obj <file.yuki>      # emit object file (.o)" << std::endl
              << "  yukic --emit-bin <file.yuki>      # emit binary executable" << std::endl
              << "  yukic --emit-shared <file.yuki>   # emit shared library (.dll/.so)" << std::endl
              << "  yukic --help | --version" << std::endl;
}

bool is_command(const std::string& text) {
    return text == "build" || text == "run" || text == "new" || text == "--emit-llvm" ||
           text == "--emit-obj" || text == "--emit-bin" || text == "--emit-shared";
}

void copy_file(const fs::path& src, const fs::path& dst) {
    std::error_code ec;
    fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
    if (ec)
    {
        throw std::runtime_error("failed to copy '" + src.string() + "' to '" + dst.string() + "': " + ec.message());
    }
}

void copy_dir(const fs::path& src, const fs::path& dst) {
    std::error_code ec;
    fs::create_directories(dst, ec);
    if (ec)
    {
        throw std::runtime_error("failed to create directory '" + dst.string() + "': " + ec.message());
    }

    for (const auto& entry : fs::recursive_directory_iterator(src, ec))
    {
        if (ec)
        {
            break;
        }
        fs::path rel = fs::relative(entry.path(), src);
        fs::path target = dst / rel;
        if (entry.is_directory())
        {
            fs::create_directories(target, ec);
        }
        else
        {
            ::copy_file(entry.path(), target);
        }
    }
}

std::string prompt_app_name() {
    std::cout << "App name [Default name: Yuki Project]: ";
    std::cout.flush();
    std::string input;
    if (!std::getline(std::cin, input))
    {
        return "Yuki Project";
    }
    if (input.empty())
    {
        return "Yuki Project";
    }
    return input;
}
void cmd_new(const std::string& project_dir) {
    fs::path target(project_dir);
    std::error_code ec;
    fs::create_directories(target, ec);

    const auto& files = yuki::base_files();
    for (const auto& [name, content] : files)
    {
        std::string data = content;
        if (name == "config.toml")
        {
            std::string app_name = prompt_app_name();
            size_t pos = 0;
            while ((pos = data.find("{APP_NAME}", pos)) != std::string::npos)
            {
                data.replace(pos, 10, app_name);
                pos += app_name.size();
            }
        }

        yuki::write_file((target / name).string(), data);
    }

    std::cout << "Project created. Happy Coding! :-)" << std::endl;
}


int parse_options(int argc, char** argv, Options& options) {
    int first_flag = 2;

    if (is_command(argv[1]))
    {
        if (argc < 3)
        {
            if (std::string(argv[1]) == "new")
            {
                options.command = "new";
                options.input = fs::current_path().string();
                return 0;
            }
            std::cerr << "yukic " << argv[1] << ": missing input file" << std::endl;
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
        std::cerr << "yukic: unknown option: " << options.input << "" << std::endl;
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
            std::cerr << "Unknown argument: " << argv[i] << "" << std::endl;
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
        else if (options.command == "--emit-shared")
        {
            fs::path lib_dir = input_dir / "build" / "lib";
            options.output = (lib_dir / fs::path(stem)).string();
#ifdef _WIN32
            options.output += ".dll";
#else
            options.output += ".so";
#endif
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

void build_shared(const std::string& input, const std::string& output) {
    std::string cache_dir = cache_dir_for(input);
    fs::create_directories(cache_dir);

    std::string object_path = cached_object_path(cache_dir, input);
    if (!fs::exists(object_path) || source_newer_than(input, object_path))
    {
        compile_object(input, object_path);
    }

    fs::path net_c_path;
    fs::path search_dir = fs::current_path();
    for (int i = 0; i < 5 && net_c_path.empty(); ++i)
    {
        fs::path candidate = search_dir / "src/net/net.c";
        if (fs::exists(candidate))
        {
            net_c_path = candidate;
        }
        else
        {
            search_dir = search_dir.parent_path();
        }
    }
    if (net_c_path.empty())
    {
        throw CompileError("cannot find src/net/net.c", 1, 1);
    }

    std::string net_obj_path = cache_dir + "/net.o";
    if (!fs::exists(net_obj_path) || source_newer_than(net_c_path.string(), net_obj_path))
    {
        run_shell("clang -c " + shell_quote(net_c_path.string()) + " -o " + shell_quote(net_obj_path));
    }

    ensure_parent_dir(output);
    std::string link_cmd = "clang -shared " + shell_quote(object_path) + " " + shell_quote(net_obj_path) + " -o " + shell_quote(output);

#ifdef _WIN32
    link_cmd += " -luser32 -lkernel32 -lmsvcrt -lws2_32";
#endif

    if (run_shell(link_cmd) != 0)
    {
        throw CompileError("clang failed to link the shared library (is clang installed?)",
                           1, 1);
    }
}

int execute(const Options& options) {
    if (options.command == "--emit-llvm")
    {
        ensure_parent_dir(options.output);
        yuki::write_file(options.output, compile_to_ir(options.input));
        std::cout << "Yuki: compiled " << options.input << " -> " << options.output << "" << std::endl;
        return 0;
    }

    if (options.command == "--emit-obj")
    {
        ensure_parent_dir(options.output);
        build_object(options.input, options.output);
        std::cout << "Yuki: compiled " << options.input << " -> " << options.output << "" << std::endl;
        return 0;
    }

    if (options.command == "--emit-shared")
    {
        ensure_parent_dir(options.output);
        build_shared(options.input, options.output);
        std::cout << "Yuki: compiled " << options.input << " -> " << options.output << "" << std::endl;
        return 0;
    }

    build_executable(options.input, options.output);
    std::cout << "Yuki: built " << options.input << " -> " << options.output << "" << std::endl;

    if (options.command == "run")
    {
        std::cout << "--- Running " << options.output << " ---" << std::endl;
        std::cout.flush();
        return run_shell(shell_quote(fs::absolute(options.output).string()));
    }

    return 0;
}


}

int main(int argc, char** argv) {
    if (argc < 2)
    {
        return repl();
    }

    const std::string first = argv[1];
    if (first == "--help" || first == "-h")
    {
        print_usage();
        return 0;
    }
    if (first == "--version" || first == "-v")
    {
        std::cout << "yukic " << yuki::version << "" << std::endl;
        return 0;
    }

    Options options;
    const int parse_result = parse_options(argc, argv, options);
    if (parse_result != 0)
    {
        return parse_result;
    }

    if (options.command == "new")
    {
        cmd_new(options.input.empty() ? fs::current_path().string() : options.input);
        return 0;
    }

    try
    {
        return execute(options);
    }
    catch (const yuki::CompileError& error)
    {
        std::cerr << options.input << ":" << error.line << ":" << error.column
                  << ": error: " << error.what() << "" << std::endl;
        return 1;
    }
    catch (const std::exception& error)
    {
        std::cerr << "yukic: error: " << error.what() << "" << std::endl;
        return 1;
    }
}

int repl() {
    std::cout << "Yuki REPL " << yuki::version << std::endl
              << "Type 'exit' or 'quit' to leave." << std::endl;

    while (true)
    {
        std::cout << "> ";
        std::cout.flush();

        std::string line;
        if (!std::getline(std::cin, line))
        {
            break;
        }

        if (line == "exit" || line == "quit")
        {
            break;
        }
        if (line.empty())
        {
            continue;
        }

        try
        {
            std::string ir = compile_string_to_ir(line);
            std::cout << ir << std::endl;
        }
        catch (const yuki::CompileError& error)
        {
            std::cerr << "error: " << error.what() << "" << std::endl;
        }
        catch (const std::exception& error)
        {
            std::cerr << "error: " << error.what() << "" << std::endl;
        }
    }

    return 0;
}
