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

#include "rpk_icudata.hpp"

#include <algorithm>
#include <limits>
#include <nlohmann/json.hpp>
#include <unordered_map>

#include "rpk_pack.hpp"
#include "rpk_res.hpp"

namespace Rpk {

using Json = nlohmann::ordered_json;

/* Fields of the package header (UDataInfo after the header size and the magic), from the start of the package. */
static constexpr size_t InfoSizeOffset = 4;
static constexpr size_t BigEndianOffset = 8;
static constexpr size_t CharsetFamilyOffset = 9;
static constexpr size_t DataFormatOffset = 12;
static constexpr size_t FormatVersionOffset = 16;
static constexpr size_t InfoEnd = 24;
static constexpr size_t InfoSize = InfoEnd - InfoSizeOffset;

static constexpr size_t TableEntrySize = 8;

static uint32_t ReadU16(const std::vector<uint8_t>& data, const size_t offset) {
    return static_cast<uint32_t>(data[offset]) | (static_cast<uint32_t>(data[offset + 1]) << 8);
}

static uint32_t ReadU32(const std::vector<uint8_t>& data, const size_t offset) {
    return ReadU16(data, offset) | (ReadU16(data, offset + 2) << 16);
}

static size_t Align(const size_t value) { return (value + IcuDataAlignment - 1) / IcuDataAlignment * IcuDataAlignment; }

static bool IsItemLess(const IcuDataItem* const a, const IcuDataItem* const b) { return a->name < b->name; }

static bool ParseIcuDataHeader(const std::vector<uint8_t>& package, IcuData& data, std::string& error) {
    if (package.size() < InfoEnd || package[2] != 0xDA || package[3] != 0x27) {
        error = "not an ICU data package";
        return false;
    }

    data.header_size = ReadU16(package, 0);

    if (data.header_size < InfoEnd || data.header_size + 4 > package.size() ||
        ReadU16(package, InfoSizeOffset) < InfoSize) {
        error = "damaged package header";
        return false;
    }

    if (package[BigEndianOffset] != 0 || package[CharsetFamilyOffset] != 0) {
        error = "the package is not little-endian ASCII data";
        return false;
    }

    if (std::string(package.begin() + DataFormatOffset, package.begin() + FormatVersionOffset) != "CmnD" ||
        package[FormatVersionOffset] != 1) {
        error = "the package is not a common data package of format 1";
        return false;
    }

    return true;
}

static bool ParseIcuDataTable(const std::vector<uint8_t>& package, IcuData& data, std::string& error) {
    const uint64_t count = ReadU32(package, data.header_size);
    const uint64_t table_end = data.header_size + 4 + count * TableEntrySize;

    if (count == 0 || table_end > package.size()) {
        error = "damaged table of contents";
        return false;
    }

    for (size_t i = 0; i < count; ++i) {
        const size_t entry = data.header_size + 4 + i * TableEntrySize;
        const uint64_t name_start = data.header_size + static_cast<uint64_t>(ReadU32(package, entry));
        const uint64_t offset = data.header_size + static_cast<uint64_t>(ReadU32(package, entry + 4));
        const auto name_end =
            (name_start < package.size()) ? std::find(package.begin() + name_start, package.end(), 0) : package.end();

        if (name_end == package.end() || offset < table_end || offset > package.size() ||
            (!data.items.empty() && offset < data.items.back().offset)) {
            error = "damaged entry " + std::to_string(i) + " in the table of contents";
            return false;
        }

        data.items.push_back({std::string(package.begin() + name_start, name_end), static_cast<size_t>(offset), 0});
    }

    for (size_t i = 0; i < data.items.size(); ++i) {
        const size_t end = (i + 1 < data.items.size()) ? data.items[i + 1].offset : package.size();

        data.items[i].size = end - data.items[i].offset;
    }

    return true;
}

bool ParseIcuData(const std::vector<uint8_t>& package, IcuData& data, std::string& error) {
    data = {};

    if (!ParseIcuDataHeader(package, data, error) || !ParseIcuDataTable(package, data, error)) {
        return false;
    }

    const std::string& first = data.items.front().name;
    const size_t slash = first.find('/');

    if (slash == std::string::npos || slash == 0) {
        error = "item '" + first + "' has no package name";
        return false;
    }

    data.prefix = first.substr(0, slash + 1);

    for (const auto& item : data.items) {
        if (item.name.size() <= data.prefix.size() || item.name.compare(0, data.prefix.size(), data.prefix) != 0) {
            error = "item '" + item.name + "' is not in package '" + data.prefix + "'";
            return false;
        }
    }

    return true;
}

bool TrimIcuData(const std::vector<uint8_t>& package, const std::vector<std::string>& items,
                 std::vector<uint8_t>& trimmed, std::string& error) {
    IcuData data;
    std::unordered_map<std::string, const IcuDataItem*> index;
    std::vector<const IcuDataItem*> kept;

    if (!ParseIcuData(package, data, error)) {
        return false;
    }

    for (const auto& item : data.items) {
        index.emplace(item.name, &item);
    }

    for (const auto& name : items) {
        const auto it = index.find(data.prefix + name);

        if (it == index.end()) {
            error = "the package has no item '" + name + "'";
            return false;
        }

        kept.push_back(it->second);
    }

    std::sort(kept.begin(), kept.end(), IsItemLess);

    const auto twice = std::adjacent_find(kept.begin(), kept.end());

    if (twice != kept.end()) {
        error = "item '" + (*twice)->name.substr(data.prefix.size()) + "' is listed twice";
        return false;
    }

    const size_t table_size = 4 + kept.size() * TableEntrySize;
    size_t names_size = 0;

    for (const IcuDataItem* const item : kept) {
        names_size += item->name.size() + 1;
    }

    size_t name_offset = table_size;
    size_t item_offset = Align(data.header_size + table_size + names_size);

    trimmed.assign(package.begin(), package.begin() + data.header_size);
    AppendU32(trimmed, kept.size());

    for (const IcuDataItem* const item : kept) {
        AppendU32(trimmed, name_offset);
        AppendU32(trimmed, item_offset - data.header_size);

        name_offset += item->name.size() + 1;
        item_offset = Align(item_offset + item->size);
    }

    for (const IcuDataItem* const item : kept) {
        trimmed.insert(trimmed.end(), item->name.begin(), item->name.end());
        trimmed.push_back(0);
    }

    for (const IcuDataItem* const item : kept) {
        trimmed.resize(Align(trimmed.size()), 0);
        trimmed.insert(trimmed.end(), package.begin() + item->offset, package.begin() + item->offset + item->size);
    }

    if (trimmed.size() > std::numeric_limits<uint32_t>::max()) {
        error = "the new package is too large";
        return false;
    }

    return true;
}

static bool ParseItems(const std::string& name, const Json& items, std::vector<IcuDataList>& lists,
                       std::string& error) {
    IcuDataList list;

    list.name = name;

    if (!items.is_array() || items.empty()) {
        error = "'" + name + "' has to list package items";
        return false;
    }

    for (const Json& item : items) {
        if (!item.is_string() || item.get<std::string>().empty()) {
            error = "'" + name + "' has to list package items";
            return false;
        }

        list.items.push_back(item.get<std::string>());
    }

    lists.push_back(std::move(list));

    return true;
}

bool ParseIcuDataLists(const std::string& text, std::vector<IcuDataList>& lists, std::string& error) {
    Json root;

    lists.clear();

    try {
        root = Json::parse(text);

    } catch (const Json::parse_error& e) {
        error = e.what();
        return false;
    }

    if (!root.is_object() || root.size() != 2 || !root.contains("shared") || !root.contains("languages") ||
        !root.at("languages").is_object()) {
        error = "the keep-list is an object with only a 'shared' array and a 'languages' object";
        return false;
    }

    if (!ParseItems("shared", root.at("shared"), lists, error)) {
        return false;
    }

    for (const auto& language : root.at("languages").items()) {
        if (!ParseItems(language.key(), language.value(), lists, error)) {
            return false;
        }
    }

    return true;
}

bool LoadIcuDataLists(const std::filesystem::path& path, std::vector<IcuDataList>& lists, std::string& error) {
    std::vector<uint8_t> data;

    if (!ReadFile(path, data, error)) {
        return false;
    }

    if (!ParseIcuDataLists(std::string(data.begin(), data.end()), lists, error)) {
        error = path.generic_string() + ": " + error;
        return false;
    }

    return true;
}

bool SplitIcuData(const std::vector<uint8_t>& package, const std::vector<IcuDataList>& lists,
                  std::vector<uint8_t>& resource, std::string& error) {
    std::vector<Part> parts;

    for (const IcuDataList& list : lists) {
        Part part;

        part.name = list.name;

        if (!TrimIcuData(package, list.items, part.content, error)) {
            return false;
        }

        parts.push_back(std::move(part));
    }

    return PackParts(parts, resource, error);
}

}  // namespace Rpk
