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

#include "reachmap.hpp"

#include <algorithm>

#include "access.hpp"
#include "accessmap.hpp"
#include "ailog.hpp"
#include "aiplayer.hpp"
#include "path.hpp"
#include "resource_manager.hpp"
#include "taskmove.hpp"
#include "unit.hpp"
#include "units_manager.hpp"
#include "world.hpp"

ReachMap::ReachMap(uint16_t team, ResourceID unit_type) : team(team), unit_type(unit_type) {
    const int32_t map_width = ResourceManager_MapSize.x;
    const int32_t map_height = ResourceManager_MapSize.y;
    SmartPointer<UnitInfo> unit(new (std::nothrow) UnitInfo(unit_type, team, UnitInfo::NO_ID));
    SmartList<UnitInfo>& units =
        (unit->flags & MOBILE_AIR_UNIT) ? UnitsManager_MobileAirUnits : UnitsManager_MobileLandSeaUnits;
    AccessMap access_map(ResourceManager_GetActiveWorld());
    std::vector<uint8_t> cells(map_width * map_height);
    int32_t unit_count = 0;

    access_map.Init(unit.Get(), AccessModifier_EnemySameClassBlocks, CAUTION_LEVEL_AVOID_ALL_DAMAGE);

    for (int32_t x = 0; x < map_width; ++x) {
        for (int32_t y = 0; y < map_height; ++y) {
            cells[y * map_width + x] = access_map(x, y) ? 1 : 0;
        }
    }

    if (TaskMove::IsCarried(unit_type)) {
        // a transport takes these units from any open cell to any other, so the open cells are one region
        regions.assign(cells.size(), -1);

        for (size_t cell = 0; cell < cells.size(); ++cell) {
            if (cells[cell]) {
                regions[cell] = 0;
            }
        }

        reached_regions.assign(1, 0);

    } else {
        reached_regions.assign(ReachMap_FindGroups(cells, regions), 0);
    }

    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        if ((*it).team == team && (*it).GetUnitType() == unit_type && (*it).hits > 0 &&
            (*it).GetOrder() != ORDER_IDLE) {
            MarkRegions(*it, reached_regions);

            ++unit_count;
        }
    }

    if (unit_count == 0) {
        reached_regions.assign(reached_regions.size(), 1);
    }

    AddBuildSites();

#if !defined(NDEBUG)
    if (AiLog_IsEnabled()) {
        int32_t open_cells = 0;
        int32_t reached_cells = 0;

        for (const int32_t region : regions) {
            if (region >= 0) {
                ++open_cells;
                reached_cells += reached_regions[region];
            }
        }

        AILOG(log, "Reach map: {} {} of team {} reach {} of {} open cells.", unit_count,
              ResourceManager_GetUnit(unit_type).GetId(), team, reached_cells, open_cells);
    }
#endif /* !defined(NDEBUG) */
}

/* The region of the site, -1 for a closed cell and outside the map.
 */
int32_t ReachMap::GetRegion(Point site) const {
    int32_t result = -1;

    if (site.x >= 0 && site.x < ResourceManager_MapSize.x && site.y >= 0 && site.y < ResourceManager_MapSize.y) {
        result = regions[site.y * ResourceManager_MapSize.x + site.x];
    }

    return result;
}

/* Marks the regions that the unit, or the site that it works on, touches. A unit with danger all around retreats first,
 * so it sets out from the nearest open cells.
 */
void ReachMap::MarkRegions(UnitInfo& unit, std::vector<uint8_t>& region_marks) const {
    UnitInfo* const build_site = Access_GetConstructionUtility(unit.team, unit.grid_x, unit.grid_y);
    const int32_t range_limit = std::max(ResourceManager_MapSize.x, ResourceManager_MapSize.y);
    Rect bounds;
    bool is_found = false;

    if (build_site) {
        build_site->GetBounds(&bounds);

    } else {
        unit.GetBounds(&bounds);
    }

    for (int32_t range = 1; range <= range_limit && !is_found; ++range) {
        const int32_t left = bounds.ulx - range;
        const int32_t right = bounds.lrx + range - 1;
        const int32_t top = bounds.uly - range;
        const int32_t bottom = bounds.lry + range - 1;

        for (int32_t x = left; x <= right; ++x) {
            // the cells inside were all closed at the range before
            const int32_t step = (range == 1 || x == left || x == right) ? 1 : bottom - top;

            for (int32_t y = top; y <= bottom; y += step) {
                const int32_t region = GetRegion(Point(x, y));

                if (region >= 0) {
                    region_marks[region] = 1;
                    is_found = true;
                }
            }
        }
    }
}

/* Adds the safe cells of the team's build sites, closed only while it works there, to a region beside them, to a
 * reached one if there is one.
 */
void ReachMap::AddBuildSites() {
    int16_t** damage_potential_map =
        AiPlayer_Teams[team].GetDamagePotentialMap(unit_type, CAUTION_LEVEL_AVOID_ALL_DAMAGE);

    for (auto it = UnitsManager_GroundCoverUnits.Begin(), it_end = UnitsManager_GroundCoverUnits.End(); it != it_end;
         ++it) {
        if ((*it).team == team && ((*it).GetUnitType() == LRGTAPE || (*it).GetUnitType() == SMLTAPE)) {
            Rect bounds;
            int32_t site_region = -1;

            (*it).GetBounds(&bounds);

            for (int32_t x = bounds.ulx - 1; x <= bounds.lrx; ++x) {
                for (int32_t y = bounds.uly - 1; y <= bounds.lry; ++y) {
                    const int32_t region = GetRegion(Point(x, y));

                    if (region >= 0 &&
                        (site_region < 0 || (!reached_regions[site_region] && reached_regions[region]))) {
                        site_region = region;
                    }
                }
            }

            for (int32_t x = bounds.ulx; x < bounds.lrx; ++x) {
                for (int32_t y = bounds.uly; y < bounds.lry; ++y) {
                    if (!damage_potential_map || damage_potential_map[x][y] < 1) {
                        regions[y * ResourceManager_MapSize.x + x] = site_region;
                    }
                }
            }
        }
    }
}

