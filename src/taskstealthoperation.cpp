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

#include "taskstealthoperation.hpp"

#include <algorithm>
#include <format>
#include <utility>

#include "access.hpp"
#include "accessmap.hpp"
#include "ai.hpp"
#include "aiattack.hpp"
#include "ailog.hpp"
#include "aiplayer.hpp"
#include "cargo.hpp"
#include "game_manager.hpp"
#include "path.hpp"
#include "resource_manager.hpp"
#include "strikeplanner.hpp"
#include "task_manager.hpp"
#include "taskmove.hpp"
#include "taskobtainunits.hpp"
#include "taskrepair.hpp"
#include "taskstealthmanager.hpp"
#include "tasktransport.hpp"
#include "taskwaittoattack.hpp"
#include "transportermap.hpp"
#include "units_manager.hpp"
#include "world.hpp"
#include "zonewalker.hpp"

/* The submarines of a volley for which a strike takes one spare.
 */
static constexpr int32_t TaskStealthOperation_VolleyPerSpare{4};

/* The radius around the center of a post within which a unit takes its cell, and the cells beyond the radius of a base
 * within which it looks for one.
 */
static constexpr int32_t TaskStealthOperation_PostRadius{6};
static constexpr int32_t TaskStealthOperation_BaseMargin{2};

/* The turns in a row with failed moves after which a capture or a sabotage gives up, and with its target out of the
 * strike rule after which a strike does.
 */
static constexpr int32_t TaskStealthOperation_BlockedTurnLimit{2};

/* The turns in a row in which a strike gets nowhere after which it gives up. The team has mostly forgotten a ship that
 * left its sight by then, which ends the strike as well.
 */
static constexpr int32_t TaskStealthOperation_IdleTurnLimit{5};

/* The turns of a submarine's speed within which it gets to a target of no danger to take part in a strike on it. To a
 * dangerous one it may come from anywhere.
 */
static constexpr int32_t TaskStealthOperation_StrikeTurns{3};

/* The squared distance from a passenger's destination within which a carrier sets the passenger down there.
 */
static constexpr int32_t TaskStealthOperation_DropOffReach{3};

/* The quarter speed points that walks of a unit cost from its cell to the cells of a square around it, as its moves
 * pay them, within a budget.
 */
struct TaskStealthOperation_Walk {
    Point corner;
    int32_t width{0};
    int32_t height{0};
    int32_t budget{0};
    std::vector<int32_t> costs;
};

/* A center around which a unit looks for the cell of its post, and the radius of the search.
 */
struct TaskStealthOperation_PostCenter {
    Point center;
    int32_t radius;
};

/* The records of a team's complex members that the team knows: the members, the cells that they cover as sorted map
 * offsets with the member on each, the part of each member, -1 for none yet, and the members whose neighbors wait to
 * join their part.
 */
struct TaskStealthOperation_ComplexMap {
    std::vector<SpottedUnit*> members;
    std::vector<std::pair<int32_t, int32_t>> cells;
    std::vector<int32_t> parts;
    std::vector<int32_t> queue;
};

/* The supplies that a complex member of the type makes. A mining station counts as one that makes every material.
 */
static uint8_t TaskStealthOperation_GetSupplies(ResourceID unit_type) {
    uint8_t result = 0;

    if (Cargo_GetPowerConsumptionRate(unit_type) < 0) {
        result |= STEALTH_LACK_POWER;
    }

    if (Cargo_GetLifeConsumptionRate(unit_type) < 0) {
        result |= STEALTH_LACK_WORKERS;
    }

    if (unit_type == MININGST) {
        result |= STEALTH_LACK_RAW | STEALTH_LACK_FUEL | STEALTH_LACK_GOLD;
    }

    return result;
}

/* The supplies that a complex member of the type needs.
 */
static uint8_t TaskStealthOperation_GetNeeds(ResourceID unit_type) {
    uint8_t result = 0;

    if (Cargo_GetPowerConsumptionRate(unit_type) > 0) {
        result |= STEALTH_LACK_POWER;
    }

    if (Cargo_GetLifeConsumptionRate(unit_type) > 0) {
        result |= STEALTH_LACK_WORKERS;
    }

    if (Cargo_GetRawConsumptionRate(unit_type, 1) > 0) {
        result |= STEALTH_LACK_RAW;
    }

    if (Cargo_GetFuelConsumptionRate(unit_type) > 0) {
        result |= STEALTH_LACK_FUEL;
    }

    if (Cargo_GetGoldConsumptionRate(unit_type) > 0) {
        result |= STEALTH_LACK_GOLD;
    }

    return result;
}

/* Gives the part to the members on the cell that have none yet and queues them.
 */
static void TaskStealthOperation_JoinPart(TaskStealthOperation_ComplexMap& map, int32_t grid_x, int32_t grid_y,
                                          int32_t part) {
    if (grid_x >= 0 && grid_x < ResourceManager_MapSize.x && grid_y >= 0 && grid_y < ResourceManager_MapSize.y) {
        const int32_t offset = grid_y * ResourceManager_MapSize.x + grid_x;

        for (auto it = std::lower_bound(map.cells.begin(), map.cells.end(), std::make_pair(offset, -1));
             it != map.cells.end() && it->first == offset; ++it) {
            if (map.parts[it->second] < 0) {
                map.parts[it->second] = part;
                map.queue.push_back(it->second);
            }
        }
    }
}

/* Gives the part to every member linked side by side to a queued member, and to theirs in turn.
 */
static void TaskStealthOperation_SpreadPart(TaskStealthOperation_ComplexMap& map, int32_t part) {
    while (!map.queue.empty()) {
        Rect bounds;

        map.members[map.queue.back()]->GetLastBounds(&bounds);
        map.queue.pop_back();

        for (int32_t grid_x = bounds.ulx; grid_x < bounds.lrx; ++grid_x) {
            TaskStealthOperation_JoinPart(map, grid_x, bounds.uly - 1, part);
            TaskStealthOperation_JoinPart(map, grid_x, bounds.lry, part);
        }

        for (int32_t grid_y = bounds.uly; grid_y < bounds.lry; ++grid_y) {
            TaskStealthOperation_JoinPart(map, bounds.ulx - 1, grid_y, part);
            TaskStealthOperation_JoinPart(map, bounds.lrx, grid_y, part);
        }
    }
}

static uint16_t TaskStealthOperation_GetPriority(uint8_t operation) {
    uint16_t result;

    switch (operation) {
        case STEALTH_OPERATION_RECON: {
            result = TASK_PRIORITY_STEALTH_RECON;
        } break;

        case STEALTH_OPERATION_STANDBY: {
            result = TASK_PRIORITY_STEALTH_STANDBY;
        } break;

        default: {
            result = TASK_PRIORITY_STEALTH_OPERATION;
        } break;
    }

    return result;
}

static const char* TaskStealthOperation_GetName(uint8_t operation) {
    const char* result;

    switch (operation) {
        case STEALTH_OPERATION_RECON: {
            result = "reconnaissance";
        } break;

        case STEALTH_OPERATION_CAPTURE: {
            result = "capture";
        } break;

        case STEALTH_OPERATION_SABOTAGE: {
            result = "sabotage";
        } break;

        case STEALTH_OPERATION_STRIKE: {
            result = "strike";
        } break;

        default: {
            result = "standby";
        } break;
    }

    return result;
}

static bool TaskStealthOperation_IsInWalk(const TaskStealthOperation_Walk& walk, Point site) {
    return site.x >= walk.corner.x && site.x < walk.corner.x + walk.width && site.y >= walk.corner.y &&
           site.y < walk.corner.y + walk.height;
}

