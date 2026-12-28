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

#include "taskmove.hpp"

#include <algorithm>
#include <cmath>
#include <format>

#include "access.hpp"
#include "adjustrequest.hpp"
#include "ai.hpp"
#include "aiattack.hpp"
#include "ailog.hpp"
#include "aiplayer.hpp"
#include "builder.hpp"
#include "game_manager.hpp"
#include "hash.hpp"
#include "order_log.hpp"
#include "resource_manager.hpp"
#include "task_manager.hpp"
#include "taskfindpath.hpp"
#include "taskmanagebuildings.hpp"
#include "tasktransport.hpp"
#include "transportorder.hpp"
#include "unit.hpp"
#include "units_manager.hpp"

enum : int32_t {
    TASKMOVE_WAYPOINT_NONE,
    TASKMOVE_WAYPOINT_FOUND,
    TASKMOVE_WAYPOINT_WAIT,
};

/* A stealth unit keeps the speed for a diagonal side step only where that is at most this part of its full speed.
 */
static constexpr int32_t TaskMove_DiagonalStepShare{3};

/* Whether the unit keeps speed back to step aside from a mover that runs into it: a stealth unit that no enemy team
 * detects. A carrier takes its passengers to their destinations at full speed.
 */
static bool TaskMove_IsSideStepper(UnitInfo* unit) {
    return UnitInfo_IsStealthUnitType(unit->GetUnitType()) && !unit->IsDetectedByOtherTeam() && !unit->HasPassengers();
}

/* The cost of a straight step on the ground of the site in quarters of a speed point. Paved ground counts as bare, as
 * the cells around it may be.
 */
static int32_t TaskMove_GetGroundCost(UnitInfo* unit, Point site) {
    const int32_t cost =
        Access_IsAccessible(unit->GetUnitType(), unit->team, site.x, site.y, AccessModifier_NoModifiers);

    return std::max(cost, 4);
}

/* Pays the cost of a step from speed and move_fraction as a move does; false when they do not cover it.
 */
static bool TaskMove_PayStep(int32_t step_cost, int32_t* speed, int32_t* move_fraction) {
    const int32_t cost = step_cost - std::min(*move_fraction, step_cost);
    const int32_t points = (cost + 3) / 4;
    bool result;

    if (*speed > 0 && points <= *speed) {
        *speed -= points;
        *move_fraction = points * 4 - cost;

        result = true;

    } else {
        result = false;
    }

    return result;
}

TaskMove::TaskMove(UnitInfo* unit, Task* task, uint16_t minimum_distance_, uint8_t caution_level_, Point destination,
                   void (*result_callback_)(Task* task, UnitInfo* unit, char result))
    : Task(unit->team, task, task ? task->GetPriority() : TASK_PRIORITY_ATTACK_MOBILE) {
    path_result = TASKMOVE_RESULT_SUCCESS;
    passenger = unit;
    minimum_distance = minimum_distance_;

    SDL_assert(unit->team == m_team);

    caution_level = caution_level_;

    if (passenger->GetAiStateBits() & UnitInfo::AI_STATE_NO_RETREAT) {
        caution_level = CAUTION_LEVEL_NONE;
    }

    if (passenger->ammo == 0 && passenger->GetBaseValues()->GetAttribute(ATTRIB_AMMO) > 0 &&
        caution_level > CAUTION_LEVEL_NONE) {
        caution_level = CAUTION_LEVEL_AVOID_ALL_DAMAGE;
    }

    destination_waypoint = destination;
    passenger_waypoint = destination;
    transport_waypoint = destination;
    passenger_destination = destination;
    landing_zone_site.x = -1;
    landing_zone_site.y = -1;
    landing_zone_turn = 0;

    transporter_unit_type = INVALID_ID;

    result_callback = result_callback_;

    finish_on_arrival = false;
    is_optional = false;
    move_order_issued = false;
    is_set_down = false;
    is_dumped = false;
    ride_distance = INT32_MAX;
    stop_cell_searches = 0;
}

TaskMove::TaskMove(UnitInfo* unit, void (*result_callback_)(Task* task, UnitInfo* unit, char result))
    : Task(unit->team, nullptr, TASK_PRIORITY_MOVE) {
    passenger = unit;
    path_result = TASKMOVE_RESULT_SUCCESS;
    minimum_distance = 0;
    caution_level = CAUTION_LEVEL_AVOID_ALL_DAMAGE;

    destination_waypoint.x = -1;
    destination_waypoint.y = -1;
    transport_waypoint.x = -1;
    transport_waypoint.y = -1;
    passenger_waypoint.x = -1;
    passenger_waypoint.y = -1;
    passenger_destination.x = -1;
    passenger_destination.y = -1;
    landing_zone_site.x = -1;
    landing_zone_site.y = -1;
    landing_zone_turn = 0;

    transporter_unit_type = unit->GetParent()->GetUnitType();

    result_callback = result_callback_;

    finish_on_arrival = false;
    is_optional = false;
    move_order_issued = false;
    is_set_down = false;
    is_dumped = false;
    ride_distance = INT32_MAX;
    stop_cell_searches = 0;
}

TaskMove::~TaskMove() {}

int32_t TaskMove::GetCautionLevel(UnitInfo& unit) { return caution_level; }

std::string TaskMove::WriteStatusLog() const {
    if (passenger) {
        if (planned_path.GetCount()) {
            Point waypoint = *planned_path[planned_path.GetCount() - 1];

            if (transporter_unit_type == INVALID_ID) {
                return std::format("Move to [{},{}]", waypoint.x + 1, waypoint.y + 1);

            } else {
                return std::format("Move to [{},{}] via [{},{}] using {}", passenger_destination.x + 1,
                                   passenger_destination.y + 1, waypoint.x + 1, waypoint.y + 1,
                                   ResourceManager_GetUnit(transporter_unit_type).GetId());
            }

        } else if (transporter_unit_type == INVALID_ID) {
            return "Move: calculating.";

        } else {
            return std::format("Move to [{},{}] using {}", passenger_destination.x + 1, passenger_destination.y + 1,
                               ResourceManager_GetUnit(transporter_unit_type).GetId());
        }

    } else {
        return "Move: finished.";
    }
}

uint8_t TaskMove::GetType() const { return TaskType_TaskMove; }

void TaskMove::SetFinishOnArrival(bool value) { finish_on_arrival = value; }

void TaskMove::SetOptional(bool value) { is_optional = value; }

UnitInfo* TaskMove::GetPassenger() { return passenger.Get(); }

void TaskMove::SetDestination(Point site) { passenger_destination = site; }

ResourceID TaskMove::GetTransporterType() const { return transporter_unit_type; }

Point TaskMove::GetTransporterWaypoint() const { return transport_waypoint; }

void TaskMove::RemoveTransport() { transporter_unit_type = INVALID_ID; }

/* The path planned before the ride led to the boarding cell.
 */
void TaskMove::EndRide() {
    planned_path.Clear();
    transporter_unit_type = INVALID_ID;
    is_set_down = true;
}

void TaskMove::Dump(Point site) {
    passenger_destination = site;
    is_dumped = true;
}

void TaskMove::AddUnit(UnitInfo& unit) {
    AILOG(log, "Move: add {}.", ResourceManager_GetUnit(unit.GetUnitType()).GetId());

    if (passenger == &unit && unit.GetTask() == this) {
        Task_RemindMoveFinished(&*passenger, true);
    }
}

void TaskMove::Init() {
    Task_RemoveMovementTasks(&*passenger);
    passenger->AddTask(this);

    if (passenger->GetOrder() == ORDER_IDLE) {
        RemindTurnStart(true);
    }

    if (transporter_unit_type == INVALID_ID && passenger->GetOrder() != ORDER_IDLE) {
        Search(true);
    }
}

void TaskMove::BeginTurn() {
    if (passenger) {
        AILOG(log, "Move {}: Begin Turn", ResourceManager_GetUnit(passenger->GetUnitType()).GetId());

        if (passenger->GetOrder() == ORDER_IDLE && passenger->GetOrderState() == ORDER_STATE_PREPARE_STORE &&
            (passenger_destination.x < 0 || passenger_destination.y < 0)) {
            SmartPointer<UnitInfo> transport(passenger->GetParent());

            SDL_assert(transport != nullptr);

            passenger_destination.x = transport->grid_x;
            passenger_destination.y = transport->grid_y;

            FindWaypointUsingTransport();

            Task_RemindMoveFinished(&*transport, true);
        }

        if (!zone && passenger->IsReadyForOrders(this)) {
            if (transporter_unit_type == INVALID_ID || planned_path.GetCount()) {
                if (passenger->speed > 0) {
                    Task_RemindMoveFinished(&*passenger, true);
                }

            } else {
                AILOG_LOG(log, "Checking if direct route remains blocked.");

                Search(true);
            }
        }
    }
}

void TaskMove::EndTurn() {
    if (passenger && passenger->IsReadyForOrders(this)) {
        if (finish_on_arrival && !HasSpeedBeyond(&*passenger, GetPassengerReserve()) &&
            transporter_unit_type == INVALID_ID) {
            Finished(TASKMOVE_RESULT_SUCCESS);

        } else if (passenger->speed && !zone) {
            Execute(*passenger);
        }
    }
}

