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

#ifndef TASKSTEALTHMANAGER_HPP
#define TASKSTEALTHMANAGER_HPP

#include <vector>

#include "taskstealthoperation.hpp"

/* The planner of the stealth units of a team: infiltrators, submarines and personnel carriers. Each unit serves one
 * operation. The planner starts captures of alien units, sabotage near infiltrators and against the enemy units that
 * infiltrators counter, and submarine strikes, has the enemies attacked that could find its hidden units, and has the
 * stealth units built that the team lacks: a reconnaissance quota, the submarines of the strikes that it plans within
 * what the team can pay for, and the infiltrators that the weight tables of the team's strategy set against the armed
 * enemy units it knows.
 */
class TaskStealthManager : public Task {
    /* A target that an operation gave up on as its unit found no way there, and the turn it gave up.
     */
    struct UnreachableTarget {
        SmartPointer<SpottedUnit> target;
        int32_t turn;
    };

    SmartList<TaskStealthOperation> operations;
    std::vector<UnreachableTarget> unreachable_targets;
    int32_t planned_turn{-1};
    // the submarines that the team keeps for reconnaissance
    int32_t recon_submarines{0};

    /* Starts an operation of the kind against the target and hands the units over to it.
     */
    void StartOperation(uint8_t operation, SpottedUnit* target, const std::vector<UnitInfo*>& units);

    /* Ends the operations that have run their course, so that their units are free for the next ones at once.
     */
    void EndFinishedOperations();

    /* Whether an operation of the planner goes after the target.
     */
    bool IsTargeted(const SpottedUnit& target) const;

    /* Whether an operation gave up on the target lately as its unit found no way there.
     */
    bool IsUnreachable(const SpottedUnit& target) const;

    /* Forgets the targets given up on that the team no longer keeps or that were given up on long ago.
     */
    void UpdateUnreachableTargets();

    /* The number of operations of the kind.
     */
    int32_t CountOperations(uint8_t operation) const;

    /* Has the enemies attacked that detect hidden infiltrators or submarines and get within their scan of one next
     * turn. The attacks take no stealth units.
     */
    void RequestKills();

    /* Starts the capture of the alien unit nearest to the team's bases, one capture at a time.
     */
    void PlanCaptures();

    /* Starts submarine strikes against targets on water, first those with enough free submarines near them, and among
     * them the more dangerous first, then those of more worth, then those nearest to the team's bases, each with its
     * whole party while the parties of all strikes stay within the cap: as many as the submarines that no strike holds
     * fill, those with the shortest ways by water first, and beyond that one that waits for submarines still to be
     * built, on a dangerous target the next one as soon as the shipyards build those of the last. A strike that still
     * waits leaves its target for a far more dangerous one.
     */
    void PlanStrikes(int32_t cap);

    /* The submarines that the parties of the planner's strikes take in all, and those that they still lack.
     */
    int32_t CountStrikeSubmarines() const;
    int32_t CountMissingSubmarines() const;

    /* Sends the infiltrators on reconnaissance beyond the quota after the armed enemy units that infiltrators counter
     * within four turns of their speed, the more dangerous first, then those of more worth, then those nearest to the
     * team's bases. A personnel carrier brings an infiltrator where it cannot walk.
     */
    void PlanSabotage(int32_t recon_infiltrators);

    /* Whether a build order of the planner for the type still waits for its factory or materials.
     */
    bool IsOrderWaiting(ResourceID unit_type) const;

    /* Has one more unit of the type built when the team has fewer than wanted and no order for the type waits. An
     * infiltrator's order has a training hall built when the team has none; submarines and personnel carriers wait for
     * a factory that stands.
     */
    void BuildUnits(ResourceID unit_type, int32_t wanted_count);

public:
    TaskStealthManager(uint16_t team);
    ~TaskStealthManager();

    /* Whether the team leaves the target to its infiltrators instead of attacking it: an alien unit, for expert and
     * tougher computer players.
     */
    static bool IsLeftToInfiltrators(const SpottedUnit& target);

    /* Whether infiltrators capture the target: an alien unit left to them that they can take.
     */
    static bool IsCaptureTarget(const SpottedUnit& target);

    /* Whether the team sends units of the type on reconnaissance, the covert reconnaissance units: the stealth types
     * that carry nothing, today submarines and infiltrators. A stealth carrier stands by for passengers instead.
     */
    static bool IsReconUnitType(uint16_t team, ResourceID unit_type);

    /* Starts a sabotage of the infiltrator against the target within its reach for two turns, on foot or by personnel
     * carrier, that pays best and is worth the risk, a disabled target first; false when there is none.
     */
    bool StartSabotage(UnitInfo& unit);

    /* Whether the submarine of the operation is one of those that the team keeps for reconnaissance and that watch what
     * no other unit sees. The others wait near the enemies for their next strike.
     */
    bool IsScout(const TaskStealthOperation& operation) const;

    bool IsUnitUsable(UnitInfo& unit);
    std::string WriteStatusLog() const;
    uint8_t GetType() const;
    bool IsEndTurnNeeded();
    void AddUnit(UnitInfo& unit);
    void BeginTurn();
    void ChildComplete(Task* task);
    void RemoveSelf();
};

#endif /* TASKSTEALTHMANAGER_HPP */
