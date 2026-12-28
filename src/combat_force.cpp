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

#include "combat_force.hpp"

#include <algorithm>

#include "access.hpp"
#include "base_circles.hpp"
#include "units_manager.hpp"

#if !defined(NDEBUG)
#include <format>

#include "resource_manager.hpp"
#endif /* !defined(NDEBUG) */

/* The square of a number up to this and four times the product of two of them fit into 64 bits together.
 */
static constexpr int64_t CombatForce_Limit = 1000000000;

/* A group of units in the order it takes on a force: the one that can fight the fewest units first.
 */
struct CombatForceRank {
    uint32_t index;
    int64_t reached;

    bool operator<(const CombatForceRank& other) const {
        bool result;

        if (reached != other.reached) {
            result = reached < other.reached;

        } else {
            result = index < other.index;
        }

        return result;
    }
};

/* The turns that one attacker needs to destroy the target, or 0 if it never does: it cannot fire at the type, or it
 * cannot move and the target outranges it.
 */
int32_t CombatForce::GetKillTurns(ResourceID attacker_type, UnitValues* attacker, ResourceID target_type,
                                  UnitValues* target) {
    const int32_t rounds = attacker->GetAttribute(ATTRIB_ROUNDS);
    int32_t result = 0;

    if (rounds > 0 &&
        (attacker->GetAttribute(ATTRIB_SPEED) > 0 ||
         attacker->GetAttribute(ATTRIB_RANGE) >= target->GetAttribute(ATTRIB_RANGE)) &&
        Access_IsValidAttackTargetType(attacker_type, target_type)) {
        const int32_t damage = UnitsManager_GetAttackDamage(attacker_type, attacker, target_type, target, 0);
        const int32_t shots = std::max(1, (target->GetAttribute(ATTRIB_HITS) + damage - 1) / damage);

        result = std::max(1, shots * OneTurn / rounds);
    }

    return result;
}

/* The units of the type that it takes for the units left of the kinds, and how many of those they can fight. The side
 * with the shorter range is under fire until it has closed in.
 */
int64_t CombatForce::GetNeed(ResourceID unit_type, UnitValues* values, uint32_t kinds, int32_t percent,
                             int64_t& reached) const {
    int64_t work = 0;
    int64_t fire = 0;
    int64_t lost = 0;

    reached = 0;

    for (const Group& group : groups) {
        if ((group.kind & kinds) && group.left > 0) {
            const int64_t left = group.left;
            const int64_t kill_turns = GetKillTurns(unit_type, values, group.unit_type, group.values.Get());
            const int64_t loss_turns = GetKillTurns(group.unit_type, group.values.Get(), unit_type, values);

            if (loss_turns > 0) {
                fire += left * OneTurn / loss_turns;
            }

            if (kill_turns > 0) {
                const int32_t gap = group.values->GetAttribute(ATTRIB_RANGE) - values->GetAttribute(ATTRIB_RANGE);

                work += left * kill_turns / OneUnit;
                reached += left;

                if (loss_turns > 0 && gap != 0) {
                    UnitValues* const closing = gap > 0 ? values : group.values.Get();

                    lost += left * OneTurn * gap / (loss_turns * closing->GetAttribute(ATTRIB_SPEED));
                }
            }
        }
    }

    work = std::min(work, CombatForce_Limit);
    fire = std::min(fire, CombatForce_Limit);
    lost = std::clamp(lost, -CombatForce_Limit, CombatForce_Limit);

    const int64_t winners = (lost + BaseCircles_CeilSqrt(lost * lost + 4 * work * fire)) / 2;

    return std::max<int64_t>({winners * percent / 100, work / MaxTurns, 1});
}

void CombatForce::Clear() { groups.clear(); }

void CombatForce::Add(ResourceID unit_type, UnitValues* values, uint32_t kind) {
    Group* match = nullptr;

    for (Group& group : groups) {
        if (group.unit_type == unit_type && group.kind == kind &&
            (group.values.Get() == values || *group.values == *values)) {
            match = &group;
            break;
        }
    }

    if (!match) {
        Group group;

        group.unit_type = unit_type;
        group.values = values;
        group.kind = kind;
        group.count = 0;
        group.left = 0;

        groups.push_back(group);

        match = &groups.back();
    }

    match->count += OneUnit;
    match->left += OneUnit;
}

int32_t CombatForce::GetCount(uint32_t kinds) const {
    int32_t result = 0;

    for (const Group& group : groups) {
        if (group.kind & kinds) {
            result += group.count;
        }
    }

    return result;
}

int32_t CombatForce::GetLeft(uint32_t kinds) const {
    int32_t result = 0;

    for (const Group& group : groups) {
        if (group.kind & kinds) {
            result += group.left;
        }
    }

    return result;
}

int32_t CombatForce::GetShare(ResourceID unit_type, UnitValues* values, uint32_t kinds, int32_t percent) const {
    const int32_t left = GetLeft(kinds);
    int64_t result = 0;

    if (left > 0) {
        int64_t reached;
        const int64_t need = GetNeed(unit_type, values, kinds, percent, reached);

        result = std::min<int64_t>(FullShare, static_cast<int64_t>(OneUnit) * FullShare / need) * reached / left;
    }

    return static_cast<int32_t>(result);
}

int64_t CombatForce::GetShare(const CombatForce& units, uint32_t kinds, int32_t percent) const {
    int64_t result = 0;

    for (const Group& group : units.groups) {
        result +=
            static_cast<int64_t>(GetShare(group.unit_type, group.values.Get(), kinds, percent)) * group.count / OneUnit;
    }

    return result;
}

void CombatForce::TakeOn(const CombatForce& units, uint32_t kinds, int32_t percent) {
    std::vector<CombatForceRank> ranks;

    for (uint32_t i = 0; i < units.groups.size(); ++i) {
        CombatForceRank rank;

        rank.index = i;

        GetNeed(units.groups[i].unit_type, units.groups[i].values.Get(), kinds, percent, rank.reached);

        ranks.push_back(rank);
    }

    std::sort(ranks.begin(), ranks.end());

    for (const CombatForceRank& rank : ranks) {
        const Group& unit_group = units.groups[rank.index];
        UnitValues* const values = unit_group.values.Get();
        int64_t reached;
        const int64_t need = GetNeed(unit_group.unit_type, values, kinds, percent, reached);
        const int64_t share = std::min<int64_t>(FullShare, static_cast<int64_t>(unit_group.count) * FullShare / need);

        for (Group& group : groups) {
            if ((group.kind & kinds) &&
                GetKillTurns(unit_group.unit_type, values, group.unit_type, group.values.Get())) {
                group.left -= static_cast<int32_t>((group.left * share + FullShare - 1) / FullShare);
            }
        }
    }
}

#if !defined(NDEBUG)
std::string CombatForce::GetCensus() const {
    std::string result;

    for (const Group& group : groups) {
        result += std::format("{}{} {}", result.empty() ? "" : ", ", group.count / OneUnit,
                              ResourceManager_GetUnit(group.unit_type).GetId());
    }

    return result.empty() ? "none" : result;
}
#endif /* !defined(NDEBUG) */