bool TaskMove::Execute(UnitInfo& unit) {
    bool result;

    if (passenger == &unit) {
        AILOG(log, "Move finished for {} id {} at [{},{}].", ResourceManager_GetUnit(unit.GetUnitType()).GetId(),
              unit.GetId(), unit.grid_x + 1, unit.grid_y + 1);

        if (unit.IsReadyForOrders(this)) {
            if (UnitsManager_TeamInfo[passenger->team].team_type == TEAM_TYPE_COMPUTER) {
                if (AiAttack_EvaluateAttack(&*passenger, caution_level > CAUTION_LEVEL_NONE)) {
                    result = true;

                } else if (!passenger) {
                    result = true;

                } else if (is_set_down) {
                    ContinueFromDropOff();

                    result = true;

                } else {
                    FindCurrentLocation();

                    if (planned_path.GetCount()) {
                        if (HasSpeedBeyond(&*passenger, GetPassengerReserve())) {
                            if (caution_level > CAUTION_LEVEL_NONE) {
                                if (Task_ShouldReserveShot(&*passenger, Point(passenger->grid_x, passenger->grid_y))) {
                                    int32_t unit_shots = passenger->GetBaseValues()->GetAttribute(ATTRIB_ROUNDS);
                                    int32_t unit_speed = passenger->GetBaseValues()->GetAttribute(ATTRIB_SPEED);

                                    if (passenger->speed <= ((unit_speed + unit_shots - 1) / unit_shots)) {
                                        result = false;

                                        return result;
                                    }
                                }
                            }

                            const int32_t waypoint = FindWaypoint();

                            if (waypoint == TASKMOVE_WAYPOINT_WAIT) {
                                result = false;

                            } else if (waypoint == TASKMOVE_WAYPOINT_FOUND) {
                                if (passenger->flags & MOBILE_AIR_UNIT) {
                                    MoveAirUnit();

                                    result = true;

                                } else if (IsPathClear()) {
                                    result = true;

                                } else if (!zone) {
                                    AILOG_LOG(log, "Find Direct path.");

                                    RequestDirectPath(IsStopCellSearch());

                                    result = true;

                                } else {
                                    AILOG_LOG(log, "Wait for zone to be cleared.");

                                    result = false;
                                }

                            } else {
                                RetryMove();

                                result = true;
                            }

                        } else {
                            if (finish_on_arrival && transporter_unit_type == INVALID_ID) {
                                Finished(TASKMOVE_RESULT_SUCCESS);
                            }

                            result = false;
                        }

                    } else {
                        if (transporter_unit_type == INVALID_ID) {
                            RetryMove();
                        }

                        result = true;
                    }
                }

            } else {
                passenger->RemoveTasks();
                RemoveSelf();

                result = false;
            }

        } else {
            AILOG_LOG(log, "Not ready for orders.");

            result = false;
        }

    } else {
        result = false;
    }

    return result;
}

void TaskMove::RemoveSelf() {
    LeaveTransport();

    if (passenger) {
        passenger->RemoveTask(this);

        AILOG(log, "Move (RemoveSelf): Remove {} at [{},{}].",
              ResourceManager_GetUnit(passenger->GetUnitType()).GetId(), passenger->grid_x + 1, passenger->grid_y + 1);

        passenger = nullptr;
    }

    WithdrawZone();
    m_parent = nullptr;

    TaskManager.RemoveTask(*this);
}

void TaskMove::RemoveUnit(UnitInfo& unit) {
    if (passenger == &unit) {
        AILOG(log, "Move (RemoveUnit): Remove {} at [{},{}].", ResourceManager_GetUnit(unit.GetUnitType()).GetId(),
              unit.grid_x + 1, unit.grid_y + 1);

        Finished(TASKMOVE_RESULT_CANCELLED);
    }
}

void TaskMove::EventZoneCleared(Zone* zone_, bool status) {
    AILOG(log, "Move: Zone Cleared");

    if (zone == zone_) {
        zone = nullptr;
    }

    if (passenger) {
        if (!status && is_optional) {
            Finished(move_order_issued ? TASKMOVE_RESULT_SUCCESS : TASKMOVE_RESULT_BLOCKED);

        } else {
            Task_RemindMoveFinished(&*passenger, true);
        }
    }
}

void TaskMove::AttemptTransport() {
    if (!IsCarried(passenger->GetUnitType()) || (passenger->GetAiStateBits() & UnitInfo::AI_STATE_NO_RIDE)) {
        Finished(TASKMOVE_RESULT_BLOCKED);

    } else {
        if (GetFerryType(*passenger) == CLNTRANS) {
            const ThreatModel* const model = AiPlayer_Teams[m_team].GetThreatModel();

            if (!model || !model->IsInSight(Point(passenger->grid_x, passenger->grid_y))) {
                AttemptTransportType(CLNTRANS);

                return;
            }
        }

        if (Builder_IsBuildable(m_team, AIRTRANS) && FindUnit(&UnitsManager_MobileAirUnits, m_team, AIRTRANS)) {
            AttemptTransportType(AIRTRANS);

        } else {
            AttemptTransportType(SEATRANS);
        }
    }
}

void TaskMove::AttemptTransportType(ResourceID unit_type) {
    AILOG(log, "Attempt {}.", ResourceManager_GetUnit(unit_type).GetId());

    PathRequest* request =
        new (std::nothrow) TaskPathRequest(&*passenger, AccessModifier_NoModifiers, destination_waypoint);

    request->SetMinimumDistance(minimum_distance);
    request->SetCautionLevel(caution_level);
    request->CreateTransport(unit_type);

    SmartPointer<Task> find_path(new (std::nothrow)
                                     TaskFindPath(this, request, &PathResultCallback, &PathCancelCallback));

    TaskManager.AppendTask(*find_path);
}

void TaskMove::FindWaypointUsingTransport() {
    Point site = passenger_destination;
    const std::vector<Point> claimed_sites = GetClaimedSites(&*passenger);

    if (Access_IsAccessible(passenger->GetUnitType(), m_team, site.x, site.y, AccessModifier_SameClassBlocks) &&
        !Ai_IsDangerousLocation(&*passenger, site, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE) &&
        std::find(claimed_sites.begin(), claimed_sites.end(), site) == claimed_sites.end()) {
        destination_waypoint = passenger_destination;

        AILOG(log, "Drop off site for {} id {} is the transporter's cell [{},{}].",
              ResourceManager_GetUnit(passenger->GetUnitType()).GetId(), passenger->GetId(), site.x + 1, site.y + 1);

        return;
    }

    if (FindDropOffNear(passenger_destination, AccessModifier_EnemySameClassBlocks, claimed_sites, &site)) {
        passenger_destination = site;
        destination_waypoint = site;

        AILOG(log, "Drop off site for {} id {} is [{},{}].", ResourceManager_GetUnit(passenger->GetUnitType()).GetId(),
              passenger->GetId(), site.x + 1, site.y + 1);
    }
}

/* The nearest cell around a center, ring by ring and without the center itself, that the passenger can enter, that is
 * safe and that no other move of the team claims.
 */
bool TaskMove::FindDropOffNear(Point center, uint32_t flags, const std::vector<Point>& claimed_sites, Point* site) {
    bool keep_searching = true;
    Point position = center;
    Rect bounds;

    rect_init(&bounds, 0, 0, ResourceManager_MapSize.x, ResourceManager_MapSize.y);

    for (int32_t range_limit = 2; keep_searching; range_limit += 2) {
        --position.x;
        ++position.y;
        keep_searching = false;

        for (int32_t direction = 0; direction < 8; direction += 2) {
            for (int32_t range = 0; range < range_limit; ++range) {
                position += DIRECTION_OFFSETS[direction];

                if (Access_IsInsideBounds(&bounds, &position)) {
                    keep_searching = true;

                    if (Access_IsAccessible(passenger->GetUnitType(), m_team, position.x, position.y, flags) &&
                        !Ai_IsDangerousLocation(&*passenger, position, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE) &&
                        std::find(claimed_sites.begin(), claimed_sites.end(), position) == claimed_sites.end()) {
                        *site = position;

                        return true;
                    }
                }
            }
        }
    }

    return false;
}

bool TaskMove::IsLandingZoneOverdue() {
    if (landing_zone_site != passenger_destination) {
        landing_zone_site = passenger_destination;
        landing_zone_turn = GameManager_TurnCounter;
    }

    return GameManager_TurnCounter > landing_zone_turn + 1;
}

bool TaskMove::ChangeDropOff() {
    Point site;
    bool result;

    if (FindDropOffNear(passenger_destination, AccessModifier_SameClassBlocks, GetClaimedSites(&*passenger), &site)) {
        passenger_destination = site;

        result = true;

    } else {
        landing_zone_turn = GameManager_TurnCounter;

        result = false;
    }

    return result;
}

void TaskMove::Search(bool mode) {
    AILOG(log, "Move {}: find path.", ResourceManager_GetUnit(passenger->GetUnitType()).GetId());

    Point line_distance(destination_waypoint.x - passenger->grid_x, destination_waypoint.y - passenger->grid_y);

    if (line_distance.x * line_distance.x + line_distance.y * line_distance.y > minimum_distance) {
        TaskPathRequest* request =
            new (std::nothrow) TaskPathRequest(&*passenger, AccessModifier_EnemySameClassBlocks, destination_waypoint);
        int32_t distance;

        path_result = TASKMOVE_RESULT_SUCCESS;

        distance = Access_GetApproximateDistance(line_distance.x, line_distance.y) / 2;

        request->SetMinimumDistance(minimum_distance);

        if (distance >= passenger->GetBaseValues()->GetAttribute(ATTRIB_SPEED) && transporter_unit_type == INVALID_ID) {
            request->SetCautionLevel(CAUTION_LEVEL_AVOID_ALL_DAMAGE);

        } else {
            request->SetCautionLevel(caution_level);
        }

        if (mode) {
            request->EnableCachedPaths(transporter_unit_type == INVALID_ID &&
                                       !(passenger->GetAiStateBits() & UnitInfo::AI_STATE_NO_RIDE));
        }

        stop_cell_searches = 0;
        blocked_cells.clear();

        if (IsStopCellSearch()) {
            request->SetStopCellsOnly(true);
        }

        SmartPointer<Task> find_path(new (std::nothrow)
                                         TaskFindPath(this, request, &FullPathResultCallback, &PathCancelCallback));

        TaskManager.AppendTask(*find_path);

    } else {
        Finished(TASKMOVE_RESULT_ALREADY_IN_RANGE);
    }
}

