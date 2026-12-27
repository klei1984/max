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

#include "rpk_extract.hpp"

#include <system_error>
#include <vector>

#include "rpk_json.hpp"
#include "rpk_unpack.hpp"

namespace Rpk {

static std::string JoinNames(const std::vector<PartEntry>& parts) {
    std::string names;

    for (const PartEntry& part : parts) {
        names += (names.empty() ? "" : ", ") + part.name;
    }

    return names;
}

static bool UnpackNamedPart(const ResEntry& resource, const std::string& part, std::vector<uint8_t>& content,
                            std::string& error) {
    content = UnpackPart(resource.data, part);

    if (content.empty()) {
        error = "part '" + part + "' of '" + resource.name + "' is damaged";
        return false;
    }

    return true;
}

static bool ExtractAllParts(const ResEntry& resource, const std::vector<PartEntry>& parts,
                            const std::filesystem::path& folder, std::string& error) {
    std::error_code code;

    std::filesystem::create_directories(folder, code);

    if (code) {
        error = "cannot create folder '" + folder.generic_string() + "'";
        return false;
    }

    for (const PartEntry& part : parts) {
        std::vector<uint8_t> content;

        /* The name comes from the file, so it could lead out of the folder. */
        if (part.name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") != std::string::npos) {
            error = "part '" + part.name + "' of '" + resource.name + "' has no name for a file";
            return false;
        }

        if (!UnpackNamedPart(resource, part.name, content, error) ||
            !WriteFile(folder / (part.name + (Json::accept(content) ? ".json" : ".dat")), content, error)) {
            return false;
        }
    }

    return true;
}

std::string DescribeResource(const ResEntry& resource) {
    std::string text = resource.name + std::string(ResTagSize + 2 - resource.name.size(), ' ') +
                       std::to_string(resource.data.size()) + "\n";

    for (const PartEntry& part : ReadPartTable(resource.data)) {
        text +=
            "  " + part.name + std::string(PartNameSize + 2 - part.name.size(), ' ') + std::to_string(part.size) + "\n";
    }

    return text;
}

bool ExtractContent(const ResEntry& resource, const std::filesystem::path& output, std::string& error) {
    const std::vector<PartEntry> parts = ReadPartTable(resource.data);

    if (!parts.empty()) {
        return ExtractAllParts(resource, parts, output, error);
    }

    const std::vector<uint8_t> content = UnpackEncoded(resource.data.data(), resource.data.size());

    if (content.empty()) {
        error = "'" + resource.name + "' is damaged or not encoded";
        return false;
    }

    return WriteFile(output, content, error);
}

bool ExtractPart(const ResEntry& resource, const std::string& part, const std::filesystem::path& output,
                 std::string& error) {
    const std::vector<PartEntry> parts = ReadPartTable(resource.data);
    std::vector<uint8_t> content;

    if (parts.empty()) {
        error = "'" + resource.name + "' has no parts";
        return false;
    }

    for (const PartEntry& entry : parts) {
        if (entry.name == part) {
            return UnpackNamedPart(resource, part, content, error) && WriteFile(output, content, error);
        }
    }

    error = "'" + resource.name + "' has no part '" + part + "', only " + JoinNames(parts);

    return false;
}

}  // namespace Rpk
