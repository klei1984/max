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

#include "task_manager.hpp"

#include "access.hpp"
#include "ai.hpp"
#include "ailog.hpp"
#include "aiplayer.hpp"
#include "builder.hpp"
#include "game_manager.hpp"
#include "missionmanager.hpp"
#include "reminders.hpp"
#include "resource_manager.hpp"
#include "settings.hpp"
#include "taskactivate.hpp"
#include "taskcreateunit.hpp"
#include "taskreload.hpp"
#include "taskrepair.hpp"
#include "taskupgrade.hpp"
#include "ticktimer.hpp"
#include "unit.hpp"
#include "units_manager.hpp"

class TaskManager TaskManager;

static bool TaskManager_IsReadyToReact(UnitInfo* unit);

TaskManager::TaskManager() : reminder_counter(0) {}

TaskManager::~TaskManager() {}

bool TaskManager::IsUnitNeeded(ResourceID unit_type, uint16_t team, uint16_t task_priority) {
    bool result;

    AILOG(log, "Task: should build {}?", ResourceManager_GetUnit(unit_type).GetSingularName().data());

    int32_t available_count = 0;
    int32_t requested_count = 0;
    int32_t turns_till_mission_end = Task_EstimateTurnsTillMissionEnd();
    SmartList<UnitInfo>* unit_list;

    if (turns_till_mission_end >=
        UnitsManager_GetCurrentUnitValues(&UnitsManager_TeamInfo[team], unit_type)->GetAttribute(ATTRIB_TURNS) + 5) {
        if (unit_type != CONSTRCT || turns_till_mission_end >= 25) {
            if (ResourceManager_GetUnit(unit_type).GetFlags() & STATIONARY) {
                unit_list = &UnitsManager_StationaryUnits;

            } else {
                unit_list = &UnitsManager_MobileLandSeaUnits;
            }

            for (auto it = unit_list->Begin(), it_end = unit_list->End(); it != it_end; ++it) {
                if ((*it).team == team && (*it).GetUnitType() == unit_type) {
                    ++available_count;

                    if (!(*it).GetTask()) {
                        return false;
                    }
                }
            }

            for (auto it = unit_requests.Begin(), it_end = unit_requests.End(); it != it_end; ++it) {
                if ((*it).GetTeam() == team && (*it).CountInstancesOfUnitType(unit_type) &&
                    (*it).ComparePriority(task_priority + TASK_PRIORITY_OFFSET_CENSUS_SLACK) <= 0) {
                    requested_count += (*it).CountInstancesOfUnitType(unit_type);
                }
            }

            for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
                if ((*it).GetTeam() == team &&
                    ((*it).GetType() == TaskType_TaskCreateBuilding || (*it).GetType() == TaskType_TaskCreateUnit)) {
                    TaskCreate* create_task = dynamic_cast<TaskCreate*>(it->Get());

                    if (create_task->GetUnitType() == unit_type) {
                        if (create_task->IsActivelyBuilding() ||
                            create_task->ComparePriority(task_priority + TASK_PRIORITY_OFFSET_CENSUS_SLACK) <= 0) {
                            return false;
                        }
                    }
                }
            }

            if (requested_count >= available_count) {
                if (available_count <= 0) {
                    result = true;

                } else if (TaskManager_NeedToReserveRawMaterials(team)) {
                    AILOG_LOG(log, "No, existing {} have a materials shortage",
                              ResourceManager_GetUnit(unit_type).GetPluralName().data());

                    result = false;

                } else {
                    result = true;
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

bool TaskManager::AreTasksThinking(uint16_t team) {
    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        if ((*it).GetTeam() == team && (*it).IsThinking()) {
            AILOG(log, "Task thinking: {}", (*it).WriteStatusLog());

            return true;
        }
    }

    return false;
}

void TaskManager::CheckComputerReactions() {
    if (GameManager_PlayMode != PLAY_MODE_UNKNOWN) {
        if (GameManager_PlayMode != PLAY_MODE_TURN_BASED ||
            UnitsManager_TeamInfo[GameManager_ActiveTurnTeam].team_type == TEAM_TYPE_COMPUTER) {
            AILOG(log, "Checking computer reactions");

            for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
                if (GameManager_IsActiveTurn((*it).GetTeam())) {
                    if ((*it).CheckReactions()) {
                        return;
                    }
                }
            }

            if (Ai_GetReactionState() == AI_REACTION_STATE_IDLE) {
                // a waiting check goes back to the reminders once its unit can act or is no longer ours to check
                for (auto it = units_awaiting_reaction.Begin(), it_end = units_awaiting_reaction.End(); it != it_end;
                     ++it) {
                    if ((*it).hits == 0 || UnitsManager_TeamInfo[(*it).team].team_type != TEAM_TYPE_COMPUTER ||
                        TaskManager_IsReadyToReact(it->Get())) {
                        AppendReminder(new (std::nothrow) RemindRetreat(*it), true);

                        units_awaiting_reaction.Remove(*it);
                    }
                }
            }
        }
    }
}

void TaskManager::CheckUnitReaction(UnitInfo& unit) {
    if (unit.hits > 0 && UnitsManager_TeamInfo[unit.team].team_type == TEAM_TYPE_COMPUTER) {
        if (TaskManager_IsReadyToReact(&unit)) {
            AILOG(log, "Reaction check for {} at [{},{}].",
                  ResourceManager_GetUnit(unit.GetUnitType()).GetSingularName().data(), unit.grid_x + 1,
                  unit.grid_y + 1);

            unit.ChangeAiStateBits(UnitInfo::AI_STATE_RETREAT_REMINDER, false);

            if (unit.GetTask()) {
                Task_RetreatFromDanger(unit.GetTask(), &unit, Ai_DetermineCautionLevel(&unit));

            } else {
                Task_RetreatIfNecessary(nullptr, &unit, Ai_DetermineCautionLevel(&unit));
            }

        } else {
            units_awaiting_reaction.PushBack(unit);
        }

    } else {
        unit.ChangeAiStateBits(UnitInfo::AI_STATE_RETREAT_REMINDER, false);
    }
}

static bool TaskManager_IsReadyToReact(UnitInfo* unit) {
    return GameManager_IsActiveTurn(unit->team) && unit->speed > 0 && Task_IsReadyToTakeOrders(unit);
}

void TaskManager::CollectPotentialAttackTargets(UnitInfo* unit) {
    if (unit->ammo) {
        int32_t range = unit->GetBaseValues()->GetAttribute(ATTRIB_RANGE);

        range = range * range;

        if (Access_GetValidAttackTargetTypes(unit->GetUnitType()) & MOBILE_LAND_UNIT) {
            for (auto it = UnitsManager_MobileLandSeaUnits.Begin(), it_end = UnitsManager_MobileLandSeaUnits.End();
                 it != it_end; ++it) {
                if ((*it).team != unit->team && (*it).IsVisibleToTeam(unit->team) &&
                    UnitsManager_TeamInfo[(*it).team].team_type == TEAM_TYPE_COMPUTER &&
                    Access_GetSquaredDistance(it->Get(), unit) <= range) {
                    EnqueueUnitForReactionCheck(*it);
                }
            }
        }

        if (Access_GetValidAttackTargetTypes(unit->GetUnitType()) & MOBILE_AIR_UNIT) {
            for (auto it = UnitsManager_MobileAirUnits.Begin(), it_end = UnitsManager_MobileAirUnits.End();
                 it != it_end; ++it) {
                if ((*it).team != unit->team && (*it).IsVisibleToTeam(unit->team) &&
                    UnitsManager_TeamInfo[(*it).team].team_type == TEAM_TYPE_COMPUTER &&
                    Access_GetSquaredDistance(it->Get(), unit) <= range) {
                    EnqueueUnitForReactionCheck(*it);
                }
            }
        }
    }
}

void TaskManager::EnqueueUnitForReactionCheck(UnitInfo& unit) {
    // one check pending per unit at most, and none for a unit that can never move
    if (!(unit.GetAiStateBits() & UnitInfo::AI_STATE_RETREAT_REMINDER) &&
        unit.GetBaseValues()->GetAttribute(ATTRIB_SPEED) > 0) {
        AppendReminder(new (std::nothrow) RemindRetreat(unit), true);
    }
}

void TaskManager::CreateBuilding(ResourceID unit_type, uint16_t team, Point site, Task* task) {
    if (IsUnitNeeded(unit_type, team, task->GetPriority())) {
        AiPlayer_Teams[team].CreateBuilding(unit_type, site, task);
    }
}

void TaskManager::CreateUnit(ResourceID unit_type, uint16_t team, Point site, Task* task) {
    if (IsUnitNeeded(unit_type, team, task->GetPriority())) {
        SmartPointer<TaskCreateUnit> create_unit_task(new (std::nothrow) TaskCreateUnit(unit_type, task, site));

        AppendTask(*create_unit_task);
    }
}

void TaskManager::AppendTask(Task& task) {
    AILOG(log, "Task Manager: append task '{}'.", Task_GetName(&task));

    tasks.PushBack(task);

    if (task.GetType() == TaskType_TaskObtainUnits) {
        unit_requests.PushBack(*dynamic_cast<TaskObtainUnits*>(&task));
    }

    task.Init();
}

void TaskManager::AppendReminder(Reminder* reminder, bool priority) {
    if (priority) {
        priority_reminders.PushBack(*reminder);

    } else {
        normal_reminders.PushBack(*reminder);
    }
}

void TaskManager::AppendDeferredReminder(Reminder* reminder) { deferred_reminders.PushBack(*reminder); }

bool TaskManager::ExecuteReminders() {
    bool result;

    // units move only between the calls, so a reminder that waits for them runs once per call
    for (auto it = deferred_reminders.Begin(), it_end = deferred_reminders.End(); it != it_end; ++it) {
        normal_reminders.PushBack(*it);
    }

    deferred_reminders.Clear();

    if (normal_reminders.GetCount() + priority_reminders.GetCount() > 0) {
        AILOG(log, "Execute reminders");

        if (TickTimer_HaveTimeToThink()) {
            SmartPointer<Reminder> reminder;
            int32_t reminders_executed = 0;

            while (normal_reminders.GetCount() + priority_reminders.GetCount() > 0) {
                if (normal_reminders.GetCount() == 0) {
                    reminder_counter = 0;
                }

                if (reminder_counter >= 2 || priority_reminders.GetCount() == 0) {
                    reminder = normal_reminders[0];

                    normal_reminders.Remove(*reminder);

                    reminder_counter = 0;

                } else {
                    reminder = priority_reminders[0];

                    priority_reminders.Remove(*reminder);

                    ++reminder_counter;
                }

                ++reminders_executed;

                reminder->Execute();

                if (!TickTimer_HaveTimeToThink()) {
                    AILOG_LOG(log, "{} reminders executed", reminders_executed);
                    break;
                }
            }

        } else {
            AILOG_LOG(log, "No reminders executed, {} msecs since frame update", TickTimer_GetElapsedTime());
        }

        result = true;

    } else {
        result = false;
    }

    return result;
}

void TaskManager::BeginTurn(uint16_t team) {
    AILOG(log, "Task Manager: begin turn.");

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        if ((*it).GetTeam() == team && (*it).GetType() != TaskType_TaskTransport) {
            (*it).SetProcessingNeeded(true);
        }
    }

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        if ((*it).GetTeam() == team && (*it).GetType() != TaskType_TaskTransport) {
            (*it).RemindTurnStart();
        }
    }

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        if ((*it).GetTeam() == team && (*it).GetType() == TaskType_TaskTransport) {
            (*it).RemindTurnStart();
        }
    }