void TaskMove::Finished(int32_t result) {
    LeaveTransport();

    if (passenger) {
        const char* result_codes[] = {"success", "already in range", "blocked", "cancelled"};

        AILOG(log, "Move {}: finished ({})", ResourceManager_GetUnit(passenger->GetUnitType()).GetId(),
              result_codes[result]);

        AILOG_LOG(log, "Move (Finished): Remove {} at [{},{}].",
                  ResourceManager_GetUnit(passenger->GetUnitType()).GetId(), passenger->grid_x + 1,
                  passenger->grid_y + 1);

        passenger->RemoveTask(this, false);

        if (m_parent) {
            result_callback(&*m_parent, &*passenger, result);
        }
    }

    passenger = nullptr;
    WithdrawZone();
    m_parent = nullptr;

    TaskManager.RemoveTask(*this);
}

/* A move that ends leaves the transport task it is a client of.
 */
void TaskMove::LeaveTransport() {
    if (passenger) {
        SmartList<Task> transports;

        for (auto it = passenger->delayed_tasks.Begin(), it_end = passenger->delayed_tasks.End(); it != it_end; ++it) {
            if ((*it).GetType() == TaskType_TaskTransport) {
                transports.PushBack(*it);
            }
        }

        for (auto it = transports.Begin(), it_end = transports.End(); it != it_end; ++it) {
            dynamic_cast<TaskTransport*>(it->Get())->WithdrawClient(this);
        }
    }
}

// the clear zone task stops clearing the squares of a zone that the move no longer waits for
void TaskMove::WithdrawZone() {
    if (zone) {
        AiPlayer_Teams[m_team].WithdrawZone(&*zone);

        zone = nullptr;
    }
}

void TaskMove::PathResultCallback(Task* task, PathRequest* path_request, Point destination_, GroundPath* path,
                                  uint8_t result) {
    SmartPointer<TaskMove> move(dynamic_cast<TaskMove*>(task));

    if (path) {
        move->transporter_unit_type = path_request->GetTransporter()->GetUnitType();
        move->path_result = result;

        move->TranscribeTransportPath(destination_, path);

    } else {
        if (path_request->GetTransporter()->GetUnitType() != AIRTRANS &&
            Builder_IsBuildable(move->GetTeam(), AIRTRANS) &&
            (FindUnit(&UnitsManager_MobileAirUnits, move->GetTeam(), AIRTRANS) ||
             FindUnit(&UnitsManager_StationaryUnits, move->GetTeam(), AIRPLT))) {
            move->AttemptTransportType(AIRTRANS);

        } else {
            move->Finished(TASKMOVE_RESULT_BLOCKED);
        }
    }
}

void TaskMove::FullPathResultCallback(Task* task, PathRequest* path_request, Point destination, GroundPath* path,
                                      uint8_t result) {
    AILOG(log, "Move full path result.");

    SmartPointer<TaskMove> move(dynamic_cast<TaskMove*>(task));

    if (path) {
        if (path_request->IsStopCellsOnly() && result == 0 && !path_request->GetTransporter()) {
            std::vector<Point> blocks;

            if (!move->AreStopsSafe(destination, path, path_request->GetCautionLevel(), &blocks)) {
                if (move->stop_cell_searches < 2 && !blocks.empty()) {
                    AILOG_LOG(log, "Search again around {} cells.", blocks.size());

                    ++move->stop_cell_searches;
                    move->blocked_cells.insert(move->blocked_cells.end(), blocks.begin(), blocks.end());
                    move->RequestFullPath(path_request->GetCautionLevel(), true);

                } else {
                    AILOG_LOG(log, "Search again around every dangerous cell.");

                    move->RequestFullPath(path_request->GetCautionLevel(), false);
                }

                return;
            }
        }

        move->path_result = result;

        if (path_request->GetTransporter()) {
            move->transporter_unit_type = path_request->GetTransporter()->GetUnitType();

        } else {
            move->transporter_unit_type = INVALID_ID;
        }

        move->transport_waypoint = move->destination_waypoint;
        move->passenger_destination = move->destination_waypoint;

        if (result == 0 && path_request->GetCautionLevel() == CAUTION_LEVEL_AVOID_ALL_DAMAGE) {
            if ((Access_GetApproximateDistance(move->passenger->grid_x - move->destination_waypoint.x,
                                               move->passenger->grid_y - move->destination_waypoint.y) /
                 2) > move->passenger->GetBaseValues()->GetAttribute(ATTRIB_SPEED)) {
                AiPlayer_Teams[move->m_team].AddTransportOrder(
                    new (std::nothrow) TransportOrder(&*move->passenger, move->transporter_unit_type, path));
            }
        }

        if (move->transporter_unit_type == INVALID_ID) {
            move->ProcessPath(destination, path);

        } else {
            move->TranscribeTransportPath(destination, path);
        }

    } else if (path_request->GetCautionLevel() != move->caution_level) {
        move->stop_cell_searches = 0;
        move->blocked_cells.clear();
        move->RequestFullPath(move->caution_level, move->IsStopCellSearch());

    } else {
        if (move->transporter_unit_type == INVALID_ID) {
            move->AttemptTransport();
        }
    }
}
void TaskMove::DirectPathResultCallback(Task* task, PathRequest* path_request, Point destination, GroundPath* path,
                                        uint8_t result) {
    SmartPointer<TaskMove> move = dynamic_cast<TaskMove*>(task);

    AILOG(log, "Direct path result.");

    if (move == dynamic_cast<TaskMove*>(move->passenger->GetTask())) {
        if (path && !move->IsDetourSafe(path_request, destination, path)) {
            AILOG_LOG(log, "Search the detour again around every dangerous cell.");

            move->RequestDirectPath(false);

        } else if (path) {
            if (move->caution_level > CAUTION_LEVEL_NONE && (move->passenger->flags & MOBILE_AIR_UNIT)) {
                AILOG_LOG(log, "Adjusting path.");

                AdjustRequest* request = new (std::nothrow)
                    AdjustRequest(&*move->passenger, AccessModifier_SameClassBlocks, move->passenger_waypoint, path);

                SmartPointer<Task> find_path(
                    new (std::nothrow) TaskFindPath(&*move, request, &ActualPathResultCallback, &PathCancelCallback));

                TaskManager.AppendTask(*find_path);

            } else {
                move->MoveUnit(path);
            }

        } else {
            AILOG_LOG(log, "Looking for alternate path.");

            move->RequestAlternatePath(move->IsStopCellSearch());
        }

    } else {
        AILOG_LOG(log, "Unit currently belongs to another task.");
    }
}

void TaskMove::BlockedPathResultCallback(Task* task, PathRequest* path_request, Point destination, GroundPath* path,
                                         uint8_t result) {
    SmartPointer<TaskMove> move = dynamic_cast<TaskMove*>(task);

    AILOG(log, "Blocked path result.");

    if (move == dynamic_cast<TaskMove*>(move->passenger->GetTask())) {
        if (path && !move->IsDetourSafe(path_request, destination, path)) {
            AILOG_LOG(log, "Search the detour again around every dangerous cell.");

            move->RequestAlternatePath(false);

        } else if (path) {
            SmartPointer<UnitInfo> unit;
            SmartObjectArray<PathStep> steps = path->GetSteps();
            bool flag = false;
            Point site;
            SmartPointer<Zone> local_zone = new (std::nothrow) Zone(&*move->passenger, &*move);
            uint32_t unit_flags;

            if (move->passenger->flags & MOBILE_AIR_UNIT) {
                unit_flags = MOBILE_AIR_UNIT;

            } else {
                unit_flags = MOBILE_SEA_UNIT | MOBILE_LAND_UNIT;
            }

            site.x = move->passenger->grid_x;
            site.y = move->passenger->grid_y;

            local_zone->Add(&site);

            for (uint32_t i = 0; i < steps.GetCount(); ++i) {
                site.x += steps[i]->x;
                site.y += steps[i]->y;

                local_zone->Add(&site);

                unit = Access_GetTeamUnit(site.x, site.y, move->m_team, unit_flags);

                if (unit) {
                    AILOG_LOG(log, "Blocked by {} at [{},{}].", ResourceManager_GetUnit(unit->GetUnitType()).GetId(),
                              site.x + 1, site.y + 1);

                    flag = true;

                    if (unit == move->passenger) {
                        AILOG_LOG(log, "Unit blocks itself!");

                        move->Finished(TASKMOVE_RESULT_BLOCKED);

                        return;
                    }
                }
            }

            if (flag) {
                move->WithdrawZone();
                move->zone = local_zone;
                move->zone->SetImportance(move->is_optional);

                AiPlayer_Teams[move->m_team].ClearZone(&*local_zone);

            } else {
                move->passenger_waypoint = site;
                move->MoveUnit(path);
            }

        } else {
            move->RetryMove();
        }

    } else {
        AILOG_LOG(log, "Unit currently belongs to another task.");
    }
}