static size_t TaskStealthOperation_GetWalkIndex(const TaskStealthOperation_Walk& walk, Point site) {
    return static_cast<size_t>((site.x - walk.corner.x) * walk.height + (site.y - walk.corner.y));
}

/* The quarter speed points of the walk to the site, -1 when the walk does not reach it.
 */
static int32_t TaskStealthOperation_GetWalkCost(const TaskStealthOperation_Walk& walk, Point site) {
    int32_t result = -1;

    if (TaskStealthOperation_IsInWalk(walk, site)) {
        const int32_t cost = walk.costs[TaskStealthOperation_GetWalkIndex(walk, site)];

        if (cost <= walk.budget) {
            result = cost;
        }
    }

    return result;
}

/* Fills the walks of the unit with the speed points to the cells within the radius around it.
 */
static void TaskStealthOperation_FillWalk(UnitInfo& unit, int32_t radius, int32_t speed,
                                          TaskStealthOperation_Walk* walk) {
    const Point start(unit.grid_x, unit.grid_y);
    const int32_t first_x = std::max(start.x - radius, 0);
    const int32_t first_y = std::max(start.y - radius, 0);
    const int32_t last_x = std::min(start.x + radius, ResourceManager_MapSize.x - 1);
    const int32_t last_y = std::min(start.y + radius, ResourceManager_MapSize.y - 1);
    std::vector<std::vector<Point>> queues;

    walk->corner = Point(first_x, first_y);
    walk->width = last_x - first_x + 1;
    walk->height = last_y - first_y + 1;
    walk->budget = (speed > 0) ? speed * 4 + unit.move_fraction : 0;
    walk->costs.assign(static_cast<size_t>(walk->width * walk->height), INT32_MAX);
    walk->costs[TaskStealthOperation_GetWalkIndex(*walk, start)] = 0;

    queues.resize(static_cast<size_t>(walk->budget + 1));
    queues[0].push_back(start);

    for (int32_t cost = 0; cost <= walk->budget; ++cost) {
        for (size_t i = 0; i < queues[cost].size(); ++i) {
            const Point site = queues[cost][i];

            if (walk->costs[TaskStealthOperation_GetWalkIndex(*walk, site)] == cost) {
                for (int32_t direction = 0; direction < DIRECTION_COUNT; ++direction) {
                    const Point next = site + DIRECTION_OFFSETS[direction];

                    if (TaskStealthOperation_IsInWalk(*walk, next)) {
                        const size_t index = TaskStealthOperation_GetWalkIndex(*walk, next);
                        int32_t step_cost = Access_IsAccessible(unit.GetUnitType(), unit.team, next.x, next.y,
                                                                AccessModifier_EnemySameClassBlocks);

                        if (direction & 1) {
                            step_cost = (step_cost * 3) / 2;
                        }

                        if (step_cost > 0 && cost + step_cost <= walk->budget &&
                            cost + step_cost < walk->costs[index]) {
                            walk->costs[index] = cost + step_cost;
                            queues[cost + step_cost].push_back(next);
                        }
                    }
                }
            }
        }
    }
}

/* The cell nearest to the unit, of a surface it moves on and reaches, that the team has not searched; false when there
 * is none.
 */
static bool TaskStealthOperation_FindUnsearchedCell(UnitInfo& unit, Point* cell) {
    const AiPlayer& player = AiPlayer_Teams[unit.team];
    const World* const world = ResourceManager_GetActiveWorld();
    const uint32_t surfaces = ResourceManager_GetUnit(unit.GetUnitType()).GetLandType();
    TransporterMap transporter_map(&unit, 0x01, CAUTION_LEVEL_NONE, TaskMove::GetFerryType(unit));
    int32_t best_distance = INT32_MAX;
    bool result = false;

    for (int32_t grid_x = 0; grid_x < ResourceManager_MapSize.x; ++grid_x) {
        for (int32_t grid_y = 0; grid_y < ResourceManager_MapSize.y; ++grid_y) {
            const Point site(grid_x, grid_y);

            if ((world->GetSurfaceType(grid_x, grid_y) & surfaces) && !player.IsSearched(site, surfaces)) {
                const int32_t distance = Access_GetSquaredDistance(&unit, site);

                if (distance < best_distance && transporter_map.Search(site)) {
                    *cell = site;
                    best_distance = distance;
                    result = true;
                }
            }
        }
    }

    return result;
}

/* Adds the centers of the bases, nearest to the site first, each with its radius and a margin.
 */
static void TaskStealthOperation_AddBaseCenters(const std::vector<BaseCircle>& bases, Point site,
                                                std::vector<TaskStealthOperation_PostCenter>& centers) {
    std::vector<bool> is_added(bases.size(), false);

    for (size_t count = 0; count < bases.size(); ++count) {
        size_t nearest = bases.size();

        for (size_t i = 0; i < bases.size(); ++i) {
            if (!is_added[i] &&
                (nearest == bases.size() || Access_GetSquaredDistance(site, bases[i].center) <
                                                Access_GetSquaredDistance(site, bases[nearest].center))) {
                nearest = i;
            }
        }

        is_added[nearest] = true;

        centers.push_back({bases[nearest].center, std::max(TaskStealthOperation_PostRadius,
                                                           bases[nearest].radius + TaskStealthOperation_BaseMargin)});
    }
}

/* Whether other units of the unit's team see the site already.
 */
static bool TaskStealthOperation_IsWatched(UnitInfo& unit, Point site) {
    const auto& heat_map = UnitsManager_TeamInfo[unit.team].heat_map;
    const int32_t scan = unit.GetBaseValues()->GetAttribute(ATTRIB_SCAN);
    const uint32_t own_sight = (Access_GetSquaredDistance(&unit, site) <= scan * scan) ? 1 : 0;

    return heat_map && heat_map->GetComplete(site.x, site.y) > own_sight;
}

/* The price of the submarines of the team that the enemies' reaction fire around the target destroys.
 */
static int32_t TaskStealthOperation_GetLoss(uint16_t team, const SpottedUnit& target) {
    const ThreatModel* const threat_model = AiPlayer_Teams[team].GetThreatModel();
    int32_t result = 0;

    if (threat_model) {
        UnitValues* const values = UnitsManager_GetCurrentUnitValues(&UnitsManager_TeamInfo[team], SUBMARNE);
        const std::vector<ThreatModel::Stop> stops{{target.GetLastPosition(), ThreatModel::GetFiringRiskLevel(SUBMARNE),
                                                    values->GetAttribute(ATTRIB_ARMOR), INT16_MAX, 1}};
        std::vector<ThreatModel::Reactor> reactors;
        std::vector<ThreatModel::StopResult> results;

        threat_model->SimulateReactions(stops, reactors, results);

        result = results.front().damage / std::max(1, values->GetAttribute(ATTRIB_HITS)) *
                 Ai_GetNormalRateBuildCost(SUBMARNE, team);
    }

    return result;
}

/* Whether the plan destroys the strike's own target, or at least the price of a submarine of the team instead of it.
 */
static bool TaskStealthOperation_IsWorthVolley(uint16_t team, const StrikePlanner::Plan& plan,
                                               const SpottedUnit& target) {
    bool result = plan.gain >= Ai_GetNormalRateBuildCost(SUBMARNE, team);

    for (const StrikePlanner::Part& part : plan.parts) {
        result = result || part.target == &target;
    }

    return result;
}

