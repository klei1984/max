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

#ifndef BASE_CIRCLES_HPP
#define BASE_CIRCLES_HPP

#include <cstdint>
#include <vector>

#include "point.hpp"

class AiPlayer;

/* A base of a team as a circle in grid cells: the part of an own complex, or of the records of one enemy team, that
 * lies in one 16 x 16 block of the map.
 */
struct BaseCircle {
    Point center;
    int32_t radius;
    uint16_t team;
    int32_t units;
    int32_t value;
};

void BaseCircles_FindOwnBases(uint16_t team, std::vector<BaseCircle>& circles);
void BaseCircles_FindEnemyBases(AiPlayer& player, std::vector<BaseCircle>& circles);

#endif /* BASE_CIRCLES_HPP */
