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

#include "rpk_meta.hpp"

#include <algorithm>
#include <iterator>
#include <nlohmann/json.hpp>
#include <set>

#include "rpk_res.hpp"

namespace Rpk {

using Json = nlohmann::ordered_json;

struct KindKey {
    const char* key;
    ContentKind kind;
};

static constexpr KindKey KindKeys[] = {
    {"json", ContentKind::Json},       {"lua", ContentKind::Lua},     {"file", ContentKind::File},
    {"objects", ContentKind::Objects}, {"texts", ContentKind::Texts},
};

static constexpr const char* RootKeys[] = {"original", "aliases", "patches", "ranges", "script_fields"};
static constexpr const char* GroupKeys[] = {"id", "names"};
static constexpr const char* PatchKeys[] = {"name", "json", "lua", "file", "objects", "texts", "generated"};

static bool IsIdLess(const Resource& a, const Resource& b) { return a.id < b.id; }

template <size_t N>
static bool HasOnlyKeys(const Json& object, const char* const (&keys)[N], const std::string& where,
                        std::string& error) {
    for (const auto& item : object.items()) {
        if (std::find(std::begin(keys), std::end(keys), item.key()) == std::end(keys)) {
            error = where + " has unknown key '" + item.key() + "'";
            return false;
        }
    }

    return true;
}

const Resource* Meta::Find(const std::string& name) const {
    const auto it = index.find(name);

    return (it != index.end()) ? &resources[it->second] : nullptr;
}

bool IsValidSymbol(const std::string& name) {
    if (name.empty() || (name[0] >= '0' && name[0] <= '9')) {
        return false;
    }

    for (const char c : name) {
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) {
            return false;
        }
    }

    return true;
}

bool IsValidName(const std::string& name) { return name.size() <= ResTagSize && IsValidSymbol(name); }

static bool ClaimName(std::set<std::string>& names, const std::string& name, std::string& error) {
    if (!IsValidName(name)) {
        error = "invalid name '" + name + "', use 1 to 8 characters of A-Z, 0-9 and _, not starting with a digit";
        return false;
    }

    if (!names.insert(name).second) {
        error = "name '" + name + "' is defined twice";
        return false;
    }

    return true;
}

static bool ClaimSymbol(std::set<std::string>& names, const std::string& name, std::string& error) {
    if (!IsValidSymbol(name)) {
        error = "invalid symbol '" + name + "', use A-Z, 0-9 and _, not starting with a digit";
        return false;
    }

    if (!names.insert(name).second) {
        error = "name '" + name + "' is defined twice";
        return false;
    }

    return true;
}

static void RebuildIndex(Meta& meta) {
    meta.index.clear();

    for (size_t i = 0; i < meta.resources.size(); ++i) {
        meta.index[meta.resources[i].name] = i;
    }
}

static bool ParseOriginal(const Json& root, Meta& meta, std::set<std::string>& names, std::string& error) {
    if (!root.contains("original")) {
        return true;
    }

    const Json& groups = root.at("original");

    if (!groups.is_array()) {
        error = "'original' must be an array";
        return false;
    }

    for (const Json& group : groups) {
        if (!group.is_object() || !group.contains("id") || !group.at("id").is_number_unsigned() ||
            !group.contains("names") || !group.at("names").is_array()) {
            error = "every 'original' group needs an unsigned 'id' and a 'names' array";
            return false;
        }

        if (!HasOnlyKeys(group, GroupKeys, "an 'original' group", error)) {
            return false;
        }

        uint32_t id = group.at("id").get<uint32_t>();

        for (const Json& name : group.at("names")) {
            if (!name.is_string()) {
                error = "'original' names must be strings";
                return false;
            }

            Resource resource;

            resource.name = name.get<std::string>();
            resource.id = id++;

            if (!ClaimName(names, resource.name, error)) {
                return false;
            }

            meta.resources.push_back(std::move(resource));
        }
    }

    return true;
}

