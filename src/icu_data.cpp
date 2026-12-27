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

#include "icu_data.hpp"

#include <SDL3/SDL.h>
#include <unicode/uclean.h>
#include <unicode/udata.h>

#include <map>
#include <set>
#include <utility>

#include "rpk/rpk_unpack.hpp"

/* ICU reads the registered packages where they are. Their items are aligned to 16 bytes, as every allocation is. */
static_assert(__STDCPP_DEFAULT_NEW_ALIGNMENT__ >= 16);

static std::map<std::string, std::vector<uint8_t>> IcuData_Packages;

bool IcuData_SetLanguages(const std::vector<uint8_t>& resource, const std::vector<std::string>& languages) {
    std::set<std::string> names(languages.begin(), languages.end());
    std::map<std::string, std::vector<uint8_t>> packages;
    bool result{true};

    names.insert("shared");

    for (const std::string& name : names) {
        if (!IcuData_Packages.contains(name)) {
            packages[name] = Rpk::UnpackPart(resource, name);

            if (packages[name].empty()) {
                SDL_Log("IcuData: there is no data for '%s'.", name.c_str());

                result = false;
            }
        }
    }

    if (result && (!packages.empty() || names.size() < IcuData_Packages.size())) {
        UErrorCode status{U_ZERO_ERROR};

        u_cleanup();

        for (const std::string& name : names) {
            if (IcuData_Packages.contains(name)) {
                packages[name] = std::move(IcuData_Packages[name]);
            }
        }

        IcuData_Packages = std::move(packages);

        for (const auto& [name, package] : IcuData_Packages) {
            udata_setCommonData(package.data(), &status);
        }

        /* A warning says that ICU has no place left for the package. */
        result = status == U_ZERO_ERROR;
    }

    return result;
}
