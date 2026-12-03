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

#ifndef RPK_PACK_HPP
#define RPK_PACK_HPP

#include <filesystem>
#include <string>
#include <vector>

#include "rpk_meta.hpp"
#include "rpk_res.hpp"

namespace Rpk {

struct PackResult {
    std::vector<ResEntry> entries;
    std::vector<std::filesystem::path> dependencies;
};

/* Compact JSON in source key order; string members named in script_fields must name a lua patch. */
[[nodiscard]] bool MinifyJson(const std::string& text, const Meta& meta, std::string& output, std::string& error);

[[nodiscard]] bool BuildPatches(const Meta& meta, const std::filesystem::path& generated_dir, PackResult& result,
                                std::string& error);

[[nodiscard]] std::string FormatDepfile(const std::filesystem::path& target,
                                        const std::vector<std::filesystem::path>& dependencies);

}  // namespace Rpk

#endif /* RPK_PACK_HPP */
