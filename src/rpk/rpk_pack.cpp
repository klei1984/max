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

#include <algorithm>
#include <nlohmann/json.hpp>

#include "rpk_encoding.hpp"
#include "rpk_lua.hpp"

namespace Rpk {

using Json = nlohmann::ordered_json;

static bool CheckScriptFields(const Json& node, const Meta& meta, std::string& error) {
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

bool MinifyJson(const std::string& text, const Meta& meta, std::string& output, std::string& error) {
    Json root;

    try {
        root = Json::parse(text);

    } catch (const Json::parse_error& e) {
        error = e.what();
        return false;
    }

    if (!CheckScriptFields(root, meta, error)) {
        return false;
    }

    output = root.dump();

    return true;
}

static bool BuildEntry(const Resource& resource, const Meta& meta, const std::filesystem::path& generated_dir,
                       PackResult& result, std::string& error) {
    ResEntry entry;

    entry.name = resource.name;

    if (resource.kind == ContentKind::Text) {
        entry.data.assign(resource.source.begin(), resource.source.end());
        entry.data.push_back('\0');
        result.entries.push_back(std::move(entry));

        return true;
    }

    const std::filesystem::path path =
        ((resource.generated ? generated_dir : meta.base_dir) / resource.source).lexically_normal();
    std::vector<uint8_t> data;

    result.dependencies.push_back(path);

    if (!ReadFile(path, data, error)) {
        return false;
    }

    switch (resource.kind) {
        case ContentKind::Json: {
            std::string output;

            if (!MinifyJson(std::string(data.begin(), data.end()), meta, output, error)) {
                error = path.generic_string() + ": " + error;
                return false;
            }

            entry.data.assign(output.begin(), output.end());
            Encode(entry.data.data(), entry.data.size());
        } break;

        case ContentKind::Lua: {
            if (!CompileLua(std::string(data.begin(), data.end()), path.filename().generic_string(), entry.data,
                            error)) {
                return false;
            }

            Encode(entry.data.data(), entry.data.size());
        } break;

        default: {
            entry.data = std::move(data);
        } break;
    }

    result.entries.push_back(std::move(entry));

    return true;
}

bool BuildPatches(const Meta& meta, const std::filesystem::path& generated_dir, PackResult& result,
                  std::string& error) {
    result = PackResult{};

    for (const auto& resource : meta.resources) {
        if (resource.kind != ContentKind::Original && !BuildEntry(resource, meta, generated_dir, result, error)) {
            error = resource.name + ": " + error;
            return false;
        }
    }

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
