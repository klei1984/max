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

#include "rpk_extract.hpp"
#include "rpk_icudata.hpp"
#include "rpk_meta.hpp"
#include "rpk_pack.hpp"
#include "rpk_res.hpp"
#include "rpk_table.hpp"
#include "rpk_texts.hpp"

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
    std::string part;
    bool decode{false};
};

static void PrintHelp() {
    std::cout << "Usage: " << ToolName << " <command> [arguments]\n"
              << "\n"
              << "Builds the resource file of M.A.X. Port and its resource table from a meta file.\n"
              << "\n"
              << "Commands:\n"
              << "  pack <resources.json> <output.res> [--generated-dir <dir>] [--depfile <file>]\n"
              << "      Pack every patch of the meta file into a RES file. Every JSON file has to\n"
              << "      match its schema, and every text the data that it belongs to. JSON is\n"
              << "      compacted, Lua compiled to bytecode, and both become encoded LZ4 frames. The\n"
              << "      number of texts that a language lacks is printed. Generated files are read\n"
              << "      from --generated-dir. --depfile writes the inputs as a Makefile rule.\n"
              << "  texts <resources.json>\n"
              << "      Check the texts as pack does and print each one that a language lacks.\n"
              << "  table <resources.json> <header.hpp> <source.cpp>\n"
              << "      Write the ResourceID enum and the resource name table. A file is only\n"
              << "      written when its content changes.\n"
              << "  list <file.res>\n"
              << "      Print the name and size of every resource, and of the parts of those made of\n"
              << "      parts.\n"
              << "  extract <file.res> <name> <output> [--decode | --part <name>]\n"
              << "      Write one resource to a file. --decode unpacks an encoded resource. If it is\n"
              << "      made of parts, the output is a folder that gets a file for each part. --part\n"
              << "      unpacks one part to the output.\n"
              << "  icudata <package.dat> <keep-list.json> <output.dat>\n"
              << "      Copy the listed items of an ICU common data package into new packages with\n"
              << "      16-byte aligned items, one that every language shares and one for each language,\n"
              << "      as the parts of one resource. The output is only written when it changes.\n"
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

        if (argument == "--generated-dir" || argument == "--depfile" || argument == "--part") {
            if (i + 1 >= argc) {
                std::cerr << "Error: " << argument << " requires an argument\n";
                return false;
            }

            const char* const value = argv[++i];

            if (argument == "--part") {
                arguments.part = value;

            } else {
                (argument == "--depfile" ? arguments.depfile : arguments.generated_dir) = value;
            }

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

    for (const std::string& line : Rpk::SummarizeMissingTexts(result.missing_texts)) {
        std::cout << line << "\n";
    }

    return ExitSuccess;
}

static int RunTexts(const Arguments& arguments) {
    Rpk::Meta meta;
    std::string error;

    if (!Rpk::LoadMeta(arguments.positionals[0], meta, error)) {
        return Fail(error);
    }

    for (const auto& resource : meta.resources) {
        if (resource.kind == Rpk::ContentKind::Texts) {
            Rpk::JsonReader reader;
            Rpk::TextObjects objects;
            std::vector<std::filesystem::path> scanned;
            std::vector<Rpk::MissingText> missing;

            if (!Rpk::LoadTextObjects(meta.base_dir, resource.sources, reader, objects, scanned, error) ||
                !Rpk::CheckTexts(objects, missing, error)) {
                return Fail(error);
            }

            for (const auto& text : missing) {
                std::cout << text.tag << " " << text.type << " " << text.item << "\n";
            }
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
        std::cout << Rpk::DescribeResource(entry);
    }

    return ExitSuccess;
}

static int RunExtract(const Arguments& arguments) {
    const std::string& name = arguments.positionals[1];
    const std::filesystem::path output = arguments.positionals[2];
    std::vector<Rpk::ResEntry> entries;
    std::string error;

    if (!LoadRes(arguments.positionals[0], entries, error)) {
        return Fail(error);
    }

    for (const auto& entry : entries) {
        if (entry.name == name) {
            const bool result = !arguments.part.empty() ? Rpk::ExtractPart(entry, arguments.part, output, error)
                                : arguments.decode      ? Rpk::ExtractContent(entry, output, error)
                                                        : Rpk::WriteFile(output, entry.data, error);

            return result ? ExitSuccess : Fail(error);
        }
    }

    return Fail("no resource named '" + name + "'");
}

static int RunIcuData(const Arguments& arguments) {
    const std::filesystem::path package_path = arguments.positionals[0];
    std::vector<uint8_t> package;
    std::vector<Rpk::IcuDataList> lists;
    std::vector<uint8_t> resource;
    std::string error;

    if (!Rpk::ReadFile(package_path, package, error) ||
        !Rpk::LoadIcuDataLists(arguments.positionals[1], lists, error)) {
        return Fail(error);
    }

    if (!Rpk::SplitIcuData(package, lists, resource, error)) {
        return Fail(package_path.generic_string() + ": " + error);
    }

    return Rpk::WriteIfChanged(arguments.positionals[2], resource, error) ? ExitSuccess : Fail(error);
}

struct Command {
    const char* name;
    size_t positionals;
    int (*run)(const Arguments& arguments);
};

static constexpr Command Commands[] = {
    {"pack", 2, RunPack}, {"texts", 1, RunTexts},     {"table", 3, RunTable},
    {"list", 1, RunList}, {"extract", 3, RunExtract}, {"icudata", 3, RunIcuData},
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
