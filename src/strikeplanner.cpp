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

#include "strikeplanner.hpp"

#include <algorithm>

#include "access.hpp"
#include "aiattack.hpp"
#include "aiplayer.hpp"
#include "game_manager.hpp"
#include "spottedunit.hpp"
#include "task.hpp"
#include "taskstealthoperation.hpp"
#include "unitinfo.hpp"
#include "units_manager.hpp"
#include "zonewalker.hpp"

/* The shots that the unit fires from the site in this turn. One that hides afterwards keeps the speed to get away,
 * unless the site is safe.
 */
static int32_t StrikePlanner_GetShots(UnitInfo* unit, const TurnReach& reach, Point site, bool is_safe) {
    int32_t result = reach.GetShotsLeft(site);

    if (!is_safe && TaskStealthOperation::HoldsFire(unit)) {
        result = TaskStealthOperation::GetVolleyShots(unit->GetBaseValues(), reach.GetSpeedLeft(site), result, 0);
    }

    return result;
}

/* Whether the enemies' next turn may find the unit where it fired. One that hides afterwards is out of their sight by
 * then, unless their turn comes before the team's next one.
 */
static bool StrikePlanner_IsInNextTurnsFire(const StrikePlanner::Part& part) {
    return part.hits > 0 &&
           (GameManager_PlayMode == PLAY_MODE_TURN_BASED || !TaskStealthOperation::HoldsFire(part.unit));
}

bool StrikePlanner::Target::operator<(const Target& other) const {
    return rank < other.rank || (rank == other.rank && record->GetUnitId() < other.record->GetUnitId());
}

bool StrikePlanner::Option::operator<(const Option& other) const {
    bool result;

    if (risk != other.risk) {
        result = risk < other.risk;

    } else if (damage != other.damage) {
        result = damage > other.damage;

    } else {
        result = striker < other.striker;
    }

    return result;
}

StrikePlanner::StrikePlanner(uint16_t team) : team(team) {}

size_t StrikePlanner::GetUnitCount() const { return strikers.size(); }

size_t StrikePlanner::GetTargetCount() const { return targets.size(); }

void StrikePlanner::AddUnit(UnitInfo* unit, Task* task) {
    if (strikers.size() < StrikerLimit) {
        const ResourceID unit_type = unit->GetUnitType();
        const int32_t cost = UnitInfo_GetNormalRateBuildCost(
            unit_type, unit->flags, UnitsManager_GetCurrentUnitValues(&UnitsManager_TeamInfo[team], unit_type));

        strikers.push_back({unit, task, std::max(1, cost), nullptr});
    }
}

/* Whether the target is no farther from the unit than the farthest cell that it gets to in this turn and its range. The
 * unit's cells are only searched when the target is that near.
 */
bool StrikePlanner::IsWithinReach(Striker& striker, const SpottedUnit& target) {
    UnitInfo* const unit = striker.unit;
    const int32_t range = unit->GetBaseValues()->GetAttribute(ATTRIB_RANGE);
    const int32_t limit = range + TurnReach::GetLimit(unit);
    const int32_t distance = Access_GetSquaredDistance(unit, target.GetLastPosition());
    bool result = false;

    if (distance <= limit * limit) {
        if (!striker.reach) {
            striker.reach = std::make_unique<TurnReach>(unit, cost_maps);
        }

        const int32_t reach = range + striker.reach->GetRadius();

        result = distance <= reach * reach;
    }

    return result;
}

void StrikePlanner::FindTargets(const SpottedUnit* first_target) {
    AiPlayer& player = AiPlayer_Teams[team];
    std::vector<Target> ranking;

    for (auto it = player.GetSpottedUnits().Begin(), it_end = player.GetSpottedUnits().End(); it != it_end; ++it) {
        if ((*it).IsVisible() && (*it).GetHits() > 0 && !(*it).IsIdle() &&
            (*it).GetVisibleUnit()->GetOrder() != ORDER_EXPLODE &&
            (*it).GetVisibleUnit()->GetOrderState() != ORDER_STATE_DESTROY &&
            (it->Get() == first_target || !((*it).GetUnitFlags() & (CONNECTOR_UNIT | GROUND_COVER))) &&
            player.IsEnemyTeam((*it).GetUnitTeam())) {
            bool is_within_reach = false;

            for (size_t i = 0; i < strikers.size() && !is_within_reach; ++i) {
                is_within_reach = IsWithinReach(strikers[i], *it);
            }

            if (is_within_reach) {
                const uint32_t rank = it->Get() == first_target ? 0 : 1 + AiAttack_GetTargetFlags(nullptr, *it);

                ranking.push_back({it->Get(), rank});
            }
        }
    }

    std::sort(ranking.begin(), ranking.end());

    targets.clear();

    for (size_t i = 0; i < ranking.size() && i < TargetLimit; ++i) {
        targets.push_back(ranking[i].record);
    }
}