void TaskMove::ActualPathResultCallback(Task* task, PathRequest* path_request, Point destination, GroundPath* path,
                                        uint8_t result) {
    SmartPointer<TaskMove> move = dynamic_cast<TaskMove*>(task);
    AdjustRequest* request = dynamic_cast<AdjustRequest*>(path_request);

    AILOG(log, "Actual path result.");

    if (move == dynamic_cast<TaskMove*>(move->passenger->GetTask())) {
        if (path) {
            SmartObjectArray<PathStep> adjusted_steps = request->GetPath()->GetSteps();
            SmartObjectArray<PathStep> steps = path->GetSteps();
            Point position(move->passenger->grid_x, move->passenger->grid_y);
            uint32_t count = adjusted_steps->GetCount();
            uint32_t step_index;

            SDL_assert(count > 0);

            if (steps->GetCount() < count) {
                count = steps->GetCount();
            }

            SDL_assert(count > 0);

            for (step_index = 0; step_index < count; ++step_index) {
                position.x += adjusted_steps[step_index]->x;
                position.y += adjusted_steps[step_index]->y;

                if (steps[step_index]->x != adjusted_steps[step_index]->x ||
                    steps[step_index]->y != adjusted_steps[step_index]->y) {
                    break;
                }
            }

            move->passenger_waypoint = position;

            if (step_index != count) {
                SmartPointer<GroundPath> ground_path = new (std::nothrow) GroundPath(position.x, position.y);

                for (uint32_t i = 0; i <= step_index; ++i) {
                    ground_path->AddStep(adjusted_steps[i]->x, adjusted_steps[i]->y);
                }

                move->MoveUnit(&*ground_path);

            } else {
                move->MoveUnit(path);
            }

        } else {
            AILOG_LOG(log, "Problem: actual path is null.");

            move->Finished(TASKMOVE_RESULT_BLOCKED);
        }

    } else {
        AILOG_LOG(log, "Unit currently belongs to another task.");
    }
}

void TaskMove::PathCancelCallback(Task* task, PathRequest* path_request) {
    dynamic_cast<TaskMove*>(task)->Finished(TASKMOVE_RESULT_CANCELLED);
}

void TaskMove::ProcessPath(Point site, GroundPath* path) {
    SmartObjectArray<PathStep> steps = path->GetSteps();
    Point line_distance;
    int32_t distance_minimum = minimum_distance;

    if (transporter_unit_type != INVALID_ID) {
        distance_minimum = 0;
    }

    move_order_issued = false;

    for (uint32_t i = 0; i < steps.GetCount(); ++i) {
        site.x += steps[i]->x;
        site.y += steps[i]->y;

        planned_path.Append(&site);

        line_distance.x = transport_waypoint.x - site.x;
        line_distance.y = transport_waypoint.y - site.y;

        if (line_distance.x * line_distance.x + line_distance.y * line_distance.y <= distance_minimum) {
            break;
        }
    }

    if (planned_path.GetCount() > 0) {
        Task_RemindMoveFinished(&*passenger, true);

    } else if (transporter_unit_type == INVALID_ID) {
        AILOG(log, "Result had no steps.");

        Finished(TASKMOVE_RESULT_BLOCKED);

    } else {
        Task_RemindMoveFinished(&*passenger);
    }
}

void TaskMove::RetryMove() {
    if (move_order_issued) {
        Finished(TASKMOVE_RESULT_SUCCESS);

    } else if (path_result) {
        AILOG(log, "Re-trying move without precalculated paths.");

        planned_path.Clear();
        transport_waypoint = destination_waypoint;
        transporter_unit_type = INVALID_ID;

        Search(false);

    } else {
        Finished(TASKMOVE_RESULT_BLOCKED);
    }
}

/* At its destination the move ends as a success, short of it the passenger searches the rest of its way. A dumped
 * passenger is blocked. As rides cost no movement points, one that failed or gained no ground is the passenger's last
 * in the turn, whatever it is ordered to do next.
 */
void TaskMove::ContinueFromDropOff() {
    const Point position(passenger->grid_x, passenger->grid_y);
    const int32_t distance = Access_GetSquaredDistance(position, destination_waypoint);

    AILOG(log, "Set down at [{},{}], destination [{},{}].", position.x + 1, position.y + 1, destination_waypoint.x + 1,
          destination_waypoint.y + 1);

    is_set_down = false;

    if (destination_waypoint.x < 0 || distance <= minimum_distance) {
        Finished(TASKMOVE_RESULT_SUCCESS);

    } else {
        if (is_dumped || distance >= ride_distance) {
            passenger->ChangeAiStateBits(UnitInfo::AI_STATE_NO_RIDE, true);
        }

        if (is_dumped) {
            Finished(TASKMOVE_RESULT_BLOCKED);

        } else {
            passenger_waypoint = destination_waypoint;
            transport_waypoint = destination_waypoint;
            passenger_destination = destination_waypoint;

            Search(true);
        }
    }
}

void TaskMove::TranscribeTransportPath(Point site, GroundPath* path) {
    Point position = site;
    SmartObjectArray<PathStep> steps = path->GetSteps();
    int32_t block_count = 0;
    bool flag1 = false;
    bool needs_transport = false;
    bool has_drop_off = false;
    std::vector<Point> cells;
    std::vector<bool> carried;

    AILOG(log, "Transcribe transport path.");

    for (uint32_t i = 0; i < steps.GetCount(); ++i) {
        position.x += steps[i]->x;
        position.y += steps[i]->y;

        cells.push_back(position);
        carried.push_back(
            !Access_IsAccessible(passenger->GetUnitType(), m_team, position.x, position.y, AccessModifier_NoModifiers));
    }

    CarryDangerousStretches(site, cells, carried);

    position = site;

    /* the drop-off is the first cell after the last stretch the passenger cannot enter or walk across, as long as the
     * transporter can also cross the cells between the stretches
     */
    for (uint32_t i = 0; i < steps.GetCount(); ++i) {
        position.x += steps[i]->x;
        position.y += steps[i]->y;

        if (!carried[i]) {
            if (flag1) {
                passenger_destination = position;
                flag1 = false;
                has_drop_off = true;
            }

            if (has_drop_off && !Access_IsAccessible(transporter_unit_type, m_team, position.x, position.y,
                                                     AccessModifier_NoModifiers)) {
                break;
            }

        } else {
            if (!needs_transport) {
                transport_waypoint.x = position.x - steps[i]->x;
                transport_waypoint.y = position.y - steps[i]->y;

                needs_transport = true;
            }

            flag1 = true;
            ++block_count;
        }
    }

    if (needs_transport) {
        if (!has_drop_off) {
            AILOG_LOG(log, "No landing spot.");

            if (path_result) {
                Search(false);

            } else {
                Finished(TASKMOVE_RESULT_BLOCKED);
            }

        } else {
#if !defined(NDEBUG)
            if (AiLog_IsEnabled()) {
                Point cell = site;
                int32_t blocked_after_drop_off = 0;
                bool is_past_drop_off = false;

                for (uint32_t i = 0; i < steps.GetCount(); ++i) {
                    cell.x += steps[i]->x;
                    cell.y += steps[i]->y;

                    if (is_past_drop_off && !Access_IsAccessible(passenger->GetUnitType(), m_team, cell.x, cell.y,
                                                                 AccessModifier_NoModifiers)) {
                        ++blocked_after_drop_off;
                    }

                    if (cell == passenger_destination) {
                        is_past_drop_off = true;
                    }
                }

                AILOG_LOG(log,
                          "Drop off site for {} id {} is [{},{}], boarding at [{},{}], destination [{},{}], {} cells "
                          "after the drop off it cannot enter.",
                          ResourceManager_GetUnit(passenger->GetUnitType()).GetId(), passenger->GetId(),
                          passenger_destination.x + 1, passenger_destination.y + 1, transport_waypoint.x + 1,
                          transport_waypoint.y + 1, cell.x + 1, cell.y + 1, blocked_after_drop_off);
            }
#endif /* !defined(NDEBUG) */

            if (!path_result) {
                AiPlayer_Teams[m_team].AddTransportOrder(new (std::nothrow)
                                                             TransportOrder(&*passenger, transporter_unit_type, path));
            }

            if (transporter_unit_type == SEATRANS && !FindUnit(&UnitsManager_MobileLandSeaUnits, m_team, SEATRANS)) {
                if (!FindUnit(&UnitsManager_StationaryUnits, m_team, SHIPYARD)) {
                    block_count -= 20;
                }

                if (block_count < 10) {
                    TaskManageBuildings* manager =
                        dynamic_cast<TaskManageBuildings*>(AiPlayer_Teams[m_team].FindManager(site));

                    position = site;

                    for (uint32_t i = 0; i < steps.GetCount(); ++i) {
                        position.x += steps[i]->x;
                        position.y += steps[i]->y;

                        if (!Access_IsAccessible(passenger->GetUnitType(), m_team, position.x, position.y,
                                                 AccessModifier_NoModifiers) &&
                            Access_IsAccessible(BRIDGE, m_team, position.x, position.y, AccessModifier_NoModifiers)) {
                            manager->BuildBridge(position, this);
                        }
                    }
                }
            }

            FindTransport(transporter_unit_type);

            if (site == transport_waypoint) {
                Execute(*passenger);

            } else {
                ProcessPath(site, path);
            }
        }

    } else {
        AILOG_LOG(log, "Transport not needed?!");

        ProcessPath(site, path);
    }
}