TaskStealthOperation::TaskStealthOperation(Task* manager, uint8_t operation_, SpottedUnit* target_)
    : Task(manager->GetTeam(), manager, TaskStealthOperation_GetPriority(operation_)),
      operation(operation_),
      target(target_) {}

TaskStealthOperation::~TaskStealthOperation() {}

bool TaskStealthOperation::HoldsFire(UnitInfo* unit) {
    return unit->GetUnitType() != COMMANDO && UnitInfo_IsStealthUnitType(unit->GetUnitType());
}

int32_t TaskStealthOperation::GetSpeedAfterShots(UnitValues* values, int32_t speed, int32_t shots, int32_t steps,
                                                 int32_t count) {
    const int32_t base_speed = values->GetAttribute(ATTRIB_SPEED);
    const int32_t base_rounds = values->GetAttribute(ATTRIB_ROUNDS);
    const bool is_move_and_fire = values->GetAttribute(ATTRIB_MOVE_AND_FIRE) != 0;
    int32_t result = -1;

    speed -= steps;

    if (speed >= 0 && base_speed > 0 && base_rounds > 0) {
        if (!is_move_and_fire && steps > 0) {
            shots = std::min(shots, (base_rounds * speed) / base_speed);
        }

        if (count > 0 && shots >= count) {
            for (int32_t i = 0; i < count; ++i) {
                --shots;

                if (!is_move_and_fire) {
                    speed -= ((shots + 1) * base_speed) / base_rounds - (shots * base_speed) / base_rounds;
                }
            }

            result = std::max(speed, 0);
        }
    }

    return result;
}

int32_t TaskStealthOperation::GetEscapeSpeed(UnitValues* values) {
    const int32_t speed =
        GetSpeedAfterShots(values, values->GetAttribute(ATTRIB_SPEED), values->GetAttribute(ATTRIB_ROUNDS), 0, 1);

    return (speed > 0) ? (speed + 1) / 2 : 0;
}

int32_t TaskStealthOperation::GetApproachSteps(UnitValues* values) {
    const int32_t speed = values->GetAttribute(ATTRIB_SPEED);
    const int32_t shots = values->GetAttribute(ATTRIB_ROUNDS);
    const int32_t escape_speed = GetEscapeSpeed(values);
    int32_t result = -1;

    if (escape_speed > 0) {
        for (int32_t steps = 0; steps <= speed && GetSpeedAfterShots(values, speed, shots, steps, 1) >= escape_speed;
             ++steps) {
            result = steps;
        }
    }

    return result;
}

int32_t TaskStealthOperation::GetVolleyShots(UnitValues* values, int32_t speed, int32_t shots, int32_t steps) {
    const int32_t escape_speed = GetEscapeSpeed(values);
    int32_t result = 0;

    if (escape_speed > 0) {
        while (result < shots && GetSpeedAfterShots(values, speed, shots, steps, result + 1) >= escape_speed) {
            ++result;
        }
    }

    return result;
}

int32_t TaskStealthOperation::GetStrikerShots(uint16_t team) {
    UnitValues* const values = UnitsManager_GetCurrentUnitValues(&UnitsManager_TeamInfo[team], SUBMARNE);
    const int32_t shots = std::min(values->GetAttribute(ATTRIB_ROUNDS), values->GetAttribute(ATTRIB_AMMO));
    const int32_t steps = std::max(GetApproachSteps(values), 0);

    return std::max(GetVolleyShots(values, values->GetAttribute(ATTRIB_SPEED), shots, steps), 1);
}

int32_t TaskStealthOperation::GetVolleySize(uint16_t team, const SpottedUnit& target) {
    int32_t result = 0;

    if (Access_IsValidAttackTarget(SUBMARNE, target.GetUnitType(), target.GetLastPosition())) {
        UnitValues* const values = UnitsManager_GetCurrentUnitValues(&UnitsManager_TeamInfo[team], SUBMARNE);
        const int32_t damage =
            UnitsManager_GetAttackDamage(SUBMARNE, values, target.GetUnitType(), target.GetValues(), 0) *
            GetStrikerShots(team);

        result = (target.GetHits() + damage - 1) / damage;
    }

    return result;
}

int32_t TaskStealthOperation::GetStrikeSize(uint16_t team, const SpottedUnit& target) {
    const Point position = target.GetLastPosition();
    int32_t result = GetVolleySize(team, target);

    if (result > 0) {
        UnitValues* const values = UnitsManager_GetCurrentUnitValues(&UnitsManager_TeamInfo[team], SUBMARNE);
        SmartList<SpottedUnit>& records = AiPlayer_Teams[team].GetSpottedUnits();

        for (auto it = records.Begin(), it_end = records.End(); it != it_end; ++it) {
            if (it->Get() != &target && Access_IsStealthSeaDetector((*it).GetUnitType()) && (*it).GetHits() > 0 &&
                AiPlayer_Teams[team].IsEnemyTeam((*it).GetUnitTeam())) {
                const int32_t reach =
                    (*it).GetValues()->GetAttribute(ATTRIB_SCAN) + values->GetAttribute(ATTRIB_RANGE);

                if (Access_GetSquaredDistance(position, (*it).GetLastPosition()) <= reach * reach) {
                    result += GetVolleySize(team, *it);
                }
            }
        }

        result += (result + TaskStealthOperation_VolleyPerSpare - 1) / TaskStealthOperation_VolleyPerSpare;
    }

    return result;
}

bool TaskStealthOperation::IsStrikeTarget(uint16_t team, const SpottedUnit& target) {
    const uint32_t unit_flags = target.GetUnitFlags();
    const bool is_ship_or_building =
        !(unit_flags & GROUND_COVER) &&
        ((unit_flags & STATIONARY) ||
         !(ResourceManager_GetUnit(target.GetUnitType()).GetLandType() & SURFACE_TYPE_LAND));

    return target.GetUnitTeam() != team && target.GetUnitTeam() != PLAYER_TEAM_ALIEN && target.GetHits() > 0 &&
           !target.IsArea() && is_ship_or_building && (target.IsVisible() || !target.IsStealthy()) &&
           !IsGone(team, target) && GetVolleySize(team, target) > 0 &&
           TaskStealthOperation_GetLoss(team, target) < target.GetNormalRateBuildCost() &&
           (!(unit_flags & CONNECTOR_UNIT) || GetConnectorCut(team, target).buildings > 0);
}

bool TaskStealthOperation::IsGone(uint16_t team, const SpottedUnit& target) {
    const auto& heat_map = UnitsManager_TeamInfo[team].heat_map;
    const Point position = target.GetLastPosition();

    return !target.IsVisible() && heat_map && heat_map->IsVisible(position.x, position.y);
}

bool TaskStealthOperation::IsReadyToStrike(UnitInfo& unit) { return unit.ammo > 0 && !Task_IsRepairDue(&unit, false); }

