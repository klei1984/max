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

#ifndef THREATMODEL_HPP
#define THREATMODEL_HPP

#include <array>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

#include "enums.hpp"
#include "spottedunit.hpp"

// the fire a team believes its enemies can direct at each cell, and where it believes they see, built from its records
class ThreatModel {
public:
    enum : uint8_t {
        CLASS_LAND,
        CLASS_SEA,
        CLASS_AIR,
        CLASS_SUBMARINE,
        CLASS_COUNT,
    };

    enum : uint8_t {
        HORIZON_NOW,
        HORIZON_NEXT_TURN,
        HORIZON_COUNT,
    };

    /* An enemy that can fire at a cell, with the values the model holds for it and its shots at the cell.
     */
    struct Defender {
        const SpottedUnit* record;
        ResourceID unit_type;
        uint16_t team;
        Point position;
        int32_t attack;
        int32_t range;
        int32_t rounds;
        int32_t ammo;
        int32_t shots;
        int32_t cell_shots;
    };

    /* A unit that stops where enemies can react, with the shots it keeps after its move, which human defenders in
     * simultaneous play wait for.
     */
    struct Stop {
        Point site;
        int32_t risk_level;
        int32_t armor;
        int32_t hits;
        int32_t shots;
    };

    /* The reaction fire that a stop draws.
     */
    struct StopResult {
        int32_t damage;
        int32_t shots;
        bool is_destroyed;
    };

    /* The reaction shots that a defender has left in a simulation.
     */
    struct Reactor {
        const SpottedUnit* record;
        int32_t shots;
    };

    ThreatModel();
    ~ThreatModel();

    void Reset();
    void Update(const SmartList<SpottedUnit>& records, uint32_t epoch, const SmartList<UnitInfo>& ground_forces,
                const SmartList<UnitInfo>& air_force);
    bool IsBuilt() const;
    int32_t GetDamage(Point site, int32_t risk_level, int32_t armor, int32_t caution_level,
                      const int8_t* const* mine_map) const;
    int16_t** GetView(int32_t risk_level, int32_t armor, int32_t caution_level, const int8_t* const* mine_map);
    int32_t GetViewDamage(Point site, int32_t risk_level, int32_t armor, int32_t caution_level) const;
    bool IsSeen(Point site, int32_t risk_level) const;
    bool IsInSight(Point site) const;
    bool IsSeenByTeam(Point site, int32_t risk_level, uint16_t team) const;
    void ChangeMineBelief(int32_t grid_x);

    /* The enemies that can fire at a unit of the class on the site, by reaction fire now or next turn, without the
     * excluded records.
     */
    void FindDefenders(Point site, int32_t target_class, int32_t horizon,
                       const std::vector<const SpottedUnit*>& excluded, std::vector<Defender>& defenders) const;

    /* Reaction fire at units that stop one after the other, by the game's rules and the values the model holds. The
     * reactors carry the shots the defenders have left from stop to stop and from one call to the next.
     */
    void SimulateReactions(const std::vector<Stop>& stops, std::vector<Reactor>& reactors,
                           std::vector<StopResult>& results) const;

    /* Next turn's fire at a unit of the risk level and armor on the site from the defenders not excluded, without the
     * offset of own support.
     */
    int32_t GetNextTurnFire(Point site, int32_t risk_level, int32_t armor,
                            const std::vector<const SpottedUnit*>& excluded) const;

    /* The risk level of a unit type or a unit, the kind of unit a view or a point query is for.
     */
    static uint16_t GetRiskLevel(ResourceID unit_type);
    static uint16_t GetRiskLevel(UnitInfo* unit);

    /* The risk level of a unit type or a unit that fires. Its shot gives a submarine away wherever an enemy sees its
     * cell.
     */
    static uint16_t GetFiringRiskLevel(ResourceID unit_type);
    static uint16_t GetFiringRiskLevel(UnitInfo* unit);

private:
    enum : uint8_t {
        GATE_NONE,
        GATE_STEALTH_LAND,
        GATE_STEALTH_SEA,
        GATE_SIGHT,
    };

