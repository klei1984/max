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

#include "rpk_json.hpp"
#include "rpk_meta.hpp"
#include "rpk_res.hpp"
#include "rpk_texts.hpp"

namespace Rpk {

/* The files and folders that the result depends on, and the texts that the languages lack. */
struct PackResult {
    std::vector<ResEntry> entries;
    std::vector<std::filesystem::path> dependencies;
    std::vector<MissingText> missing_texts;
};

struct Part {
    std::string name;
    std::vector<uint8_t> content;
};

/* String members named in script_fields must name a lua patch. */
[[nodiscard]] bool CheckScriptFields(const Json& node, const Meta& meta, std::string& error);

/* LZ4 frame of LZ4HC level 12 that carries the content size and a content checksum. */
[[nodiscard]] bool PackFrame(const std::vector<uint8_t>& content, std::vector<uint8_t>& frame, std::string& error);

/* Little-endian number of 32 bits. */
void AppendU32(std::vector<uint8_t>& data, size_t value);

/* Encoded LZ4 frame of the content. */
[[nodiscard]] bool PackEncoded(const std::vector<uint8_t>& content, std::vector<uint8_t>& resource, std::string& error);

/* One resource of several parts, each of which can be read without the others. */
[[nodiscard]] bool PackParts(const std::vector<Part>& parts, std::vector<uint8_t>& resource, std::string& error);

[[nodiscard]] bool BuildPatches(const Meta& meta, const std::filesystem::path& generated_dir, PackResult& result,
                                std::string& error);

[[nodiscard]] std::string FormatDepfile(const std::filesystem::path& target,
                                        const std::vector<std::filesystem::path>& dependencies);

}  // namespace Rpk

#endif /* RPK_PACK_HPP */
