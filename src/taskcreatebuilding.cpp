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

#include "taskcreatebuilding.hpp"

#include <algorithm>
#include <format>

#include "access.hpp"
#include "accessmap.hpp"
#include "ai.hpp"
#include "aiattack.hpp"
#include "ailog.hpp"
#include "aiplayer.hpp"
#include "builder.hpp"
#include "buildmenu.hpp"
#include "cargo.hpp"
#include "continent.hpp"
#include "game_manager.hpp"
#include "hash.hpp"
#include "remote.hpp"
#include "resource_manager.hpp"
#include "settings.hpp"
#include "task_manager.hpp"
#include "taskactivate.hpp"
#include "taskgetmaterials.hpp"
#include "taskmanagebuildings.hpp"
#include "taskmove.hpp"
#include "taskremovemines.hpp"
#include "unit.hpp"
#include "units_manager.hpp"
#include "world.hpp"

enum {
    CREATE_BUILDING_STATE_INITIALIZING,
    CREATE_BUILDING_STATE_WAITING_FOR_PLATFORM,
    CREATE_BUILDING_STATE_WAITING_FOR_REMOVAL,
    CREATE_BUILDING_STATE_GETTING_BUILDER,
    CREATE_BUILDING_STATE_GETTING_MATERIALS,
    CREATE_BUILDING_STATE_EVALUTING_SITE,
    CREATE_BUILDING_STATE_SITE_BLOCKED,
    CREATE_BUILDING_STATE_MOVING_TO_SITE,
    CREATE_BUILDING_STATE_WAITING_FOR_SITE,
    CREATE_BUILDING_STATE_CLEARING_SITE,
    CREATE_BUILDING_STATE_BUILDING,
    CREATE_BUILDING_STATE_MOVING_OFF_SITE,
    CREATE_BUILDING_STATE_FINISHED,
};

static bool TaskCreateBuilding_IsMorePowerNeeded(uint16_t team);
static bool TaskCreateBuilding_IsMoreLifeNeeded(uint16_t team);
static bool TaskCreateBuilding_IsMoreFuelReservesNeeded(uint16_t team);
static int32_t TaskCreateBuilding_DetermineMapSurfaceRequirements(ResourceID unit_type, Point site);

TaskCreateBuilding::TaskCreateBuilding(Task* task, uint16_t priority_, ResourceID unit_type_, Point site_,
                                       TaskManageBuildings* manager_)
    : TaskCreate(task, priority_, unit_type_) {
    site = site_;
    manager = manager_;
    builder_type = Builder_GetBuilderType(m_team, unit_type);
    needs_water_platforms = false;
    needs_bridges = false;
    clearing_wait_site = Point(-1, -1);
    clearing_wait_turn = 0;
    site_lost_turn = -1;
    op_state = CREATE_BUILDING_STATE_INITIALIZING;

    AILOG(log, "Task Create Building: {}", WriteStatusLog());

    SDL_assert(site.x >= 0 && site.x < ResourceManager_MapSize.x && site.y >= 0 && site.y < ResourceManager_MapSize.y);
}

TaskCreateBuilding::TaskCreateBuilding(UnitInfo* unit_, TaskManageBuildings* manager_)
    : TaskCreate(manager_, unit_), site(unit_->grid_x, unit_->grid_y) {
    if (unit_->GetOrderState() == ORDER_STATE_UNIT_READY) {
        op_state = CREATE_BUILDING_STATE_MOVING_OFF_SITE;

        // a constructor that came back from a failed way off stands in another cell of the site
        site = Point(unit_->GetParent()->grid_x, unit_->GetParent()->grid_y);

    } else {
        op_state = CREATE_BUILDING_STATE_BUILDING;
    }

    builder_type = Builder_GetBuilderType(m_team, unit_type);
    needs_water_platforms = false;
    needs_bridges = false;
    clearing_wait_site = Point(-1, -1);
    clearing_wait_turn = 0;
    site_lost_turn = -1;
    manager = manager_;
}

TaskCreateBuilding::~TaskCreateBuilding() {}

int32_t TaskCreateBuilding::EstimateBuildTime() {
    int32_t result;

    if (builder && IsActivelyBuilding()) {
        result = builder->build_time;

    } else {
        result = 100;
    }

    return result;
}

void TaskCreateBuilding::RequestBuilder() {
    AILOG(log, "Task Create Building: Request Builder");

    op_state = CREATE_BUILDING_STATE_GETTING_BUILDER;

    if (builder_type != INVALID_ID) {
        SmartPointer<TaskObtainUnits> obtain_units_task(new (std::nothrow) TaskObtainUnits(this, site));

        obtain_units_task->AddUnit(builder_type);

        TaskManager.AppendTask(*obtain_units_task);

    } else {
        RemoveSelf();
    }
}

void TaskCreateBuilding::AbandonSite() {
    if (GameManager_PlayMode != PLAY_MODE_UNKNOWN) {
        if (GameManager_IsActiveTurn(builder->team)) {
            op_state = CREATE_BUILDING_STATE_MOVING_TO_SITE;

            UnitsManager_SetNewOrder(&*builder, ORDER_REQUEST_COMMAND, ORDER_BUILD, ORDER_STATE_BUILD_CANCEL,
                                     {.move_to = Point(builder->grid_x, builder->grid_y)});
        }
    }
}

