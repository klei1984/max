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

#include "taskmanagebuildings.hpp"

#include <algorithm>

#include "access.hpp"
#include "accessmap.hpp"
#include "ailog.hpp"
#include "aiplayer.hpp"
#include "builder.hpp"
#include "buildmenu.hpp"
#include "complex.hpp"
#include "game_manager.hpp"
#include "hash.hpp"
#include "missionmanager.hpp"
#include "mouseevent.hpp"
#include "reachmap.hpp"
#include "resource_manager.hpp"
#include "settings.hpp"
#include "sitemarker.hpp"
#include "survey.hpp"
#include "task_manager.hpp"
#include "taskactivate.hpp"
#include "taskconnectionassistant.hpp"
#include "taskcreatebuilding.hpp"
#include "taskcreateunit.hpp"
#include "taskdefenseassistant.hpp"
#include "taskhabitatassistant.hpp"
#include "taskpowerassistant.hpp"
#include "taskradarassistant.hpp"
#include "taskremoverubble.hpp"
#include "unit.hpp"
#include "units_manager.hpp"
#include "world.hpp"
#include "zonewalker.hpp"

enum AreaMapMarkers {
    AREA_BLOCKED = 0x0,
    AREA_RESERVED = 0x1,
    AREA_WATER_BLOCKED = 0x2,
    AREA_WATER_RESERVED = 0x3,
    AREA_FREE = 0x4,
    AREA_PATHWAY = 0x5,
    AREA_OBSTRUCTED = 0x6,
    AREA_DANGERZONE = 0x7,
    AREA_AIRZONE = 0x8,
    AREA_BUILT_IN = 0x9,
};

/* How a site ranks for a building that needs land access. Every land site ranks above every water site, and a repair
 * shop's land site ranks higher inside its base margin and higher still at its spacing too. A water site, and any site
 * of a building without the land rule, has to keep the base margin and the spacing. A site with a way out, of a
 * building that keeps one, ranks SITE_RANK_WAY_OUT above the same site without one.
 */
enum SiteRanks {
    SITE_RANK_NONE = -1,
    SITE_RANK_ANY,
    SITE_RANK_LAND,
    SITE_RANK_LAND_SPACED,
    SITE_RANK_LAND_NEAR_BASE,
    SITE_RANK_LAND_BEST,
    SITE_RANK_WAY_OUT,
};

enum ConnectionMapMarkers {
    MARKER_EMPTY_SQUARE,
    MARKER_PLANNED_SQUARE,
    MARKER_BUILT_SQUARE,
    MARKER_CONNECTED_SQUARE,
    MARKER_CONSTRUCTION_SQUARE,
    MARKER_CONNECTED_CONSTRUCTION,
    MARKER_UNREACHED_SQUARE,
};

/* Units enter and leave a repair shop on every side, and supply trucks and repair units drive up to the aircraft on a
 * landing pad, so the ring this many cells wide around a shop holds no other building. Connectors and ground cover may
 * stand there.
 */
static constexpr int32_t TaskManageBuildings_ShopRing{2};

/* The least distance in cells between the centers of two repair shops of one type. A larger complex spaces them by the
 * radius of its base circle.
 */
static constexpr int32_t TaskManageBuildings_ShopSpacing{6};

/* With an enemy base known, a repair shop faces it from inside an own base circle or from at most this many cells
 * beyond its edge.
 */
static constexpr int32_t TaskManageBuildings_ShopBaseMargin{3};

/* The most a mining station mines in a turn, of all cargo types together.
 */
static constexpr int32_t TaskManageBuildings_StationCapacity{16};

/* A sea is a water region of the terrain that holds at least this part of the map's cells, a 64th; a smaller one is a
 * pond. A building whose units cannot pass land opens on a sea.
 */
static constexpr int32_t TaskManageBuildings_SeaShare{64};

static bool TaskManageBuildings_IsMining(UnitInfo& unit, Complex* complex);
static uint8_t* TaskManageBuildings_GetMining(UnitInfo& station, int32_t cargo_type);
static int32_t TaskManageBuildings_GetMiningMax(UnitInfo& station, int32_t cargo_type);
static int32_t TaskManageBuildings_GetStepYield(int32_t mining, int32_t factor);
static int16_t* TaskManageBuildings_GetCargo(Cargo& cargo, int32_t cargo_type);
static bool TaskManageBuildings_IsSiteValuable(Point site, uint16_t team);
static bool TaskManageBuildings_IsUnitAvailable(uint16_t team, SmartList<UnitInfo>* units, ResourceID unit_type);
static bool TaskManageBuildings_IsRepairShop(ResourceID unit_type);
static bool TaskManageBuildings_IsFuelStore(ResourceID unit_type);
static bool TaskManageBuildings_NeedsLandAccess(ResourceID unit_type, uint16_t task_priority);
static bool TaskManageBuildings_IsLandExit(uint16_t** construction_map, int32_t grid_x, int32_t grid_y);
static bool TaskManageBuildings_IsLandSite(uint16_t** construction_map, ResourceID unit_type, Point site,
                                           int32_t unit_size);
static bool TaskManageBuildings_NeedsDefense(ResourceID unit_type);
static bool TaskManageBuildings_IsInRange(Point position, int32_t range, const Rect& bounds);
static int32_t TaskManageBuildings_GetGap(const Rect& bounds1, const Rect& bounds2);
static Rect TaskManageBuildings_GetShopRing(const Rect& bounds);
static void TaskManageBuildings_MarkCells(std::vector<uint8_t>& cells, const Rect& bounds, uint8_t value = 1);
static uint8_t TaskManageBuildings_GetWaySurfaces(uint16_t team, ResourceID unit_type);
static void TaskManageBuildings_FindOpenSteps(const std::vector<uint8_t>& surfaces, uint8_t way_surfaces,
                                              const std::vector<BaseCircle>& bases, std::vector<uint16_t>& steps);
static void TaskManageBuildings_FindSeas(uint8_t way_surfaces, std::vector<uint8_t>& seas);
static bool TaskManageBuildings_IsReached(const std::vector<uint8_t>& reached, Point site, int32_t range);
static bool TaskManageBuildings_MarkWay(const std::vector<uint8_t>& surfaces, uint8_t way_surfaces,
                                        const std::vector<uint16_t>& steps, const Rect& bounds,
                                        std::vector<uint8_t>& ways);
static int32_t TaskManageBuildings_GetEdgeDistance(Point site, const BaseCircle& base);
static int32_t TaskManageBuildings_GetZoneDistance(Point site, const std::vector<Point>& zones);
static void TaskManageBuildings_RankServedConnectors(AccessMap& access_map, std::vector<uint16_t>& ranks,
                                                     const Rect& bounds, uint16_t task_priority);
static bool TaskManageBuildings_IsShut(UnitInfo& building);
static bool TaskManageBuildings_HasBoardwalks(ResourceID unit_type);
static bool TaskManageBuildings_IsBeside(Point site, const Rect& bounds);

static const char* TaskManageBuildings_ConnectionStrings[] = {
    "empty square",        "planned square",         "built square",    "connected square",
    "construction square", "connected construction", "unreached square"};

/* Whether the unit is a mining station of the complex whose mining counts this turn.
 */
bool TaskManageBuildings_IsMining(UnitInfo& unit, Complex* complex) {
    return unit.GetComplex() == complex && unit.GetUnitType() == MININGST && unit.IsSwitchedOn();
}

/* What the station is set to mine of the cargo type.
 */
uint8_t* TaskManageBuildings_GetMining(UnitInfo& station, int32_t cargo_type) {
    uint8_t* result;

    switch (cargo_type) {
        case CARGO_FUEL: {
            result = &station.fuel_mining;
        } break;

        case CARGO_GOLD: {
            result = &station.gold_mining;
        } break;

        default: {
            result = &station.raw_mining;
        } break;
    }

    return result;
}

/* The most the station can mine of the cargo type: its deposit, up to the station's capacity.
 */
int32_t TaskManageBuildings_GetMiningMax(UnitInfo& station, int32_t cargo_type) {
    int32_t result;

    switch (cargo_type) {
        case CARGO_FUEL: {
            result = station.fuel_mining_max;
        } break;

        case CARGO_GOLD: {
            result = station.gold_mining_max;
        } break;

        default: {
            result = station.raw_mining_max;
        } break;
    }

    return std::min(result, TaskManageBuildings_StationCapacity);
}

/* The yield that the last unit of a station's mining adds, by the team's mining factor.
 */
int32_t TaskManageBuildings_GetStepYield(int32_t mining, int32_t factor) {
    return (mining * factor) / 4 - ((mining - 1) * factor) / 4;
}

/* The amount of the cargo type in the cargo.
 */
int16_t* TaskManageBuildings_GetCargo(Cargo& cargo, int32_t cargo_type) {
    int16_t* result;

    switch (cargo_type) {
        case CARGO_FUEL: {
            result = &cargo.fuel;
        } break;

        case CARGO_GOLD: {
            result = &cargo.gold;
        } break;

        default: {
            result = &cargo.raw;
        } break;
    }

    return result;
}

bool TaskManageBuildings_IsSiteValuable(Point site, uint16_t team) {
    uint16_t cargo_site;
    bool result;

    cargo_site = ResourceManager_CargoMap[ResourceManager_MapSize.x * site.y + site.x];

    if ((cargo_site & UnitsManager_TeamInfo[team].team_units->hash_team_id) && (cargo_site & 0x1F) >= 8) {
        result = true;

    } else {
        result = false;
    }

    return result;
}

bool TaskManageBuildings_IsUnitAvailable(uint16_t team, SmartList<UnitInfo>* units, ResourceID unit_type) {
    for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
        if ((*it).team == team && (*it).GetUnitType() == unit_type) {
            return true;
        }
    }

    return false;
}

/* The repair shops, the landing pad among them: a landed aircraft is serviced there by supply trucks and repair units.
 */
bool TaskManageBuildings_IsRepairShop(ResourceID unit_type) {
    return unit_type == DEPOT || unit_type == HANGAR || unit_type == DOCK || unit_type == BARRACKS ||
           unit_type == LANDPAD;
}

bool TaskManageBuildings_IsFuelStore(ResourceID unit_type) {
    return ResourceManager_GetUnit(unit_type).GetCargoType() == Unit::CargoType::CARGO_TYPE_FUEL;
}

/* The buildings whose units come and go over land: the land factories, the training hall and the repair shops of land
 * units and of landed aircraft. A request at the land access threshold or more urgent takes any site, except for a
 * further factory.
 */
bool TaskManageBuildings_NeedsLandAccess(ResourceID unit_type, uint16_t task_priority) {
    return (task_priority > TASK_PRIORITY_LAND_ACCESS_THRESHOLD || task_priority == TASK_PRIORITY_BUILDING_FACTORY) &&
           (unit_type == LIGHTPLT || unit_type == LANDPLT || unit_type == DEPOT || unit_type == TRAINHAL ||
            unit_type == LANDPAD || unit_type == BARRACKS);
}

/* Whether the cell is a free cell that is not water.
 */
bool TaskManageBuildings_IsLandExit(uint16_t** construction_map, int32_t grid_x, int32_t grid_y) {
    return grid_x >= 0 && grid_x < ResourceManager_MapSize.x && grid_y >= 0 && grid_y < ResourceManager_MapSize.y &&
           Access_GetSurfaceType(grid_x, grid_y) != SURFACE_TYPE_WATER &&
           construction_map[grid_x][grid_y] < AREA_DANGERZONE;
}

/* Whether the site stands on land with land beside it: the building stands on each of its cells without a water
 * platform, so a water platform's cell is no land, and a free cell that is not water lies on one of its sides.
 */
bool TaskManageBuildings_IsLandSite(uint16_t** construction_map, ResourceID unit_type, Point site, int32_t unit_size) {
    const int32_t land_type = ResourceManager_GetUnit(unit_type).GetLandType();
    bool result = site.x + unit_size <= ResourceManager_MapSize.x && site.y + unit_size <= ResourceManager_MapSize.y;

    for (int32_t x = site.x; x < site.x + unit_size && result; ++x) {
        for (int32_t y = site.y; y < site.y + unit_size && result; ++y) {
            result = (land_type & Access_GetSurfaceType(x, y)) != 0;
        }
    }

    if (result) {
        result = false;

        for (int32_t i = 0; i < unit_size && !result; ++i) {
            result = TaskManageBuildings_IsLandExit(construction_map, site.x + i, site.y - 1) ||
                     TaskManageBuildings_IsLandExit(construction_map, site.x + i, site.y + unit_size) ||
                     TaskManageBuildings_IsLandExit(construction_map, site.x - 1, site.y + i) ||
                     TaskManageBuildings_IsLandExit(construction_map, site.x + unit_size, site.y + i);
        }
    }

    return result;
}

/* The buildings whose rings are defense sites: every 2x2 building and the radar.
 */
bool TaskManageBuildings_NeedsDefense(ResourceID unit_type) {
    return (ResourceManager_GetUnit(unit_type).GetFlags() & BUILDING) || unit_type == RADAR;
}

/* Whether the range, in cells around the position, reaches a cell of the bounds.
 */
bool TaskManageBuildings_IsInRange(Point position, int32_t range, const Rect& bounds) {
    const int32_t distance_x = std::max({bounds.ulx - position.x, position.x - (bounds.lrx - 1), 0});
    const int32_t distance_y = std::max({bounds.uly - position.y, position.y - (bounds.lry - 1), 0});

    return distance_x * distance_x + distance_y * distance_y <= range * range;
}

/* The distance between the nearest cells of two buildings, in the units of Access_GetApproximateDistance(): 2 when they
 * share a side.
 */
int32_t TaskManageBuildings_GetGap(const Rect& bounds1, const Rect& bounds2) {
    const int32_t distance_x = std::max({bounds2.ulx - bounds1.lrx + 1, bounds1.ulx - bounds2.lrx + 1, 0});
    const int32_t distance_y = std::max({bounds2.uly - bounds1.lry + 1, bounds1.uly - bounds2.lry + 1, 0});

    return Access_GetApproximateDistance(distance_x, distance_y);
}

/* A shop's cells with its ring, cut at the map edge.
 */
Rect TaskManageBuildings_GetShopRing(const Rect& bounds) {
    Rect result;

    result.ulx = std::max(0, bounds.ulx - TaskManageBuildings_ShopRing);
    result.uly = std::max(0, bounds.uly - TaskManageBuildings_ShopRing);
    result.lrx = std::min(static_cast<int32_t>(ResourceManager_MapSize.x), bounds.lrx + TaskManageBuildings_ShopRing);
    result.lry = std::min(static_cast<int32_t>(ResourceManager_MapSize.y), bounds.lry + TaskManageBuildings_ShopRing);

    return result;
}

/* The distance from the site to the edge of the base circle, in the units of Access_GetApproximateDistance(), about
 * twice the cells; negative inside the circle.
 */
int32_t TaskManageBuildings_GetEdgeDistance(Point site, const BaseCircle& base) {
    return Access_GetApproximateDistance(site, base.center) - 2 * base.radius;
}

/* The distance from the site to the nearest of the kill zones' middle cells, in the units of
 * Access_GetApproximateDistance(), -1 without a kill zone.
 */
int32_t TaskManageBuildings_GetZoneDistance(Point site, const std::vector<Point>& zones) {
    int32_t result = -1;

    for (const Point& zone : zones) {
        const int32_t distance = Access_GetApproximateDistance(site, zone);

        if (result < 0 || distance < result) {
            result = distance;
        }
    }

    return result;
}

void TaskManageBuildings_MarkCells(std::vector<uint8_t>& cells, const Rect& bounds, uint8_t value) {
    const int32_t ulx = std::max(0, bounds.ulx);
    const int32_t uly = std::max(0, bounds.uly);
    const int32_t lrx = std::min(static_cast<int32_t>(ResourceManager_MapSize.x), bounds.lrx);
    const int32_t lry = std::min(static_cast<int32_t>(ResourceManager_MapSize.y), bounds.lry);

    for (int32_t x = ulx; x < lrx; ++x) {
        for (int32_t y = uly; y < lry; ++y) {
            cells[y * ResourceManager_MapSize.x + x] = value;
        }
    }
}

/* The surfaces that all units leaving or reaching the building over the ground pass: those of the units a factory
 * makes, aircraft aside, or a repair shop's own, as land units come to the land shops, sea units to the dock and supply
 * trucks and repair units to the landing pad. None for the hangar, which only aircraft reach, and for the other
 * buildings.
 */
uint8_t TaskManageBuildings_GetWaySurfaces(uint16_t team, ResourceID unit_type) {
    const auto& unit = ResourceManager_GetUnit(unit_type);
    uint8_t result = SURFACE_TYPE_NONE;

    if (TaskManageBuildings_IsRepairShop(unit_type)) {
        if (unit_type != HANGAR) {
            result = unit.GetLandType();
        }

    } else {
        uint8_t surfaces = SURFACE_TYPE_LAND | SURFACE_TYPE_WATER | SURFACE_TYPE_COAST;
        bool is_found = false;

        for (const auto buildable_type : Builder_GetBuildableUnits(team, unit_type)) {
            const auto& buildable = ResourceManager_GetUnit(buildable_type);

            if (buildable.GetFlags() & (MOBILE_LAND_UNIT | MOBILE_SEA_UNIT)) {
                surfaces &= buildable.GetLandType();
                is_found = true;
            }
        }

        if (is_found) {
            result = surfaces ? surfaces : unit.GetLandType();
        }
    }

    return result;
}

/* The steps from each cell to the nearest open cell for units that pass the way surfaces, UINT16_MAX where they reach
 * none. A cell is open to them outside the base circles.
 */
void TaskManageBuildings_FindOpenSteps(const std::vector<uint8_t>& surfaces, uint8_t way_surfaces,
                                       const std::vector<BaseCircle>& bases, std::vector<uint16_t>& steps) {
    const int32_t map_width = ResourceManager_MapSize.x;
    const int32_t map_height = ResourceManager_MapSize.y;
    std::vector<int32_t> cells;

    steps.assign(map_width * map_height, UINT16_MAX);

    for (int32_t y = 0; y < map_height; ++y) {
        for (int32_t x = 0; x < map_width; ++x) {
            if (surfaces[y * map_width + x] & way_surfaces) {
                bool is_open = true;

                for (uint32_t i = 0; i < bases.size() && is_open; ++i) {
                    const int32_t distance_x = x - bases[i].center.x;
                    const int32_t distance_y = y - bases[i].center.y;

                    is_open = distance_x * distance_x + distance_y * distance_y > bases[i].radius * bases[i].radius;
                }

                if (is_open) {
                    steps[y * map_width + x] = 0;
                    cells.push_back(y * map_width + x);
                }
            }
        }
    }

    for (uint32_t i = 0; i < cells.size(); ++i) {
        const int32_t x = cells[i] % map_width;
        const int32_t y = cells[i] / map_width;

        for (int32_t direction = 0; direction < 8; ++direction) {
            const int32_t next_x = x + DIRECTION_OFFSETS[direction].x;
            const int32_t next_y = y + DIRECTION_OFFSETS[direction].y;

            if (next_x >= 0 && next_x < map_width && next_y >= 0 && next_y < map_height &&
                (surfaces[next_y * map_width + next_x] & way_surfaces) &&
                steps[next_y * map_width + next_x] == UINT16_MAX) {
                steps[next_y * map_width + next_x] = steps[cells[i]] + 1;
                cells.push_back(next_y * map_width + next_x);
            }
        }
    }
}

/* Marks the cells of the terrain's seas for units that pass the way surfaces.
 */
void TaskManageBuildings_FindSeas(uint8_t way_surfaces, std::vector<uint8_t>& seas) {
    const World* world = ResourceManager_GetActiveWorld();
    const int32_t map_width = ResourceManager_MapSize.x;
    const int32_t map_height = ResourceManager_MapSize.y;
    std::vector<uint8_t> is_visited(map_width * map_height, 0);
    std::vector<int32_t> cells;

    seas.assign(map_width * map_height, 0);

    for (int32_t start = 0; start < map_width * map_height; ++start) {
        if (!is_visited[start] && (world->GetSurfaceType(start % map_width, start / map_width) & way_surfaces)) {
            is_visited[start] = 1;
            cells.assign(1, start);

            for (uint32_t i = 0; i < cells.size(); ++i) {
                const int32_t x = cells[i] % map_width;
                const int32_t y = cells[i] / map_width;

                for (int32_t direction = 0; direction < 8; ++direction) {
                    const int32_t next_x = x + DIRECTION_OFFSETS[direction].x;
                    const int32_t next_y = y + DIRECTION_OFFSETS[direction].y;

                    if (next_x >= 0 && next_x < map_width && next_y >= 0 && next_y < map_height &&
                        !is_visited[next_y * map_width + next_x] &&
                        (world->GetSurfaceType(next_x, next_y) & way_surfaces)) {
                        is_visited[next_y * map_width + next_x] = 1;
                        cells.push_back(next_y * map_width + next_x);
                    }
                }
            }

            if (static_cast<int32_t>(cells.size()) * TaskManageBuildings_SeaShare >= map_width * map_height) {
                for (const int32_t cell : cells) {
                    seas[cell] = 1;
                }
            }
        }
    }
}

/* Whether a marked cell lies within the range of the site.
 */
bool TaskManageBuildings_IsReached(const std::vector<uint8_t>& reached, Point site, int32_t range) {
    ZoneWalker walker(site, range);
    bool result;

    do {
        result = reached[walker.GetGridY() * ResourceManager_MapSize.x + walker.GetGridX()] != 0;

    } while (!result && walker.FindNext());

    return result;
}

/* Marks the way out of the building in the bounds: from its ring cell with the fewest steps to an open cell, each step
 * to a cell one step nearer. False if no ring cell leads to one; the first ring cell open to its units then stays its
 * exit.
 */
bool TaskManageBuildings_MarkWay(const std::vector<uint8_t>& surfaces, uint8_t way_surfaces,
                                 const std::vector<uint16_t>& steps, const Rect& bounds, std::vector<uint8_t>& ways) {
    const int32_t map_width = ResourceManager_MapSize.x;
    const int32_t map_height = ResourceManager_MapSize.y;
    int32_t cell = -1;
    int32_t exit = -1;

    for (int32_t x = std::max(0, bounds.ulx - 1); x <= std::min(map_width - 1, bounds.lrx); ++x) {
        for (int32_t y = std::max(0, bounds.uly - 1); y <= std::min(map_height - 1, bounds.lry); ++y) {
            if (x < bounds.ulx || x >= bounds.lrx || y < bounds.uly || y >= bounds.lry) {
                if (steps[y * map_width + x] != UINT16_MAX && (cell < 0 || steps[y * map_width + x] < steps[cell])) {
                    cell = y * map_width + x;
                }

                if (exit < 0 && (surfaces[y * map_width + x] & way_surfaces)) {
                    exit = y * map_width + x;
                }
            }
        }
    }

    const bool result = cell >= 0;

    if (!result && exit >= 0) {
        ways[exit] = 1;
    }

    if (result) {
        ways[cell] = 1;

        while (steps[cell] > 0) {
            const int32_t x = cell % map_width;
            const int32_t y = cell / map_width;
            int32_t next = -1;

            for (int32_t direction = 0; direction < 8 && next < 0; ++direction) {
                const int32_t next_x = x + DIRECTION_OFFSETS[direction].x;
                const int32_t next_y = y + DIRECTION_OFFSETS[direction].y;

                if (next_x >= 0 && next_x < map_width && next_y >= 0 && next_y < map_height &&
                    steps[next_y * map_width + next_x] == steps[cell] - 1) {
                    next = next_y * map_width + next_x;
                }
            }

#if !defined(NDEBUG)
            SDL_assert(next >= 0);
#endif /* !defined(NDEBUG) */

            cell = next;
            ways[cell] = 1;
        }
    }

    return result;
}

/* Gives the building in the bounds and the planned connectors and unconnected built squares that join it the priority,
 * unless they hold a more urgent one.
 */
