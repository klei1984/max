/* Copyright (c) 2022 M.A.X. Port Team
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

#ifndef UNITINFOGROUP_HPP
#define UNITINFOGROUP_HPP

#include <vector>

#include "unitinfo.hpp"

/* An area of the map that gets refreshed, on the map and in the window.
 */
class UnitInfoGroup {
    using RenderFunction = void (*)(UnitInfoGroup* group, UnitInfo* unit);

    Rect bounds1;
    Rect bounds2;

    static bool IsRelevant(UnitInfo* unit);
    static void RenderGroundUnit(UnitInfoGroup* group, UnitInfo* unit);
    static void RenderAirUnit(UnitInfoGroup* group, UnitInfo* unit);
    static void RenderAirShadow(UnitInfoGroup* group, UnitInfo* unit);
    void RenderUnit(std::vector<UnitInfoGroup>& groups, UnitInfo* unit, RenderFunction render);
    void RenderList(std::vector<UnitInfoGroup>& groups, SmartList<UnitInfo>* units);
    void RenderLists(std::vector<UnitInfoGroup>& groups);

public:
    explicit UnitInfoGroup(const Rect& bounds);

    Rect* GetBounds1();
    Rect* GetBounds2();

    /* Draws the units of all areas from the ground up. This is the only order, so a place looks the same whatever the
     * size of its area is. The lists hold thousands of units in a late game, so they are walked once for all areas.
     */
    static void RenderUnits(std::vector<UnitInfoGroup>& groups);
};

#endif /* UNITINFOGROUP_HPP */