bool TaskMove::CheckAirPath() {
    bool result;

    AILOG(log, "Check air path.");

    if (caution_level == CAUTION_LEVEL_NONE) {
        result = true;

    } else {
        int16_t** damage_potential_map = AiPlayer_Teams[m_team].GetDamagePotentialMap(&*passenger, caution_level);

        if (damage_potential_map) {
            int32_t line_distance_x = passenger_waypoint.x - passenger->grid_x;
            int32_t line_distance_y = passenger_waypoint.y - passenger->grid_y;
            Point site;
            int32_t distance = line_distance_x * line_distance_x + line_distance_y * line_distance_y;
            int32_t range_limit = std::sqrt(distance) * 4.0 + 0.5;
            int32_t unit_hits = passenger->hits;

            if (caution_level == CAUTION_LEVEL_AVOID_ALL_DAMAGE) {
                unit_hits = 1;
            }

            if (range_limit) {
                line_distance_x = (line_distance_x << 22) / range_limit;
                line_distance_y = (line_distance_y << 22) / range_limit;

                for (int32_t i = 0; i < range_limit; ++i) {
                    site.x = (((i * line_distance_x) >> 16) + passenger->x) >> 6;
                    site.y = (((i * line_distance_y) >> 16) + passenger->y) >> 6;

                    if (damage_potential_map[site.x][site.y] >= unit_hits) {
                        AILOG_LOG(log, "[{},{}] is too dangerous", site.x + 1, site.y + 1);

                        return false;
                    }
                }

                result = true;

            } else {
                result = true;
            }

        } else {
            result = true;
        }
    }

    return result;
}

void TaskMove::MoveAirUnit() {
    if (passenger->IsReadyForOrders(this)) {
        AILOG(log, "Move air unit.");

        if (GameManager_IsActiveTurn(m_team)) {
            SmartPointer<UnitInfo> unit;
            bool flag = false;
            int32_t step_index;

            for (step_index = planned_path.GetCount() - 1; step_index >= 0; --step_index) {
                if (passenger_waypoint == *planned_path[step_index]) {
                    break;
                }
            }

            for (; step_index >= 0;) {
                passenger_waypoint = *planned_path[step_index];

                --step_index;

                if (CheckAirPath()) {
                    flag = true;

                    const auto units = Hash_MapHash[passenger_waypoint];

                    if (units) {
                        // the end node must be cached in case Hash_MapHash.Remove() deletes the list
                        for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
                            if ((*it).flags & MOBILE_AIR_UNIT) {
                                AILOG_LOG(log,
                                          "Blocked by {} id {} at [{},{}], order {}/{}, speed {}, destination [{},{}], "
                                          "task '{}'",
                                          ResourceManager_GetUnit((*it).GetUnitType()).GetId(), (*it).GetId(),
                                          (*it).grid_x + 1, (*it).grid_y + 1, OrderLog_GetOrderName((*it).GetOrder()),
                                          OrderLog_GetStateName((*it).GetOrderState()), (*it).speed,
                                          (*it).move_to_grid_x + 1, (*it).move_to_grid_y + 1,
                                          (*it).GetTask() ? (*it).GetTask()->WriteStatusLog() : std::string("none"));

                                if ((*it).GetOrder() == ORDER_MOVE &&
                                    (*it).GetOrderState() != ORDER_STATE_EXECUTING_ORDER) {
                                    AILOG_LOG(log, "Blocker is moving.");

                                    // the blocker moves with the next round of unit orders, so check again then
                                    RemindTurnEndDeferred();

                                    return;

                                } else if ((*it).team == m_team && (*it).speed >= 2) {
                                    AILOG_LOG(log, "Attempting to displace blocker.");

                                    if (!zone) {
                                        zone = new (std::nothrow) Zone(&*passenger, this);

                                        zone->Add(&passenger_waypoint);
                                        zone->SetImportance(is_optional);

                                        AiPlayer_Teams[m_team].ClearZone(&*zone);
                                    }

                                    return;

                                } else {
                                    AILOG_LOG(log, "Can't move blocker.");

                                    if (step_index >= 0) {
                                        flag = false;

                                        break;

                                    } else {
                                        return;
                                    }
                                }
                            }
                        }
                    }

                    for (auto it = UnitsManager_MobileAirUnits.Begin(), it_end = UnitsManager_MobileAirUnits.End();
                         it != it_end; ++it) {
                        if ((*it).GetOrder() == ORDER_MOVE && (*it).GetOrderState() != ORDER_STATE_EXECUTING_ORDER &&
                            (*it).team == m_team && (*it).move_to_grid_x == passenger_waypoint.x &&
                            (*it).move_to_grid_y == passenger_waypoint.y) {
                            AILOG_LOG(log, "[{},{}] is a destination for {} id {} at [{},{}].",
                                      passenger_waypoint.x + 1, passenger_waypoint.y + 1,
                                      ResourceManager_GetUnit((*it).GetUnitType()).GetId(), (*it).GetId(),
                                      (*it).grid_x + 1, (*it).grid_y + 1);

                            if (step_index >= 0) {
                                flag = false;

                                break;

                            } else {
                                return;
                            }
                        }
                    }

                    if (flag) {
                        break;
                    }
                }
            }

            AILOG_LOG(log, "Air move issued to [{},{}].", passenger_waypoint.x + 1, passenger_waypoint.y + 1);

            move_order_issued = true;

            passenger->ChangeAiStateBits(UnitInfo::AI_STATE_NO_RETREAT, false);

            UnitsManager_SetNewOrder(&*passenger, ORDER_REQUEST_COMMAND, ORDER_MOVE, ORDER_STATE_INIT,
                                     {.move_to = passenger_waypoint});
        }
    }
}

bool TaskMove::IsPathClear() {
    bool result;

    AILOG(log, "Check if path is clear.");

    if (Access_GetSquaredDistance(&*passenger, *planned_path[0]) > 2) {
        AILOG_LOG(log, "[{},{}] is too far away.", planned_path[0]->x + 1, planned_path[0]->y + 1);

        result = false;

    } else {
        uint32_t step_index;

        for (step_index = 0; step_index < planned_path.GetCount(); ++step_index) {
            if (Access_IsAccessible(passenger->GetUnitType(), m_team, planned_path[step_index]->x,
                                    planned_path[step_index]->y, AccessModifier_SameClassBlocks)) {
                if (passenger_waypoint == *planned_path[step_index]) {
                    break;
                }

            } else {
                AILOG_LOG(log, "Can't enter [{},{}]", planned_path[step_index]->x + 1, planned_path[step_index]->y + 1);

                result = false;

                return result;
            }
        }

        if (planned_path.GetCount() != step_index) {
            SmartPointer<GroundPath> path = new (std::nothrow) GroundPath(passenger_waypoint.x, passenger_waypoint.y);

            if (passenger->grid_x != planned_path[0]->x || passenger->grid_y != planned_path[0]->y) {
                path->AddStep(planned_path[0]->x - passenger->grid_x, planned_path[0]->y - passenger->grid_y);
            }

            for (uint32_t i = 1; i <= step_index; ++i) {
                path->AddStep(planned_path[i]->x - planned_path[i - 1]->x, planned_path[i]->y - planned_path[i - 1]->y);
            }

            passenger_destination = destination_waypoint;

            SDL_assert(path->GetSteps()->GetCount() > 0);

            MoveUnit(&*path);

            result = true;

        } else {
            AILOG_LOG(log, "Waypoint isn't on path!");

            result = false;
        }
    }

    return result;
}

void TaskMove::FindCurrentLocation() {
    AILOG(log, "Find current location.");

    if (planned_path.GetCount()) {
        Point position(passenger->grid_x, passenger->grid_y);
        Point path_step;
        int16_t** damage_potential_map = nullptr;
        int32_t distance;
        int32_t minimum_distance;
        uint32_t step_index;
        uint32_t minimum_distance_step_index = 0;
        int32_t unit_hits;

        minimum_distance = Access_GetApproximateDistance(position, *planned_path[0]) / 2;

        if (caution_level > CAUTION_LEVEL_NONE) {
            damage_potential_map = AiPlayer_Teams[m_team].GetDamagePotentialMap(&*passenger, caution_level);
        }

        unit_hits = passenger->hits;

        if (caution_level == CAUTION_LEVEL_AVOID_ALL_DAMAGE) {
            unit_hits = 1;
        }

        for (step_index = 1; step_index < planned_path.GetCount(); ++step_index) {
            path_step = *planned_path[step_index];

            if (damage_potential_map && (passenger->flags & MOBILE_AIR_UNIT) &&
                damage_potential_map[path_step.x][path_step.y] >= unit_hits) {
                planned_path.Clear();
                transporter_unit_type = INVALID_ID;

                return;
            }

            distance = Access_GetApproximateDistance(position, path_step) / 2;

            if (distance <= minimum_distance) {
                minimum_distance = distance;
                minimum_distance_step_index = step_index;
            }
        }

        if (minimum_distance == 0) {
            AILOG_LOG(log, "Removing [{},{}]", planned_path[minimum_distance_step_index]->x + 1,
                      planned_path[minimum_distance_step_index]->y + 1);

            planned_path.Remove(minimum_distance_step_index);
        }

        for (uint32_t i = 0; i < minimum_distance_step_index; ++i) {
            AILOG_LOG(log, "Removing [{},{}]", planned_path[0]->x + 1, planned_path[0]->y + 1);

            planned_path.Remove(0);
        }

        if (damage_potential_map && !(passenger->flags & MOBILE_AIR_UNIT) &&
            !IsWalkSafe(position, GetPlannedCells(), passenger->speed, passenger->move_fraction, damage_potential_map,
                        unit_hits)) {
            AILOG_LOG(log, "No safe stops on the path.");

            planned_path.Clear();
            transporter_unit_type = INVALID_ID;
        }
    }
}

