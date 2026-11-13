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

#include "reminders.hpp"

#if !defined(NDEBUG)
#include <unordered_map>
#endif /* !defined(NDEBUG) */

#include "aiattack.hpp"
#include "ailog.hpp"
#include "game_manager.hpp"
#include "task_manager.hpp"
#include "taskdebugger.hpp"
#include "unitinfo.hpp"
#include "units_manager.hpp"

#if !defined(NDEBUG)
// a task's turn reminders, and its move finished reminders of one unit, run a few hundred times in a turn at most, a
// busy loop between tasks runs them tens of thousands
static constexpr uint32_t Reminders_TaskTurnLimit = 10000;

static std::unordered_map<uint64_t, uint32_t> Reminders_TaskCounts;
static int32_t Reminders_CountedTurn = -1;

/* a busy loop of reminders takes the AI's time in every tick, so a debug run stops at the first one; move finished
 * reminders count per unit, as every end turn sweep reminds each unit of a task with hundreds of units once */
static void Reminders_CountTaskReminder(Task& task, uint32_t unit_id) {
    if (Reminders_CountedTurn != GameManager_TurnCounter) {
        Reminders_TaskCounts.clear();
        Reminders_CountedTurn = GameManager_TurnCounter;
    }

    const uint64_t key = (static_cast<uint64_t>(task.GetId()) << 32) | unit_id;
    const uint32_t count = ++Reminders_TaskCounts[key];
    const bool is_reminder_busy_loop = count == Reminders_TaskTurnLimit;

    if (is_reminder_busy_loop) {
        if (unit_id != UnitInfo::NO_ID) {
            AILOG(log, "Busy loop: {} reminders in turn {} for {} of unit id {}.", count, GameManager_TurnCounter,
                  task.WriteStatusLog(), unit_id);

        } else {
            AILOG(log, "Busy loop: {} reminders in turn {} for {}.", count, GameManager_TurnCounter,
                  task.WriteStatusLog());
        }
    }

    SDL_assert(!is_reminder_busy_loop);
}
#endif /* !defined(NDEBUG) */

Reminder::Reminder() {}

Reminder::~Reminder() {}

RemindTurnStart::RemindTurnStart(Task& task) : task(task) { this->task->ChangeIsScheduledForTurnStart(true); }

RemindTurnStart::~RemindTurnStart() {}

void RemindTurnStart::Execute() {
    AILOG(log, "Begin turn for {}", task->WriteStatusLog());

    task->ChangeIsScheduledForTurnStart(false);
#if !defined(NDEBUG)
    TaskDebugger_DebugBreak(task->GetId());
    Reminders_CountTaskReminder(*task, UnitInfo::NO_ID);
#endif /* !defined(NDEBUG) */
    task->BeginTurn();
}

int32_t RemindTurnStart::GetType() { return REMINDER_TYPE_TURN_START; }

RemindTurnEnd::RemindTurnEnd(Task& task) : task(task) { this->task->ChangeIsScheduledForTurnEnd(true); }

RemindTurnEnd::~RemindTurnEnd() {}

void RemindTurnEnd::Execute() {
    AILOG(log, "End turn for {}", task->WriteStatusLog());

    task->ChangeIsScheduledForTurnEnd(false);
#if !defined(NDEBUG)
    TaskDebugger_DebugBreak(task->GetId());
    Reminders_CountTaskReminder(*task, UnitInfo::NO_ID);
#endif /* !defined(NDEBUG) */
    task->EndTurn();
}

int32_t RemindTurnEnd::GetType() { return REMINDER_TYPE_TURN_END; }

RemindAvailable::RemindAvailable(UnitInfo& unit) : unit(unit) {}

RemindAvailable::~RemindAvailable() {}

void RemindAvailable::Execute() {
    if (!unit->GetTask()) {
        TaskManager.FindTaskForUnit(&*unit);
    }
}

int32_t RemindAvailable::GetType() { return REMINDER_TYPE_AVAILABLE; }

RemindMoveFinished::RemindMoveFinished(UnitInfo& new_unit_) : unit(new_unit_) {
    unit->ChangeAiStateBits(UnitInfo::AI_STATE_MOVE_FINISHED_REMINDER, true);
}

RemindMoveFinished::~RemindMoveFinished() {}

void RemindMoveFinished::Execute() {
    if (unit) {
        unit->ChangeAiStateBits(UnitInfo::AI_STATE_MOVE_FINISHED_REMINDER, false);
    }

    Task* task = unit->GetTask();

    if (task && unit->hits > 0) {
        AILOG(log, "Move finished reminder for {}", task->WriteStatusLog());

#if !defined(NDEBUG)
        Reminders_CountTaskReminder(*task, unit->GetId());
#endif /* !defined(NDEBUG) */

        task->Execute(*unit);
    }
}

int32_t RemindMoveFinished::GetType() { return REMINDER_TYPE_MOVE; }

RemindAttack::RemindAttack(UnitInfo& unit) : unit(unit) {}

RemindAttack::~RemindAttack() {}

void RemindAttack::Execute() {
    if (unit->hits && unit->shots > 0 && UnitsManager_TeamInfo[unit->team].team_type == TEAM_TYPE_COMPUTER) {
        if (unit->GetTask()) {
            AILOG(log, "Attack reminder for {}", unit->GetTask()->WriteStatusLog());
        }

        AiAttack_EvaluateAttack(&*unit);
    }
}

int32_t RemindAttack::GetType() { return REMINDER_TYPE_ATTACK; }

RemindRetreat::RemindRetreat(UnitInfo& unit) : unit(unit) {
    this->unit->ChangeAiStateBits(UnitInfo::AI_STATE_RETREAT_REMINDER, true);
}

RemindRetreat::~RemindRetreat() {}

void RemindRetreat::Execute() { TaskManager.CheckUnitReaction(*unit); }

int32_t RemindRetreat::GetType() { return REMINDER_TYPE_RETREAT; }