#if !defined(NDEBUG)
    if (AiLog_IsEnabled()) {
        uint16_t reminders[REMINDER_TYPE_COUNT];

        memset(reminders, 0, sizeof(reminders));

        for (auto it = normal_reminders.Begin(), it_end = normal_reminders.End(); it != it_end; ++it) {
            ++reminders[(*it).GetType()];
        }

        AILOG_LOG(log, "Turn start reminders: {}", reminders[REMINDER_TYPE_TURN_START]);
        AILOG_LOG(log, "Turn end reminders: {}", reminders[REMINDER_TYPE_TURN_END]);
        AILOG_LOG(log, "Available reminders: {}", reminders[REMINDER_TYPE_AVAILABLE]);
        AILOG_LOG(log, "Move reminders: {}", reminders[REMINDER_TYPE_MOVE]);
        AILOG_LOG(log, "Attack reminders: {}", reminders[REMINDER_TYPE_ATTACK]);
    }
#endif /* !defined(NDEBUG) */
}

void TaskManager::EndTurn(uint16_t team) {
    AILOG(log, "Task Manager: end turn.");

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        if ((*it).GetTeam() == team && (*it).IsEndTurnNeeded()) {
            (*it).RemindTurnEnd();
        }
    }
}

void TaskManager::MarkTasksForProcessing(uint16_t team) {
    AILOG(log, "Task Manager: request task processing.");

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        if ((*it).GetTeam() == team) {
            (*it).SetProcessingNeeded(true);
        }
    }
}

