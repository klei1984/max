/* Copyright (c) 2021 M.A.X. Port Team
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

#include "task.hpp"

#include <format>

#include "access.hpp"
#include "ai.hpp"
#include "ailog.hpp"
#include "aiplayer.hpp"
#include "game_manager.hpp"
#include "order_gate.hpp"
#include "reminders.hpp"
#include "settings.hpp"
#include "task_manager.hpp"
#include "taskattack.hpp"
#include "taskretreat.hpp"
#include "unit.hpp"
#include "unitinfo.hpp"
#include "units_manager.hpp"
#include "zonewalker.hpp"

uint32_t Task::task_id = 0;
uint32_t Task::task_count = 0;

static const std::string Task_TaskNames[] = {"Activate",
                                             "AssistMove",
                                             "Attack",
                                             "AttackReserve",
                                             "AutoSurvey",
                                             "Unknown",
                                             "CheckAssaults",
                                             "ClearZone",
                                             "CreateUnit",
                                             "CreateBuilding",
                                             "Escort",
                                             "Explore",
                                             "DefenseAssistant",
                                             "DefenseReserve",
                                             "Dump",
                                             "FindMines",
                                             "FindPath",
                                             "FrontalAttack",
                                             "GetMaterials",
                                             "HabitatAssistant",
                                             "KillUnit",
                                             "ManageBuildings",
                                             "MineAssisstant",
                                             "Move",
                                             "MoveHome",
                                             "ObtainUnits",
                                             "PlaceMines",
                                             "ConnectionAssistant",
                                             "RadarAssistant",
                                             "FrontierAssistant",
                                             "PowerAssistant",
                                             "Unknown",
                                             "Unknown",
                                             "Reload",
                                             "RemoveMines",
                                             "RemoveRubble",
                                             "Rendezvous",
                                             "Repair",
                                             "Retreat",
                                             "SearchDestination",
                                             "Scavenge",
                                             "Unknown",
                                             "SupportAttack",
                                             "Survey",
                                             "Unknown",
                                             "Transport",
                                             "UpdateTerrain",
                                             "Upgrade",
                                             "WaitToAttack",
                                             "StealthManager",
                                             "StealthOperation"};

static SmartList<UnitInfo>* Task_GetUnitList(ResourceID unit_type);

std::string_view Task_GetName(Task* task) {
    return task ? std::string_view(Task_TaskNames[task->GetType()]) : std::string_view("");
}

Task* Task_GetRoot(Task* task) {
    while (task && task->GetParent()) {
        task = task->GetParent();
    }

    return task;
}

// the attack a unit works for, from a kill task's recruit on its way to the attack to an assaulting member
TaskAttack* Task_GetAttack(UnitInfo* unit) {
    Task* root = Task_GetRoot(unit->GetTask());

    return (root && root->GetType() == TaskType_TaskAttack) ? dynamic_cast<TaskAttack*>(root) : nullptr;
}

int32_t Task_GetWaitingCautionLevel(UnitInfo* unit, int32_t caution_level) {
    return (unit->flags & MOBILE_AIR_UNIT) ? CAUTION_LEVEL_AVOID_ALL_DAMAGE : caution_level;
}

void Task_RemindMoveFinished(UnitInfo* unit, bool priority) {
    if (unit && (unit->GetAiStateBits() & UnitInfo::AI_STATE_MOVE_FINISHED_REMINDER) == 0) {
        TaskManager.AppendReminder(new (std::nothrow) RemindMoveFinished(*unit), priority);
    }
}

bool Task_IsReadyToTakeOrders(UnitInfo* unit) {
    bool result;

    // a unit at rest by the order system, but not a builder that holds its product or a build that stands still
    if (unit->hits > 0 && GameManager_PlayMode != PLAY_MODE_UNKNOWN && OrderGate_GetPhase(unit) == ORDER_PHASE_REST &&
        unit->GetOrder() != ORDER_BUILD && !unit->IsBuildSuspended()) {
        result = Access_GetActiveLoader(unit) == nullptr;

    } else {
        result = false;
    }

    return result;
}

/* Switches off the placing or lifting of mines in every cell that the unit enters. False when both are off or the order
 * system refuses.
 */
