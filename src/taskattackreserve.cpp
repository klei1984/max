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

#include "taskattackreserve.hpp"

#include <algorithm>
#include <cmath>

#include "access.hpp"
#include "ai.hpp"
#include "aiattack.hpp"
#include "ailog.hpp"
#include "aiplayer.hpp"
#include "base_circles.hpp"
#include "builder.hpp"
#include "game_manager.hpp"
#include "resource_manager.hpp"
#include "settings.hpp"
#include "task_manager.hpp"
#include "taskattack.hpp"
#include "taskmovehome.hpp"
#include "taskobtainunits.hpp"
#include "taskreload.hpp"
#include "taskrepair.hpp"
#include "taskupgrade.hpp"
#include "unit.hpp"
#include "units_manager.hpp"
#include "weighttable.hpp"

/* A rally point as a member sees it: the one it was sent to while that one still needs it, then the largest
 * shortfall, then the nearest.
 */
struct TaskAttackReserveRallyRank {
    int32_t index;
    bool is_previous;
    int32_t shortfall;
    int32_t distance;

    bool operator<(const TaskAttackReserveRallyRank& other) const {
        bool result;

        if (is_previous != other.is_previous) {
            result = is_previous;

        } else if (shortfall != other.shortfall) {
            result = shortfall > other.shortfall;

        } else if (distance != other.distance) {
            result = distance < other.distance;

        } else {
            result = index < other.index;
        }

        return result;
    }
};

static int32_t TaskAttackReserve_GetRoot(int64_t value) {
    int64_t root = static_cast<int64_t>(std::sqrt(static_cast<double>(value)));

    while (root > 0 && root * root > value) {
        --root;
    }

    while ((root + 1) * (root + 1) <= value) {
        ++root;
    }

    return static_cast<int32_t>(root);
}

/* An attack of the team as the finishing rule sees it: the enemy team of the target it works on, and where.
 */
struct TaskAttackReserveAttack {
    SmartPointer<TaskAttack> attack;
    uint16_t team;
    Point target;
};

/* What the team knows of one enemy team at a turn start: the value of its own attack members whose current targets
 * belong to it, the value of its recorded armed units and turrets, its recorded buildings, and what the reserve gave.
 */
struct TaskAttackReserveEnemy {
    int32_t attacks{0};
    int32_t defenses{0};
    bool has_buildings{false};
    bool has_attack{false};
    bool is_weak{false};
    SpottedUnit* building{nullptr};
    int32_t building_distance{INT32_MAX};
    int64_t budget{0};
    int32_t released{0};
    int32_t released_value{0};
};

/* A member in the order it joins the attacks on a weak team: the nearest to the team's bases first.
 */
struct TaskAttackReserveFinisher {
    SmartPointer<UnitInfo> unit;
    int32_t distance;
    bool is_joined;

    bool operator<(const TaskAttackReserveFinisher& other) const {
        bool result;

        if (distance != other.distance) {
            result = distance < other.distance;

        } else {
            result = unit->GetId() < other.unit->GetId();
        }

        return result;
    }
};

/* An attack in the order a finisher tries it: the nearest target first.
 */
struct TaskAttackReserveAttackRank {
    int32_t index;
    int32_t distance;

    bool operator<(const TaskAttackReserveAttackRank& other) const {
        bool result;

        if (distance != other.distance) {
            result = distance < other.distance;

        } else {
            result = index < other.index;
        }

        return result;
    }
};

static void TaskAttackReserve_GetAttacks(uint16_t team, std::vector<TaskAttackReserveAttack>& attacks) {
    attacks.clear();

    for (auto it = TaskManager.GetTaskList().Begin(), it_end = TaskManager.GetTaskList().End(); it != it_end; ++it) {
        if ((*it).GetTeam() == team && (*it).GetType() == TaskType_TaskAttack) {
            TaskAttack* const attack = dynamic_cast<TaskAttack*>(it->Get());
            TaskKillUnit* const task = attack->GetFinisherTask();

            if (task) {
                TaskAttackReserveAttack entry;

                entry.attack = attack;
                entry.team = task->GetSpottedUnit()->GetUnitTeam();
                entry.target = task->GetSpottedUnit()->GetLastPosition();

                attacks.push_back(entry);
            }
        }
    }
}