void TaskManageBuildings_RankServedConnectors(AccessMap& access_map, std::vector<uint16_t>& ranks, const Rect& bounds,
                                              uint16_t task_priority) {
    const int32_t map_width = ResourceManager_MapSize.x;
    std::vector<Point> cells;

    for (int32_t x = bounds.ulx; x < bounds.lrx; ++x) {
        for (int32_t y = bounds.uly; y < bounds.lry; ++y) {
            if (ranks[y * map_width + x] > task_priority) {
                ranks[y * map_width + x] = task_priority;
                cells.push_back(Point(x, y));
            }
        }
    }

    while (!cells.empty()) {
        const Point cell = cells.back();

        cells.pop_back();

        for (int32_t direction = 0; direction < 8; direction += 2) {
            Point next = cell;

            next += DIRECTION_OFFSETS[direction];

            if (next.x >= 0 && next.x < map_width && next.y >= 0 && next.y < ResourceManager_MapSize.y &&
                ranks[next.y * map_width + next.x] > task_priority &&
                (access_map(next.x, next.y) == MARKER_PLANNED_SQUARE ||
                 access_map(next.x, next.y) == MARKER_BUILT_SQUARE)) {
                ranks[next.y * map_width + next.x] = task_priority;
                cells.push_back(next);
            }
        }
    }
}

/* Whether a unit type the building makes that moves on land, which a bridge would let out, has no cell around the
 * building to be activated to. The team's own units are moved off such cells, so they do not block them.
 */
bool TaskManageBuildings_IsShut(UnitInfo& building) {
    const std::vector<Point> cells = TaskActivate_GetExitCells(&building);

    for (const auto unit_type : Builder_GetBuildableUnits(building.team, building.GetUnitType())) {
        if (ResourceManager_GetUnit(unit_type).GetLandType() & SURFACE_TYPE_LAND) {
            bool has_exit = false;

            for (const Point& cell : cells) {
                if (Access_IsAccessible(unit_type, building.team, cell.x, cell.y,
                                        AccessModifier_EnemySameClassBlocks)) {
                    has_exit = true;
                    break;
                }
            }

            if (!has_exit) {
                return true;
            }
        }
    }

    return false;
}

/* Whether the type gets boardwalks: the large buildings but the shipyard and the dock, whose ships need the water
 * beside them.
 */
bool TaskManageBuildings_HasBoardwalks(ResourceID unit_type) {
    const uint32_t flags = ResourceManager_GetUnit(unit_type).GetFlags();

    return (flags & STATIONARY) && (flags & BUILDING) && !(flags & GROUND_COVER) && unit_type != SHIPYARD &&
           unit_type != DOCK;
}

/* Whether the cell touches a side of the bounds from outside.
 */
bool TaskManageBuildings_IsBeside(Point site, const Rect& bounds) {
    const bool is_in_columns = site.x >= bounds.ulx && site.x < bounds.lrx;
    const bool is_in_rows = site.y >= bounds.uly && site.y < bounds.lry;

    return (is_in_columns && (site.y == bounds.uly - 1 || site.y == bounds.lry)) ||
           (is_in_rows && (site.x == bounds.ulx - 1 || site.x == bounds.lrx));
}

TaskManageBuildings::TaskManageBuildings(uint16_t team, Point site)
    : Task(team, nullptr, TASK_PRIORITY_MANAGE_BUILDINGS) {
    building_site = site;
}

TaskManageBuildings::~TaskManageBuildings() {}

void TaskManageBuildings::BuildBridge(Point site, Task* task) {
    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        Rect bounds;

        (*it).GetBounds(&bounds);

        if (Access_IsInsideBounds(&bounds, &site)) {
            return;
        }
    }

    const ResourceID builder_type = Builder_GetBuilderType(m_team, BRIDGE);

    if (builder_type != INVALID_ID && AiPlayer_Teams[m_team].GetReachMap(builder_type).IsReached(site)) {
        SmartPointer<TaskCreateBuilding> create_building_task(
            new (std::nothrow) TaskCreateBuilding(task, task->GetPriority(), BRIDGE, site, this));

        AddCreateOrder(&*create_building_task);
    }
}

void TaskManageBuildings::FillMap(uint16_t** construction_map, int32_t ulx, int32_t uly, int32_t lrx, int32_t lry,
                                  int32_t fill_value) {
    ulx = std::max(0, ulx);
    uly = std::max(0, uly);
    lrx = std::min(static_cast<int32_t>(ResourceManager_MapSize.x), lrx);
    lry = std::min(static_cast<int32_t>(ResourceManager_MapSize.y), lry);

    for (int32_t x = ulx; x < lrx; ++x) {
        for (int32_t y = uly; y < lry; ++y) {
            construction_map[x][y] = fill_value;
        }
    }
}

uint16_t** TaskManageBuildings::CreateMap() {
    uint16_t** construction_map = new (std::nothrow) uint16_t*[ResourceManager_MapSize.x];

    for (int32_t i = 0; i < ResourceManager_MapSize.x; ++i) {
        construction_map[i] = new (std::nothrow) uint16_t[ResourceManager_MapSize.y];
    }

    FillMap(construction_map, 0, 0, ResourceManager_MapSize.x, ResourceManager_MapSize.y, AREA_FREE);

    return construction_map;
}

void TaskManageBuildings::DeleteMap(uint16_t** construction_map) {
    for (int32_t i = 0; i < ResourceManager_MapSize.x; ++i) {
        delete[] construction_map[i];
    }

    delete[] construction_map;
}

void TaskManageBuildings::MarkMiningAreas(uint16_t** construction_map) {
    uint16_t hash_team_id = UnitsManager_TeamInfo[m_team].team_units->hash_team_id;
    bool mining_station_found = false;

    AILOG(log, "Mark mining areas.");

    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        if ((*it).GetUnitType() != WTRPLTFM && (*it).GetUnitType() != BRIDGE) {
            Rect bounds;

            (*it).GetBounds(&bounds);

            FillMap(construction_map, bounds.ulx - 10, bounds.uly - 10, bounds.lrx + 10, bounds.lry + 10, AREA_BLOCKED);

            if ((*it).GetUnitType() == MININGST) {
                mining_station_found = true;
            }
        }
    }

    for (int32_t x = 0; x < ResourceManager_MapSize.x; ++x) {
        for (int32_t y = 0; y < ResourceManager_MapSize.y; ++y) {
            if (construction_map[x][y] == AREA_BLOCKED ||
                (!mining_station_found && construction_map[x][y] != AREA_RESERVED)) {
                uint16_t cargo = ResourceManager_CargoMap[ResourceManager_MapSize.x * y + x];

                if ((cargo & hash_team_id) && (cargo & 0x1F) >= 8) {
                    FillMap(construction_map, x - 1, y - 1, x + 1, y + 1, AREA_RESERVED);

                } else {
                    construction_map[x][y] = AREA_FREE;
                }
            }
        }
    }
}

void TaskManageBuildings::MarkBuildingAreas(uint16_t** construction_map, int32_t area_expanse, int32_t area_offset) {
    AILOG(log, "Mark building areas.");

    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        if ((*it).GetUnitType() != WTRPLTFM && (*it).GetUnitType() != BRIDGE) {
            Rect bounds;

            (*it).GetBounds(&bounds);

            if (Access_GetSurfaceType(bounds.ulx, bounds.uly) == SURFACE_TYPE_WATER) {
                FillMap(construction_map, bounds.ulx - 10 - area_offset + 1, bounds.uly, bounds.lrx + 10, bounds.lry,
                        AREA_RESERVED);
                FillMap(construction_map, bounds.ulx, bounds.uly - 10 - area_offset + 1, bounds.lrx, bounds.lry + 10,
                        AREA_RESERVED);

            } else {
                FillMap(construction_map, bounds.ulx - area_expanse - area_offset + 1, bounds.uly,
                        bounds.lrx + area_expanse, bounds.lry, AREA_RESERVED);
                FillMap(construction_map, bounds.ulx, bounds.uly - area_expanse - area_offset + 1, bounds.lrx,
                        bounds.lry + area_expanse, AREA_RESERVED);
            }
        }
    }

    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        if ((*it).GetUnitType() != CNCT_4W && (*it).GetUnitType() != WTRPLTFM && (*it).GetUnitType() != BRIDGE) {
            Rect bounds;

            (*it).GetBounds(&bounds);

            FillMap(construction_map, bounds.ulx - area_offset - 1, bounds.uly - area_offset - 1, bounds.lrx + 2,
                    bounds.lry + 2, AREA_FREE);
        }
    }

    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        if ((*it).GetUnitType() != CNCT_4W && (*it).GetUnitType() != WTRPLTFM && (*it).GetUnitType() != BRIDGE) {
            Rect bounds;

            (*it).GetBounds(&bounds);

            FillMap(construction_map, bounds.ulx - area_offset, bounds.uly - area_offset + 1, bounds.lrx + 1,
                    bounds.lry, AREA_BLOCKED);
            FillMap(construction_map, bounds.ulx - area_offset + 1, bounds.uly - area_offset, bounds.lrx,
                    bounds.lry + 1, AREA_BLOCKED);
        }
    }

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        if ((*it).IsActivelyBuilding() && (*it).GetUnitType() != WTRPLTFM && (*it).GetUnitType() != BRIDGE) {
            Rect bounds;

            (*it).GetBounds(&bounds);

            FillMap(construction_map, bounds.ulx - area_offset, bounds.uly - area_offset + 1, bounds.lrx + 1,
                    bounds.lry, AREA_BLOCKED);
            FillMap(construction_map, bounds.ulx - area_offset + 1, bounds.uly - area_offset, bounds.lrx,
                    bounds.lry + 1, AREA_BLOCKED);
        }
    }
}

/* Marks the cells where the team can make the type: those that its builders get to, for a task with a builder those
 * that this one gets to, and where the type needs a water platform, only if the builders of the platforms get there
 * too.
 */
void TaskManageBuildings::FindBuilderCells(std::vector<uint8_t>& cells, ResourceID unit_type,
                                           TaskCreateBuilding* task) {
    const ResourceID builder_type = Builder_GetBuilderType(m_team, unit_type);
    const ResourceID platform_builder_type = Builder_GetBuilderType(m_team, WTRPLTFM);
    const uint8_t land_type = ResourceManager_GetUnit(unit_type).GetLandType();
    const int32_t map_width = ResourceManager_MapSize.x;

    cells.assign(map_width * ResourceManager_MapSize.y, 1);

    if (builder_type != INVALID_ID) {
        AiPlayer_Teams[m_team]
            .GetReachMap(builder_type)
            .ClearUnreachedCells(cells, task ? task->GetBuilder() : nullptr);
    }

    if (platform_builder_type != INVALID_ID && platform_builder_type != builder_type) {
        const ReachMap& reach_map = AiPlayer_Teams[m_team].GetReachMap(platform_builder_type);

        for (int32_t cell = 0; cell < map_width * ResourceManager_MapSize.y; ++cell) {
            const Point site(cell % map_width, cell / map_width);

            if (cells[cell] && !reach_map.IsReached(site) &&
                !(land_type & Access_GetModifiedSurfaceType(site.x, site.y))) {
                cells[cell] = 0;
            }
        }
    }
}

/* The cells that the builder of the task does not get to are no site for it, but stay a way out of the buildings beside
 * them.
 */
void TaskManageBuildings::MarkUnreachedSites(uint16_t** construction_map, TaskCreateBuilding* task,
                                             ResourceID unit_type) {
    if (task && task->GetBuilder()) {
        std::vector<uint8_t> builder_cells;

        FindBuilderCells(builder_cells, unit_type, task);

        for (int32_t x = 0; x < ResourceManager_MapSize.x; ++x) {
            for (int32_t y = 0; y < ResourceManager_MapSize.y; ++y) {
                if (!builder_cells[y * ResourceManager_MapSize.x + x] && construction_map[x][y] < AREA_OBSTRUCTED) {
                    construction_map[x][y] = AREA_OBSTRUCTED;
                }
            }
        }
    }
}

void TaskManageBuildings::ClearBuildingAreas(uint16_t** construction_map, ResourceID unit_type) {
    AILOG(log, "Clear building areas.");

    std::vector<uint8_t> builder_cells;

    FindBuilderCells(builder_cells, unit_type, nullptr);

    // a cell that no builder gets to is no site and no way out, like a dangerous one
    for (int32_t x = 0; x < ResourceManager_MapSize.x; ++x) {
        for (int32_t y = 0; y < ResourceManager_MapSize.y; ++y) {
            if (!builder_cells[y * ResourceManager_MapSize.x + x]) {
                construction_map[x][y] = AREA_DANGERZONE;
            }
        }
    }

    int16_t** damage_potential_map =
        AiPlayer_Teams[m_team].GetDamagePotentialMap(ENGINEER, CAUTION_LEVEL_AVOID_ALL_DAMAGE);

    if (damage_potential_map) {
        for (int32_t x = 0; x < ResourceManager_MapSize.x; ++x) {
            for (int32_t y = 0; y < ResourceManager_MapSize.y; ++y) {
                if (damage_potential_map[x][y] > 0) {
                    construction_map[x][y] = AREA_DANGERZONE;
                }
            }
        }
    }

    {
        const bool has_minelayers =
            TaskManageBuildings_IsUnitAvailable(m_team, &UnitsManager_MobileLandSeaUnits, MINELAYR);
        const bool has_sea_minelayers =
            TaskManageBuildings_IsUnitAvailable(m_team, &UnitsManager_MobileLandSeaUnits, SEAMNLYR);

        // a mine of the team that no minelayer can lift now is an obstacle
        for (auto it = UnitsManager_GroundCoverUnits.Begin(), it_end = UnitsManager_GroundCoverUnits.End();
             it != it_end; ++it) {
            if ((*it).team == m_team && ((*it).GetUnitType() == LANDMINE || (*it).GetUnitType() == SEAMINE)) {
                const bool has_layers = (*it).GetUnitType() == LANDMINE ? has_minelayers : has_sea_minelayers;

                if (!has_layers || AiPlayer_Teams[m_team].IsClearingBlocked(Point((*it).grid_x, (*it).grid_y))) {
                    construction_map[(*it).grid_x][(*it).grid_y] = AREA_OBSTRUCTED;
                }
            }
        }
    }

    {
        const bool has_bulldozers =
            TaskManageBuildings_IsUnitAvailable(m_team, &UnitsManager_MobileLandSeaUnits, BULLDOZR);
        SmartPointer<UnitInfo> bulldozer(new (std::nothrow) UnitInfo(BULLDOZR, m_team, UnitInfo::NO_ID));

        // rubble that no bulldozer of the team can clear now is an obstacle, judged anew at every search
        for (auto it = UnitsManager_GroundCoverUnits.Begin(), it_end = UnitsManager_GroundCoverUnits.End();
             it != it_end; ++it) {
            if (((*it).GetUnitType() == LRGRUBLE || (*it).GetUnitType() == SMLRUBLE) &&
                (!has_bulldozers || !TaskRemoveRubble::IsClearable(*bulldozer, *it))) {
                Rect bounds;

                (*it).GetBounds(&bounds);

                FillMap(construction_map, bounds.ulx, bounds.uly, bounds.lrx, bounds.lry, AREA_OBSTRUCTED);
            }
        }
    }

    SmartList<UnitInfo>* const lists[] = {&UnitsManager_StationaryUnits, &UnitsManager_GroundCoverUnits};

    /* The team's buildings are built in. Any other unit the team knows that keeps builders off its cell, such as a
     * landing pad, is no site and no way out of a finished building, so the side counts of the sites must not take
     * it. Another team's connectors and raised bridges, which builders pass, are no site only.
     */
    for (SmartList<UnitInfo>* const list : lists) {
        for (auto it = list->Begin(), it_end = list->End(); it != it_end; ++it) {
            const bool is_own = (*it).team == m_team;
            Rect bounds;

            (*it).GetBounds(&bounds);

            if (is_own && list == &UnitsManager_StationaryUnits) {
                if ((*it).GetUnitType() != CNCT_4W) {
                    FillMap(construction_map, bounds.ulx, bounds.uly, bounds.lrx, bounds.lry, AREA_BUILT_IN);
                }

            } else if (is_own || (*it).IsVisibleToTeam(m_team) || (*it).IsDetectedByTeam(m_team)) {
                if (Access_IsBlockingStationaryUnit(*it, m_team)) {
                    FillMap(construction_map, bounds.ulx, bounds.uly, bounds.lrx, bounds.lry, AREA_DANGERZONE);

                } else if (!is_own && list == &UnitsManager_StationaryUnits) {
                    FillMap(construction_map, bounds.ulx, bounds.uly, bounds.lrx, bounds.lry, AREA_OBSTRUCTED);
                }
            }
        }
    }
}

void TaskManageBuildings::ClearPathways(uint16_t** construction_map, Rect bounds, int32_t unit_size) {
    Point location(bounds.ulx - 1, bounds.lry);
    Point directions[8];
    int32_t directions_index = 0;
    int32_t range = bounds.lrx - bounds.ulx;

    for (int32_t direction = 0; direction < 8; direction += 2) {
        for (int32_t i = 0; i < range; ++i) {
            location += DIRECTION_OFFSETS[direction];

            if (location.x >= 0 && location.x < ResourceManager_MapSize.x && location.y >= 0 &&
                location.y < ResourceManager_MapSize.y) {
                if (construction_map[location.x][location.y] < AREA_DANGERZONE) {
                    directions[directions_index] = location;
                    ++directions_index;
                }
            }
        }

        location += DIRECTION_OFFSETS[direction];
    }

    if (directions_index == 1) {
        construction_map[directions[0].x][directions[0].y] = AREA_PATHWAY;

    } else if (directions_index == 2 && unit_size == 2 &&
               (directions[0].x == directions[1].x || directions[0].y == directions[1].y)) {
        construction_map[directions[0].x][directions[0].y] = AREA_PATHWAY;
        construction_map[directions[1].x][directions[1].y] = AREA_PATHWAY;
    }
}

void TaskManageBuildings::ClearPlannedBuildings(uint16_t** construction_map, TaskCreateBuilding* task,
                                                ResourceID unit_type, uint16_t task_priority) {
    AILOG(log, "Clear planned buildings.");

    int32_t unit_size = ResourceManager_GetUnit(unit_type).GetFlags() & BUILDING ? 2 : 1;

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        if (it->Get() != task && (*it).GetUnitType() != CNCT_4W && (*it).GetUnitType() != WTRPLTFM &&
            (*it).HasCommittedToSite()) {
            Rect bounds;

            (*it).GetBounds(&bounds);

            if ((*it).GetUnitType() == BRIDGE) {
                if ((*it).IsActivelyBuilding()) {
                    construction_map[bounds.ulx][bounds.uly] = AREA_OBSTRUCTED;
                }

            } else {
                FillMap(construction_map, bounds.ulx, bounds.uly, bounds.lrx, bounds.lry, AREA_BUILT_IN);
            }
        }
    }

    bool is_water = ResourceManager_GetUnit(unit_type).GetLandType() == SURFACE_TYPE_WATER;
    const bool needs_land_access = TaskManageBuildings_NeedsLandAccess(unit_type, task_priority);

    auto world = ResourceManager_GetActiveWorld();

    for (int32_t x = 0; x < ResourceManager_MapSize.x; ++x) {
        for (int32_t y = 0; y < ResourceManager_MapSize.y; ++y) {
            int32_t surface_type = world->GetSurfaceType(x, y);
            int32_t marker_type;

            switch (surface_type) {
                case SURFACE_TYPE_WATER: {
                    marker_type = construction_map[x][y];

                    switch (marker_type) {
                        case AREA_BLOCKED: {
                            construction_map[x][y] = AREA_WATER_BLOCKED;
                        } break;

                        case AREA_RESERVED: {
                            construction_map[x][y] = AREA_WATER_RESERVED;
                        } break;

                        default: {
                            if (needs_land_access) {
                                construction_map[x][y] = AREA_BUILT_IN;
                            }
                        } break;
                    }

                } break;

                case SURFACE_TYPE_COAST: {
                    if (is_water) {
                        construction_map[x][y] = AREA_AIRZONE;

                    } else if (construction_map[x][y] < AREA_FREE) {
                        construction_map[x][y] = AREA_WATER_RESERVED;
                    }
                } break;

                case SURFACE_TYPE_AIR: {
                    construction_map[x][y] = AREA_AIRZONE;
                } break;

                case SURFACE_TYPE_LAND: {
                    if (is_water) {
                        construction_map[x][y] = AREA_AIRZONE;
                    }
                } break;
            }
        }
    }

    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        if ((*it).GetUnitType() == WTRPLTFM) {
            if (is_water) {
                construction_map[(*it).grid_x][(*it).grid_y] = AREA_BUILT_IN;

            } else {
                int32_t marker_type = construction_map[(*it).grid_x][(*it).grid_y];

                switch (marker_type) {
                    case AREA_WATER_BLOCKED: {
                        construction_map[(*it).grid_x][(*it).grid_y] = AREA_BLOCKED;
                    } break;

                    case AREA_WATER_RESERVED: {
                        construction_map[(*it).grid_x][(*it).grid_y] = AREA_RESERVED;
                    } break;
                }
            }
        }
    }

    /* No building but a connector stands on a bridge, so every bridge the team knows is no site, lowered or raised. */
    SmartList<UnitInfo>* const lists[] = {&UnitsManager_GroundCoverUnits, &UnitsManager_StationaryUnits};

    for (SmartList<UnitInfo>* const list : lists) {
        for (auto it = list->Begin(), it_end = list->End(); it != it_end; ++it) {
            if ((*it).GetUnitType() == BRIDGE && ((*it).team == m_team || (*it).IsDetectedByTeam(m_team))) {
                construction_map[(*it).grid_x][(*it).grid_y] = AREA_OBSTRUCTED;
            }
        }
    }

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        if (it->Get() != task && (*it).GetUnitType() != CNCT_4W && (*it).GetUnitType() != BRIDGE &&
            (*it).GetUnitType() != WTRPLTFM && (*it).HasCommittedToSite()) {
            Rect bounds;

            (*it).GetBounds(&bounds);

            ClearPathways(construction_map, bounds, unit_size);
        }
    }
}

/* The surfaces that each cell offers the team's land and sea units by what the team knows: the terrain's, land on a
 * water platform, land and water under a bridge, and none under a building, a build site or a mine of another team
 * that the team has detected. With the plans, the planned water platforms and buildings other than the task's count
 * too.
 */
void TaskManageBuildings::FindWaySurfaces(std::vector<uint8_t>& surfaces, TaskCreateBuilding* task, bool with_plans) {
    const World* world = ResourceManager_GetActiveWorld();
    const int32_t map_width = ResourceManager_MapSize.x;
    SmartList<UnitInfo>* const lists[] = {&UnitsManager_StationaryUnits, &UnitsManager_GroundCoverUnits};

    surfaces.resize(map_width * ResourceManager_MapSize.y);

    for (int32_t x = 0; x < map_width; ++x) {
        for (int32_t y = 0; y < ResourceManager_MapSize.y; ++y) {
            surfaces[y * map_width + x] = world->GetSurfaceType(x, y);
        }
    }

    for (auto it = UnitsManager_GroundCoverUnits.Begin(), it_end = UnitsManager_GroundCoverUnits.End(); it != it_end;
         ++it) {
        if ((*it).team == m_team || (*it).IsVisibleToTeam(m_team) || (*it).IsDetectedByTeam(m_team)) {
            if ((*it).GetUnitType() == BRIDGE) {
                surfaces[(*it).grid_y * map_width + (*it).grid_x] = SURFACE_TYPE_LAND | SURFACE_TYPE_WATER;

            } else if ((*it).GetUnitType() == WTRPLTFM) {
                surfaces[(*it).grid_y * map_width + (*it).grid_x] = SURFACE_TYPE_LAND;
            }
        }
    }

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end && with_plans; ++it) {
        if (it->Get() != task && (*it).GetUnitType() == WTRPLTFM) {
            Rect bounds;

            (*it).GetBounds(&bounds);

            TaskManageBuildings_MarkCells(surfaces, bounds, SURFACE_TYPE_LAND);
        }
    }

    for (SmartList<UnitInfo>* const list : lists) {
        for (auto it = list->Begin(), it_end = list->End(); it != it_end; ++it) {
            if (((*it).team == m_team || (*it).IsVisibleToTeam(m_team) || (*it).IsDetectedByTeam(m_team)) &&
                Access_IsBlockingStationaryUnit(*it, m_team)) {
                Rect bounds;

                (*it).GetBounds(&bounds);

                TaskManageBuildings_MarkCells(surfaces, bounds, SURFACE_TYPE_NONE);
            }
        }
    }

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end && with_plans; ++it) {
        const ResourceID unit_type = (*it).GetUnitType();

        if (it->Get() != task && unit_type != CNCT_4W && unit_type != BRIDGE && unit_type != WTRPLTFM) {
            Rect bounds;

            (*it).GetBounds(&bounds);

            TaskManageBuildings_MarkCells(surfaces, bounds, SURFACE_TYPE_NONE);
        }
    }
}

