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

#ifndef RPK_TEXTS_HPP
#define RPK_TEXTS_HPP

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "rpk_json.hpp"

namespace Rpk {

/* An object of the game: its data, and its texts by language tag. */
struct TextObject {
    std::filesystem::path path;
    const Json* data{nullptr};
    std::map<std::string, const Json*> texts;
};

/* The objects of each type by their ids. The only object of a type has an empty id. */
using TextObjects = std::map<std::string, std::map<std::string, TextObject>>;

/* A text that a language lacks, and that no other variant of the language has to fall back to. The type is that of the
 * object, or "gender" or "form" for what a noun of the language lacks. */
struct MissingText {
    std::string tag;
    std::string type;
    std::string item;
};

/* Reads every JSON file below the folders, which the files name relative to base_dir. Adds each folder that it reads
 * to scanned. A text needs the data file of its object beside it. */
[[nodiscard]] bool LoadTextObjects(const std::filesystem::path& base_dir, const std::vector<std::string>& folders,
                                   JsonReader& reader, TextObjects& objects,
                                   std::vector<std::filesystem::path>& scanned, std::string& error);

/* One document of the data of objects of one type, keyed by their ids. */
[[nodiscard]] Json MergeObjects(const std::map<std::string, TextObject>& objects);

/* Checks the texts of every language against their data, and its nouns against its grammar. The base language has to
 * have every text, what the other languages lack is listed. */
[[nodiscard]] bool CheckTexts(const TextObjects& objects, std::vector<MissingText>& missing, std::string& error);

/* The languages with tag, name, fallback and completeness, in the order of LanguageTags. */
[[nodiscard]] Json BuildLanguageIndex(const TextObjects& objects);

/* Every text of one language by type and id. */
[[nodiscard]] Json MergeTexts(const TextObjects& objects, const std::string& tag);

/* One line for each language that lacks texts, with their number by type. */
[[nodiscard]] std::vector<std::string> SummarizeMissingTexts(const std::vector<MissingText>& missing);

}  // namespace Rpk

#endif /* RPK_TEXTS_HPP */
