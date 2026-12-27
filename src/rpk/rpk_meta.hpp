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

#ifndef RPK_META_HPP
#define RPK_META_HPP

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace Rpk {

inline constexpr uint32_t InvalidId = 0xFFFF;

enum class ContentKind : uint8_t {
    Original,
    Json,
    Lua,
    File,
    Objects,
    Texts,
};

/* The sources are one file, one folder of objects, or the folders of all texts. */
struct Resource {
    std::string name;
    uint32_t id{0};
    ContentKind kind{ContentKind::Original};
    std::vector<std::string> sources;
    bool generated{false};
};

struct Alias {
    std::string name;
    std::string target;
};

struct Range {
    std::string name;
    std::string first;
    std::string last;
};

struct Meta {
    std::filesystem::path base_dir;
    std::vector<Resource> resources;
    std::vector<Alias> aliases;
    std::vector<Range> ranges;
    std::vector<std::string> script_fields;
    std::map<std::string, size_t> index;
    uint32_t resource_end{0};

    [[nodiscard]] const Resource* Find(const std::string& name) const;
};

/* Resource names are RES tags: 1 to 8 characters of A-Z, 0-9 and _. */
[[nodiscard]] bool IsValidName(const std::string& name);

/* Aliases and range bounds only name enum values: A-Z, 0-9 and _, not starting with a digit. */
[[nodiscard]] bool IsValidSymbol(const std::string& name);

[[nodiscard]] bool ParseMeta(const std::string& text, const std::filesystem::path& base_dir, Meta& meta,
                             std::string& error);
[[nodiscard]] bool LoadMeta(const std::filesystem::path& path, Meta& meta, std::string& error);

}  // namespace Rpk

#endif /* RPK_META_HPP */