TaskStealthOperation::Ways TaskStealthOperation::FindWays(uint16_t team, const SpottedUnit& target) {
    UnitValues* const values = UnitsManager_GetCurrentUnitValues(&UnitsManager_TeamInfo[team], SUBMARNE);
    const int32_t range = values->GetAttribute(ATTRIB_RANGE);
    const Point center = target.GetLastPosition();
    SmartPointer<UnitInfo> submarine(new (std::nothrow) UnitInfo(SUBMARNE, team, UnitInfo::NO_ID));
    AccessMap access_map(ResourceManager_GetActiveWorld());
    ZoneWalker walker(center, range);
    std::vector<Point> sites;
    Rect bounds;
    Ways result;

    access_map.Init(submarine.Get(), AccessModifier_NoModifiers, CAUTION_LEVEL_NONE);
    rect_init(&bounds, 0, 0, ResourceManager_MapSize.x, ResourceManager_MapSize.y);

    result.steps.assign(ResourceManager_MapSize.x * ResourceManager_MapSize.y, INT32_MAX);
    result.limit = (AiAttack_GetDanger(target, team) > 0)
                       ? INT32_MAX - 1
                       : values->GetAttribute(ATTRIB_SPEED) * TaskStealthOperation_StrikeTurns;

    do {
        const Point site = *walker.GetCurrentLocation();

        if (access_map(site.x, site.y) && Access_IsWithinAttackRange(SUBMARNE, site, center.x, center.y, range)) {
            result.steps[site.y * ResourceManager_MapSize.x + site.x] = 0;
            sites.push_back(site);
        }
    } while (walker.FindNext());

    for (size_t i = 0; i < sites.size(); ++i) {
        const Point site = sites[i];
        const int32_t steps = result.steps[site.y * ResourceManager_MapSize.x + site.x] + 1;

        for (int32_t direction = 0; direction < DIRECTION_COUNT; ++direction) {
            Point next = site + DIRECTION_OFFSETS[direction];

            if (Access_IsInsideBounds(&bounds, &next) && access_map(next.x, next.y) &&
                result.steps[next.y * ResourceManager_MapSize.x + next.x] == INT32_MAX) {
                result.steps[next.y * ResourceManager_MapSize.x + next.x] = steps;
                sites.push_back(next);
            }
        }
    }

    return result;
}

int32_t TaskStealthOperation::GetSteps(const Ways& ways, UnitInfo& unit) {
    int32_t result = INT32_MAX;
    Rect bounds;

    unit.GetBounds(&bounds);

    const int32_t first_x = std::max(bounds.ulx - 1, 0);
    const int32_t first_y = std::max(bounds.uly - 1, 0);
    const int32_t last_x = std::min(bounds.lrx, ResourceManager_MapSize.x - 1);
    const int32_t last_y = std::min(bounds.lry, ResourceManager_MapSize.y - 1);

    for (int32_t grid_x = first_x; grid_x <= last_x; ++grid_x) {
        for (int32_t grid_y = first_y; grid_y <= last_y; ++grid_y) {
            result = std::min(result, ways.steps[grid_y * ResourceManager_MapSize.x + grid_x]);
        }
    }

    return result;
}

bool TaskStealthOperation::HasShipyard(uint16_t team, const Ways& ways) {
    const ResourceID builder_type = AiPlayer_Teams[team].GetBuilderType(SUBMARNE);
    bool result = false;

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End();
         it != it_end && !result; ++it) {
        result = (*it).team == team && (*it).GetUnitType() == builder_type && (*it).hits > 0 &&
                 GetSteps(ways, *it) <= ways.limit;
    }

    return result;
}

TaskStealthOperation::Cut TaskStealthOperation::GetConnectorCut(uint16_t team, const SpottedUnit& connector) {
    SmartList<SpottedUnit>& records = AiPlayer_Teams[team].GetSpottedUnits();
    const uint16_t owner = connector.GetUnitTeam();
    const Point position = connector.GetLastPosition();
    const Point neighbors[] = {Point(position.x, position.y - 1), Point(position.x + 1, position.y),
                               Point(position.x, position.y + 1), Point(position.x - 1, position.y)};
    TaskStealthOperation_ComplexMap map;
    int32_t part_count = 0;
    Cut result;

    for (auto it = records.Begin(), it_end = records.End(); it != it_end; ++it) {
        if (it->Get() != &connector && (*it).GetUnitTeam() == owner && (*it).GetHits() > 0 && !(*it).IsArea() &&
            UnitInfo_IsComplexMemberType((*it).GetUnitFlags())) {
            Rect bounds;

            (*it).GetLastBounds(&bounds);

            for (int32_t grid_y = bounds.uly; grid_y < bounds.lry; ++grid_y) {
                for (int32_t grid_x = bounds.ulx; grid_x < bounds.lrx; ++grid_x) {
                    map.cells.emplace_back(grid_y * ResourceManager_MapSize.x + grid_x,
                                           static_cast<int32_t>(map.members.size()));
                }
            }

            map.members.push_back(it->Get());
        }
    }

    std::sort(map.cells.begin(), map.cells.end());
    map.parts.assign(map.members.size(), -1);

    for (const Point& neighbor : neighbors) {
        TaskStealthOperation_JoinPart(map, neighbor.x, neighbor.y, part_count);

        if (!map.queue.empty()) {
            TaskStealthOperation_SpreadPart(map, part_count);

            ++part_count;
        }
    }

    if (part_count > 1) {
        std::vector<uint8_t> supplies(part_count, 0);
        uint8_t complex_supplies = 0;

        for (size_t i = 0; i < map.members.size(); ++i) {
            if (map.parts[i] >= 0) {
                supplies[map.parts[i]] |= TaskStealthOperation_GetSupplies(map.members[i]->GetUnitType());
            }
        }

        for (const uint8_t part_supplies : supplies) {
            complex_supplies |= part_supplies;
        }

        for (size_t i = 0; i < map.members.size(); ++i) {
            if (map.parts[i] >= 0) {
                const uint8_t lacks = TaskStealthOperation_GetNeeds(map.members[i]->GetUnitType()) &
                                      ~supplies[map.parts[i]] & complex_supplies;

                if (lacks) {
                    ++result.buildings;
                    result.turns += Ai_GetStrengthInTurns(*map.members[i]);
                    result.lacks |= lacks;
                }
            }
        }
    }

    return result;
}

uint8_t TaskStealthOperation::GetOperation() const { return operation; }

SpottedUnit* TaskStealthOperation::GetTarget() const { return target.Get(); }

SmartList<UnitInfo>& TaskStealthOperation::GetUnits() { return units; }

bool TaskStealthOperation::IsBlocked() const {
    return blocked_turns >= TaskStealthOperation_BlockedTurnLimit || idle_turns >= TaskStealthOperation_IdleTurnLimit;
}

const TaskStealthOperation::Ways& TaskStealthOperation::GetWays() {
    const Point site = target->GetLastPosition();

    if (ways_turn != GameManager_TurnCounter || ways_site != site) {
        ways = FindWays(m_team, *target);
        ways_turn = GameManager_TurnCounter;
        ways_site = site;
    }

    return ways;
}

bool TaskStealthOperation::IsUnitTaken(UnitInfo& unit) {
    bool result = true;

    if (operation == STEALTH_OPERATION_STRIKE && target) {
        const Ways& target_ways = GetWays();

        result =
            ((unit.flags & STATIONARY) || IsReadyToStrike(unit)) && GetSteps(target_ways, unit) <= target_ways.limit;
    }

    return result;
}

bool TaskStealthOperation::IsPartyTaken(const Ways& target_ways) {
    bool result = true;

    for (auto it = units.Begin(), it_end = units.End(); it != it_end && result; ++it) {
        result = GetSteps(target_ways, *it) <= target_ways.limit;
    }

    return result;
}

void TaskStealthOperation::ChangeTarget(SpottedUnit& new_target) {
    AILOG(log, "{}: goes for {} at [{},{}] instead.", WriteStatusLog(),
          ResourceManager_GetUnit(new_target.GetUnitType()).GetSingularName().data(), new_target.GetLastPositionX() + 1,
          new_target.GetLastPositionY() + 1);

    target = new_target;
    is_target_destroyed = false;
    planned_turn = -1;
    ways_turn = -1;
    blocked_turns = 0;
    idle_turns = 0;
    least_steps = INT32_MAX;
}

