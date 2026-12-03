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

#include "rpk_encoding.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

TEST(RpkEncoding, ZerosGiveTheRepeatingKey) {
    std::vector<uint8_t> data(sizeof(Rpk::EncodingKey) * 2 + 3, 0);

    Rpk::Encode(data.data(), data.size());

    for (size_t i = 0; i < data.size(); ++i) {
        EXPECT_EQ(data[i], Rpk::EncodingKey[i % sizeof(Rpk::EncodingKey)]) << "byte " << i;
    }
}

TEST(RpkEncoding, DecodeReversesEncode) {
    const std::string text = "{\"$schema\":\"http://json-schema.org/draft-07/schema#\",\"value\":1}";
    std::vector<uint8_t> data(text.begin(), text.end());

    Rpk::Encode(data.data(), data.size());
    EXPECT_NE(std::string(data.begin(), data.end()), text);

    Rpk::Decode(data.data(), data.size());
    EXPECT_EQ(std::string(data.begin(), data.end()), text);
}