    enum : uint8_t {
        GROUP_REACTION,
        GROUP_DIRECT,
        GROUP_APPROACH_GROUND,
        GROUP_APPROACH_AIR,
        GROUP_MINE,
        GROUP_COUNT,
    };

    enum : uint8_t {
        WATER_OR_COAST = 0x01,
        OPEN_WATER = 0x02,
    };

    enum : uint8_t {
        DETECTION_STEALTH_LAND,
        DETECTION_STEALTH_SEA,
        DETECTION_COUNT,
    };

    enum : uint8_t {
        SUPPORT_GROUND,
        SUPPORT_AIR,
        SUPPORT_COUNT,
    };

    static constexpr int32_t BUCKET_LIMIT = 32;
    static constexpr int32_t BUCKET_COUNT =
        static_cast<int32_t>(CLASS_COUNT) * static_cast<int32_t>(GROUP_COUNT) * BUCKET_LIMIT;
    static constexpr int32_t SIGHT_PLANE_COUNT = static_cast<int32_t>(PLAYER_TEAM_MAX) * HORIZON_COUNT;
    static constexpr int32_t DETECTION_PLANE_COUNT = static_cast<int32_t>(DETECTION_COUNT) * HORIZON_COUNT;
    static constexpr int32_t CLASS_BUCKET_COUNT = static_cast<int32_t>(GROUP_COUNT) * BUCKET_LIMIT;
    static constexpr int32_t DISABLED_RADIUS = 4;
    static constexpr size_t VIEW_LIMIT = 64;
    static constexpr int32_t DEFENDER_BLOCK_SIZE = 8;

    struct Bucket {
        int32_t attack{0};
        int32_t users{0};
        std::vector<int16_t> shots;
    };

    /* One bucket of a group as a query reads it: its shot counts and the damage of one shot at the queried armor.
     */
    struct Term {
        const int16_t* shots;
        int32_t damage;
    };

    struct GroupTerms {
        int32_t count{0};
        std::array<Term, BUCKET_LIMIT> terms;
    };

    struct ClassTerms {
        std::array<GroupTerms, GROUP_COUNT> groups;
    };

    using GroupSums = std::array<int32_t, GROUP_COUNT>;

    /* The damage map of one risk level, armor and caution level. Only the columns that changed since its last use are
     * computed again.
     */
    struct View {
        int32_t risk_level{0};
        int32_t armor{0};
        int32_t caution_level{0};
        bool is_complete{false};
        uint32_t built_sequence{0};
        uint32_t used_tick{0};
        uint32_t used_order{0};
#if !defined(NDEBUG)
        uint32_t checked_tick{UINT32_MAX};
        uint32_t checks{0};
#endif
        std::vector<int16_t> damage;
        std::vector<int16_t*> columns;
    };

    struct Run {
        uint16_t bucket;
        int16_t grid_x;
        int16_t grid_y_first;
        int16_t grid_y_last;
        int16_t weight;
    };

    struct SightKey {
        bool is_sight{false};
        bool is_stealth_land_detector{false};
        bool is_stealth_sea_detector{false};
        uint16_t team{0};
        Point position;
        int32_t scan{0};
        int32_t next_turn_scan{0};

        bool operator==(const SightKey& other) const = default;
    };

    struct DisabledKey {
        bool is_disabled{false};
        Point position;

        bool operator==(const DisabledKey& other) const = default;
    };

    struct SourceKey {
        bool is_source{false};
        bool is_mine{false};
        bool is_air{false};
        bool is_move_and_fire{false};
        bool is_clipped{false};
        ResourceID unit_type{INVALID_ID};
        uint16_t team{0};
        Point position;
        int32_t widening{0};
        int32_t attack{0};
        int32_t range{0};
        int32_t blast_radius{0};
        int32_t rounds{0};
        int32_t speed{0};
        int32_t shots{0};
        int32_t ammo{0};