/* Plans the ways out of the team's factories and repair shops, built or planned other than the task's: from the ring
 * cell nearest to an open cell the shortest way there, which no site takes. A building of the unit type keeps its own
 * way out if it is one of them; the map then holds the steps on its surfaces, and the seas where its units cannot pass
 * land.
 */
void TaskManageBuildings::FindWays(WayMap& way_map, ResourceID unit_type, TaskCreateBuilding* task) {
    const int32_t map_width = ResourceManager_MapSize.x;
    std::vector<int16_t> type_surfaces(UNIT_END, -1);
    std::vector<ResourceID> buildings;
    std::vector<Rect> building_bounds;
    std::vector<uint8_t> surfaces;
    std::vector<uint8_t> way_classes;

    AILOG(log, "Find ways out.");

    FindWaySurfaces(surfaces, task, true);

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if ((*it).team == m_team) {
            Rect bounds;

            (*it).GetBounds(&bounds);

            buildings.push_back((*it).GetUnitType());
            building_bounds.push_back(bounds);
        }
    }

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        if (it->Get() != task) {
            Rect bounds;

            (*it).GetBounds(&bounds);

            buildings.push_back((*it).GetUnitType());
            building_bounds.push_back(bounds);
        }
    }

    buildings.push_back(unit_type);

    for (const ResourceID building : buildings) {
        if (type_surfaces[building] < 0) {
            const uint8_t way_class = TaskManageBuildings_GetWaySurfaces(m_team, building);

            type_surfaces[building] = way_class;

            if (way_class != SURFACE_TYPE_NONE &&
                std::find(way_classes.begin(), way_classes.end(), way_class) == way_classes.end()) {
                way_classes.push_back(way_class);
            }
        }
    }

    buildings.pop_back();

    way_map.ways.assign(map_width * ResourceManager_MapSize.y, 0);
    way_map.surfaces = static_cast<uint8_t>(type_surfaces[unit_type]);
    way_map.steps.clear();
    way_map.seas.clear();

    for (const uint8_t way_class : way_classes) {
        std::vector<uint16_t> steps;

        TaskManageBuildings_FindOpenSteps(surfaces, way_class, AiPlayer_Teams[m_team].GetOwnBases(), steps);

        for (uint32_t i = 0; i < buildings.size(); ++i) {
            if (type_surfaces[buildings[i]] == way_class &&
                !TaskManageBuildings_MarkWay(surfaces, way_class, steps, building_bounds[i], way_map.ways)) {
                AILOG_LOG(log, "{} at [{},{}] has no way out.",
                          ResourceManager_GetUnit(buildings[i]).GetSingularName().data(), building_bounds[i].ulx + 1,
                          building_bounds[i].uly + 1);
            }
        }

        if (way_class == way_map.surfaces) {
            way_map.steps = std::move(steps);
        }
    }

    if (way_map.surfaces != SURFACE_TYPE_NONE && !(way_map.surfaces & SURFACE_TYPE_LAND)) {
        TaskManageBuildings_FindSeas(way_map.surfaces, way_map.seas);
    }
}

/* No site takes a cell of a way out, which stays passable ground for the exit checks.
 */
void TaskManageBuildings::MarkWays(uint16_t** construction_map, const WayMap& way_map) {
    for (int32_t x = 0; x < ResourceManager_MapSize.x; ++x) {
        for (int32_t y = 0; y < ResourceManager_MapSize.y; ++y) {
            if (way_map.ways[y * ResourceManager_MapSize.x + x] && construction_map[x][y] < AREA_PATHWAY) {
                construction_map[x][y] = AREA_PATHWAY;
            }
        }
    }
}

/* Whether the building of the way map, of the size at the site, keeps a way out: a ring cell, by a sea if asked, from
 * which the steps lead to an open cell without passing the site.
 */
bool TaskManageBuildings::HasWayOut(const WayMap& way_map, Point site, int32_t unit_size, bool needs_sea) {
    const int32_t map_width = ResourceManager_MapSize.x;
    const int32_t map_height = ResourceManager_MapSize.y;
    bool result = false;

    for (int32_t x = std::max(0, site.x - 1); x <= std::min(map_width - 1, site.x + unit_size) && !result; ++x) {
        for (int32_t y = std::max(0, site.y - 1); y <= std::min(map_height - 1, site.y + unit_size) && !result; ++y) {
            int32_t cell = y * map_width + x;

            if ((x < site.x || x >= site.x + unit_size || y < site.y || y >= site.y + unit_size) &&
                way_map.steps[cell] != UINT16_MAX && (!needs_sea || way_map.seas[cell])) {
                while (cell >= 0 && way_map.steps[cell] > 0) {
                    const int32_t cell_x = cell % map_width;
                    const int32_t cell_y = cell / map_width;
                    int32_t next = -1;

                    for (int32_t direction = 0; direction < 8 && next < 0; ++direction) {
                        const int32_t next_x = cell_x + DIRECTION_OFFSETS[direction].x;
                        const int32_t next_y = cell_y + DIRECTION_OFFSETS[direction].y;

                        if (next_x >= 0 && next_x < map_width && next_y >= 0 && next_y < map_height &&
                            (next_x < site.x || next_x >= site.x + unit_size || next_y < site.y ||
                             next_y >= site.y + unit_size) &&
                            way_map.steps[next_y * map_width + next_x] == way_map.steps[cell] - 1) {
                            next = next_y * map_width + next_x;
                        }
                    }

                    cell = next;
                }

                result = cell >= 0;
            }
        }
    }

    return result;
}

/* The team's repair shops, built or planned, other than the task's own. A planned shop counts before its builder sets
 * out, as a ring could not be cleared once a building stands in it. Landing pads are stationary units like the other
 * shops.
 */
void TaskManageBuildings::FindShops(std::vector<Shop>& shops, TaskCreateBuilding* task) {
    shops.clear();

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if ((*it).team == m_team && TaskManageBuildings_IsRepairShop((*it).GetUnitType())) {
            Shop shop;

            shop.unit_type = (*it).GetUnitType();
            (*it).GetBounds(&shop.bounds);

            shops.push_back(shop);
        }
    }

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        if (it->Get() != task && TaskManageBuildings_IsRepairShop((*it).GetUnitType())) {
            Shop shop;

            shop.unit_type = (*it).GetUnitType();
            (*it).GetBounds(&shop.bounds);

            shops.push_back(shop);
        }
    }
}

/* A shop's ring is no site for another building, but stays passable ground for the exit and pathway checks.
 */
void TaskManageBuildings::MarkShopRings(uint16_t** construction_map, TaskCreateBuilding* task) {
    std::vector<Shop> shops;

    FindShops(shops, task);

    for (const Shop& shop : shops) {
        const Rect ring = TaskManageBuildings_GetShopRing(shop.bounds);

        for (int32_t x = ring.ulx; x < ring.lrx; ++x) {
            for (int32_t y = ring.uly; y < ring.lry; ++y) {
                if (construction_map[x][y] < AREA_OBSTRUCTED) {
                    construction_map[x][y] = AREA_OBSTRUCTED;
                }
            }
        }
    }
}

/* The buildings a new repair shop's ring may not hold: the team's own, built or planned, and those of other teams it
 * sees or has detected.
 */
void TaskManageBuildings::FindShopObstacles(ShopSite& shop_site, TaskCreateBuilding* task) {
    shop_site.buildings.assign(ResourceManager_MapSize.x * ResourceManager_MapSize.y, 0);

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if ((*it).GetUnitType() != CNCT_4W &&
            ((*it).team == m_team || (*it).IsVisibleToTeam(m_team) || (*it).IsDetectedByTeam(m_team))) {
            Rect bounds;

            (*it).GetBounds(&bounds);

            TaskManageBuildings_MarkCells(shop_site.buildings, bounds);
        }
    }

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        const ResourceID unit_type = (*it).GetUnitType();

        if (it->Get() != task && unit_type != CNCT_4W &&
            !(ResourceManager_GetUnit(unit_type).GetFlags() & GROUND_COVER)) {
            Rect bounds;

            (*it).GetBounds(&bounds);

            TaskManageBuildings_MarkCells(shop_site.buildings, bounds);
        }
    }
}

/* The shop's cells and its ring hold none of the buildings.
 */
bool TaskManageBuildings::IsShopRingFree(const ShopSite& shop_site, Point site, int32_t unit_size) {
    Rect bounds;

    rect_init(&bounds, site.x, site.y, site.x + unit_size, site.y + unit_size);

    const Rect ring = TaskManageBuildings_GetShopRing(bounds);

    for (int32_t x = ring.ulx; x < ring.lrx; ++x) {
        for (int32_t y = ring.uly; y < ring.lry; ++y) {
            if (shop_site.buildings[y * ResourceManager_MapSize.x + x]) {
                return false;
            }
        }
    }

    return true;
}

/* The radius of the own base circle that holds the site, the one with the nearest center if several do, or of the
 * circle with the nearest center if none does; at least TaskManageBuildings_ShopSpacing. Distances are taken in doubled
 * cell coordinates, in which the centers of 1x1 and 2x2 footprints are whole numbers.
 */
int32_t TaskManageBuildings::GetShopSpacing(Point site, int32_t unit_size) {
    const int64_t center_x = 2 * site.x + unit_size;
    const int64_t center_y = 2 * site.y + unit_size;
    int64_t minimum_distance = INT64_MAX;
    bool is_inside = false;
    int32_t result = TaskManageBuildings_ShopSpacing;

    for (const BaseCircle& base : AiPlayer_Teams[m_team].GetOwnBases()) {
        const int64_t dx = 2 * base.center.x + 1 - center_x;
        const int64_t dy = 2 * base.center.y + 1 - center_y;
        const int64_t distance = dx * dx + dy * dy;
        const bool is_base_inside = distance <= 4 * static_cast<int64_t>(base.radius) * base.radius;

        if ((is_base_inside && !is_inside) || (is_base_inside == is_inside && distance < minimum_distance)) {
            minimum_distance = distance;
            is_inside = is_base_inside;
            result = std::max(TaskManageBuildings_ShopSpacing, base.radius);
        }
    }

    return result;
}

/* The shop's center keeps its spacing from the center of every built or planned shop of its type.
 */
bool TaskManageBuildings::IsShopSpaced(const ShopSite& shop_site, Point site, int32_t unit_size) {
    const int64_t spacing = GetShopSpacing(site, unit_size);
    const int64_t center_x = 2 * site.x + unit_size;
    const int64_t center_y = 2 * site.y + unit_size;

    for (const Rect& shop : shop_site.same_type) {
        const int64_t dx = shop.ulx + shop.lrx - center_x;
        const int64_t dy = shop.uly + shop.lry - center_y;

        if (dx * dx + dy * dy < 4 * spacing * spacing) {
            return false;
        }
    }

    return true;
}

/* The enemy base circle whose edge lies nearest to the site, -1 while the team knows no enemy base.
 */
int32_t TaskManageBuildings::FindFrontBase(Point site) {
    const std::vector<BaseCircle>& bases = AiPlayer_Teams[m_team].GetEnemyBases();
    int32_t minimum_distance = INT32_MAX;
    int32_t result = -1;

    for (uint32_t i = 0; i < bases.size(); ++i) {
        const int32_t distance = TaskManageBuildings_GetEdgeDistance(site, bases[i]);

        if (distance < minimum_distance) {
            minimum_distance = distance;
            result = static_cast<int32_t>(i);
        }
    }

    return result;
}

/* A repair shop that faces an enemy base stays inside an own base circle or within the margin beyond its edge. Without
 * an enemy base or an own circle known, every site counts.
 */
bool TaskManageBuildings::IsShopNearBase(Point site) {
    const std::vector<BaseCircle>& own_bases = AiPlayer_Teams[m_team].GetOwnBases();
    bool result = AiPlayer_Teams[m_team].GetEnemyBases().empty() || own_bases.empty();

    for (uint32_t i = 0; i < own_bases.size() && !result; ++i) {
        const int32_t distance_x = site.x - own_bases[i].center.x;
        const int32_t distance_y = site.y - own_bases[i].center.y;
        const int32_t limit = own_bases[i].radius + TaskManageBuildings_ShopBaseMargin;

        result = distance_x * distance_x + distance_y * distance_y <= limit * limit;
    }

    return result;
}

int32_t TaskManageBuildings_GetFrontDistance(uint16_t team, Point site, const std::vector<Point>& zones) {
    int32_t result = TaskManageBuildings_GetZoneDistance(site, zones);

    for (const BaseCircle& base : AiPlayer_Teams[team].GetEnemyBases()) {
        const int32_t distance = std::max(0, TaskManageBuildings_GetEdgeDistance(site, base));

        if (result < 0 || distance < result) {
            result = distance;
        }
    }

    return result;
}

bool TaskManageBuildings::FillBlockMap(int32_t ul1, int32_t lr1, int32_t ul2, int32_t lr2, int8_t* address_a,
                                       int8_t* address_b) {
    int32_t distance = ul1 - ul2;

    if (ul1 > ul2 && distance > *address_a) {
        *address_a = distance;
    }

    distance = lr2 - lr1;

    if (lr1 < lr2 && distance > *address_b) {
        *address_b = distance;
    }

    return lr1 + *address_b + *address_a - ul1 <= 6;
}

void TaskManageBuildings::ClearBlocks(uint16_t** construction_map, struct Block** block_map, Rect bounds,
                                      int32_t area_marker, int32_t unit_size) {
    Point position;
    bool flag;
    Rect limits;
    Rect limits2;

    limits.ulx = std::max(0, bounds.ulx - unit_size);
    limits.uly = std::max(0, bounds.uly - unit_size);
    limits.lrx = std::min(bounds.lrx + 1, static_cast<int32_t>(ResourceManager_MapSize.x));
    limits.lry = std::min(bounds.lry + 1, static_cast<int32_t>(ResourceManager_MapSize.y));

    for (int32_t x = limits.ulx; x < limits.lrx; ++x) {
        for (int32_t y = limits.uly; y < limits.lry; ++y) {
            if (construction_map[x][y] == AREA_BLOCKED) {
                limits2.ulx = std::max(0, x - 1);
                limits2.uly = std::max(0, y - 1);
                limits2.lrx = std::min(static_cast<int32_t>(ResourceManager_MapSize.x), x + 1 + unit_size);
                limits2.lry = std::min(static_cast<int32_t>(ResourceManager_MapSize.y), y + 1 + unit_size);

                flag = false;

                for (position.x = limits2.ulx; position.x < limits2.lrx; ++position.x) {
                    for (position.y = limits2.uly; position.y < limits2.lry; ++position.y) {
                        if (construction_map[position.x][position.y] == area_marker) {
                            flag = true;
                        }
                    }
                }

                if (flag) {
                    Block* block = &block_map[x][y];

                    if (!FillBlockMap(x, x + unit_size, bounds.ulx, bounds.lrx, &block->d1, &block->d2) ||
                        !FillBlockMap(y, y + unit_size, bounds.uly, bounds.lry, &block->d3, &block->d4)) {
                        construction_map[x][y] = AREA_PATHWAY;
                    }
                }
            }
        }
    }
}

void TaskManageBuildings::LimitBlockSize(uint16_t** construction_map, int32_t unit_size) {
    Point site;
    Block block;
    Block** block_map;
    int32_t marker;

    AILOG(log, "Limit block size.");

    block_map = new (std::nothrow) Block*[ResourceManager_MapSize.x];

    memset(&block, 0, sizeof(block));

    for (site.x = 0; site.x < ResourceManager_MapSize.x; ++site.x) {
        block_map[site.x] = new (std::nothrow) Block[ResourceManager_MapSize.y];

        for (site.y = 0; site.y < ResourceManager_MapSize.y; ++site.y) {
            if (construction_map[site.x][site.y] == AREA_BLOCKED) {
                block_map[site.x][site.y] = block;
            }
        }
    }

    marker = AREA_BLOCKED;

    SiteMarker site_marker(construction_map);

    for (site.x = 0; site.x < ResourceManager_MapSize.x; ++site.x) {
        for (site.y = 0; site.y < ResourceManager_MapSize.y; ++site.y) {
            if (construction_map[site.x][site.y] == AREA_BUILT_IN) {
                ++marker;

                site_marker.Fill(site, marker + 10);
                ClearBlocks(construction_map, block_map, *site_marker.GetBounds(), marker + 10, unit_size);
            }
        }
    }

    for (site.x = 0; site.x < ResourceManager_MapSize.x; ++site.x) {
        delete[] block_map[site.x];
    }

    delete[] block_map;
}

/* The power building that a fuel store on the cells supplies: the nearest in range, of equally near ones the one whose
 * supply lasts the fewest turns, -1 without one.
 */
int32_t TaskManageBuildings::FindFuelUser(const std::vector<FuelUser>& fuel_users, const Rect& store) {
    int32_t best_gap = 2 * FuelStoreRange;
    int32_t best_turns = INT32_MAX;
    int32_t result = -1;

    for (int32_t i = 0; i < static_cast<int32_t>(fuel_users.size()); ++i) {
        const int32_t gap = TaskManageBuildings_GetGap(store, fuel_users[i].bounds);
        const int32_t turns = fuel_users[i].supply / fuel_users[i].usage;

        if (gap < best_gap || (gap == best_gap && turns < best_turns)) {
            best_gap = gap;
            best_turns = turns;
            result = i;
        }
    }

    return result;
}

/* Finds the team's power buildings that burn fuel, with the supply of the team's fuel stores but the task's.
 */
void TaskManageBuildings::FindFuelUsers(std::vector<FuelUser>& fuel_users, TaskCreateBuilding* task) {
    std::vector<FuelStore> stores;
    Rect bounds;

    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        const int32_t usage = Cargo_GetFuelConsumptionRate((*it).GetUnitType());

        (*it).GetBounds(&bounds);

        if (usage > 0) {
            fuel_users.push_back({bounds, usage, 0});
        }

        if (TaskManageBuildings_IsFuelStore((*it).GetUnitType())) {
            stores.push_back({bounds, (*it).GetBaseValues()->GetAttribute(ATTRIB_STORAGE)});
        }
    }

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        if (it->Get() != task && (*it).HasCommittedToSite()) {
            const int32_t usage = Cargo_GetFuelConsumptionRate((*it).GetUnitType());

            (*it).GetBounds(&bounds);

            if (usage > 0) {
                fuel_users.push_back({bounds, usage, 0});
            }

            if (TaskManageBuildings_IsFuelStore((*it).GetUnitType())) {
                stores.push_back(
                    {bounds, UnitsManager_GetCurrentUnitValues(&UnitsManager_TeamInfo[m_team], (*it).GetUnitType())
                                 ->GetAttribute(ATTRIB_STORAGE)});
            }
        }
    }

    for (const FuelStore& store : stores) {
        const int32_t index = FindFuelUser(fuel_users, store.bounds);

        if (index >= 0) {
            fuel_users[index].supply += store.capacity;
        }
    }
}

/* The value of a fuel store's site by the power building that it supplies: the fewer turns the supply of that one lasts
 * and the nearer it stands, the better. A site without one in range is valued by its distance from the building site.
 */
int32_t TaskManageBuildings::EvaluateFuelSite(const std::vector<FuelUser>& fuel_users, Point site,
                                              ResourceID unit_type) {
    const int32_t unit_size = (ResourceManager_GetUnit(unit_type).GetFlags() & BUILDING) ? 2 : 1;
    const Rect bounds{site.x, site.y, site.x + unit_size, site.y + unit_size};
    const int32_t index = FindFuelUser(fuel_users, bounds);
    int32_t turns = FuelTurnsMax;
    int32_t distance;

    if (index >= 0) {
        turns = std::min(turns, fuel_users[index].supply / fuel_users[index].usage);
        distance = TaskManageBuildings_GetGap(bounds, fuel_users[index].bounds);

    } else {
        distance = Access_GetApproximateDistance(site, building_site);
    }

    return -turns * FuelTurnValue - distance;
}

/* The value of a site. A repair shop is drawn toward the nearest enemy base and the kill zones only where the pull is
 * on; without it the shop stays near the building site of the manager. A fuel store is drawn to the power buildings.
 */
int32_t TaskManageBuildings::EvaluateSiteValue(uint16_t** construction_map, Point site, ResourceID unit_type,
                                               const SiteFront& front, const std::vector<FuelUser>& fuel_users,
                                               bool is_pulled) {
    int32_t cargo_total;

    if (unit_type == MININGST) {
        int16_t raw;
        int16_t gold;
        int16_t fuel;

        Survey_GetTotalResourcesInArea(site.x, site.y, 1, &raw, &gold, &fuel, false, m_team);

        cargo_total = raw + gold + fuel;

        if (cargo_demand.raw + raw < 0) {
            cargo_total += (cargo_demand.raw + raw) * 100;
        }

        if (cargo_demand.fuel + fuel < 0) {
            cargo_total += (cargo_demand.fuel + fuel) * 100;
        }

        if (cargo_demand.gold + gold < 0) {
            cargo_total += (cargo_demand.gold + gold) * 100;
        }

    } else {
        const bool is_shop = TaskManageBuildings_IsRepairShop(unit_type);
        const int32_t front_base = (is_shop && is_pulled) ? FindFrontBase(site) : -1;
        int32_t marker;

        if (front_base >= 0) {
            cargo_total =
                -TaskManageBuildings_GetEdgeDistance(site, AiPlayer_Teams[m_team].GetEnemyBases()[front_base]);

        } else if (!fuel_users.empty()) {
            cargo_total = EvaluateFuelSite(fuel_users, site, unit_type);

        } else {
            cargo_total = -Access_GetApproximateDistance(site, building_site);
        }

        if (is_shop) {
            const int32_t zone_distance = is_pulled ? TaskManageBuildings_GetZoneDistance(site, front.zones) : -1;

            if (zone_distance >= 0) {
                cargo_total -= zone_distance;
            }

        } else {
            const int32_t front_distance = TaskManageBuildings_GetFrontDistance(m_team, site, front.zones);

            if (front_distance >= 0) {
                cargo_total += std::min(front_distance, front.limit) / 2;
            }
        }

        cargo_total -= AiPlayer_Teams[m_team].GetKillZones().GetLoss(site, SiteKillZoneRange);

        marker = construction_map[site.x][site.y];

        switch (marker) {
            case AREA_WATER_BLOCKED: {
                cargo_total += -2000;
            } break;

            case AREA_WATER_RESERVED: {
                cargo_total += -3000;
            } break;

            case AREA_RESERVED: {
                cargo_total += -1000;
            } break;
        }
    }

    return cargo_total;
}

bool TaskManageBuildings::IsFavorableMiningSite(Point site) {
    int32_t cargo_total;
    int16_t raw;
    int16_t gold;
    int16_t fuel;
    bool result;

    Survey_GetTotalResourcesInArea(site.x, site.y, 1, &raw, &gold, &fuel, false, m_team);

    if (raw + gold + fuel >= 10) {
        if (cargo_demand.raw < 0 || cargo_demand.gold < 0 || cargo_demand.fuel < 0) {
            cargo_total = -cargo_demand.raw;

            if (cargo_total < -cargo_demand.fuel) {
                cargo_total = -cargo_demand.fuel;
            }

            if (cargo_total < -cargo_demand.gold) {
                cargo_total = -cargo_demand.gold;
            }

            if (cargo_total > 8) {
                cargo_total = 8;
            }

            if (-cargo_demand.raw >= cargo_total && raw >= 8) {
                result = true;

            } else if (-cargo_demand.fuel >= cargo_total && fuel >= 8) {
                result = true;

            } else if (-cargo_demand.gold >= cargo_total && gold > 0) {
                result = true;

            } else {
                result = false;
            }

        } else {
            result = true;
        }

    } else {
        result = false;
    }

    return result;
}

