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

#include "order_log.hpp"

#if !defined(NDEBUG)

#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <cinttypes>
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <iterator>
#include <system_error>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "game_manager.hpp"
#include "hash.hpp"
#include "logwriter.hpp"
#include "order_gate.hpp"
#include "resource_manager.hpp"
#include "resourcetable.hpp"
#include "settings.hpp"
#include "unitinfo.hpp"
#include "units_manager.hpp"
#include "world.hpp"

/* order_log.txt holds one record per line. Fields are tab separated decimal numbers unless noted, lines starting
 * with # are comments. The header names the orders, order states, unit types and anomaly kinds.
 *
 * S tick turn play_mode team_type...  a game started or was loaded, followed by its baseline anomalies
 * E tick turn                          the game ended or a loaded save replaced it
 * T tick turn active_team units        the turn or the active team changed
 * X tick id type team order0 state0 order1 state1 prior_order prior_state parent hits writer depth status
 *                                      order, order state or status changed between two ticks, movement steps
 *                                      excluded, at most 64 per unit and turn
 * H turn order0 state0 order1 state1 writer count
 *                                      transitions since the previous H block, movement steps included
 * C tick id type team0 team1           the unit changed teams between two ticks, a steal or a capture
 * A tick kind baseline id a b          an anomaly, reported once per kind and unit, followed by U and R records
 * U id type team grid_x grid_y order state prior_order prior_state parent hits storage pins in_transit flags x y
 *   angle moved last_target_x last_target_y depth status
 *                                      x y is the pixel position, last_target the target cell of the last step
 * R id tick order0 state0 order1 state1 writer
 *                                      the last transitions of a unit, oldest first
 * Q tick id type team order0 state0 phase request order1 state1 parent writer depth status
 *                                      the order model's table refuses a request that the order system carries out all
 *                                      the same, the first refusal of its kind in a turn
 * G turn phase request order0 state0 order1 state1 writer count
 *                                      refusals since the previous G block, one line per kind
 *
 * phase and request are the row and the column of the order model's table, order0 and state0 the order on top that
 * the request found, order1 and state1 the order that it asks for.
 *
 * depth is the number of orders that wait beneath the current one on the unit's order stack, prior_order and
 * prior_state are the one right beneath it, await when none waits.
 *
 * A tick ends when the outermost UnitsManager_ProcessOrders() call returns. writer is the hexadecimal return
 * address of the outermost order API call or order setter that wrote the unit last in the tick, 0 when the write
 * bypassed the hooked functions. The anchor comment gives the runtime address of OrderLog_GameStart() to relocate
 * writer addresses for addr2line. flags and status are hexadecimal, status holds the status bits of the unit (1
 * sentry, 2 power, 4 disabled, 8 build stopped by the owner, 10 build stopped by the economy). parent is -1 without
 * a parent. The unit lists of the LISTED_TWICE kind are 0 mobile land and sea, 1 mobile air, 2 stationary, 3 ground
 * cover, 4 particles.
 *
 * ai_log.txt starts the entries of each tick with a "# tick N" line, N matching the records of that tick here.
 */

static constexpr uint32_t ORDER_LOG_HISTORY_DEPTH = 16;
static constexpr uint32_t ORDER_LOG_UNIT_TURN_LINES = 64;
static constexpr uint32_t ORDER_LOG_STALL_TICKS = 2400;
static constexpr uint32_t ORDER_LOG_QUEUE_STALL_TICKS = 1200;
static constexpr uint32_t ORDER_LOG_STALE_PIN_TICKS = 240;
static constexpr uint32_t ORDER_LOG_PARENT_CHECK_TICKS = 8;
static constexpr uint32_t ORDER_LOG_ANOMALY_LIMIT = 20000;
static constexpr uint64_t ORDER_LOG_BULK_LIMIT = 256ull * 1024ull * 1024ull;
static constexpr uint64_t ORDER_LOG_SIZE_LIMIT = 320ull * 1024ull * 1024ull;

// the order model's deepest stack: three orders beneath the current one, and a switch for its one pass
static constexpr uint32_t ORDER_LOG_MODEL_STACK_DEPTH = 4;

enum OrderLogAnomaly : uint8_t {
    ORDER_LOG_STALL,
    ORDER_LOG_QUEUE_STALL,
    ORDER_LOG_STORAGE,
    ORDER_LOG_ORPHAN_HELD,
    ORDER_LOG_ORPHAN_ENTERING,
    ORDER_LOG_ORPHAN_LANDING,
    ORDER_LOG_ORPHAN_UTILITY,
    ORDER_LOG_DANGLING_TARGET,
    ORDER_LOG_TARGET_MOVED,
    ORDER_LOG_TARGET_STORED,
    ORDER_LOG_DANGLING_PASSENGER,
    ORDER_LOG_PASSENGER_MOVED,
    ORDER_LOG_DANGLING_CLIENT,
    ORDER_LOG_PIN_NEGATIVE,
    ORDER_LOG_PIN_STALE,
    ORDER_LOG_ZOMBIE,
    ORDER_LOG_DEAD_ACTIVE,
    ORDER_LOG_GHOST_DEAD,
    ORDER_LOG_GHOST_CELL,
    ORDER_LOG_HELD_ON_MAP,
    ORDER_LOG_AIR_STACK,
    ORDER_LOG_LISTED_TWICE,
    ORDER_LOG_UNLISTED_STEP,
    ORDER_LOG_BUILD_IN_STEP,
    ORDER_LOG_DEEP_STACK,
};

static const char* const OrderLog_AnomalyNames[] = {
    "STALL",           "QUEUE_STALL",     "STORAGE",      "ORPHAN_HELD",   "ORPHAN_ENTERING",    "ORPHAN_LANDING",
    "ORPHAN_UTILITY",  "DANGLING_TARGET", "TARGET_MOVED", "TARGET_STORED", "DANGLING_PASSENGER", "PASSENGER_MOVED",
    "DANGLING_CLIENT", "PIN_NEGATIVE",    "PIN_STALE",    "ZOMBIE",        "DEAD_ACTIVE",        "GHOST_DEAD",
    "GHOST_CELL",      "HELD_ON_MAP",     "AIR_STACK",    "LISTED_TWICE",  "UNLISTED_STEP",      "BUILD_IN_STEP",
    "DEEP_STACK",
};

