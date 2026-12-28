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

#include "tasksurvey.hpp"

#include <algorithm>
#include <memory>

#include "access.hpp"
#include "ailog.hpp"
#include "aiplayer.hpp"
#include "game_manager.hpp"
#include "resource_manager.hpp"
#include "task_manager.hpp"
#include "taskmanagebuildings.hpp"
#include "taskmove.hpp"
#include "taskobtainunits.hpp"
#include "transportermap.hpp"
#include "unit.hpp"
#include "units_manager.hpp"

void TaskSurvey::MoveFinishedCallback(Task* task, UnitInfo* unit, char result) {
    if (result == TASKMOVE_RESULT_BLOCKED) {
        dynamic_cast<TaskSurvey*>(task)->BlockClaim(*unit);

    } else if (result == TASKMOVE_RESULT_SUCCESS) {
        Task_RemindMoveFinished(unit);
    }
}

TaskSurvey::TaskSurvey(uint16_t team_, Point point_)
    : TaskAbstractSearch(team_, nullptr, TASK_PRIORITY_AUTO_SURVEY, point_) {}

TaskSurvey::~TaskSurvey() {}

/* A survey without a surveyor asks for one ahead of the light plant's other orders while cells to survey are left.
 */
uint16_t TaskSurvey::GetPriority() const {
    return (units.GetCount() == 0 && survey_sites > 0) ? TASK_PRIORITY_SURVEYOR_REPLACEMENT : Task::GetPriority();
}

std::string TaskSurvey::WriteStatusLog() const { return "Survey"; }

uint8_t TaskSurvey::GetType() const { return TaskType_TaskSurvey; }

/* A surveyor stays with the survey until a search of its own finds no cell to survey.
 */
bool TaskSurvey::IsUnitTransferable(UnitInfo& unit) {
    Claim* const claim = FindClaim(unit);

    return claim && claim->block.x < 0;
}

/* Every surveyor without a task joins the survey.
 */
bool TaskSurvey::IsUnitUsable(UnitInfo& unit) { return unit.GetUnitType() == SURVEYOR; }

Point TaskSurvey::GetBlock(Point site) { return Point(site.x / ClaimBlockSize, site.y / ClaimBlockSize); }

TaskSurvey::Claim* TaskSurvey::FindClaim(UnitInfo& unit) {
    Claim* result = nullptr;

    for (auto& claim : claims) {
        if (claim.unit_id == unit.GetId()) {
            result = &claim;
            break;
        }
    }

    return result;
}

/* Whether another surveyor heads for the block of the site.
 */
bool TaskSurvey::IsClaimed(UnitInfo& unit, Point site) {
    const Point block = GetBlock(site);
    bool result = false;

    for (const auto& claim : claims) {
        if (claim.unit_id != unit.GetId() && claim.block == block) {
            result = true;
            break;
        }
    }

    return result;
}

/* The block the unit heads for, (-1,-1) for none.
 */
void TaskSurvey::ClaimBlock(UnitInfo& unit, Point block) {
    Claim* claim = FindClaim(unit);

    if (claim) {
        claim->block = block;

    } else {
        claims.push_back({unit.GetId(), block});
    }
}

/* Whether the turns of the skipped block have passed.
 */
bool TaskSurvey::IsSkipOver(const SkippedBlock& skipped) { return GameManager_TurnCounter >= skipped.turn + SkipTurns; }

/* The unit's move was blocked: the cells of its block are no cells to survey for SkipTurns turns.
 */
void TaskSurvey::BlockClaim(UnitInfo& unit) {
    Claim* claim = FindClaim(unit);

    AILOG(log, "Survey: move of {} {} blocked.", ResourceManager_GetUnit(unit.GetUnitType()).GetId(), unit.unit_id);

    if (claim && claim->block.x >= 0) {
        for (auto it = skipped_blocks.begin(); it != skipped_blocks.end();) {
            if (IsSkipOver(*it)) {
                it = skipped_blocks.erase(it);

            } else {
                ++it;
            }
        }

        skipped_blocks.push_back({claim->block, GameManager_TurnCounter});

        claim->block = Point(-1, -1);
    }
}

bool TaskSurvey::IsSkipped(Point block) const {
    bool result = false;

    for (size_t i = 0; i < skipped_blocks.size() && !result; ++i) {
        result = skipped_blocks[i].block == block && !IsSkipOver(skipped_blocks[i]);
    }

    return result;
}

/* The surveyor whose way tells which cells the survey reaches: the task's first surveyor, otherwise the team's
 * surveyor nearest to the task's point. nullptr when the team has none on the map.
 */
