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

#include "worldfile.hpp"

#include <gtest/gtest.h>

#include <fstream>
#include <string>
#include <vector>

/* A map of 16 by 20 cells with a tile of each surface type. The tests spoil one part of it at a time.
 */
class WorldFileTest : public ::testing::Test {
protected:
    std::string signature{"WRL"};
    uint16_t layer_count{1};
    Point size{16, 20};
    std::vector<uint16_t> tile_numbers;
    std::vector<uint8_t> surface_types{0, 1, 2, 3};
    std::string path;

    /* the length of the file up to the end of each part */
    std::vector<size_t> part_ends;

    void SetUp() override {
        path = testing::TempDir() + testing::UnitTest::GetInstance()->current_test_info()->name() + ".wrl";

        SetSize(size);
    }

    void TearDown() override { std::filesystem::remove(path); }

    void SetSize(const Point new_size) {
        size = new_size;
        tile_numbers.clear();

        for (int32_t i = 0; i < size.x * size.y; ++i) {
            tile_numbers.push_back(i % surface_types.size());
        }
    }

    template <typename T>
    void Append(std::string& data, const T* const items, const size_t count) {
        data.append(reinterpret_cast<const char*>(items), count * sizeof(T));
        part_ends.push_back(data.size());
    }

    std::string Build() {
        const auto tile_count = static_cast<uint16_t>(surface_types.size());
        std::string data;

        part_ends.clear();

        Append(data, signature.data(), signature.size());
        Append(data, &layer_count, 1);
        Append(data, &size, 1);
        Append(data, std::string(tile_numbers.size(), '\x40').data(), tile_numbers.size());
        Append(data, tile_numbers.data(), tile_numbers.size());
        Append(data, &tile_count, 1);
        Append(data, std::string(tile_count * 64 * 64, '\x50').data(), tile_count * 64 * 64);
        Append(data, std::string(3 * 256, '\x60').data(), 3 * 256);
        Append(data, surface_types.data(), surface_types.size());

        return data;
    }

    WorldFileFault Check(const std::string& data) {
        std::ofstream(path, std::ios::binary) << data;

        return Check();
    }

    WorldFileFault Check() {
        map_size = Point();

        return WorldFile_Check(path, map_size);
    }

    Point map_size;
};

TEST_F(WorldFileTest, TakesMapsOfEverySize) {
    for (const auto& new_size :
         {Point(16, 16), Point(17, 23), Point(112, 112), Point(16, 256), Point(256, 16), Point(256, 256)}) {
        SetSize(new_size);

        EXPECT_EQ(Check(Build()), WorldFileFault::NONE) << new_size.x << " by " << new_size.y;
        EXPECT_EQ(map_size, new_size);
    }
}

TEST_F(WorldFileTest, TakesWhatOtherVersionsWrote) {
    signature = "DMO";

    EXPECT_EQ(Check(Build()), WorldFileFault::NONE);
    EXPECT_EQ(Check(Build() + "more"), WorldFileFault::NONE);
}

TEST_F(WorldFileTest, FindsNoFile) {
    std::filesystem::remove(path);

    EXPECT_EQ(Check(), WorldFileFault::UNREADABLE);
}

TEST_F(WorldFileTest, FindsAnIncompleteFile) {
    const auto data = Build();

    for (const auto part_end : part_ends) {
        EXPECT_EQ(Check(data.substr(0, part_end - 1)), WorldFileFault::INCOMPLETE) << part_end - 1 << " bytes";
    }

    EXPECT_EQ(Check(""), WorldFileFault::INCOMPLETE);
    EXPECT_EQ(Check(data), WorldFileFault::NONE);
}

TEST_F(WorldFileTest, FindsAWrongNumberOfLayers) {
    for (const uint16_t count : {0, 2, 12, 13, 0xFFFF}) {
        layer_count = count;

        EXPECT_EQ(Check(Build()), WorldFileFault::LAYER_COUNT) << count << " layers";
    }
}

TEST_F(WorldFileTest, FindsAWrongSize) {
    for (const auto& new_size : {Point(0, 0), Point(15, 16), Point(16, 15), Point(257, 16), Point(16, 257),
                                 Point(-16, 16), Point(-16, -16), Point(INT16_MAX, INT16_MAX)}) {
        size = new_size;

        EXPECT_EQ(Check(Build()), WorldFileFault::MAP_SIZE) << new_size.x << " by " << new_size.y;
        EXPECT_EQ(map_size, new_size);
    }
}

TEST_F(WorldFileTest, FindsTilesThatAreNotThere) {
    tile_numbers.back() = surface_types.size();

    EXPECT_EQ(Check(Build()), WorldFileFault::TILE_NUMBER);

    tile_numbers.back() = surface_types.size() - 1;

    EXPECT_EQ(Check(Build()), WorldFileFault::NONE);

    surface_types.clear();

    EXPECT_EQ(Check(Build()), WorldFileFault::TILE_NUMBER);
}

TEST_F(WorldFileTest, FindsUnknownSurfaces) {
    for (const uint8_t surface_type : {4, 0xFF}) {
        surface_types.back() = surface_type;

        EXPECT_EQ(Check(Build()), WorldFileFault::SURFACE_TYPE) << static_cast<int32_t>(surface_type);
    }
}