bool TaskCreateBuilding::BuildRoad() {
    bool result;

    if (builder->GetUnitType() == ENGINEER && Task_IsReadyToTakeOrders(&*builder) && builder->speed == 0 &&
        (builder->grid_x != site.x || builder->grid_y != site.y)) {
        if (builder->storage >= 26) {
            if (GameManager_IsActiveTurn(m_team)) {
                if (UnitsManager_IsBuildSiteAccessible(&*builder, ROAD, builder->grid_x, builder->grid_y,
                                                       AccessModifier_SameClassBlocks)) {
                    SmartObjectArray<ResourceID> build_list = builder->GetBuildList();
                    ResourceID unit_type_ = ROAD;

                    build_list.Clear();
                    build_list.PushBack(&unit_type_);

                    builder->SetBuildRate(1);

                    builder->path = nullptr;

                    if (Remote_IsNetworkGame) {
                        Remote_SendNetPacket_38(&*builder);
                    }

                    builder->BuildOrder(ORDER_REQUEST_COMMAND, {.move_to = Point(builder->grid_x, builder->grid_y)});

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

    } else {
        result = false;
    }

    return result;
}

void TaskCreateBuilding::ClearSite() {
    Rect bounds;

    op_state = CREATE_BUILDING_STATE_CLEARING_SITE;

    GetBounds(&bounds);

    zone = new (std::nothrow) Zone(&*builder, this, &bounds);

    AiPlayer_Teams[m_team].ClearZone(&*zone);
}

/* Starts the build on the site. The team's mines and the rubble there are removed before the site is judged, so that
 * what came after the planning does not end the order.
 */
void TaskCreateBuilding::BeginBuilding() {
    SmartObjectArray<ResourceID> build_list = builder->GetBuildList();

    if (!GetSitePreparation()) {
        const bool is_site_cleared = op_state == CREATE_BUILDING_STATE_CLEARING_SITE;

        AILOG(log, "Task Create Building: Begin Building");

        op_state = CREATE_BUILDING_STATE_BUILDING;

        if (Task_EstimateTurnsTillMissionEnd() >=
            UnitsManager_GetCurrentUnitValues(&UnitsManager_TeamInfo[m_team], unit_type)->GetAttribute(ATTRIB_TURNS)) {
            if (IsWantedByParent()) {
                if (builder->GetTask() == this) {
                    if (!RequestMineRemoval()) {
                        if (!RequestRubbleRemoval()) {
                            if (Access_IsAccessible(unit_type, m_team, site.x, site.y,
                                                    AccessModifier_EnemySameClassBlocks)) {
                                if (!RequestWaterPlatform()) {
                                    if (!Ai_IsDangerousLocation(&*builder, site, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE)) {
                                        if (CheckMaterials()) {
                                            if (GameManager_IsActiveTurn(m_team)) {
                                                if (UnitsManager_IsBuildSiteAccessible(
                                                        &*builder, unit_type, site.x, site.y,
                                                        AccessModifier_SameClassBlocks)) {
                                                    int32_t build_rate = TaskManager.GetBuildRate(*this, *builder);

                                                    if (unit_type == MININGST &&
                                                        ResourceManager_GetSettings()->GetNumericValue("opponent") >=
                                                            OPPONENT_TYPE_AVERAGE) {
                                                        build_rate = std::max(build_rate, 2);
                                                    }

                                                    build_list.Clear();

                                                    build_list.PushBack(&unit_type);

                                                    builder->SetBuildRate(build_rate);

                                                    builder->path = nullptr;

                                                    if (Remote_IsNetworkGame) {
                                                        Remote_SendNetPacket_38(&*builder);
                                                    }

                                                    builder->BuildOrder(ORDER_REQUEST_COMMAND, {.move_to = site});

                                                    RemindTurnStart(true);

                                                } else if (UnitsManager_IsBuildSiteAccessible(
                                                               &*builder, unit_type, site.x, site.y,
                                                               AccessModifier_EnemySameClassBlocks)) {
                                                    if (is_site_cleared) {
                                                        /* the clear zone task found nothing left to move */
                                                        AILOG_LOG(log, "Own units on the cleared site.");

                                                        op_state = CREATE_BUILDING_STATE_SITE_BLOCKED;

                                                    } else {
                                                        AILOG_LOG(log, "Own units on the site.");

                                                        ClearSite();
                                                    }

                                                } else {
                                                    AILOG_LOG(log, "Site blocked by another unit.");

                                                    op_state = CREATE_BUILDING_STATE_SITE_BLOCKED;
                                                }
                                            }
                                        }

                                    } else {
                                        Task_RetreatFromDanger(this, &*builder, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE);

                                        op_state = CREATE_BUILDING_STATE_MOVING_TO_SITE;
                                    }

                                } else {
                                    AILOG_LOG(log, "Location needs a water platform.");
                                }

                            } else {
                                AILOG_LOG(log, "Site blocked.");

                                Abort();
                            }

                        } else {
                            AILOG_LOG(log, "Location has rubble.");
                        }

                    } else {
                        AILOG_LOG(log, "Location has a minefield.");
                    }

                } else {
                    AILOG_LOG(log, "Builder currently under another tasks's control.");

                    op_state = CREATE_BUILDING_STATE_MOVING_TO_SITE;
                }

            } else {
                AILOG_LOG(log, "Parent doesn't need units.");

                Abort();
            }

        } else {
            AILOG_LOG(log, "Not enough time left.");

            Abort();
        }
    }
}

void TaskCreateBuilding::Abort() {
    AILOG(log, "Create {} at [{},{}] aborted.", ResourceManager_GetUnit(unit_type).GetSingularName().data(), site.x + 1,
          site.y + 1);

    SmartPointer<Task> create_building(this);

    op_state = CREATE_BUILDING_STATE_FINISHED;

    if (manager) {
        manager->ChildComplete(this);
    }

    if (m_parent && m_parent.Get() != manager.Get()) {
        m_parent->ChildComplete(this);
    }

    m_parent = nullptr;
    manager = nullptr;

    // no unit keeps an aborted task, which has no unit type any more
    if (building) {
        building->RemoveTask(this);
    }

    building = nullptr;

    // the builder's move to the site ends with the project, whatever else the builder does now
    if (builder) {
        Task_RemoveTasksOf(*builder, *this);
    }

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        (*it).RemoveSelf();
    }

    tasks.Clear();

    Finish();

    unit_type = INVALID_ID;
}

void TaskCreateBuilding::Finish() {
    AILOG(log, "Create {} at [{},{}] finished.", ResourceManager_GetUnit(unit_type).GetSingularName().data(),
          site.x + 1, site.y + 1);

    // prevent early destruction of object
    SmartPointer<Task> create_building_task(this);

    if (building && building->hits == 0) {
        // a building that died before it was handed over never hands itself to the task
        Abort();

        return;
    }

    if (building && building->GetOrder() != ORDER_IDLE && building->GetOrder() != ORDER_AWAIT_SCALING) {
        AddUnit(*building);
    }

    if (builder) {
        if (building) {
            // the builder needs an activation as long as it stands on the site; once it is off the site the task
            // waits for the building, whose expansion hands it to the task
            if (!TaskActivate_IsComplete(&*builder, &*building)) {
                Activate();
            }

            return;
        }

        builder->RemoveTask(this);

        if (!builder->GetTask()) {
            TaskManager.ClearUnitTasksAndRemindAvailable(&*builder);
        }
    }

    builder = nullptr;
    m_parent = nullptr;
    manager = nullptr;
    zone = nullptr;

    TaskManager.RemoveTask(*this);
}

/* Keeps the builder for a turn when rubble or a mine on the site cannot be cleared now. After a turn of waiting the
 * task looks for another site, and the search leaves such rubble and mines out.
 */
void TaskCreateBuilding::WaitForClearing(const UnitInfo& obstacle) {
    if (clearing_wait_site != site) {
        clearing_wait_site = site;
        clearing_wait_turn = GameManager_TurnCounter;
    }

    const bool is_wait_over = GameManager_TurnCounter > clearing_wait_turn;

    AILOG(log, "{} at [{},{}] {}.", ResourceManager_GetUnit(obstacle.GetUnitType()).GetSingularName().data(),
          obstacle.grid_x + 1, obstacle.grid_y + 1,
          is_wait_over ? "still cannot be cleared, looking for another site"
                       : "cannot be cleared now, waiting for the next turn");

    op_state = is_wait_over ? CREATE_BUILDING_STATE_SITE_BLOCKED : CREATE_BUILDING_STATE_WAITING_FOR_SITE;
}

/* Asks for the removal of the team's mines on the site, unless the type is built over them. True while the site waits
 * for the removal or for a mine that cannot be lifted now.
 */
bool TaskCreateBuilding::RequestMineRemoval() {
    bool result = false;

    if (!GetSitePreparation() && !Access_IsBuiltOverObstacles(unit_type)) {
        std::vector<UnitInfo*> mines;
        UnitInfo* blocked_mine = nullptr;
        Rect bounds;

        GetBounds(&bounds);

        for (int32_t x = bounds.ulx; x < bounds.lrx; ++x) {
            for (int32_t y = bounds.uly; y < bounds.lry; ++y) {
                const auto units = Hash_MapHash[Point(x, y)];
                SmartPointer<UnitInfo> unit;

                if (units) {
                    // the end node must be cached in case Hash_MapHash.Remove() deletes the list
                    for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
                        if ((*it).team == m_team &&
                            ((*it).GetUnitType() == LANDMINE || (*it).GetUnitType() == SEAMINE)) {
                            unit = *it;
                            break;
                        }
                    }
                }

                if (unit) {
                    mines.push_back(unit.Get());

                    if (AiPlayer_Teams[m_team].IsClearingBlocked(Point(x, y))) {
                        blocked_mine = unit.Get();
                    }
                }
            }
        }

        result = !mines.empty();

        if (blocked_mine) {
            WaitForClearing(*blocked_mine);

        } else if (result) {
            for (UnitInfo* const mine : mines) {
                SmartPointer<Task> remove_mines_task(new (std::nothrow) TaskRemoveMines(this, mine));

                tasks.PushBack(*remove_mines_task);
                TaskManager.AppendTask(*remove_mines_task);
            }

            op_state = CREATE_BUILDING_STATE_WAITING_FOR_REMOVAL;

            ReleaseBuilder();
        }
    }

    return result;
}

/* Asks for the removal of the rubble on the site, unless the type is built over it. Rubble has one task that clears
 * it: the site takes over the one of the scavenging and waits for the one of another site. True while the site waits
 * for the removal or for rubble that cannot be cleared now.
 */
bool TaskCreateBuilding::RequestRubbleRemoval() {
    if (!GetSitePreparation() && !Access_IsBuiltOverObstacles(unit_type)) {
        Rect bounds;

        GetBounds(&bounds);

        for (int32_t x = bounds.ulx; x < bounds.lrx; ++x) {
            for (int32_t y = bounds.uly; y < bounds.lry; ++y) {
                const auto units = Hash_MapHash[Point(x, y)];
                SmartPointer<UnitInfo> unit;

                if (units) {
                    // the end node must be cached in case Hash_MapHash.Remove() deletes the list
                    for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
                        if ((*it).GetUnitType() == SMLRUBLE || (*it).GetUnitType() == LRGRUBLE) {
                            unit = *it;
                            break;
                        }
                    }
                }

                if (unit) {
                    SmartPointer<Task> remove_rubble_task(TaskRemoveRubble::FindTask(*unit, m_team));
                    SmartPointer<UnitInfo> bulldozer(new (std::nothrow) UnitInfo(BULLDOZR, m_team, UnitInfo::NO_ID));

                    if (remove_rubble_task && remove_rubble_task->GetParent() &&
                        remove_rubble_task->GetParent()->GetType() == TaskType_TaskScavenge) {
                        AILOG(log, "Rubble at [{},{}] is being scavenged, waiting for that.", x + 1, y + 1);

                        remove_rubble_task->SetParent(this);
                        remove_rubble_task->SetPriority(TASK_PRIORITY_REMOVE_RUBBLE);

                    } else if (remove_rubble_task) {
                        AILOG(log, "Rubble at [{},{}] is being cleared for another site, waiting for the next turn.",
                              x + 1, y + 1);

                        op_state = CREATE_BUILDING_STATE_WAITING_FOR_SITE;

                        return true;

                    } else if (TaskRemoveRubble::IsClearable(*bulldozer, *unit)) {
                        remove_rubble_task =
                            new (std::nothrow) TaskRemoveRubble(this, unit.Get(), TASK_PRIORITY_REMOVE_RUBBLE);

                        TaskManager.AppendTask(*remove_rubble_task);

                    } else {
                        // a bulldozer gives up at once on rubble it cannot clear now, and the request would only repeat
                        WaitForClearing(*unit);

                        return true;
                    }

                    tasks.PushBack(*remove_rubble_task);

                    op_state = CREATE_BUILDING_STATE_WAITING_FOR_REMOVAL;

                    ReleaseBuilder();

                    return true;
                }
            }
        }
    }

    return false;
}

