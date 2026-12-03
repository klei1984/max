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

#include "rpk_test_files.hpp"

#include <gtest/gtest.h>

#include <random>

#include "rpk_res.hpp"

TempDir::TempDir() {
    std::random_device device;

    path = std::filesystem::temp_directory_path() / ("rpk_test_" + std::to_string(device()));
    std::filesystem::create_directories(path);
}

TempDir::~TempDir() {
    std::error_code code;

    std::filesystem::remove_all(path, code);
}

const std::filesystem::path& TempDir::Path() const { return path; }

void TempDir::Write(const std::string& name, const std::string& text) const {
    std::string error;
    const std::filesystem::path file = path / name;

    std::filesystem::create_directories(file.parent_path());
    ASSERT_TRUE(Rpk::WriteFile(file, std::vector<uint8_t>(text.begin(), text.end()), error)) << error;
}

std::vector<uint8_t> TempDir::Read(const std::string& name) const {
    std::vector<uint8_t> data;
    std::string error;

    EXPECT_TRUE(Rpk::ReadFile(path / name, data, error)) << error;

    return data;
}

std::string ToText(const std::vector<uint8_t>& data) { return std::string(data.begin(), data.end()); }