int32_t TaskMove::FindWaypoint() {
    int32_t result;
    int32_t unit_speed = 0;
    int32_t step_cost = 0;
    int32_t unit_hits;
    int16_t** walk_damage_map;

    AILOG(log, "Find waypoint.");

    SDL_assert(planned_path.GetCount() != 0);

    walk_damage_map = GetWalkDamageMap(&unit_hits);

    if (walk_damage_map) {
        return FindWalkWaypoint(walk_damage_map, unit_hits);
    }

    unit_speed = passenger->speed * 4;

    passenger_waypoint.x = passenger->grid_x;
    passenger_waypoint.y = passenger->grid_y;

    for (uint32_t i = 0; i < planned_path.GetCount() && unit_speed > 0; ++i) {
        step_cost = Access_IsAccessible(passenger->GetUnitType(), m_team, planned_path[i]->x, planned_path[i]->y,
                                        AccessModifier_EnemySameClassBlocks);

        if (planned_path[i]->x != passenger_waypoint.x && planned_path[i]->y != passenger_waypoint.y) {
            step_cost = (step_cost * 3) / 2;
        }

        unit_speed -= step_cost;

        passenger_waypoint = *planned_path[i];
    }

    if (step_cost) {
        int16_t** damage_potential_map = nullptr;

        if (caution_level > CAUTION_LEVEL_NONE) {
            damage_potential_map = AiPlayer_Teams[m_team].GetDamagePotentialMap(&*passenger, caution_level);
        }

        if (damage_potential_map && damage_potential_map[passenger_waypoint.x][passenger_waypoint.y] >= unit_hits) {
            AILOG_LOG(log, "[{},{}] is too dangerous.", passenger_waypoint.x + 1, passenger_waypoint.y + 1);

            result = TASKMOVE_WAYPOINT_NONE;

        } else {
            AILOG_LOG(log, "Found [{},{}].", passenger_waypoint.x + 1, passenger_waypoint.y + 1);

            passenger->move_to_grid_x = passenger_waypoint.x;
            passenger->move_to_grid_y = passenger_waypoint.y;

            result = TASKMOVE_WAYPOINT_FOUND;
        }

    } else {
        AILOG_LOG(log, "Can't enter [{},{}].", passenger_waypoint.x + 1, passenger_waypoint.y + 1);

        result = TASKMOVE_WAYPOINT_NONE;
    }

    return result;
}

/* The waypoint of the walk in this turn, which ends on the farthest safe cell in reach.
 */
int32_t TaskMove::FindWalkWaypoint(int16_t** damage_potential_map, int32_t unit_hits) {
    const std::vector<Point> cells = GetPlannedCells();
    const Point position(passenger->grid_x, passenger->grid_y);
    const uint32_t stop = FindTurnStop(position, cells, damage_potential_map, unit_hits);
    int32_t result;

    if (stop == 0) {
        AILOG(log, "Wait at [{},{}] for a full turn, [{},{}] is too dangerous.", position.x + 1, position.y + 1,
              cells[0].x + 1, cells[0].y + 1);

        result = TASKMOVE_WAYPOINT_WAIT;

    } else {
        passenger_waypoint = cells[stop - 1];

        if (Access_IsAccessible(passenger->GetUnitType(), m_team, passenger_waypoint.x, passenger_waypoint.y,
                                AccessModifier_EnemySameClassBlocks)) {
            AILOG(log, "Found [{},{}].", passenger_waypoint.x + 1, passenger_waypoint.y + 1);

            passenger->move_to_grid_x = passenger_waypoint.x;
            passenger->move_to_grid_y = passenger_waypoint.y;

            result = TASKMOVE_WAYPOINT_FOUND;

        } else {
            AILOG(log, "Can't enter [{},{}].", passenger_waypoint.x + 1, passenger_waypoint.y + 1);

            result = TASKMOVE_WAYPOINT_NONE;
        }
    }

    return result;
}

std::vector<Point> TaskMove::GetPlannedCells() const {
    std::vector<Point> cells;

    for (uint32_t i = 0; i < planned_path.GetCount(); ++i) {
        cells.push_back(*planned_path[i]);
    }

    return cells;
}

int16_t** TaskMove::GetWalkDamageMap(int32_t* unit_hits) {
    int16_t** result;

    *unit_hits = (caution_level == CAUTION_LEVEL_AVOID_ALL_DAMAGE) ? 1 : passenger->hits;

    if (caution_level > CAUTION_LEVEL_NONE && !(passenger->flags & MOBILE_AIR_UNIT)) {
        result = AiPlayer_Teams[m_team].GetDamagePotentialMap(&*passenger, caution_level);

    } else {
        result = nullptr;
    }

    return result;
}

uint32_t TaskMove::FindStop(Point start, const std::vector<Point>& cells, uint32_t begin, int32_t speed,
                            int32_t move_fraction, int16_t** damage_potential_map, int32_t unit_hits, bool* has_speed) {
    Point position = start;
    uint32_t stop = begin;

    *has_speed = speed > 0;

    for (uint32_t i = begin; i < cells.size(); ++i) {
        int32_t step_cost = Access_IsAccessible(passenger->GetUnitType(), m_team, cells[i].x, cells[i].y,
                                                AccessModifier_EnemySameClassBlocks);

        if (cells[i].x != position.x && cells[i].y != position.y) {
            step_cost = (step_cost * 3) / 2;
        }

        if (!TaskMove_PayStep(step_cost, &speed, &move_fraction) ||
            !AiPlayer_Teams[m_team].IsPassable(damage_potential_map, unit_hits, cells[i])) {
            break;
        }

        if (damage_potential_map[cells[i].x][cells[i].y] < unit_hits) {
            stop = i + 1;
            *has_speed = speed > 0;
        }

        position = cells[i];
    }

    return stop;
}

uint32_t TaskMove::FindTurnStop(Point start, const std::vector<Point>& cells, int16_t** damage_potential_map,
                                int32_t unit_hits) {
    bool has_speed;
    uint32_t stop = FindStop(start, cells, 0, passenger->speed, passenger->move_fraction, damage_potential_map,
                             unit_hits, &has_speed);

    if (stop < cells.size() && has_speed && damage_potential_map[cells[stop].x][cells[stop].y] < unit_hits) {
        ++stop;
    }

    return stop;
}

GroundPath* TaskMove::CutAtTurnStop(GroundPath* path) {
    int32_t unit_hits;
    int16_t** damage_potential_map = GetWalkDamageMap(&unit_hits);
    GroundPath* result = path;

    if (damage_potential_map) {
        SmartObjectArray<PathStep> steps = path->GetSteps();
        const Point position(passenger->grid_x, passenger->grid_y);
        std::vector<Point> cells;
        Point site = position;
        bool is_dangerous = false;

        for (uint32_t i = 0; i < steps.GetCount(); ++i) {
            site.x += steps[i]->x;
            site.y += steps[i]->y;

            cells.push_back(site);

            if (damage_potential_map[site.x][site.y] >= unit_hits) {
                is_dangerous = true;
            }
        }

        if (is_dangerous) {
            const uint32_t stop = FindTurnStop(position, cells, damage_potential_map, unit_hits);

            if (stop == 0) {
                AILOG(log, "Wait at [{},{}] for a full turn, [{},{}] is too dangerous.", position.x + 1,
                      position.y + 1, cells[0].x + 1, cells[0].y + 1);

                result = nullptr;

            } else if (stop < cells.size()) {
                AILOG(log, "Walk this turn to [{},{}].", cells[stop - 1].x + 1, cells[stop - 1].y + 1);

                result = new (std::nothrow) GroundPath(cells[stop - 1].x, cells[stop - 1].y);

                for (uint32_t i = 0; i < stop; ++i) {
                    result->AddStep(steps[i]->x, steps[i]->y);
                }

                passenger_waypoint = cells[stop - 1];
            }
        }
    }

    return result;
}

uint32_t TaskMove::PlanWalk(Point start, const std::vector<Point>& cells, int32_t speed, int32_t move_fraction,
                            int16_t** damage_potential_map, int32_t unit_hits, std::vector<uint32_t>* stops) {
    const int32_t full_speed = passenger->GetBaseValues()->GetAttribute(ATTRIB_SPEED);
    bool may_wait = speed < full_speed && damage_potential_map[start.x][start.y] < unit_hits;
    uint32_t stop = 0;
    bool has_speed;
    bool is_dangerous = false;

    for (uint32_t i = 0; i < cells.size() && !is_dangerous; ++i) {
        is_dangerous = damage_potential_map[cells[i].x][cells[i].y] >= unit_hits;
    }

    if (!is_dangerous) {
        return cells.size();
    }

    while (stop < cells.size()) {
        const uint32_t next_stop = FindStop(stop > 0 ? cells[stop - 1] : start, cells, stop, speed, move_fraction,
                                            damage_potential_map, unit_hits, &has_speed);

        if (next_stop == stop && !may_wait) {
            return stop;
        }

        stop = next_stop;
        speed = full_speed;
        move_fraction = 0;
        may_wait = false;

        if (stops) {
            stops->push_back(stop);
        }
    }

    return stop;
}

bool TaskMove::IsWalkSafe(Point start, const std::vector<Point>& cells, int32_t speed, int32_t move_fraction,
                          int16_t** damage_potential_map, int32_t unit_hits) {
    return PlanWalk(start, cells, speed, move_fraction, damage_potential_map, unit_hits, nullptr) == cells.size();
}