void TaskManager::Clear() {
    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        (*it).RemoveSelf();
    }

    tasks.Clear();
    unit_requests.Clear();
    normal_reminders.Clear();
    priority_reminders.Clear();
    deferred_reminders.Clear();
    units_awaiting_reaction.Clear();

    reminder_counter = 0;
}

void TaskManager::ClearUnitTasksAndRemindAvailable(UnitInfo* unit, bool priority) {
    SmartPointer<UnitInfo> backup(unit);
    char unit_name[200];

    unit->GetDisplayName(unit_name, sizeof(unit_name));

    AILOG(log, "Task manager: make {} at [{},{}] available.", unit_name, unit->grid_x + 1, unit->grid_y + 1);

    unit->RemoveTasks();
    unit->ChangeAiStateBits(UnitInfo::AI_STATE_MOVE_FINISHED_REMINDER, false);

    if (unit->hits > 0 && UnitsManager_TeamInfo[unit->team].team_type == TEAM_TYPE_COMPUTER) {
        Reminder* reminder = new (std::nothrow) class RemindAvailable(*unit);

        AppendReminder(reminder, priority);
    }
}

/* Whether the factory holds the unit it finished, which leaves before the factory builds again.
 */
static bool TaskManager_IsHoldingFinishedUnit(UnitInfo* factory) {
    const UnitInfo* const unit = factory->GetParent();

    return unit && unit->GetParent() == factory && unit->GetOrder() == ORDER_IDLE &&
           unit->GetOrderState() == ORDER_STATE_STORE;
}

