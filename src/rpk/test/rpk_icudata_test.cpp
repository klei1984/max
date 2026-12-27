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

#include "rpk_icudata.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <vector>

#include "rpk_test_files.hpp"
#include "rpk_unpack.hpp"

static constexpr size_t TestHeaderSize = 32;

struct TestItem {
    std::string name;
    std::string content;
};

struct TestDamage {
    size_t offset;
    uint8_t value;
};

static void AppendU32(std::vector<uint8_t>& data, const size_t value) {
    for (size_t shift = 0; shift < 32; shift += 8) {
        data.push_back(static_cast<uint8_t>(value >> shift));
    }
}

static uint32_t ReadU32(const std::vector<uint8_t>& data, const size_t offset) {
    uint32_t value = 0;

    for (size_t i = 0; i < 4; ++i) {
        value |= static_cast<uint32_t>(data.at(offset + i)) << (8 * i);
    }

    return value;
}

/* A common data package as ICU's pkgdata writes it: header, table of contents, names, then the items. */
static std::vector<uint8_t> MakePackage(const std::vector<TestItem>& items) {
    static constexpr uint8_t Header[] = {
        TestHeaderSize, 0, 0xDA, 0x27, 20, 0, 0, 0, 0, 0, 2, 0, 'C', 'm', 'n', 'D', 1, 0, 0, 0};
    std::vector<uint8_t> package(std::begin(Header), std::end(Header));
    const size_t table_size = 4 + items.size() * 8;
    size_t name_offset = table_size;
    size_t item_offset = table_size;

    package.resize(TestHeaderSize, 0);

    for (const auto& item : items) {
        item_offset += item.name.size() + 1;
    }

    AppendU32(package, items.size());

    for (const auto& item : items) {
        AppendU32(package, name_offset);
        AppendU32(package, item_offset);

        name_offset += item.name.size() + 1;
        item_offset += item.content.size();
    }

    for (const auto& item : items) {
        package.insert(package.end(), item.name.begin(), item.name.end());
        package.push_back(0);
    }

    for (const auto& item : items) {
        package.insert(package.end(), item.content.begin(), item.content.end());
    }

    return package;
}

static std::vector<uint8_t> MakeTestPackage() {
    return MakePackage(
        {{"pkg/b.res", "bee"}, {"pkg/brkitr/line.brk", "line rules"}, {"pkg/c.res", "sea"}, {"pkg/root.res", "root"}});
}

TEST(RpkIcuData, KeepsListedItemsAligned) {
    static constexpr const char* Names[] = {"pkg/b.res", "pkg/brkitr/line.brk", "pkg/root.res"};
    static constexpr const char* Contents[] = {"bee", "line rules", "root"};
    static constexpr size_t Offsets[] = {112, 128, 144};
    const std::vector<uint8_t> package = MakeTestPackage();
    std::vector<uint8_t> trimmed;
    std::string error;

    ASSERT_TRUE(Rpk::TrimIcuData(package, {"root.res", "b.res", "brkitr/line.brk"}, trimmed, error)) << error;
    ASSERT_EQ(trimmed.size(), 148u);
    EXPECT_TRUE(std::equal(package.begin(), package.begin() + TestHeaderSize, trimmed.begin()));
    EXPECT_EQ(ReadU32(trimmed, TestHeaderSize), 3u);

    for (size_t i = 0; i < std::size(Names); ++i) {
        const size_t entry = TestHeaderSize + 4 + i * 8;
        const size_t name = TestHeaderSize + ReadU32(trimmed, entry);
        const size_t offset = TestHeaderSize + ReadU32(trimmed, entry + 4);
        const std::string content = Contents[i];

        ASSERT_LT(name, trimmed.size());
        EXPECT_STREQ(reinterpret_cast<const char*>(&trimmed[name]), Names[i]);
        EXPECT_EQ(offset, Offsets[i]);
        EXPECT_EQ(offset % Rpk::IcuDataAlignment, 0u);
        EXPECT_EQ(std::string(trimmed.begin() + offset, trimmed.begin() + offset + content.size()), content);
    }
}

TEST(RpkIcuData, MissingItemsFail) {
    std::vector<uint8_t> trimmed;
    std::string error;

    EXPECT_FALSE(Rpk::TrimIcuData(MakeTestPackage(), {"b.res", "d.res"}, trimmed, error));
    EXPECT_NE(error.find("'d.res'"), std::string::npos) << error;
}

TEST(RpkIcuData, ItemsListedTwiceFail) {
    std::vector<uint8_t> trimmed;
    std::string error;

    EXPECT_FALSE(Rpk::TrimIcuData(MakeTestPackage(), {"c.res", "b.res", "c.res"}, trimmed, error));
    EXPECT_NE(error.find("'c.res' is listed twice"), std::string::npos) << error;
}