static const char* const OrderLog_AnomalyHelp[] = {
    "unit blocks the end of turn in one order and state, a = ticks since its last change",
    "attack queue head did not change, a = ticks, b = queue length",
    "container storage differs from its held units, a = storage, b = held units",
    "stored unit of a destroyed container",
    "unit shrinking into a destroyed container",
    "aircraft landing into a destroyed hangar",
    "tape or cones of a destroyed builder",
    "stealth action against a destroyed target",
    "stealth target is not adjacent, a = distance",
    "stealth target is stored in a container",
    "air transport lifts a destroyed unit",
    "air transport lifts a unit from another cell",
    "air transport unloads a destroyed unit",
    "negative pin count, a = pins",
    "pinned while no attack is pending, a = pins, b = quiet ticks",
    "dying unit has hits, a = hits",
    "unit without hits is not dying",
    "map hash holds a destroyed unit, a b = cell",
    "map hash holds a unit at a cell it does not occupy, a b = cell",
    "unit stored in a container is still in the map hash, a b = cell",
    "aircraft at rest shares its cell with another one, a b = cell",
    "unit is listed a second time, a = list of the first entry, b = list of the second entry",
    "unit in a step is missing from the map hash of its own cell, a b = cell",
    "unit given a build order in a step, a = order, b = state",
    "more orders wait beneath the current one than the order model allows, a = depth, b = order beneath",
};

static_assert(std::size(OrderLog_AnomalyNames) == ORDER_LOG_DEEP_STACK + 1);
static_assert(std::size(OrderLog_AnomalyHelp) == ORDER_LOG_DEEP_STACK + 1);

static const char* const OrderLog_OrderNames[] = {
    "AWAIT",
    "TRANSFORM",
    "MOVE",
    "FIRE",
    "BUILD",
    "ACTIVATE",
    "NEW_ALLOCATE",
    "POWER_ON",
    "POWER_OFF",
    "EXPLODE",
    "UNLOAD",
    "CLEAR",
    "SENTRY",
    "LAND",
    "TAKE_OFF",
    "LOAD",
    "IDLE",
    "REPAIR",
    "ORDER_17",
    "RELOAD",
    "TRANSFER",
    "CANCEL_BUILD",
    "AWAIT_SCALING",
    "AWAIT_TAPE_POSITIONING",
    "AWAIT_STEAL_UNIT",
    "AWAIT_DISABLE_UNIT",
    "DISABLE",
    "MOVE_TO_UNIT",
    "UPGRADE",
    "LAY_MINE",
    "MOVE_TO_ATTACK",
    "BUILD_STARVED",
};

static_assert(std::size(OrderLog_OrderNames) == ORDER_COUNT_MAX);

static const char* const OrderLog_StateNames[] = {
    "INIT",
    "EXECUTING_ORDER",
    "READY_TO_EXECUTE_ORDER",
    "STORE",
    "PREPARE_STORE",
    "IN_PROGRESS",
    "IN_TRANSITION",
    "ISSUING_PATH",
    "READY_TO_FIRE",
    "FIRE_IN_PROGRESS",
    "STATE_10",
    "BUILD_IN_PROGRESS",
    "PATH_REQUEST_CANCEL",
    "BUILD_CANCEL",
    "DESTROY",
    "LOADING_IN_PROGRESS",
    "FINISH_LOADING",
    "UNLOADING_IN_PROGRESS",
    "FINISH_UNLOADING",
    "FINISH_LANDING",
    "FINISH_TAKE_OFF",
    "STATE_21",
    "PROGRESS_TRANSFORMING",
    "FINISH_TRANSFORMING",
    "CLEAR_PATH",
    "SELECT_SITE",
    "BUILD_CLEARING",
    "EXPLODE",
    "MOVE_INIT",
    "MOVE_GETTING_PATH",
    "BUILDING_READY",
    "UNIT_READY",
    "EXPAND",
    "SHRINK",
    "TAPE_POSITIONING_INIT",
    "TAPE_POSITIONING_ENTER",
    "TAPE_POSITIONING_DEINIT",
    "TAPE_POSITIONING_LEAVE",
    "ELEVATE",
    "LOWER",
    "ATTACK_PENDING",
    "ATTACK_BEGINNING",
    "NEW_ORDER",
    "INACTIVE",
    "PLACING_MINES",
    "REMOVING_MINES",
    "BUILD_ABORT",
};

static_assert(std::size(OrderLog_StateNames) == ORDER_STATE_BUILD_ABORT + 1);

static const char* const OrderLog_PhaseNames[] = {
    "REST", "WORK", "SEQUENCE", "DISABLED", "HELD", "DYING",
};

static_assert(std::size(OrderLog_PhaseNames) == ORDER_PHASE_COUNT);

static const char* const OrderLog_RequestNames[] = {
    "COMMAND", "REACTION", "DEATH", "HOLD", "PARTNER", "ECONOMY", "STEP",
};

static_assert(std::size(OrderLog_RequestNames) == ORDER_REQUEST_COUNT);

struct OrderLogStep {
    uint32_t tick;
    uint8_t order[2];
    uint8_t state[2];
    uintptr_t writer;
};

struct OrderLogShadow {
    uint32_t id;
    uint16_t unit_type;
    uint16_t team;
    uint8_t order;
    uint8_t state;
    uint8_t status;
    uint8_t list_index;
    uint32_t changed_tick;
    uint32_t seen_tick;
    uint32_t quiet_pinned_ticks;
    uint32_t turn_serial;
    uint32_t turn_lines;
    uintptr_t writer;
    uint32_t step_count;
    int16_t grid_x;
    int16_t grid_y;
    bool in_transit;
    OrderLogStep steps[ORDER_LOG_HISTORY_DEPTH];
};

struct OrderLogTransition {
    uint32_t pairs;
    uintptr_t writer;

    bool operator==(const OrderLogTransition& other) const noexcept = default;
};

struct OrderLogTransitionHash {
    size_t operator()(const OrderLogTransition& key) const noexcept {
        return std::hash<uint64_t>{}((static_cast<uint64_t>(key.pairs) << 32) ^ static_cast<uint64_t>(key.writer));
    }
};

struct OrderLogRefusal {
    uint32_t pairs;
    uint8_t phase;
    uint8_t request;
    uintptr_t writer;

    bool operator==(const OrderLogRefusal& other) const noexcept = default;
};

struct OrderLogRefusalHash {
    size_t operator()(const OrderLogRefusal& key) const noexcept {
        const uint64_t kind = (static_cast<uint64_t>(key.pairs) << 16) | (static_cast<uint64_t>(key.phase) << 8) |
                              static_cast<uint64_t>(key.request);

        return std::hash<uint64_t>{}(kind ^ static_cast<uint64_t>(key.writer));
    }
};