std::string TaskCreateBuilding::WriteStatusLog() const {
    if (unit_type != INVALID_ID) {
        std::string result =
            std::format("Create a {} at [{},{}]", ResourceManager_GetUnit(unit_type).GetSingularName().data(),
                        site.x + 1, site.y + 1);

        switch (op_state) {
            case CREATE_BUILDING_STATE_INITIALIZING: {
                result += ": initializing";
            } break;

            case CREATE_BUILDING_STATE_WAITING_FOR_PLATFORM: {
                result += ": waiting for platform";
            } break;

            case CREATE_BUILDING_STATE_WAITING_FOR_REMOVAL: {
                result += ": waiting for mine or rubble removal";
            } break;

            case CREATE_BUILDING_STATE_GETTING_BUILDER: {
                result += ": get builder";
            } break;

            case CREATE_BUILDING_STATE_GETTING_MATERIALS: {
                result += ": get materials";
            } break;

            case CREATE_BUILDING_STATE_EVALUTING_SITE: {
                result += ": evaluating site";
            } break;

            case CREATE_BUILDING_STATE_SITE_BLOCKED: {
                result += ": site blocked";
            } break;

            case CREATE_BUILDING_STATE_MOVING_TO_SITE: {
                result += ": move to site";
            } break;

            case CREATE_BUILDING_STATE_WAITING_FOR_SITE: {
                result += ": wait for site";
            } break;

            case CREATE_BUILDING_STATE_CLEARING_SITE: {
                result += ": clear site";
            } break;

            case CREATE_BUILDING_STATE_BUILDING: {
                result += ": building";
            } break;

            case CREATE_BUILDING_STATE_MOVING_OFF_SITE: {
                result += ": move off site";
            } break;

            case CREATE_BUILDING_STATE_FINISHED: {
                result += ": finished.";
            } break;

            default: {
                result += ": UNKNOWN STATE!";
            } break;
        }

        if (builder && builder->GetBuildRate() > 1) {
            result += std::format(" at x{} rate", builder->GetBuildRate());
        }

        return result;

    } else {
        return "Create building aborted.";
    }
}

Rect* TaskCreateBuilding::GetBounds(Rect* bounds) {
    int32_t unit_size;

    if (ResourceManager_GetUnit(unit_type).GetFlags() & BUILDING) {
        unit_size = 2;

    } else {
        unit_size = 1;
    }

    bounds->ulx = site.x;
    bounds->uly = site.y;
    bounds->lrx = site.x + unit_size;
    bounds->lry = site.y + unit_size;

    return bounds;
}

uint8_t TaskCreateBuilding::GetType() const { return TaskType_TaskCreateBuilding; }

bool TaskCreateBuilding::IsNeeded() { return op_state < CREATE_BUILDING_STATE_BUILDING && IsWantedByParent(); }

// a turret is urgent while a threat reaches what it would cover, any other building only for an urgent parent
bool TaskCreateBuilding::IsUrgent() { return AiAttack_IsTurretUrgent(unit_type, m_team, site) || Task::IsUrgent(); }

// a bridge of the building manager's own is a boardwalk, wanted while a building beside it gets boardwalks; other tasks
// are wanted while their parent needs them
bool TaskCreateBuilding::IsWantedByParent() {
    bool result;

    if (!m_parent) {
        result = true;

    } else if (unit_type == BRIDGE && m_parent.Get() == manager.Get()) {
        result = manager->IsBoardwalkWanted(site);

    } else {
        result = m_parent->IsNeeded();
    }

    return result;
}

void TaskCreateBuilding::AddUnit(UnitInfo& unit) {
    if (unit_type != INVALID_ID) {
        AILOG(log, "Build {} at [{},{}]: Add {}", ResourceManager_GetUnit(unit_type).GetSingularName().data(),
              site.x + 1, site.y + 1, ResourceManager_GetUnit(unit.GetUnitType()).GetSingularName().data());

        const bool is_building = unit.GetUnitType() == unit_type && unit.grid_x == site.x && unit.grid_y == site.y;

        if (is_building && unit.GetOrder() == ORDER_IDLE) {
            // the finished building waits until its builder leaves the site
            building = unit;

        } else if (is_building) {
            SmartPointer<Task> create_building_task(this);

            op_state = CREATE_BUILDING_STATE_FINISHED;

            unit.RemoveTasks();

            if (manager) {
                manager->ChildComplete(this);
                manager->AddUnit(unit);
            }

            if (unit_type == WTRPLTFM || unit_type == BRIDGE) {
                if (manager.Get() != m_parent.Get()) {
                    m_parent->AddUnit(unit);
                }

            } else {
                TaskManager.ClearUnitTasksAndRemindAvailable(&unit);
            }

            if (manager.Get() != m_parent.Get()) {
                m_parent->ChildComplete(this);
            }

            if (builder && builder->GetTask() == this && m_parent && unit_type == WTRPLTFM &&
                m_parent->GetType() == TaskType_TaskCreateBuilding) {
                TaskCreateBuilding* create_building = dynamic_cast<TaskCreateBuilding*>(m_parent.Get());

                if (create_building->op_state == CREATE_BUILDING_STATE_WAITING_FOR_PLATFORM &&
                    !create_building->GetSitePreparation() && create_building->builder_type == builder->GetUnitType()) {
                    SmartPointer<UnitInfo> backup(builder);

                    backup->RemoveTasks();

                    dynamic_cast<TaskCreateBuilding*>(m_parent.Get())->AddUnit(*backup);
                }
            }

            m_parent = nullptr;
            manager = nullptr;
            building = nullptr;

            tasks.Clear();

            Finish();

        } else if (unit.GetUnitType() == builder_type) {
            if (!builder) {
                if (op_state < CREATE_BUILDING_STATE_BUILDING) {
                    op_state = CREATE_BUILDING_STATE_GETTING_MATERIALS;
                    builder = unit;
                    builder->AddTask(this);
                    Task_RemindMoveFinished(&*builder);

                } else {
                    AILOG_LOG(log, "Task already complete.");
                }

            } else {
                AILOG_LOG(log, "Already have builder.");
            }
        }
    }
}

