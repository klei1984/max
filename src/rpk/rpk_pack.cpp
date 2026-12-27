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

#include "rpk_pack.hpp"

#include <lz4frame.h>
#include <lz4hc.h>

#include <algorithm>
#include <iterator>
#include <set>

#include "rpk_encoding.hpp"
#include "rpk_lua.hpp"
#include "rpk_unpack.hpp"

namespace Rpk {

/* What the patches are built from: the JSON files, the data files that some patch packs, and the texts. */
struct PackSources {
    JsonReader reader;
    std::set<std::filesystem::path> packed_files;
    TextObjects texts;
};

bool CheckScriptFields(const Json& node, const Meta& meta, std::string& error) {
    if (node.is_object()) {
        for (const auto& item : node.items()) {
            const auto& fields = meta.script_fields;

            if (item.value().is_string() && std::find(fields.begin(), fields.end(), item.key()) != fields.end()) {
                const std::string name = item.value().get<std::string>();
                const Resource* const resource = meta.Find(name);

                if (!resource || resource->kind != ContentKind::Lua) {
                    error = "'" + item.key() + "' names '" + name + "', which is not a lua patch";
                    return false;
                }
            }

            if (!CheckScriptFields(item.value(), meta, error)) {
                return false;
            }
        }

    } else if (node.is_array()) {
        for (const Json& value : node) {
            if (!CheckScriptFields(value, meta, error)) {
                return false;
            }
        }
    }

    return true;
}

bool PackFrame(const std::vector<uint8_t>& content, std::vector<uint8_t>& frame, std::string& error) {
    LZ4F_preferences_t preferences{};

    if (content.empty()) {
        error = "an empty file has no packed form";
        return false;
    }

    preferences.frameInfo.contentChecksumFlag = LZ4F_contentChecksumEnabled;
    preferences.frameInfo.contentSize = content.size();
    preferences.compressionLevel = LZ4HC_CLEVEL_MAX;

    frame.resize(LZ4F_compressFrameBound(content.size(), &preferences));

    const size_t size = LZ4F_compressFrame(frame.data(), frame.size(), content.data(), content.size(), &preferences);

    if (LZ4F_isError(size)) {
        error = LZ4F_getErrorName(size);
        return false;
    }

    frame.resize(size);

    return true;
}

bool PackEncoded(const std::vector<uint8_t>& content, std::vector<uint8_t>& resource, std::string& error) {
    if (!PackFrame(content, resource, error)) {
        return false;
    }

    Encode(resource.data(), resource.size());

    return true;
}

void AppendU32(std::vector<uint8_t>& data, const size_t value) {
    for (size_t shift = 0; shift < 32; shift += 8) {
        data.push_back(static_cast<uint8_t>(value >> shift));
    }
}

bool PackParts(const std::vector<Part>& parts, std::vector<uint8_t>& resource, std::string& error) {
    std::vector<uint8_t> content;

    resource.clear();
    AppendU32(resource, parts.size());

    const size_t table_size = PartCountSize + parts.size() * PartEntrySize;

    for (const Part& part : parts) {
        std::vector<uint8_t> data;

        if (part.name.empty() || part.name.size() > PartNameSize) {
            error = "part name '" + part.name + "' must have 1 to " + std::to_string(PartNameSize) + " characters";
            return false;
        }

        if (!PackEncoded(part.content, data, error)) {
            error = part.name + ": " + error;
            return false;
        }

        resource.insert(resource.end(), part.name.begin(), part.name.end());
        resource.resize(resource.size() + PartNameSize - part.name.size(), 0);
        AppendU32(resource, table_size + content.size());
        AppendU32(resource, data.size());
        content.insert(content.end(), data.begin(), data.end());
    }

    Encode(resource.data(), resource.size());
    resource.insert(resource.end(), content.begin(), content.end());

    return true;
}

static bool PackJson(const Json& content, std::vector<uint8_t>& resource, std::string& error) {
    const std::string text = content.dump();

    return PackEncoded(std::vector<uint8_t>(text.begin(), text.end()), resource, error);
}

/* The data of every object below a folder in one document. */
static bool BuildObjects(const Resource& resource, const Meta& meta, PackSources& sources, PackResult& result,
                         std::vector<uint8_t>& data, std::string& error) {
    TextObjects objects;

    if (!LoadTextObjects(meta.base_dir, resource.sources, sources.reader, objects, result.dependencies, error)) {
        return false;
    }

    if (objects.size() != 1) {
        error = "'" + resource.sources.front() + "' has to hold objects of one type";
        return false;
    }

    const auto& siblings = objects.begin()->second;
    const Json content = MergeObjects(siblings);

    for (const auto& object : siblings) {
        sources.packed_files.insert(object.second.path);
    }

    return CheckScriptFields(content, meta, error) && PackJson(content, data, error);
}

/* The index of the languages and the texts of each. */
static bool BuildTexts(const Resource& resource, const Meta& meta, PackSources& sources, PackResult& result,
                       std::vector<uint8_t>& data, std::string& error) {
    std::vector<Part> parts;

    if (!sources.texts.empty()) {
        error = "one patch takes all texts";
        return false;
    }

    if (!LoadTextObjects(meta.base_dir, resource.sources, sources.reader, sources.texts, result.dependencies, error) ||
        !CheckTexts(sources.texts, result.missing_texts, error)) {
        return false;
    }

    const Json index = BuildLanguageIndex(sources.texts);
    std::string text = index.dump();

    parts.push_back({"index", std::vector<uint8_t>(text.begin(), text.end())});

    for (const Json& language : index) {
        const std::string tag = language.at("tag").get<std::string>();

        text = MergeTexts(sources.texts, tag).dump();
        parts.push_back({tag, std::vector<uint8_t>(text.begin(), text.end())});
    }

    return PackParts(parts, data, error);
}

static bool BuildEntry(const Resource& resource, const Meta& meta, const std::filesystem::path& generated_dir,
                       PackSources& sources, PackResult& result, std::string& error) {
    const std::filesystem::path path =
        ((resource.generated ? generated_dir : meta.base_dir) / resource.sources.front()).lexically_normal();
    ResEntry entry;

    entry.name = resource.name;

    switch (resource.kind) {
        case ContentKind::Json: {
            const Json* const content = sources.reader.Read(path, error);

            if (!content || !PackJson(*content, entry.data, error)) {
                return false;
            }

            if (!CheckScriptFields(*content, meta, error)) {
                error = path.generic_string() + ": " + error;
                return false;
            }

            sources.packed_files.insert(path);
        } break;

        case ContentKind::Lua: {
            std::vector<uint8_t> source;
            std::vector<uint8_t> bytecode;

            result.dependencies.push_back(path);

            if (!ReadFile(path, source, error) ||
                !CompileLua(std::string(source.begin(), source.end()), path.filename().generic_string(), bytecode,
                            error) ||
                !PackEncoded(bytecode, entry.data, error)) {
                return false;
            }
        } break;

        case ContentKind::Objects: {
            if (!BuildObjects(resource, meta, sources, result, entry.data, error)) {
                return false;
            }
        } break;

        case ContentKind::Texts: {
            if (!BuildTexts(resource, meta, sources, result, entry.data, error)) {
                return false;
            }
        } break;

        default: {
            result.dependencies.push_back(path);

            if (!ReadFile(path, entry.data, error)) {
                return false;
            }
        } break;
    }

    result.entries.push_back(std::move(entry));

    return true;
}

/* An object with texts that no patch packs would never reach the game. The game does not read the message catalog. */
static bool CheckPackedObjects(const PackSources& sources, std::string& error) {
    for (const auto& [type, siblings] : sources.texts) {
        for (const auto& object : siblings) {
            if (type != "language" && !sources.packed_files.contains(object.second.path)) {
                error = object.second.path.generic_string() + ": no patch packs the file";
                return false;
            }
        }
    }

    return true;
}

bool BuildPatches(const Meta& meta, const std::filesystem::path& generated_dir, PackResult& result,
                  std::string& error) {
    PackSources sources;

    result = PackResult{};

    for (const auto& resource : meta.resources) {
        if (resource.kind != ContentKind::Original &&
            !BuildEntry(resource, meta, generated_dir, sources, result, error)) {
            error = resource.name + ": " + error;
            return false;
        }
    }

    if (!CheckPackedObjects(sources, error)) {
        return false;
    }

    std::vector<std::filesystem::path> paths = sources.reader.GetPaths();

    paths.insert(paths.end(), result.dependencies.begin(), result.dependencies.end());
    std::sort(paths.begin(), paths.end());
    paths.erase(std::unique(paths.begin(), paths.end()), paths.end());
    result.dependencies = std::move(paths);

    return true;
}

static std::string EscapeDepfilePath(const std::filesystem::path& path) {
    std::string escaped;

    for (const char c : path.generic_string()) {
        if (c == ' ' || c == '#') {
            escaped += '\\';

        } else if (c == '$') {
            escaped += '$';
        }

        escaped += c;
    }

    return escaped;
}

std::string FormatDepfile(const std::filesystem::path& target, const std::vector<std::filesystem::path>& dependencies) {
    std::string text = EscapeDepfilePath(target) + ":";

    for (const auto& dependency : dependencies) {
        text += " \\\n  " + EscapeDepfilePath(dependency);
    }

    return text + "\n";
}

}  // namespace Rpk
