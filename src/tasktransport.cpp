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

#include "tasktransport.hpp"

#include <format>

#include "access.hpp"
#include "ailog.hpp"
#include "aiplayer.hpp"
#include "game_manager.hpp"
#include "remote.hpp"
#include "task_manager.hpp"
#include "taskdump.hpp"
#include "unit.hpp"
#include "units_manager.hpp"

TaskTransport::TaskTransport(TaskMove* task_move_, ResourceID transporter)
    : Task(task_move_->GetTeam(), nullptr, task_move_->GetPriority()) {
    transporter_unit_type = transporter;
    task_move = task_move_;
    waypoint = task_move_->GetTransporterWaypoint();
    is_asking_clients = false;
    move_tasks.PushBack(*task_move_);
    task_move_->GetPassenger()->AddDelayedTask(this);
}

TaskTransport::~TaskTransport() {}

void TaskTransport::AddClients(SmartList<TaskMove>* list) {
    if (unit_transporter && unit_transporter->storage) {
        for (auto it = UnitsManager_MobileLandSeaUnits.Begin(), it_end = UnitsManager_MobileLandSeaUnits.End();
             it != it_end; ++it) {
            if ((*it).GetOrder() == ORDER_IDLE && unit_transporter == (*it).GetParent() && (*it).team == m_team) {
                if (!(*it).GetTask() || (*it).GetTask()->GetType() != TaskType_TaskMove) {
                    TaskMove* task = new (std::nothrow) TaskMove(it->Get(), &TaskTransport_MoveFinishedCallback);

                    TaskManager.AppendTask(*task);
                }

                SDL_assert((*it).GetTask()->GetType() == TaskType_TaskMove);
                SDL_assert(unit_transporter->storage >= 0);

                list->PushBack(*dynamic_cast<TaskMove*>((*it).GetTask()));

                if (list->GetCount() == static_cast<uint32_t>(unit_transporter->storage)) {
                    return;
                }
            }
        }
    }
}