void TaskStealthOperation::CountIdleTurn() {
    const Ways& target_ways = GetWays();
    bool is_idle;

    if (static_cast<int32_t>(units.GetCount()) < GetVolleySize(m_team, *target)) {
        is_idle = !HasShipyard(m_team, target_ways);

    } else {
        int32_t steps = 0;

        for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
            steps = std::max(steps, GetSteps(target_ways, *it));
        }

        is_idle = steps >= least_steps;
        least_steps = std::min(least_steps, steps);
    }

    idle_turns = is_idle ? idle_turns + 1 : 0;
}

bool TaskStealthOperation::IsKept(const SpottedUnit& record) const {
    bool result = false;

    if (record.GetHits() > 0 && record.GetUnitTeam() != m_team &&
        (!record.GetUnit() || record.GetUnit()->team != m_team)) {
        SmartList<SpottedUnit>& records = AiPlayer_Teams[m_team].GetSpottedUnits();

        for (auto it = records.Begin(), it_end = records.End(); it != it_end && !result; ++it) {
            result = it->Get() == &record;
        }
    }

    return result;
}

bool TaskStealthOperation::IsTargetKept() const { return target && !is_target_destroyed && IsKept(*target); }

bool TaskStealthOperation::IsOver() {
    bool result;

    switch (operation) {
        case STEALTH_OPERATION_CAPTURE: {
            result = !IsTargetKept() || IsBlocked();
        } break;

        case STEALTH_OPERATION_SABOTAGE: {
            result = !units.GetCount() || !IsTargetKept() || IsBlocked();
        } break;

        case STEALTH_OPERATION_STRIKE: {
            result = volley_turn != GameManager_TurnCounter && (!IsTargetKept() || IsBlocked());
        } break;

        default: {
            result = !units.GetCount();
        } break;
    }

    return result;
}

int32_t TaskStealthOperation::GetWantedUnitCount() const {
    int32_t result;

    switch (operation) {
        case STEALTH_OPERATION_CAPTURE: {
            result = 1;
        } break;

        case STEALTH_OPERATION_STRIKE: {
            result = target ? GetStrikeSize(m_team, *target) : 0;
        } break;

        default: {
            result = 0;
        } break;
    }

    return result;
}

void TaskStealthOperation::PlanTurn() {
    if (planned_turn != GameManager_TurnCounter) {
        planned_turn = GameManager_TurnCounter;

        if (operation == STEALTH_OPERATION_CAPTURE || operation == STEALTH_OPERATION_SABOTAGE) {
            blocked_turns = is_stalled ? blocked_turns + 1 : 0;
            is_stalled = false;

        } else if (operation == STEALTH_OPERATION_STRIKE) {
            blocked_turns = (IsTargetKept() && IsStrikeTarget(m_team, *target)) ? 0 : blocked_turns + 1;

            CountIdleTurn();
        }

        blocked_units.Clear();
        strikers.clear();

        if (operation == STEALTH_OPERATION_RECON || operation == STEALTH_OPERATION_STANDBY) {
            post = Point(-1, -1);

            if (units.GetCount() > 0 && !FindPost(units.Front(), &post)) {
                post = Point(-1, -1);
            }

        } else if (operation == STEALTH_OPERATION_STRIKE && blocked_turns == 0) {
            PlanVolley();
        }
    }
}

void TaskStealthOperation::RequestUnits() {
    const int32_t wanted = GetWantedUnitCount() - static_cast<int32_t>(units.GetCount());

    if (wanted > 0 && unit_requests == 0 && IsTargetKept()) {
        SmartPointer<TaskObtainUnits> obtain_units_task(new (std::nothrow)
                                                            TaskObtainUnits(this, target->GetLastPosition()));
        const ResourceID unit_type = (operation == STEALTH_OPERATION_STRIKE) ? SUBMARNE : COMMANDO;

        for (int32_t i = 0; i < wanted; ++i) {
            obtain_units_task->AddUnit(unit_type);
        }

        ++unit_requests;

        TaskManager.AppendTask(*obtain_units_task);
    }
}

bool TaskStealthOperation::MoveTo(UnitInfo& unit, Point site, uint16_t minimum_distance, uint8_t caution_level) {
    const int32_t reserve =
        (caution_level > CAUTION_LEVEL_NONE) ? TaskMove::GetSideStepReserve(&unit, Point(unit.grid_x, unit.grid_y)) : 0;
    bool result;

    if (!TaskMove::HasSpeedBeyond(&unit, reserve) || blocked_units.Find(unit) != blocked_units.End() ||
        Access_GetSquaredDistance(&unit, site) <= minimum_distance) {
        result = false;

    } else {
        SmartPointer<TaskMove> move_task(
            new (std::nothrow) TaskMove(&unit, this, minimum_distance, caution_level, site, &MoveFinishedCallback));

        AILOG(log, "Stealth {}: move {} to [{},{}].", TaskStealthOperation_GetName(operation),
              ResourceManager_GetUnit(unit.GetUnitType()).GetSingularName().data(), site.x + 1, site.y + 1);

        move_task->SetFinishOnArrival(true);

        TaskManager.AppendTask(*move_task);

        result = true;
    }

    return result;
}

bool TaskStealthOperation::IsHidingSite(UnitInfo& unit, Point site, uint8_t caution_level) {
    int16_t** const damage_potential_map = AiPlayer_Teams[m_team].GetDamagePotentialMap(&unit, caution_level);

    return (!damage_potential_map || damage_potential_map[site.x][site.y] < unit.hits) &&
           !AiPlayer_Teams[m_team].IsInEnemySight(&unit, site);
}

bool TaskStealthOperation::FindSite(UnitInfo& unit, Point center, int32_t radius, int32_t step_limit,
                                    uint8_t caution_level, Point* site) {
    AiPlayer& player = AiPlayer_Teams[m_team];
    int16_t** const damage_potential_map = player.GetDamagePotentialMap(&unit, caution_level);
    uint8_t** const info_map = player.GetInfoMap();
    const std::vector<Point> claimed_sites = TaskMove::GetClaimedSites(&unit);
    const Point position(unit.grid_x, unit.grid_y);
    TransporterMap transporter_map(&unit, 0x01, CAUTION_LEVEL_NONE, TaskMove::GetFerryType(unit));
    TaskStealthOperation_Walk walk;
    ZoneWalker walker(center, radius);
    bool best_is_seen = true;
    bool best_is_under_water = false;
    int32_t best_distance = INT32_MAX;
    bool result = false;

    if (step_limit >= 0) {
        TaskStealthOperation_FillWalk(unit, step_limit * 2, step_limit, &walk);
    }

    do {
        const Point cell = *walker.GetCurrentLocation();
        bool is_valid = (!damage_potential_map || damage_potential_map[cell.x][cell.y] < unit.hits) &&
                        (!info_map || !(info_map[cell.x][cell.y] & INFO_MAP_CLEAR_OUT_ZONE)) &&
                        std::find(claimed_sites.begin(), claimed_sites.end(), cell) == claimed_sites.end();

        if (is_valid && cell != position) {
            is_valid =
                Access_IsAccessible(unit.GetUnitType(), m_team, cell.x, cell.y, AccessModifier_SameClassBlocks) &&
                ((step_limit >= 0) ? TaskStealthOperation_GetWalkCost(walk, cell) >= 0 : transporter_map.Search(cell));
        }

        if (is_valid) {
            const bool is_seen = player.IsInEnemySight(&unit, cell);
            const bool is_under_water = UnitsManager_IsUnitUnderWater(unit.GetUnitType(), cell);
            const int32_t distance = Access_GetSquaredDistance(cell, center);

            if (!result || (best_is_seen && !is_seen) ||
                (best_is_seen == is_seen && !best_is_under_water && is_under_water) ||
                (best_is_seen == is_seen && best_is_under_water == is_under_water && distance < best_distance)) {
                *site = cell;
                best_is_seen = is_seen;
                best_is_under_water = is_under_water;
                best_distance = distance;
                result = true;
            }
        }
    } while (walker.FindNext());

    return result;
}