struct OrderLogReport {
    OrderLogAnomaly kind;
    const UnitInfo* unit;

    bool operator==(const OrderLogReport& other) const noexcept = default;
};

struct OrderLogReportHash {
    size_t operator()(const OrderLogReport& key) const noexcept {
        return std::hash<const void*>{}(key.unit) ^ (static_cast<size_t>(key.kind) << 3);
    }
};

static LogWriter OrderLog_Writer;
static bool OrderLog_IsOpen;
static bool OrderLog_Enabled;
static bool OrderLog_BulkStopped;
static bool OrderLog_Stopped;
static uint64_t OrderLog_Size;
static std::thread::id OrderLog_MainThread;
static uint32_t OrderLog_Tick;
static std::atomic<uint32_t> OrderLog_TickInProgress;
static int32_t OrderLog_TickDepth;
static int32_t OrderLog_IssuerDepth;
static const void* OrderLog_Issuer;
static uint32_t OrderLog_AnomalyCount;
static int32_t OrderLog_Turn;
static int32_t OrderLog_ActiveTeam;
static uint32_t OrderLog_TurnSerial;
static const UnitInfo* OrderLog_QueueHead;
static uint32_t OrderLog_QueueHeadTick;
static bool OrderLog_AttacksQuiet;

static std::unordered_map<const UnitInfo*, OrderLogShadow> OrderLog_Shadows;
static std::unordered_map<OrderLogTransition, uint32_t, OrderLogTransitionHash> OrderLog_Transitions;
static std::unordered_map<OrderLogRefusal, uint32_t, OrderLogRefusalHash> OrderLog_Refusals;
static std::unordered_set<OrderLogReport, OrderLogReportHash> OrderLog_Reports;
static std::unordered_map<const UnitInfo*, int32_t> OrderLog_HeldUnits;
static std::vector<const UnitInfo*> OrderLog_Containers;

static SmartList<UnitInfo>* const OrderLog_UnitLists[] = {&UnitsManager_MobileLandSeaUnits,
                                                          &UnitsManager_MobileAirUnits, &UnitsManager_StationaryUnits,
                                                          &UnitsManager_GroundCoverUnits, &UnitsManager_ParticleUnits};

static void OrderLog_Line(bool is_bulk, const char* format, ...) noexcept {
    if (!OrderLog_IsOpen || OrderLog_Stopped || (is_bulk && OrderLog_BulkStopped)) {
        return;
    }

    char buffer[512];
    va_list args;

    va_start(args, format);
    int32_t length = vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);

    if (length <= 0) {
        return;
    }

    length = std::min<int32_t>(length, sizeof(buffer) - 1);

    OrderLog_Writer.Write(std::string_view(buffer, length));

    OrderLog_Size += length;

    if (!OrderLog_BulkStopped && OrderLog_Size >= ORDER_LOG_BULK_LIMIT) {
        OrderLog_BulkStopped = true;

        OrderLog_Writer.Write("# size limit reached, X and H records stop\n");
    }

    if (OrderLog_Size >= ORDER_LOG_SIZE_LIMIT) {
        OrderLog_Stopped = true;

        OrderLog_Writer.Write("# size limit reached, all records stop\n");
    }
}

static bool OrderLog_Open() noexcept {
    /* the writer thread creates the file and reports when it cannot */
    OrderLog_Writer.Open((ResourceManager_FilePathGamePref / "order_log.txt").lexically_normal(),
                         (ResourceManager_FilePathGamePref / "order_log.prev.txt").lexically_normal(), true);

    OrderLog_IsOpen = true;
    OrderLog_Size = 0;
    OrderLog_BulkStopped = false;
    OrderLog_Stopped = false;

    OrderLog_Line(false, "# max-port order log, format 2\n");
    OrderLog_Line(false, "# S tick turn play_mode team_type...\n");
    OrderLog_Line(false, "# W world map_width map_height\n");
    OrderLog_Line(false, "# E tick turn\n");
    OrderLog_Line(false, "# T tick turn active_team units\n");
    OrderLog_Line(false,
                  "# X tick id type team order0 state0 order1 state1 prior_order prior_state parent hits writer depth "
                  "status\n");
    OrderLog_Line(false, "# H turn order0 state0 order1 state1 writer count\n");
    OrderLog_Line(false, "# C tick id type team0 team1\n");
    OrderLog_Line(false, "# A tick kind baseline id a b\n");
    OrderLog_Line(false,
                  "# U id type team grid_x grid_y order state prior_order prior_state parent hits storage pins "
                  "in_transit flags x y angle moved last_target_x last_target_y depth status\n");
    OrderLog_Line(false, "# R id tick order0 state0 order1 state1 writer\n");
    OrderLog_Line(false,
                  "# Q tick id type team order0 state0 phase request order1 state1 parent writer depth status\n");
    OrderLog_Line(false, "# G turn phase request order0 state0 order1 state1 writer count\n");
    OrderLog_Line(false, "# X skips movement steps and stops after %u per unit and turn, H counts every transition\n",
                  ORDER_LOG_UNIT_TURN_LINES);
    OrderLog_Line(false, "# Q shows the first refusal of its kind in a turn, G counts every refusal\n");
    OrderLog_Line(false, "# depth counts the orders beneath the current one, prior_order is the one right beneath\n");
    OrderLog_Line(false, "# anchor %" PRIxPTR "\n", reinterpret_cast<uintptr_t>(&OrderLog_GameStart));

    for (uint32_t i = 0; i < std::size(OrderLog_OrderNames); ++i) {
        OrderLog_Line(false, "# order %u %s\n", i, OrderLog_OrderNames[i]);
    }

    for (uint32_t i = 0; i < std::size(OrderLog_StateNames); ++i) {
        OrderLog_Line(false, "# state %u %s\n", i, OrderLog_StateNames[i]);
    }

    for (uint32_t i = 0; i < std::size(OrderLog_PhaseNames); ++i) {
        OrderLog_Line(false, "# phase %u %s\n", i, OrderLog_PhaseNames[i]);
    }

    for (uint32_t i = 0; i < std::size(OrderLog_RequestNames); ++i) {
        OrderLog_Line(false, "# request %u %s\n", i, OrderLog_RequestNames[i]);
    }

    for (uint32_t i = UNIT_START; i < UNIT_END; ++i) {
        OrderLog_Line(false, "# type %u %s\n", i, ResourceManager_ResourceIdList[i]);
    }

    for (uint32_t i = 0; i < std::size(OrderLog_AnomalyNames); ++i) {
        OrderLog_Line(false, "# kind %s %s\n", OrderLog_AnomalyNames[i], OrderLog_AnomalyHelp[i]);
    }

    return true;
}