/* Finds the site that the unit gets to in this turn with shots left for the target: the one with the least of next
 * turn's fire, then with the most shots, then the nearest. The shot gives a unit that hides away, so all enemies that
 * see its site count then.
 */
bool StrikePlanner::FindStand(Striker& striker, const SpottedUnit& target, const std::vector<Point>& claimed_sites,
                              Stand& stand) {
    UnitInfo* const unit = striker.unit;
    const ResourceID unit_type = unit->GetUnitType();
    const int32_t range = unit->GetBaseValues()->GetAttribute(ATTRIB_RANGE);
    const Point center = target.GetLastPosition();
    const Point position(unit->grid_x, unit->grid_y);
    bool result = false;

    if (AiAttack_IsValidAttackTarget(unit, target) && IsWithinReach(striker, target)) {
        uint8_t** const info_map = AiPlayer_Teams[team].GetInfoMap();
        int16_t** const fire_map =
            AiPlayer_Teams[team].GetDamagePotentialMap(unit, CAUTION_LEVEL_AVOID_NEXT_TURNS_FIRE);
        const bool is_hiding = TaskStealthOperation::HoldsFire(unit);
        ZoneWalker walker(center, range);
        int32_t best_fire = INT32_MAX;
        int32_t best_distance = 0;

        do {
            const Point site = *walker.GetCurrentLocation();

            if (striker.reach->GetShotsLeft(site) > 0 &&
                Access_IsWithinAttackRange(unit_type, site, center.x, center.y, range)) {
                const int32_t fire = is_hiding ? AiPlayer_Teams[team].GetNextTurnFire(unit, site, {&target})
                                               : (fire_map ? fire_map[site.x][site.y] : 0);
                const int32_t shots = StrikePlanner_GetShots(unit, *striker.reach, site, fire == 0);
                const int32_t distance = unit->speed - striker.reach->GetSpeedLeft(site);

                if (shots > 0 &&
                    (fire < best_fire || (fire == best_fire && (shots > stand.shots ||
                                                                (shots == stand.shots && distance < best_distance)))) &&
                    (!info_map || !(info_map[site.x][site.y] & INFO_MAP_CLEAR_OUT_ZONE)) &&
                    std::find(claimed_sites.begin(), claimed_sites.end(), site) == claimed_sites.end() &&
                    (site == position ||
                     Access_IsAccessible(unit_type, team, site.x, site.y, AccessModifier_SameClassBlocks))) {
                    stand.site = site;
                    stand.shots = shots;
                    best_fire = fire;
                    best_distance = distance;
                    result = true;
                }
            }
        } while (walker.FindNext());

        if (result) {
            stand.damage =
                stand.shots * UnitsManager_GetAttackDamage(unit, target.GetUnitType(), target.GetValues(), 0);
        }
    }

    return result;
}

/* The hits that the mines and the reaction fire leave the unit on its stand, 0 when they destroy it.
 */
int32_t StrikePlanner::GetHitsLeft(UnitInfo* unit, const Stand& stand, std::vector<ThreatModel::Reactor>& reactors,
                                   bool* is_fired_at) const {
    const ThreatModel::StopResult stop = AiPlayer_Teams[team].SimulateStop(unit, stand.site, stand.shots, reactors);

    *is_fired_at = stop.shots > 0;

    return std::max(0, unit->hits - stop.damage - AiPlayer_Teams[team].GetMineDamage(unit, stand.site));
}

/* Leaves the defender no reaction shots.
 */
void StrikePlanner::SpendReactions(std::vector<ThreatModel::Reactor>& reactors, const SpottedUnit* defender) {
    size_t index = 0;

    while (index < reactors.size() && reactors[index].record != defender) {
        ++index;
    }

    if (index == reactors.size()) {
        reactors.push_back({defender, 0});

    } else {
        reactors[index].shots = 0;
    }
}