bool Task_ClearLayingState(UnitInfo& unit) {
    bool result;

    if (unit.GetLayingState() != 0) {
        result = UnitsManager_SetNewOrder(&unit, ORDER_REQUEST_COMMAND, ORDER_LAY_MINE, ORDER_STATE_INACTIVE);

    } else {
        result = false;
    }

    return result;
}

void Task_RemoveMovementTasks(UnitInfo* unit) {
    if (unit->GetOrder() != ORDER_IDLE || unit->hits <= 0) {
        for (auto it = unit->GetTasks().Begin(), it_end = unit->GetTasks().End(); it != it_end; ++it) {
            if ((*it).GetType() == TaskType_TaskMove || (*it).GetType() == TaskType_TaskFindPath) {
                AILOG(log, "Move {}: removing old move task",
                      ResourceManager_GetUnit(unit->GetUnitType()).GetSingularName().data());

                unit->RemoveTask(it->Get(), false);
                (*it).RemoveUnit(*unit);
            }
        }
    }
}

/* Takes from the unit the tasks that work for the given root task, its moves for example. The root task itself and the
 * tasks of others stay.
 */
void Task_RemoveTasksOf(UnitInfo& unit, const Task& root) {
    SmartList<Task> tasks;

    for (auto it = unit.GetTasks().Begin(), it_end = unit.GetTasks().End(); it != it_end; ++it) {
        if (it->Get() != &root && Task_GetRoot(it->Get()) == &root) {
            tasks.PushBack(*it);
        }
    }

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        unit.RemoveTask(it->Get(), false);
        (*it).RemoveUnit(unit);
    }
}

bool Task_ShouldReserveShot(UnitInfo* unit, Point site) {
    bool result;

    if (unit->shots > 0 && !unit->GetBaseValues()->GetAttribute(ATTRIB_MOVE_AND_FIRE)) {
        const ThreatModel* const model = AiPlayer_Teams[unit->team].GetThreatModel();
        const int32_t risk_level = ThreatModel::GetRiskLevel(unit);
        int32_t unit_range = 0;

        if (model && model->IsSeen(site, risk_level)) {
            AILOG(log, "Determine if {} should reserve a shot at [{},{}].",
                  ResourceManager_GetUnit(unit->GetUnitType()).GetSingularName().data(), site.x + 1, site.y + 1);

            if (Ai_IsDangerousLocation(unit, site, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE)) {
                for (auto it = AiPlayer_Teams[unit->team].GetSpottedUnits().Begin(),
                          it_end = AiPlayer_Teams[unit->team].GetSpottedUnits().End();
                     it != it_end; ++it) {
                    const ResourceID spotted_unit_type = (*it).GetUnitType();
                    UnitValues* unit_values = (*it).GetValues();
                    int32_t spotted_unit_range = unit_values->GetAttribute(ATTRIB_RANGE);

                    if ((*it).GetAmmo() > 0 && model->IsSeenByTeam(site, risk_level, (*it).GetUnitTeam()) &&
                        spotted_unit_range > unit_range &&
                        Access_IsValidAttackTarget(spotted_unit_type, unit->GetUnitType(), site)) {
                        int32_t unit_distance = Access_GetSquaredDistance(unit, (*it).GetLastPosition());
                        int32_t attack_distance = spotted_unit_range + unit_values->GetAttribute(ATTRIB_ATTACK_RADIUS);

                        if (unit_values->GetAttribute(ATTRIB_MOVE_AND_FIRE)) {
                            attack_distance += unit_values->GetAttribute(ATTRIB_SPEED) / 2;

                        } else {
                            attack_distance += ((unit_values->GetAttribute(ATTRIB_ROUNDS) - 1) *
                                                (unit_values->GetAttribute(ATTRIB_SPEED) + 1)) /
                                               unit_values->GetAttribute(ATTRIB_ROUNDS);
                        }

                        if (unit_distance <= attack_distance * attack_distance) {
                            if (spotted_unit_range <= unit->GetBaseValues()->GetAttribute(ATTRIB_RANGE)) {
                                if (Access_IsValidAttackTargetType(unit->GetUnitType(), spotted_unit_type)) {
                                    unit_range = unit->GetBaseValues()->GetAttribute(ATTRIB_RANGE);

                                } else {
                                    AILOG_LOG(log, "{} at [{},{}] outranges us.",
                                              ResourceManager_GetUnit(spotted_unit_type).GetSingularName().data(),
                                              (*it).GetLastPositionX(), (*it).GetLastPositionY());

                                    return false;
                                }

                            } else {
                                return false;
                            }
                        }
                    }
                }

                if (unit_range) {
                    AILOG_LOG(log, "Square is dangerous but there are no longer range threats.");

                    result = true;

                } else {
                    AILOG_LOG(log, "No danger.");

                    result = false;
                }

            } else {
                result = false;
            }

        } else {
            result = false;
        }

    } else {
        result = false;
    }

    return result;
}