static bool OrderLog_IsAlive(const UnitInfo* unit) noexcept {
    return unit->GetId() != UnitInfo::NO_ID && Hash_UnitHash[unit->GetId()] == unit;
}

static bool OrderLog_IsStored(const UnitInfo* unit) noexcept {
    return unit->GetOrder() == ORDER_IDLE &&
           (unit->GetOrderState() == ORDER_STATE_STORE || unit->GetOrderState() == ORDER_STATE_PREPARE_STORE) &&
           unit->GetParent();
}

static bool OrderLog_IsContainer(ResourceID unit_type) noexcept {
    return unit_type == DEPOT || unit_type == HANGAR || unit_type == DOCK || unit_type == BARRACKS ||
           unit_type == SEATRANS || unit_type == AIRTRANS || unit_type == CLNTRANS;
}

static bool OrderLog_IsUtility(ResourceID unit_type) noexcept {
    return unit_type == LRGTAPE || unit_type == SMLTAPE || unit_type == LRGCONES || unit_type == SMLCONES;
}

static int32_t OrderLog_GetDistance(const UnitInfo* unit, const UnitInfo* target) noexcept {
    const int32_t size = (target->flags & BUILDING) ? 2 : 1;
    const int32_t distance_x = std::max({0, target->grid_x - unit->grid_x, unit->grid_x - (target->grid_x + size - 1)});
    const int32_t distance_y = std::max({0, target->grid_y - unit->grid_y, unit->grid_y - (target->grid_y + size - 1)});

    return std::max(distance_x, distance_y);
}

static void OrderLog_WriteUnit(const UnitInfo* unit) noexcept {
    const UnitInfo* parent = unit->GetParent();

    OrderLog_Line(
        false,
        "U\t%u\t%u\t%u\t%d\t%d\t%u\t%u\t%u\t%u\t%d\t%u\t%d\t%d\t%u\t%" PRIx32 "\t%u\t%u\t%u\t%u\t%d\t%d\t%u\t%x\n",
        static_cast<uint32_t>(unit->GetId()), static_cast<uint32_t>(unit->GetUnitType()),
        static_cast<uint32_t>(unit->team), static_cast<int32_t>(unit->grid_x), static_cast<int32_t>(unit->grid_y),
        static_cast<uint32_t>(unit->GetOrder()), static_cast<uint32_t>(unit->GetOrderState()),
        static_cast<uint32_t>(unit->GetPriorOrder()), static_cast<uint32_t>(unit->GetPriorOrderState()),
        parent ? static_cast<int32_t>(parent->GetId()) : -1, static_cast<uint32_t>(unit->hits),
        static_cast<int32_t>(unit->storage), static_cast<int32_t>(unit->pin_count),
        static_cast<uint32_t>(unit->in_transit), static_cast<uint32_t>(unit->flags), static_cast<uint32_t>(unit->x),
        static_cast<uint32_t>(unit->y), static_cast<uint32_t>(unit->angle), static_cast<uint32_t>(unit->moved),
        static_cast<int32_t>(unit->last_target.x), static_cast<int32_t>(unit->last_target.y),
        unit->GetOrderStackDepth(), static_cast<uint32_t>(unit->GetStatusBits()));
}

static void OrderLog_WriteHistory(const UnitInfo* unit) noexcept {
    const auto it = OrderLog_Shadows.find(unit);

    if (it != OrderLog_Shadows.end()) {
        const OrderLogShadow& shadow = it->second;
        const uint32_t count = std::min(shadow.step_count, ORDER_LOG_HISTORY_DEPTH);

        for (uint32_t i = shadow.step_count - count; i < shadow.step_count; ++i) {
            const OrderLogStep& step = shadow.steps[i % ORDER_LOG_HISTORY_DEPTH];

            OrderLog_Line(false, "R\t%u\t%u\t%u\t%u\t%u\t%u\t%" PRIxPTR "\n", static_cast<uint32_t>(unit->GetId()),
                          step.tick, static_cast<uint32_t>(step.order[0]), static_cast<uint32_t>(step.state[0]),
                          static_cast<uint32_t>(step.order[1]), static_cast<uint32_t>(step.state[1]), step.writer);
        }
    }
}

static bool OrderLog_Report(OrderLogAnomaly kind, const UnitInfo* unit, int32_t a, int32_t b, const UnitInfo* partner,
                            bool is_baseline) noexcept {
    const bool is_reported =
        OrderLog_AnomalyCount < ORDER_LOG_ANOMALY_LIMIT && OrderLog_Reports.insert({kind, unit}).second;

    if (is_reported) {
        ++OrderLog_AnomalyCount;

        OrderLog_Line(false, "A\t%u\t%s\t%u\t%u\t%d\t%d\n", OrderLog_Tick, OrderLog_AnomalyNames[kind],
                      static_cast<uint32_t>(is_baseline), static_cast<uint32_t>(unit->GetId()), a, b);

        OrderLog_WriteUnit(unit);
        OrderLog_WriteHistory(unit);

        if (partner) {
            OrderLog_WriteUnit(partner);
            OrderLog_WriteHistory(partner);
        }
    }

    return is_reported;
}

/* a map hash entry on a cell the unit does not stand on blocks that cell for good, and the path search does not see
 * it, so a debug run stops at the first new one
 */
static void OrderLog_ReportGhost(OrderLogAnomaly kind, const UnitInfo* unit, int32_t grid_x, int32_t grid_y,
                                 bool is_baseline) noexcept {
    const bool is_new_ghost_in_map_hash = OrderLog_Report(kind, unit, grid_x, grid_y, nullptr, is_baseline) &&
                                          !is_baseline;

    SDL_assert(!is_new_ghost_in_map_hash);
}

static bool OrderLog_IsStepOrder(uint8_t order, uint8_t state) noexcept {
    return (order == ORDER_MOVE || order == ORDER_MOVE_TO_UNIT || order == ORDER_MOVE_TO_ATTACK ||
            order == ORDER_BUILD) &&
           state == ORDER_STATE_IN_TRANSITION;
}

/* a step is under way while the unit's order, or an order it returns to, moves it, and a dying unit keeps the in
 * transit entry of its step until its removal; an order that cuts into a step for good leaves that entry behind
 */