TEST(RpkIcuData, DamagedPackagesFail) {
    static constexpr TestDamage Damages[] = {
        {0, 16},
        {1, 0xFF},
        {3, 0x28},
        {8, 1},
        {9, 1},
        {12, 'T'},
        {16, 2},
        {TestHeaderSize, 0},
        {TestHeaderSize + 3, 1},
        {TestHeaderSize + 4 + 3, 0x7F},
        {TestHeaderSize + 4 + 4 + 3, 0x7F},
        {TestHeaderSize + 4 + 8 + 4, 88},
    };
    const std::vector<uint8_t> package = MakeTestPackage();
    Rpk::IcuData data;
    std::string error;

    ASSERT_TRUE(Rpk::ParseIcuData(package, data, error)) << error;
    EXPECT_EQ(data.header_size, TestHeaderSize);
    EXPECT_EQ(data.prefix, "pkg/");
    ASSERT_EQ(data.items.size(), 4u);
    EXPECT_EQ(data.items[1].name, "pkg/brkitr/line.brk");
    EXPECT_EQ(data.items[1].size, 10u);
    EXPECT_EQ(data.items[3].size, 4u);

    for (const auto& damage : Damages) {
        std::vector<uint8_t> damaged = package;

        damaged[damage.offset] = damage.value;

        EXPECT_FALSE(Rpk::ParseIcuData(damaged, data, error)) << "byte " << damage.offset;
    }

    EXPECT_FALSE(Rpk::ParseIcuData(std::vector<uint8_t>(package.begin(), package.begin() + 20), data, error));
    EXPECT_FALSE(Rpk::ParseIcuData(MakePackage({{"b.res", "bee"}}), data, error));
    EXPECT_FALSE(Rpk::ParseIcuData(MakePackage({{"pkg/b.res", "bee"}, {"other/c.res", "sea"}}), data, error));
}

TEST(RpkIcuData, ParsesTheKeepList) {
    static constexpr const char* Invalid[] = {
        "",
        "[]",
        R"({ "shared": ["root.res"] })",
        R"({ "shared": "root.res", "languages": {} })",
        R"({ "shared": [], "languages": {} })",
        R"({ "shared": [1], "languages": {} })",
        R"({ "shared": [""], "languages": {} })",
        R"({ "shared": ["root.res"], "languages": [] })",
        R"({ "shared": ["root.res"], "languages": { "en": [] } })",
        R"({ "shared": ["root.res"], "languages": {}, "more": [] })",
    };
    std::vector<Rpk::IcuDataList> lists;
    std::string error;

    ASSERT_TRUE(Rpk::ParseIcuDataLists(
        R"({ "shared": ["root.res", "brkitr/line.brk"], "languages": { "en": ["en.res"], "hu": ["hu.res"] } })", lists,
        error))
        << error;
    ASSERT_EQ(lists.size(), 3u);
    EXPECT_EQ(lists[0].name, "shared");
    EXPECT_EQ(lists[0].items, (std::vector<std::string>{"root.res", "brkitr/line.brk"}));
    EXPECT_EQ(lists[2].name, "hu");
    EXPECT_EQ(lists[2].items, std::vector<std::string>{"hu.res"});

    for (const char* const text : Invalid) {
        EXPECT_FALSE(Rpk::ParseIcuDataLists(text, lists, error)) << text;
    }
}

TEST(RpkIcuData, LoadsTheKeepList) {
    TempDir dir;
    std::vector<Rpk::IcuDataList> lists;
    std::string error;

    dir.Write("icu_data.json", R"({ "shared": ["root.res"], "languages": {} })");
    dir.Write("broken.json", R"({ "shared": [1], "languages": {} })");

    ASSERT_TRUE(Rpk::LoadIcuDataLists(dir.Path() / "icu_data.json", lists, error)) << error;
    ASSERT_EQ(lists.size(), 1u);
    EXPECT_FALSE(Rpk::LoadIcuDataLists(dir.Path() / "broken.json", lists, error));
    EXPECT_NE(error.find("broken.json: "), std::string::npos) << error;
    EXPECT_FALSE(Rpk::LoadIcuDataLists(dir.Path() / "missing.json", lists, error));
}

TEST(RpkIcuData, SplitsThePackageByLanguage) {
    const std::vector<uint8_t> package = MakeTestPackage();
    std::vector<uint8_t> resource;
    std::vector<uint8_t> trimmed;
    std::string error;

    ASSERT_TRUE(
        Rpk::SplitIcuData(package, {{"shared", {"root.res", "brkitr/line.brk"}}, {"b", {"b.res"}}}, resource, error))
        << error;

    ASSERT_TRUE(Rpk::TrimIcuData(package, {"root.res", "brkitr/line.brk"}, trimmed, error)) << error;
    EXPECT_EQ(Rpk::UnpackPart(resource, "shared"), trimmed);
    ASSERT_TRUE(Rpk::TrimIcuData(package, {"b.res"}, trimmed, error)) << error;
    EXPECT_EQ(Rpk::UnpackPart(resource, "b"), trimmed);
    EXPECT_TRUE(Rpk::UnpackPart(resource, "c").empty());

    EXPECT_FALSE(Rpk::SplitIcuData(package, {{"shared", {"d.res"}}}, resource, error));
}