/* How far the unit stands from the edge of the enemy team's nearest base, or from the nearest target of the attacks on
 * the team while none of its bases is known.
 */
static int32_t TaskAttackReserve_GetFinisherDistance(UnitInfo& unit, uint16_t team, const std::vector<BaseCircle>& bases,
                                                     const std::vector<TaskAttackReserveAttack>& attacks) {
    const Point position(unit.grid_x, unit.grid_y);
    int32_t result = INT32_MAX;

    for (const BaseCircle& base : bases) {
        if (base.team == team) {
            result = std::min(result, std::max(0, Access_GetApproximateDistance(position, base.center) / 2 - base.radius));
        }
    }

    if (result == INT32_MAX) {
        for (const TaskAttackReserveAttack& entry : attacks) {
            if (entry.team == team) {
                result = std::min(result, Access_GetApproximateDistance(position, entry.target) / 2);
            }
        }
    }

    return result;
}

TaskAttackReserve::TaskAttackReserve(uint16_t team, Point site_)
    : Task(team, nullptr, TASK_PRIORITY_ATTACK_RESERVE_POOL) {
    site = site_;
    total_worth = 0;
}

TaskAttackReserve::~TaskAttackReserve() {}

/* The value of the armed mobile members.
 */
int32_t TaskAttackReserve::GetValue() {
    int32_t result = 0;

    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        if ((*it).GetBaseValues()->GetAttribute(ATTRIB_SPEED) > 0 &&
            (*it).GetBaseValues()->GetAttribute(ATTRIB_ROUNDS) > 0) {
            result += (*it).GetNormalRateBuildCost();
        }
    }

    return result;
}

/* The rally points follow the base circles, which the team builds again at each turn start. For each enemy base the
 * home is the own base nearest to it, and the ideal point lies on the line between their centers, RallyMargin cells
 * outside the home's edge, or halfway when the two lie closer.
 */
void TaskAttackReserve::UpdateRallies() {
    AiPlayer& player = AiPlayer_Teams[m_team];

    if (player.GetBaseCirclesVersion() != rally_version) {
        const std::vector<BaseCircle>& own_bases = player.GetOwnBases();
        int64_t enemy_value = 0;
        int64_t reserve_value = 0;

        rally_version = player.GetBaseCirclesVersion();
        rallies.clear();

        if (!own_bases.empty()) {
            for (const BaseCircle& enemy_base : player.GetEnemyBases()) {
                const BaseCircle* home = &own_bases[0];
                int32_t minimum_distance = INT32_MAX;
                RallyPoint rally;

                for (const BaseCircle& own_base : own_bases) {
                    const int32_t dx = enemy_base.center.x - own_base.center.x;
                    const int32_t dy = enemy_base.center.y - own_base.center.y;

                    if (dx * dx + dy * dy < minimum_distance) {
                        minimum_distance = dx * dx + dy * dy;
                        home = &own_base;
                    }
                }

                const int32_t dx = enemy_base.center.x - home->center.x;
                const int32_t dy = enemy_base.center.y - home->center.y;

                rally.home = home->center;
                rally.home_radius = home->radius;
                rally.enemy = enemy_base.center;
                rally.enemy_team = enemy_base.team;
                rally.enemy_value = std::max(0, enemy_base.value);
                rally.length = TaskAttackReserve_GetRoot(static_cast<int64_t>(dx) * dx + static_cast<int64_t>(dy) * dy);
                rally.along =
                    (rally.length > home->radius + RallyMargin) ? home->radius + RallyMargin : rally.length / 2;
                rally.ideal = rally.home;
                rally.share = 0;
                rally.held = 0;

                if (rally.length > 0) {
                    rally.ideal.x += dx * rally.along / rally.length;
                    rally.ideal.y += dy * rally.along / rally.length;
                }

                enemy_value += rally.enemy_value;

                rallies.push_back(rally);
            }
        }

        reserve_value = GetValue();

        for (auto& rally : rallies) {
            if (enemy_value > 0) {
                rally.share = static_cast<int32_t>(reserve_value * rally.enemy_value / enemy_value);
            }
        }

        for (auto it = rally_members.begin(); it != rally_members.end();) {
            const int32_t index = FindRally(it->second.enemy, it->second.enemy_team);

            if (index >= 0) {
                rallies[index].held += it->second.value;

                ++it;

            } else {
                it = rally_members.erase(it);
            }
        }

#if !defined(NDEBUG)
        AILOG(log, "Rally points of team {}: {}, reserve value {}.", m_team, rallies.size(), reserve_value);

        for (const auto& rally : rallies) {
            AILOG_LOG(log,
                      "Rally toward the enemy base of team {} at [{},{}] from the own base at [{},{}]: ideal [{},{}], "
                      "share {}, held {}.",
                      rally.enemy_team, rally.enemy.x + 1, rally.enemy.y + 1, rally.home.x + 1, rally.home.y + 1,
                      rally.ideal.x + 1, rally.ideal.y + 1, rally.share, rally.held);
        }
#endif /* !defined(NDEBUG) */
    }
}