/* The texts patch lists folders, every other one names a single source. */
static bool ParseSources(const Json& value, const ContentKind kind, std::vector<std::string>& sources) {
    if (value.is_string() && kind != ContentKind::Texts) {
        sources = {value.get<std::string>()};

    } else if (value.is_array() && kind == ContentKind::Texts) {
        for (const Json& source : value) {
            if (!source.is_string()) {
                return false;
            }

            sources.push_back(source.get<std::string>());
        }
    }

    return !sources.empty();
}

static bool ParsePatch(const Json& patch, Resource& resource, std::string& error) {
    if (!patch.is_object() || !patch.contains("name") || !patch.at("name").is_string()) {
        error = "every patch needs a 'name'";
        return false;
    }

    resource.name = patch.at("name").get<std::string>();

    if (!HasOnlyKeys(patch, PatchKeys, "patch '" + resource.name + "'", error)) {
        return false;
    }

    size_t kinds = 0;

    for (const auto& kind_key : KindKeys) {
        if (patch.contains(kind_key.key)) {
            resource.kind = kind_key.kind;
            resource.sources.clear();

            if (!ParseSources(patch.at(kind_key.key), resource.kind, resource.sources)) {
                error = "patch '" + resource.name + "': '" + kind_key.key + "' must be a string, 'texts' a list";
                return false;
            }

            ++kinds;
        }
    }

    if (kinds != 1) {
        error = "patch '" + resource.name + "' needs exactly one of 'json', 'lua', 'file', 'objects' or 'texts'";
        return false;
    }

    if (patch.contains("generated")) {
        if (!patch.at("generated").is_boolean() || resource.kind != ContentKind::File) {
            error = "patch '" + resource.name + "': 'generated' is a boolean of 'file' patches";
            return false;
        }

        resource.generated = patch.at("generated").get<bool>();
    }

    return true;
}

static bool ParsePatches(const Json& root, Meta& meta, std::set<std::string>& names, std::string& error) {
    if (!root.contains("patches")) {
        return true;
    }

    const Json& patches = root.at("patches");

    if (!patches.is_array()) {
        error = "'patches' must be an array";
        return false;
    }

    uint32_t next_id = 0;

    for (const auto& resource : meta.resources) {
        next_id = std::max(next_id, resource.id + 1);
    }

    RebuildIndex(meta);

    for (const Json& patch : patches) {
        Resource resource;

        if (!ParsePatch(patch, resource, error)) {
            return false;
        }

        const auto it = meta.index.find(resource.name);

        if (it != meta.index.end()) {
            Resource& original = meta.resources[it->second];

            if (original.kind != ContentKind::Original) {
                error = "patch '" + resource.name + "' is defined twice";
                return false;
            }

            original.kind = resource.kind;
            original.sources = resource.sources;
            original.generated = resource.generated;

        } else {
            if (!ClaimName(names, resource.name, error)) {
                return false;
            }

            resource.id = next_id++;
            meta.index[resource.name] = meta.resources.size();
            meta.resources.push_back(std::move(resource));
        }
    }

    return true;
}

static bool ParseAliases(const Json& root, Meta& meta, std::set<std::string>& names, std::string& error) {
    if (!root.contains("aliases")) {
        return true;
    }

    const Json& aliases = root.at("aliases");

    if (!aliases.is_object()) {
        error = "'aliases' must be an object";
        return false;
    }

    for (const auto& item : aliases.items()) {
        if (!item.value().is_string()) {
            error = "alias '" + item.key() + "' must name a resource";
            return false;
        }

        Alias alias{item.key(), item.value().get<std::string>()};

        if (!ClaimSymbol(names, alias.name, error)) {
            return false;
        }

        if (!meta.Find(alias.target)) {
            error = "alias '" + alias.name + "' names unknown resource '" + alias.target + "'";
            return false;
        }

        meta.aliases.push_back(std::move(alias));
    }

    return true;
}