UnitInfo* TaskSurvey::FindSurveyor() {
    UnitInfo* result = nullptr;

    if (units.GetCount() > 0) {
        result = units.Begin()->Get();

    } else {
        int32_t minimum_distance = INT32_MAX;

        for (auto it = UnitsManager_MobileLandSeaUnits.Begin(), it_end = UnitsManager_MobileLandSeaUnits.End();
             it != it_end; ++it) {
            if ((*it).team == m_team && (*it).GetUnitType() == SURVEYOR && (*it).hits > 0 &&
                (*it).GetOrder() != ORDER_IDLE) {
                const int32_t distance = Access_GetApproximateDistance(point.x - (*it).grid_x, point.y - (*it).grid_y);

                if (!result || distance < minimum_distance) {
                    result = it->Get();
                    minimum_distance = distance;
                }
            }
        }
    }

    return result;
}

/* Marks the cells within the mining reach of the team's buildings, the whole map while the team has no mining station,
 * as TaskManageBuildings::MarkMiningAreas() does.
 */
void TaskSurvey::InitSiteMap(SiteMap& site_map, int16_t** damage_potential_map) {
    const int32_t map_size_x = ResourceManager_MapSize.x;
    const int32_t map_size_y = ResourceManager_MapSize.y;
    bool is_mining_station_found = false;

    site_map.reach.assign(map_size_x * map_size_y, 0);
    site_map.zones = AiPlayer_Teams[m_team].GetKillZones().GetZones();
    site_map.damage_potential_map = damage_potential_map;

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if ((*it).team == m_team) {
            Rect bounds;

            (*it).GetBounds(&bounds);

            const int32_t ulx = std::max(0, bounds.ulx - MiningReach);
            const int32_t uly = std::max(0, bounds.uly - MiningReach);
            const int32_t lrx = std::min(map_size_x, bounds.lrx + MiningReach);
            const int32_t lry = std::min(map_size_y, bounds.lry + MiningReach);

            for (int32_t x = ulx; x < lrx; ++x) {
                for (int32_t y = uly; y < lry; ++y) {
                    site_map.reach[x * map_size_y + y] = 1;
                }
            }

            if ((*it).GetUnitType() == MININGST) {
                is_mining_station_found = true;
            }
        }
    }

    if (!is_mining_station_found) {
        site_map.reach.assign(map_size_x * map_size_y, 1);
    }
}

/* Whether a mining station could cover the cell: its surface carries a mining station, or a water platform for one.
 */
bool TaskSurvey::IsMiningSurface(Point site) {
    return Access_GetSurfaceType(site.x, site.y) &
           (ResourceManager_GetUnit(MININGST).GetLandType() | ResourceManager_GetUnit(WTRPLTFM).GetLandType());
}

/* Whether the team has not surveyed the site, a mining station could cover it, and it lies within the mining reach of
 * the team's buildings, out of the front, out of the reach of the known enemies and out of the skipped blocks. Sets the
 * site's front distance, -1 while the team knows no front.
 */
bool TaskSurvey::IsSurveySite(const SiteMap& site_map, Point site, int32_t& front_distance) {
    const uint16_t cargo = ResourceManager_CargoMap[ResourceManager_MapSize.x * site.y + site.x];
    bool result;

    front_distance = -1;

    if (!site_map.reach[site.x * ResourceManager_MapSize.y + site.y] ||
        (cargo & UnitsManager_TeamInfo[m_team].team_units->hash_team_id) || !IsMiningSurface(site) ||
        site_map.damage_potential_map[site.x][site.y] > 0 || IsSkipped(GetBlock(site))) {
        result = false;

    } else {
        front_distance = TaskManageBuildings_GetFrontDistance(m_team, site, site_map.zones);

        result = front_distance < 0 || front_distance >= 2 * FrontRange;
    }

    return result;
}

/* The cells to survey that a surveyor can enter and that the surveyor of FindSurveyor() reaches. Without such a
 * surveyor, the ones a surveyor can enter. Counted once per turn, and again after a search that found no cell.
 */
int32_t TaskSurvey::CountSurveySites() {
    if (survey_sites_turn != GameManager_TurnCounter) {
        UnitInfo* const unit = FindSurveyor();
        int16_t** const damage_potential_map =
            unit ? AiPlayer_Teams[m_team].GetDamagePotentialMap(unit, CAUTION_LEVEL_AVOID_ALL_DAMAGE)
                 : AiPlayer_Teams[m_team].GetDamagePotentialMap(SURVEYOR, CAUTION_LEVEL_AVOID_ALL_DAMAGE);
        std::unique_ptr<TransporterMap> map;

        survey_sites = 0;
        survey_sites_turn = GameManager_TurnCounter;

        if (unit) {
            const bool is_amphibious = ResourceManager_GetUnit(unit->GetUnitType()).GetLandType() & SURFACE_TYPE_WATER;

            map = std::make_unique<TransporterMap>(unit, 1, CAUTION_LEVEL_AVOID_ALL_DAMAGE,
                                                   is_amphibious ? INVALID_ID : AIRTRANS);
        }

        if (damage_potential_map) {
            SiteMap site_map;
            int32_t front_distance;

            InitSiteMap(site_map, damage_potential_map);

            for (int32_t x = 0; x < ResourceManager_MapSize.x; ++x) {
                for (int32_t y = 0; y < ResourceManager_MapSize.y; ++y) {
                    if (IsSurveySite(site_map, Point(x, y), front_distance) &&
                        Access_IsAccessible(SURVEYOR, m_team, x, y, AccessModifier_EnemySameClassBlocks) &&
                        (!map || map->Search(Point(x, y)))) {
                        ++survey_sites;
                    }
                }
            }
        }

        AILOG(log, "Survey: {} cells to survey.", survey_sites);
    }

    return survey_sites;
}