        bool operator==(const SourceKey& other) const = default;
    };

    struct Bounds {
        int32_t first_x{INT32_MAX};
        int32_t first_y{INT32_MAX};
        int32_t last_x{INT32_MIN};
        int32_t last_y{INT32_MIN};
    };

    /* A source is listed in the defender blocks that the bounds of its fire touch.
     */
    struct Source {
        SmartPointer<SpottedUnit> record;
        SightKey sight_key;
        DisabledKey disabled_key;
        SourceKey key;
        std::vector<Run> runs;
        Bounds cover;
        uint32_t pass{0};
    };

    /* An own armed unit's fire over its support radius, which offsets the approach of enemy fire of its class.
     */
    struct SupportKey {
        bool is_support{false};
        uint8_t support{SUPPORT_GROUND};
        Point position;
        int32_t radius{0};
        int32_t value{0};

        bool operator==(const SupportKey& other) const = default;
    };

    struct Supporter {
        SupportKey key;
        uint32_t pass{0};
    };

    int32_t width{0};
    int32_t height{0};
    bool is_built{false};
    uint32_t built_epoch{0};
    int32_t built_turn{0};
    uint32_t built_tick{0};
    uint32_t pass{0};
    std::vector<uint8_t> water_cells;
    std::array<Bucket, BUCKET_COUNT> buckets;
    std::array<std::vector<int16_t>, SIGHT_PLANE_COUNT> sight_planes;
    std::array<std::vector<int16_t>, DETECTION_PLANE_COUNT> detection_planes;
    std::array<Bounds, PLAYER_TEAM_MAX> sight_changes;
    std::unordered_map<SpottedUnit*, Source> sources;
    std::vector<SpottedUnit*> visible_records;
    std::array<std::vector<int32_t>, SUPPORT_COUNT> support_planes;
    std::unordered_map<const UnitInfo*, Supporter> supporters;
    bool is_support_built{false};
    uint32_t support_tick{0};
    uint32_t support_pass{0};
    std::vector<int16_t> disabled_plane;

    /* The change sequence of the last change of each column, per input of the views.
     */
    uint32_t change_sequence{0};
    std::array<std::vector<uint32_t>, CLASS_COUNT> fire_changes;
    std::vector<uint32_t> support_changes;
    std::array<std::vector<uint32_t>, DETECTION_COUNT> detection_changes;
    std::vector<uint32_t> disabled_changes;
    std::vector<uint32_t> belief_changes;

    std::vector<std::unique_ptr<View>> views;
    uint32_t view_order{0};

    /* The sums of the groups over one column while a view computes it.
     */
    std::vector<int32_t> column_sums;

    /* The defender index: per block of cells, the sources whose fire may reach it, in the order they were stamped.
     */
    int32_t block_rows{0};
    std::vector<std::vector<SpottedUnit*>> defender_blocks;
#if !defined(NDEBUG)
    uint32_t defender_checked_tick{UINT32_MAX};
    uint32_t defender_checks{0};
#endif

