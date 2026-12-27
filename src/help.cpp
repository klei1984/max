
/* Copyright (c) 2025 M.A.X. Port Team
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

#include "help.hpp"

#include <nlohmann/json.hpp>
#include <stdexcept>
#include <unordered_map>

#include "language.hpp"
#include "resource_manager.hpp"

using json = nlohmann::json;

struct Coordinates {
    uint32_t ux;
    uint32_t uy;
    uint32_t lx;
    uint32_t ly;
};

struct HelpArea {
    std::string entry;
    Coordinates coordinates;
};

struct HelpObject {
    std::unordered_map<std::string, std::vector<HelpArea>> sections;
};

static inline bool Help_IsInside(const Coordinates& coordinates, const uint32_t x, const uint32_t y) {
    return (x >= coordinates.ux) && (x <= coordinates.lx) && (y >= coordinates.uy) && (y <= coordinates.ly);
}

void from_json(const json& j, Coordinates& c) {
    j.at("ux").get_to(c.ux);
    j.at("uy").get_to(c.uy);
    j.at("lx").get_to(c.lx);
    j.at("ly").get_to(c.ly);
}

void from_json(const json& j, HelpObject& h) {
    for (const auto& [section, value] : j.at("help").items()) {
        std::vector<HelpArea> areas;

        for (const auto& [entry, area] : value.items()) {
            areas.push_back({entry, area.at("coordinates").get<Coordinates>()});
        }

        h.sections[section] = std::move(areas);
    }
}

Help::Help() : m_help(std::make_unique<HelpObject>()) {}

Help::~Help() {}

bool Help::LoadResource() {
    bool result{false};

    try {
        *m_help = json::parse(ResourceManager_ReadEncodedResource(SC_HELP)).get<HelpObject>();

        result = true;

    } catch (const std::exception& e) {
        SDL_Log("JSON parse error: %s.", e.what());
    }

    return result;
}

bool Help::GetEntry(const std::string& section, const int32_t position_x, const int32_t position_y, std::string& text) {
    bool result{false};

    if (m_help) {
        auto it = m_help->sections.find(section);

        if (it != m_help->sections.end()) {
            for (const auto& area : it->second) {
                if (Help_IsInside(area.coordinates, position_x, position_y)) {
                    text = ResourceManager_GetLanguages().GetText("help/help/" + section + "/" + area.entry);
                    result = true;

                    break;
                }
            }
        }
    }

    return result;
}