static bool OrderLog_IsStepping(const UnitInfo* unit) noexcept {
    bool result =
        OrderLog_IsStepOrder(unit->GetOrder(), unit->GetOrderState()) || unit->GetOrderState() == ORDER_STATE_DESTROY;

    for (uint32_t i = 0; i < unit->GetOrderStackDepth() && !result; ++i) {
        const UnitInfo::OrderEntry& entry = unit->GetOrderEntry(i);

        result = OrderLog_IsStepOrder(entry.order, entry.state);
    }

    return result;
}

static bool OrderLog_IsInMapHash(const UnitInfo* unit, Point cell) noexcept {
    const auto units = Hash_MapHash[cell];

    if (units) {
        for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
            if (it->Get() == unit) {
                return true;
            }
        }
    }

    return false;
}

/* a map hash entry of a mobile unit on a cell next to its own, other than the target of a step under way; a diagonal
 * step that crossed one cell edge already stands between its cells with the target's entry
 */
static bool OrderLog_FindGhostCell(const UnitInfo* unit, Point* cell) noexcept {
    const bool is_stepping = OrderLog_IsStepping(unit);

    for (int32_t offset_y = -1; offset_y <= 1; ++offset_y) {
        for (int32_t offset_x = -1; offset_x <= 1; ++offset_x) {
            const Point position(unit->grid_x + offset_x, unit->grid_y + offset_y);

            if ((offset_x == 0 && offset_y == 0) || position.x < 0 || position.x >= ResourceManager_MapSize.x ||
                position.y < 0 || position.y >= ResourceManager_MapSize.y ||
                (is_stepping && position == unit->last_target)) {
                continue;
            }

            if (OrderLog_IsInMapHash(unit, position)) {
                *cell = position;

                return true;
            }
        }
    }

    return false;
}

/* the cells of a mobile unit are checked in every tick in which it moved, stepped or changed its order, so a ghost
 * shows in the tick that made it; a unit in a step that is missing from its own cell is reported without a stop, so
 * a later ghost of the unit can be traced back to its step
 */
static void OrderLog_CheckCells(const UnitInfo* unit, OrderLogShadow& shadow) noexcept {
    if ((unit->flags & (MOBILE_LAND_UNIT | MOBILE_SEA_UNIT | MOBILE_AIR_UNIT)) && unit->GetId() != UnitInfo::NO_ID &&
        (unit->in_transit || shadow.in_transit || shadow.grid_x != unit->grid_x || shadow.grid_y != unit->grid_y ||
         shadow.changed_tick == OrderLog_Tick)) {
        const Point position(unit->grid_x, unit->grid_y);
        Point cell;

        if (OrderLog_FindGhostCell(unit, &cell)) {
            OrderLog_ReportGhost(ORDER_LOG_GHOST_CELL, unit, cell.x, cell.y, false);
        }

        if (OrderLog_IsStepOrder(unit->GetOrder(), unit->GetOrderState()) && !OrderLog_IsInMapHash(unit, position)) {
            OrderLog_Report(ORDER_LOG_UNLISTED_STEP, unit, position.x, position.y, nullptr, false);
        }
    }

    shadow.grid_x = unit->grid_x;
    shadow.grid_y = unit->grid_y;
    shadow.in_transit = unit->in_transit;
}

static OrderLogShadow& OrderLog_Track(const UnitInfo* unit, bool* is_new) noexcept {
    OrderLogShadow& shadow = OrderLog_Shadows[unit];

    /* a destroyed unit's memory can be reused by a new unit */
    *is_new = shadow.seen_tick == 0 || shadow.id != unit->GetId() || shadow.unit_type != unit->GetUnitType();

    if (*is_new) {
        shadow = OrderLogShadow{};
        shadow.id = unit->GetId();
        shadow.unit_type = unit->GetUnitType();
        shadow.team = unit->team;
        shadow.order = unit->GetOrder();
        shadow.state = unit->GetOrderState();
        shadow.status = unit->GetStatusBits();
        shadow.changed_tick = OrderLog_Tick;
        shadow.grid_x = unit->grid_x;
        shadow.grid_y = unit->grid_y;
        shadow.in_transit = unit->in_transit;
    }

    return shadow;
}

static void OrderLog_RecordTransition(const UnitInfo* unit, OrderLogShadow& shadow) noexcept {
    const uint8_t order = unit->GetOrder();
    const uint8_t state = unit->GetOrderState();
    const OrderLogStep step{OrderLog_Tick, {shadow.order, order}, {shadow.state, state}, shadow.writer};
    const uint32_t pairs = (static_cast<uint32_t>(shadow.order) << 24) | (static_cast<uint32_t>(shadow.state) << 16) |
                           (static_cast<uint32_t>(order) << 8) | state;

    /* movement alternates two states on every step, those are only counted */
    const bool is_step =
        shadow.order == order && ((shadow.state == ORDER_STATE_IN_PROGRESS && state == ORDER_STATE_IN_TRANSITION) ||
                                  (shadow.state == ORDER_STATE_IN_TRANSITION && state == ORDER_STATE_IN_PROGRESS));

    shadow.steps[shadow.step_count % ORDER_LOG_HISTORY_DEPTH] = step;
    ++shadow.step_count;

    ++OrderLog_Transitions[{pairs, shadow.writer}];

    if (shadow.turn_serial != OrderLog_TurnSerial) {
        shadow.turn_serial = OrderLog_TurnSerial;
        shadow.turn_lines = 0;
    }

    /* a unit that cycles its orders, for example retrying a blocked path, is only counted after its budget */
    if (!is_step && shadow.turn_lines < ORDER_LOG_UNIT_TURN_LINES) {
        ++shadow.turn_lines;

        const UnitInfo* parent = unit->GetParent();

        OrderLog_Line(true, "X\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%d\t%u\t%" PRIxPTR "\t%u\t%x\n", OrderLog_Tick,
                      static_cast<uint32_t>(unit->GetId()), static_cast<uint32_t>(unit->GetUnitType()),
                      static_cast<uint32_t>(unit->team), static_cast<uint32_t>(shadow.order),
                      static_cast<uint32_t>(shadow.state), static_cast<uint32_t>(order), static_cast<uint32_t>(state),
                      static_cast<uint32_t>(unit->GetPriorOrder()), static_cast<uint32_t>(unit->GetPriorOrderState()),
                      parent ? static_cast<int32_t>(parent->GetId()) : -1, static_cast<uint32_t>(unit->hits),
                      shadow.writer, unit->GetOrderStackDepth(), static_cast<uint32_t>(unit->GetStatusBits()));
    }

    shadow.order = order;
    shadow.state = state;
    shadow.status = unit->GetStatusBits();
    shadow.changed_tick = OrderLog_Tick;
}