bool Task_IsUnitDoomedToDestruction(UnitInfo* unit, int32_t caution_level) {
    AiPlayer* ai_player = &AiPlayer_Teams[unit->team];
    Point position(unit->grid_x, unit->grid_y);
    int32_t unit_hits = unit->hits;
    bool result;

    if (unit->GetAiStateBits() & UnitInfo::AI_STATE_NO_RETREAT) {
        result = true;

    } else {
        if (caution_level == CAUTION_LEVEL_AVOID_ALL_DAMAGE) {
            unit_hits = 1;
        }

        if (ai_player->GetDamagePotential(unit, position, caution_level) < unit_hits) {
            result = false;

        } else if (unit->speed > 0) {
            int16_t** damage_potential_map = ai_player->GetDamagePotentialMap(unit, caution_level);

            if (damage_potential_map) {
                ZoneWalker walker(position, unit->speed);

                do {
                    if (damage_potential_map[walker.GetGridX()][walker.GetGridY()] < unit_hits &&
                        Access_IsAccessible(unit->GetUnitType(), unit->team, walker.GetGridX(), walker.GetGridY(),
                                            AccessModifier_SameClassBlocks)) {
                        return false;
                    }
                } while (walker.FindNext());

                unit->ChangeAiStateBits(UnitInfo::AI_STATE_NO_RETREAT, true);

                result = true;

            } else {
                result = false;
            }

        } else {
            result = true;
        }
    }

    return result;
}

bool Task_IsAdjacent(UnitInfo* unit, int16_t grid_x, int16_t grid_y) {
    int32_t unit_size;

    if (unit->flags & BUILDING) {
        unit_size = 2;

    } else {
        unit_size = 1;
    }

    return unit->grid_x - 1 <= grid_x && unit->grid_x + unit_size >= grid_x && unit->grid_y - 1 <= grid_y &&
           unit->grid_y + unit_size >= grid_y;
}

// the square touches the cells of the target where the team saw it last
bool Task_IsAdjacent(const SpottedUnit& target, int16_t grid_x, int16_t grid_y) {
    Rect bounds;

    target.GetLastBounds(&bounds);

    return bounds.ulx - 1 <= grid_x && bounds.lrx >= grid_x && bounds.uly - 1 <= grid_y && bounds.lry >= grid_y;
}

/* Orders a unit next to a repair shop into the shop.
 */
void Task_EnterShop(UnitInfo* unit, UnitInfo* shop) {
    Point destination(shop->grid_x, shop->grid_y);

    if (destination.x == unit->grid_x && destination.y == unit->grid_y) {
        ++destination.x;
    }

    UnitsManager_SetNewOrder(unit, ORDER_REQUEST_COMMAND, ORDER_MOVE_TO_UNIT, ORDER_STATE_INIT,
                             {.move_to = destination});
}

bool Task_IsRepairDue(UnitInfo* unit, bool is_lead_unit) {
    const int32_t base_hits = unit->GetBaseValues()->GetAttribute(ATTRIB_HITS);

    return unit->hits < base_hits / 4 || (is_lead_unit && unit->hits < base_hits / 2);
}

/* The one test by which a task takes a unit from the task that holds it: the holding task ranks below the taker, or
 * level with it when the taker wins ties, and agrees to give the unit away. A unit without a task is free, a disabled
 * unit is free for no task.
 */