bool TaskManageBuildings::IsViableMiningSite(uint16_t** construction_map, int32_t ulx, int32_t uly, int32_t lrx,
                                             int32_t lry) {
    Point site1;
    Point site2;

    ulx = std::max(1, ulx);
    uly = std::max(1, uly);
    lrx = std::min(lrx, ResourceManager_MapSize.x - 1);
    lry = std::min(lry, ResourceManager_MapSize.y - 1);

    for (site1.x = ulx; site1.x < lrx; ++site1.x) {
        for (site1.y = uly; site1.y < lry; ++site1.y) {
            if (construction_map[site1.x][site1.y] <= AREA_FREE) {
                uint16_t cargo_level = ResourceManager_CargoMap[site1.y * ResourceManager_MapSize.x + site1.x];

                if ((cargo_level & 0x1F) >= 8) {
                    for (site2.x = site1.x - 1; site2.x <= site1.x; ++site2.x) {
                        for (site2.y = site1.y - 1; site2.y <= site1.y; ++site2.y) {
                            if (site2.x > 0 && site2.x < ResourceManager_MapSize.x - 1 && site2.y > 0 &&
                                site2.y < ResourceManager_MapSize.y - 1) {
                                bool is_found = false;

                                for (int32_t x = site2.x; x <= site2.x + 1; ++x) {
                                    for (int32_t y = site2.y; y <= site2.y + 1; ++y) {
                                        if (construction_map[x][y] > AREA_FREE) {
                                            is_found = true;
                                        }
                                    }
                                }

                                if (!is_found) {
                                    return true;
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    return false;
}

bool TaskManageBuildings::IsSafeSite(uint16_t** construction_map, Point site, ResourceID unit_type) {
    Rect site_bounds;
    Rect map_bounds;
    bool result;

    rect_init(&site_bounds, site.x, site.y, site.x + 1, site.y + 1);
    rect_init(&map_bounds, 0, 0, ResourceManager_MapSize.x, ResourceManager_MapSize.y);

    if (unit_type == MININGST && !IsFavorableMiningSite(site)) {
        result = false;

    } else {
        if (ResourceManager_GetUnit(unit_type).GetFlags() & BUILDING) {
            ++site_bounds.lrx;
            ++site_bounds.lry;
        }

        if (site_bounds.lrx <= ResourceManager_MapSize.x && site_bounds.lry <= ResourceManager_MapSize.y) {
            int32_t marker_index = 0;
            int32_t markers[12];
            int32_t marker;

            for (site.x = site_bounds.ulx; site.x < site_bounds.lrx; ++site.x) {
                for (site.y = site_bounds.uly; site.y < site_bounds.lry; ++site.y) {
                    if (construction_map[site.x][site.y] > AREA_FREE) {
                        return false;
                    }
                }
            }

            site.x = site_bounds.ulx - 1;
            site.y = site_bounds.lry;

            for (int32_t direction = 0; direction < 8; direction += 2) {
                for (int32_t range = 0; range < site_bounds.lrx - site_bounds.ulx + 1; ++range) {
                    site += DIRECTION_OFFSETS[direction];

                    if (!Access_IsInsideBounds(&map_bounds, &site)) {
                        return false;
                    }

                    marker = construction_map[site.x][site.y];

                    if (marker == AREA_AIRZONE && unit_type != MININGST) {
                        return false;
                    }

                    if ((!marker_index || markers[marker_index - 1] != marker) &&
                        marker_index < static_cast<int32_t>(std::size(markers))) {
                        markers[marker_index] = marker;
                        ++marker_index;
                    }
                }
            }

            if (marker_index > 1 && markers[0] == markers[marker_index - 1]) {
                --marker_index;
            }

            for (int32_t i = 0; i < marker_index - 1; ++i) {
                if (markers[i] >= 10) {
                    for (int32_t j = i + 1; j < marker_index; ++j) {
                        if (markers[i] == markers[j]) {
                            return false;
                        }
                    }
                }
            }

            int32_t site_count = 0;

            site.x = site_bounds.ulx - 1;
            site.y = site_bounds.lry;

            for (int32_t direction = 0; direction < 8; direction += 2) {
                for (int32_t range = 0; range < site_bounds.lrx - site_bounds.ulx; ++range) {
                    site += DIRECTION_OFFSETS[direction];

                    if (construction_map[site.x][site.y] < AREA_DANGERZONE) {
                        ++site_count;
                    }
                }

                site += DIRECTION_OFFSETS[direction];
            }

            if (site_count > 0) {
                if (unit_type == MININGST ||
                    !IsViableMiningSite(construction_map, site_bounds.ulx - 1, site_bounds.uly - 1, site_bounds.lrx + 1,
                                        site_bounds.lry + 1)) {
                    result = true;

                } else {
                    result = false;
                }

            } else {
                result = false;
            }

        } else {
            result = false;
        }
    }

    return result;
}

/* The rank of a site, SITE_RANK_NONE if it breaks a rule it has to keep. Only a land site of a building that needs
 * land access may break the base margin or the spacing of a repair shop, as it still ranks above every water site. A
 * building that keeps a way out ranks a site with one higher, and one whose units cannot pass land takes only a site
 * with a way out to a sea.
 */
int32_t TaskManageBuildings::GetSiteRank(uint16_t** construction_map, ResourceID unit_type, Point site,
                                         const ShopSite* shop_site, bool needs_land_access, const WayMap& way_map) {
    const int32_t unit_size = (ResourceManager_GetUnit(unit_type).GetFlags() & BUILDING) ? 2 : 1;
    const bool is_land_site =
        needs_land_access && TaskManageBuildings_IsLandSite(construction_map, unit_type, site, unit_size);
    const bool is_spaced = !shop_site || IsShopSpaced(*shop_site, site, unit_size);
    const bool is_near_base = !shop_site || IsShopNearBase(site);
    int32_t result;

    if (is_land_site) {
        if (is_near_base) {
            result = is_spaced ? SITE_RANK_LAND_BEST : SITE_RANK_LAND_NEAR_BASE;

        } else {
            result = is_spaced ? SITE_RANK_LAND_SPACED : SITE_RANK_LAND;
        }

    } else if (is_spaced && is_near_base) {
        result = SITE_RANK_ANY;

    } else {
        result = SITE_RANK_NONE;
    }

    if (result != SITE_RANK_NONE && way_map.surfaces != SURFACE_TYPE_NONE) {
        const bool needs_sea = !(way_map.surfaces & SURFACE_TYPE_LAND);

        if (HasWayOut(way_map, site, unit_size, needs_sea)) {
            result += SITE_RANK_WAY_OUT;

        } else if (needs_sea) {
            result = SITE_RANK_NONE;
        }
    }

    return result;
}

/* Finds the best site on the site map: the highest rank first, the highest value within a rank. A repair shop that
 * needs land access is drawn toward the front on land only.
 */
bool TaskManageBuildings::EvaluateSite(uint16_t** construction_map, ResourceID unit_type, TaskCreateBuilding* task,
                                       Point& site, const ShopSite* shop_site, bool needs_land_access,
                                       const WayMap& way_map) {
    const int32_t unit_size = (ResourceManager_GetUnit(unit_type).GetFlags() & BUILDING) ? 2 : 1;
    Point position;
    SiteFront front;
    std::vector<FuelUser> fuel_users;
    int32_t site_value;
    int32_t best_site_value{INT32_MIN};
    int32_t best_site_rank{SITE_RANK_NONE};
    bool is_site_found = false;
    bool result;

    AILOG(log, "Find site / site map.");

    front.zones = AiPlayer_Teams[m_team].GetKillZones().GetZones();
    front.limit = Builder_GetBuildableUnits(m_team, unit_type).empty() ? INT32_MAX : 2 * SiteFrontRange;

    if (TaskManageBuildings_IsFuelStore(unit_type)) {
        FindFuelUsers(fuel_users, task);
    }

    for (position.x = 0; position.x < ResourceManager_MapSize.x; ++position.x) {
        for (position.y = 0; position.y < ResourceManager_MapSize.y; ++position.y) {
            if (construction_map[position.x][position.y] < AREA_FREE) {
                const int32_t site_rank =
                    GetSiteRank(construction_map, unit_type, position, shop_site, needs_land_access, way_map);

                if (site_rank >= best_site_rank && site_rank != SITE_RANK_NONE) {
                    site_value =
                        EvaluateSiteValue(construction_map, position, unit_type, front, fuel_users,
                                          !needs_land_access || site_rank % SITE_RANK_WAY_OUT >= SITE_RANK_LAND);

                    if ((!is_site_found || site_rank > best_site_rank || site_value > best_site_value) &&
                        IsSafeSite(construction_map, position, unit_type) &&
                        (!shop_site || IsShopRingFree(*shop_site, position, unit_size))) {
                        site = position;
                        best_site_value = site_value;
                        best_site_rank = site_rank;
                        is_site_found = true;
                    }
                }
            }
        }
    }

    if (is_site_found && needs_land_access) {
        static const char* const rank_names[] = {"water", "land outside the base margin and below its spacing",
                                                 "land outside the base margin", "land below its spacing", "land"};

        AILOG_LOG(log, "{} site [{},{}] is on {}.", ResourceManager_GetUnit(unit_type).GetSingularName().data(),
                  site.x + 1, site.y + 1, rank_names[best_site_rank % SITE_RANK_WAY_OUT]);
    }

    if (is_site_found && way_map.surfaces != SURFACE_TYPE_NONE) {
        AILOG_LOG(log, "{} site [{},{}] has {} way out.", ResourceManager_GetUnit(unit_type).GetSingularName().data(),
                  site.x + 1, site.y + 1, (best_site_rank >= SITE_RANK_WAY_OUT) ? "a" : "no");
    }

    if (is_site_found) {
        Rect bounds;

        rect_init(&bounds, site.x, site.y, site.x + 1, site.y + 1);

        if (ResourceManager_GetUnit(unit_type).GetFlags() & BUILDING) {
            ++bounds.lrx;
            ++bounds.lry;
        }

#if !defined(NDEBUG)
        const int32_t index = FindFuelUser(fuel_users, bounds);

        if (index >= 0) {
            const FuelUser& fuel_user = fuel_users[index];

            AILOG_LOG(log, "{} site [{},{}] supplies the power building at [{},{}], whose stores last {} turns.",
                      ResourceManager_GetUnit(unit_type).GetSingularName().data(), site.x + 1, site.y + 1,
                      fuel_user.bounds.ulx + 1, fuel_user.bounds.uly + 1, fuel_user.supply / fuel_user.usage);
        }
#endif /* !defined(NDEBUG) */

        for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
            if ((*it).GetUnitType() == BRIDGE && !(*it).IsActivelyBuilding()) {
                Point point = (*it).DeterminePosition();

                if (Access_IsInsideBounds(&bounds, &point)) {
                    (*it).RemoveSelf();
                }
            }
        }

        result = true;

    } else {
        result = false;
    }

    return result;
}

bool TaskManageBuildings::FindSite(ResourceID unit_type, TaskCreateBuilding* task, Point& site,
                                   uint16_t task_priority) {
    uint16_t** construction_map = CreateMap();
    int32_t unit_size = (ResourceManager_GetUnit(unit_type).GetFlags() & BUILDING) ? 2 : 1;
    bool result;

    AILOG(log, "Find Site.");

    if (unit_type == MININGST) {
        MarkMiningAreas(construction_map);

    } else {
        int32_t area_expanse;

        if (unit_type == SHIPYARD || unit_type == DEPOT || unit_type == HANGAR || unit_type == DOCK ||
            unit_type == BARRACKS) {
            area_expanse = 10;

        } else {
            area_expanse = 4;
        }

        MarkBuildingAreas(construction_map, area_expanse, unit_size);
    }

    WayMap way_map;

    ClearBuildingAreas(construction_map, unit_type);
    ClearPlannedBuildings(construction_map, task, unit_type, task_priority);
    MarkShopRings(construction_map, task);
    FindWays(way_map, unit_type, task);
    MarkWays(construction_map, way_map);
    LimitBlockSize(construction_map, unit_size);
    MarkUnreachedSites(construction_map, task, unit_type);

    if (TaskManageBuildings_IsRepairShop(unit_type)) {
        ShopSite shop_site;
        std::vector<Shop> shops;

        FindShopObstacles(shop_site, task);
        FindShops(shops, task);

        for (const Shop& shop : shops) {
            if (shop.unit_type == unit_type) {
                shop_site.same_type.push_back(shop.bounds);
            }
        }

        result = EvaluateSite(construction_map, unit_type, task, site, &shop_site,
                              TaskManageBuildings_NeedsLandAccess(unit_type, task_priority), way_map);

        if (result) {
            AILOG_LOG(log, "{} site [{},{}] keeps {} cells from {} shops of its type.",
                      ResourceManager_GetUnit(unit_type).GetSingularName().data(), site.x + 1, site.y + 1,
                      GetShopSpacing(site, unit_size), shop_site.same_type.size());

#if !defined(NDEBUG)
            const int32_t front_base = FindFrontBase(site);

            if (front_base >= 0) {
                const BaseCircle& base = AiPlayer_Teams[m_team].GetEnemyBases()[front_base];

                AILOG_LOG(
                    log, "{} site [{},{}] faces the enemy base of team {} at [{},{}], about {} cells from its edge.",
                    ResourceManager_GetUnit(unit_type).GetSingularName().data(), site.x + 1, site.y + 1, base.team,
                    base.center.x + 1, base.center.y + 1, TaskManageBuildings_GetEdgeDistance(site, base) / 2);
            }

            const std::vector<Point> zones = AiPlayer_Teams[m_team].GetKillZones().GetZones();

            if (!zones.empty()) {
                AILOG_LOG(log, "{} site [{},{}] lies about {} cells from the nearest of {} kill zones.",
                          ResourceManager_GetUnit(unit_type).GetSingularName().data(), site.x + 1, site.y + 1,
                          TaskManageBuildings_GetZoneDistance(site, zones) / 2, zones.size());
            }
#endif /* !defined(NDEBUG) */
        }

    } else {
        result = EvaluateSite(construction_map, unit_type, task, site, nullptr,
                              TaskManageBuildings_NeedsLandAccess(unit_type, task_priority), way_map);

#if !defined(NDEBUG)
        if (result && unit_type != MININGST) {
            const std::vector<Point> zones = AiPlayer_Teams[m_team].GetKillZones().GetZones();
            const int32_t front_distance = TaskManageBuildings_GetFrontDistance(m_team, site, zones);

            if (front_distance >= 0) {
                AILOG_LOG(log,
                          "{} site [{},{}] lies about {} cells from the front of {} kill zones and {} enemy bases.",
                          ResourceManager_GetUnit(unit_type).GetSingularName().data(), site.x + 1, site.y + 1,
                          front_distance / 2, zones.size(), AiPlayer_Teams[m_team].GetEnemyBases().size());
            }
        }
#endif /* !defined(NDEBUG) */
    }

    DeleteMap(construction_map);

    return result;
}

int32_t TaskManageBuildings::GetUnitCount(ResourceID unit_type, uint16_t task_priority) {
    int32_t unit_count = 0;

    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        if ((*it).GetUnitType() == unit_type) {
            ++unit_count;
        }
    }

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        if ((*it).GetUnitType() == unit_type &&
            ((*it).IsActivelyBuilding() || (*it).ComparePriority(task_priority) <= 0)) {
            ++unit_count;
        }
    }

    return unit_count;
}

bool TaskManageBuildings::IsSupremeTeam(uint16_t team_) {
    int32_t team_points = UnitsManager_TeamInfo[team_].team_points;
    bool result;

    if (team_points > 0) {
        for (int32_t i = PLAYER_TEAM_RED; i < PLAYER_TEAM_MAX - 1; ++i) {
            if (UnitsManager_TeamInfo[i].team_type != TEAM_TYPE_NONE) {
                if (static_cast<uint32_t>(team_points) <= UnitsManager_TeamInfo[i].team_points) {
                    return false;
                }
            }
        }

        result = true;

    } else {
        result = false;
    }

    return result;
}

int32_t TaskManageBuildings::GetHighestGreenHouseCount(uint16_t team_) {
    int32_t highest_greenhouse_count = 0;
    int32_t greenhouse_counts[PLAYER_TEAM_MAX];

    memset(greenhouse_counts, 0, sizeof(greenhouse_counts));

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if ((*it).GetUnitType() == GREENHSE) {
            ++greenhouse_counts[(*it).team];
        }
    }

    for (auto it = UnitsManager_MobileLandSeaUnits.Begin(), it_end = UnitsManager_MobileLandSeaUnits.End();
         it != it_end; ++it) {
        if ((*it).GetUnitType() == CONSTRCT && (*it).GetOrder() == ORDER_BUILD &&
            (*it).GetOrderState() == ORDER_STATE_BUILD_IN_PROGRESS && (*it).GetConstructedUnitType() == GREENHSE) {
            ++greenhouse_counts[(*it).team];
        }
    }

    for (int32_t i = PLAYER_TEAM_RED; i < PLAYER_TEAM_MAX - 1; ++i) {
        if (i != team_) {
            highest_greenhouse_count = std::max(highest_greenhouse_count, greenhouse_counts[i]);
        }
    }

    return highest_greenhouse_count;
}

bool TaskManageBuildings::CreateBuildings(int32_t building_demand, ResourceID unit_type, uint16_t task_priority) {
    if (Builder_IsBuildable(m_team, unit_type)) {
        building_demand -= GetUnitCount(unit_type, task_priority);

        for (int32_t i = 0; i < building_demand; ++i) {
            if (CreateBuilding(unit_type, this, task_priority)) {
                return true;
            }
        }
    }

    return false;
}

/* The entry of the factory type in the list, a new one if it has none.
 */
TaskManageBuildings::FactoryWork& TaskManageBuildings::GetFactoryWork(std::vector<FactoryWork>& works,
                                                                      ResourceID factory_type) {
    size_t index = 0;

    while (index < works.size() && works[index].factory_type != factory_type) {
        ++index;
    }

    if (index == works.size()) {
        works.push_back({factory_type, 0, 0, 0});
    }

    return works[index];
}

/* Whether more turns of work wait for each factory of the first type.
 */
bool TaskManageBuildings::HasMoreWork(const FactoryWork& work, const FactoryWork& other) {
    const int32_t turns = work.turns * std::max(other.factories, 1);
    const int32_t other_turns = other.turns * std::max(work.factories, 1);

    return turns != other_turns ? turns > other_turns : work.factory_type < other.factory_type;
}

/* Finds the work that waits for each factory type, the most per factory first. An order that several types can start
 * counts for the first of them that the team has, or for its first choice while the team has none.
 */
void TaskManageBuildings::FindFactoryWork(std::vector<FactoryWork>& works) {
    for (auto it = TaskManager.GetTaskList().Begin(), it_end = TaskManager.GetTaskList().End(); it != it_end; ++it) {
        if ((*it).GetTeam() == m_team && (*it).GetType() == TaskType_TaskCreateUnit) {
            TaskCreateUnit* const order = dynamic_cast<TaskCreateUnit*>(it->Get());
            UnitInfo* const factory = order->GetBuilder();

            if (factory) {
                GetFactoryWork(works, factory->GetUnitType()).turns += factory->build_time;

            } else if (order->GetBuilderType() != INVALID_ID && order->IsNeeded()) {
                const std::vector<ResourceID>& factory_types = order->GetFactoryTypes();
                size_t index = 0;

                while (index < factory_types.size() && !TaskManager.HasFactory(m_team, {factory_types[index]})) {
                    ++index;
                }

                FactoryWork& work = GetFactoryWork(works, factory_types[index < factory_types.size() ? index : 0]);

                ++work.orders;
                work.turns += BuildMenu_GetTurnsToBuild(order->GetUnitType(), m_team);
            }
        }
    }

    for (FactoryWork& work : works) {
        work.factories = GetUnitCount(work.factory_type, TASK_PRIORITY_BUILDING_FACTORY);
    }

    std::sort(works.begin(), works.end(), HasMoreWork);
}

/* Ends the projects for further factories that no builder has taken yet and whose type no order waits for any more.
 */
void TaskManageBuildings::DropFactoryProjects(const std::vector<FactoryWork>& works) {
    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        if ((*it).GetParent() == this && (*it).GetPriority() == TASK_PRIORITY_BUILDING_FACTORY &&
            !(*it).IsActivelyBuilding() && !(*it).GetBuilder() &&
            TaskManager.HasFactory(m_team, {(*it).GetUnitType()})) {
            bool is_wanted = false;

            for (const FactoryWork& work : works) {
                is_wanted = is_wanted || (work.factory_type == (*it).GetUnitType() && work.orders > 0);
            }

            if (!is_wanted) {
                AILOG(log, "Manager: no order waits for the {}.", (*it).WriteStatusLog());

                (*it).RemoveSelf();
            }
        }
    }
}

/* Raises a project for a building of the type that ranks below the priority to it. False if there is none.
 */
bool TaskManageBuildings::RaiseProject(ResourceID unit_type, uint16_t task_priority) {
    bool result = false;

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end && !result; ++it) {
        if ((*it).GetUnitType() == unit_type && !(*it).IsActivelyBuilding() &&
            (*it).ComparePriority(task_priority) > 0) {
            AILOG(log, "Manager: {}, priority {:#x} to {:#x}.", (*it).WriteStatusLog(), (*it).GetPriority(),
                  task_priority);

            (*it).Prioritize(task_priority);

            result = true;
        }
    }

    return result;
}

bool TaskManageBuildings::PlansFactories() {
    return GetUnitCount(LIGHTPLT, 0x00) > 0 && GetUnitCount(LANDPLT, 0x00) > 0;
}

/* Plans a further factory of the type that the most work waits for, while this work, shared by the factories of the
 * type, takes longer than a further one takes to build. Without a site for one of that type the next type gets its
 * turn. All factories, standing or coming, use at 1x at most three quarters of the raw materials that the mining
 * stations can yield, and what they lack for a further one goes into the mining needs. No further one is planned while
 * more of them wait for a builder than half the number of builders that the team has.
 */
bool TaskManageBuildings::PlanFactories() {
    std::vector<FactoryWork> works;
    int32_t raw_yield = 0;
    int32_t raw_use = 0;
    int32_t open_projects = 0;
    bool result = false;

    factory_demand = 0;

    FindFactoryWork(works);
    DropFactoryProjects(works);

    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        raw_use += Cargo_GetRawConsumptionRate((*it).GetUnitType(), 1);

        if ((*it).GetUnitType() == MININGST) {
            raw_yield += std::min<int32_t>((*it).raw_mining_max, StationCapacity) * Cargo_GetMiningFactor(m_team) / 4;
        }
    }

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        const int32_t raw_rate = Cargo_GetRawConsumptionRate((*it).GetUnitType(), 1);

        if (raw_rate > 0 &&
            ((*it).IsActivelyBuilding() || (*it).ComparePriority(TASK_PRIORITY_BUILDING_FACTORY) <= 0)) {
            raw_use += raw_rate;

            if (!(*it).GetBuilder()) {
                ++open_projects;
            }
        }
    }

    for (const FactoryWork& work : works) {
        const ResourceID builder_type = AiPlayer_Teams[m_team].GetBuilderType(work.factory_type);
        const int32_t turns_to_build = BuildMenu_GetTurnsToBuild(work.factory_type, m_team);
        const int32_t turns = work.turns / std::max(work.factories, 1);
        const int32_t raw_rate = Cargo_GetRawConsumptionRate(work.factory_type, 1);
        int32_t builders = 0;

        for (auto it = UnitsManager_MobileLandSeaUnits.Begin(), it_end = UnitsManager_MobileLandSeaUnits.End();
             it != it_end; ++it) {
            if ((*it).team == m_team && (*it).GetUnitType() == builder_type) {
                ++builders;
            }
        }

        if (work.orders > 0) {
            AILOG(log,
                  "Manager: {} orders wait for {} {}, {} turns of work each, {} to build one. All use {} of {} raw "
                  "materials, {} projects wait for one of {} builders.",
                  work.orders, work.factories, ResourceManager_GetUnit(work.factory_type).GetPluralName().data(), turns,
                  turns_to_build, raw_use, raw_yield, open_projects, builders);
        }

        if (!result && work.orders > 0 && (work.factories == 0 || turns > turns_to_build) &&
            open_projects <= builders / 2) {
            const int32_t raw_shortage = ((raw_use + raw_rate) * 4 + 2) / 3 - raw_yield;

            if (raw_shortage > 0) {
                factory_demand = std::max(factory_demand, raw_shortage);

            } else {
                result = RaiseProject(work.factory_type, TASK_PRIORITY_BUILDING_FACTORY) ||
                         CreateBuilding(work.factory_type, this, TASK_PRIORITY_BUILDING_FACTORY);
            }
        }
    }

    return result;
}