void TaskCreateBuilding::Init() {
    AILOG(log, "Task Create Building: Begin");

    if (builder) {
        builder->AddTask(this);
        if (builder->GetOrderState() == ORDER_STATE_UNIT_READY) {
            Activate();
        }

    } else {
        RemindTurnStart(true);
    }
}

void TaskCreateBuilding::BeginTurn() {
    if (op_state == CREATE_BUILDING_STATE_SITE_BLOCKED) {
        op_state = CREATE_BUILDING_STATE_EVALUTING_SITE;
    }

    // a builder that waited a turn for its site tries again
    if (op_state == CREATE_BUILDING_STATE_WAITING_FOR_SITE) {
        op_state = CREATE_BUILDING_STATE_MOVING_TO_SITE;
    }

    if (op_state < CREATE_BUILDING_STATE_BUILDING && !IsWantedByParent()) {
        Abort();

    } else if (op_state < CREATE_BUILDING_STATE_BUILDING && !builder && !GetSitePreparation() && IsSiteTaken()) {
        AILOG(log, "Create {} at [{},{}]: the site is taken.",
              ResourceManager_GetUnit(unit_type).GetSingularName().data(), site.x + 1, site.y + 1);

        Abort();

    } else if (op_state < CREATE_BUILDING_STATE_BUILDING && !builder && IsSiteLost()) {
        GiveUpSite();

    } else {
        if (op_state < CREATE_BUILDING_STATE_BUILDING && needs_bridges) {
            needs_bridges = !BuildBridges();
        }

        EndTurn();
    }
}

void TaskCreateBuilding::ChildComplete(Task* task) { tasks.Remove(*task); }

void TaskCreateBuilding::EndTurn() {
    if (builder) {
        switch (op_state) {
            case CREATE_BUILDING_STATE_EVALUTING_SITE: {
                AILOG(log, "Task Create {} at [{},{}]: evaluating site",
                      ResourceManager_GetUnit(unit_type).GetSingularName().data(), site.x + 1, site.y + 1);

                FindBuildSite();
            } break;

            case CREATE_BUILDING_STATE_SITE_BLOCKED: {
                if (IsProcessingNeeded() && site_lost_turn != GameManager_TurnCounter) {
                    AILOG(log, "Task Create {} at [{},{}]: site blocked",
                          ResourceManager_GetUnit(unit_type).GetSingularName().data(), site.x + 1, site.y + 1);

                    SetProcessingNeeded(false);

                    FindBuildSite();
                }
            } break;

            case CREATE_BUILDING_STATE_MOVING_TO_SITE: {
                if (!BuildRoad() && builder->GetOrder() == ORDER_AWAIT && builder->GetTask() == this) {
                    Execute(*builder);
                }
            } break;

            case CREATE_BUILDING_STATE_BUILDING: {
                if (builder->GetTask() == this) {
                    if (builder->GetOrder() == ORDER_AWAIT) {
                        op_state = CREATE_BUILDING_STATE_MOVING_TO_SITE;

                        RemindTurnEnd(true);

                    } else if (builder->GetOrderState() == ORDER_STATE_UNIT_READY && builder->GetTask() == this) {
                        Activate();

                    } else if (builder->GetOrder() == ORDER_BUILD &&
                               builder->GetOrderState() == ORDER_STATE_BUILD_IN_PROGRESS &&
                               Ai_IsDangerousLocation(&*builder, site, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE)) {
                        AbandonSite();
                    }
                }
            } break;

            case CREATE_BUILDING_STATE_FINISHED: {
                if (builder->GetOrder() == ORDER_AWAIT && builder->GetTask() == this) {
                    Finish();
                }
            } break;

            default: {
                Execute(*builder);
            } break;
        }

    } else if (unit_type != INVALID_ID && op_state != CREATE_BUILDING_STATE_GETTING_BUILDER &&
               op_state < CREATE_BUILDING_STATE_BUILDING && !GetSitePreparation()) {
        if (IsBuilderRequestReady()) {
            RequestBuilder();
        }

    } else if (IsConstructionLost()) {
        Abort();
    }
}

/* Whether the construction is lost with its builder. A finished building stands without it, and the task waits until
 * a builder that was disabled or stolen has left the site.
 */
bool TaskCreateBuilding::IsConstructionLost() {
    return !builder &&
           (op_state == CREATE_BUILDING_STATE_BUILDING || op_state == CREATE_BUILDING_STATE_MOVING_OFF_SITE) &&
           (!building || building->hits == 0);
}

// without a builder the end turn only asks for one, unless it is already getting one, or ends a lost construction
bool TaskCreateBuilding::IsEndTurnNeeded() {
    return builder ||
           (unit_type != INVALID_ID && op_state != CREATE_BUILDING_STATE_GETTING_BUILDER &&
            op_state < CREATE_BUILDING_STATE_BUILDING && !GetSitePreparation() && IsBuilderRequestReady()) ||
           IsConstructionLost();
}

