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

#ifndef WORLDFILE_HPP
#define WORLDFILE_HPP

#include <cstdint>
#include <filesystem>

#include "point.hpp"

/* What is wrong with the file of a map.
 */
enum class WorldFileFault : uint8_t {
    NONE,
    UNREADABLE,
    INCOMPLETE,
    LAYER_COUNT,
    MAP_SIZE,
    TILE_NUMBER,
    SURFACE_TYPE,
};

/* The limits for each side of a map in cells.
 */
inline constexpr int32_t WORLDFILE_SMALLEST_MAP{16};
inline constexpr int32_t WORLDFILE_LARGEST_MAP{256};

/* Looks for the first fault in the file of a map, so that the game can read it without further tests. The size of the
 * map is set once it is known, also when it is not allowed.
 */
[[nodiscard]] WorldFileFault WorldFile_Check(const std::filesystem::path& path, Point& map_size);

#endif /* WORLDFILE_HPP */
