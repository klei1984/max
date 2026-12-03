/* Copyright (c) 2026 M.A.X. Port Team
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include <exception>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "rpk_encoding.hpp"
#include "rpk_meta.hpp"
#include "rpk_pack.hpp"
#include "rpk_res.hpp"
#include "rpk_table.hpp"

extern "C" {
#include "lua.h"
}

static constexpr char ToolName[] = "rpk";
static constexpr char ToolVersion[] = "1.0.0";

enum ExitCode : int {
    ExitSuccess = 0,
    ExitUsage = 1,
    ExitFailure = 2,
};

struct Arguments {
    std::string command;
    std::vector<std::string> positionals;
    std::filesystem::path generated_dir;
    std::filesystem::path depfile;
    bool decode{false};
};

static void PrintHelp() {
    std::cout << "Usage: " << ToolName << " <command> [arguments]\n"
              << "\n"
              << "Builds the resource file of M.A.X. Port and its resource table from a meta file.\n"
              << "\n"
              << "Commands:\n"
              << "  pack <resources.json> <output.res> [--generated-dir <dir>] [--depfile <file>]\n"
              << "      Pack every patch of the meta file into a RES file. JSON is compacted, Lua is\n"
              << "      compiled to bytecode, both are encoded. Generated files are read from\n"
              << "      --generated-dir. --depfile writes the inputs as a Makefile rule.\n"
              << "  table <resources.json> <header.hpp> <source.cpp>\n"
              << "      Write the ResourceID enum and the resource name table. A file is only\n"
              << "      written when its content changes.\n"
              << "  list <file.res>\n"
              << "      Print the name and size of every resource.\n"
              << "  extract <file.res> <name> <output> [--decode]\n"
              << "      Write one resource to a file; --decode reverses the encoding.\n"
              << "\n"
              << "Options:\n"
              << "  -h, --help     Show this help message\n"
              << "  -v, --version  Show version information\n"
              << "\n"
              << "Exit codes:\n"
              << "  0  Success\n"
              << "  1  Invalid arguments\n"
              << "  2  Failure\n";
}

static void PrintVersion() {
    std::cout << ToolName << " v" << ToolVersion << " - M.A.X. Port resource packer\n"
              << "Compiles scripts with " << LUA_RELEASE << "\n"
              << "Copyright (c) 2026 M.A.X. Port Team\n"
              << "Licensed under MIT License\n";
}

static bool ParseArguments(const int argc, char* argv[], Arguments& arguments) {
    for (int i = 2; i < argc; ++i) {
        const std::string argument = argv[i];

        if (argument == "--generated-dir" || argument == "--depfile") {
            if (i + 1 >= argc) {
                std::cerr << "Error: " << argument << " requires an argument\n";
                return false;
            }

            (argument == "--depfile" ? arguments.depfile : arguments.generated_dir) = argv[++i];

        } else if (argument == "--decode") {
            arguments.decode = true;

        } else if (argument.size() > 1 && argument[0] == '-') {
            std::cerr << "Error: unknown option " << argument << "\n";
            return false;

        } else {
            arguments.positionals.push_back(argument);
        }
    }

    return true;
}

static int Fail(const std::string& error) {
    std::cerr << "Error: " << error << "\n";

    return ExitFailure;
}

static int RunPack(const Arguments& arguments) {
    const std::filesystem::path output = arguments.positionals[1];
    Rpk::Meta meta;
    Rpk::PackResult result;
    std::vector<uint8_t> image;
    std::string error;

    if (!Rpk::LoadMeta(arguments.positionals[0], meta, error) ||
        !Rpk::BuildPatches(meta, arguments.generated_dir, result, error) ||
        !Rpk::BuildRes(result.entries, image, error) || !Rpk::WriteFile(output, image, error)) {
        return Fail(error);
    }

    if (!arguments.depfile.empty()) {
        const std::string text = Rpk::FormatDepfile(output, result.dependencies);

        if (!Rpk::WriteFile(arguments.depfile, std::vector<uint8_t>(text.begin(), text.end()), error)) {
            return Fail(error);
        }
    }

    return ExitSuccess;
}

static int RunTable(const Arguments& arguments) {
    const std::filesystem::path header = arguments.positionals[1];
    const std::filesystem::path source = arguments.positionals[2];
    Rpk::Meta meta;
    std::string error;

    if (!Rpk::LoadMeta(arguments.positionals[0], meta, error)) {
        return Fail(error);
    }

    const Rpk::TableText text = Rpk::GenerateTable(meta, header.filename().generic_string());

    if (!Rpk::WriteIfChanged(header, text.header, error) || !Rpk::WriteIfChanged(source, text.source, error)) {
        return Fail(error);
    }

    return ExitSuccess;
}

static bool LoadRes(const std::filesystem::path& path, std::vector<Rpk::ResEntry>& entries, std::string& error) {
    std::vector<uint8_t> image;

    if (!Rpk::ReadFile(path, image, error)) {
        return false;
    }

    if (!Rpk::ParseRes(image, entries, error)) {
        error = path.generic_string() + ": " + error;
        return false;
    }

    return true;
}

static int RunList(const Arguments& arguments) {
    std::vector<Rpk::ResEntry> entries;
    std::string error;

    if (!LoadRes(arguments.positionals[0], entries, error)) {
        return Fail(error);
    }

    for (const auto& entry : entries) {
        std::cout << entry.name << std::string(Rpk::ResTagSize + 2 - entry.name.size(), ' ') << entry.data.size()
                  << "\n";
    }

    return ExitSuccess;
}

static int RunExtract(const Arguments& arguments) {
    const std::string& name = arguments.positionals[1];
    std::vector<Rpk::ResEntry> entries;
    std::string error;

    if (!LoadRes(arguments.positionals[0], entries, error)) {
        return Fail(error);
    }

    for (auto& entry : entries) {
        if (entry.name == name) {
            if (arguments.decode) {
                Rpk::Decode(entry.data.data(), entry.data.size());
            }

            return Rpk::WriteFile(arguments.positionals[2], entry.data, error) ? ExitSuccess : Fail(error);
        }
    }

    return Fail("no resource named '" + name + "'");
}

struct Command {
    const char* name;
    size_t positionals;
    int (*run)(const Arguments& arguments);
};

static constexpr Command Commands[] = {
    {"pack", 2, RunPack},
    {"table", 3, RunTable},
    {"list", 1, RunList},
    {"extract", 3, RunExtract},
};

int main(int argc, char* argv[]) {
    if (argc < 2) {
        PrintHelp();
        return ExitUsage;
    }

    const std::string first = argv[1];

    if (first == "-h" || first == "--help") {
        PrintHelp();
        return ExitSuccess;
    }

    if (first == "-v" || first == "--version") {
        PrintVersion();
        return ExitSuccess;
    }

    Arguments arguments;

    arguments.command = first;

    if (!ParseArguments(argc, argv, arguments)) {
        return ExitUsage;
    }

    for (const auto& command : Commands) {
        if (arguments.command == command.name) {
            if (arguments.positionals.size() != command.positionals) {
                std::cerr << "Error: '" << command.name << "' takes " << command.positionals << " arguments, see '"
                          << ToolName << " --help'\n";
                return ExitUsage;
            }

            try {
                return command.run(arguments);

            } catch (const std::exception& e) {
                return Fail(e.what());
            }
        }
    }

    std::cerr << "Error: unknown command '" << arguments.command << "', see '" << ToolName << " --help'\n";

    return ExitUsage;
}