bool TaskCreateBuilding::ExchangeOperator(UnitInfo& unit_) {
    bool result;

    if (builder && builder->GetUnitType() == unit_.GetUnitType()) {
        if (op_state < CREATE_BUILDING_STATE_BUILDING) {
            if (Access_GetSquaredDistance(&*builder, site) > Access_GetSquaredDistance(&unit_, site) &&
                IsBuilderTaken(unit_)) {
                AILOG(log, "Task Create Building: Exchange unit.");

                TaskManager.ClearUnitTasksAndRemindAvailable(&*builder);

                if (!builder) {
                    AddUnit(unit_);
                }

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

    return result;
}

bool TaskCreateBuilding::Execute(UnitInfo& unit) {
    bool result;

    AILOG(log, "Task Create Building: Move Finished.");

    if (builder == unit && unit.IsReadyForOrders(this)) {
        if (Task_RetreatFromDanger(this, &unit, CAUTION_LEVEL_AVOID_ALL_DAMAGE)) {
            result = true;

        } else {
            switch (op_state) {
                case CREATE_BUILDING_STATE_MOVING_TO_SITE: {
                    if (BuildRoad()) {
                        result = true;

                    } else if (CheckMaterials()) {
                        if (builder->grid_x == site.x && builder->grid_y == site.y) {
                            if (TaskCreateBuilding_DetermineMapSurfaceRequirements(unit_type, site)) {
                                if (ResourceManager_GetUnit(unit_type).GetFlags() & BUILDING) {
                                    ClearSite();

                                    result = true;

                                } else {
                                    BeginBuilding();

                                    result = true;
                                }

                            } else {
                                AILOG_LOG(log, "Site blocked.");

                                Abort();

                                result = false;
                            }

                        } else {
                            const int32_t minimum_distance = GetSitePreparation() ? 8 : 0;
                            Point line_distance;

                            op_state = CREATE_BUILDING_STATE_MOVING_TO_SITE;

                            line_distance.x = builder->grid_x - site.x;
                            line_distance.y = builder->grid_y - site.y;

                            if (line_distance.x * line_distance.x + line_distance.y * line_distance.y >
                                minimum_distance) {
                                SmartPointer<TaskMove> move_task(new (std::nothrow) TaskMove(
                                    &*builder, this, minimum_distance, CAUTION_LEVEL_AVOID_ALL_DAMAGE, site,
                                    &MoveFinishedCallback));

                                TaskManager.AppendTask(*move_task);

                                result = true;

                            } else {
                                result = false;
                            }
                        }

                    } else {
                        result = true;
                    }
                } break;

                case CREATE_BUILDING_STATE_GETTING_MATERIALS: {
                    if (CheckMaterials()) {
                        if (manager && !HasCommittedToSite()) {
                            AILOG_LOG(log, "Materials now available.");

                            FindBuildSite();

                            result = true;

                        } else if (RequestWaterPlatform() || RequestMineRemoval() || RequestRubbleRemoval()) {
                            result = true;

                        } else {
                            op_state = CREATE_BUILDING_STATE_MOVING_TO_SITE;

                            Execute(unit);

                            result = true;
                        }

                    } else {
                        result = true;
                    }
                } break;

                case CREATE_BUILDING_STATE_MOVING_OFF_SITE:
                case CREATE_BUILDING_STATE_FINISHED: {
                    if (builder->GetOrder() == ORDER_AWAIT) {
                        Finish();
                    }

                    result = true;
                } break;

                default: {
                    result = true;
                } break;
            }
        }

    } else {
        result = false;
    }

    return result;
}

void TaskCreateBuilding::RemoveSelf() { Abort(); }

void TaskCreateBuilding::RemoveUnit(UnitInfo& unit) {
    AILOG(log, "Create {} at [{},{}]: remove {}.", ResourceManager_GetUnit(unit_type).GetSingularName().data(),
          site.x + 1, site.y + 1, ResourceManager_GetUnit(unit.GetUnitType()).GetSingularName().data());

    if (builder == unit) {
        builder = nullptr;
        zone = nullptr;
    }
}

void TaskCreateBuilding::EventZoneCleared(Zone* zone_, bool status) {
    AILOG(log, "Task Create Building: zone cleared.");

    if (zone == zone_) {
        zone = nullptr;

        if (op_state == CREATE_BUILDING_STATE_CLEARING_SITE && builder) {
            if (status) {
                if (builder->grid_x == site.x && builder->grid_y == site.y) {
                    BeginBuilding();

                } else {
                    op_state = CREATE_BUILDING_STATE_MOVING_TO_SITE;

                    SmartPointer<TaskMove> move_task(new (std::nothrow) TaskMove(
                        &*builder, this, 0, CAUTION_LEVEL_AVOID_ALL_DAMAGE, site, &MoveFinishedCallback));

                    TaskManager.AppendTask(*move_task);
                }

            } else {
                // only a team unit that builds something small on the site fails the clear, so the builder keeps it
                AILOG_LOG(log, "Zone could not be cleared, waiting for the next turn.");

                op_state = CREATE_BUILDING_STATE_WAITING_FOR_SITE;
            }
        }
    }
}

bool TaskCreateBuilding::IsActivelyBuilding() { return op_state >= CREATE_BUILDING_STATE_BUILDING; }

void TaskCreateBuilding::Activate() {
    if (!building && builder->GetOrder() == ORDER_BUILD) {
        building = builder->GetParent();

        if (building->GetTask() != this) {
            building->AddTask(this);
        }
    }

    op_state = CREATE_BUILDING_STATE_MOVING_OFF_SITE;

    SmartPointer<TaskActivate> activate_task(new (std::nothrow) TaskActivate(&*builder, this, &*building));

    TaskManager.AppendTask(*activate_task);
}

void TaskCreateBuilding::FindBuildSite() {
    AILOG(log, "Task Create Building: Choose new site for {}.",
          ResourceManager_GetUnit(unit_type).GetSingularName().data());

    if (builder->GetTask() == this) {
        Point new_site;

        op_state = CREATE_BUILDING_STATE_EVALUTING_SITE;

        if (manager && unit_type != CNCT_4W && unit_type != WTRPLTFM && unit_type != BRIDGE) {
            SDL_assert(manager->GetType() == TaskType_TaskManageBuildings);

            if (manager->ChangeSite(this, new_site)) {
                if (unit_type != INVALID_ID) {
                    if (site != new_site) {
                        site = new_site;
                        site_lost_turn = -1;
                    }

                    AILOG_LOG(log, "New site for {} is [{}, {}].",
                              ResourceManager_GetUnit(unit_type).GetSingularName().data(), site.x + 1, site.y + 1);

                    SDL_assert(site.x > 0 && site.y > 0);

                    op_state = CREATE_BUILDING_STATE_MOVING_TO_SITE;

                    if (builder) {
                        if (!RequestWaterPlatform() && !RequestMineRemoval() && !RequestRubbleRemoval() &&
                            !IsScheduledForTurnEnd()) {
                            TaskManager.AppendReminder(new (std::nothrow) class RemindTurnEnd(*this));
                        }

                    } else {
                        AILOG_LOG(log, "Requirements for site pre-empted builder.");
                    }

                } else {
                    AILOG_LOG(log, "Site blocked and no alternative found.");
                }

            } else {
                AILOG_LOG(log, "Site blocked and no alternative found.");

                Abort();
            }

        } else {
            AILOG_LOG(log, "Site no longer valid for connector/platform/bridge, or no manager.");

            Abort();
        }

    } else {
        AILOG_LOG(log, "Builder pre-empted by another task.");
    }
}

bool TaskCreateBuilding::RequestWaterPlatform() {
    bool result;

    if (!GetSitePreparation() && TaskCreateBuilding_DetermineMapSurfaceRequirements(unit_type, site) == 2) {
        Rect bounds;
        Point position;

        AILOG(log, "Requesting water platform.");

        GetBounds(&bounds);

        op_state = CREATE_BUILDING_STATE_MOVING_TO_SITE;

        SDL_assert(site.x > 0 && site.y > 0);

        if (builder) {
            op_state = CREATE_BUILDING_STATE_WAITING_FOR_PLATFORM;

            ReleaseBuilder();
        }

        if (ResourceManager_GetUnit(unit_type).GetFlags() & BUILDING) {
            BuildBridges();
        }

        for (position.x = bounds.ulx; position.x < bounds.lrx; ++position.x) {
            for (position.y = bounds.uly; position.y < bounds.lry; ++position.y) {
                if (TaskCreateBuilding_DetermineMapSurfaceRequirements(WTRPLTFM, position) == 1) {
                    needs_water_platforms = true;

                    SmartPointer<TaskCreateBuilding> create_building_task(new (std::nothrow) TaskCreateBuilding(
                        this, GetPriority() - TASK_PRIORITY_OFFSET_HALF_TIER, WTRPLTFM, position, nullptr));

                    tasks.PushBack(*create_building_task);
                    TaskManager.AppendTask(*create_building_task);
                }
            }
        }

        result = true;

    } else {
        result = false;
    }

    return result;
}

bool TaskCreateBuilding::CheckMaterials() {
    bool result;

    if (builder) {
        if (Cargo_GetRawConsumptionRate(unit_type, 1) > 0 && Task_GetReadyUnitsCount(m_team, unit_type) > 0 &&
            TaskManager_NeedToReserveRawMaterials(m_team)) {
            op_state = CREATE_BUILDING_STATE_GETTING_MATERIALS;

            result = false;

        } else if (Cargo_GetPowerConsumptionRate(unit_type) > 0 && Task_GetReadyUnitsCount(m_team, unit_type) > 0 &&
                   (TaskCreateBuilding_IsMorePowerNeeded(m_team) ||
                    (unit_type != MININGST && TaskCreateBuilding_IsMoreFuelReservesNeeded(m_team)))) {
            op_state = CREATE_BUILDING_STATE_GETTING_MATERIALS;

            result = false;

        } else if (Cargo_GetLifeConsumptionRate(unit_type) > 0 && Task_GetReadyUnitsCount(m_team, unit_type) > 0 &&
                   TaskCreateBuilding_IsMoreLifeNeeded(m_team)) {
            op_state = CREATE_BUILDING_STATE_GETTING_MATERIALS;

            result = false;

        } else {
            int32_t resource_demand =
                BuildMenu_GetTurnsToBuild(unit_type, m_team) * Cargo_GetRawConsumptionRate(builder->GetUnitType(), 1);

            if (TaskCreateBuilding_DetermineMapSurfaceRequirements(unit_type, site) == 2 &&
                Builder_GetBuilderType(m_team, WTRPLTFM) == builder->GetUnitType()) {
                resource_demand += BuildMenu_GetTurnsToBuild(WTRPLTFM, m_team) *
                                   Cargo_GetRawConsumptionRate(builder->GetUnitType(), 1);
            }

            if (builder->storage >= resource_demand) {
                result = true;

            } else {
                op_state = CREATE_BUILDING_STATE_GETTING_MATERIALS;

                SmartPointer<TaskGetMaterials> get_materials_task(
                    new (std::nothrow) TaskGetMaterials(this, &*builder, resource_demand));

                TaskManager.AppendTask(*get_materials_task);

                result = false;
            }
        }

    } else {
        result = false;
    }

    return result;
}

void TaskCreateBuilding::MoveFinishedCallback(Task* task, UnitInfo* unit, char result) {
    TaskCreateBuilding* search_task = dynamic_cast<TaskCreateBuilding*>(task);

    if (result == TASKMOVE_RESULT_SUCCESS) {
        Task_RemindMoveFinished(unit);

    } else if (result == TASKMOVE_RESULT_BLOCKED) {
        const bool is_lost_again = search_task->site_lost_turn == GameManager_TurnCounter - 1;

        AILOG(log, "Create {} at [{},{}]: no path to the site{}.",
              ResourceManager_GetUnit(search_task->unit_type).GetSingularName().data(), search_task->site.x + 1,
              search_task->site.y + 1, is_lost_again ? " again" : ", waiting for the next turn");

        search_task->op_state = CREATE_BUILDING_STATE_SITE_BLOCKED;
        search_task->site_lost_turn = GameManager_TurnCounter;

        for (auto it = search_task->tasks.Begin(), it_end = search_task->tasks.End(); it != it_end; ++it) {
            (*it).RemoveSelf();
        }

        search_task->tasks.Clear();

        if (search_task->builder == unit && unit->GetTask() == search_task) {
            search_task->ReleaseBuilder();
        }

        if (is_lost_again) {
            search_task->GiveUpSite();
        }
    }
}

/* Whether the task without a builder may ask for one: not in a turn in which the builders did not get to the site, and
 * for a site that can no longer change only while they get there.
 */
bool TaskCreateBuilding::IsBuilderRequestReady() {
    return site_lost_turn != GameManager_TurnCounter && (!HasCommittedToSite() || IsSiteReached());
}

/* Whether one of the team's builders gets to the site.
 */
bool TaskCreateBuilding::IsSiteReached() {
    return builder_type == INVALID_ID || AiPlayer_Teams[m_team].GetReachMap(builder_type).IsReached(site);
}

/* Whether no builder gets to a site that the task can no longer change in a second turn in a row, asked at the turn
 * start.
 */
bool TaskCreateBuilding::IsSiteLost() {
    bool result = false;

    if (HasCommittedToSite() && !IsSiteReached()) {
        result = site_lost_turn == GameManager_TurnCounter - 1;

        if (!result) {
            AILOG(log, "Create {} at [{},{}]: out of the builders' reach, waiting for the next turn.",
                  ResourceManager_GetUnit(unit_type).GetSingularName().data(), site.x + 1, site.y + 1);

            site_lost_turn = GameManager_TurnCounter;
        }
    }

    return result;
}

/* Ends a task whose site stays out of the builders' reach, whose need plans it again. A building ends with a water
 * platform that it waits for, and looks for another way to it when a bridge ends.
 */
void TaskCreateBuilding::GiveUpSite() {
    SmartPointer<Task> create_building_task(this);
    SmartPointer<Task> parent(m_parent);
    TaskCreateBuilding* const building_task = dynamic_cast<TaskCreateBuilding*>(parent.Get());

    AILOG(log, "Create {} at [{},{}]: the site stays out of the builders' reach.",
          ResourceManager_GetUnit(unit_type).GetSingularName().data(), site.x + 1, site.y + 1);

    if (building_task && unit_type == BRIDGE) {
        building_task->needs_bridges = true;
    }

    if (building_task && unit_type == WTRPLTFM) {
        building_task->Abort();
    }

    // the building's end takes its water platforms along
    if (op_state != CREATE_BUILDING_STATE_FINISHED) {
        Abort();
    }
}

bool TaskCreateBuilding::IsBuilderTaken(UnitInfo& unit) {
    return AiPlayer_Teams[m_team].GetReachMap(builder_type).IsReached(unit, site) ||
           (!HasCommittedToSite() && !IsSiteReached());
}

/* Whether a stationary unit the team knows keeps builders off a site the task can no longer change, so that the task
 * waits for nothing.
 */
bool TaskCreateBuilding::IsSiteTaken() {
    bool result = false;

    if (HasCommittedToSite()) {
        Rect bounds;

        GetBounds(&bounds);

        for (int32_t x = bounds.ulx; x < bounds.lrx && !result; ++x) {
            for (int32_t y = bounds.uly; y < bounds.lry && !result; ++y) {
                const auto units = Hash_MapHash[Point(x, y)];

                if (units) {
                    for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
                        if (((*it).flags & STATIONARY) &&
                            ((*it).team == m_team || (*it).IsVisibleToTeam(m_team) || (*it).IsDetectedByTeam(m_team)) &&
                            Access_IsBlockingStationaryUnit(*it, m_team)) {
                            result = true;
                            break;
                        }
                    }
                }
            }
        }
    }

    return result;
}

/* Hands the builder back to the task manager while the task waits.
 */
void TaskCreateBuilding::ReleaseBuilder() {
    if (builder) {
        AILOG(log, "Create {} at [{},{}]: release the builder.",
              ResourceManager_GetUnit(unit_type).GetSingularName().data(), site.x + 1, site.y + 1);

        TaskManager.ClearUnitTasksAndRemindAvailable(&*builder);
    }
}

/* Gives the task and its pending requests for a builder and for materials the priority, as a request keeps the priority
 * it was made with, and its water platforms the priority half a tier ahead, as they were planned with.
 */
void TaskCreateBuilding::Prioritize(uint16_t priority) {
    SetPriority(priority);

    for (auto it = TaskManager.GetTaskList().Begin(), it_end = TaskManager.GetTaskList().End(); it != it_end; ++it) {
        const uint8_t type = (*it).GetType();

        if ((type == TaskType_TaskObtainUnits || type == TaskType_TaskGetMaterials) && (*it).GetParent() == this) {
            (*it).SetPriority(priority);
        }
    }

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end; ++it) {
        TaskCreateBuilding* const create_building_task = dynamic_cast<TaskCreateBuilding*>(it->Get());

        if (create_building_task && create_building_task->GetUnitType() == WTRPLTFM) {
            create_building_task->Prioritize(priority - TASK_PRIORITY_OFFSET_HALF_TIER);
        }
    }
}

/* The first child task the site waits for: a water platform, a mine removal or a rubble removal. Bridges are not
 * waited for, the builders cross water.
 */
Task* TaskCreateBuilding::GetSitePreparation() {
    Task* result = nullptr;

    for (auto it = tasks.Begin(), it_end = tasks.End(); it != it_end && !result; ++it) {
        TaskCreateBuilding* create_building_task = dynamic_cast<TaskCreateBuilding*>(it->Get());

        if (!create_building_task || create_building_task->GetUnitType() != BRIDGE) {
            result = it->Get();
        }
    }

    return result;
}

/* Plans the bridges that join the building to the land beside a mining station, or else to another building. False if
 * there is no way.
 */
bool TaskCreateBuilding::BuildBridges() {
    const World* world = ResourceManager_GetActiveWorld();
    AccessMap map(world);
    bool spot_found;
    Point position;
    bool result;

    AILOG(log, "Building bridges.");

    MarkBridgeAreas(map, m_team);

    spot_found = false;

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if ((*it).team == m_team && (*it).GetUnitType() == MININGST) {
            position.x = (*it).grid_x - 1;
            position.y = (*it).grid_y + 2;

            for (int32_t direction = 0; direction < 8 && !spot_found; direction += 2) {
                for (int32_t range = 0; range < 3 && !spot_found; ++range) {
                    position += DIRECTION_OFFSETS[direction];
                    if (position.x >= 0 && position.x < ResourceManager_MapSize.x && position.y >= 0 &&
                        position.y < ResourceManager_MapSize.y) {
                        if (map(position.x, position.y) == 2) {
                            spot_found = true;
                        }
                    }
                }
            }

            if (spot_found) {
                break;
            }
        }
    }

    if (spot_found) {
        PopulateMap(map, m_team);

        SmartPointer<Continent> continent(new (std::nothrow) Continent(map, 3, position, 0));

        result = FindBridgePath(map, 3) || FindBridgePath(map, 4);

    } else {
        AILOG_LOG(log, "No starting point found.");

        result = false;
    }

    return result;
}