bool Task_IsUnitReleased(UnitInfo* unit, uint16_t task_priority, Task* taker, bool is_tie_won) {
    Task* task = unit->GetTask();
    bool result;

    if (unit->IsDisabled()) {
        result = false;

    } else if (task) {
        const int16_t rank = task->ComparePriority(task_priority);
        const bool is_refused = task->RefusesUnits(task_priority) && Task_GetRoot(task) != Task_GetRoot(taker);

        result = !is_refused && (rank > 0 || (rank == 0 && is_tie_won)) && task->IsUnitTransferable(*unit);

    } else {
        result = true;
    }

    return result;
}

/* The one test by which a frontal attack borrows a unit: the task that holds it ranks below the attack and lends it. A
 * unit without a task is free, a disabled unit is free for no task.
 */
bool Task_IsUnitLendable(UnitInfo* unit, uint16_t task_priority) {
    Task* const task = unit->GetTask();

    return !unit->IsDisabled() && (!task || (task->ComparePriority(task_priority) > 0 && task->IsUnitLendable(*unit)));
}

bool Task_IsRecruitable(UnitInfo* unit, uint16_t team, uint16_t task_priority, Task* taker) {
    // the one test by which attacks take units: the unit takes new orders, and its current task, if any, ranks
    // below the recruiting task and agrees to give the unit away
    bool result;

    if (unit->team == team && unit->hits > 0 &&
        (unit->GetOrder() == ORDER_AWAIT || unit->GetOrder() == ORDER_MOVE || unit->GetOrder() == ORDER_MOVE_TO_UNIT)) {
        result = Task_IsUnitReleased(unit, task_priority, taker);

    } else {
        result = false;
    }

    return result;
}

int32_t Task_EstimateTurnsTillMissionEnd() {
    int32_t victory_limit = ini_setting_victory_limit;
    int32_t result;

    if (ini_setting_victory_type == VICTORY_TYPE_SCORE) {
        int32_t remaining_turns = 1000;
        int32_t turns;

        for (int32_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_MAX - 1; ++team) {
            if (UnitsManager_TeamInfo[team].team_type != TEAM_TYPE_NONE) {
                int32_t count = 0;

                for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End();
                     it != it_end; ++it) {
                    if ((*it).team == team && (*it).GetUnitType() == GREENHSE && (*it).IsSwitchedOn()) {
                        ++count;
                    }
                }

                if (count > 0) {
                    turns = (victory_limit - UnitsManager_TeamInfo[team].team_points) / count;

                    if (turns < remaining_turns) {
                        remaining_turns = turns;
                    }
                }
            }
        }

        result = remaining_turns;

    } else {
        result = victory_limit - GameManager_TurnCounter;
    }

    return result;
}

Task::Task(uint16_t team, Task* parent, uint16_t priority)
    : m_id(++task_id),
      m_team(team),
      m_parent(parent),
      m_base_priority(priority),
      m_needs_processing(true),
      m_scheduled_for_turn_start(false),
      m_scheduled_for_turn_end(false) {
    ++task_count;
}

Task::Task(const Task& other)
    : m_id(other.m_id),
      m_team(other.m_team),
      m_parent(other.m_parent),
      m_base_priority(other.m_base_priority),
      m_needs_processing(other.m_needs_processing),
      m_scheduled_for_turn_start(other.m_scheduled_for_turn_start),
      m_scheduled_for_turn_end(other.m_scheduled_for_turn_end) {
    ++task_count;
}

Task::~Task() { --task_count; }

void Task::RemindTurnEnd(bool priority) {
    if (!IsScheduledForTurnEnd()) {
        TaskManager.AppendReminder(new (std::nothrow) class RemindTurnEnd(*this), priority);
    }
}

void Task::RemindTurnEndDeferred() {
    if (!IsScheduledForTurnEnd()) {
        TaskManager.AppendDeferredReminder(new (std::nothrow) class RemindTurnEnd(*this));
    }
}

void Task::RemindTurnStart(bool priority) {
    if (!IsScheduledForTurnStart()) {
        TaskManager.AppendReminder(new (std::nothrow) class RemindTurnStart(*this), priority);
    }
}

bool Task::IsProcessingNeeded() const { return m_needs_processing; }

void Task::SetProcessingNeeded(bool value) { m_needs_processing = value; }

bool Task::IsScheduledForTurnStart() const { return m_scheduled_for_turn_start; }

