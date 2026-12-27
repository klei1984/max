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

#ifndef RPK_EXTRACT_HPP
#define RPK_EXTRACT_HPP

#include <filesystem>
#include <string>

#include "rpk_res.hpp"

namespace Rpk {

/* A line with the name and size of the resource, then one for each of its parts. */
[[nodiscard]] std::string DescribeResource(const ResEntry& resource);

/* Writes the unpacked content to the output. The parts of a resource of parts become files in the output folder, JSON
 * as <part>.json and anything else as <part>.dat. */
[[nodiscard]] bool ExtractContent(const ResEntry& resource, const std::filesystem::path& output, std::string& error);

/* Writes the unpacked content of one part to the output. */
[[nodiscard]] bool ExtractPart(const ResEntry& resource, const std::string& part, const std::filesystem::path& output,
                               std::string& error);

}  // namespace Rpk

#endif /* RPK_EXTRACT_HPP */