void TaskCreateBuilding::MarkBridgeAreas(AccessMap& map, uint16_t team) {
    int16_t** damage_potential_map;

    AILOG(log, "Marking bridge areas.");

    auto world = ResourceManager_GetActiveWorld();

    for (int32_t y = 0; y < ResourceManager_MapSize.y; ++y) {
        for (int32_t x = 0; x < ResourceManager_MapSize.x; ++x) {
            switch (world->GetSurfaceType(x, y)) {
                case SURFACE_TYPE_LAND: {
                    map(x, y) = 2;
                } break;

                case SURFACE_TYPE_WATER:
                case SURFACE_TYPE_COAST: {
                    map(x, y) = 1;
                } break;

                default: {
                    map(x, y) = 0;
                } break;
            }
        }
    }

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if ((*it).GetUnitType() != CNCT_4W) {
            Rect bounds;

            (*it).GetBounds(&bounds);

            for (int32_t x = bounds.ulx; x < bounds.lrx; ++x) {
                for (int32_t y = bounds.uly; y < bounds.lry; ++y) {
                    map(x, y) = 4;
                }
            }
        }
    }

    damage_potential_map = AiPlayer_Teams[team].GetDamagePotentialMap(ENGINEER, CAUTION_LEVEL_AVOID_ALL_DAMAGE);

    for (int32_t x = 0; x < ResourceManager_MapSize.x; ++x) {
        for (int32_t y = 0; y < ResourceManager_MapSize.y; ++y) {
            if (damage_potential_map[x][y] > 0) {
                map(x, y) = 0;
            }
        }
    }

    for (auto it = TaskManager.GetTaskList().Begin(), it_end = TaskManager.GetTaskList().End(); it != it_end; ++it) {
        if ((*it).GetTeam() == team && (*it).GetType() == TaskType_TaskCreateBuilding) {
            Rect bounds;
            TaskCreateBuilding* create_building_task = dynamic_cast<TaskCreateBuilding*>(it->Get());

            create_building_task->GetBounds(&bounds);

            if (create_building_task->GetUnitType() != BRIDGE && create_building_task->GetUnitType() != WTRPLTFM &&
                create_building_task->GetUnitType() != CNCT_4W) {
                for (int32_t x = bounds.ulx; x < bounds.lrx; ++x) {
                    for (int32_t y = bounds.uly; y < bounds.lry; ++y) {
                        map(x, y) = 4;
                    }
                }
            }
        }
    }
}