static void OrderLog_CheckUnit(const UnitInfo* unit, OrderLogShadow& shadow, bool is_baseline) noexcept {
    const auto order = unit->GetOrder();
    const auto state = unit->GetOrderState();
    const UnitInfo* parent = unit->GetParent();

    /* utilities like tapes are selectable but have no hits by design */
    if ((unit->flags & SELECTABLE) && unit->GetBaseValues()->GetAttribute(ATTRIB_HITS) > 0) {
        if (state == ORDER_STATE_DESTROY && unit->hits > 0) {
            OrderLog_Report(ORDER_LOG_ZOMBIE, unit, unit->hits, 0, nullptr, is_baseline);

        } else if (unit->hits == 0 && order != ORDER_EXPLODE && state != ORDER_STATE_DESTROY) {
            OrderLog_Report(ORDER_LOG_DEAD_ACTIVE, unit, 0, 0, nullptr, is_baseline);
        }
    }

    /* the unit hash lookup makes the parent checks the costliest part of the scan, a lasting fault shows every few
     * ticks as well
     */
    const bool check_parent = parent && (is_baseline || OrderLog_Tick % ORDER_LOG_PARENT_CHECK_TICKS == 0);

    if (check_parent && !OrderLog_IsAlive(parent)) {
        if (OrderLog_IsStored(unit)) {
            OrderLog_Report(ORDER_LOG_ORPHAN_HELD, unit, parent->GetId(), 0, parent, is_baseline);

        } else if (unit->IsEnteringContainer()) {
            OrderLog_Report(ORDER_LOG_ORPHAN_ENTERING, unit, parent->GetId(), 0, parent, is_baseline);

        } else if (order == ORDER_LAND) {
            OrderLog_Report(ORDER_LOG_ORPHAN_LANDING, unit, parent->GetId(), 0, parent, is_baseline);

        } else if (order == ORDER_AWAIT_STEAL_UNIT || order == ORDER_AWAIT_DISABLE_UNIT) {
            OrderLog_Report(ORDER_LOG_DANGLING_TARGET, unit, parent->GetId(), 0, parent, is_baseline);

        } else if (order == ORDER_LOAD) {
            OrderLog_Report(ORDER_LOG_DANGLING_PASSENGER, unit, parent->GetId(), 0, parent, is_baseline);

        } else if (order == ORDER_UNLOAD) {
            OrderLog_Report(ORDER_LOG_DANGLING_CLIENT, unit, parent->GetId(), 0, parent, is_baseline);

        } else if (OrderLog_IsUtility(unit->GetUnitType())) {
            OrderLog_Report(ORDER_LOG_ORPHAN_UTILITY, unit, parent->GetId(), 0, parent, is_baseline);
        }

    } else if (check_parent) {
        if (order == ORDER_AWAIT_STEAL_UNIT || order == ORDER_AWAIT_DISABLE_UNIT) {
            if (OrderLog_IsStored(parent)) {
                OrderLog_Report(ORDER_LOG_TARGET_STORED, unit, parent->GetId(), 0, parent, is_baseline);

            } else if (OrderLog_GetDistance(unit, parent) > 1) {
                OrderLog_Report(ORDER_LOG_TARGET_MOVED, unit, OrderLog_GetDistance(unit, parent), 0, parent,
                                is_baseline);
            }

        } else if (order == ORDER_LOAD && state == ORDER_STATE_LOADING_IN_PROGRESS &&
                   (parent->grid_x != unit->grid_x || parent->grid_y != unit->grid_y)) {
            OrderLog_Report(ORDER_LOG_PASSENGER_MOVED, unit, parent->grid_x, parent->grid_y, parent, is_baseline);
        }
    }

    if (unit->pin_count < 0) {
        OrderLog_Report(ORDER_LOG_PIN_NEGATIVE, unit, unit->pin_count, 0, nullptr, is_baseline);
    }

    if (unit->GetOrderStackDepth() > ORDER_LOG_MODEL_STACK_DEPTH) {
        OrderLog_Report(ORDER_LOG_DEEP_STACK, unit, unit->GetOrderStackDepth(), unit->GetPriorOrder(), nullptr,
                        is_baseline);
    }

    if (!is_baseline) {
        if (unit->pin_count > 0 && OrderLog_AttacksQuiet) {
            if (++shadow.quiet_pinned_ticks >= ORDER_LOG_STALE_PIN_TICKS) {
                OrderLog_Report(ORDER_LOG_PIN_STALE, unit, unit->pin_count, shadow.quiet_pinned_ticks, nullptr, false);
            }

        } else {
            shadow.quiet_pinned_ticks = 0;
        }

        if (unit->IsBlockingEndTurn() && OrderLog_Tick - shadow.changed_tick >= ORDER_LOG_STALL_TICKS) {
            OrderLog_Report(ORDER_LOG_STALL, unit, OrderLog_Tick - shadow.changed_tick, 0, nullptr, false);
        }
    }
}

static void OrderLog_CheckContainers(bool is_baseline) noexcept {
    for (const UnitInfo* container : OrderLog_Containers) {
        const auto it = OrderLog_HeldUnits.find(container);
        const int32_t held_units = (it != OrderLog_HeldUnits.end()) ? it->second : 0;

        if (container->storage != held_units) {
            OrderLog_Report(ORDER_LOG_STORAGE, container, container->storage, held_units, nullptr, is_baseline);
        }
    }
}

static void OrderLog_CheckMapHash(bool is_baseline) noexcept {
    for (int32_t grid_y = 0; grid_y < ResourceManager_MapSize.y; ++grid_y) {
        for (int32_t grid_x = 0; grid_x < ResourceManager_MapSize.x; ++grid_x) {
            const auto units = Hash_MapHash[Point(grid_x, grid_y)];

            if (units) {
                const UnitInfo* aircraft = nullptr;

                for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
                    const UnitInfo* unit = it->Get();

                    if (unit->GetId() == UnitInfo::NO_ID) {
                        continue;
                    }

                    if (!OrderLog_IsAlive(unit)) {
                        OrderLog_ReportGhost(ORDER_LOG_GHOST_DEAD, unit, grid_x, grid_y, is_baseline);

                    } else if (OrderLog_IsStored(unit) && OrderLog_IsContainer(unit->GetParent()->GetUnitType())) {
                        /* a factory keeps its finished unit on the map, a container takes it off */
                        OrderLog_Report(ORDER_LOG_HELD_ON_MAP, unit, grid_x, grid_y, unit->GetParent(), is_baseline);

                    } else if (!unit->in_transit || !OrderLog_IsStepping(unit)) {
                        const int32_t size = (unit->flags & BUILDING) ? 2 : 1;

                        if (grid_x < unit->grid_x || grid_x >= unit->grid_x + size || grid_y < unit->grid_y ||
                            grid_y >= unit->grid_y + size) {
                            OrderLog_ReportGhost(ORDER_LOG_GHOST_CELL, unit, grid_x, grid_y, is_baseline);

                        } else if ((unit->flags & MOBILE_AIR_UNIT) && !unit->IsBlockingEndTurn()) {
                            /* aircraft block each other's cells, the partner is the first one at rest there */
                            if (aircraft) {
                                OrderLog_Report(ORDER_LOG_AIR_STACK, unit, grid_x, grid_y, aircraft, is_baseline);

                            } else {
                                aircraft = unit;
                            }
                        }
                    }
                }
            }
        }
    }
}

