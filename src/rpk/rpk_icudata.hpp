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

#ifndef RPK_ICUDATA_HPP
#define RPK_ICUDATA_HPP

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace Rpk {

inline constexpr size_t IcuDataAlignment = 16;

/* An item of an ICU common data package, offset and size in bytes from the start of the package. */
struct IcuDataItem {
    std::string name;
    size_t offset;
    size_t size;
};

struct IcuData {
    size_t header_size;
    std::string prefix;
    std::vector<IcuDataItem> items;
};

/* Reads the header and the table of contents of a little-endian ASCII common data package. */
[[nodiscard]] bool ParseIcuData(const std::vector<uint8_t>& package, IcuData& data, std::string& error);

/* The listed items, named without the package prefix, in a new package with the same header and aligned items. */
[[nodiscard]] bool TrimIcuData(const std::vector<uint8_t>& package, const std::vector<std::string>& items,
                               std::vector<uint8_t>& trimmed, std::string& error);

/* The items of one package: those of a language, or those that every language shares. */
struct IcuDataList {
    std::string name;
    std::vector<std::string> items;
};

/* The keep-list is an object with the "shared" items and the items of each of the "languages". */
[[nodiscard]] bool ParseIcuDataLists(const std::string& text, std::vector<IcuDataList>& lists, std::string& error);
[[nodiscard]] bool LoadIcuDataLists(const std::filesystem::path& path, std::vector<IcuDataList>& lists,
                                    std::string& error);

/* A package for each list, in one resource of parts. */
[[nodiscard]] bool SplitIcuData(const std::vector<uint8_t>& package, const std::vector<IcuDataList>& lists,
                                std::vector<uint8_t>& resource, std::string& error);

}  // namespace Rpk

#endif /* RPK_ICUDATA_HPP */