/* While projects wait for a builder of a type that no factory of the team makes, the factory for it ranks with the
 * first Light Vehicle Plant. Without it the team never gets a further builder of the type.
 */
bool TaskManageBuildings::PlanBuilderFactory() {
    const AiPlayer& player = AiPlayer_Teams[m_team];
    std::vector<ResourceID> factory_types;
    bool result = false;

    if (GetUnitCount(LIGHTPLT, 0x00) > 0) {
        for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
            if (!(*it).GetBuilder() && !(*it).IsActivelyBuilding()) {
                const ResourceID factory_type = player.GetBuilderType(player.GetBuilderType((*it).GetUnitType()));

                if (player.GetBuilderType(factory_type) != INVALID_ID &&
                    std::find(factory_types.begin(), factory_types.end(), factory_type) == factory_types.end()) {
                    factory_types.push_back(factory_type);
                }
            }
        }
    }

    for (size_t i = 0; i < factory_types.size() && !result; ++i) {
        if (GetUnitCount(factory_types[i], 0x00) == 0) {
            result = RaiseProject(factory_types[i], TASK_PRIORITY_BUILDING_LIGHT_PLANT) ||
                     (GetUnitCount(factory_types[i], TASK_PRIORITY_BUILDING_LIGHT_PLANT) == 0 &&
                      CreateBuilding(factory_types[i], this, TASK_PRIORITY_BUILDING_LIGHT_PLANT));
        }
    }

    return result;
}

bool TaskManageBuildings::PlanNextBuildJob() {
    bool result;

    if (units.GetCount()) {
        if (!GetUnitCount(LIGHTPLT, TASK_PRIORITY_BUILDING_LIGHT_PLANT) &&
            CreateBuilding(LIGHTPLT, this, TASK_PRIORITY_BUILDING_LIGHT_PLANT)) {
            result = true;

        } else if (PlanBuilderFactory()) {
            result = true;

        } else if (!GetUnitCount(LANDPLT, TASK_PRIORITY_BUILDING_HEAVY_PLANT) &&
                   CreateBuilding(LANDPLT, this, TASK_PRIORITY_BUILDING_HEAVY_PLANT)) {
            result = true;

        } else {
            int32_t unit_count_lightplant = GetUnitCount(LIGHTPLT, 0x00);
            int32_t unit_count_landplant = GetUnitCount(LANDPLT, 0x00);
            int32_t unit_count_airplant = GetUnitCount(AIRPLT, 0x00);
            int32_t unit_count_shipyard = GetUnitCount(SHIPYARD, 0x00);
            int32_t unit_count_trainhall = GetUnitCount(TRAINHAL, 0x00);
            int32_t total_unit_count = unit_count_lightplant + unit_count_landplant + unit_count_airplant +
                                       unit_count_shipyard + unit_count_trainhall;

            if (PlansFactories() && PlanFactories()) {
                return true;
            }

            if (unit_count_lightplant > 0 && unit_count_landplant > 0) {
                if (!GetUnitCount(AIRPLT, TASK_PRIORITY_BUILDING_HEAVY_PLANT) &&
                    CreateBuilding(AIRPLT, this, TASK_PRIORITY_BUILDING_HEAVY_PLANT)) {
                    return true;
                }

                if (!GetUnitCount(HABITAT, TASK_PRIORITY_BUILDING_HABITAT) &&
                    CreateBuilding(HABITAT, this, TASK_PRIORITY_BUILDING_HABITAT)) {
                    return true;
                }

                if (!GetUnitCount(GREENHSE, TASK_PRIORITY_BUILDING_GREENHOUSE) &&
                    CreateBuilding(GREENHSE, this, TASK_PRIORITY_BUILDING_GREENHOUSE)) {
                    return true;
                }

                if (!GetUnitCount(RESEARCH, TASK_PRIORITY_BUILDING_UPGRADES) &&
                    CreateBuilding(RESEARCH, this, TASK_PRIORITY_BUILDING_UPGRADES)) {
                    return true;
                }

                if (unit_count_airplant > 0) {
                    if (CreateBuildings((AiPlayer_Teams[m_team].GetGreenhouseRatio() * total_unit_count) / 10, GREENHSE,
                                        TASK_PRIORITY_BUILDING_GREENHOUSE)) {
                        return true;
                    }

                    if (CreateBuildings(GetUnitCount(GREENHSE, TASK_PRIORITY_BUILDING_UPGRADES), RESEARCH,
                                        TASK_PRIORITY_BUILDING_UPGRADES)) {
                        return true;
                    }

                    if (IsSupremeTeam(m_team) && CreateBuildings(GetHighestGreenHouseCount(m_team) + 1, GREENHSE,
                                                                 TASK_PRIORITY_BUILDING_GREENHOUSE)) {
                        return true;
                    }
                }
            }

            total_unit_count /= 3;

            switch (AiPlayer_Teams[m_team].GetStrategy()) {
                case AI_STRATEGY_DEFENSIVE: {
                    if (CreateBuildings(total_unit_count, LIGHTPLT, TASK_PRIORITY_BUILDING_EXPANSION)) {
                        return true;
                    }
                } break;

                case AI_STRATEGY_MISSILES: {
                } break;

                case AI_STRATEGY_AIR: {
                    if (!GetUnitCount(AIRPLT, TASK_PRIORITY_BUILDING_HEAVY_PLANT) &&
                        CreateBuilding(AIRPLT, this, TASK_PRIORITY_BUILDING_HEAVY_PLANT)) {
                        return true;
                    }

                    if (CreateBuildings(total_unit_count, AIRPLT, TASK_PRIORITY_BUILDING_EXPANSION)) {
                        return true;
                    }
                } break;

                case AI_STRATEGY_SEA: {
                    if (!GetUnitCount(SHIPYARD, TASK_PRIORITY_BUILDING_HEAVY_PLANT) &&
                        CreateBuilding(SHIPYARD, this, TASK_PRIORITY_BUILDING_HEAVY_PLANT)) {
                        return true;
                    }

                    if (CreateBuildings(total_unit_count, SHIPYARD, TASK_PRIORITY_BUILDING_EXPANSION)) {
                        return true;
                    }
                } break;

                case AI_STRATEGY_SCOUT_HORDE: {
                    if (CreateBuildings(total_unit_count, LIGHTPLT, TASK_PRIORITY_BUILDING_EXPANSION)) {
                        return true;
                    }
                } break;

                case AI_STRATEGY_TANK_HORDE: {
                    if (CreateBuildings(total_unit_count, LANDPLT, TASK_PRIORITY_BUILDING_EXPANSION)) {
                        return true;
                    }
                } break;

                case AI_STRATEGY_FAST_ATTACK: {
                    if (CreateBuildings(total_unit_count / 2, LIGHTPLT, TASK_PRIORITY_BUILDING_EXPANSION)) {
                        return true;
                    }

                    if (CreateBuildings(total_unit_count / 2, LANDPLT, TASK_PRIORITY_BUILDING_EXPANSION)) {
                        return true;
                    }
                } break;

                case AI_STRATEGY_COMBINED_ARMS: {
                    if (CreateBuildings(total_unit_count, LANDPLT, TASK_PRIORITY_BUILDING_EXPANSION)) {
                        return true;
                    }
                } break;

                case AI_STRATEGY_ESPIONAGE: {
                    if (!GetUnitCount(TRAINHAL, TASK_PRIORITY_BUILDING_HEAVY_PLANT) &&
                        CreateBuilding(TRAINHAL, this, TASK_PRIORITY_BUILDING_HEAVY_PLANT)) {
                        return true;
                    }

                    if (CreateBuildings(total_unit_count, TRAINHAL, TASK_PRIORITY_BUILDING_EXPANSION)) {
                        return true;
                    }
                } break;
            }

            if (GetUnitCount(LANDPLT, 0x00) && !GetUnitCount(DEPOT, TASK_PRIORITY_BUILDING_REPAIR_SHOP) &&
                CreateBuilding(DEPOT, this, TASK_PRIORITY_BUILDING_REPAIR_SHOP)) {
                result = true;

            } else if (GetUnitCount(AIRPLT, 0x00) && !GetUnitCount(HANGAR, TASK_PRIORITY_BUILDING_REPAIR_SHOP) &&
                       CreateBuilding(HANGAR, this, TASK_PRIORITY_BUILDING_REPAIR_SHOP)) {
                result = true;

            } else if (GetUnitCount(SHIPYARD, 0x00) && !GetUnitCount(DOCK, TASK_PRIORITY_BUILDING_REPAIR_SHOP) &&
                       CreateBuilding(DOCK, this, TASK_PRIORITY_BUILDING_REPAIR_SHOP)) {
                result = true;

            } else if (GetUnitCount(TRAINHAL, 0x00) && !GetUnitCount(BARRACKS, TASK_PRIORITY_MANAGE_BUILDINGS) &&
                       CreateBuilding(BARRACKS, this, TASK_PRIORITY_MANAGE_BUILDINGS)) {
                result = true;

            } else if (unit_count_airplant > 0 && !GetUnitCount(SHIPYARD, TASK_PRIORITY_BUILDING_HEAVY_PLANT) &&
                       CreateBuilding(SHIPYARD, this, TASK_PRIORITY_BUILDING_HEAVY_PLANT)) {
                result = true;

            } else {
                int32_t unit_count = Access_GetRepairShopClientCount(m_team, DEPOT);
                int32_t shop_capacity =
                    UnitsManager_TeamInfo[m_team].team_units->GetBaseUnitValues(DEPOT)->GetAttribute(ATTRIB_STORAGE);

                if (GetUnitCount(DEPOT, TASK_PRIORITY_BUILDING_REPAIR_SHOP) < (unit_count / (shop_capacity * 2)) &&
                    CreateBuilding(DEPOT, this, TASK_PRIORITY_BUILDING_REPAIR_SHOP)) {
                    result = true;

                } else {
                    unit_count = Access_GetRepairShopClientCount(m_team, HANGAR);
                    shop_capacity = UnitsManager_TeamInfo[m_team].team_units->GetBaseUnitValues(HANGAR)->GetAttribute(
                        ATTRIB_STORAGE);

                    if (GetUnitCount(HANGAR, TASK_PRIORITY_BUILDING_REPAIR_SHOP) < (unit_count / (shop_capacity * 2)) &&
                        CreateBuilding(HANGAR, this, TASK_PRIORITY_BUILDING_REPAIR_SHOP)) {
                        result = true;

                    } else {
                        unit_count = Access_GetRepairShopClientCount(m_team, DOCK);
                        shop_capacity = UnitsManager_TeamInfo[m_team].team_units->GetBaseUnitValues(DOCK)->GetAttribute(
                            ATTRIB_STORAGE);

                        if (GetUnitCount(DOCK, TASK_PRIORITY_BUILDING_REPAIR_SHOP) <
                                (unit_count / (shop_capacity * 2)) &&
                            CreateBuilding(DOCK, this, TASK_PRIORITY_BUILDING_REPAIR_SHOP)) {
                            result = true;

                        } else {
                            unit_count = Access_GetRepairShopClientCount(m_team, BARRACKS);
                            shop_capacity =
                                UnitsManager_TeamInfo[m_team].team_units->GetBaseUnitValues(BARRACKS)->GetAttribute(
                                    ATTRIB_STORAGE);

                            if (GetUnitCount(BARRACKS, TASK_PRIORITY_MANAGE_BUILDINGS) <
                                    (unit_count / (shop_capacity * 2)) &&
                                CreateBuilding(BARRACKS, this, TASK_PRIORITY_MANAGE_BUILDINGS)) {
                                result = true;

                            } else {
                                result = false;
                            }
                        }
                    }
                }
            }
        }

    } else {
        result = false;
    }

    return result;
}

void TaskManageBuildings::UpdateCargoDemand(int16_t* limit, int16_t* material, int32_t max_mining) {
    int16_t demand = -(*material);

    if (demand > 0) {
        if (demand > *limit) {
            demand = *limit;
        }

        if (demand > max_mining) {
            demand = max_mining;
        }

        *limit -= demand;
        *material += demand;
    }
}

/* The stock and storage capacity of the complex, what its buildings use per turn and what its mining stations yield.
 */
TaskManageBuildings::ComplexEconomy TaskManageBuildings::GetComplexEconomy(Complex* complex) {
    const int32_t factor = Cargo_GetMiningFactor(m_team);
    ComplexEconomy result;

    complex->GetCargoInfo(result.stock, result.capacity);

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if ((*it).GetComplex() == complex) {
            if ((*it).GetUnitType() == MININGST) {
                if (TaskManageBuildings_IsMining(*it, complex)) {
                    result.yield.raw += ((*it).raw_mining * factor) / 4;
                    result.yield.fuel += ((*it).fuel_mining * factor) / 4;
                    result.yield.gold += ((*it).gold_mining * factor) / 4;
                }

            } else {
                const Cargo net = Cargo_GetNetProduction(it->Get(), true);

                result.usage.raw -= net.raw;
                result.usage.fuel -= net.fuel;
                result.usage.gold -= net.gold;
            }
        }
    }

    return result;
}

/* Moves one unit of the station's mining from one cargo type, or from its free capacity, to another and keeps the
 * complex's yields in step.
 */
void TaskManageBuildings::MoveMining(UnitInfo& station, ComplexEconomy& economy, int32_t from_type, int32_t to_type) {
    const int32_t factor = Cargo_GetMiningFactor(m_team);
    uint8_t* const to_mining = TaskManageBuildings_GetMining(station, to_type);

    if (from_type == FreeCapacity) {
        ++station.total_mining;

    } else {
        uint8_t* const from_mining = TaskManageBuildings_GetMining(station, from_type);

        *TaskManageBuildings_GetCargo(economy.yield, from_type) -=
            TaskManageBuildings_GetStepYield(*from_mining, factor);
        --*from_mining;
    }

    ++*to_mining;
    *TaskManageBuildings_GetCargo(economy.yield, to_type) += TaskManageBuildings_GetStepYield(*to_mining, factor);
}

/* Raises the complex's mining of raw materials or fuel toward the target yield, from free capacity or from gold.
 */
void TaskManageBuildings::RaiseMining(Complex* complex, ComplexEconomy& economy, int32_t cargo_type, int32_t target,
                                      int32_t from_type) {
    const int16_t* const yield = TaskManageBuildings_GetCargo(economy.yield, cargo_type);

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End();
         it != it_end && *yield < target; ++it) {
        if (TaskManageBuildings_IsMining(*it, complex)) {
            const uint8_t* const mining = TaskManageBuildings_GetMining(*it, cargo_type);
            const int32_t mining_max = TaskManageBuildings_GetMiningMax(*it, cargo_type);

            while (*yield < target && *mining < mining_max &&
                   (from_type == FreeCapacity
                        ? (*it).raw_mining + (*it).fuel_mining + (*it).gold_mining < TaskManageBuildings_StationCapacity
                        : (*it).gold_mining > 0)) {
                MoveMining(*it, economy, from_type, cargo_type);
            }
        }
    }
}

/* Brings the complex's yield of raw materials or fuel to what its buildings use and half of what its stock lacks to the
 * reserve: down by moving mining to gold where a station has gold left to mine, up from free capacity first and then
 * from gold.
 */
void TaskManageBuildings::BalanceMining(Complex* complex, ComplexEconomy& economy, int32_t cargo_type,
                                        int32_t reserve_turns) {
    const int32_t factor = Cargo_GetMiningFactor(m_team);
    const int16_t* const yield = TaskManageBuildings_GetCargo(economy.yield, cargo_type);
    const int32_t usage = *TaskManageBuildings_GetCargo(economy.usage, cargo_type);
    const int32_t reserve = std::min<int32_t>(std::max(usage * reserve_turns, ReserveMinimum),
                                              *TaskManageBuildings_GetCargo(economy.capacity, cargo_type));
    const int32_t lack = std::max(reserve - *TaskManageBuildings_GetCargo(economy.stock, cargo_type), 0);
    const int32_t target = usage + (lack + 1) / 2;

    if (*yield > target) {
        for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
             ++it) {
            if (TaskManageBuildings_IsMining(*it, complex)) {
                const uint8_t* const mining = TaskManageBuildings_GetMining(*it, cargo_type);
                const int32_t gold_max = TaskManageBuildings_GetMiningMax(*it, CARGO_GOLD);

                while (*mining > 0 && (*it).gold_mining < gold_max &&
                       *yield - TaskManageBuildings_GetStepYield(*mining, factor) >= target) {
                    MoveMining(*it, economy, cargo_type, CARGO_GOLD);
                }
            }
        }

    } else {
        RaiseMining(complex, economy, cargo_type, target, FreeCapacity);
        RaiseMining(complex, economy, cargo_type, target, CARGO_GOLD);
    }
}

/* Once per turn, moves the mining of every complex that stores or refines gold toward gold: raw materials and fuel are
 * mined for what the complex uses and for a reserve, and the rest of the capacity goes to gold.
 */
void TaskManageBuildings::MineTowardGold() {
    if (mining_turn != GameManager_TurnCounter) {
        SmartList<Complex>& complexes = UnitsManager_TeamInfo[m_team].team_units->GetComplexes();

        mining_turn = GameManager_TurnCounter;

        for (auto it = complexes.Begin(), it_end = complexes.End(); it != it_end; ++it) {
            ComplexEconomy economy = GetComplexEconomy(it->Get());

            if (economy.capacity.gold > 0 || economy.usage.gold > 0) {
                const Cargo yield = economy.yield;

                BalanceMining(it->Get(), economy, CARGO_FUEL, FuelReserveTurns);
                BalanceMining(it->Get(), economy, CARGO_MATERIALS, RawReserveTurns);

                for (auto station = UnitsManager_StationaryUnits.Begin(), end = UnitsManager_StationaryUnits.End();
                     station != end; ++station) {
                    if (TaskManageBuildings_IsMining(*station, it->Get())) {
                        while ((*station).raw_mining + (*station).fuel_mining + (*station).gold_mining <
                                   TaskManageBuildings_StationCapacity &&
                               (*station).gold_mining < TaskManageBuildings_GetMiningMax(*station, CARGO_GOLD)) {
                            MoveMining(*station, economy, FreeCapacity, CARGO_GOLD);
                        }
                    }
                }

                if (yield.raw != economy.yield.raw || yield.fuel != economy.yield.fuel ||
                    yield.gold != economy.yield.gold) {
                    Access_UpdateResourcesTotal(it->Get());

                    AILOG(log,
                          "Mining of complex {}: raw {} to {}, fuel {} to {}, gold {} to {}; use raw {}, fuel {}, gold "
                          "{}; stock raw {} of {}, fuel {} of {}, gold {} of {}.",
                          (*it).GetId(), yield.raw, economy.yield.raw, yield.fuel, economy.yield.fuel, yield.gold,
                          economy.yield.gold, economy.usage.raw, economy.usage.fuel, economy.usage.gold,
                          economy.stock.raw, economy.capacity.raw, economy.stock.fuel, economy.capacity.fuel,
                          economy.stock.gold, economy.capacity.gold);
                }
            }
        }
    }
}

/* The complex with the most buildings, the one the connection assistant joins new buildings to.
 */
Complex* TaskManageBuildings::FindMainComplex() {
    SmartList<Complex>& complexes = UnitsManager_TeamInfo[m_team].team_units->GetComplexes();
    Complex* result = nullptr;

    for (auto it = complexes.Begin(), it_end = complexes.End(); it != it_end; ++it) {
        if (!result || (*it).GetBuildings() > result->GetBuildings()) {
            result = it->Get();
        }
    }

    return result;
}

TaskManageBuildings::GoldBalance TaskManageBuildings::GetGoldBalance(Complex* complex, const ComplexEconomy& economy) {
    const int32_t refinery_use = Cargo_GetGoldConsumptionRate(COMMTWR);
    GoldBalance result{};

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if ((*it).GetComplex() == complex && (*it).GetUnitType() == COMMTWR) {
            ++result.refineries;
        }
    }

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        if ((*it).GetUnitType() == COMMTWR) {
            ++result.planned;

            if ((*it).GetPriority() <= TASK_PRIORITY_BUILDING_MEDIUM) {
                ++result.urgent;
            }
        }
    }

    result.left =
        economy.yield.gold + economy.stock.gold / GoldStockTurns - refinery_use * (result.refineries + result.planned);
    result.lost = economy.stock.gold + economy.yield.gold - refinery_use * result.refineries - economy.capacity.gold;

    return result;
}

/* Plans a gold refinery while the gold yield of the main complex and a part of its gold stock cover one refinery more
 * than it has and the team has planned. While the storage of the complex cannot take in its gold, the refineries that
 * the lost gold pays for rank with the replacement mining stations, the planned ones first.
 */
void TaskManageBuildings::PlanRefineries() {
    Complex* const complex = FindMainComplex();
    const int32_t refinery_use = Cargo_GetGoldConsumptionRate(COMMTWR);

    if (complex && refinery_use > 0 && Builder_IsBuildable(m_team, COMMTWR)) {
        const ComplexEconomy economy = GetComplexEconomy(complex);
        GoldBalance balance = GetGoldBalance(complex, economy);
        const int32_t urgent_refineries = (std::max(balance.lost, 0) + refinery_use - 1) / refinery_use;

        AILOG(log,
              "Gold of complex {}: yield {}, stock {} of {}, {} refineries and {} planned, {} urgent, {} left, {} "
              "lost.",
              complex->GetId(), economy.yield.gold, economy.stock.gold, economy.capacity.gold, balance.refineries,
              balance.planned, balance.urgent, balance.left, balance.lost);

        for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end && balance.urgent < urgent_refineries; ++it) {
            if ((*it).GetUnitType() == COMMTWR && (*it).GetPriority() > TASK_PRIORITY_BUILDING_MEDIUM) {
                [[maybe_unused]] const Point site = (*it).DeterminePosition();

                AILOG_LOG(log, "Gold is lost, refinery at [{},{}]: priority {:#x} to {:#x}.", site.x + 1, site.y + 1,
                          (*it).GetPriority(), static_cast<uint16_t>(TASK_PRIORITY_BUILDING_MEDIUM));

                (*it).Prioritize(TASK_PRIORITY_BUILDING_MEDIUM);

                ++balance.urgent;
            }
        }

        if (balance.urgent < urgent_refineries) {
            CreateBuilding(COMMTWR, this, TASK_PRIORITY_BUILDING_MEDIUM);

        } else if (balance.left >= refinery_use) {
            CreateBuilding(COMMTWR, this, TASK_PRIORITY_BUILDING_UPGRADES);
        }
    }
}

bool TaskManageBuildings::IsGoldWanted() {
    Complex* const complex = FindMainComplex();
    bool result;

    if (complex) {
        const GoldBalance balance = GetGoldBalance(complex, GetComplexEconomy(complex));

        result = balance.left < Cargo_GetGoldConsumptionRate(COMMTWR) && balance.lost <= 0;

    } else {
        result = true;
    }

    return result;
}