int32_t TaskAttackReserve::FindRally(Point enemy, uint16_t enemy_team) const {
    int32_t result = -1;

    for (uint32_t i = 0; i < rallies.size(); ++i) {
        if (rallies[i].enemy == enemy && rallies[i].enemy_team == enemy_team) {
            result = static_cast<int32_t>(i);
            break;
        }
    }

    return result;
}

/* The rally points in the order a member tries them.
 */
void TaskAttackReserve::GetRallyOrder(UnitInfo& unit, std::vector<int32_t>& order) {
    std::vector<TaskAttackReserveRallyRank> ranks;
    int32_t previous = -1;
    int32_t value = 0;

    UpdateRallies();

    const auto member = rally_members.find(unit.GetId());

    if (member != rally_members.end()) {
        previous = FindRally(member->second.enemy, member->second.enemy_team);
        value = member->second.value;
    }

    for (uint32_t i = 0; i < rallies.size(); ++i) {
        TaskAttackReserveRallyRank rank;

        rank.index = static_cast<int32_t>(i);
        rank.shortfall = rallies[i].share - rallies[i].held + ((rank.index == previous) ? value : 0);
        rank.is_previous = (rank.index == previous && rank.shortfall > 0);
        rank.distance =
            Access_GetApproximateDistance(unit.grid_x - rallies[i].ideal.x, unit.grid_y - rallies[i].ideal.y);

        ranks.push_back(rank);
    }

    std::sort(ranks.begin(), ranks.end());

    order.clear();

    for (const auto& rank : ranks) {
        order.push_back(rank.index);
    }
}

const RallyPoint& TaskAttackReserve::GetRally(int32_t index) const { return rallies[index]; }

void TaskAttackReserve::JoinRally(UnitInfo& unit, int32_t index) {
    RallyMember member;

    LeaveRally(unit);

    member.enemy = rallies[index].enemy;
    member.enemy_team = rallies[index].enemy_team;
    member.value = unit.GetNormalRateBuildCost();

    rallies[index].held += member.value;
    rally_members[unit.GetId()] = member;
}

void TaskAttackReserve::LeaveRally(UnitInfo& unit) {
    const auto member = rally_members.find(unit.GetId());

    if (member != rally_members.end()) {
        const int32_t index = FindRally(member->second.enemy, member->second.enemy_team);

        if (index >= 0) {
            rallies[index].held -= member->second.value;
        }

        rally_members.erase(member);
    }
}

void TaskAttackReserve::MoveFinishedCallback(Task* task, UnitInfo* unit, char result) {
    TaskAttackReserve* attack_reserve_task = dynamic_cast<TaskAttackReserve*>(task);

    if (result || !AiAttack_EvaluateAssault(unit, task, &MoveFinishedCallback)) {
        if (unit->IsReadyForOrders(task)) {
            attack_reserve_task->ChaseAttacker(unit);
        }
    }
}

