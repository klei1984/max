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

#include "rpk_res.hpp"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include <limits>

namespace Rpk {

static constexpr char ResMagic[4] = {'R', 'E', 'S', '0'};

static bool IsNameLess(const ResEntry& a, const ResEntry& b) { return a.name < b.name; }

static void PutInt32(std::vector<uint8_t>& image, const size_t offset, const uint32_t value) {
    image[offset + 0] = static_cast<uint8_t>(value);
    image[offset + 1] = static_cast<uint8_t>(value >> 8);
    image[offset + 2] = static_cast<uint8_t>(value >> 16);
    image[offset + 3] = static_cast<uint8_t>(value >> 24);
}

static uint32_t GetInt32(const std::vector<uint8_t>& image, const size_t offset) {
    return static_cast<uint32_t>(image[offset]) | (static_cast<uint32_t>(image[offset + 1]) << 8) |
           (static_cast<uint32_t>(image[offset + 2]) << 16) | (static_cast<uint32_t>(image[offset + 3]) << 24);
}

bool BuildRes(std::vector<ResEntry> entries, std::vector<uint8_t>& image, std::string& error) {
    std::sort(entries.begin(), entries.end(), IsNameLess);

    size_t data_size = 0;

    for (size_t i = 0; i < entries.size(); ++i) {
        const auto& name = entries[i].name;

        if (name.empty() || name.size() > ResTagSize) {
            error = "resource name '" + name + "' must have 1 to 8 characters";
            return false;
        }

        if (i > 0 && entries[i - 1].name == name) {
            error = "resource name '" + name + "' is used twice";
            return false;
        }

        data_size += entries[i].data.size();
    }

    const size_t directory_offset = ResHeaderSize + data_size;
    const size_t directory_size = entries.size() * ResIndexSize;

    if (directory_offset + directory_size > static_cast<size_t>(std::numeric_limits<int32_t>::max())) {
        error = "resource file would exceed 2 GiB";
        return false;
    }

    image.assign(directory_offset + directory_size, 0);

    std::memcpy(image.data(), ResMagic, sizeof(ResMagic));
    PutInt32(image, 4, static_cast<uint32_t>(directory_offset));
    PutInt32(image, 8, static_cast<uint32_t>(directory_size));

    size_t data_offset = ResHeaderSize;

    for (size_t i = 0; i < entries.size(); ++i) {
        const auto& entry = entries[i];
        const size_t index_offset = directory_offset + i * ResIndexSize;

        std::copy(entry.data.begin(), entry.data.end(), image.begin() + data_offset);
        std::memcpy(&image[index_offset], entry.name.data(), entry.name.size());
        PutInt32(image, index_offset + ResTagSize, static_cast<uint32_t>(data_offset));
        PutInt32(image, index_offset + ResTagSize + 4, static_cast<uint32_t>(entry.data.size()));

        data_offset += entry.data.size();
    }

    return true;
}

bool ParseRes(const std::vector<uint8_t>& image, std::vector<ResEntry>& entries, std::string& error) {
    if (image.size() < ResHeaderSize || std::memcmp(image.data(), ResMagic, sizeof(ResMagic)) != 0) {
        error = "not a RES file";
        return false;
    }

    const size_t directory_offset = GetInt32(image, 4);
    const size_t directory_size = GetInt32(image, 8);

    if (directory_size % ResIndexSize != 0 || directory_offset > image.size() ||
        directory_size > image.size() - directory_offset) {
        error = "invalid RES directory";
        return false;
    }

    entries.clear();

    for (size_t offset = directory_offset; offset < directory_offset + directory_size; offset += ResIndexSize) {
        const char* const tag = reinterpret_cast<const char*>(&image[offset]);
        const size_t data_offset = GetInt32(image, offset + ResTagSize);
        const size_t data_size = GetInt32(image, offset + ResTagSize + 4);

        if (data_offset > image.size() || data_size > image.size() - data_offset) {
            error = "invalid RES entry";
            return false;
        }

        ResEntry entry;

        entry.name.assign(tag, std::find(tag, tag + ResTagSize, '\0'));
        entry.data.assign(image.begin() + data_offset, image.begin() + data_offset + data_size);
        entries.push_back(std::move(entry));
    }

    return true;
}

bool ReadFile(const std::filesystem::path& path, std::vector<uint8_t>& data, std::string& error) {
    std::ifstream file(path, std::ios::binary);

    if (!file) {
        error = "cannot open '" + path.generic_string() + "'";
        return false;
    }

    data.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());

    if (file.bad()) {
        error = "cannot read '" + path.generic_string() + "'";
        return false;
    }

    return true;
}

bool WriteFile(const std::filesystem::path& path, const std::vector<uint8_t>& data, std::string& error) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);

    if (!file) {
        error = "cannot create '" + path.generic_string() + "'";
        return false;
    }

    file.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));

    if (!file) {
        error = "cannot write '" + path.generic_string() + "'";
        return false;
    }

    return true;
}

}  // namespace Rpk