/* The cell to survey that the unit reaches safely, in a block that no other surveyor heads for. The cells farthest from
 * the front come first, a cell of front distance worth two cells of the way; without a front the nearest.
 */
bool TaskSurvey::FindSurveySite(UnitInfo& unit, Point& site) {
    int16_t** const damage_potential_map =
        AiPlayer_Teams[m_team].GetDamagePotentialMap(&unit, CAUTION_LEVEL_AVOID_ALL_DAMAGE);
    const bool is_amphibious = ResourceManager_GetUnit(unit.GetUnitType()).GetLandType() & SURFACE_TYPE_WATER;
    TransporterMap map(&unit, 1, CAUTION_LEVEL_AVOID_ALL_DAMAGE, is_amphibious ? INVALID_ID : AIRTRANS);
    const Point position(unit.grid_x, unit.grid_y);
    int32_t best_value = INT32_MIN;
    bool result = false;

    if (damage_potential_map) {
        SiteMap site_map;

        InitSiteMap(site_map, damage_potential_map);

        for (int32_t x = 0; x < ResourceManager_MapSize.x; ++x) {
            for (int32_t y = 0; y < ResourceManager_MapSize.y; ++y) {
                const Point cell(x, y);
                int32_t front_distance;

                if (IsSurveySite(site_map, cell, front_distance) && Access_GetSquaredDistance(position, cell) > 2) {
                    int32_t value = -Access_GetApproximateDistance(position, cell);

                    if (front_distance >= 0) {
                        value += 2 * front_distance;
                    }

                    if ((!result || value > best_value) && !IsClaimed(unit, cell) &&
                        Access_IsAccessible(unit.GetUnitType(), m_team, x, y, AccessModifier_EnemySameClassBlocks) &&
                        map.Search(cell)) {
                        site = cell;
                        best_value = value;
                        result = true;
                    }
                }
            }
        }
    }

    return result;
}

bool TaskSurvey::Execute(UnitInfo& unit) {
    bool result;

    AILOG(log, "Survey: move finished.");

    if (unit.IsReadyForOrders(this) && unit.speed) {
        Point site;

        if (Task_RetreatIfNecessary(this, &unit, CAUTION_LEVEL_AVOID_ALL_DAMAGE)) {
            result = true;

        } else if (FindSurveySite(unit, site)) {
            AILOG_LOG(log, "{} {} to [{},{}].", ResourceManager_GetUnit(unit.GetUnitType()).GetId(), unit.unit_id,
                      site.x + 1, site.y + 1);

            ClaimBlock(unit, GetBlock(site));

            SmartPointer<Task> move_task(new (std::nothrow) TaskMove(&unit, this, 0, CAUTION_LEVEL_AVOID_ALL_DAMAGE,
                                                                     site, &MoveFinishedCallback));

            TaskManager.AppendTask(*move_task);

            result = true;

        } else {
            AILOG_LOG(log, "No site to survey for {} {}.", ResourceManager_GetUnit(unit.GetUnitType()).GetId(),
                      unit.unit_id);

            ClaimBlock(unit, Point(-1, -1));

            survey_sites_turn = -1;

            result = false;
        }

    } else {
        AILOG_LOG(log, "Not ready for orders.");

        result = false;
    }

    return result;
}

void TaskSurvey::RemoveSelf() {
    claims.clear();

    TaskAbstractSearch::RemoveSelf();
}

void TaskSurvey::RemoveUnit(UnitInfo& unit) {
    for (auto it = claims.begin(); it != claims.end(); ++it) {
        if ((*it).unit_id == unit.GetId()) {
            claims.erase(it);
            break;
        }
    }

    TaskAbstractSearch::RemoveUnit(unit);
}

/* Only while cells to survey are left.
 */
bool TaskSurvey::IsUnitWanted() { return CountSurveySites() > 0; }

bool TaskSurvey::IsVisited(UnitInfo& unit, Point point) {
    return ResourceManager_CargoMap[ResourceManager_MapSize.x * point.y + point.x] &
           UnitsManager_TeamInfo[m_team].team_units->hash_team_id;
}

void TaskSurvey::ObtainUnit() {
    SmartPointer<TaskObtainUnits> obtain_units_task = new (std::nothrow) TaskObtainUnits(this, point);
    obtain_units_task->AddUnit(SURVEYOR);

    TaskManager.AppendTask(*obtain_units_task);
}