bool TaskAttackReserve::ChaseAttacker(UnitInfo* unit) {
    bool result;

    if (AiAttack_FollowAttacker(this, unit, TASK_PRIORITY_FOLLOW_ATTACK)) {
        result = true;

    } else {
        SmartPointer<Task> move_home_task(new (std::nothrow) TaskMoveHome(unit, this));

        TaskManager.AppendTask(*move_home_task);

        result = true;
    }

    return result;
}

bool TaskAttackReserve::IsUnitUsable(UnitInfo& unit) {
    bool result;

    if (unit.GetBaseValues()->GetAttribute(ATTRIB_ROUNDS) > 0 &&
        unit.ammo >= unit.GetBaseValues()->GetAttribute(ATTRIB_ROUNDS) && unit.speed > 0) {
        result = true;

    } else if (unit.GetUnitType() == ENGINEER || unit.GetUnitType() == CONSTRCT || unit.GetUnitType() == LANDPLT ||
               unit.GetUnitType() == LIGHTPLT || unit.GetUnitType() == AIRPLT || unit.GetUnitType() == SHIPYARD ||
               unit.GetUnitType() == TRAINHAL) {
        result = true;

    } else {
        result = false;
    }

    return result;
}

std::string TaskAttackReserve::WriteStatusLog() const { return "Maintain an attack reserve."; }

uint8_t TaskAttackReserve::GetType() const { return TaskType_TaskAttackReserve; }

void TaskAttackReserve::AddUnit(UnitInfo& unit) {
    if (unit.GetBaseValues()->GetAttribute(ATTRIB_ROUNDS)) {
        if (unit.speed > 0) {
            SmartPointer<Task> best_task;
            int32_t distance;
            int32_t minimum_distance{INT32_MAX};

            units.PushBack(unit);
            unit.AddTask(this);

            for (auto it = TaskManager.GetTaskList().Begin(), it_end = TaskManager.GetTaskList().End(); it != it_end;
                 ++it) {
                if ((*it).GetTeam() == unit.team && (*it).GetType() != TaskType_TaskAttackReserve &&
                    (*it).IsUnitUsable(unit)) {
                    Rect bounds;

                    (*it).GetBounds(&bounds);

                    distance = (unit.grid_x - bounds.ulx) * (unit.grid_x - bounds.ulx) +
                               (unit.grid_y - bounds.uly) * (unit.grid_y - bounds.uly);

                    if (!best_task || distance < minimum_distance) {
                        best_task = *it;
                        minimum_distance = distance;
                    }
                }
            }

            if (best_task) {
                unit.RemoveTasks();

                best_task->AddUnit(unit);
            }

        } else {
            TaskManager.ClearUnitTasksAndRemindAvailable(&unit);
        }

    } else if (unit.team == m_team && unit.GetOrder() != ORDER_IDLE) {
        if (unit.GetUnitType() == LANDPLT || unit.GetUnitType() == LIGHTPLT || unit.GetUnitType() == AIRPLT ||
            unit.GetUnitType() == SHIPYARD || unit.GetUnitType() == TRAINHAL) {
            if (unit.GetComplex()->material > 10 && unit.GetComplex()->fuel > 10) {
                int32_t turns_till_mission_end = Task_EstimateTurnsTillMissionEnd();
                WeightTable table = AiPlayer_Teams[m_team].GetFilteredWeightTable(INVALID_ID, 3);

                for (uint32_t i = 0; i < table.GetCount(); ++i) {
                    const auto builder_type = Builder_GetBuilderType(m_team, table[i].unit_type);
                    if (builder_type == INVALID_ID || builder_type != unit.GetUnitType() ||
                        UnitsManager_GetCurrentUnitValues(&UnitsManager_TeamInfo[m_team], table[i].unit_type)
                                ->GetAttribute(ATTRIB_TURNS) > turns_till_mission_end) {
                        table[i].weight = 0;
                    }
                }

                ResourceID unit_type = table.RollUnitType();

                if (unit_type != INVALID_ID) {
                    SmartPointer<TaskObtainUnits> obtain_units_task(new (std::nothrow) TaskObtainUnits(this, site));

                    obtain_units_task->AddUnit(unit_type);

                    total_worth += Ai_GetNormalRateBuildCost(unit_type, m_team);

                    TaskManager.AppendTask(*obtain_units_task);
                }
            }
        }

        if (unit.GetUnitType() == CONSTRCT || unit.GetUnitType() == ENGINEER) {
            if (!TaskManager_NeedToReserveRawMaterials(m_team)) {
                WeightTable table;
                bool builders_needed = false;
                ResourceID unit_type;
                uint16_t unit_types[UNIT_END];

                memset(unit_types, 0, sizeof(unit_types));

                for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End();
                     it != it_end; ++it) {
                    if ((*it).team == m_team) {
                        ++unit_types[(*it).GetUnitType()];
                    }
                }

                if (!unit_types[LANDPLT] || !unit_types[LIGHTPLT] || !unit_types[AIRPLT]) {
                    builders_needed = true;
                }

                table += AiPlayer_Teams[m_team].GetFilteredWeightTable(INVALID_ID, 2);

                for (uint32_t i = 0; i < table.GetCount(); ++i) {
                    if (table[i].unit_type == INVALID_ID) {
                        table[i].weight = 0;

                        continue;
                    }

                    unit_type = Builder_GetBuilderType(m_team, table[i].unit_type);

                    if (unit_type == INVALID_ID || (unit_type != unit.GetUnitType() &&
                                                    Builder_GetBuilderType(m_team, unit_type) != unit.GetUnitType())) {
                        table[i].weight = 0;
                    }

                    if (builders_needed) {
                        const auto builder_type = Builder_GetBuilderType(m_team, table[i].unit_type);

                        if (builder_type != INVALID_ID &&
                            (ResourceManager_GetUnit(table[i].unit_type).GetFlags() &
                             (MOBILE_AIR_UNIT | MOBILE_SEA_UNIT | MOBILE_LAND_UNIT)) &&
                            unit_types[builder_type] > 0) {
                            table[i].weight = 0;
                        }
                    }
                }

                unit_type = table.RollUnitType();

                if (unit_type != INVALID_ID) {
                    const auto builder_type = Builder_GetBuilderType(m_team, unit_type);

                    if (builder_type != unit.GetUnitType()) {
                        unit_type = builder_type;
                    }

                    if (unit_type != INVALID_ID) {
                        AiPlayer_Teams[m_team].CreateBuilding(unit_type, site, this);
                    }
                }
            }
        }
    }
}