void TaskCreateBuilding::PopulateMap(AccessMap& map, uint16_t team) {
    const ResourceID bridge_builder_type = Builder_GetBuilderType(team, BRIDGE);
    std::vector<uint8_t> cells(ResourceManager_MapSize.x * ResourceManager_MapSize.y, 1);

    for (auto it = UnitsManager_GroundCoverUnits.Begin(), it_end = UnitsManager_GroundCoverUnits.End(); it != it_end;
         ++it) {
        if ((*it).GetUnitType() == BRIDGE && (*it).IsVisibleToTeam(team)) {
            map((*it).grid_x, (*it).grid_y) = 2;

        } else if ((*it).GetUnitType() == WTRPLTFM && (*it).IsVisibleToTeam(team) &&
                   map((*it).grid_x, (*it).grid_y) == 1) {
            // a water platform is crossed like a bridge and takes no bridge
            map((*it).grid_x, (*it).grid_y) = 2;
        }
    }

    for (auto it = TaskManager.GetTaskList().Begin(), it_end = TaskManager.GetTaskList().End(); it != it_end; ++it) {
        if ((*it).GetTeam() == team && (*it).GetType() == TaskType_TaskCreateBuilding) {
            Rect bounds;
            TaskCreateBuilding* create_building_task = dynamic_cast<TaskCreateBuilding*>(it->Get());

            create_building_task->GetBounds(&bounds);

            if (create_building_task->GetUnitType() == BRIDGE || create_building_task->GetUnitType() == WTRPLTFM) {
                if (map(bounds.ulx, bounds.uly) == 1) {
                    map(bounds.ulx, bounds.uly) = 2;
                }
            }
        }
    }

    if (bridge_builder_type != INVALID_ID) {
        AiPlayer_Teams[team].GetReachMap(bridge_builder_type).ClearUnreachedCells(cells, nullptr);
    }

    for (int32_t y = 0; y < ResourceManager_MapSize.y; ++y) {
        for (int32_t x = 0; x < ResourceManager_MapSize.x; ++x) {
            const int32_t cell = y * ResourceManager_MapSize.x + x;

            if ((ResourceManager_CargoMap[cell] & 0x1F) >= 8 || !cells[cell]) {
                if (map(x, y) == 1) {
                    map(x, y) = 0;
                }
            }
        }
    }
}

bool TaskCreateBuilding::FindBridgePath(AccessMap& map, int32_t value) {
    Point position;
    Point start_position;
    bool is_found = false;
    uint16_t bridge_priority;
    uint16_t bridge_count;
    Rect bounds;
    int32_t range_limit;
    int32_t direction2;

    AILOG(log, "Find bridge path.");

    GetBounds(&bounds);

    range_limit = bounds.lrx - bounds.ulx + 1;

    position.x = bounds.ulx - 1;
    position.y = bounds.lry;

    bridge_count = SHRT_MAX;

    for (int32_t direction = 0; direction < 8; direction += 2) {
        for (int32_t range = 0; range < range_limit; ++range) {
            position += DIRECTION_OFFSETS[direction];

            if (position.x >= 0 && position.x < ResourceManager_MapSize.x && position.y >= 0 &&
                position.y < ResourceManager_MapSize.y) {
                if (map(position.x, position.y) == value) {
                    AILOG_LOG(log, "Unit is already connected.");

                    return true;

                } else if (SearchPathStep(map, position, &direction2, &bridge_count, value)) {
                    start_position = position;

                    is_found = true;

                    AILOG_LOG(log, "Found: start point [{},{}], {} bridges.", position.x + 1, position.y + 1,
                              bridge_count);
                }
            }
        }
    }

    bridge_priority = GetPriority() - TASK_PRIORITY_OFFSET_BRIDGE;

    if (unit_type != LIGHTPLT && unit_type != LANDPLT && unit_type != DEPOT && unit_type != TRAINHAL) {
        bridge_priority = TASK_PRIORITY_BRIDGE_BASE;
    }

    if (is_found) {
        SmartPointer<TaskCreateBuilding> create_building_task;

        position = start_position;

        while (bridge_count > 0) {
            if (map(position.x, position.y) == 1) {
                AILOG_LOG(log, "Create bridge at [{},{}].", position.x + 1, position.y + 1);

                create_building_task = new (std::nothrow)
                    TaskCreateBuilding(this, bridge_priority + bridge_count, BRIDGE, position, &*manager);

                tasks.PushBack(*create_building_task);

                if (manager) {
                    manager->AddCreateOrder(&*create_building_task);

                } else {
                    AILOG_LOG(log, "No building manager!");

                    TaskManager.AppendTask(*create_building_task);
                }
            }

            position += DIRECTION_OFFSETS[direction2];

            SearchPathStep(map, position, &direction2, &bridge_count, value);
        }

    } else {
        AILOG_LOG(log, "No connection found.");
    }

    return is_found;
}