/* Adds the units to the draft that destroy the target in this turn, those that draw the least reaction fire first. A
 * target that they do not destroy, or that is worth no more than the units it costs, gets none.
 */
void StrikePlanner::AddTarget(Draft& draft, SpottedUnit* target) {
    const int32_t worth =
        std::max(1, target->GetNormalRateBuildCost()) * (AiAttack_IsPriorityTarget(*target, team) ? 2 : 1);
    std::vector<Option> options;
    Draft new_draft(draft);
    int32_t target_hits = target->GetHits();
    int64_t loss = 0;
    Stand stand;
    bool is_fired_at;

    for (size_t i = 0; i < strikers.size(); ++i) {
        if (!draft.is_used[i] && FindStand(strikers[i], *target, draft.claimed_sites, stand)) {
            UnitInfo* const unit = strikers[i].unit;
            std::vector<ThreatModel::Reactor> reactors(draft.reactors);
            const int32_t lost_hits = unit->hits - GetHitsLeft(unit, stand, reactors, &is_fired_at);

            options.push_back({i, (lost_hits * 1024) / unit->hits, stand.damage});
        }
    }

    std::sort(options.begin(), options.end());

    for (size_t i = 0; i < options.size() && target_hits > 0; ++i) {
        Striker& striker = strikers[options[i].striker];

        if (FindStand(striker, *target, new_draft.claimed_sites, stand)) {
            const int32_t hits = GetHitsLeft(striker.unit, stand, new_draft.reactors, &is_fired_at);

            new_draft.plan.parts.push_back(
                {striker.unit, striker.task, target, stand.site, stand.shots, striker.cost, hits, is_fired_at});
            new_draft.claimed_sites.push_back(stand.site);
            new_draft.is_used[options[i].striker] = 1;

            if (hits > 0) {
                target_hits -= stand.damage;

            } else {
                loss += striker.cost;
            }
        }
    }

    if (target_hits <= 0 && loss < worth) {
        ++new_draft.plan.target_count;
        new_draft.plan.gain += worth;
        new_draft.plan.loss += loss;
        new_draft.destroyed.push_back(target);

        SpendReactions(new_draft.reactors, target);

        draft = new_draft;
    }
}

bool StrikePlanner::IsWeaker(const Part& part, const Part& other) {
    return part.hits < other.hits || (part.hits == other.hits && part.cost < other.cost);
}

/* The worth of the units that the enemies left can destroy in the next turn, as they fire at the weakest first.
 */
int64_t StrikePlanner::GetNextTurnLoss(const Draft& draft) const {
    std::vector<Part> parts;
    int32_t fire = 0;
    int64_t result = 0;

    for (const Part& part : draft.plan.parts) {
        if (StrikePlanner_IsInNextTurnsFire(part)) {
            const int32_t site_fire = AiPlayer_Teams[team].GetNextTurnFire(part.unit, part.site, draft.destroyed);

            if (site_fire > 0) {
                parts.push_back(part);
                fire = std::max(fire, site_fire);
            }
        }
    }

    std::sort(parts.begin(), parts.end(), &StrikePlanner::IsWeaker);

    for (const Part& part : parts) {
        if (fire >= part.hits) {
            fire -= part.hits;
            result += part.cost;
        }
    }

    return result;
}

StrikePlanner::Plan StrikePlanner::MakePlan(const std::vector<SpottedUnit*>& plan_targets) {
    Draft draft;

    draft.is_used.assign(strikers.size(), 0);

    for (SpottedUnit* target : plan_targets) {
        AddTarget(draft, target);
    }

    draft.plan.loss += GetNextTurnLoss(draft);

    return draft.plan;
}

StrikePlanner::Plan StrikePlanner::FindPlan() {
    Plan result(MakePlan(targets));

    if (result.loss >= result.gain) {
        result = Plan();

        for (size_t i = 0; i < targets.size() && i < SingleTargetLimit; ++i) {
            const Plan plan(MakePlan({targets[i]}));

            if (plan.gain - plan.loss > result.gain - result.loss) {
                result = plan;
            }
        }
    }

    return result;
}
