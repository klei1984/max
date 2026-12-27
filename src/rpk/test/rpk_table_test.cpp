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

#include "rpk_table.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <string>

#include "rpk_test_files.hpp"

static constexpr char TableMeta[] = R"({
    "original": [
        { "id": 0, "names": ["COMMTWR", "POWERSTN"] },
        { "id": 3, "names": ["LIPS"] }
    ],
    "aliases": { "UNIT_START": "COMMTWR" },
    "patches": [
        { "name": "SC_CUST1", "json": "custom.json" },
        { "name": "SC_D0001", "json": "demo.json" },
        { "name": "INTROSUB", "json": "maxint.subtitle.json" }
    ],
    "ranges": { "SC_MIS": ["SC_CUST1", "SC_D0001"] }
})";

static Rpk::TableText Generate() {
    Rpk::Meta meta;
    std::string error;

    EXPECT_TRUE(Rpk::ParseMeta(TableMeta, "", meta, error)) << error;

    return Rpk::GenerateTable(meta, "resourcetable.hpp");
}

TEST(RpkTable, HeaderListsEveryNameInNumberOrder) {
    const std::string header = Generate().header;
    const std::string expected_enum =
        "enum ResourceID : uint16_t {\n"
        "    COMMTWR = 0x0,\n"
        "    UNIT_START = 0x0,\n"
        "    POWERSTN = 0x1,\n"
        "    LIPS = 0x3,\n"
        "    SC_MIS_S = 0x4,\n"
        "    SC_CUST1 = 0x4,\n"
        "    SC_D0001 = 0x5,\n"
        "    SC_MIS_E = 0x6,\n"
        "    INTROSUB = 0x6,\n"
        "    RESOURCE_E = 0x7,\n"
        "    INVALID_ID = 0xFFFF\n"
        "};\n";

    EXPECT_NE(header.find(expected_enum), std::string::npos) << header;
    EXPECT_NE(header.find("#ifndef RESOURCETABLE_HPP\n#define RESOURCETABLE_HPP\n"), std::string::npos);
    EXPECT_NE(header.find("extern const char* const ResourceManager_ResourceIdList[RESOURCE_E];"), std::string::npos);
}

TEST(RpkTable, SourceHasNullptrInGaps) {
    const std::string source = Generate().source;
    const std::string expected_table =
        "const char* const ResourceManager_ResourceIdList[RESOURCE_E] = {\n"
        "    \"COMMTWR\",\n"
        "    \"POWERSTN\",\n"
        "    nullptr,\n"
        "    \"LIPS\",\n"
        "    \"SC_CUST1\",\n"
        "    \"SC_D0001\",\n"
        "    \"INTROSUB\",\n"
        "};\n";

    EXPECT_NE(source.find("#include \"resourcetable.hpp\"\n"), std::string::npos);
    EXPECT_NE(source.find(expected_table), std::string::npos) << source;
}

TEST(RpkTable, WriteIfChangedKeepsEqualFiles) {
    TempDir dir;
    std::string error;
    const std::filesystem::path path = dir.Path() / "generated" / "table.hpp";

    ASSERT_TRUE(Rpk::WriteIfChanged(path, "one", error)) << error;

    const auto old_time = std::filesystem::last_write_time(path) - std::chrono::hours(1);

    std::filesystem::last_write_time(path, old_time);

    ASSERT_TRUE(Rpk::WriteIfChanged(path, "one", error)) << error;
    EXPECT_EQ(std::filesystem::last_write_time(path), old_time);

    ASSERT_TRUE(Rpk::WriteIfChanged(path, "two", error)) << error;
    EXPECT_NE(std::filesystem::last_write_time(path), old_time);
    EXPECT_EQ(ToText(dir.Read("generated/table.hpp")), "two");
}