bool TaskStealthOperation::Hide(UnitInfo& unit) {
    Point site;
    bool result;

    if (FindSite(unit, Point(unit.grid_x, unit.grid_y), unit.speed, unit.speed, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE,
                 &site)) {
        result = MoveTo(unit, site, 0, CAUTION_LEVEL_NONE);

    } else {
        result = Task_RetreatFromDanger(this, &unit, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE);
    }

    return result;
}

bool TaskStealthOperation::FindPost(UnitInfo& unit, Point* site) {
    AiPlayer& player = AiPlayer_Teams[m_team];
    const Point position(unit.grid_x, unit.grid_y);
    std::vector<TaskStealthOperation_PostCenter> centers;
    Point point;
    bool is_scout = false;
    bool result = false;

    if (m_parent && m_parent->GetType() == TaskType_TaskStealthManager) {
        is_scout = dynamic_cast<TaskStealthManager*>(m_parent.Get())->IsScout(*this);
    }

    if (operation == STEALTH_OPERATION_STANDBY) {
        UnitInfo* infiltrator = nullptr;
        int32_t minimum_distance = INT32_MAX;

        for (auto it = UnitsManager_MobileLandSeaUnits.Begin(), it_end = UnitsManager_MobileLandSeaUnits.End();
             it != it_end; ++it) {
            if ((*it).team == m_team && (*it).GetUnitType() == COMMANDO && (*it).hits > 0 &&
                (*it).GetOrder() != ORDER_IDLE) {
                const int32_t distance = Access_GetSquaredDistance(&unit, it->Get());

                if (distance < minimum_distance) {
                    infiltrator = it->Get();
                    minimum_distance = distance;
                }
            }
        }

        if (infiltrator) {
            centers.push_back({Point(infiltrator->grid_x, infiltrator->grid_y), TaskStealthOperation_PostRadius});
        }

        TaskStealthOperation_AddBaseCenters(player.GetOwnBases(), position, centers);

    } else {
        uint32_t surfaces;

        if (player.IsSearching()) {
            centers.push_back({player.GetSearchPoint(position), TaskStealthOperation_PostRadius});
        }

        if (player.FindReconPoint(position, point, surfaces) &&
            (surfaces & ResourceManager_GetUnit(unit.GetUnitType()).GetLandType())) {
            centers.push_back({point, TaskStealthOperation_PostRadius});
        }

        TaskStealthOperation_AddBaseCenters(player.GetEnemyBases(), position, centers);
    }

    for (size_t i = 0; i < centers.size() && !result; ++i) {
        result = !(is_scout && TaskStealthOperation_IsWatched(unit, centers[i].center)) &&
                 FindSite(unit, centers[i].center, centers[i].radius, -1, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE, site);
    }

    if (!result && operation != STEALTH_OPERATION_STANDBY && TaskStealthOperation_FindUnsearchedCell(unit, &point)) {
        result = FindSite(unit, point, TaskStealthOperation_PostRadius, -1, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE, site);
    }

    return result;
}

bool TaskStealthOperation::StartSabotage(UnitInfo& unit) {
    bool result = false;

    if (m_parent && m_parent->GetType() == TaskType_TaskStealthManager) {
        result = dynamic_cast<TaskStealthManager*>(m_parent.Get())->StartSabotage(unit);
    }

    return result;
}

bool TaskStealthOperation::ExecutePost(UnitInfo& unit) {
    bool result;

    if (unit.storage > 0) {
        result = (unit.IsDetectedByOtherTeam() && Hide(unit)) || Deliver(unit);

    } else if (Task_IsRepairDue(&unit, false)) {
        SmartPointer<Task> repair_task(new (std::nothrow) TaskRepair(&unit));

        unit.RemoveTasks();

        TaskManager.AppendTask(*repair_task);

        result = true;

    } else if (unit.IsDetectedByOtherTeam()) {
        result = Hide(unit);

    } else if (operation == STEALTH_OPERATION_RECON && StartSabotage(unit)) {
        result = true;

    } else if (Task_RetreatFromDanger(this, &unit, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE)) {
        result = true;

    } else if (post.x >= 0) {
        result = MoveTo(unit, post, 0, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE);

    } else {
        result = false;
    }

    return result;
}

bool TaskStealthOperation::Deliver(UnitInfo& unit) {
    UnitInfo* passenger;
    Point destination;
    bool result;

    if (!TaskTransport_FindPassenger(unit, &passenger, &destination)) {
        result = false;

    } else if (Access_GetSquaredDistance(&unit, destination) <= TaskStealthOperation_DropOffReach) {
        TaskTransport_FinishTransport(this, &unit, passenger, destination);

        result = true;

    } else {
        result = MoveTo(unit, destination, TaskStealthOperation_DropOffReach, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE);
    }

    return result;
}

bool TaskStealthOperation::ExecuteSabotage(UnitInfo& unit) {
    bool result;

    if (!AiAttack_IsStealthActionWorthy(&unit, *target)) {
        AILOG(log, "Stealth {}: {} gives up on {}.", TaskStealthOperation_GetName(operation),
              ResourceManager_GetUnit(unit.GetUnitType()).GetSingularName().data(),
              ResourceManager_GetUnit(target->GetUnitType()).GetSingularName().data());

        RemoveSelf();

        result = true;

    } else if (unit.IsDetectedByOtherTeam()) {
        result = Hide(unit);

    } else if (Task_IsAdjacent(*target, unit.grid_x, unit.grid_y)) {
        if (unit.shots > 0) {
            if (target->IsVisible() && target->GetVisibleUnit()->AreTherePins()) {
                SmartPointer<Task> wait_to_attack_task(new (std::nothrow) TaskWaitToAttack(&unit));

                TaskManager.AppendTask(*wait_to_attack_task);

                result = true;

            } else {
                result = AiAttack_ProcessAttack(&unit, *target);
                is_stalled = is_stalled || !result;
            }

        } else {
            result = Task_RetreatFromDanger(this, &unit, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE);
        }

    } else {
        const int32_t reach = unit.GetBaseValues()->GetAttribute(ATTRIB_SPEED) + 1;

        if (Access_GetSquaredDistance(&unit, target->GetLastPosition()) <= reach * reach) {
            Point site;
            int32_t projected_damage;

            if (AiAttack_ChooseSiteToSabotage(&unit, *target, &site, &projected_damage,
                                              CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE)) {
                if (projected_damage < unit.hits) {
                    unit.attack_site = site;

                    result = MoveTo(unit, site, 0, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE);

                } else {
                    is_stalled = true;

                    result = false;
                }

            } else {
                ClearSiteToSabotage(unit);

                is_stalled = is_stalled || !zone;

                result = false;
            }

        } else {
            result = MoveTo(unit, target->GetLastPosition(), reach * reach, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE);
        }
    }

    return result;
}