bool TaskCreateBuilding::SearchPathStep(AccessMap& map, Point position, int32_t* direction, uint16_t* best_unit_count,
                                        int32_t value) {
    Point site1;
    Point site2;
    Point site3;
    bool result = false;
    uint16_t unit_count;
    bool is_found;

    for (int32_t local_direction = 0; local_direction < 8; local_direction += 2) {
        unit_count = 0;
        is_found = false;

        site1 = position;
        site2 = position;
        site3 = position;

        site2 += DIRECTION_OFFSETS[(local_direction + 2) & 7];
        site3 += DIRECTION_OFFSETS[(local_direction + 6) & 7];

        if (site2.x < 0 || site2.x >= ResourceManager_MapSize.x || site2.y < 0 ||
            site2.y >= ResourceManager_MapSize.y) {
            site2 = site1;
        }

        if (site3.x < 0 || site3.x >= ResourceManager_MapSize.x || site3.y < 0 ||
            site3.y >= ResourceManager_MapSize.y) {
            site3 = site1;
        }

        while (site1.x >= 0 && site1.x < ResourceManager_MapSize.x && site1.y >= 0 &&
               site1.y < ResourceManager_MapSize.y && unit_count < *best_unit_count) {
            if (map(site1.x, site1.y) == value || map(site2.x, site2.y) == value || map(site3.x, site3.y) == value) {
                is_found = true;
                break;
            }

            if (map(site1.x, site1.y) == 1) {
                ++unit_count;
            }

            if (map(site1.x, site1.y) == 0) {
                break;
            }

            site1 += DIRECTION_OFFSETS[local_direction];
            site2 += DIRECTION_OFFSETS[local_direction];
            site3 += DIRECTION_OFFSETS[local_direction];
        }

        if (is_found) {
            result = true;

            *direction = local_direction;
            *best_unit_count = unit_count;
        }
    }

    return result;
}

bool TaskCreateBuilding::HasCommittedToSite() {
    bool result;

    if (unit_type == CNCT_4W || unit_type == WTRPLTFM || unit_type == BRIDGE || unit_type == MININGST) {
        result = true;

    } else if (op_state == CREATE_BUILDING_STATE_SITE_BLOCKED || op_state == CREATE_BUILDING_STATE_EVALUTING_SITE) {
        result = false;

    } else if (op_state >= CREATE_BUILDING_STATE_MOVING_TO_SITE || tasks.GetCount() || needs_water_platforms) {
        result = true;

    } else {
        result = false;
    }

    return result;
}

bool TaskCreateBuilding_IsMorePowerNeeded(uint16_t team) {
    bool result;
    int32_t consumption_rate = 0;

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if ((*it).team == team) {
            consumption_rate += Cargo_GetPowerConsumptionRate((*it).GetUnitType());
        }
    }

    if (consumption_rate > 0) {
        for (auto it = TaskManager.GetTaskList().Begin(), it_end = TaskManager.GetTaskList().End(); it != it_end;
             ++it) {
            if ((*it).GetTeam() == team && (*it).GetType() == TaskType_TaskCreateBuilding) {
                TaskCreateBuilding* create_building_Task = dynamic_cast<TaskCreateBuilding*>(it->Get());

                if (create_building_Task->IsActivelyBuilding()) {
                    consumption_rate += Cargo_GetPowerConsumptionRate(create_building_Task->GetUnitType());
                }
            }
        }

        result = consumption_rate > 0;

    } else {
        result = false;
    }

    return result;
}

bool TaskCreateBuilding_IsMoreLifeNeeded(uint16_t team) {
    bool result;
    int32_t consumption_rate = 0;

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if ((*it).team == team) {
            consumption_rate += Cargo_GetLifeConsumptionRate((*it).GetUnitType());
        }
    }

    if (consumption_rate > 0) {
        for (auto it = TaskManager.GetTaskList().Begin(), it_end = TaskManager.GetTaskList().End(); it != it_end;
             ++it) {
            if ((*it).GetTeam() == team && (*it).GetType() == TaskType_TaskCreateBuilding) {
                TaskCreateBuilding* create_building_Task = dynamic_cast<TaskCreateBuilding*>(it->Get());

                if (create_building_Task->IsActivelyBuilding()) {
                    consumption_rate += Cargo_GetLifeConsumptionRate(create_building_Task->GetUnitType());
                }
            }
        }

        result = consumption_rate > 0;

    } else {
        result = false;
    }

    return result;
}

bool TaskCreateBuilding_IsMoreFuelReservesNeeded(uint16_t team) {
    int32_t fuel_reserves = 0;

    for (auto it = UnitsManager_StationaryUnits.Begin(), it_end = UnitsManager_StationaryUnits.End(); it != it_end;
         ++it) {
        if ((*it).team == team && (*it).GetUnitType() == FDUMP) {
            fuel_reserves += (*it).storage;
        }
    }

    return fuel_reserves < 10;
}

int32_t TaskCreateBuilding_DetermineMapSurfaceRequirements(ResourceID unit_type, Point site) {
    Rect bounds;
    bool water_present;
    bool land_present;
    bool coast_present;
    int32_t result;
    const auto& base_unit = ResourceManager_GetUnit(unit_type);

    rect_init(&bounds, site.x, site.y, site.x + 1, site.y + 1);

    water_present = false;
    land_present = false;
    coast_present = false;

    if (base_unit.GetFlags() & BUILDING) {
        ++bounds.lrx;
        ++bounds.lry;
    }

    if (bounds.ulx >= 0 && bounds.uly >= 0 && bounds.lrx <= ResourceManager_MapSize.x &&
        bounds.lry <= ResourceManager_MapSize.y) {
        for (int32_t x = bounds.ulx; x < bounds.lrx; ++x) {
            for (int32_t y = bounds.uly; y < bounds.lry; ++y) {
                switch (Access_GetModifiedSurfaceType(x, y)) {
                    case SURFACE_TYPE_LAND: {
                        land_present = true;
                    } break;

                    case SURFACE_TYPE_WATER: {
                        water_present = true;
                    } break;

                    case SURFACE_TYPE_COAST: {
                        coast_present = true;
                    } break;

                    default: {
                        return 0;
                    } break;
                }
            }
        }

        if (!(base_unit.GetLandType() & SURFACE_TYPE_LAND) && land_present) {
            result = 0;

        } else if (!(base_unit.GetLandType() & SURFACE_TYPE_WATER) && water_present) {
            result = 2;

        } else if (!(base_unit.GetLandType() & SURFACE_TYPE_COAST) && coast_present) {
            result = 2;

        } else {
            result = 1;
        }

    } else {
        result = 0;
    }

    return result;
}
