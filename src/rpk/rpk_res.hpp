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

#ifndef RPK_RES_HPP
#define RPK_RES_HPP

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace Rpk {

inline constexpr size_t ResTagSize = 8;
inline constexpr size_t ResHeaderSize = 12;
inline constexpr size_t ResIndexSize = 16;

struct ResEntry {
    std::string name;
    std::vector<uint8_t> data;
};

/* Header, data in directory order, then the directory sorted by tag. */
[[nodiscard]] bool BuildRes(std::vector<ResEntry> entries, std::vector<uint8_t>& image, std::string& error);
[[nodiscard]] bool ParseRes(const std::vector<uint8_t>& image, std::vector<ResEntry>& entries, std::string& error);

[[nodiscard]] bool ReadFile(const std::filesystem::path& path, std::vector<uint8_t>& data, std::string& error);
[[nodiscard]] bool WriteFile(const std::filesystem::path& path, const std::vector<uint8_t>& data, std::string& error);

}  // namespace Rpk

#endif /* RPK_RES_HPP */
