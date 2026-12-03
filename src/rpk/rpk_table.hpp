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

#ifndef RPK_TABLE_HPP
#define RPK_TABLE_HPP

#include <filesystem>
#include <string>

#include "rpk_meta.hpp"

namespace Rpk {

struct TableText {
    std::string header;
    std::string source;
};

/* The ResourceID enum and the name table with nullptr in unused numbers. */
[[nodiscard]] TableText GenerateTable(const Meta& meta, const std::string& header_name);

/* Leaves the file and its time stamp alone when the content is the same. */
[[nodiscard]] bool WriteIfChanged(const std::filesystem::path& path, const std::string& text, std::string& error);

}  // namespace Rpk

#endif /* RPK_TABLE_HPP */