bool TaskMove::AreStopsSafe(Point site, GroundPath* path, int32_t caution, std::vector<Point>* blocks) {
    SmartObjectArray<PathStep> steps = path->GetSteps();
    int16_t** damage_potential_map = AiPlayer_Teams[m_team].GetDamagePotentialMap(&*passenger, caution);
    const int32_t unit_hits = (caution == CAUTION_LEVEL_AVOID_ALL_DAMAGE) ? 1 : passenger->hits;
    std::vector<Point> cells;
    std::vector<uint32_t> stops;
    Point position = site;
    uint32_t walked;

    for (uint32_t i = 0; i < steps.GetCount(); ++i) {
        position.x += steps[i]->x;
        position.y += steps[i]->y;

        cells.push_back(position);

        if (Access_GetSquaredDistance(position, destination_waypoint) <= minimum_distance) {
            break;
        }
    }

    if (!damage_potential_map || cells.empty()) {
        return true;
    }

    walked = PlanWalk(site, cells, passenger->speed, passenger->move_fraction, damage_potential_map, unit_hits, &stops);

    if (walked < cells.size()) {
        for (uint32_t i = walked; i < cells.size() && damage_potential_map[cells[i].x][cells[i].y] >= unit_hits; ++i) {
            blocks->push_back(cells[i]);
        }

        AILOG(log, "Move: no safe stop after [{},{}].", cells[walked].x + 1, cells[walked].y + 1);

        return false;
    }

    if (!stops.empty()) {
        const int32_t reveal = AiPlayer_Teams[m_team].FindRevealCell(&*passenger, cells);

        if (reveal >= 0) {
            int16_t** reaction_map =
                AiPlayer_Teams[m_team].GetDamagePotentialMap(&*passenger, CAUTION_LEVEL_AVOID_REACTION_FIRE);
            uint32_t turn_end = cells.size();

            for (uint32_t stop : stops) {
                if (stop > static_cast<uint32_t>(reveal)) {
                    turn_end = stop;

                    break;
                }
            }

            if (reaction_map) {
                for (uint32_t i = reveal; i < turn_end; ++i) {
                    if (reaction_map[cells[i].x][cells[i].y] < passenger->hits) {
                        return true;
                    }
                }

                for (uint32_t i = reveal; i < turn_end; ++i) {
                    blocks->push_back(cells[i]);
                }

                AILOG(log, "Move: the halt on enemy sight at [{},{}] has no safe cell.", cells[reveal].x + 1,
                      cells[reveal].y + 1);

                return false;
            }
        }
    }

    return true;
}

bool TaskMove::IsStopCellSearch() const {
    return caution_level > CAUTION_LEVEL_NONE && !(passenger->flags & MOBILE_AIR_UNIT);
}

void TaskMove::RequestFullPath(int32_t caution, bool stop_cells_only) {
    PathRequest* request =
        new (std::nothrow) TaskPathRequest(&*passenger, AccessModifier_EnemySameClassBlocks, destination_waypoint);

    request->SetMinimumDistance(minimum_distance);
    request->SetCautionLevel(caution);

    if (stop_cells_only) {
        request->SetStopCellsOnly(true);
        request->SetBlockedCells(blocked_cells);
    }

    SmartPointer<Task> find_path(new (std::nothrow)
                                     TaskFindPath(this, request, &FullPathResultCallback, &PathCancelCallback));

    TaskManager.AppendTask(*find_path);
}

void TaskMove::RequestDirectPath(bool stop_cells_only) {
    PathRequest* request =
        new (std::nothrow) TaskPathRequest(&*passenger, AccessModifier_SameClassBlocks, passenger_waypoint);

    request->SetMaxCost(passenger->GetBaseValues()->GetAttribute(ATTRIB_SPEED) * 4);
    request->SetCautionLevel(caution_level);
    request->SetOptimizeFlag(caution_level > CAUTION_LEVEL_NONE);

    if (stop_cells_only) {
        request->SetStopCellsOnly(true);
    }

    SmartPointer<Task> find_path(new (std::nothrow)
                                     TaskFindPath(this, request, &DirectPathResultCallback, &PathCancelCallback));

    TaskManager.AppendTask(*find_path);
}

void TaskMove::RequestAlternatePath(bool stop_cells_only) {
    PathRequest* request =
        new (std::nothrow) TaskPathRequest(&*passenger, AccessModifier_EnemySameClassBlocks, passenger_waypoint);

    request->SetMaxCost(passenger->GetBaseValues()->GetAttribute(ATTRIB_SPEED) * 4);
    request->SetCautionLevel(caution_level);

    if (stop_cells_only) {
        request->SetStopCellsOnly(true);
    }

    SmartPointer<Task> find_path(new (std::nothrow)
                                     TaskFindPath(this, request, &BlockedPathResultCallback, &PathCancelCallback));

    TaskManager.AppendTask(*find_path);
}

bool TaskMove::IsDetourSafe(PathRequest* request, Point site, GroundPath* path) {
    std::vector<Point> blocks;

    return !request->IsStopCellsOnly() || AreStopsSafe(site, path, request->GetCautionLevel(), &blocks);
}

void TaskMove::CarryDangerousStretches(Point site, const std::vector<Point>& cells, std::vector<bool>& carried) {
    int32_t unit_hits;
    int16_t** damage_potential_map = GetWalkDamageMap(&unit_hits);

    if (damage_potential_map) {
        const int32_t full_speed = passenger->GetBaseValues()->GetAttribute(ATTRIB_SPEED);
        uint32_t begin = 0;

        while (begin < cells.size()) {
            if (carried[begin] || damage_potential_map[cells[begin].x][cells[begin].y] < unit_hits) {
                ++begin;

            } else {
                uint32_t end = begin;
                bool is_carriable = true;

                for (; end < cells.size() && !carried[end] &&
                       damage_potential_map[cells[end].x][cells[end].y] >= unit_hits;
                     ++end) {
                    if (!Access_IsAccessible(transporter_unit_type, m_team, cells[end].x, cells[end].y,
                                             AccessModifier_NoModifiers)) {
                        is_carriable = false;
                    }
                }

                if (end < cells.size() && is_carriable) {
                    bool is_walkable = false;

                    if (!carried[end] && (begin == 0 || !carried[begin - 1])) {
                        const std::vector<Point> crossing(cells.begin() + begin, cells.begin() + end + 1);

                        is_walkable = IsWalkSafe(begin > 0 ? cells[begin - 1] : site, crossing, full_speed, 0,
                                                 damage_potential_map, unit_hits);
                    }

                    if (!is_walkable) {
                        AILOG(log, "[{},{}] to [{},{}] is too dangerous to walk across.", cells[begin].x + 1,
                              cells[begin].y + 1, cells[end - 1].x + 1, cells[end - 1].y + 1);

                        for (uint32_t i = begin; i < end; ++i) {
                            carried[i] = true;
                        }
                    }
                }

                begin = end;
            }
        }
    }
}

void TaskMove::MoveUnit(GroundPath* path) {
    if (passenger->IsReadyForOrders(this) && path && GameManager_IsActiveTurn(m_team)) {
        SmartPointer<GroundPath> turn_path(CutAtTurnStop(path));

        if (!turn_path) {
            return;
        }

        path = &*turn_path;

        SmartPointer<GroundPath> reserve_path(CutAtSideStepReserve(path));

        if (!reserve_path) {
            return;
        }

        path = &*reserve_path;

        AILOG(log, "Moving unit to [{},{}].", passenger_waypoint.x + 1, passenger_waypoint.y + 1);

        if (caution_level > CAUTION_LEVEL_NONE && Task_ShouldReserveShot(&*passenger, passenger_waypoint)) {
            int32_t unit_shots = passenger->GetBaseValues()->GetAttribute(ATTRIB_ROUNDS);
            int32_t unit_speed = passenger->GetBaseValues()->GetAttribute(ATTRIB_SPEED);
            int32_t speed = ((unit_speed + unit_shots - 1) / unit_shots);
            int32_t velocity = (passenger->speed - speed) * 4;
            Point position(passenger->grid_x, passenger->grid_y);
            Point site;
            int32_t step_cost = 0;
            SmartObjectArray<PathStep> steps = path->GetSteps();
            uint32_t step_index;
            int32_t unit_hits;
            int16_t** damage_potential_map = GetWalkDamageMap(&unit_hits);
            Point safe_position = position;
            uint32_t safe_step_count = 0;

            for (step_index = 0; step_index < steps.GetCount(); ++step_index) {
                site.x = position.x + steps[step_index]->x;
                site.y = position.y + steps[step_index]->y;

                step_cost = Access_IsAccessible(passenger->GetUnitType(), m_team, site.x, site.y,
                                                AccessModifier_SameClassBlocks);

                if (site.x != position.x && site.y != position.y) {
                    step_cost = (step_cost * 3) / 2;
                }

                velocity -= step_cost;

                if (step_cost == 0 || velocity < 0) {
                    break;
                }

                position = site;

                if (damage_potential_map && damage_potential_map[position.x][position.y] < unit_hits) {
                    safe_position = position;
                    safe_step_count = step_index + 1;
                }
            }

            if (step_index > 0 && damage_potential_map &&
                (damage_potential_map[position.x][position.y] >= unit_hits ||
                 (step_index < steps.GetCount() && step_cost && damage_potential_map[site.x][site.y] >= unit_hits))) {
                if (safe_step_count == 0) {
                    passenger->speed = speed;

                    return;
                }

                path = new (std::nothrow) GroundPath(safe_position.x, safe_position.y);

                for (uint32_t i = 0; i < safe_step_count; ++i) {
                    path->AddStep(steps[i]->x, steps[i]->y);
                }

                AILOG_LOG(log, "New waypoint [{},{}] short of danger.", safe_position.x + 1, safe_position.y + 1);

                passenger_waypoint = safe_position;

            } else if (step_index > 0) {
                if ((position.x != passenger_waypoint.x || position.y != passenger_waypoint.y) &&
                    !(passenger->flags & MOBILE_AIR_UNIT) && steps.GetCount() > step_index) {
                    path = new (std::nothrow) GroundPath(position.x, position.y);

                    for (uint32_t i = 0; i <= step_index; ++i) {
                        path->AddStep(steps[i]->x, steps[i]->y);
                    }
                }

                AILOG_LOG(log, "New waypoint [{},{}].", position.x + 1, position.y + 1);

                passenger_waypoint = position;

            } else if (step_cost) {
                passenger->speed = speed;

                return;
            }
        }

        AILOG_LOG(log, "Move order issued to [{},{}]", passenger_waypoint.x + 1, passenger_waypoint.y + 1);

        move_order_issued = true;
        passenger->ChangeAiStateBits(UnitInfo::AI_STATE_NO_RETREAT, false);

        if (passenger->flags & MOBILE_AIR_UNIT) {
            UnitsManager_SetNewOrder(&*passenger, ORDER_REQUEST_COMMAND, ORDER_MOVE, ORDER_STATE_INIT,
                                     {.move_to = passenger_waypoint});

        } else {
            UnitsManager_SetNewOrder(&*passenger, ORDER_REQUEST_COMMAND, ORDER_MOVE, ORDER_STATE_IN_PROGRESS,
                                     {.move_to = passenger_waypoint, .path = path});
        }
    }
}