void TaskManageBuildings::UpdateMiningNeeds() {
    AILOG(log, "Task Manage Buildings: Update Mining Needs");

    cargo_demand.Init();

    for (auto it = UnitsManager_MobileLandSeaUnits.Begin(), it_end = UnitsManager_MobileLandSeaUnits.End();
         it != it_end; ++it) {
        if ((*it).team == m_team && ((*it).GetUnitType() == ENGINEER || (*it).GetUnitType() == CONSTRCT)) {
            cargo_demand.raw += (*it).storage;

            if ((*it).GetUnitType() == ENGINEER) {
                cargo_demand.raw -= 20;

            } else {
                cargo_demand.raw -= 40;
            }
        }
    }

    cargo_demand.raw = (cargo_demand.raw - 50) / 10;
    cargo_demand.fuel -= 5;

    if (Builder_IsBuildable(m_team, COMMTWR)) {
        cargo_demand.gold -= Cargo_GetGoldConsumptionRate(COMMTWR);
    }

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if ((*it).team == m_team) {
            cargo_demand.raw -= Cargo_GetRawConsumptionRate((*it).GetUnitType(), 1);
            cargo_demand.fuel -= Cargo_GetFuelConsumptionRate((*it).GetUnitType());
            cargo_demand.gold -= Cargo_GetGoldConsumptionRate((*it).GetUnitType());

            switch (ResourceManager_GetUnit((*it).GetUnitType()).GetCargoType()) {
                case Unit::CargoType::CARGO_TYPE_RAW: {
                    cargo_demand.raw += (*it).storage / 10;
                } break;

                case Unit::CargoType::CARGO_TYPE_FUEL: {
                    cargo_demand.fuel += (*it).storage / 10;
                } break;

                case Unit::CargoType::CARGO_TYPE_GOLD: {
                    cargo_demand.gold += (*it).storage / 20;
                } break;
            }
        }
    }

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        if ((*it).IsActivelyBuilding()) {
            cargo_demand.raw -= Cargo_GetRawConsumptionRate((*it).GetUnitType(), 1);
            cargo_demand.fuel -= Cargo_GetFuelConsumptionRate((*it).GetUnitType());
            cargo_demand.gold -= Cargo_GetGoldConsumptionRate((*it).GetUnitType());
        }
    }

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if ((*it).GetUnitType() == MININGST && (*it).team == m_team) {
            int16_t capacity_limit = 16;

            UpdateCargoDemand(&capacity_limit, &cargo_demand.fuel, (*it).fuel_mining_max);
            UpdateCargoDemand(&capacity_limit, &cargo_demand.raw, (*it).raw_mining_max);
            UpdateCargoDemand(&capacity_limit, &cargo_demand.gold, (*it).gold_mining_max);
        }
    }

    // the factories count the full yield of the mining stations that stand, only further ones help
    if (factory_demand > 0) {
        cargo_demand.raw = static_cast<int16_t>(std::min<int32_t>(cargo_demand.raw, -factory_demand));
    }

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        if ((*it).GetUnitType() == MININGST) {
            int16_t capacity_limit = 16;
            Rect bounds;
            int16_t raw;
            int16_t fuel;
            int16_t gold;

            (*it).GetBounds(&bounds);

            Survey_GetTotalResourcesInArea(bounds.ulx, bounds.uly, 1, &raw, &gold, &fuel, false, m_team);

            UpdateCargoDemand(&capacity_limit, &cargo_demand.fuel, fuel);
            UpdateCargoDemand(&capacity_limit, &cargo_demand.raw, raw);
            UpdateCargoDemand(&capacity_limit, &cargo_demand.gold, gold);
        }
    }

    if (cargo_demand.raw < 0) {
        AILOG_LOG(log, "{} desired material", -cargo_demand.raw);
    }

    if (cargo_demand.fuel < 0) {
        AILOG_LOG(log, "{} desired fuel", -cargo_demand.fuel);
    }

    if (cargo_demand.gold < 0) {
        AILOG_LOG(log, "{} desired gold", -cargo_demand.gold);
    }

    PlanRefineries();
}

void TaskManageBuildings::MakeConnectors(int32_t ulx, int32_t uly, int32_t lrx, int32_t lry, Task* task) {
    Point site;

    AILOG(log, "Task Manage Buildings: Make Connectors.");

    if (ulx < 1) {
        ulx = 1;
    }

    if (lrx >= ResourceManager_MapSize.x - 1) {
        lrx = ResourceManager_MapSize.x - 1;
    }

    if (uly < 1) {
        uly = 1;
    }

    if (lry >= ResourceManager_MapSize.y - 1) {
        lry = ResourceManager_MapSize.y - 1;
    }

    for (site.x = ulx; site.x < lrx; ++site.x) {
        for (site.y = uly; site.y < lry; ++site.y) {
            SmartPointer<TaskCreateBuilding> create_building_task(
                new (std::nothrow) TaskCreateBuilding(task, TASK_PRIORITY_BUILDING_CONNECTOR, CNCT_4W, site, this));

            AddCreateOrder(&*create_building_task);
        }
    }
}

bool TaskManageBuildings::CheckNeeds() {
    bool result;
    bool build_order = false;

    AILOG(log, "Task Manage Buildings: Check Needs.");

    if (PlanNextBuildJob()) {
        TaskManager.AppendReminder(new (std::nothrow) class RemindTurnStart(*this));

        result = true;

    } else {
        UpdateMiningNeeds();

        if (cargo_demand.raw >= 0 && cargo_demand.fuel >= 0 && cargo_demand.gold >= 0 &&
            Builder_IsBuildable(m_team, COMMTWR) && IsGoldWanted()) {
            cargo_demand.gold = -GoldDepositDemand;

            AILOG_LOG(log, "Mining station for a gold deposit.");
        }

        if (cargo_demand.raw < 0 || cargo_demand.fuel < 0 || cargo_demand.gold < 0) {
            SmartList<UnitInfo>::Iterator it;
            uint16_t task_priority;

            for (it = UnitsManager_StationaryUnits.Begin(); it != UnitsManager_StationaryUnits.End(); ++it) {
                if ((*it).team == m_team && (*it).GetUnitType() == MININGST) {
                    break;
                }
            }

            if (it != UnitsManager_StationaryUnits.End()) {
                task_priority = TASK_PRIORITY_BUILDING_MEDIUM;

            } else {
                task_priority = TASK_PRIORITY_BUILDING_LOW;
            }

            if (CreateBuilding(MININGST, this, task_priority)) {
                build_order = true;
            }
        }

        result = build_order;
    }

    return result;
}

void TaskManageBuildings::ClearAreasNearBuildings(AccessMap& access_map, int32_t area_expanse,
                                                  TaskCreateBuilding* task) {
    Rect bounds;
    Point site;
    int32_t unit_size;

    AILOG(log, "Clear areas near buildings.");

    rect_init(&bounds, 0, 0, ResourceManager_MapSize.x, ResourceManager_MapSize.y);

    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        if ((*it).GetUnitType() != CNCT_4W && (*it).GetUnitType() != WTRPLTFM && (*it).GetUnitType() != BRIDGE) {
            Rect limits;

            unit_size = ((*it).flags & BUILDING) ? area_expanse : 1;

            (*it).GetBounds(&limits);

            limits.ulx -= unit_size;
            limits.lrx += unit_size;
            limits.uly -= unit_size;
            limits.lry += unit_size;

            for (site.x = limits.ulx; site.x < limits.lrx; ++site.x) {
                for (site.y = limits.uly; site.y < limits.lry; ++site.y) {
                    if (Access_IsInsideBounds(&bounds, &site)) {
                        access_map(site.x, site.y) = 0;
                    }
                }
            }
        }
    }

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        if ((it->Get()) != task && (*it).HasCommittedToSite()) {
            ResourceID unit_type = (*it).GetUnitType();

            if (unit_type != CNCT_4W && unit_type != WTRPLTFM && unit_type != BRIDGE) {
                Rect limits;

                unit_size = (ResourceManager_GetUnit(unit_type).GetFlags() & BUILDING) ? area_expanse : 1;

                (*it).GetBounds(&limits);

                limits.ulx -= unit_size;
                limits.lrx += unit_size;
                limits.uly -= unit_size;
                limits.lry += unit_size;

                for (site.x = limits.ulx; site.x < limits.lrx; ++site.x) {
                    for (site.y = limits.uly; site.y < limits.lry; ++site.y) {
                        if (Access_IsInsideBounds(&bounds, &site)) {
                            access_map(site.x, site.y) = 0;
                        }
                    }
                }
            }
        }
    }
}

/* Clears the cells that are dangerous or that no builder of a radar gets to.
 */
void TaskManageBuildings::EvaluateDangers(AccessMap& access_map, TaskCreateBuilding* task) {
    int16_t** damage_potential_map =
        AiPlayer_Teams[m_team].GetDamagePotentialMap(ENGINEER, CAUTION_LEVEL_AVOID_ALL_DAMAGE);
    std::vector<uint8_t> builder_cells;

    FindBuilderCells(builder_cells, RADAR, task);

    for (int32_t x = 0; x < ResourceManager_MapSize.x; ++x) {
        for (int32_t y = 0; y < ResourceManager_MapSize.y; ++y) {
            if (!builder_cells[y * ResourceManager_MapSize.x + x] ||
                (damage_potential_map && damage_potential_map[x][y] > 0)) {
                access_map(x, y) = 0;
            }
        }
    }
}

/* Makes the ring two cells wide around the bounds defense sites that want the given number of turrets in reach.
 */
void TaskManageBuildings::MarkDefenseRing(uint16_t** construction_map, AccessMap& access_map, Rect bounds,
                                          int32_t value) {
    Point site;

    FillMap(construction_map, bounds.ulx - 2, bounds.uly - 2, bounds.lrx + 2, bounds.lry + 2, AREA_RESERVED);
    FillMap(construction_map, bounds.ulx - 1, bounds.uly - 1, bounds.lrx + 1, bounds.lry + 1, AREA_BLOCKED);

    bounds.ulx = std::max(bounds.ulx - 2, 0);
    bounds.uly = std::max(bounds.uly - 2, 0);
    bounds.lrx = std::min(bounds.lrx + 2, static_cast<int32_t>(ResourceManager_MapSize.x));
    bounds.lry = std::min(bounds.lry + 2, static_cast<int32_t>(ResourceManager_MapSize.y));

    for (site.x = bounds.ulx; site.x < bounds.lrx; ++site.x) {
        for (site.y = bounds.uly; site.y < bounds.lry; ++site.y) {
            access_map(site.x, site.y) = value;
        }
    }
}

void TaskManageBuildings::MarkDefenseSites(uint16_t** construction_map, AccessMap& access_map, TaskCreateBuilding* task,
                                           int32_t value) {
    AILOG(log, "Mark defense sites.");

    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        if (TaskManageBuildings_NeedsDefense((*it).GetUnitType())) {
            Rect bounds;

            (*it).GetBounds(&bounds);

            MarkDefenseRing(construction_map, access_map, bounds, ((*it).GetUnitType() == RADAR) ? value + 1 : value);
        }
    }

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        if ((it->Get()) != task && (*it).IsActivelyBuilding()) {
            if (TaskManageBuildings_NeedsDefense((*it).GetUnitType())) {
                Rect bounds;
                Point site;
                int32_t accessmap_value;

                (*it).GetBounds(&bounds);

                FillMap(construction_map, bounds.ulx - 1, bounds.uly - 1, bounds.lrx + 1, bounds.lry + 1, 0x00);

                bounds.ulx = std::max(bounds.ulx - 1, 0);
                bounds.uly = std::max(bounds.uly - 1, 0);
                bounds.lrx = std::min(bounds.lrx + 1, static_cast<int32_t>(ResourceManager_MapSize.x));
                bounds.lry = std::min(bounds.lry + 1, static_cast<int32_t>(ResourceManager_MapSize.y));

                accessmap_value = ((*it).GetUnitType() == RADAR) ? value + 1 : value;

                for (site.x = bounds.ulx; site.x < bounds.lrx; ++site.x) {
                    for (site.y = bounds.uly; site.y < bounds.lry; ++site.y) {
                        access_map(site.x, site.y) = accessmap_value;
                    }
                }
            }
        }
    }
}

void TaskManageBuildings::ClearDefenseSites(AccessMap& access_map, ResourceID unit_type, TaskCreateBuilding* task,
                                            uint16_t task_priority) {
    Point position;

    AILOG(log, "Clear defended sites for {}.", ResourceManager_GetUnit(unit_type).GetSingularName().data());

    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        if ((*it).GetUnitType() == unit_type) {
            int32_t unit_range = (*it).GetBaseValues()->GetAttribute(ATTRIB_RANGE);

            position.x = (*it).grid_x;
            position.y = (*it).grid_y;

            ZoneWalker walker(position, unit_range);

            do {
                uint8_t& cell = access_map(walker.GetGridX(), walker.GetGridY());
                if (cell > 0) {
                    --cell;
                }
            } while (walker.FindNext());
        }
    }

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        if ((*it).GetUnitType() == unit_type && (it->Get()) != task && (*it).ComparePriority(task_priority) <= 0) {
            int32_t unit_range =
                UnitsManager_TeamInfo[m_team].team_units->GetCurrentUnitValues(unit_type)->GetAttribute(ATTRIB_RANGE);

            position = (*it).DeterminePosition();

            ZoneWalker walker(position, unit_range);

            do {
                uint8_t& cell = access_map(walker.GetGridX(), walker.GetGridY());
                if (cell > 0) {
                    --cell;
                }
            } while (walker.FindNext());
        }
    }
}

/* Marks the cells that the land and sea units of the target types can reach from outside the team's base circles, with
 * the standing buildings as walls. The units' surfaces come from every unit type's definition.
 */
void TaskManageBuildings::FindReachedCells(std::vector<uint8_t>& reached, uint32_t target_types) {
    const int32_t map_size = ResourceManager_MapSize.x * ResourceManager_MapSize.y;
    std::vector<uint8_t> surfaces;
    std::vector<uint8_t> mover_classes;

    reached.assign(map_size, 0);

    FindWaySurfaces(surfaces, nullptr, false);

    for (int32_t unit_type = 0; unit_type < UNIT_END; ++unit_type) {
        const auto& unit = ResourceManager_GetUnit(static_cast<ResourceID>(unit_type));

        if ((unit.GetFlags() & target_types & (MOBILE_LAND_UNIT | MOBILE_SEA_UNIT)) &&
            std::find(mover_classes.begin(), mover_classes.end(), unit.GetLandType()) == mover_classes.end()) {
            mover_classes.push_back(unit.GetLandType());
        }
    }

    for (const uint8_t mover_class : mover_classes) {
        std::vector<uint16_t> steps;

        TaskManageBuildings_FindOpenSteps(surfaces, mover_class, AiPlayer_Teams[m_team].GetOwnBases(), steps);

        for (int32_t cell = 0; cell < map_size; ++cell) {
            if (steps[cell] != UINT16_MAX) {
                reached[cell] = 1;
            }
        }
    }
}

/* The depth of each cell of the defense rings behind the front of its base, in cells: the least, over the known enemy
 * base circles, of how much farther the cell lies from a circle's center than the cell of its base nearest to that
 * center. A base here is a group of touching rings, with the ring of the building's bounds where given. -1 outside the
 * rings and while no enemy base is known.
 */
void TaskManageBuildings::FindRingDepths(std::vector<int32_t>& depths, TaskCreateBuilding* task, const Rect* building) {
    const std::vector<BaseCircle>& enemy_bases = AiPlayer_Teams[m_team].GetEnemyBases();
    const int32_t map_width = ResourceManager_MapSize.x;
    const int32_t map_size = map_width * ResourceManager_MapSize.y;
    const int32_t base_count = static_cast<int32_t>(enemy_bases.size());

    depths.assign(map_size, -1);

    if (base_count > 0) {
        std::vector<uint8_t> rings(map_size, 0);
        std::vector<int32_t> groups;
        std::vector<int64_t> fronts;
        Rect bounds;

        for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
            if (TaskManageBuildings_NeedsDefense((*it).GetUnitType())) {
                (*it).GetBounds(&bounds);

                rect_init(&bounds, bounds.ulx - 2, bounds.uly - 2, bounds.lrx + 2, bounds.lry + 2);

                TaskManageBuildings_MarkCells(rings, bounds);
            }
        }

        for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
            if (it->Get() != task && (*it).IsActivelyBuilding() &&
                TaskManageBuildings_NeedsDefense((*it).GetUnitType())) {
                (*it).GetBounds(&bounds);

                rect_init(&bounds, bounds.ulx - 1, bounds.uly - 1, bounds.lrx + 1, bounds.lry + 1);

                TaskManageBuildings_MarkCells(rings, bounds);
            }
        }

        if (building) {
            rect_init(&bounds, building->ulx - 2, building->uly - 2, building->lrx + 2, building->lry + 2);

            TaskManageBuildings_MarkCells(rings, bounds);
        }

        fronts.assign(ReachMap_FindGroups(rings, groups) * base_count, INT64_MAX);

        for (int32_t cell = 0; cell < map_size; ++cell) {
            if (groups[cell] >= 0) {
                const Point position(cell % map_width, cell / map_width);

                for (int32_t i = 0; i < base_count; ++i) {
                    int64_t& front = fronts[groups[cell] * base_count + i];

                    front = std::min<int64_t>(front, Access_GetSquaredDistance(position, enemy_bases[i].center));
                }
            }
        }

        for (int64_t& front : fronts) {
            front = BaseCircles_CeilSqrt(front);
        }

        for (int32_t cell = 0; cell < map_size; ++cell) {
            if (groups[cell] >= 0) {
                const Point position(cell % map_width, cell / map_width);
                int64_t depth = INT64_MAX;

                for (int32_t i = 0; i < base_count; ++i) {
                    depth = std::min(depth,
                                     BaseCircles_CeilSqrt(Access_GetSquaredDistance(position, enemy_bases[i].center)) -
                                         fronts[groups[cell] * base_count + i]);
                }

                depths[cell] = static_cast<int32_t>(depth);
            }
        }
    }
}

/* A site wants no turret of the type where the turret would stand idle: more than its range behind the front of its
 * base toward every known enemy base, or out of its range of every cell that the land and sea units it fires at can
 * reach from outside the team's bases. Fills the depths of the ring cells behind the front.
 */
void TaskManageBuildings::ClearIdleDefenseSites(uint16_t** construction_map, AccessMap& access_map,
                                                ResourceID unit_type, TaskCreateBuilding* task, const Rect* building,
                                                std::vector<int32_t>& depths) {
    const int32_t range =
        UnitsManager_TeamInfo[m_team].team_units->GetCurrentUnitValues(unit_type)->GetAttribute(ATTRIB_RANGE);
    const uint32_t target_types = Access_GetValidAttackTargetTypes(unit_type) & (MOBILE_LAND_UNIT | MOBILE_SEA_UNIT);
    std::vector<uint8_t> reached;
    std::vector<Point> rear_sites;
    std::vector<Point> unreached_sites;

    AILOG(log, "Clear idle defense sites for {}.", ResourceManager_GetUnit(unit_type).GetSingularName().data());

    FindRingDepths(depths, task, building);

    if (target_types) {
        FindReachedCells(reached, target_types);
    }

    for (int32_t x = 0; x < ResourceManager_MapSize.x; ++x) {
        for (int32_t y = 0; y < ResourceManager_MapSize.y; ++y) {
            if (access_map(x, y) > 0 && construction_map[x][y] < AREA_FREE) {
                if (depths[y * ResourceManager_MapSize.x + x] > range) {
                    rear_sites.push_back(Point(x, y));

                } else if (target_types && !TaskManageBuildings_IsReached(reached, Point(x, y), range)) {
                    unreached_sites.push_back(Point(x, y));
                }
            }
        }
    }

    for (const Point& site : rear_sites) {
        access_map(site.x, site.y) = 0;
    }

    for (const Point& site : unreached_sites) {
        access_map(site.x, site.y) = 0;
    }

    AILOG_LOG(log, "{} sites lie more than {} cells behind the front, {} out of reach of land and sea units.",
              rear_sites.size(), range, unreached_sites.size());
}

bool TaskManageBuildings::IsSiteWithinRadarRange(Point site, int32_t unit_range, TaskCreateBuilding* task) {
    Point position;

    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        if ((*it).GetUnitType() == RADAR) {
            int32_t distance = (*it).GetBaseValues()->GetAttribute(ATTRIB_SCAN) - unit_range;

            position.x = site.x - (*it).grid_x;
            position.y = site.y - (*it).grid_y;

            if (position.x * position.x + position.y * position.y <= distance * distance) {
                return true;
            }
        }
    }

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        if ((*it).GetUnitType() == RADAR && (it->Get()) != task) {
            int32_t distance =
                UnitsManager_TeamInfo[m_team].team_units->GetCurrentUnitValues(RADAR)->GetAttribute(ATTRIB_SCAN) -
                unit_range;

            position = (*it).DeterminePosition();

            position -= site;

            if (position.x * position.x + position.y * position.y <= distance * distance) {
                return true;
            }
        }
    }

    return false;
}

void TaskManageBuildings::UpdateAccessMap(AccessMap& access_map, TaskCreateBuilding* task) {
    int32_t unit_scan =
        UnitsManager_TeamInfo[m_team].team_units->GetCurrentUnitValues(RADAR)->GetAttribute(ATTRIB_SCAN);

    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        if ((*it).GetUnitType() == RADAR) {
            ZoneWalker walker(Point((*it).grid_x, (*it).grid_y), (*it).GetBaseValues()->GetAttribute(ATTRIB_SCAN) / 2);

            do {
                access_map(walker.GetGridX(), walker.GetGridY()) = 0;

            } while (walker.FindNext());
        }
    }

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        if ((*it).GetUnitType() == RADAR && (it->Get()) != task) {
            ZoneWalker walker((*it).DeterminePosition(), unit_scan / 2);

            do {
                access_map(walker.GetGridX(), walker.GetGridY()) = 0;

            } while (walker.FindNext());
        }
    }
}

/* How far around an armed building of the type a radar has to see: the building's range, or the longest range of the
 * known enemies that can fire at it where that is longer, up to one cell short of the radar's scan. The enemy ranges
 * are looked up once per unit type.
 */
int32_t TaskManageBuildings::GetRadarCoverRange(ResourceID unit_type, int32_t range, int32_t radar_scan,
                                                std::vector<int32_t>& enemy_reaches) {
    if (enemy_reaches[unit_type] < 0) {
        enemy_reaches[unit_type] = AiPlayer_Teams[m_team].GetEnemyReach(unit_type);
    }

    return std::max(range, std::min(enemy_reaches[unit_type], radar_scan - 1));
}

bool TaskManageBuildings::EvaluateNeedForRadar(AccessMap& access_map, TaskCreateBuilding* task) {
    int32_t unit_scan =
        UnitsManager_TeamInfo[m_team].team_units->GetCurrentUnitValues(RADAR)->GetAttribute(ATTRIB_SCAN);
    std::vector<int32_t> enemy_reaches(UNIT_END, -1);
    bool is_radar_needed = false;
    bool result;

    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        if ((*it).GetBaseValues()->GetAttribute(ATTRIB_ATTACK) > 0) {
            Point position((*it).grid_x, (*it).grid_y);
            const int32_t cover_range = GetRadarCoverRange(
                (*it).GetUnitType(), (*it).GetBaseValues()->GetAttribute(ATTRIB_RANGE), unit_scan, enemy_reaches);

            if (!IsSiteWithinRadarRange(position, cover_range, task)) {
                ZoneWalker walker(position, unit_scan - cover_range);

                is_radar_needed = true;

                do {
                    if (!TaskManageBuildings_IsSiteValuable(*walker.GetCurrentLocation(), m_team) &&
                        Access_GetModifiedSurfaceType(walker.GetGridX(), walker.GetGridY()) != SURFACE_TYPE_AIR) {
                        ++access_map(walker.GetGridX(), walker.GetGridY());
                    }

                } while (walker.FindNext());
            }
        }
    }

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        if ((*it).IsActivelyBuilding()) {
            Point position((*it).DeterminePosition());
            SmartPointer<UnitValues> unit_values(
                UnitsManager_TeamInfo[m_team].team_units->GetCurrentUnitValues((*it).GetUnitType()));
            const int32_t cover_range =
                unit_values->GetAttribute(ATTRIB_ATTACK) > 0
                    ? GetRadarCoverRange((*it).GetUnitType(), unit_values->GetAttribute(ATTRIB_RANGE), unit_scan,
                                         enemy_reaches)
                    : 0;

            if (unit_values->GetAttribute(ATTRIB_ATTACK) > 0 && !IsSiteWithinRadarRange(position, cover_range, task)) {
                ZoneWalker walker(position, unit_scan - cover_range);

                is_radar_needed = true;

                do {
                    if (!TaskManageBuildings_IsSiteValuable(*walker.GetCurrentLocation(), m_team) &&
                        Access_GetModifiedSurfaceType(walker.GetGridX(), walker.GetGridY()) != SURFACE_TYPE_AIR) {
                        ++access_map(walker.GetGridX(), walker.GetGridY());
                    }

                } while (walker.FindNext());
            }
        }
    }

    if (is_radar_needed) {
        ClearAreasNearBuildings(access_map, 2, task);
        EvaluateDangers(access_map, task);
        UpdateAccessMap(access_map, task);

        result = true;

    } else {
        result = false;
    }

    return result;
}