ResourceID ReachMap::GetUnitType() const { return unit_type; }

bool ReachMap::IsReached(Point site) const {
    const int32_t region = GetRegion(site);

    return region >= 0 && reached_regions[region];
}

bool ReachMap::IsReached(UnitInfo& unit, Point site) const {
    const int32_t region = GetRegion(site);
    bool result = false;

    if (region >= 0) {
        std::vector<uint8_t> region_marks(reached_regions.size(), 0);

        MarkRegions(unit, region_marks);

        result = region_marks[region];
    }

    return result;
}

void ReachMap::ClearUnreachedCells(std::vector<uint8_t>& cells, UnitInfo* unit) const {
    std::vector<uint8_t> region_marks(reached_regions);

    if (unit) {
        region_marks.assign(reached_regions.size(), 0);

        MarkRegions(*unit, region_marks);
    }

    for (size_t cell = 0; cell < cells.size(); ++cell) {
        if (regions[cell] < 0 || !region_marks[regions[cell]]) {
            cells[cell] = 0;
        }
    }
}

WayMap::WayMap(uint16_t team, ResourceID unit_type) : unit_type(unit_type) {
    const int32_t map_width = ResourceManager_MapSize.x;
    const int32_t map_height = ResourceManager_MapSize.y;
    SmartPointer<UnitInfo> unit(new (std::nothrow) UnitInfo(unit_type, team, UnitInfo::NO_ID));
    AccessMap access_map(ResourceManager_GetActiveWorld());
    std::vector<uint8_t> cells(map_width * map_height);

    access_map.Init(unit.Get(), AccessModifier_NoModifiers, CAUTION_LEVEL_NONE);

    for (int32_t x = 0; x < map_width; ++x) {
        for (int32_t y = 0; y < map_height; ++y) {
            cells[y * map_width + x] = access_map(x, y) ? 1 : 0;
        }
    }

    ReachMap_FindGroups(cells, groups);
}

ResourceID WayMap::GetUnitType() const { return unit_type; }

std::vector<int32_t> WayMap::GetGroups(Point site, int32_t range) const {
    const int32_t map_width = ResourceManager_MapSize.x;
    const int32_t map_height = ResourceManager_MapSize.y;
    std::vector<int32_t> result;

    for (int32_t x = std::max(0, site.x - range); x <= std::min(map_width - 1, site.x + range); ++x) {
        for (int32_t y = std::max(0, site.y - range); y <= std::min(map_height - 1, site.y + range); ++y) {
            const int32_t group = groups[y * map_width + x];

            if (group >= 0 && Access_GetSquaredDistance(site, Point(x, y)) <= range * range &&
                std::find(result.begin(), result.end(), group) == result.end()) {
                result.push_back(group);
            }
        }
    }

    return result;
}

bool WayMap::IsBeside(const Rect& bounds, const std::vector<int32_t>& site_groups) const {
    const int32_t map_width = ResourceManager_MapSize.x;
    const int32_t right = std::min(map_width - 1, bounds.lrx);
    const int32_t bottom = std::min(ResourceManager_MapSize.y - 1, bounds.lry);
    bool result = false;

    for (int32_t x = std::max(0, bounds.ulx - 1); x <= right && !result; ++x) {
        for (int32_t y = std::max(0, bounds.uly - 1); y <= bottom && !result; ++y) {
            const int32_t group = groups[y * map_width + x];

            result = group >= 0 && std::find(site_groups.begin(), site_groups.end(), group) != site_groups.end();
        }
    }

    return result;
}

int32_t ReachMap_FindGroups(const std::vector<uint8_t>& cells, std::vector<int32_t>& groups) {
    const int32_t map_width = ResourceManager_MapSize.x;
    const int32_t map_height = ResourceManager_MapSize.y;
    std::vector<int32_t> members;
    int32_t result = 0;

    groups.assign(map_width * map_height, -1);

    for (int32_t start = 0; start < map_width * map_height; ++start) {
        if (cells[start] && groups[start] < 0) {
            groups[start] = result;
            members.assign(1, start);

            for (uint32_t i = 0; i < members.size(); ++i) {
                const int32_t x = members[i] % map_width;
                const int32_t y = members[i] / map_width;

                for (int32_t direction = 0; direction < 8; ++direction) {
                    const int32_t next_x = x + DIRECTION_OFFSETS[direction].x;
                    const int32_t next_y = y + DIRECTION_OFFSETS[direction].y;

                    if (next_x >= 0 && next_x < map_width && next_y >= 0 && next_y < map_height &&
                        cells[next_y * map_width + next_x] && groups[next_y * map_width + next_x] < 0) {
                        groups[next_y * map_width + next_x] = result;
                        members.push_back(next_y * map_width + next_x);
                    }
                }
            }

            ++result;
        }
    }

    return result;
}