UnitInfo* TaskMove::FindUnit(SmartList<UnitInfo>* units, uint16_t team, ResourceID unit_type) {
    for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
        if ((*it).team == team && (*it).GetUnitType() == unit_type) {
            return it->Get();
        }
    }

    return nullptr;
}

bool TaskMove::IsCarried(ResourceID unit_type) {
    return !(ResourceManager_GetUnit(unit_type).GetLandType() & SURFACE_TYPE_WATER);
}

ResourceID TaskMove::GetFerryType(UnitInfo& unit) {
    ResourceID result = INVALID_ID;

    if ((unit.GetUnitType() == COMMANDO || unit.GetUnitType() == INFANTRY) &&
        (FindUnit(&UnitsManager_MobileLandSeaUnits, unit.team, CLNTRANS) ||
         FindUnit(&UnitsManager_StationaryUnits, unit.team, LIGHTPLT))) {
        result = CLNTRANS;
    }

    return result;
}

int32_t TaskMove::GetSideStepReserve(UnitInfo* unit, Point site) {
    int32_t result = 0;

    if (TaskMove_IsSideStepper(unit) && UnitInfo_IsStealthy(unit->GetUnitType(), site)) {
        const int32_t full_speed = unit->GetBaseValues()->GetAttribute(ATTRIB_SPEED);
        const int32_t step_cost = TaskMove_GetGroundCost(unit, site);
        const int32_t straight_step = (step_cost + 3) / 4;
        const int32_t diagonal_step = ((step_cost * 3) / 2 + 3) / 4;

        result = (diagonal_step * TaskMove_DiagonalStepShare <= full_speed) ? diagonal_step : straight_step;
        result = std::max(std::min(result, full_speed - straight_step), 0);
    }

    return result;
}

bool TaskMove::HasSpeedBeyond(UnitInfo* unit, int32_t reserve) {
    int32_t speed = unit->speed - reserve;
    int32_t move_fraction = unit->move_fraction;
    bool result = speed > 0;

    if (result && reserve > 0) {
        result =
            TaskMove_PayStep(TaskMove_GetGroundCost(unit, Point(unit->grid_x, unit->grid_y)), &speed, &move_fraction);
    }

    return result;
}

int32_t TaskMove::GetPassengerReserve() {
    int32_t result = 0;

    if (caution_level > CAUTION_LEVEL_NONE) {
        int32_t unit_hits;
        int16_t** damage_potential_map = GetWalkDamageMap(&unit_hits);

        result = GetSideStepReserve(&*passenger, Point(passenger->grid_x, passenger->grid_y));

        if (damage_potential_map && damage_potential_map[passenger->grid_x][passenger->grid_y] >= unit_hits) {
            result = 0;
        }
    }

    return result;
}

GroundPath* TaskMove::CutAtSideStepReserve(GroundPath* path) {
    const Point start(passenger->grid_x, passenger->grid_y);
    int32_t unit_hits;
    int16_t** damage_potential_map = GetWalkDamageMap(&unit_hits);
    GroundPath* result = path;

    if (caution_level > CAUTION_LEVEL_NONE && TaskMove_IsSideStepper(&*passenger) &&
        (!damage_potential_map || damage_potential_map[start.x][start.y] < unit_hits)) {
        SmartObjectArray<PathStep> steps = path->GetSteps();
        Point position = start;
        Point stop = start;
        int32_t speed = passenger->speed;
        int32_t move_fraction = passenger->move_fraction;
        int32_t reserve = GetSideStepReserve(&*passenger, start);
        uint32_t step_count = 0;
        uint32_t stop_count = 0;

        while (step_count < steps.GetCount()) {
            const Point site(position.x + steps[step_count]->x, position.y + steps[step_count]->y);
            int32_t step_cost = Access_IsAccessible(passenger->GetUnitType(), m_team, site.x, site.y,
                                                    AccessModifier_EnemySameClassBlocks);

            if (site.x != position.x && site.y != position.y) {
                step_cost = (step_cost * 3) / 2;
            }

            if (!TaskMove_PayStep(step_cost, &speed, &move_fraction)) {
                break;
            }

            position = site;
            ++step_count;

            const int32_t site_reserve = GetSideStepReserve(&*passenger, site);

            if (speed >= site_reserve) {
                stop = site;
                stop_count = step_count;
                reserve = site_reserve;
            }
        }

        if (reserve > 0 && stop_count < steps.GetCount() &&
            (!damage_potential_map || damage_potential_map[stop.x][stop.y] < unit_hits)) {
            if (stop_count == 0) {
                AILOG(log, "Keep {} speed points at [{},{}] to step aside.", reserve, stop.x + 1, stop.y + 1);

                result = nullptr;

            } else {
                AILOG(log, "Walk to [{},{}] and keep {} speed points to step aside.", stop.x + 1, stop.y + 1, reserve);

                result = new (std::nothrow) GroundPath(stop.x, stop.y);

                for (uint32_t i = 0; i < stop_count; ++i) {
                    result->AddStep(steps[i]->x, steps[i]->y);
                }

                passenger_waypoint = stop;
            }
        }
    }

    return result;
}

std::vector<Point> TaskMove::GetClaimedSites(UnitInfo* unit) {
    std::vector<Point> sites;

    for (auto it = TaskManager.GetTaskList().Begin(), it_end = TaskManager.GetTaskList().End(); it != it_end; ++it) {
        if ((*it).GetTeam() == unit->team && (*it).GetType() == TaskType_TaskMove) {
            TaskMove* move = dynamic_cast<TaskMove*>(it->Get());

            if (move->passenger && move->passenger != unit &&
                (move->passenger->flags & MOBILE_AIR_UNIT) == (unit->flags & MOBILE_AIR_UNIT)) {
                if (move->minimum_distance == 0 && move->destination_waypoint.x >= 0 &&
                    move->destination_waypoint.y >= 0) {
                    sites.push_back(move->destination_waypoint);
                }

                // a carried unit also stands where its transporter unloads it
                if (move->passenger_destination != move->destination_waypoint && move->passenger_destination.x >= 0 &&
                    move->passenger_destination.y >= 0) {
                    sites.push_back(move->passenger_destination);
                }
            }
        }
    }

    return sites;
}

void TaskMove::FindTransport(ResourceID unit_type) {
    TaskTransport* transport = nullptr;
    int32_t distance;
    int32_t minimum_distance{INT32_MAX};

    AILOG(log, "Find transport.");

    transporter_unit_type = unit_type;
    ride_distance = Access_GetSquaredDistance(&*passenger, destination_waypoint);

    for (auto it = TaskManager.GetTaskList().Begin(), it_end = TaskManager.GetTaskList().End(); it != it_end; ++it) {
        if ((*it).GetTeam() == m_team && (*it).GetType() == TaskType_TaskTransport) {
            TaskTransport* task = dynamic_cast<TaskTransport*>(it->Get());

            if (task->GetTransporterType() == unit_type) {
                distance = Access_GetApproximateDistance(task->DeterminePosition(),
                                                         Point(passenger->grid_x, passenger->grid_y));

                if (!transport || distance < minimum_distance) {
                    if (task->WillTransportNewClient(this)) {
                        transport = task;
                        minimum_distance = distance;
                    }
                }
            }
        }
    }

    if (transport) {
        transport->AddClient(this);

    } else {
        TaskTransport* task = new (std::nothrow) TaskTransport(this, transporter_unit_type);

        TaskManager.AppendTask(*task);
    }
}

bool TaskMove::IsReadyForTransport() {
    return transporter_unit_type != INVALID_ID && passenger->grid_x == transport_waypoint.x &&
           passenger->grid_y == transport_waypoint.y;
}

Point TaskMove::GetDestination() { return passenger_destination; }