/* Marks the team's buildings, built and under construction, and its connectors, the planned ones with the marker given.
 */
bool TaskManageBuildings::MarkBuildings(AccessMap& access_map, Point& site, int32_t planned_connector_marker) {
    ResourceID best_unit_type = INVALID_ID;
    int32_t best_complex_size = 0;

    AILOG(log, "Mark Buildings.");

    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        if ((*it).GetUnitType() != WTRPLTFM && (*it).GetUnitType() != BRIDGE && (*it).GetUnitType() != CNCT_4W) {
            Rect bounds;

            (*it).GetBounds(&bounds);

            if ((*it).GetUnitType() == MININGST) {
                if (best_unit_type != MININGST) {
                    best_unit_type = INVALID_ID;

                } else {
                    const int32_t complex_size = (*it).GetComplex()->GetBuildings();

                    if (best_complex_size < complex_size) {
                        best_complex_size = complex_size;
                        best_unit_type = INVALID_ID;
                    }
                }
            }

            if (best_unit_type == INVALID_ID) {
                best_unit_type = (*it).GetUnitType();
                site.x = bounds.ulx;
                site.y = bounds.uly;
            }

            for (int32_t x = bounds.ulx; x < bounds.lrx; ++x) {
                for (int32_t y = bounds.uly; y < bounds.lry; ++y) {
                    access_map(x, y) = MARKER_BUILT_SQUARE;
                }
            }
        }
    }

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        ResourceID unit_type = (*it).GetUnitType();

        if (unit_type != WTRPLTFM && unit_type != BRIDGE && unit_type != CNCT_4W && (*it).IsActivelyBuilding()) {
            Rect bounds;

            (*it).GetBounds(&bounds);

            if (unit_type == MININGST && best_unit_type != MININGST) {
                best_unit_type = INVALID_ID;
            }

            if (best_unit_type == INVALID_ID) {
                best_unit_type = unit_type;
                site.x = bounds.ulx;
                site.y = bounds.uly;
            }

            for (int32_t x = bounds.ulx; x < bounds.lrx; ++x) {
                for (int32_t y = bounds.uly; y < bounds.lry; ++y) {
                    access_map(x, y) = MARKER_CONSTRUCTION_SQUARE;
                }
            }
        }
    }

    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        if ((*it).GetUnitType() == CNCT_4W) {
            access_map((*it).grid_x, (*it).grid_y) = MARKER_BUILT_SQUARE;
        }
    }

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        if ((*it).GetUnitType() == CNCT_4W) {
            Rect bounds;

            (*it).GetBounds(&bounds);

            access_map(bounds.ulx, bounds.uly) = planned_connector_marker;
        }
    }

    return best_unit_type != INVALID_ID;
}

/* Marks the empty squares that no builder of connectors gets to, which new connections leave out.
 */
void TaskManageBuildings::MarkUnreachedSquares(AccessMap& access_map) {
    std::vector<uint8_t> builder_cells;

    FindBuilderCells(builder_cells, CNCT_4W, nullptr);

    for (int32_t x = 0; x < ResourceManager_MapSize.x; ++x) {
        for (int32_t y = 0; y < ResourceManager_MapSize.y; ++y) {
            if (access_map(x, y) == MARKER_EMPTY_SQUARE && !builder_cells[y * ResourceManager_MapSize.x + x]) {
                access_map(x, y) = MARKER_UNREACHED_SQUARE;
            }
        }
    }
}

void TaskManageBuildings::MarkConnections(AccessMap& access_map, Point site, int32_t value) {
    Point site2;
    Point site3;
    bool flag1;
    bool flag2;
    bool flag3;
    bool flag4;

    do {
        AILOG(log, "Mark Connections from {} at [{},{}].", TaskManageBuildings_ConnectionStrings[value], site.x + 1,
              site.y + 1);

        while (site.x > 0 &&
               (access_map(site.x, site.y) == value || access_map(site.x, site.y) == MARKER_BUILT_SQUARE)) {
            --site.x;
        }

        ++site.x;

        if (site.x >= ResourceManager_MapSize.x ||
            (access_map(site.x, site.y) != value && access_map(site.x, site.y) != MARKER_BUILT_SQUARE)) {
            return;
        }

        flag1 = false;
        flag2 = false;
        flag3 = false;
        flag4 = false;

        while (site.x < ResourceManager_MapSize.x &&
               (access_map(site.x, site.y) == value || access_map(site.x, site.y) == MARKER_BUILT_SQUARE)) {
            if (value == MARKER_BUILT_SQUARE) {
                access_map(site.x, site.y) = MARKER_CONNECTED_SQUARE;

            } else {
                access_map(site.x, site.y) = MARKER_CONNECTED_CONSTRUCTION;
            }

            if (site.y > 0 &&
                (access_map(site.x, site.y - 1) == value || access_map(site.x, site.y - 1) == MARKER_BUILT_SQUARE)) {
                if (flag2) {
                    MarkConnections(access_map, site2, value);

                    flag2 = false;
                    flag1 = false;
                }

                if (!flag1) {
                    site2.x = site.x;
                    site2.y = site.y - 1;

                    flag1 = true;
                }

            } else {
                if (flag1) {
                    flag2 = true;
                }
            }

            if (site.y < ResourceManager_MapSize.y - 1 &&
                (access_map(site.x, site.y + 1) == value || access_map(site.x, site.y + 1) == MARKER_BUILT_SQUARE)) {
                if (flag4) {
                    MarkConnections(access_map, site3, value);

                    flag4 = false;
                    flag3 = false;
                }

                if (!flag3) {
                    site3.x = site.x;
                    site3.y = site.y + 1;

                    flag3 = true;
                }

            } else {
                if (flag3) {
                    flag4 = true;
                }
            }

            ++site.x;
        }

        if (flag1) {
            if (flag3) {
                MarkConnections(access_map, site2, value);

            } else {
                flag3 = true;
                site3 = site2;
            }
        }

        site = site3;

    } while (flag3);
}

void TaskManageBuildings::UpdateConnectors(AccessMap& access_map, int32_t ulx, int32_t uly, int32_t lrx, int32_t lry) {
    for (int32_t x = ulx; x < lrx; ++x) {
        for (int32_t y = uly; y < lry; ++y) {
            access_map(x, y) = MARKER_BUILT_SQUARE;
        }
    }

    MakeConnectors(ulx, uly, lrx, lry, this);
}

int32_t TaskManageBuildings::GetConnectionDistance(AccessMap& access_map, Point& site1, Point site2, uint16_t team_,
                                                   int32_t value) {
    Point site3;
    Point site4;
    Rect bounds;

    rect_init(&bounds, 0, 0, ResourceManager_MapSize.x, ResourceManager_MapSize.y);

    do {
        site1 += site2;

        if (!Access_IsInsideBounds(&bounds, &site1)) {
            return 1000;
        }

    } while (access_map(site1.x, site1.y) == value || access_map(site1.x, site1.y) == MARKER_BUILT_SQUARE);

    site3 = site1;

    for (;;) {
        if (access_map(site3.x, site3.y) > MARKER_EMPTY_SQUARE || TaskManageBuildings_IsSiteValuable(site3, team_) ||
            Access_GetModifiedSurfaceType(site3.x, site3.y) == SURFACE_TYPE_AIR) {
            if (access_map(site3.x, site3.y) == MARKER_CONNECTED_SQUARE) {
                return Access_GetApproximateDistance(site3, site1);

            } else if (access_map(site3.x, site3.y) == MARKER_CONNECTED_CONSTRUCTION &&
                       value == MARKER_CONSTRUCTION_SQUARE) {
                return Access_GetApproximateDistance(site3, site1);

            } else {
                return 1000;
            }
        }

        site3 += site2;

        if (!Access_IsInsideBounds(&bounds, &site3)) {
            return 1000;
        }

        site4.x = site3.x + labs(site2.y);
        site4.y = site3.y + labs(site2.x);

        if (Access_IsInsideBounds(&bounds, &site4) &&
            (access_map(site4.x, site4.y) == MARKER_CONNECTED_SQUARE ||
             (access_map(site4.x, site4.y) == MARKER_CONNECTED_CONSTRUCTION && value == MARKER_CONSTRUCTION_SQUARE))) {
            return Access_GetApproximateDistance(site3, site1) + 2;
        }

        site4.x = site3.x - labs(site2.y);
        site4.y = site3.y - labs(site2.x);

        if (Access_IsInsideBounds(&bounds, &site4) &&
            (access_map(site4.x, site4.y) == MARKER_CONNECTED_SQUARE ||
             (access_map(site4.x, site4.y) == MARKER_CONNECTED_CONSTRUCTION && value == MARKER_CONSTRUCTION_SQUARE))) {
            return Access_GetApproximateDistance(site3, site1) + 2;
        }
    }
}

bool TaskManageBuildings::ConnectBuilding(AccessMap& access_map, Point site, int32_t value) {
    Point site1;
    Point site2;
    Point site3;
    Point site4;
    int32_t distance1;
    int32_t distance2;
    int32_t distance3;
    int32_t distance4;
    int32_t minimum_distance;
    bool is_site_found;
    bool result = false;

    AILOG(log, "Connect {} at [{},{}]", TaskManageBuildings_ConnectionStrings[value], site.x + 1, site.y + 1);

    do {
        site1 = site;
        distance1 = GetConnectionDistance(access_map, site1, Point(-1, 0), m_team, value);

        site2 = site;
        distance2 = GetConnectionDistance(access_map, site2, Point(1, 0), m_team, value);

        site3 = site;
        distance3 = GetConnectionDistance(access_map, site3, Point(0, -1), m_team, value);

        site4 = site;
        distance4 = GetConnectionDistance(access_map, site4, Point(0, 1), m_team, value);

        minimum_distance = ResourceManager_MapSize.x;

        if (minimum_distance > distance1) {
            minimum_distance = distance1;
        }

        if (minimum_distance > distance2) {
            minimum_distance = distance2;
        }

        if (minimum_distance > distance3) {
            minimum_distance = distance3;
        }

        if (minimum_distance > distance4) {
            minimum_distance = distance4;
        }

        is_site_found = false;

        if (minimum_distance == 0) {
            MarkConnections(access_map, site, 2);

        } else {
            if (minimum_distance == distance1) {
                site = site1;
                is_site_found = true;

            } else if (minimum_distance == distance2) {
                site = site2;
                is_site_found = true;

            } else if (minimum_distance == distance3) {
                site = site3;
                is_site_found = true;

            } else if (minimum_distance == distance4) {
                site = site4;
                is_site_found = true;
            }

            if (is_site_found) {
                UpdateConnectors(access_map, site.x, site.y, site.x + 1, site.y + 1);

                result = true;
            }
        }

    } while (is_site_found);

    return result;
}

bool TaskManageBuildings::ReconnectBuilding(AccessMap& access_map, Rect* bounds, int32_t value) {
    Point site;
    Rect map_bounds;

    if (value == MARKER_CONSTRUCTION_SQUARE) {
        if (access_map(bounds->ulx, bounds->uly) != MARKER_CONSTRUCTION_SQUARE) {
            return false;
        }

    } else if (access_map(bounds->ulx, bounds->uly) == MARKER_CONNECTED_SQUARE) {
        return false;
    }

    for (site.x = bounds->ulx; site.x < bounds->lrx; ++site.x) {
        for (site.y = bounds->uly; site.y < bounds->lry; ++site.y) {
            if (ConnectBuilding(access_map, site, value)) {
                return true;
            }
        }
    }

    /* the squares next to a building on the map edge lie partly outside the map */
    rect_init(&map_bounds, 0, 0, ResourceManager_MapSize.x, ResourceManager_MapSize.y);

    for (site.x = bounds->ulx; site.x < bounds->lrx; ++site.x) {
        site.y = bounds->uly - 1;

        if (Access_IsInsideBounds(&map_bounds, &site) && access_map(site.x, site.y) == MARKER_EMPTY_SQUARE) {
            if (ConnectBuilding(access_map, site, value)) {
                UpdateConnectors(access_map, site.x, site.y, site.x + 1, site.y + 1);

                return true;
            }
        }

        site.y = bounds->lry;

        if (Access_IsInsideBounds(&map_bounds, &site) && access_map(site.x, site.y) == MARKER_EMPTY_SQUARE) {
            if (ConnectBuilding(access_map, site, value)) {
                UpdateConnectors(access_map, site.x, site.y, site.x + 1, site.y + 1);

                return true;
            }
        }
    }

    for (site.y = bounds->uly; site.y < bounds->lry; ++site.y) {
        site.x = bounds->ulx - 1;

        if (Access_IsInsideBounds(&map_bounds, &site) && access_map(site.x, site.y) == MARKER_EMPTY_SQUARE) {
            if (ConnectBuilding(access_map, site, value)) {
                UpdateConnectors(access_map, site.x, site.y, site.x + 1, site.y + 1);

                return true;
            }
        }

        site.x = bounds->lrx;

        if (Access_IsInsideBounds(&map_bounds, &site) && access_map(site.x, site.y) == MARKER_EMPTY_SQUARE) {
            if (ConnectBuilding(access_map, site, value)) {
                UpdateConnectors(access_map, site.x, site.y, site.x + 1, site.y + 1);

                return true;
            }
        }
    }

    return false;
}

bool TaskManageBuildings::FindMarkedSite(AccessMap& access_map, Rect* bounds) {
    Rect limits;
    Point site;

    limits.ulx = std::max(0, bounds->ulx - 1);
    limits.uly = std::max(0, bounds->uly - 1);
    limits.lrx = std::min(ResourceManager_MapSize.x - 1, bounds->lrx + 1);
    limits.lry = std::min(ResourceManager_MapSize.y - 1, bounds->lry + 1);

    for (site.x = limits.ulx; site.x < limits.lrx; ++site.x) {
        for (site.y = bounds->uly; site.y < bounds->lry; ++site.y) {
            if (access_map(site.x, site.y) == MARKER_CONNECTED_SQUARE) {
                return true;
            }
        }
    }

    for (site.x = bounds->ulx; site.x < bounds->lrx; ++site.x) {
        for (site.y = limits.uly; site.y < limits.lry; ++site.y) {
            if (access_map(site.x, site.y) == MARKER_CONNECTED_SQUARE) {
                return true;
            }
        }
    }

    return false;
}

std::string TaskManageBuildings::WriteStatusLog() const { return "Manage buildings."; }

uint8_t TaskManageBuildings::GetType() const { return TaskType_TaskManageBuildings; }

bool TaskManageBuildings::IsNeeded() { return true; }

void TaskManageBuildings::AddUnit(UnitInfo& unit) {
    AILOG(log, "Task Manage Buildings: Add {}.", ResourceManager_GetUnit(unit.GetUnitType()).GetSingularName().data());

    if (unit.flags & STATIONARY) {
        units.PushBack(unit);

        if (unit.GetOrder() == ORDER_BUILD || unit.GetOrder() == ORDER_CANCEL_BUILD || unit.IsBuildStopped()) {
            SmartPointer<TaskCreateUnit> create_unit_task(new (std::nothrow) TaskCreateUnit(&unit, this));

            TaskManager.AppendTask(*create_unit_task);
        }

    } else {
        SmartPointer<TaskCreateBuilding> create_building_task(new (std::nothrow) TaskCreateBuilding(&unit, this));

        tasks.PushBack(*create_building_task);

        TaskManager.AppendTask(*create_building_task);
    }
}

void TaskManageBuildings::Init() {
    if (ResourceManager_GetSettings()->GetNumericValue("opponent") >= OPPONENT_TYPE_AVERAGE) {
        if (Builder_IsBuildable(m_team, ANTIAIR)) {
            SmartPointer<TaskDefenseAssistant> task(new (std::nothrow) TaskDefenseAssistant(this, ANTIAIR));

            TaskManager.AppendTask(*task);
        }
    }

    if (BuildsGunTurrets()) {
        SmartPointer<TaskDefenseAssistant> task(new (std::nothrow) TaskDefenseAssistant(this, GUNTURRT));

        TaskManager.AppendTask(*task);
    }

    if (ResourceManager_GetSettings()->GetNumericValue("opponent") >= OPPONENT_TYPE_AVERAGE) {
        if (Builder_IsBuildable(m_team, ANTIMSSL)) {
            SmartPointer<TaskDefenseAssistant> task(new (std::nothrow) TaskDefenseAssistant(this, ANTIMSSL));

            TaskManager.AppendTask(*task);
        }
    }

    {
        SmartPointer<TaskRadarAssistant> task(new (std::nothrow) TaskRadarAssistant(this));

        TaskManager.AppendTask(*task);
    }

    {
        SmartPointer<TaskPowerAssistant> task(new (std::nothrow) TaskPowerAssistant(this));

        TaskManager.AppendTask(*task);
    }

    if (Builder_IsBuildable(m_team, HABITAT)) {
        SmartPointer<TaskHabitatAssistant> task(new (std::nothrow) TaskHabitatAssistant(this));

        TaskManager.AppendTask(*task);
    }

    {
        SmartPointer<TaskConnectionAssistant> task(new (std::nothrow) TaskConnectionAssistant(this));

        TaskManager.AppendTask(*task);
    }
}

void TaskManageBuildings::BeginTurn() {
    AILOG(log, "Manage buildings: begin turn.");

    MouseEvent::ProcessInput();
    MineTowardGold();
    CheckNeeds();
    OpenShutFactories();

    if (!IsScheduledForTurnEnd()) {
        TaskManager.AppendReminder(new (std::nothrow) class RemindTurnEnd(*this));
    }
}

void TaskManageBuildings::ChildComplete(Task* task) {
    if (task->GetType() == TaskType_TaskCreateBuilding) {
        AILOG(log, "Manage Buildings: Remove project {}", task->WriteStatusLog());

        tasks.Remove(*dynamic_cast<TaskCreateBuilding*>(task));
    }
}

void TaskManageBuildings::EndTurn() {
    Cargo cargo;
    Cargo capacity;

    int32_t raw_mining_max = 0;
    int32_t fuel_mining_max = 0;
    int32_t gold_mining_max = 0;

    AILOG(log, "Manage buildings: end turn.");

    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        if ((*it).GetUnitType() == MININGST) {
            raw_mining_max += (*it).raw_mining_max;
            fuel_mining_max += (*it).fuel_mining_max;
            gold_mining_max += (*it).gold_mining_max;
        }

        switch (ResourceManager_GetUnit((*it).GetUnitType()).GetCargoType()) {
            case Unit::CargoType::CARGO_TYPE_RAW: {
                cargo.raw += (*it).storage;
                capacity.raw += (*it).GetBaseValues()->GetAttribute(ATTRIB_STORAGE);
            } break;

            case Unit::CargoType::CARGO_TYPE_FUEL: {
                cargo.fuel += (*it).storage;
                capacity.fuel += (*it).GetBaseValues()->GetAttribute(ATTRIB_STORAGE);
            } break;

            case Unit::CargoType::CARGO_TYPE_GOLD: {
                cargo.gold += (*it).storage;
                capacity.gold += (*it).GetBaseValues()->GetAttribute(ATTRIB_STORAGE);
            } break;
        }
    }

    const auto team_units = UnitsManager_TeamInfo[m_team].team_units;
    const auto adump_capacity = team_units->GetBaseUnitValues(ADUMP)->GetAttribute(ATTRIB_STORAGE);

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        if ((*it).GetUnitType() == MININGST && (*it).IsActivelyBuilding()) {
            Rect bounds;
            int16_t raw;
            int16_t fuel;
            int16_t gold;

            (*it).GetBounds(&bounds);

            Survey_GetTotalResourcesInArea(bounds.ulx, bounds.uly, 1, &raw, &gold, &fuel, false, m_team);

            raw_mining_max += raw;
            fuel_mining_max += fuel;
            gold_mining_max += gold;

            // do not count the mediocre storage capacity of planned mining stations under a given capacity threshold
            if (capacity.raw < 2 * adump_capacity) {
                continue;
            }
        }

        switch (ResourceManager_GetUnit((*it).GetUnitType()).GetCargoType()) {
            case Unit::CargoType::CARGO_TYPE_RAW: {
                capacity.raw += team_units->GetCurrentUnitValues((*it).GetUnitType())->GetAttribute(ATTRIB_STORAGE);
            } break;

            case Unit::CargoType::CARGO_TYPE_FUEL: {
                capacity.fuel += team_units->GetCurrentUnitValues((*it).GetUnitType())->GetAttribute(ATTRIB_STORAGE);
            } break;

            case Unit::CargoType::CARGO_TYPE_GOLD: {
                capacity.gold += team_units->GetCurrentUnitValues((*it).GetUnitType())->GetAttribute(ATTRIB_STORAGE);
            } break;
        }
    }

    if (raw_mining_max > 0 && (cargo.raw >= (capacity.raw * 3) / 4 || capacity.raw < 2 * adump_capacity)) {
        CreateBuilding(ADUMP, this, TASK_PRIORITY_BUILDING_DUMP);
    }

    if (fuel_mining_max > 0 && cargo.fuel >= (capacity.fuel * 3) / 4) {
        CreateBuilding(FDUMP, this, TASK_PRIORITY_BUILDING_DUMP);
    }

    if (gold_mining_max > 0 && cargo.gold >= (capacity.gold * 3) / 4 && Builder_IsBuildable(m_team, GOLDSM)) {
        CreateBuilding(GOLDSM, this, TASK_PRIORITY_BUILDING_DUMP);
    }
}

void TaskManageBuildings::RemoveSelf() {
    units.Clear();
    tasks.Clear();

    m_parent = nullptr;

    TaskManager.RemoveTask(*this);
}

void TaskManageBuildings::RemoveUnit(UnitInfo& unit) { units.Remove(unit); }

void TaskManageBuildings::EventUnitDestroyed(UnitInfo& unit) { units.Remove(unit); }

bool TaskManageBuildings::CreateBuilding(ResourceID unit_type, Task* task, uint16_t task_priority) {
    Point site;
    bool result;

    AILOG(log, "Manager: Create {}", ResourceManager_GetUnit(unit_type).GetSingularName().data());

    if (Builder_IsBuildable(m_team, unit_type)) {
        if (Task_EstimateTurnsTillMissionEnd() >=
            UnitsManager_GetCurrentUnitValues(&UnitsManager_TeamInfo[m_team], unit_type)->GetAttribute(ATTRIB_TURNS)) {
            uint32_t unit_counters[UNIT_END];

            memset(&unit_counters, 0, sizeof(unit_counters));

            for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
                if ((*it).ComparePriority(task_priority + TASK_PRIORITY_OFFSET_CENSUS_SLACK) <= 0) {
                    ++unit_counters[(*it).GetUnitType()];
                }
            }

            const auto builder_type = Builder_GetBuilderType(m_team, unit_type);
            int64_t builder_count = 0;
            int64_t unit_count = 0;

            for (auto it = UnitsManager_MobileLandSeaUnits.Begin(), it_end = UnitsManager_MobileLandSeaUnits.End();
                 it != it_end; ++it) {
                if ((*it).team == m_team && (*it).GetUnitType() == builder_type) {
                    ++builder_count;
                }
            }

            for (const auto unit : Builder_GetBuildableUnits(m_team, builder_type)) {
                unit_count += unit_counters[unit];
            }

            if (builder_count * 2 + 1 > unit_count) {
                bool is_site_found;

                if (unit_type == RADAR) {
                    is_site_found = FindSiteForRadar(nullptr, site);

                } else if (unit_type == GUNTURRT || unit_type == ANTIMSSL || unit_type == ARTYTRRT ||
                           unit_type == ANTIAIR) {
                    is_site_found = FindDefenseSite(unit_type, nullptr, site, 5, task_priority, nullptr);

                } else {
                    is_site_found = FindSite(unit_type, nullptr, site, task_priority);
                }

                if (is_site_found) {
                    SmartPointer<TaskCreateBuilding> create_building_task(
                        new (std::nothrow) TaskCreateBuilding(task, task_priority, unit_type, site, this));

                    AddCreateOrder(&*create_building_task);

                    if (TaskManageBuildings_NeedsDefense(unit_type)) {
                        OrderPointDefense(*create_building_task, task_priority);
                    }

                    result = true;

                } else {
                    AILOG_LOG(log, "No site found.");

                    result = false;
                }

            } else {
                result = false;
            }

        } else {
            AILOG_LOG(log, "Not enough time.");

            result = false;
        }

    } else {
        AILOG_LOG(log, "Illegal type.");

        result = false;
    }

    return result;
}