static void OrderLog_FlushTransitions() noexcept {
    for (const auto& [key, count] : OrderLog_Transitions) {
        OrderLog_Line(true, "H\t%d\t%u\t%u\t%u\t%u\t%" PRIxPTR "\t%u\n", OrderLog_Turn, (key.pairs >> 24) & 0xFF,
                      (key.pairs >> 16) & 0xFF, (key.pairs >> 8) & 0xFF, key.pairs & 0xFF, key.writer, count);
    }

    OrderLog_Transitions.clear();
}

static void OrderLog_FlushRefusals() noexcept {
    for (const auto& [key, count] : OrderLog_Refusals) {
        OrderLog_Line(false, "G\t%d\t%u\t%u\t%u\t%u\t%u\t%u\t%" PRIxPTR "\t%u\n", OrderLog_Turn,
                      static_cast<uint32_t>(key.phase), static_cast<uint32_t>(key.request), (key.pairs >> 24) & 0xFF,
                      (key.pairs >> 16) & 0xFF, (key.pairs >> 8) & 0xFF, key.pairs & 0xFF, key.writer, count);
    }

    OrderLog_Refusals.clear();
}

static void OrderLog_Scan(bool is_baseline) noexcept {
    bool is_firing = false;

    OrderLog_HeldUnits.clear();
    OrderLog_Containers.clear();

    for (uint8_t list_index = 0; list_index < std::size(OrderLog_UnitLists); ++list_index) {
        SmartList<UnitInfo>* units = OrderLog_UnitLists[list_index];

        for (auto it = units->Begin(), it_end = units->End(); it != it_end; ++it) {
            const UnitInfo* unit = it->Get();
            bool is_new;
            OrderLogShadow& shadow = OrderLog_Track(unit, &is_new);

            /* the first entry of the tick did the checks, a second one would count the unit twice */
            if (!is_new && shadow.seen_tick == OrderLog_Tick) {
                OrderLog_Report(ORDER_LOG_LISTED_TWICE, unit, shadow.list_index, list_index, nullptr, is_baseline);

                continue;
            }

            if (!is_new && shadow.team != unit->team) {
                OrderLog_Line(false, "C\t%u\t%u\t%u\t%u\t%u\n", OrderLog_Tick, static_cast<uint32_t>(unit->GetId()),
                              static_cast<uint32_t>(unit->GetUnitType()), static_cast<uint32_t>(shadow.team),
                              static_cast<uint32_t>(unit->team));

                shadow.team = unit->team;
            }

            if (!is_new && (shadow.order != unit->GetOrder() || shadow.state != unit->GetOrderState() ||
                            shadow.status != unit->GetStatusBits())) {
                OrderLog_RecordTransition(unit, shadow);
            }

            shadow.writer = 0;
            shadow.seen_tick = OrderLog_Tick;
            shadow.list_index = list_index;

            if (unit->GetOrder() == ORDER_FIRE) {
                is_firing = true;
            }

            if (unit->GetOrder() == ORDER_IDLE && unit->GetParent()) {
                ++OrderLog_HeldUnits[unit->GetParent()];
            }

            if (OrderLog_IsContainer(unit->GetUnitType())) {
                OrderLog_Containers.push_back(unit);
            }

            OrderLog_CheckUnit(unit, shadow, is_baseline);

            if (!is_baseline) {
                OrderLog_CheckCells(unit, shadow);
            }
        }
    }

    OrderLog_CheckContainers(is_baseline);

    for (auto it = OrderLog_Shadows.begin(); it != OrderLog_Shadows.end();) {
        if (it->second.seen_tick != OrderLog_Tick) {
            it = OrderLog_Shadows.erase(it);

        } else {
            ++it;
        }
    }

    if (UnitsManager_PendingAttacks.GetCount() > 0) {
        const UnitInfo* head = UnitsManager_PendingAttacks.Begin()->Get();

        if (head != OrderLog_QueueHead) {
            OrderLog_QueueHead = head;
            OrderLog_QueueHeadTick = OrderLog_Tick;

        } else if (!is_baseline && OrderLog_Tick - OrderLog_QueueHeadTick >= ORDER_LOG_QUEUE_STALL_TICKS) {
            OrderLog_Report(ORDER_LOG_QUEUE_STALL, head, OrderLog_Tick - OrderLog_QueueHeadTick,
                            UnitsManager_PendingAttacks.GetCount(), nullptr, false);
        }

    } else {
        OrderLog_QueueHead = nullptr;
    }

    OrderLog_AttacksQuiet = UnitsManager_PendingAttacks.GetCount() == 0 && !is_firing;

    if (is_baseline) {
        OrderLog_CheckMapHash(true);

    } else if (OrderLog_Turn != GameManager_TurnCounter || OrderLog_ActiveTeam != GameManager_ActiveTurnTeam) {
        OrderLog_FlushTransitions();
        OrderLog_FlushRefusals();

        OrderLog_Turn = GameManager_TurnCounter;
        OrderLog_ActiveTeam = GameManager_ActiveTurnTeam;

        ++OrderLog_TurnSerial;

        OrderLog_Line(true, "T\t%u\t%d\t%u\t%u\n", OrderLog_Tick, OrderLog_Turn,
                      static_cast<uint32_t>(OrderLog_ActiveTeam), static_cast<uint32_t>(OrderLog_Shadows.size()));

        OrderLog_CheckMapHash(false);
    }
}