static bool ParseRanges(const Json& root, Meta& meta, std::set<std::string>& names, std::string& error) {
    if (!root.contains("ranges")) {
        return true;
    }

    const Json& ranges = root.at("ranges");

    if (!ranges.is_object()) {
        error = "'ranges' must be an object";
        return false;
    }

    for (const auto& item : ranges.items()) {
        const Json& bounds = item.value();

        if (!bounds.is_array() || bounds.size() != 2 || !bounds[0].is_string() || !bounds[1].is_string()) {
            error = "range '" + item.key() + "' must be [first, last]";
            return false;
        }

        Range range{item.key(), bounds[0].get<std::string>(), bounds[1].get<std::string>()};

        if (!ClaimSymbol(names, range.name + "_S", error) || !ClaimSymbol(names, range.name + "_E", error)) {
            return false;
        }

        const Resource* const first = meta.Find(range.first);
        const Resource* const last = meta.Find(range.last);

        if (!first || !last || first->id > last->id) {
            error = "range '" + range.name + "' needs two known resources in ascending order";
            return false;
        }

        const size_t first_index = meta.index.at(range.first);

        for (uint32_t i = 0; i <= last->id - first->id; ++i) {
            if (meta.resources[first_index + i].id != first->id + i) {
                error = "range '" + range.name + "' has a gap after '" + meta.resources[first_index + i - 1].name + "'";
                return false;
            }
        }

        meta.ranges.push_back(std::move(range));
    }

    return true;
}

static bool ParseScriptFields(const Json& root, Meta& meta, std::string& error) {
    if (!root.contains("script_fields")) {
        return true;
    }

    const Json& fields = root.at("script_fields");

    if (!fields.is_array()) {
        error = "'script_fields' must be an array";
        return false;
    }

    for (const Json& field : fields) {
        if (!field.is_string()) {
            error = "'script_fields' must hold strings";
            return false;
        }

        meta.script_fields.push_back(field.get<std::string>());
    }

    return true;
}

bool ParseMeta(const std::string& text, const std::filesystem::path& base_dir, Meta& meta, std::string& error) {
    Json root;

    try {
        root = Json::parse(text);

    } catch (const Json::parse_error& e) {
        error = e.what();
        return false;
    }

    if (!root.is_object()) {
        error = "the meta file must hold a JSON object";
        return false;
    }

    if (!HasOnlyKeys(root, RootKeys, "the meta file", error)) {
        return false;
    }

    std::set<std::string> names{"RESOURCE_E", "INVALID_ID"};

    meta = Meta{};
    meta.base_dir = base_dir;

    if (!ParseOriginal(root, meta, names, error) || !ParsePatches(root, meta, names, error)) {
        return false;
    }

    std::sort(meta.resources.begin(), meta.resources.end(), IsIdLess);
    RebuildIndex(meta);

    for (size_t i = 1; i < meta.resources.size(); ++i) {
        if (meta.resources[i - 1].id == meta.resources[i].id) {
            error = "'" + meta.resources[i - 1].name + "' and '" + meta.resources[i].name + "' share number " +
                    std::to_string(meta.resources[i].id);
            return false;
        }
    }

    meta.resource_end = meta.resources.empty() ? 0 : meta.resources.back().id + 1;

    if (meta.resource_end >= InvalidId) {
        error = "resource numbers must stay below 0xFFFF";
        return false;
    }

    return ParseAliases(root, meta, names, error) && ParseRanges(root, meta, names, error) &&
           ParseScriptFields(root, meta, error);
}

bool LoadMeta(const std::filesystem::path& path, Meta& meta, std::string& error) {
    std::vector<uint8_t> data;

    if (!ReadFile(path, data, error)) {
        return false;
    }

    if (!ParseMeta(std::string(data.begin(), data.end()), path.parent_path(), meta, error)) {
        error = path.generic_string() + ": " + error;
        return false;
    }

    return true;
}

}  // namespace Rpk