/* The finishing rule runs once at each turn start, before the idle members get their orders.
 */
void TaskAttackReserve::BeginTurn() {
    if (finish_turn != GameManager_TurnCounter) {
        finish_turn = GameManager_TurnCounter;

        FinishWeakTeams();
    }

    EndTurn();
}

/* An enemy team is weak when the team's attacks on it are worth at least three quarters of its recorded armed units
 * and turrets, or when it has recorded buildings and no armed records. FinishPercent of the reserve's value then joins
 * the attacks on the weak teams, split by their recorded defenses, the members nearest to a team's bases first. They
 * join as members of the kill task an attack works on, past its demand and the attack's share. A weak team without an
 * attack on it gets one first, on its recorded 2x2 building nearest to the reserve. An attack drops a smaller
 * stationary target out of its reach at its first turn start.
 */
void TaskAttackReserve::FinishWeakTeams() {
    AiPlayer& player = AiPlayer_Teams[m_team];
    TaskAttackReserveEnemy enemies[PLAYER_TEAM_ALIEN];
    std::vector<TaskAttackReserveAttack> attacks;
    std::vector<TaskAttackReserveFinisher> finishers;
    std::vector<TaskAttackReserveAttackRank> ranks;
    int64_t weights = 0;
    int32_t weak_teams = 0;

    for (auto it = player.GetSpottedUnits().Begin(), it_end = player.GetSpottedUnits().End(); it != it_end; ++it) {
        const uint16_t team = (*it).GetUnitTeam();

        if (team < PLAYER_TEAM_ALIEN && player.IsEnemyTeam(team) && (*it).GetHits() > 0) {
            const uint32_t unit_flags = (*it).GetUnitFlags();
            TaskAttackReserveEnemy& enemy = enemies[team];

            if ((*it).GetValues()->GetAttribute(ATTRIB_ATTACK) > 0) {
                enemy.defenses += (*it).GetNormalRateBuildCost();

            } else if ((unit_flags & STATIONARY) && !(unit_flags & GROUND_COVER) && (*it).GetUnitType() != CNCT_4W) {
                const int32_t distance = Access_GetSquaredDistance((*it).GetLastPosition(), site);

                enemy.has_buildings = true;

                if ((unit_flags & BUILDING) && !(*it).GetTask() && distance < enemy.building_distance) {
                    enemy.building = it->Get();
                    enemy.building_distance = distance;
                }
            }
        }
    }

    TaskAttackReserve_GetAttacks(m_team, attacks);

    for (const TaskAttackReserveAttack& entry : attacks) {
        if (entry.team < PLAYER_TEAM_ALIEN) {
            enemies[entry.team].attacks += entry.attack->GetUnitValue();
            enemies[entry.team].has_attack = true;
        }
    }

    for (uint16_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_ALIEN; ++team) {
        TaskAttackReserveEnemy& enemy = enemies[team];

        if (player.IsEnemyTeam(team)) {
            if (enemy.defenses > 0) {
                enemy.is_weak = 4 * static_cast<int64_t>(enemy.attacks) >= 3 * static_cast<int64_t>(enemy.defenses);

            } else {
                enemy.is_weak = enemy.has_buildings;
            }

            if (enemy.is_weak) {
                weights += enemy.defenses;
                ++weak_teams;

                if (!enemy.has_attack && enemy.building) {
                    AILOG(log, "Finish of team {}: attack {} of team {} at [{},{}].", m_team,
                          ResourceManager_GetUnit(enemy.building->GetUnitType()).GetSingularName().data(), team,
                          enemy.building->GetLastPositionX() + 1, enemy.building->GetLastPositionY() + 1);

                    player.DetermineAttack(enemy.building, TASK_PRIORITY_ATTACK_DEFAULT);
                }
            }
        }
    }

    if (weak_teams > 0) {
        const int64_t reserve_value = GetValue();

        TaskAttackReserve_GetAttacks(m_team, attacks);

        for (uint16_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_ALIEN; ++team) {
            TaskAttackReserveEnemy& enemy = enemies[team];

            if (enemy.is_weak) {
                if (weights > 0) {
                    enemy.budget = reserve_value * FinishPercent * enemy.defenses / (100 * weights);

                } else {
                    enemy.budget = reserve_value * FinishPercent / (100 * weak_teams);
                }
            }
        }

        for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
            if ((*it).hits > 0 && (*it).GetBaseValues()->GetAttribute(ATTRIB_SPEED) > 0 &&
                (*it).GetBaseValues()->GetAttribute(ATTRIB_ROUNDS) > 0) {
                TaskAttackReserveFinisher finisher;

                finisher.unit = *it;
                finisher.distance = 0;
                finisher.is_joined = false;

                finishers.push_back(finisher);
            }
        }

        for (uint16_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_ALIEN; ++team) {
            TaskAttackReserveEnemy& enemy = enemies[team];

            if (enemy.is_weak && enemy.budget > 0) {
                for (TaskAttackReserveFinisher& finisher : finishers) {
                    finisher.distance =
                        TaskAttackReserve_GetFinisherDistance(*finisher.unit, team, player.GetEnemyBases(), attacks);
                }

                std::sort(finishers.begin(), finishers.end());

                for (uint32_t i = 0; i < finishers.size() && enemy.released_value < enemy.budget; ++i) {
                    TaskAttackReserveFinisher& finisher = finishers[i];

                    if (!finisher.is_joined) {
                        const Point position(finisher.unit->grid_x, finisher.unit->grid_y);

                        ranks.clear();

                        for (uint32_t j = 0; j < attacks.size(); ++j) {
                            if (attacks[j].team == team) {
                                TaskAttackReserveAttackRank rank;

                                rank.index = static_cast<int32_t>(j);
                                rank.distance = Access_GetApproximateDistance(position, attacks[j].target);

                                ranks.push_back(rank);
                            }
                        }

                        std::sort(ranks.begin(), ranks.end());

                        for (uint32_t j = 0; j < ranks.size() && !finisher.is_joined; ++j) {
                            TaskKillUnit* const task = attacks[ranks[j].index].attack->GetFinisherTask();

                            if (task && task->GetSpottedUnit()->GetUnitTeam() == team &&
                                task->AddFinisher(*finisher.unit)) {
                                finisher.is_joined = true;

                                ++enemy.released;
                                enemy.released_value += finisher.unit->GetNormalRateBuildCost();
                            }
                        }
                    }
                }
            }
        }
    }