void OrderLog_GameStart() noexcept {
    OrderLog_Enabled = ResourceManager_GetSettings()->GetNumericValue("order_log") != 0;

    if (OrderLog_Enabled && (OrderLog_IsOpen || OrderLog_Open())) {
        OrderLog_MainThread = std::this_thread::get_id();
        OrderLog_Shadows.clear();
        OrderLog_Transitions.clear();
        OrderLog_Refusals.clear();
        OrderLog_Reports.clear();
        OrderLog_AnomalyCount = 0;
        OrderLog_QueueHead = nullptr;
        OrderLog_AttacksQuiet = false;
        OrderLog_Turn = GameManager_TurnCounter;
        OrderLog_ActiveTeam = GameManager_ActiveTurnTeam;

        ++OrderLog_Tick;

        OrderLog_Line(false, "S\t%u\t%d\t%u", OrderLog_Tick, OrderLog_Turn,
                      static_cast<uint32_t>(GameManager_PlayMode));

        for (int32_t team = PLAYER_TEAM_RED; team < PLAYER_TEAM_MAX; ++team) {
            OrderLog_Line(false, "\t%u", static_cast<uint32_t>(UnitsManager_TeamInfo[team].team_type));
        }

        OrderLog_Line(false, "\n");

        if (const World* world = ResourceManager_GetActiveWorld()) {
            OrderLog_Line(false, "W\t%s\t%d\t%d\n", ResourceManager_GetResourceID(world->GetResourceId()),
                          world->GetMapSize().x, world->GetMapSize().y);
        }

        /* missions and saves already carry defects of the original game, they are reported as the baseline */
        OrderLog_Scan(true);

        OrderLog_TickInProgress.store(OrderLog_Tick + 1, std::memory_order_relaxed);

    } else {
        OrderLog_Enabled = false;
    }
}

void OrderLog_GameEnd() noexcept {
    if (OrderLog_Enabled) {
        OrderLog_FlushTransitions();
        OrderLog_FlushRefusals();

        OrderLog_Line(false, "E\t%u\t%d\n", OrderLog_Tick, static_cast<int32_t>(GameManager_TurnCounter));

        OrderLog_Shadows.clear();
        OrderLog_Reports.clear();
        OrderLog_HeldUnits.clear();
        OrderLog_Containers.clear();
        OrderLog_QueueHead = nullptr;
        OrderLog_Enabled = false;
    }
}

void OrderLog_Shutdown() noexcept {
    OrderLog_GameEnd();

    if (OrderLog_IsOpen) {
        OrderLog_Writer.Close();
        OrderLog_IsOpen = false;
    }
}

/* the outermost order API call under way is the writer in place of the caller of the hook
 */
static uintptr_t OrderLog_GetWriter(const void* writer) noexcept {
    return reinterpret_cast<uintptr_t>(OrderLog_IssuerDepth > 0 ? OrderLog_Issuer : writer);
}

void OrderLog_NoteWrite(const UnitInfo* unit, const void* writer) noexcept {
    if (OrderLog_Enabled && std::this_thread::get_id() == OrderLog_MainThread) {
        const auto it = OrderLog_Shadows.find(unit);

        if (it != OrderLog_Shadows.end()) {
            it->second.writer = OrderLog_GetWriter(writer);
        }
    }
}

/* a build order that reaches a unit in a step starts the building while the step's in transit entry stays behind
 */
void OrderLog_NoteBuildOrder(const UnitInfo* unit) noexcept {
    if (OrderLog_Enabled && std::this_thread::get_id() == OrderLog_MainThread &&
        (unit->in_transit || OrderLog_IsStepOrder(unit->GetOrder(), unit->GetOrderState()))) {
        OrderLog_Report(ORDER_LOG_BUILD_IN_STEP, unit, unit->GetOrder(), unit->GetOrderState(), nullptr, false);
    }
}

/* the first refusal of its kind in a turn names its unit, the turn's G records count them all
 */
void OrderLog_NoteRefusal(const UnitInfo* unit, uint8_t request, uint8_t order, uint8_t state,
                          const void* writer) noexcept {
    if (OrderLog_Enabled && std::this_thread::get_id() == OrderLog_MainThread) {
        const uint8_t phase = OrderGate_GetPhase(unit);
        const uint32_t pairs = (static_cast<uint32_t>(unit->GetOrder()) << 24) |
                               (static_cast<uint32_t>(unit->GetOrderState()) << 16) |
                               (static_cast<uint32_t>(order) << 8) | state;
        const OrderLogRefusal key{pairs, phase, request, OrderLog_GetWriter(writer)};
        uint32_t& count = OrderLog_Refusals[key];

        if (count == 0) {
            const UnitInfo* parent = unit->GetParent();

            OrderLog_Line(false, "Q\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%d\t%" PRIxPTR "\t%u\t%x\n",
                          OrderLog_GetTick(), static_cast<uint32_t>(unit->GetId()),
                          static_cast<uint32_t>(unit->GetUnitType()), static_cast<uint32_t>(unit->team),
                          static_cast<uint32_t>(unit->GetOrder()), static_cast<uint32_t>(unit->GetOrderState()),
                          static_cast<uint32_t>(phase), static_cast<uint32_t>(request), static_cast<uint32_t>(order),
                          static_cast<uint32_t>(state), parent ? static_cast<int32_t>(parent->GetId()) : -1, key.writer,
                          unit->GetOrderStackDepth(), static_cast<uint32_t>(unit->GetStatusBits()));
        }

        ++count;
    }
}

OrderLogTick::OrderLogTick() noexcept { ++OrderLog_TickDepth; }

OrderLogTick::~OrderLogTick() noexcept {
    /* a nested tick runs inside another unit's order processing, the state is only consistent at the outermost */
    if (--OrderLog_TickDepth == 0) {
        ++OrderLog_Tick;

        if (OrderLog_Enabled) {
            OrderLog_Scan(false);
        }

        OrderLog_TickInProgress.store(OrderLog_Tick + 1, std::memory_order_relaxed);
    }
}

uint32_t OrderLog_GetTick() noexcept { return OrderLog_TickInProgress.load(std::memory_order_relaxed); }

const char* OrderLog_GetOrderName(uint32_t order) noexcept {
    return order < std::size(OrderLog_OrderNames) ? OrderLog_OrderNames[order] : "?";
}

const char* OrderLog_GetStateName(uint32_t state) noexcept {
    return state < std::size(OrderLog_StateNames) ? OrderLog_StateNames[state] : "?";
}

OrderLogIssuer::OrderLogIssuer(const void* issuer) noexcept {
    if (OrderLog_IssuerDepth++ == 0) {
        OrderLog_Issuer = issuer;
    }
}

OrderLogIssuer::~OrderLogIssuer() noexcept {
    if (--OrderLog_IssuerDepth == 0) {
        OrderLog_Issuer = nullptr;
    }
}

#endif /* !defined(NDEBUG) */