void TaskManager::FindTaskForUnit(UnitInfo* unit) {
    if (UnitsManager_TeamInfo[unit->team].team_type == TEAM_TYPE_COMPUTER) {
        if (!(unit->flags & STATIONARY) || unit->GetBaseValues()->GetAttribute(ATTRIB_AMMO) ||
            unit->GetUnitType() == LIGHTPLT || unit->GetUnitType() == LANDPLT || unit->GetUnitType() == SHIPYARD ||
            unit->GetUnitType() == AIRPLT || unit->GetUnitType() == TRAINHAL) {
            if (!unit->GetTask() && unit->hits > 0) {
                // a disabled unit gets no task: the disable removed its tasks, and the first turn start after the
                // disable offers the unit again
                if (unit->GetOrder() == ORDER_DISABLE ||
                    (unit->GetOrder() == ORDER_IDLE && unit->GetPriorOrder() == ORDER_DISABLE)) {
                    return;
                }

                SmartPointer<TaskObtainUnits> obtain_units_task;
                uint16_t task_priority{UINT16_MAX};

#if !defined(NDEBUG)
                if (AiLog_IsEnabled()) {
                    char unit_name[300];

                    unit->GetDisplayName(unit_name, sizeof(unit_name));

                    AILOG(log, "Task manager: find a task for {}.", unit_name);
                }
#endif /* !defined(NDEBUG) */

                {
                    /* in case a builder unit is blocked from activating another unit is disabled
                     * make sure to restore operating states in a way to be able to continue the
                     * requested activation later
                     */
                    auto client{unit->GetParent()};

                    if (client) {
                        auto client_task{client->GetTask()};

                        if (client_task && client_task->GetType() == TaskType_TaskActivate) {
                            auto activate_task{dynamic_cast<TaskActivate*>(client_task)};

                            if (activate_task->GetContainer() == unit) {
                                if (unit->GetOrder() == ORDER_HALT_BUILDING_2) {
                                    UnitsManager_SetNewOrder(unit, ORDER_BUILD, ORDER_STATE_UNIT_READY);
                                }

                                return;
                            }
                        }
                    }
                }

                if (TaskManager_IsHoldingFinishedUnit(unit)) {
                    if (unit->GetOrder() == ORDER_HALT_BUILDING_2) {
                        UnitsManager_SetNewOrder(unit, ORDER_BUILD, ORDER_STATE_UNIT_READY);
                    }

                    if (!unit->GetParent()->GetTask() && unit->GetOrderState() == ORDER_STATE_UNIT_READY) {
                        Task* const manager = AiPlayer_Teams[unit->team].FindManager(Point(unit->grid_x, unit->grid_y));

                        if (manager) {
                            AILOG(log, "Task manager: release the finished {} through a new create unit task.",
                                  ResourceManager_GetUnit(unit->GetParent()->GetUnitType()).GetSingularName().data());

                            SmartPointer<TaskCreateUnit> create_unit_task(new (std::nothrow)
                                                                              TaskCreateUnit(unit, manager));

                            AppendTask(*create_unit_task);
                        }
                    }

                    return;
                }

                {
                    /* in case a taskless payload unit is waiting to be activated by a container unit
                     * do not assign it any tasks to be able to continue the requested activation later
                     */
                    if (unit->GetOrder() == ORDER_IDLE && unit->GetOrderState() == ORDER_STATE_STORE) {
                        auto container{unit->GetParent()};

                        if (container && container->GetParent() == unit) {
                            Rect bounds;
                            auto position{Point(unit->grid_x, unit->grid_y)};

                            container->GetBounds(&bounds);

                            if (Access_IsInsideBounds(&bounds, &position)) {
                                return;
                            }
                        }
                    }
                }

                if (ResourceManager_GetSettings()->GetNumericValue("opponent") >= OPPONENT_TYPE_APPRENTICE) {
                    if (unit->GetBaseValues()->GetAttribute(ATTRIB_HITS) != unit->hits ||
                        (unit->GetOrderState() == ORDER_STATE_STORE &&
                         unit->GetParent()->GetOrderState() != ORDER_STATE_UNIT_READY)) {
                        if (!(unit->flags & STATIONARY)) {
                            SmartPointer<Task> repair_task(new (std::nothrow) TaskRepair(unit));

                            AppendTask(*repair_task);

                            return;
                        }
                    }
                }

                if (ResourceManager_GetSettings()->GetNumericValue("opponent") >= OPPONENT_TYPE_EXPERT) {
                    if (unit->flags & (MOBILE_AIR_UNIT | MOBILE_SEA_UNIT | MOBILE_LAND_UNIT)) {
                        if (!(unit->flags & REGENERATING_UNIT)) {
                            if (AiPlayer_Teams[unit->team].ShouldUpgradeUnit(unit)) {
                                SmartPointer<Task> upgrade_task(new (std::nothrow) TaskUpgrade(unit));

                                AppendTask(*upgrade_task);

                                return;
                            }
                        }
                    }
                }

                if (unit->ammo < unit->GetBaseValues()->GetAttribute(ATTRIB_ROUNDS)) {
                    SmartPointer<Task> reload_task(new (std::nothrow) TaskReload(unit));

                    AppendTask(*reload_task);

                    return;
                }

                if (unit->flags & (MOBILE_AIR_UNIT | MOBILE_SEA_UNIT | MOBILE_LAND_UNIT)) {
                    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
                        if ((*it).GetTeam() == unit->team && (*it).ExchangeOperator(*unit)) {
                            return;
                        }
                    }
                }

                for (auto it = unit_requests.Begin(), it_end = unit_requests.End(); it != it_end; ++it) {
                    if ((*it).GetTeam() == unit->team) {
                        /* a request whose parent no longer needs units takes none, it drops itself at its turn end */
                        if ((!obtain_units_task || (*it).ComparePriority(task_priority) < 0) &&
                            (*it).CountInstancesOfUnitType(unit->GetUnitType()) && (*it).IsNeeded()) {
                            obtain_units_task = *it;
                            task_priority = obtain_units_task->GetPriority();
                        }
                    }
                }

                if (obtain_units_task) {
                    obtain_units_task->AddUnit(*unit);

                    return;
                }

                if (unit->GetUnitType() == LIGHTPLT || unit->GetUnitType() == LANDPLT ||
                    unit->GetUnitType() == SHIPYARD || unit->GetUnitType() == AIRPLT ||
                    unit->GetUnitType() == TRAINHAL || unit->GetUnitType() == CONSTRCT ||
                    unit->GetUnitType() == ENGINEER) {
                    for (auto it = unit_requests.Begin(), it_end = unit_requests.End(); it != it_end; ++it) {
                        if ((*it).GetTeam() == unit->team) {
                            (*it).Init();
                        }
                    }
                }

                SmartPointer<Task> best_task;
                int32_t distance;
                int32_t minimum_distance{INT32_MAX};

                for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
                    if ((*it).GetTeam() == unit->team && (*it).IsUnitUsable(*unit)) {
                        Rect bounds;

                        (*it).GetBounds(&bounds);

                        distance = (unit->grid_x - bounds.ulx) * (unit->grid_x - bounds.ulx) +
                                   (unit->grid_y - bounds.uly) * (unit->grid_y - bounds.uly);

                        if (!best_task || distance < minimum_distance) {
                            best_task = *it;
                            minimum_distance = distance;
                        }
                    }
                }

                if (best_task) {
                    best_task->AddUnit(*unit);
                }
            }
        }

    } else {
        unit->RemoveTasks();
    }
}

void TaskManager::RemoveTask(Task& task) {
    if (task.GetType() == TaskType_TaskObtainUnits) {
        unit_requests.Remove(*dynamic_cast<TaskObtainUnits*>(&task));
    }

    AILOG(log, "Task Manager: remove task '{}'.", Task_GetName(&task));

    tasks.Remove(task);
}

void TaskManager::RemoveDestroyedUnit(UnitInfo* unit) {
    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        (*it).EventUnitDestroyed(*unit);
    }
}

void TaskManager::AddSpottedUnit(UnitInfo* unit) {
    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        (*it).EventEnemyUnitSpotted(*unit);
    }
}

uint32_t TaskManager::GetRemindersCount() const {
    return normal_reminders.GetCount() + priority_reminders.GetCount() + deferred_reminders.GetCount();
}

SmartList<Task>& TaskManager::GetTaskList() { return tasks; }
