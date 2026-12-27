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

#ifndef RPK_UNPACK_HPP
#define RPK_UNPACK_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "rpk_encoding.hpp"
#include "rpk_frame.hpp"

namespace Rpk {

/* A resource of parts holds their number, a table of their names, offsets and sizes, then the parts. The table and
 * each part are encoded on their own, so one part can be read without the others. */
inline constexpr size_t PartCountSize = 4;
inline constexpr size_t PartNameSize = 16;
inline constexpr size_t PartEntrySize = PartNameSize + 8;

struct PartEntry {
    std::string name;
    size_t offset;
    size_t size;
};

/* Content of a packed and encoded resource, empty if it is damaged. */
[[nodiscard]] inline std::vector<uint8_t> UnpackEncoded(const uint8_t* const data, const size_t size) {
    std::vector<uint8_t> frame(data, data + size);

    Decode(frame.data(), frame.size());

    std::vector<uint8_t> content(GetFrameContentSize(frame.data(), frame.size()));

    if (!content.empty() && !UnpackFrame(frame.data(), frame.size(), content.data(), content.size())) {
        content.clear();
    }

    return content;
}

[[nodiscard]] inline size_t ReadPartNumber(const uint8_t* const data) {
    return static_cast<size_t>(data[0]) | (static_cast<size_t>(data[1]) << 8) | (static_cast<size_t>(data[2]) << 16) |
           (static_cast<size_t>(data[3]) << 24);
}

/* Table of a resource of parts, empty if it is damaged. */
[[nodiscard]] inline std::vector<PartEntry> ReadPartTable(const std::vector<uint8_t>& resource) {
    std::vector<PartEntry> entries;

    if (resource.size() < PartCountSize) {
        return entries;
    }

    std::vector<uint8_t> table(resource.begin(), resource.begin() + PartCountSize);

    Decode(table.data(), table.size());

    const size_t count = ReadPartNumber(table.data());

    if (count > (resource.size() - PartCountSize) / PartEntrySize) {
        return entries;
    }

    table.assign(resource.begin(), resource.begin() + PartCountSize + count * PartEntrySize);

    Decode(table.data(), table.size());

    for (size_t i = 0; i < count; ++i) {
        const uint8_t* const entry = &table[PartCountSize + i * PartEntrySize];
        const char* const name = reinterpret_cast<const char*>(entry);
        const PartEntry part{std::string(name, std::find(name, name + PartNameSize, '\0')),
                             ReadPartNumber(entry + PartNameSize), ReadPartNumber(entry + PartNameSize + 4)};

        if (part.offset < table.size() || part.offset > resource.size() || part.size > resource.size() - part.offset) {
            entries.clear();
            break;
        }

        entries.push_back(part);
    }

    return entries;
}

/* Content of one part, empty if the resource lacks the part or is damaged. */
[[nodiscard]] inline std::vector<uint8_t> UnpackPart(const std::vector<uint8_t>& resource, const std::string& name) {
    for (const PartEntry& part : ReadPartTable(resource)) {
        if (part.name == name) {
            return UnpackEncoded(&resource[part.offset], part.size);
        }
    }

    return {};
}

}  // namespace Rpk

#endif /* RPK_UNPACK_HPP */