void TaskStealthOperation::ClearSiteToSabotage(UnitInfo& unit) {
    if (!zone) {
        const Point position = target->GetLastPosition();
        Rect bounds;
        Point best_site;
        int32_t minimum_distance{INT32_MAX};

        rect_init(&bounds, 0, 0, ResourceManager_MapSize.x, ResourceManager_MapSize.y);

        for (int32_t direction = 0; direction < DIRECTION_COUNT; ++direction) {
            Point site = position + DIRECTION_OFFSETS[direction];

            if (Access_IsInsideBounds(&bounds, &site) &&
                Access_IsAccessible(unit.GetUnitType(), m_team, site.x, site.y, AccessModifier_EnemySameClassBlocks)) {
                UnitInfo* const blocker =
                    Access_GetTeamUnit(site.x, site.y, m_team, MOBILE_SEA_UNIT | MOBILE_LAND_UNIT);

                if (blocker && blocker->GetUnitType() != COMMANDO && blocker->GetOrder() == ORDER_AWAIT &&
                    Task_IsReadyToTakeOrders(blocker)) {
                    const int32_t distance = Access_GetSquaredDistance(&unit, site);

                    if (distance < minimum_distance) {
                        best_site = site;
                        minimum_distance = distance;
                    }
                }
            }
        }

        if (minimum_distance != INT32_MAX) {
            AILOG(log, "Stealth {}: clear [{},{}] next to the target for {}.", TaskStealthOperation_GetName(operation),
                  best_site.x + 1, best_site.y + 1,
                  ResourceManager_GetUnit(unit.GetUnitType()).GetSingularName().data());

            zone = new (std::nothrow) Zone(&unit, this);

            zone->Add(&best_site);

            AiPlayer_Teams[m_team].ClearZone(&*zone);
        }
    }
}

TaskStealthOperation::Striker* TaskStealthOperation::FindStriker(UnitInfo& unit) {
    Striker* result = nullptr;

    if (volley_turn == GameManager_TurnCounter) {
        for (size_t i = 0; i < strikers.size() && !result; ++i) {
            if (strikers[i].unit.Get() == &unit) {
                result = &strikers[i];
            }
        }
    }

    return result;
}

void TaskStealthOperation::PlanVolley() {
    StrikePlanner planner(m_team);

    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        if (Task_IsReadyToTakeOrders(it->Get()) && (*it).shots > 0 && (*it).ammo > 0) {
            planner.AddUnit(it->Get(), this);
        }
    }

    planner.FindTargets(target.Get());

    const StrikePlanner::Plan plan(planner.FindPlan());

    volley_site = target->IsVisible() ? target->GetLastPosition() : Point(-1, -1);
    has_arrivals = false;

    if (!plan.parts.empty() && !TaskStealthOperation_IsWorthVolley(m_team, plan, *target)) {
        AILOG(log, "Stealth strike: no volley without {}, value {}.",
              ResourceManager_GetUnit(target->GetUnitType()).GetSingularName().data(), plan.gain);

    } else if (!plan.parts.empty()) {
        AILOG(log, "Stealth strike: volley of {} submarines at {} targets near {} at [{},{}], value {}, losses {}.",
              plan.parts.size(), plan.target_count,
              ResourceManager_GetUnit(target->GetUnitType()).GetSingularName().data(), target->GetLastPositionX() + 1,
              target->GetLastPositionY() + 1, plan.gain, plan.loss);

        volley_turn = GameManager_TurnCounter;
        least_steps = INT32_MAX;

        for (const StrikePlanner::Part& part : plan.parts) {
            AILOG_LOG(log, "{} at [{},{}] to [{},{}] against {} at [{},{}] with {} shots.",
                      ResourceManager_GetUnit(part.unit->GetUnitType()).GetSingularName().data(), part.unit->grid_x + 1,
                      part.unit->grid_y + 1, part.site.x + 1, part.site.y + 1,
                      ResourceManager_GetUnit(part.target->GetUnitType()).GetSingularName().data(),
                      part.target->GetLastPositionX() + 1, part.target->GetLastPositionY() + 1, part.shots);

            strikers.push_back({part.unit, part.target, part.unit->ammo, part.shots, part.site, false});

            Task_RemoveMovementTasks(part.unit);
            Task_RemindMoveFinished(part.unit);
        }
    }
}

bool TaskStealthOperation::IsVolleyDue() const {
    const Point site = target->IsVisible() ? target->GetLastPosition() : Point(-1, -1);

    return volley_turn != GameManager_TurnCounter && blocked_turns == 0 && (has_arrivals || site != volley_site);
}

int32_t TaskStealthOperation::GetVolleyRadius(UnitValues* values) {
    return values->GetAttribute(ATTRIB_RANGE) + std::max(GetApproachSteps(values), 0);
}

int32_t TaskStealthOperation::GetGatherRadius(UnitValues* values) {
    return GetVolleyRadius(values) + values->GetAttribute(ATTRIB_SPEED);
}

bool TaskStealthOperation::IsGathered() {
    const Point center = target->GetLastPosition();
    int32_t count = 0;

    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        const int32_t radius = GetGatherRadius((*it).GetBaseValues());

        if (Access_GetSquaredDistance(it->Get(), center) <= radius * radius) {
            ++count;
        }
    }

    return blocked_turns == 0 && count >= GetVolleySize(m_team, *target);
}

bool TaskStealthOperation::Stage(UnitInfo& unit) {
    const Point position(unit.grid_x, unit.grid_y);
    const Point center = target->GetLastPosition();
    const int32_t radius = GetVolleyRadius(unit.GetBaseValues());
    Point site;
    bool result;

    if (!IsGathered()) {
        const int32_t distance = GetGatherRadius(unit.GetBaseValues());

        result = MoveTo(unit, center, distance * distance, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE);

    } else if (Access_GetSquaredDistance(position, center) <= radius * radius &&
               IsHidingSite(unit, position, CAUTION_LEVEL_AVOID_REACTION_FIRE)) {
        result = false;

    } else if (FindSite(unit, center, radius, -1, CAUTION_LEVEL_AVOID_REACTION_FIRE, &site)) {
        result = MoveTo(unit, site, 0, CAUTION_LEVEL_AVOID_REACTION_FIRE);

    } else {
        const int32_t distance = radius + TaskStealthOperation_PostRadius;

        result = MoveTo(unit, center, distance * distance, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE);
    }

    return result;
}

bool TaskStealthOperation::ExecuteStrike(UnitInfo& unit) {
    bool result;

    if (IsVolleyDue()) {
        PlanVolley();
    }

    Striker* const striker = FindStriker(unit);

    if (striker) {
        if (striker->ammo - unit.ammo >= striker->shots || unit.shots == 0 || !IsKept(*striker->target)) {
            result = Hide(unit);

        } else if (striker->target->IsVisible() &&
                   UnitsManager_IsWithinAttackRange(&unit, striker->target->GetVisibleUnit())) {
            result = AiAttack_ProcessAttack(&unit, *striker->target) || Hide(unit);

        } else if (!striker->has_moved) {
            striker->has_moved = true;

            result = MoveTo(unit, striker->site, 0, CAUTION_LEVEL_NONE);

        } else {
            result = Hide(unit);
        }

    } else if (volley_turn == GameManager_TurnCounter) {
        result = unit.IsDetectedByOtherTeam() && Hide(unit);

    } else if (!IsReadyToStrike(unit)) {
        TaskManager.ClearUnitTasksAndRemindAvailable(&unit);

        result = true;

    } else if (unit.IsDetectedByOtherTeam()) {
        result = Hide(unit);

    } else {
        result = Stage(unit);
    }

    return result;
}