bool TaskManageBuildings::ReconnectBuildings() {
    bool result;

    if (units.GetCount() > 0 || tasks.GetCount() > 0) {
        const World* world = ResourceManager_GetActiveWorld();
        AccessMap access_map(world);
        Point site;

        if (MarkBuildings(access_map, site, MARKER_BUILT_SQUARE)) {
            AILOG(log, "Reconnect buildings.");

            MarkUnreachedSquares(access_map);
            MarkConnections(access_map, site, MARKER_BUILT_SQUARE);

            for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
                ResourceID unit_type = (*it).GetUnitType();

                if ((*it).IsActivelyBuilding() && unit_type != CNCT_4W && unit_type != WTRPLTFM &&
                    unit_type != BRIDGE) {
                    Rect bounds;

                    (*it).GetBounds(&bounds);

                    if (FindMarkedSite(access_map, &bounds)) {
                        for (site.x = bounds.ulx; site.x < bounds.lrx; ++site.x) {
                            for (site.y = bounds.uly; site.y < bounds.lry; ++site.y) {
                                if (access_map(site.x, site.y) == MARKER_CONSTRUCTION_SQUARE) {
                                    MarkConnections(access_map, site, MARKER_CONSTRUCTION_SQUARE);
                                }
                            }
                        }
                    }
                }
            }

            result = false;

            for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
                if (IsConnectionWanted((*it).GetUnitType())) {
                    Rect bounds;

                    (*it).GetBounds(&bounds);

                    if (ReconnectBuilding(access_map, &bounds, MARKER_BUILT_SQUARE)) {
                        result = true;
                    }
                }
            }

            for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
                if ((*it).IsActivelyBuilding() && IsConnectionWanted((*it).GetUnitType())) {
                    Rect bounds;

                    (*it).GetBounds(&bounds);

                    if (ReconnectBuilding(access_map, &bounds, MARKER_CONSTRUCTION_SQUARE)) {
                        result = true;
                    }
                }
            }

            RankPlannedConnectors();

            AILOG_LOG(log, "Finished reconnecting.");

        } else {
            result = false;
        }

    } else {
        result = false;
    }

    return result;
}

void TaskManageBuildings::PlanBoardwalks() {
    AILOG(log, "Plan boardwalks.");

    if (Builder_IsBuildable(m_team, BRIDGE)) {
        AccessMap map(ResourceManager_GetActiveWorld());
        std::vector<Rect> buildings;
        Rect bounds;

        TaskCreateBuilding::MarkBridgeAreas(map, m_team);
        TaskCreateBuilding::PopulateMap(map, m_team);

        for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
            if (TaskManageBuildings_HasBoardwalks((*it).GetUnitType())) {
                (*it).GetBounds(&bounds);
                buildings.push_back(bounds);
            }
        }

        for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
            if ((*it).IsActivelyBuilding() && TaskManageBuildings_HasBoardwalks((*it).GetUnitType())) {
                (*it).GetBounds(&bounds);
                buildings.push_back(bounds);
            }
        }

        for (const Rect& building : buildings) {
            for (int32_t x = std::max(0, building.ulx - 1); x <= building.lrx && x < ResourceManager_MapSize.x; ++x) {
                for (int32_t y = std::max(0, building.uly - 1); y <= building.lry && y < ResourceManager_MapSize.y;
                     ++y) {
                    const Point site(x, y);

                    if (map(x, y) == 1 && TaskManageBuildings_IsBeside(site, building) &&
                        Access_IsAccessible(BRIDGE, m_team, x, y, AccessModifier_EnemySameClassBlocks)) {
                        AILOG_LOG(log, "Create boardwalk at [{},{}].", x + 1, y + 1);

                        SmartPointer<TaskCreateBuilding> create_building_task(new (std::nothrow) TaskCreateBuilding(
                            this, TASK_PRIORITY_BRIDGE_BASE | TASK_PRIORITY_OFFSET_HALF_TIER, BRIDGE, site, this));

                        AddCreateOrder(&*create_building_task);

                        // a cell beside two buildings gets one bridge
                        map(x, y) = 2;
                    }
                }
            }
        }
    }
}

bool TaskManageBuildings::IsBoardwalkWanted(Point site) {
    bool result = false;

    for (int32_t direction = 0; direction < 8 && !result; direction += 2) {
        Point position = site;

        position += DIRECTION_OFFSETS[direction];

        if (position.x >= 0 && position.x < ResourceManager_MapSize.x && position.y >= 0 &&
            position.y < ResourceManager_MapSize.y) {
            const auto cell_units = Hash_MapHash[position];

            if (cell_units) {
                for (auto it = cell_units->Begin(), it_end = cell_units->End(); it != it_end && !result; ++it) {
                    result = (*it).team == m_team && (*it).hits > 0 &&
                             TaskManageBuildings_HasBoardwalks((*it).GetUnitType());
                }
            }
        }
    }

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end && !result; ++it) {
        if (TaskManageBuildings_HasBoardwalks((*it).GetUnitType())) {
            Rect bounds;

            (*it).GetBounds(&bounds);

            result = TaskManageBuildings_IsBeside(site, bounds);
        }
    }

    return result;
}

/* Whether the connection assistant joins a building of the type to its complex.
 */
bool TaskManageBuildings::IsConnectionWanted(ResourceID unit_type) {
    return unit_type != CNCT_4W && unit_type != WTRPLTFM && unit_type != BRIDGE && unit_type != GUNTURRT &&
           unit_type != ARTYTRRT && unit_type != ANTIMSSL && unit_type != ANTIAIR && unit_type != RADAR;
}

/* The rank of the connectors that join a finished building of the type to its complex: high when the building uses
 * materials or workers of the complex, medium otherwise.
 */
uint16_t TaskManageBuildings::GetConnectorPriority(ResourceID unit_type) {
    uint16_t result = TASK_PRIORITY_BUILDING_CONNECTOR;

    if (Cargo_GetRawConsumptionRate(unit_type, 1) <= 0 && Cargo_GetLifeConsumptionRate(unit_type) <= 0) {
        result += TASK_PRIORITY_OFFSET_CONNECTOR;
    }

    return result;
}

/* Gives every planned connector the rank of the most urgent unconnected finished building it serves, the low rank when
 * it serves none, which leaves buildings under construction to the low rank. A connector serves the buildings it joins
 * to, alone or with other planned connectors and unconnected built squares.
 */
void TaskManageBuildings::RankPlannedConnectors() {
    const World* world = ResourceManager_GetActiveWorld();
    AccessMap access_map(world);
    Point site;

    AILOG(log, "Rank planned connectors.");

    if (MarkBuildings(access_map, site, MARKER_PLANNED_SQUARE)) {
        const uint16_t low_priority = TASK_PRIORITY_BUILDING_CONNECTOR + 2 * TASK_PRIORITY_OFFSET_CONNECTOR;
        std::vector<uint16_t> ranks(ResourceManager_MapSize.x * ResourceManager_MapSize.y, UINT16_MAX);

        MarkConnections(access_map, site, MARKER_BUILT_SQUARE);

        for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
            if (IsConnectionWanted((*it).GetUnitType())) {
                Rect bounds;

                (*it).GetBounds(&bounds);

                if (access_map(bounds.ulx, bounds.uly) == MARKER_BUILT_SQUARE) {
                    TaskManageBuildings_RankServedConnectors(access_map, ranks, bounds,
                                                             GetConnectorPriority((*it).GetUnitType()));
                }
            }
        }

        for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
            if ((*it).GetUnitType() == CNCT_4W) {
                Rect bounds;
                uint16_t task_priority;

                (*it).GetBounds(&bounds);

                task_priority = ranks[bounds.uly * ResourceManager_MapSize.x + bounds.ulx];

                if (task_priority == UINT16_MAX) {
                    task_priority = low_priority;
                }

                if ((*it).GetPriority() != task_priority) {
                    AILOG_LOG(log, "Connector at [{},{}]: priority {:#x} to {:#x}.", bounds.ulx + 1, bounds.uly + 1,
                              (*it).GetPriority(), task_priority);

                    (*it).SetPriority(task_priority);
                }
            }
        }
    }
}

/* A finished building that a unit type it makes cannot leave gets one of the bridges planned around it raised to the
 * rank of the connectors that join finished buildings, the first whose site the builders get to.
 */
void TaskManageBuildings::OpenShutFactories() {
    const ResourceID builder_type = Builder_GetBuilderType(m_team, BRIDGE);

    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        if (builder_type != INVALID_ID && TaskManageBuildings_IsShut(*it)) {
            const ReachMap& reach_map = AiPlayer_Teams[m_team].GetReachMap(builder_type);
            TaskCreateBuilding* best_task{nullptr};
            bool is_raised{false};
            Rect bounds;
            Rect ring;

            (*it).GetBounds(&bounds);

            rect_init(&ring, bounds.ulx - 1, bounds.uly - 1, bounds.lrx + 1, bounds.lry + 1);

            for (auto task = tasks.Begin(), task_end = tasks.End(); task != task_end; ++task) {
                Point site = (*task).DeterminePosition();

                if ((*task).GetUnitType() == BRIDGE && !(*task).IsActivelyBuilding() &&
                    Access_IsInsideBounds(&ring, &site)) {
                    if ((*task).GetPriority() <= TASK_PRIORITY_BUILDING_CONNECTOR) {
                        is_raised = true;

                    } else if (!best_task && reach_map.IsReached(site)) {
                        best_task = task->Get();
                    }
                }
            }

            if (!is_raised && best_task) {
                [[maybe_unused]] const Point site = best_task->DeterminePosition();

                AILOG(log, "{} at [{},{}] has no exit, bridge at [{},{}]: priority {:#x} to {:#x}.",
                      ResourceManager_GetUnit((*it).GetUnitType()).GetSingularName().data(), bounds.ulx + 1,
                      bounds.uly + 1, site.x + 1, site.y + 1, best_task->GetPriority(),
                      static_cast<uint16_t>(TASK_PRIORITY_BUILDING_CONNECTOR));

                best_task->Prioritize(TASK_PRIORITY_BUILDING_CONNECTOR);
            }
        }
    }
}

void TaskManageBuildings::CheckWorkers() {
    int32_t total_consumption = 0;

    AILOG(log, "Task Manage Buildings: Check Workers.");

    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        int32_t consumption_rate = Cargo_GetLifeConsumptionRate((*it).GetUnitType());

        if (consumption_rate > 0) {
            total_consumption += consumption_rate;
        }
    }

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        if ((*it).IsActivelyBuilding()) {
            int32_t consumption_rate = Cargo_GetLifeConsumptionRate((*it).GetUnitType());

            if (consumption_rate > 0) {
                total_consumption += consumption_rate;
            }
        }
    }

    {
        int32_t consumption_rate = -Cargo_GetLifeConsumptionRate(HABITAT);
        int32_t habitat_demand = (total_consumption + consumption_rate - 1) / consumption_rate;

        CreateBuildings(habitat_demand, HABITAT, TASK_PRIORITY_BUILDING_HABITAT);
    }
}

bool TaskManageBuildings::CheckPower() {
    int32_t power_consumption = 0;
    int32_t power_generation = 0;
    int32_t total_power_generation = 0;
    int32_t total_storage = 0;

    AILOG(log, "Task Manage Buildings: Check Power.");

    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        int32_t power_consumption_rate = Cargo_GetPowerConsumptionRate((*it).GetUnitType());

        if (power_consumption_rate >= 0) {
            power_consumption += power_consumption_rate;

        } else {
            power_generation -= power_consumption_rate;
        }

        if (ResourceManager_GetUnit((*it).GetUnitType()).GetCargoType() == Unit::CargoType::CARGO_TYPE_AIR) {
            total_storage += (*it).storage;
        }
    }

    int32_t turns_to_build = BuildMenu_GetTurnsToBuild(POWERSTN, m_team);

    total_power_generation = power_generation;

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        if ((*it).GetUnitType() == POWGEN) {
            ++total_power_generation;
        }

        if ((*it).IsActivelyBuilding() && (*it).GetUnitType() == POWERSTN) {
            int32_t power_consumption_rate = (*it).EstimateBuildTime();

            turns_to_build = std::min(turns_to_build, power_consumption_rate);
        }
    }

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        if ((*it).IsActivelyBuilding() && (*it).EstimateBuildTime() < turns_to_build) {
            int32_t power_consumption_rate = Cargo_GetPowerConsumptionRate((*it).GetUnitType());

            if (power_consumption_rate > 0) {
                power_consumption += power_consumption_rate;
            }
        }
    }

    {
        int32_t power_generation_rate1 = -Cargo_GetPowerConsumptionRate(POWERSTN);
        int32_t power_generation_rate2 = -Cargo_GetPowerConsumptionRate(POWGEN);
        int32_t fuel_consumption_rate1 = Cargo_GetFuelConsumptionRate(POWERSTN);
        int32_t fuel_consumption_rate2 = Cargo_GetFuelConsumptionRate(POWGEN);

        if (total_storage < 50) {
            int32_t power_station_demand =
                power_generation_rate1 - ((fuel_consumption_rate1 * power_generation_rate2) / fuel_consumption_rate2);

            power_station_demand = (power_consumption + power_station_demand) / power_generation_rate1;

            if (CreateBuildings(power_station_demand, POWERSTN, TASK_PRIORITY_BUILDING_POWER)) {
                return true;
            }
        }

        if (power_consumption > total_power_generation && CreateBuilding(POWGEN, this, TASK_PRIORITY_BUILDING_POWER)) {
            return true;

        } else {
            return false;
        }
    }
}

bool TaskManageBuildings::FindSiteForRadar(TaskCreateBuilding* task, Point& site) {
    const World* world = ResourceManager_GetActiveWorld();
    AccessMap access_map(world);
    bool is_found;
    bool result;

    if (EvaluateNeedForRadar(access_map, task)) {
        Point location;
        int32_t access_map_value;
        int32_t best_access_map_value{INT32_MAX};
        std::vector<Shop> shops;
        WayMap way_map;

        AILOG(log, "Find site for radar.");

        MouseEvent::ProcessInput();

        FindShops(shops, task);

        for (const Shop& shop : shops) {
            const Rect ring = TaskManageBuildings_GetShopRing(shop.bounds);

            for (location.x = ring.ulx; location.x < ring.lrx; ++location.x) {
                for (location.y = ring.uly; location.y < ring.lry; ++location.y) {
                    access_map(location.x, location.y) = 0;
                }
            }
        }

        FindWays(way_map, RADAR, task);

        for (location.x = 0; location.x < ResourceManager_MapSize.x; ++location.x) {
            for (location.y = 0; location.y < ResourceManager_MapSize.y; ++location.y) {
                if (way_map.ways[location.y * ResourceManager_MapSize.x + location.x]) {
                    access_map(location.x, location.y) = 0;
                }
            }
        }

        const std::vector<Point> zones = AiPlayer_Teams[m_team].GetKillZones().GetZones();
        int32_t best_front_distance{-1};

        is_found = false;

        for (location.x = 1; location.x < ResourceManager_MapSize.x - 1; ++location.x) {
            for (location.y = 1; location.y < ResourceManager_MapSize.y - 1; ++location.y) {
                if (access_map(location.x, location.y)) {
                    access_map_value = (255 - access_map(location.x, location.y)) << 16;

                    if (!is_found || access_map_value <= best_access_map_value) {
                        const int32_t front_distance = TaskManageBuildings_GetFrontDistance(m_team, location, zones);

                        if (front_distance >= 0) {
                            access_map_value += front_distance;

                        } else {
                            access_map_value += Access_GetApproximateDistance(location, building_site);
                        }

                        if (!is_found || access_map_value < best_access_map_value) {
                            is_found = true;
                            site = location;
                            best_access_map_value = access_map_value;
                            best_front_distance = front_distance;
                        }
                    }
                }
            }
        }

        if (is_found && best_front_distance >= 0) {
            AILOG_LOG(log, "Radar site [{},{}] covers {} buildings and lies about {} cells from the front.", site.x + 1,
                      site.y + 1, static_cast<int32_t>(access_map(site.x, site.y)), best_front_distance / 2);
        }

        result = is_found;

    } else {
        result = false;
    }

    return result;
}

void TaskManageBuildings::AddCreateOrder(TaskCreateBuilding* task) {
    tasks.PushBack(*task);
    TaskManager.AppendTask(*task);
}

/* Whether the team's computer builds gun turrets.
 */
bool TaskManageBuildings::BuildsGunTurrets() {
    return ResourceManager_GetSettings()->GetNumericValue("opponent") >= OPPONENT_TYPE_APPRENTICE &&
           Builder_IsBuildable(m_team, GUNTURRT);
}

/* Orders a gun turret beside a planned building whose ring holds a defense site that wants one: no gun turret or
 * missile launcher of the team reaches it, built or planned, and a turret there would not stand idle. The new turret
 * and the planned ones that reach the building take the building's rank where that is the more urgent one, so that the
 * turret stands before or with the building.
 */
void TaskManageBuildings::OrderPointDefense(TaskCreateBuilding& building, uint16_t task_priority) {
    if (BuildsGunTurrets() &&
        Task_EstimateTurnsTillMissionEnd() >=
            UnitsManager_GetCurrentUnitValues(&UnitsManager_TeamInfo[m_team], GUNTURRT)->GetAttribute(ATTRIB_TURNS)) {
        const uint16_t turret_priority = std::min<uint16_t>(task_priority, TASK_PRIORITY_BUILDING_DEFENSE);
        Rect bounds;
        Point site;

        AILOG(log, "Order point defense for {}.", building.WriteStatusLog());

        building.GetBounds(&bounds);

        for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
            const ResourceID turret_type = (*it).GetUnitType();

            if ((turret_type == GUNTURRT || turret_type == ANTIMSSL) && !(*it).IsActivelyBuilding() &&
                (*it).ComparePriority(turret_priority) > 0 &&
                TaskManageBuildings_IsInRange((*it).DeterminePosition(),
                                              UnitsManager_TeamInfo[m_team]
                                                  .team_units->GetCurrentUnitValues(turret_type)
                                                  ->GetAttribute(ATTRIB_RANGE),
                                              bounds)) {
                AILOG_LOG(log, "{}: priority {:#x} to {:#x}.", (*it).WriteStatusLog(), (*it).GetPriority(),
                          turret_priority);

                (*it).Prioritize(turret_priority);
            }
        }

        if (FindDefenseSite(GUNTURRT, nullptr, site, 1, TASK_PRIORITY_BUILDING_DEFENSE, &bounds)) {
            SmartPointer<TaskCreateBuilding> turret_task(
                new (std::nothrow) TaskCreateBuilding(this, turret_priority, GUNTURRT, site, this));

            AILOG_LOG(log, "Gun turret at [{},{}], priority {:#x}.", site.x + 1, site.y + 1, turret_priority);

            AddCreateOrder(&*turret_task);

        } else {
            AILOG_LOG(log, "The ring is covered.");
        }
    }
}

/* Finds the defense site that wants a turret of the type most; among equals the one least behind the front of its base,
 * then the one nearest to the team's target. No site wants a turret that would stand idle there. With the bounds of a
 * building given, standing or planned, only that building's ring is searched.
 */
bool TaskManageBuildings::FindDefenseSite(ResourceID unit_type, TaskCreateBuilding* task, Point& site, int32_t value,
                                          uint16_t task_priority, const Rect* building) {
    bool result;

    AILOG(log, "Find defense site for {}.", ResourceManager_GetUnit(unit_type).GetSingularName().data());

    if (ResourceManager_MapSize.x > 0 && ResourceManager_MapSize.y > 0) {
        uint16_t** construction_map = CreateMap();
        bool is_site_found = false;
        Point location;
        const World* world = ResourceManager_GetActiveWorld();
        AccessMap access_map(world);
        Point target_location = AiPlayer_Teams[m_team].GetTargetLocation();
        int32_t access_map_value;
        int32_t best_access_map_value = 1;
        int32_t distance;
        int32_t minimum_distance{INT32_MAX};
        std::vector<int32_t> depths;
        int32_t best_depth{INT32_MAX};

        MouseEvent::ProcessInput();

        if (building) {
            MarkDefenseRing(construction_map, access_map, *building, value);
            FillMap(construction_map, building->ulx, building->uly, building->lrx, building->lry, AREA_BUILT_IN);

        } else {
            MarkDefenseSites(construction_map, access_map, task, value);
        }

        WayMap way_map;

        ClearBuildingAreas(construction_map, unit_type);
        ClearPlannedBuildings(construction_map, task, unit_type, task_priority);
        MarkShopRings(construction_map, task);
        FindWays(way_map, unit_type, task);
        MarkWays(construction_map, way_map);
        LimitBlockSize(construction_map, 1);
        MarkUnreachedSites(construction_map, task, unit_type);

        MouseEvent::ProcessInput();

        ClearDefenseSites(access_map, unit_type, task, task_priority);

        if (unit_type == GUNTURRT || unit_type == ARTYTRRT) {
            ClearDefenseSites(access_map, ANTIMSSL, task, task_priority);
        }

        ClearIdleDefenseSites(construction_map, access_map, unit_type, task, building, depths);

        for (location.x = 1; location.x < ResourceManager_MapSize.x - 1; ++location.x) {
            for (location.y = 1; location.y < ResourceManager_MapSize.y - 1; ++location.y) {
                access_map_value = access_map(location.x, location.y);

                if (access_map_value >= best_access_map_value && construction_map[location.x][location.y] < AREA_FREE) {
                    const int32_t depth = depths[location.y * ResourceManager_MapSize.x + location.x];

                    distance = Access_GetApproximateDistance(location, target_location);

                    if (!is_site_found || access_map_value > best_access_map_value || depth < best_depth ||
                        (depth == best_depth && distance < minimum_distance)) {
                        if (IsSafeSite(construction_map, location, unit_type)) {
                            is_site_found = true;
                            site = location;
                            minimum_distance = distance;
                            best_depth = depth;
                            best_access_map_value = access_map_value;
                        }
                    }
                }
            }
        }

        if (is_site_found) {
            Rect bounds;

            if (best_depth >= 0) {
                AILOG_LOG(log, "Site [{},{}] lies {} cells behind the front.", site.x + 1, site.y + 1, best_depth);
            }

            rect_init(&bounds, site.x, site.y, site.x + 1, site.y + 1);

            for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
                if ((*it).GetUnitType() == BRIDGE && !(*it).IsActivelyBuilding()) {
                    Point position = (*it).DeterminePosition();

                    if (Access_IsInsideBounds(&bounds, &position)) {
                        (*it).RemoveSelf();
                    }
                }
            }
        }

        DeleteMap(construction_map);

        result = is_site_found;

    } else {
        result = false;
    }

    return result;
}

bool TaskManageBuildings::ChangeSite(TaskCreateBuilding* task, Point& site) {
    ResourceID unit_type = task->GetUnitType();
    bool is_site_found;

    AILOG(log, "Change site for {}", ResourceManager_GetUnit(unit_type).GetSingularName().data());

    if (unit_type == RADAR) {
        is_site_found = FindSiteForRadar(task, site);

    } else if (unit_type == GUNTURRT || unit_type == ANTIMSSL || unit_type == ARTYTRRT || unit_type == ANTIAIR) {
        is_site_found = FindDefenseSite(unit_type, task, site, 5, task->GetPriority(), nullptr);

    } else {
        is_site_found = FindSite(unit_type, task, site, task->GetPriority());
    }

    if (is_site_found) {
        AILOG_LOG(log, "new site [{},{}].", site.x + 1, site.y + 1);

    } else {
        AILOG_LOG(log, "No site found.");
    }

    return is_site_found;
}