void Task::ChangeIsScheduledForTurnStart(bool value) { m_scheduled_for_turn_start = value; }

bool Task::IsScheduledForTurnEnd() const { return m_scheduled_for_turn_end; }

void Task::ChangeIsScheduledForTurnEnd(bool value) { m_scheduled_for_turn_end = value; }

uint16_t Task::GetTeam() const { return m_team; }

Task* Task::GetParent() { return m_parent.Get(); }

void Task::SetParent(Task* task) { m_parent = task; }

void Task::SetPriority(uint16_t priority) { m_base_priority = priority; }

int16_t Task::ComparePriority(uint16_t task_priority) {
    int32_t result;

    if (m_base_priority + TASK_PRIORITY_TOLERANCE >= task_priority) {
        if (m_base_priority - TASK_PRIORITY_TOLERANCE <= task_priority) {
            result = GetPriority() - task_priority;
        } else {
            result = 1;
        }
    } else {
        result = -1;
    }

    return result;
}

Point Task::DeterminePosition() {
    Rect bounds;

    GetBounds(&bounds);

    return Point(bounds.ulx, bounds.uly);
}

bool Task_IsRetreating(UnitInfo* unit) {
    for (auto it = unit->GetTasks().Begin(), it_end = unit->GetTasks().End(); it != it_end; ++it) {
        if ((*it).GetType() == TaskType_TaskRetreat) {
            return true;
        }
    }

    return false;
}

bool Task_RetreatIfNecessary(Task* task, UnitInfo* unit, int32_t caution_level) {
    bool result;

    if (caution_level == CAUTION_LEVEL_NONE || (unit->GetAiStateBits() & UnitInfo::AI_STATE_NO_RETREAT)) {
        result = false;

    } else if (unit->speed > 0) {
        if (unit->ammo == 0 && unit->GetBaseValues()->GetAttribute(ATTRIB_AMMO) > 0) {
            caution_level = CAUTION_LEVEL_AVOID_ALL_DAMAGE;
        }

        if (unit->shots == 0 && unit->GetBaseValues()->GetAttribute(ATTRIB_MOVE_AND_FIRE) &&
            ResourceManager_GetSettings()->GetNumericValue("opponent") >= OPPONENT_TYPE_AVERAGE) {
            caution_level = CAUTION_LEVEL_AVOID_ALL_DAMAGE;
        }

        Point position(unit->grid_x, unit->grid_y);
        int32_t unit_hits = unit->hits;

        if (caution_level == CAUTION_LEVEL_AVOID_ALL_DAMAGE) {
            unit_hits = 1;
        }

        if (AiPlayer_Teams[unit->team].GetDamagePotential(unit, position, caution_level) >= unit_hits) {
            if (unit->GetBaseValues()->GetAttribute(ATTRIB_ROUNDS) > 0 &&
                (unit->shots > 0 || !unit->GetBaseValues()->GetAttribute(ATTRIB_MOVE_AND_FIRE) ||
                 ResourceManager_GetSettings()->GetNumericValue("opponent") < OPPONENT_TYPE_AVERAGE) &&
                Task_IsUnitDoomedToDestruction(unit, caution_level)) {
                unit->ChangeAiStateBits(UnitInfo::AI_STATE_NO_RETREAT, true);

                result = false;

            } else {
                SmartPointer<TaskRetreat> retreat_task(
                    new (std::nothrow) TaskRetreat(unit, task, TASK_PRIORITY_EMERGENCY, caution_level));

                TaskManager.AppendTask(*retreat_task);

                result = true;
            }

        } else {
            result = false;
        }

    } else {
        result = false;
    }

    return result;
}

bool Task_RetreatFromDanger(Task* task, UnitInfo* unit, int32_t caution_level) {
    bool result;

    if (task->IsProcessingNeeded() && Task_RetreatIfNecessary(task, unit, caution_level)) {
        task->SetProcessingNeeded(false);

        result = true;

    } else {
        result = false;
    }

    return result;
}