bool TaskStealthOperation::IsUnitTransferable(UnitInfo& unit) {
    bool result;

    if (operation == STEALTH_OPERATION_STRIKE) {
        result = volley_turn != GameManager_TurnCounter;

    } else if (operation == STEALTH_OPERATION_STANDBY) {
        result = unit.storage == 0;

    } else {
        result = true;
    }

    return result;
}

bool TaskStealthOperation::IsUnitLendable(UnitInfo& unit) { return IsUnitTransferable(unit); }

int32_t TaskStealthOperation::GetCautionLevel(UnitInfo& unit) {
    return FindStriker(unit) ? CAUTION_LEVEL_NONE : CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE;
}

std::string TaskStealthOperation::WriteStatusLog() const {
    std::string result = std::format("Stealth {}", TaskStealthOperation_GetName(operation));

    if (target) {
        result +=
            std::format(" of {} at [{},{}]", ResourceManager_GetUnit(target->GetUnitType()).GetSingularName().data(),
                        target->GetLastPositionX() + 1, target->GetLastPositionY() + 1);

    } else if (post.x >= 0) {
        result += std::format(" at [{},{}]", post.x + 1, post.y + 1);
    }

    result += std::format(" ({} units)", units.GetCount());

    return result;
}

Rect* TaskStealthOperation::GetBounds(Rect* bounds) {
    if (target) {
        target->GetLastBounds(bounds);

    } else if (post.x >= 0) {
        bounds->ulx = post.x;
        bounds->uly = post.y;
        bounds->lrx = post.x + 1;
        bounds->lry = post.y + 1;

    } else if (units.GetCount() > 0) {
        bounds->ulx = units.Front().grid_x;
        bounds->uly = units.Front().grid_y;
        bounds->lrx = bounds->ulx + 1;
        bounds->lry = bounds->uly + 1;

    } else {
        Task::GetBounds(bounds);
    }

    return bounds;
}

uint8_t TaskStealthOperation::GetType() const { return TaskType_TaskStealthOperation; }

bool TaskStealthOperation::IsNeeded() {
    return m_parent && IsTargetKept() && static_cast<int32_t>(units.GetCount()) < GetWantedUnitCount();
}

void TaskStealthOperation::AddUnit(UnitInfo& unit) {
    AILOG(log, "{}: add {}.", WriteStatusLog(), ResourceManager_GetUnit(unit.GetUnitType()).GetSingularName().data());

    if (!m_parent || (target && !IsTargetKept())) {
        AILOG_LOG(log, "unit refused.");

        TaskManager.ClearUnitTasksAndRemindAvailable(&unit);

    } else if (units.Find(unit) == units.End()) {
        units.PushBack(unit);
        unit.AddTask(this);

        least_steps = INT32_MAX;

        if (operation == STEALTH_OPERATION_RECON || operation == STEALTH_OPERATION_STANDBY) {
            planned_turn = -1;
        }

        Task_RemindMoveFinished(&unit, true);
    }
}

void TaskStealthOperation::BeginTurn() {
    if (m_parent) {
        AILOG(log, "{}: begin turn.", WriteStatusLog());

        if (IsOver()) {
            RemoveSelf();

        } else {
            const bool is_new_turn = planned_turn != GameManager_TurnCounter;

            PlanTurn();
            RequestUnits();

            if (is_new_turn) {
                for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
                    Task_RemindMoveFinished(it->Get());
                }
            }
        }
    }
}

void TaskStealthOperation::ChildComplete(Task* task) {
    if (task->GetType() == TaskType_TaskObtainUnits && unit_requests > 0) {
        --unit_requests;
    }
}

void TaskStealthOperation::EndTurn() {
    if (m_parent) {
        for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
            if ((*it).IsReadyForOrders(this) && (*it).speed > 0) {
                Task_RemindMoveFinished(it->Get());
            }
        }
    }
}

bool TaskStealthOperation::Execute(UnitInfo& unit) {
    bool result;

    if (!m_parent || !unit.IsReadyForOrders(this)) {
        result = false;

    } else if (IsOver()) {
        RemoveSelf();

        result = true;

    } else {
        PlanTurn();

        switch (operation) {
            case STEALTH_OPERATION_CAPTURE:
            case STEALTH_OPERATION_SABOTAGE: {
                result = ExecuteSabotage(unit);
            } break;

            case STEALTH_OPERATION_STRIKE: {
                result = ExecuteStrike(unit);
            } break;

            default: {
                result = ExecutePost(unit);
            } break;
        }
    }

    return result;
}

void TaskStealthOperation::RemoveSelf() {
    if (m_parent) {
        SmartPointer<Task> task(this);
        SmartList<UnitInfo> released(units);

        AILOG(log, "{}: finished.", WriteStatusLog());

        if (operation == STEALTH_OPERATION_STRIKE) {
            AILOG_LOG(log, "Its target is {}, {} turns out of the strike rule, {} turns without progress.",
                      is_target_destroyed ? "destroyed" : (IsTargetKept() ? "known" : "lost"), blocked_turns,
                      idle_turns);
        }

        m_parent->ChildComplete(this);
        m_parent = nullptr;

        zone = nullptr;
        strikers.clear();
        blocked_units.Clear();
        units.Clear();

        for (auto it = released.Begin(), it_end = released.End(); it != it_end; ++it) {
            TaskManager.ClearUnitTasksAndRemindAvailable(it->Get());
        }

        TaskManager.RemoveTask(*this);
    }
}

void TaskStealthOperation::RemoveUnit(UnitInfo& unit) {
    AILOG(log, "{}: remove {}.", WriteStatusLog(),
          ResourceManager_GetUnit(unit.GetUnitType()).GetSingularName().data());

    units.Remove(unit);
    blocked_units.Remove(unit);

    for (auto it = strikers.begin(); it != strikers.end(); ++it) {
        if (it->unit.Get() == &unit) {
            strikers.erase(it);
            break;
        }
    }

    if (zone && zone->unit.Get() == &unit) {
        zone = nullptr;
    }

    if (m_parent) {
        RemindTurnStart();
    }
}

void TaskStealthOperation::EventUnitDestroyed(UnitInfo& unit) {
    if (target && target->GetUnit() == &unit) {
        is_target_destroyed = true;
    }
}

void TaskStealthOperation::EventUnitUnloaded(UnitInfo& unit1, UnitInfo& unit2) { TaskTransport_EndRide(unit1, unit2); }

void TaskStealthOperation::EventZoneCleared(Zone* zone_, bool status) {
    if (zone.Get() == zone_) {
        zone = nullptr;

        if (status && m_parent && zone_->unit->GetTask() == this) {
            Task_RemindMoveFinished(zone_->unit.Get(), true);
        }
    }
}

void TaskStealthOperation::MoveFinishedCallback(Task* task, UnitInfo* unit, char result) {
    if (result != TASKMOVE_RESULT_CANCELLED) {
        TaskStealthOperation* const stealth_operation = dynamic_cast<TaskStealthOperation*>(task);

        if (stealth_operation) {
            stealth_operation->has_arrivals = true;

            if (result == TASKMOVE_RESULT_BLOCKED) {
                stealth_operation->blocked_units.PushBack(*unit);
                stealth_operation->is_stalled = true;
            }
        }

        Task_RemindMoveFinished(unit, true);
    }
}
