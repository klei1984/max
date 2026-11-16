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

#include "base_circles.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

#include "aiplayer.hpp"
#include "complex.hpp"
#include "resource_manager.hpp"
#include "units_manager.hpp"

static constexpr int32_t BaseCircles_BlockSize{16};

struct BaseCircleMember {
    Point position;
    int32_t size;
    int32_t value;
    bool is_building;
};

static bool BaseCircles_IsMember(uint32_t flags) {
    return (flags & STATIONARY) && !(flags & GROUND_COVER) && (flags & (BUILDING | STANDALONE | CONNECTOR_UNIT));
}

static BaseCircleMember BaseCircles_MakeMember(uint32_t flags, int32_t value, Point position) {
    BaseCircleMember member;

    member.position = position;
    member.size = (flags & BUILDING) ? 2 : 1;
    member.value = value;
    member.is_building = (flags & BUILDING) != 0;

    return member;
}

/* The map block that holds the center of a member's footprint.
 */
static int32_t BaseCircles_GetBlock(const BaseCircleMember& member) {
    const int32_t block_x = (2 * member.position.x + member.size) / (2 * BaseCircles_BlockSize);
    const int32_t block_y = (2 * member.position.y + member.size) / (2 * BaseCircles_BlockSize);

    return block_y * ((ResourceManager_MapSize.x + BaseCircles_BlockSize - 1) / BaseCircles_BlockSize) + block_x;
}

static int64_t BaseCircles_CeilSqrt(int64_t value) {
    int64_t root = static_cast<int64_t>(std::sqrt(static_cast<double>(value)));

    while (root * root < value) {
        ++root;
    }

    while (root > 0 && (root - 1) * (root - 1) >= value) {
        --root;
    }

    return root;
}

/* Fits a circle in doubled cell coordinates, in which the centers of 1x1 and 2x2 footprints are whole numbers. Only a
 * group with a 2x2 building is a base.
 */
static void BaseCircles_Fit(const std::vector<BaseCircleMember>& members, uint16_t team,
                            std::vector<BaseCircle>& circles) {
    bool has_building = false;
    int64_t sum_x = 0;
    int64_t sum_y = 0;
    int32_t value = 0;

    for (const auto& member : members) {
        sum_x += 2 * member.position.x + member.size;
        sum_y += 2 * member.position.y + member.size;
        value += member.value;
        has_building = has_building || member.is_building;
    }

    if (!has_building) {
        return;
    }

    const int64_t count = static_cast<int64_t>(members.size());
    const int64_t center_x = (sum_x + count / 2) / count;
    const int64_t center_y = (sum_y + count / 2) / count;
    int64_t distance_max = 0;

    for (const auto& member : members) {
        const int64_t left = 2 * member.position.x;
        const int64_t top = 2 * member.position.y;
        const int64_t dx = std::max(std::abs(left - center_x), std::abs(left + 2 * member.size - center_x));
        const int64_t dy = std::max(std::abs(top - center_y), std::abs(top + 2 * member.size - center_y));

        distance_max = std::max(distance_max, dx * dx + dy * dy);
    }

    BaseCircle circle;

    circle.center = Point(static_cast<int32_t>(center_x / 2), static_cast<int32_t>(center_y / 2));
    circle.radius = static_cast<int32_t>((BaseCircles_CeilSqrt(distance_max) + 1) / 2) + 1;
    circle.team = team;
    circle.units = static_cast<int32_t>(members.size());
    circle.value = value;

    circles.push_back(circle);
}

void BaseCircles_FindOwnBases(uint16_t team, std::vector<BaseCircle>& circles) {
    std::map<std::pair<int16_t, int32_t>, std::vector<BaseCircleMember>> groups;

    circles.clear();

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if ((*it).team == team && (*it).hits > 0 && (*it).GetComplex() && BaseCircles_IsMember((*it).flags)) {
            const BaseCircleMember member =
                BaseCircles_MakeMember((*it).flags, (*it).GetNormalRateBuildCost(), Point((*it).grid_x, (*it).grid_y));

            groups[std::make_pair((*it).GetComplex()->GetId(), BaseCircles_GetBlock(member))].push_back(member);
        }
    }

    for (const auto& group : groups) {
        BaseCircles_Fit(group.second, team, circles);
    }
}

void BaseCircles_FindEnemyBases(AiPlayer& player, std::vector<BaseCircle>& circles) {
    std::map<std::pair<uint16_t, int32_t>, std::vector<BaseCircleMember>> groups;

    circles.clear();

    for (auto it = player.GetSpottedUnits().Begin(), it_end = player.GetSpottedUnits().End(); it != it_end; ++it) {
        const uint16_t unit_team = (*it).GetUnitTeam();
        const uint32_t unit_flags = (*it).GetUnitFlags();

        if (unit_team != PLAYER_TEAM_ALIEN && player.IsEnemyTeam(unit_team) && BaseCircles_IsMember(unit_flags)) {
            const BaseCircleMember member =
                BaseCircles_MakeMember(unit_flags, (*it).GetNormalRateBuildCost(), (*it).GetLastPosition());

            groups[std::make_pair(unit_team, BaseCircles_GetBlock(member))].push_back(member);
        }
    }

    for (const auto& group : groups) {
        BaseCircles_Fit(group.second, group.first.first, circles);
    }
}
