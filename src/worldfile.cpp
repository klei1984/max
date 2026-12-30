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

#include <algorithm>
#include <cstdio>
#include <vector>

/* A map file begins with a signature of three characters, the number of layers, and the size of each layer. The minimap
 * follows with one byte for a cell, then the tile number of each cell, the number of tiles, their pictures, the
 * palette, and the surface type of each tile.
 */
static constexpr long WORLDFILE_SIGNATURE_SIZE{3};
static constexpr long WORLDFILE_TILE_SIZE{64 * 64};
static constexpr long WORLDFILE_PALETTE_SIZE{3 * 256};
static constexpr uint8_t WORLDFILE_SURFACE_TYPE_COUNT{4};

template <typename T>
static bool WorldFile_Read(FILE* const fp, T* const items, const size_t count) {
    return fread(items, sizeof(T), count, fp) == count;
}

/* Reads the tile number of each cell and the surface type of each tile.
 */
static bool WorldFile_ReadTiles(FILE* const fp, const int32_t cell_count, std::vector<uint16_t>& tile_numbers,
                                std::vector<uint8_t>& surface_types) {
    uint16_t tile_count;
    bool result{false};

    tile_numbers.resize(cell_count);

    if (fseek(fp, cell_count, SEEK_CUR) == 0 && WorldFile_Read(fp, tile_numbers.data(), tile_numbers.size()) &&
        WorldFile_Read(fp, &tile_count, 1)) {
        surface_types.resize(tile_count);

        result = fseek(fp, tile_count * WORLDFILE_TILE_SIZE + WORLDFILE_PALETTE_SIZE, SEEK_CUR) == 0 &&
                 WorldFile_Read(fp, surface_types.data(), surface_types.size());
    }

    return result;
}

WorldFileFault WorldFile_Check(const std::filesystem::path& path, Point& map_size) {
    WorldFileFault result{WorldFileFault::UNREADABLE};
    FILE* const fp = fopen(path.string().c_str(), "rb");

    if (fp) {
        uint16_t layer_count;
        std::vector<uint16_t> tile_numbers;
        std::vector<uint8_t> surface_types;

        if (fseek(fp, WORLDFILE_SIGNATURE_SIZE, SEEK_SET) != 0 || !WorldFile_Read(fp, &layer_count, 1)) {
            result = WorldFileFault::INCOMPLETE;

        } else if (layer_count != 1) {
            result = WorldFileFault::LAYER_COUNT;

        } else if (!WorldFile_Read(fp, &map_size, 1)) {
            result = WorldFileFault::INCOMPLETE;

        } else if (std::min(map_size.x, map_size.y) < WORLDFILE_SMALLEST_MAP ||
                   std::max(map_size.x, map_size.y) > WORLDFILE_LARGEST_MAP) {
            result = WorldFileFault::MAP_SIZE;

        } else if (!WorldFile_ReadTiles(fp, map_size.x * map_size.y, tile_numbers, surface_types)) {
            result = WorldFileFault::INCOMPLETE;

        } else if (std::ranges::max(tile_numbers) >= surface_types.size()) {
            result = WorldFileFault::TILE_NUMBER;

        } else if (std::ranges::max(surface_types) >= WORLDFILE_SURFACE_TYPE_COUNT) {
            result = WorldFileFault::SURFACE_TYPE;

        } else {
            result = WorldFileFault::NONE;
        }

        fclose(fp);
    }

    return result;
}
