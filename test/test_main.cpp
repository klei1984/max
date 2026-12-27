/* Copyright (c) 2023 M.A.X. Port Team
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

#include "test_main.hpp"

#include <gtest/gtest.h>

#include <cstdio>
#include <cstdlib>
#include <vector>

#include "icu_data.hpp"
#include "language.hpp"
#include "rpk/rpk_res.hpp"

bool TestMain_SetIcuLanguage(const std::string& tag) {
    static std::vector<uint8_t> resource;
    std::string error;

    return (!resource.empty() || Rpk::ReadFile(MAX_TESTS_ICU_DATA, resource, error)) &&
           IcuData_SetLanguages(resource, {"en", Language_GetSubtag(tag)});
}

int main(int argc, char** argv) {
    int result = EXIT_FAILURE;

    ::testing::InitGoogleTest(&argc, argv);

    if (TestMain_SetIcuLanguage("en_us")) {
        result = RUN_ALL_TESTS();

    } else {
        fprintf(stderr, "Failed to load the ICU data %s.\n", MAX_TESTS_ICU_DATA);
    }

    return result;
}