SmartList<UnitInfo>* Task_GetUnitList(ResourceID unit_type) {
    uint32_t flags = ResourceManager_GetUnit(unit_type).GetFlags();
    SmartList<UnitInfo>* list;

    if (flags & STATIONARY) {
        if (flags & GROUND_COVER) {
            list = &UnitsManager_GroundCoverUnits;

        } else {
            list = &UnitsManager_StationaryUnits;
        }

    } else if (flags & MOBILE_AIR_UNIT) {
        list = &UnitsManager_MobileAirUnits;

    } else {
        list = &UnitsManager_MobileLandSeaUnits;
    }

    return list;
}

int32_t Task_GetReadyUnitsCount(uint16_t team, ResourceID unit_type) {
    SmartList<UnitInfo>* units = Task_GetUnitList(unit_type);
    int32_t count = 0;

    for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
        if ((*it).team == team && (*it).GetUnitType() == unit_type &&
            (*it).GetOrderState() != ORDER_STATE_BUILDING_READY) {
            ++count;
        }
    }

    return count;
}

bool Task::IsUnitTransferable(UnitInfo& unit) {
    bool result = true;

    if (m_parent != nullptr && !m_parent->IsUnitTransferable(unit)) {
        result = false;
    }

    return result;
}

bool Task::IsUnitLendable(UnitInfo& unit) { return !m_parent || m_parent->IsUnitLendable(unit); }

bool Task::RefusesUnits(uint16_t task_priority) const { return m_parent && m_parent->RefusesUnits(task_priority); }

bool Task::IsUnitUsable(UnitInfo& unit) { return false; }

int32_t Task::GetCautionLevel(UnitInfo& unit) {
    int32_t result;

    if (unit.base_values->GetAttribute(ATTRIB_MOVE_AND_FIRE) &&
        ResourceManager_GetSettings()->GetNumericValue("opponent") >= OPPONENT_TYPE_AVERAGE) {
        if (unit.shots > 0) {
            result = CAUTION_LEVEL_AVOID_REACTION_FIRE;
        } else {
            result = CAUTION_LEVEL_AVOID_ALL_DAMAGE;
        }
    } else if (unit.ammo) {
        result = CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE;
    } else {
        result = CAUTION_LEVEL_AVOID_ALL_DAMAGE;
    }

    return result;
}

uint16_t Task::GetPriority() const { return m_base_priority; }

Rect* Task::GetBounds(Rect* bounds) {
    bounds->ulx = 0;
    bounds->uly = 0;
    bounds->lrx = 0;
    bounds->lry = 0;

    return bounds;
}

bool Task::IsNeeded() {
    bool result;

    if (m_parent != nullptr) {
        result = m_parent->IsNeeded();
    } else {
        result = true;
    }

    return result;
}

bool Task::IsThinking() { return false; }

void Task::AddUnit(UnitInfo& unit) {}

void Task::Init() { RemindTurnStart(true); }

void Task::BeginTurn() { EndTurn(); }

void Task::ChildComplete(Task* task) {}

void Task::EndTurn() {}

bool Task::IsEndTurnNeeded() { return true; }

bool Task::ExchangeOperator(UnitInfo& unit) { return false; }

bool Task::Execute(UnitInfo& unit) { return false; }

void Task::RemoveSelf() {
    m_parent = nullptr;
    TaskManager.RemoveTask(*this);
}

bool Task::CheckReactions() { return false; }

void Task::RemoveUnit(UnitInfo& unit) {}

void Task::EventCargoTransfer(UnitInfo& unit) {}

void Task::EventUnitDestroyed(UnitInfo& unit) {}

void Task::EventUnitLoaded(UnitInfo& unit1, UnitInfo& unit2) {}

void Task::EventEnemyUnitSpotted(UnitInfo& unit) {}

void Task::EventUnitUnloaded(UnitInfo& unit1, UnitInfo& unit2) {}

void Task::EventZoneCleared(Zone* zone, bool status) {}

void Task::EventTargetLost(SpottedUnit& target) {}

ResourceID Task::ChooseUnitType(ResourceID unit_type, ResourceID builder_type, const Task* child) { return unit_type; }

std::vector<ResourceID> Task::FindFactoryTypes(ResourceID unit_type, ResourceID builder_type, const Task* child) {
    return {builder_type};
}

bool Task::IsUrgent() { return m_parent && m_parent->IsUrgent(); }

uint32_t Task::GetId() const { return m_id; }
