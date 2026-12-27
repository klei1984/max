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

#ifndef STRIKEPLANNER_HPP
#define STRIKEPLANNER_HPP

#include <cstdint>
#include <memory>
#include <vector>

#include "point.hpp"
#include "threatmodel.hpp"
#include "turnreach.hpp"

class SpottedUnit;
class Task;
class UnitInfo;

/* Plans how a group of units strikes together within this turn: which of the enemies in sight they destroy, which unit
 * fires at which enemy from where, and what that is worth.
 */
class StrikePlanner {
public:
    /* What one unit does. The first ones draw the reaction fire and go ahead of the others.
     */
    struct Part {
        UnitInfo* unit;
        Task* task;
        SpottedUnit* target;
        Point site;
        // the shots that it fires there
        int32_t shots;
        // the price of the unit and the hits that the reaction fire leaves it
        int32_t cost;
        int32_t hits;
        bool is_first;
    };

    /* The gain is the worth of the enemies that the strike destroys, the loss that of the units that it loses to the
     * reaction fire and to the enemies left in the next turn.
     */
    struct Plan {
        std::vector<Part> parts;
        int32_t target_count{0};
        int64_t gain{0};
        int64_t loss{0};
    };

private:
    // the most units and targets of a plan, and the most targets tried alone
    static constexpr size_t StrikerLimit{48};
    static constexpr size_t TargetLimit{12};
    static constexpr size_t SingleTargetLimit{6};

    struct Striker {
        UnitInfo* unit;
        Task* task;
        int32_t cost;
        std::unique_ptr<TurnReach> reach;
    };

    struct Target {
        SpottedUnit* record;
        uint32_t rank;

        bool operator<(const Target& other) const;
    };

    /* Where a unit fires at a target from, with the shots that it has left there and their damage.
     */
    struct Stand {
        Point site;
        int32_t shots{0};
        int32_t damage{0};
    };

    /* A unit's chance against a target: the hits that it loses on the way in 1/1024, and its damage.
     */
    struct Option {
        size_t striker;
        int32_t risk;
        int32_t damage;

        bool operator<(const Option& other) const;
    };

    struct Draft {
        Plan plan;
        std::vector<uint8_t> is_used;
        std::vector<Point> claimed_sites;
        std::vector<ThreatModel::Reactor> reactors;
        std::vector<const SpottedUnit*> destroyed;
    };

    uint16_t team;
    CostMaps cost_maps;
    std::vector<Striker> strikers;
    std::vector<SpottedUnit*> targets;

    bool IsWithinReach(Striker& striker, const SpottedUnit& target);
    bool FindStand(Striker& striker, const SpottedUnit& target, const std::vector<Point>& claimed_sites, Stand& stand);
    int32_t GetHitsLeft(UnitInfo* unit, const Stand& stand, std::vector<ThreatModel::Reactor>& reactors,
                        bool* is_fired_at) const;
    static void SpendReactions(std::vector<ThreatModel::Reactor>& reactors, const SpottedUnit* defender);
    static bool IsWeaker(const Part& part, const Part& other);
    void AddTarget(Draft& draft, SpottedUnit* target);
    int64_t GetNextTurnLoss(const Draft& draft) const;
    Plan MakePlan(const std::vector<SpottedUnit*>& plan_targets);

public:
    explicit StrikePlanner(uint16_t team);

    size_t GetUnitCount() const;
    size_t GetTargetCount() const;

    /* Adds a unit that can fire in this turn, and the task that gives it its orders.
     */
    void AddUnit(UnitInfo* unit, Task* task);

    /* Finds the enemies in sight that one of the units may get within range of, ranked as the targets of attacks are,
     * the given one first. A connector counts only as the given one.
     */
    void FindTargets(const SpottedUnit* first_target);

    /* The strike on as many of the targets as pay, or on the single one that pays the most. The plan has no parts when
     * every strike would lose more than it destroys.
     */
    Plan FindPlan();
};

#endif /* STRIKEPLANNER_HPP */