bool TaskTransport::WillTransportNewClient(TaskMove* task) {
    bool result;

    if (!unit_transporter || unit_transporter->hits > 0) {
        if (!unit_transporter ||
            (UnitsManager_GetCurrentUnitValues(&UnitsManager_TeamInfo[m_team], transporter_unit_type)
                 ->GetAttribute(ATTRIB_STORAGE) > unit_transporter->storage)) {
            if (task->GetPassenger()) {
                if (move_tasks.GetCount() != 0 || (unit_transporter && unit_transporter->storage != 0)) {
                    if (unit_transporter) {
                        int32_t distance;
                        Point position(unit_transporter->grid_x, unit_transporter->grid_y);
                        UnitInfo* passenger = task->GetPassenger();

                        distance = Access_GetApproximateDistance(unit_transporter->grid_x - passenger->grid_x,
                                                                 unit_transporter->grid_y - passenger->grid_y);

                        if (move_tasks.GetCount()) {
                            int32_t distance2;

                            for (auto it = move_tasks.Begin(), it_end = move_tasks.End(); it != it_end; ++it) {
                                if ((*it).GetPassenger()) {
                                    passenger = (*it).GetPassenger();

                                    distance2 =
                                        Access_GetApproximateDistance(unit_transporter->grid_x - passenger->grid_x,
                                                                      unit_transporter->grid_y - passenger->grid_y);

                                    if (distance2 < distance) {
                                        return false;
                                    }
                                }
                            }
                        }

                        if (unit_transporter->storage > 0) {
                            SmartList<TaskMove> moves;
                            int32_t distance2;

                            AILOG(log, "Task Transport: Will Transport ");

                            AddClients(&moves);

                            for (auto it = moves.Begin(), it_end = moves.End(); it != it_end; ++it) {
                                if ((*it).GetPassenger()) {
                                    distance2 = Access_GetApproximateDistance(position, (*it).GetDestination());

                                    if (distance2 < distance) {
                                        AILOG_LOG(log, "FALSE");

                                        return false;
                                    }
                                }
                            }

                            AILOG_LOG(log, "TRUE");

                            result = true;

                        } else {
                            result = true;
                        }

                    } else {
                        if (static_cast<uint32_t>(
                                UnitsManager_GetCurrentUnitValues(&UnitsManager_TeamInfo[m_team], transporter_unit_type)
                                    ->GetAttribute(ATTRIB_STORAGE)) > move_tasks.GetCount()) {
                            result = true;

                        } else {
                            result = false;
                        }
                    }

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

bool TaskTransport::ChooseNewTask() {
    int32_t distance;
    int32_t minimum_distance{INT32_MAX};
    bool result;

    AILOG(log, "Transport: Choose New Task.");

    if (unit_transporter) {
        Point position(unit_transporter->grid_x, unit_transporter->grid_y);
        Point point;

        task_move = nullptr;

        if (unit_transporter->storage < unit_transporter->GetBaseValues()->GetAttribute(ATTRIB_STORAGE)) {
            TransporterMap map(&*unit_transporter, 1,
                               unit_transporter->GetUnitType() == CLNTRANS ? CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE
                                                                           : CAUTION_LEVEL_AVOID_ALL_DAMAGE);

            if (move_tasks.GetCount()) {
                for (auto it = move_tasks.Begin(), it_end = move_tasks.End(); it != it_end; ++it) {
                    if ((*it).GetPassenger() && (*it).GetPassenger()->GetOrder() != ORDER_IDLE &&
                        (*it).GetTransporterType() != INVALID_ID) {
                        distance = Access_GetSquaredDistance((*it).GetPassenger(), position);

                        if (!task_move || distance < minimum_distance) {
                            minimum_distance = distance;
                            task_move = it->Get();
                        }

                    } else {
                        if ((*it).GetPassenger()) {
                            (*it).GetPassenger()->RemoveDelayedTask(this);
                        }

                        move_tasks.Remove(*it);
                    }
                }
            }

            for (auto it = UnitsManager_MobileLandSeaUnits.Begin(), it_end = UnitsManager_MobileLandSeaUnits.End();
                 it != it_end; ++it) {
                if ((*it).team == m_team && ((*it).flags & MOBILE_LAND_UNIT) && (*it).GetUnitType() != SURVEYOR) {
                    if ((*it).GetTask() && (*it).GetTask()->GetType() == TaskType_TaskMove &&
                        UnitsManager_IsWaitingPassenger(&*unit_transporter, it->Get())) {
                        TaskMove* move = dynamic_cast<TaskMove*>((*it).GetTask());

                        if ((*it).speed == 0 || move->GetTransporterType() != INVALID_ID) {
                            distance = Access_GetSquaredDistance(it->Get(), position);

                            if (!task_move || distance < minimum_distance) {
                                if (TaskTransport_Search(&*unit_transporter, it->Get(), &map)) {
                                    task_move = move;
                                    minimum_distance = distance;
                                    point.x = (*it).grid_x;
                                    point.y = (*it).grid_y;
                                }
                            }
                        }
                    }
                }
            }
        }

        if (unit_transporter->storage > 0) {
            SmartList<TaskMove> moves;

            AddClients(&moves);

            for (auto it = moves.Begin(), it_end = moves.End(); it != it_end; ++it) {
                if ((*it).GetPassenger()) {
                    distance = Access_GetSquaredDistance(position, (*it).GetDestination());

                    if (!task_move || distance < minimum_distance) {
                        minimum_distance = distance;
                        task_move = it->Get();
                    }

                } else {
                    moves.Remove(*it);
                }
            }
        }

        if (task_move) {
            AILOG_LOG(log, "Transport: moving to drop off {}.",
                      ResourceManager_GetUnit(task_move->GetPassenger()->GetUnitType()).GetId());

            result = true;

        } else {
            SmartPointer<Task> task(this);

            TaskManager.ClearUnitTasksAndRemindAvailable(&*unit_transporter);

            unit_transporter = nullptr;

            if (task_obtain_units) {
                task_obtain_units->RemoveSelf();
                task_obtain_units = nullptr;
            }

            AILOG_LOG(log, "Transport Task Removed.");

            TaskManager.RemoveTask(*this);

            result = false;
        }

    } else {
        result = false;
    }

    return result;
}

bool TaskTransport::IsClient(TaskMove* move) {
    bool result{false};

    for (auto it = move_tasks.Begin(), it_end = move_tasks.End(); it != it_end; ++it) {
        if (it->Get() == move) {
            result = true;
            break;
        }
    }

    return result;
}

void TaskTransport::AddClient(TaskMove* move) {
    AILOG(log, "Transport: Add Client {}.", ResourceManager_GetUnit(move->GetPassenger()->GetUnitType()).GetId());

    move_tasks.PushBack(*move);
    move->GetPassenger()->AddDelayedTask(this);

    if (!task_move) {
        task_move = move;
    }

    if (unit_transporter) {
        Task_RemoveMovementTasks(&*unit_transporter);
        Task_RemindMoveFinished(&*unit_transporter, true);

    } else {
        AILOG_LOG(log, "Waiting for transport.");
    }
}

void TaskTransport::RemoveClient(TaskMove* move) {
    if (move->GetPassenger()) {
        if (move->GetPassenger()->GetOrder() != ORDER_IDLE) {
            move->RemoveTransport();
        }

        move->GetPassenger()->RemoveDelayedTask(this);
    }

    move_tasks.Remove(*move);
}

/* A client whose move ended leaves the transport. A transport left without a transporter and without clients keeps
 * its request for a transporter until its turn start, as a client that leaves often comes back with a new move in
 * the same turn.
 */
void TaskTransport::WithdrawClient(TaskMove* move) {
    if (IsClient(move)) {
        AILOG(log, "Transport: withdraw client {}.",
              ResourceManager_GetUnit(move->GetPassenger()->GetUnitType()).GetId());

        if (task_move.Get() == move) {
            waypoint = move->GetTransporterWaypoint();
        }

        RemoveClient(move);

        if (task_move.Get() == move) {
            task_move = nullptr;

            if (unit_transporter) {
                EndTransporterMoves();
                Task_RemindMoveFinished(&*unit_transporter, true);
            }
        }

        if (!unit_transporter && move_tasks.GetCount() == 0) {
            AILOG_LOG(log, "Transport waits for a client until its turn start.");
        }
    }
}

/* Ends the moves that the transport gave its transporter. Task_RemoveMovementTasks() leaves alone the moves of an idle
 * unit, but a transporter that rides in another transporter is idle too, and its move would come back to a transport
 * without a current client.
 */
void TaskTransport::EndTransporterMoves() {
    if (unit_transporter->GetOrder() == ORDER_IDLE) {
        SmartList<Task> moves;

        for (auto it = unit_transporter->GetTasks().Begin(), it_end = unit_transporter->GetTasks().End(); it != it_end;
             ++it) {
            if ((*it).GetType() == TaskType_TaskMove && (*it).GetParent() == this) {
                moves.PushBack(*it);
            }
        }

        for (auto it = moves.Begin(), it_end = moves.End(); it != it_end; ++it) {
            unit_transporter->RemoveTask(it->Get(), false);
            (*it).RemoveUnit(*unit_transporter);
        }

    } else {
        Task_RemoveMovementTasks(&*unit_transporter);
    }
}

void TaskTransport::MoveFinishedCallback1(Task* task, UnitInfo* unit, char result) {
    if (result == TASKMOVE_RESULT_SUCCESS) {
        Task_RemindMoveFinished(unit, unit->speed > 0);

    } else if (result == TASKMOVE_RESULT_BLOCKED) {
        TaskTransport* transport = dynamic_cast<TaskTransport*>(task);

        transport->RemoveClient(transport->task_move.Get());
        transport->ChooseNewTask();
    }
}

void TaskTransport::MoveFinishedCallback2(Task* task, UnitInfo* unit, char result) {
    if (result == TASKMOVE_RESULT_SUCCESS) {
        Task_RemindMoveFinished(unit, unit->speed > 0);

    } else if (result == TASKMOVE_RESULT_BLOCKED) {
        TaskTransport* transport = dynamic_cast<TaskTransport*>(task);

        if (transport->task_move->GetPassenger()) {
            AILOG(log, "Transport: dump client {}.",
                  ResourceManager_GetUnit(transport->task_move->GetPassenger()->GetUnitType()).GetId());

            SmartPointer<Task> dump =
                new (std::nothrow) TaskDump(transport, &*transport->task_move, &*transport->unit_transporter);

            TaskManager.AppendTask(*dump);

        } else {
            AILOG(log, "Transport: move task without passenger.");

            transport->RemoveClient(transport->task_move.Get());
            transport->ChooseNewTask();
        }
    }
}

bool TaskTransport::IsUnitTransferable(UnitInfo& unit) { return unit_transporter != unit; }

std::string TaskTransport::WriteStatusLog() const {
    std::string result = "Transport units: ";

    if (unit_transporter || !task_obtain_units) {
        if (task_move && task_move->GetPassenger()) {
            const UnitInfo* const passenger = task_move->GetPassenger();
            const std::string& type = ResourceManager_GetUnit(passenger->GetUnitType()).GetId();

            if (passenger->GetOrder() == ORDER_IDLE) {
                if (unit_transporter && unit_transporter->storage > 0) {
                    result = std::format("Transport units: drop off {} {} at [{},{}]", type, passenger->unit_id,
                                         task_move->GetDestination().x + 1, task_move->GetDestination().y + 1);
                }

            } else {
                result = std::format("Transport units: pick up {} {} at [{},{}]", type, passenger->unit_id,
                                     passenger->grid_x + 1, passenger->grid_y + 1);
            }

        } else {
            result += " doing nothing. ";
        }

    } else {
        result =
            std::format("Transport units: Waiting for {}.", ResourceManager_GetUnit(transporter_unit_type).GetId());
    }

    return result;
}

Rect* TaskTransport::GetBounds(Rect* bounds) {
    if (unit_transporter) {
        bounds->ulx = unit_transporter->grid_x;
        bounds->uly = unit_transporter->grid_y;
        bounds->lrx = bounds->ulx + 1;
        bounds->lry = bounds->uly + 1;

    } else if (task_move) {
        bounds->ulx = task_move->GetTransporterWaypoint().x;
        bounds->uly = task_move->GetTransporterWaypoint().y;
        bounds->lrx = bounds->ulx + 1;
        bounds->lry = bounds->uly + 1;

    } else {
        bounds->ulx = waypoint.x;
        bounds->uly = waypoint.y;
        bounds->lrx = bounds->ulx + 1;
        bounds->lry = bounds->uly + 1;
    }

    return bounds;
}

uint8_t TaskTransport::GetType() const { return TaskType_TaskTransport; }

/* A transport without a transporter needs one, also while it waits for a client to come back.
 */
bool TaskTransport::IsNeeded() { return !unit_transporter; }

/* A transport has no parent, it is as urgent as the units that wait for it. A unit that works for the transport
 * itself, on the way to build the factory of its transporter, adds nothing: asked again, the transport says no.
 */
bool TaskTransport::IsUrgent() {
    bool result = false;

    if (!is_asking_clients) {
        is_asking_clients = true;

        for (auto it = move_tasks.Begin(), it_end = move_tasks.End(); it != it_end && !result; ++it) {
            result = (*it).IsUrgent();
        }

        is_asking_clients = false;
    }

    return result;
}

void TaskTransport::AddUnit(UnitInfo& unit) {
    AILOG(log, "Transport: Add {}.", ResourceManager_GetUnit(unit.GetUnitType()).GetId());

    if (!unit_transporter && unit.GetUnitType() == transporter_unit_type) {
        unit_transporter = unit;
        unit_transporter->AddTask(this);
        if (ChooseNewTask()) {
            Task_RemindMoveFinished(&unit, true);
        }
    }
}

void TaskTransport::Init() {
    if (unit_transporter) {
        AILOG(log, "Transport: Begin.");

        unit_transporter->AddTask(this);

    } else {
        task_obtain_units = new (std::nothrow) TaskObtainUnits(this, task_move->GetTransporterWaypoint());

        task_obtain_units->AddUnit(transporter_unit_type);

        TaskManager.AppendTask(*task_obtain_units);
    }
}

/* A transport that still has neither a transporter nor clients at its turn start ends together with its request for
 * a transporter.
 */
void TaskTransport::BeginTurn() {
    if (!unit_transporter && move_tasks.GetCount() == 0) {
        AILOG(log, "Transport: no client came back, Transport Task Removed.");

        RemoveSelf();

    } else {
        EndTurn();
    }
}

void TaskTransport::ChildComplete(Task* task) {
    AILOG(log, "Transport: Child Complete: ");

    if (task->GetType() == TaskType_TaskMove) {
        TaskMove* move = dynamic_cast<TaskMove*>(task);

        if (move->GetPassenger()) {
            move->GetPassenger()->RemoveDelayedTask(this);
        }

        move_tasks.Remove(*move);

        if (&*task_move == task) {
            if (unit_transporter) {
                AILOG_LOG(log, "client {}", ResourceManager_GetUnit(task_move->GetPassenger()->GetUnitType()).GetId());

                Task_RemoveMovementTasks(&*unit_transporter);
                Task_RemindMoveFinished(&*unit_transporter, true);
            }

            task_move = nullptr;

        } else {
            AILOG_LOG(log, "secondary client.");
        }
    }

    if (&*task_obtain_units == task) {
        AILOG_LOG(log, "obtainer.");

        task_obtain_units = nullptr;
    }
}

void TaskTransport::EndTurn() {
    AILOG(log, "Transport: End Turn.");

    if (unit_transporter && unit_transporter->IsReadyForOrders(this)) {
        Execute(*unit_transporter);
    }
}

// a transporter that arrives starts its work in AddUnit()
bool TaskTransport::IsEndTurnNeeded() { return unit_transporter != nullptr; }

bool TaskTransport::Execute(UnitInfo& unit) {
    bool result;

    if (unit_transporter == &unit && unit.IsReadyForOrders(this)) {
        AILOG(log, "Transport: Move Finished.");

        if (Task_RetreatFromDanger(this, &unit, CAUTION_LEVEL_AVOID_ALL_DAMAGE)) {
            result = true;

        } else if (ChooseNewTask()) {
            int32_t distance = (transporter_unit_type == AIRTRANS) ? 0 : 3;

            if (task_move->GetPassenger()->GetOrder() == ORDER_IDLE) {
                if (unit.storage > 0) {
                    const Point destination = task_move->GetDestination();

                    if (destination.x >= 0 && destination.y >= 0) {
                        if (Access_GetSquaredDistance(unit_transporter.Get(), destination) <= distance) {
                            UnloadUnit(task_move->GetPassenger());

                        } else {
                            SmartPointer<Task> move = new (std::nothrow) TaskMove(
                                &*unit_transporter, this, distance,
                                unit_transporter->GetUnitType() == CLNTRANS ? CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE
                                                                            : CAUTION_LEVEL_AVOID_ALL_DAMAGE,
                                destination, &MoveFinishedCallback2);

                            TaskManager.AppendTask(*move);
                        }

                        result = true;

                    } else {
                        result = false;
                    }

                } else {
                    result = false;
                }

            } else {
                SmartPointer<UnitInfo> passenger(task_move->GetPassenger());
                Point position = task_move->GetTransporterWaypoint();
                Point line_distance;

                if (UnitsManager_IsWaitingPassenger(&*unit_transporter, &*passenger)) {
                    if (Access_GetApproximateDistance(&*unit_transporter, &*passenger) > distance) {
                        // a passenger without a planned waypoint is met where it stands
                        if (unit_transporter->GetUnitType() == AIRTRANS ||
                            unit_transporter->GetUnitType() == CLNTRANS || position.x < 0 || position.y < 0) {
                            position.x = passenger->grid_x;
                            position.y = passenger->grid_y;
                        }

                        line_distance.x = position.x - unit_transporter->grid_x;
                        line_distance.y = position.y - unit_transporter->grid_y;

                        if (line_distance.x * line_distance.x + line_distance.y * line_distance.y > distance) {
                            SmartPointer<Task> move = new (std::nothrow)
                                TaskMove(&*unit_transporter, this, distance, CAUTION_LEVEL_AVOID_ALL_DAMAGE, position,
                                         &MoveFinishedCallback1);

                            TaskManager.AppendTask(*move);

                            result = true;

                        } else {
                            result = false;
                        }

                    } else {
                        LoadUnit(task_move->GetPassenger());

                        result = true;
                    }

                } else {
                    result = false;
                }
            }

        } else {
            result = false;
        }

    } else {
        result = false;
    }

    return result;
}

void TaskTransport::RemoveSelf() {
    for (auto it = move_tasks.Begin(), it_end = move_tasks.End(); it != it_end; ++it) {
        if ((*it).GetPassenger()) {
            (*it).GetPassenger()->RemoveDelayedTask(this);
        }
    }

    move_tasks.Clear();

    if (unit_transporter) {
        TaskManager.ClearUnitTasksAndRemindAvailable(&*unit_transporter);
    }

    if (task_obtain_units) {
        task_obtain_units->RemoveSelf();
    }

    unit_transporter = nullptr;
    task_move = nullptr;
    task_obtain_units = nullptr;
    m_parent = nullptr;

    TaskManager.RemoveTask(*this);
}

void TaskTransport::RemoveUnit(UnitInfo& unit) {
    if (unit_transporter == &unit) {
        AILOG(log, "Transport: Remove {}.", ResourceManager_GetUnit(unit.GetUnitType()).GetId());

        for (auto it = move_tasks.Begin(), it_end = move_tasks.End(); it != it_end; ++it) {
            RemoveClient(it->Get());
        }

        move_tasks.Clear();

        TaskManager.RemoveTask(*this);
    }
}

void TaskTransport::EventUnitLoaded(UnitInfo& unit1, UnitInfo& unit2) {
    if (unit_transporter == &unit1) {
        AILOG(log, "Transport: {} Loaded.", ResourceManager_GetUnit(unit2.GetUnitType()).GetId());

        for (auto it = move_tasks.Begin(), it_end = move_tasks.End(); it != it_end; ++it) {
            if ((*it).GetPassenger() == &unit2) {
                unit2.RemoveDelayedTask(this);
                move_tasks.Remove(*it);
                break;
            }
        }

        Task_RemindMoveFinished(&unit1, true);
    }
}

void TaskTransport::EventUnitUnloaded(UnitInfo& unit1, UnitInfo& unit2) {
    AILOG(log, "Transport: {} Unloaded.", ResourceManager_GetUnit(unit2.GetUnitType()).GetId());

    TaskTransport_EndRide(unit1, unit2);
}

void TaskTransport::EventZoneCleared(Zone* zone, bool status) {
    if (status && unit_transporter && unit_transporter->GetOrder() == ORDER_AWAIT) {
        Task_RemindMoveFinished(&*unit_transporter);
    }
}

bool TaskTransport_Search(UnitInfo* transporter, UnitInfo* client, TransporterMap* map) {
    SmartPointer<TaskMove> move(dynamic_cast<TaskMove*>(client->GetTask()));
    Point destination = move->GetDestination();
    Point position(client->grid_x, client->grid_y);
    bool result;

    if (destination.x >= 0) {
        if (transporter->GetUnitType() != CLNTRANS ||
            (client->GetUnitType() == INFANTRY || client->GetUnitType() == COMMANDO)) {
            if (position.x != destination.x || position.y != destination.y) {
                if (map->Search(position)) {
                    if (transporter->GetUnitType() == AIRTRANS) {
                        result = map->Search(destination);

                    } else {
                        Rect bounds;
                        Point site;

                        rect_init(&bounds, std::max(0, destination.x - 1), std::max(0, destination.y - 1),
                                  std::min(static_cast<int32_t>(ResourceManager_MapSize.x), destination.x + 2),
                                  std::min(static_cast<int32_t>(ResourceManager_MapSize.y), destination.y + 2));

                        for (site.x = bounds.ulx; site.x < bounds.lrx; ++site.x) {
                            for (site.y = bounds.uly; site.y < bounds.lry; ++site.y) {
                                if (map->Search(site)) {
                                    return true;
                                }
                            }
                        }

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

    } else {
        result = false;
    }

    return result;
}

void TaskTransport_MoveFinishedCallback(Task* task, UnitInfo* unit, char result) {
    if (result == TASKMOVE_RESULT_SUCCESS) {
        Task_RemindMoveFinished(unit, unit->speed > 0 ? true : false);
    }
}

bool TaskTransport_FindPassenger(UnitInfo& transporter, UnitInfo** passenger, Point* destination) {
    int32_t minimum_distance = INT32_MAX;
    bool result = false;

    for (auto it = UnitsManager_MobileLandSeaUnits.Begin(), it_end = UnitsManager_MobileLandSeaUnits.End();
         it != it_end; ++it) {
        if ((*it).GetOrder() == ORDER_IDLE && (*it).GetParent() == &transporter && (*it).team == transporter.team) {
            if (!(*it).GetTask() || (*it).GetTask()->GetType() != TaskType_TaskMove) {
                SmartPointer<Task> move(new (std::nothrow) TaskMove(it->Get(), &TaskTransport_MoveFinishedCallback));

                TaskManager.AppendTask(*move);
            }

            SDL_assert((*it).GetTask()->GetType() == TaskType_TaskMove);

            const Point site = dynamic_cast<TaskMove*>((*it).GetTask())->GetDestination();
            const int32_t distance = Access_GetSquaredDistance(&transporter, site);

            if (site.x >= 0 && distance < minimum_distance) {
                *passenger = it->Get();
                *destination = site;
                minimum_distance = distance;
                result = true;
            }
        }
    }

    return result;
}

void TaskTransport_EndRide(UnitInfo& transporter, UnitInfo& client) {
    if (client.GetTask() && client.GetTask()->GetType() == TaskType_TaskMove) {
        dynamic_cast<TaskMove*>(client.GetTask())->EndRide();
    }

    Task_RemindMoveFinished(&client, true);
    Task_RemindMoveFinished(&transporter);
}

void TaskTransport_FinishTransport(Task* const task, UnitInfo* const transporter, UnitInfo* const client, Point site) {
    if (GameManager_IsActiveTurn(task->GetTeam())) {
        AILOG(log, "TaskAssistMove: Unload {}.", ResourceManager_GetUnit(client->GetUnitType()).GetId());

        auto unit_in_the_way = Access_GetTeamUnit(site.x, site.y, task->GetTeam(), MOBILE_SEA_UNIT | MOBILE_LAND_UNIT);

        if (unit_in_the_way) {
            SDL_assert(client->GetTask()->GetType() == TaskType_TaskMove);

            TaskMove* const move = dynamic_cast<TaskMove*>(client->GetTask());

            /* a landing zone the clear zone task did not clear within a whole turn holds a unit it cannot move */
            if (move->IsLandingZoneOverdue()) {
                if (move->ChangeDropOff()) {
                    AILOG_LOG(log, "Landing zone [{},{}] not cleared, drop off moved to [{},{}].", site.x + 1,
                              site.y + 1, move->GetDestination().x + 1, move->GetDestination().y + 1);

                    Task_RemindMoveFinished(transporter);

                } else {
                    AILOG_LOG(log, "Landing zone [{},{}] not cleared, no other drop off.", site.x + 1, site.y + 1);
                }

            } else if (Task_IsReadyToTakeOrders(unit_in_the_way)) {
                SmartPointer<Zone> zone = new (std::nothrow) Zone(client, task);

                AILOG_LOG(log, "Must clear landing zone first.");

                zone->Add(&site);

                AiPlayer_Teams[task->GetTeam()].ClearZone(zone.Get());
            }

        } else if (Access_IsAccessible(client->GetUnitType(), task->GetTeam(), site.x, site.y,
                                       AccessModifier_SameClassBlocks)) {
            if (transporter->GetUnitType() == AIRTRANS) {
                UnitsManager_SetNewOrder(transporter, ORDER_REQUEST_COMMAND, ORDER_UNLOAD, ORDER_STATE_INIT,
                                         {.parent = client, .move_to = site});

            } else {
                UnitsManager_SetNewOrder(transporter, ORDER_REQUEST_COMMAND, ORDER_ACTIVATE,
                                         ORDER_STATE_EXECUTING_ORDER, {.parent = client, .move_to = site});
            }

        } else {
            SDL_assert(client->GetTask()->GetType() == TaskType_TaskMove);

            dynamic_cast<TaskMove*>(client->GetTask())->SetDestination(Point(-1, -1));
        }
    }
}

bool TaskTransport::LoadUnit(UnitInfo* unit) {
    bool result;

    if (unit_transporter && unit_transporter->IsReadyForOrders(this) && GameManager_IsActiveTurn(m_team)) {
        AILOG(log, "Transport: Load {} on {}.", ResourceManager_GetUnit(unit->GetUnitType()).GetId(),
              ResourceManager_GetUnit(unit_transporter->GetUnitType()).GetId());

        if (UnitsManager_IsWaitingPassenger(&*unit_transporter, unit) && GameManager_IsActiveTurn(m_team)) {
            int32_t distance = Access_GetApproximateDistance(unit, &*unit_transporter);

            if (unit_transporter->GetUnitType() == AIRTRANS && distance > 0) {
                AILOG_LOG(log, "Too far away.");

                result = false;

            } else if ((unit_transporter->GetUnitType() == SEATRANS || unit_transporter->GetUnitType() == CLNTRANS) &&
                       distance > 3) {
                AILOG_LOG(log, "Too far away.");

                result = false;

            } else if (unit_transporter->GetUnitType() == AIRTRANS) {
                SDL_assert(GameManager_IsActiveTurn(m_team));

                UnitsManager_SetNewOrder(&*unit_transporter, ORDER_REQUEST_COMMAND, ORDER_LOAD, ORDER_STATE_INIT,
                                         {.parent = unit});

                result = true;

            } else if (unit->speed) {
                SDL_assert(GameManager_IsActiveTurn(m_team));

                SmartPointer<GroundPath> path =
                    new (std::nothrow) GroundPath(unit_transporter->grid_x, unit_transporter->grid_y);

                path->AddStep(unit_transporter->grid_x - unit->grid_x, unit_transporter->grid_y - unit->grid_y);

                unit->Redraw();

                UnitsManager_SetNewOrder(
                    unit, ORDER_REQUEST_COMMAND, ORDER_MOVE_TO_UNIT, ORDER_STATE_IN_PROGRESS,
                    {.move_to = Point(unit_transporter->grid_x, unit_transporter->grid_y), .path = &*path});

                if (Remote_IsNetworkGame) {
                    Remote_SendNetPacket_38(unit);
                }

                result = true;

            } else {
                result = false;
            }

        } else {
            AILOG_LOG(log, "Unit not ready for orders.");

            result = false;
        }

    } else {
        result = false;
    }

    return result;
}

void TaskTransport::UnloadUnit(UnitInfo* client) {
    TaskTransport_FinishTransport(this, unit_transporter.Get(), client, task_move->GetDestination());
}

ResourceID TaskTransport::GetTransporterType() const { return transporter_unit_type; }