#if !defined(NDEBUG)
    for (uint16_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_ALIEN; ++team) {
        const TaskAttackReserveEnemy& enemy = enemies[team];

        if (player.IsEnemyTeam(team) && (enemy.defenses > 0 || enemy.has_attack || enemy.has_buildings)) {
            AILOG(log, "Finish of team {}: team={} att={} def={} weak={} budget={} released={} value={}", m_team, team,
                  enemy.attacks, enemy.defenses, enemy.is_weak ? "yes" : "no", enemy.budget, enemy.released,
                  enemy.released_value);
        }
    }
#endif /* !defined(NDEBUG) */
}

void TaskAttackReserve::ChildComplete(Task* task) {}

void TaskAttackReserve::EndTurn() {
    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        if ((*it).GetTask() == this) {
            if ((*it).ammo < (*it).GetBaseValues()->GetAttribute(ATTRIB_ROUNDS) ||
                (((*it).flags & STATIONARY) && (*it).ammo < (*it).GetBaseValues()->GetAttribute(ATTRIB_AMMO) / 2)) {
                SmartPointer<Task> reload_task(new (std::nothrow) TaskReload(it->Get()));

                TaskManager.AppendTask(*reload_task);

            } else if ((*it).hits < (*it).GetBaseValues()->GetAttribute(ATTRIB_HITS) / 2 &&
                       ResourceManager_GetSettings()->GetNumericValue("opponent") >= OPPONENT_TYPE_APPRENTICE) {
                SmartPointer<Task> repair_task(new (std::nothrow) TaskRepair(it->Get()));

                TaskManager.AppendTask(*repair_task);

            } else if (((*it).flags & (MOBILE_AIR_UNIT | MOBILE_SEA_UNIT | MOBILE_LAND_UNIT)) &&
                       !((*it).flags & REGENERATING_UNIT) &&
                       ResourceManager_GetSettings()->GetNumericValue("opponent") >= OPPONENT_TYPE_EXPERT &&
                       AiPlayer_Teams[(*it).team].ShouldUpgradeUnit(it->Get())) {
                SmartPointer<Task> upgrade_task(new (std::nothrow) TaskUpgrade(it->Get()));

                TaskManager.AppendTask(*upgrade_task);
            }
        }
    }

    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        if ((*it).speed > 0 && (*it).IsReadyForOrders(this)) {
            Task_RemindMoveFinished(it->Get());
        }
    }
}

bool TaskAttackReserve::Execute(UnitInfo& unit) {
    bool result;

    if (unit.speed > 0 && unit.IsReadyForOrders(this)) {
        if (AiAttack_EvaluateAssault(&unit, this, &MoveFinishedCallback)) {
            result = true;

        } else {
            result = ChaseAttacker(&unit);
        }

    } else {
        result = false;
    }

    return result;
}

void TaskAttackReserve::RemoveSelf() {
    for (auto it = units.Begin(), it_end = units.End(); it != it_end; ++it) {
        TaskManager.ClearUnitTasksAndRemindAvailable(it->Get());
    }

    units.Clear();
    rallies.clear();
    rally_members.clear();

    m_parent = nullptr;

    TaskManager.RemoveTask(*this);
}

void TaskAttackReserve::RemoveUnit(UnitInfo& unit) {
    total_worth -= unit.GetNormalRateBuildCost();

    LeaveRally(unit);

    units.Remove(unit);
}