    void Allocate();
    void Reconcile(const SmartList<SpottedUnit>& records);
    void RefreshVisible(const SmartList<SpottedUnit>& records);
    void ReconcileSupport(const SmartList<UnitInfo>& ground_forces, const SmartList<UnitInfo>& air_force);
    void UpdateSupporters(const SmartList<UnitInfo>& units, uint8_t support);
    void StampSupport(const SupportKey& key, int32_t weight);
    void UpdateSight(Source& source, const SightKey& key);
    void UpdateDisabled(Source& source, const DisabledKey& key);
    void UpdateFire(Source& source, const SourceKey& key);
    void StampSight(const SightKey& key, int32_t weight);
    void StampDisabled(const DisabledKey& key, int32_t weight);
    void AddSightDisc(std::vector<int16_t>& plane, Point center, int32_t radius, int32_t weight);
    void MarkColumns(std::vector<uint32_t>& changes, int32_t first_x, int32_t last_x);
    std::vector<int16_t>& GetSightPlane(int32_t team, int32_t horizon);
    std::vector<int16_t>& GetDetectionPlane(int32_t detection, int32_t horizon);
    bool IsSightChanged() const;
    bool IsSightChanged(const SourceKey& key) const;
    bool IsSighted(int32_t horizon, int32_t index) const;
    bool IsDetected(int32_t gate, int32_t horizon, int32_t index) const;
    int32_t GetGate(int32_t risk_level, int32_t index) const;
    void Restamp(Source& source, const SourceKey& key);
    void Stamp(Source& source);
    void StampMine(Source& source);
    void Unstamp(Source& source);
    void AddDisc(Source& source, int32_t target_class, int32_t group, int32_t attack, int32_t radius, int32_t weight,
                 bool is_water_only, const int16_t* sight);
    void AddRun(Source& source, uint16_t bucket, int32_t grid_x, int32_t grid_y_first, int32_t grid_y_last,
                int32_t weight);
    uint16_t FindBucket(int32_t target_class, int32_t group, int32_t attack);
    void MergeBucket(uint16_t from, uint16_t to);
    void MakeTerms(ClassTerms& terms, int32_t target_class, int32_t armor) const;
    int32_t GetCellDamage(const ClassTerms& terms, int32_t risk_level, int32_t armor, int32_t caution_level,
                          int32_t grid_x, int32_t grid_y, const int8_t* const* mine_map) const;
    int32_t CombineDamage(const GroupSums& sums, int32_t risk_level, int32_t armor, int32_t caution_level,
                          int32_t grid_x, int32_t grid_y, const int8_t* const* mine_map) const;
    View* FindView(int32_t risk_level, int32_t armor, int32_t caution_level) const;
    View* AddView(int32_t risk_level, int32_t armor, int32_t caution_level);
    uint32_t GetColumnChange(const View& view, int32_t grid_x) const;
    void RefreshView(View& view, const int8_t* const* mine_map);
    void ComputeColumn(const ClassTerms& terms, const View& view, int32_t grid_x, int16_t* column,
                       const int8_t* const* mine_map);
#if !defined(NDEBUG)
    void CheckView(View& view, const int8_t* const* mine_map) const;
    void CheckDefenders();
#endif
    void ListDefender(Source& source);
    void UnlistDefender(Source& source);
    int32_t GetDefenderBlock(int32_t grid_x, int32_t grid_y) const;
    int32_t GetCellShots(const Source& source, Point site, int32_t target_class, int32_t horizon) const;
    static Defender MakeDefender(const Source& source, int32_t cell_shots);
    static bool IsReactingFirst(const Defender& defender, const Defender& other);
    static bool IsProvoked(const Defender& defender, const Stop& stop);
    static int32_t GetShotDamage(const Defender& defender, int32_t target_class, int32_t armor);

    static int32_t SumTerms(const GroupTerms& group, int32_t index);
    static void SumColumn(const GroupTerms& group, int32_t index, int32_t count, int32_t* sums);
    static bool IsGroupRead(int32_t group, int32_t caution_level);
    static int32_t GetTargetClass(int32_t risk_level);
    static bool IsMineBeliefRead(int32_t risk_level);
    static SightKey MakeSightKey(const SpottedUnit& record);
    static DisabledKey MakeDisabledKey(const SpottedUnit& record);
    static SourceKey MakeKey(const SpottedUnit& record, const SightKey& sight_key);
    static SupportKey MakeSupportKey(const UnitInfo& unit, uint8_t support);
};

void ThreatModel_BeginTick();

#endif /* THREATMODEL_HPP */
