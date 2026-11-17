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
#include <unordered_map>
#include <vector>

#include "spottedunit.hpp"

// the fire a team believes its enemies can direct at each cell, built from its records
class ThreatModel {
public:
    enum : uint8_t {
        CLASS_LAND,
        CLASS_SEA,
        CLASS_AIR,
        CLASS_SUBMARINE,
        CLASS_COUNT,
    };

    ThreatModel();
    ~ThreatModel();

    void Reset();
    void Update(const SmartList<SpottedUnit>& records, uint32_t epoch);
    bool IsBuilt() const;
    int32_t GetDamage(Point site, int32_t target_class, int32_t armor, int32_t caution_level, int32_t ground_support,
                      int32_t air_support) const;

    static int32_t GetTargetClass(int32_t risk_level);

private:
    enum : uint8_t {
        GROUP_REACTION,
        GROUP_DIRECT,
        GROUP_APPROACH_GROUND,
        GROUP_APPROACH_AIR,
        GROUP_COUNT,
    };

    static constexpr int32_t BUCKET_LIMIT = 16;
    static constexpr int32_t BUCKET_COUNT =
        static_cast<int32_t>(CLASS_COUNT) * static_cast<int32_t>(GROUP_COUNT) * BUCKET_LIMIT;

    struct Bucket {
        int32_t attack{0};
        int32_t users{0};
        std::vector<int16_t> shots;
    };

    struct Run {
        uint16_t bucket;
        int16_t grid_x;
        int16_t grid_y_first;
        int16_t grid_y_last;
        int16_t weight;
    };

    struct SourceKey {
        bool is_source{false};
        bool is_air{false};
        bool is_move_and_fire{false};
        ResourceID unit_type{INVALID_ID};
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

    struct Source {
        SmartPointer<SpottedUnit> record;
        SourceKey key;
        std::vector<Run> runs;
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
    std::unordered_map<SpottedUnit*, Source> sources;
    std::vector<SpottedUnit*> visible_records;

    void Allocate();
    void Reconcile(const SmartList<SpottedUnit>& records);
    void RefreshVisible();
    void Restamp(Source& source, const SourceKey& key);
    void Stamp(Source& source);
    void Unstamp(Source& source);
    void AddDisc(Source& source, int32_t target_class, int32_t group, int32_t attack, int32_t radius, int32_t weight,
                 bool is_water_only);
    void AddRun(Source& source, uint16_t bucket, int32_t grid_x, int32_t grid_y_first, int32_t grid_y_last,
                int32_t weight);
    uint16_t FindBucket(int32_t target_class, int32_t group, int32_t attack);
    void MergeBucket(uint16_t from, uint16_t to);
    int32_t SumGroup(int32_t target_class, int32_t group, int32_t index, int32_t armor) const;

    static SourceKey MakeKey(const SpottedUnit& record);
};

void ThreatModel_BeginTick();

#endif /* THREATMODEL_HPP */
