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

#ifndef LANGUAGE_HPP
#define LANGUAGE_HPP

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "message.hpp"

class MessageFormatter;

/* What the index of the text resource says about a language. A tag is the ICU locale ID in lower case. The fallbacks of
 * every language end in the first one of the index, which lacks no text.
 */
struct LanguageInfo {
    std::string tag;
    std::string name;
    std::string fallback;
    bool is_complete;
};

/* The texts of one language. Messages have keys, any other text is found by its place in the text resource, as in
 * "mission/campaign0001/title".
 */
class Language {
    const std::string m_tag;
    std::string m_plural_form;
    std::string m_number_rules;
    std::unordered_map<uint32_t, std::string> m_messages;
    std::unordered_map<std::string, std::string> m_texts;

public:
    explicit Language(const std::string& tag);

    [[nodiscard]] bool Load(const std::vector<uint8_t>& resource);

    [[nodiscard]] const std::string& GetTag() const;

    /* The form of a noun that names several things, empty if the language has none.
     */
    [[nodiscard]] const std::string& GetPluralForm() const;

    /* The rule sets for words and endings that follow the sound of a number, as ICU's RuleBasedNumberFormat reads them,
     * empty if the language has none.
     */
    [[nodiscard]] const std::string& GetNumberRules() const;

    [[nodiscard]] const std::string* FindMessage(const uint32_t key) const;
    [[nodiscard]] const std::string* FindText(const std::string& place) const;
};

/* The languages of the text resource. A text comes from the active language, or else from the first of its fallbacks
 * that has it. Languages stay loaded, so a text that was handed out stays valid when the language changes.
 */
class Languages {
    const MessageTeamLookup m_get_team;
    std::vector<LanguageInfo> m_index;
    std::map<std::string, std::unique_ptr<Language>> m_languages;
    std::vector<const Language*> m_active;
    std::unique_ptr<MessageFormatter> m_formatter;
    std::unordered_map<const std::string*, std::string> m_formatted;
    std::unordered_map<uint32_t, std::string> m_missing;
    const std::string m_empty;

    [[nodiscard]] const LanguageInfo* FindInfo(const std::string& tag) const;
    [[nodiscard]] const std::string* FindMessage(const uint32_t key) const;
    [[nodiscard]] const std::string& GetMissingMessage(const uint32_t key);
    [[nodiscard]] MessageFormatter& GetFormatter();

public:
    /* Messages with teams need the function that names them.
     */
    explicit Languages(const MessageTeamLookup get_team = nullptr);
    ~Languages();

    [[nodiscard]] bool LoadIndex(const std::vector<uint8_t>& resource);
    [[nodiscard]] const std::vector<LanguageInfo>& GetIndex() const;

    /* The tag if the game has the language, else the complete language that suits the preferred locales best.
     */
    [[nodiscard]] std::string Select(const std::string& tag, const std::vector<std::string>& preferred) const;

    /* The language and its fallbacks in turn.
     */
    [[nodiscard]] std::vector<std::string> GetChain(const std::string& tag) const;

    [[nodiscard]] bool SetLanguage(const std::string& tag, const std::vector<uint8_t>& resource);
    [[nodiscard]] const std::string& GetLanguage() const;

    /* Lets go of every object of ICU, which has to happen before ICU is reset. The next message makes them again.
     */
    void ReleaseFormatter();

    /* The text of a message without arguments.
     */
    [[nodiscard]] const std::string& GetMessage(const uint32_t key);

    /* A message in the active language, or in the first of its fallbacks that has a pattern for it.
     */
    [[nodiscard]] std::string Format(const Message& message);

    /* Empty if no language has the text.
     */
    [[nodiscard]] const std::string& GetText(const std::string& place) const;

    /* The plural of a noun at a place such as "unit/TANK", or its name if the language that names it has no plural for
     * it.
     */
    [[nodiscard]] const std::string& GetPlural(const std::string& noun) const;

    /* The language that the text comes from.
     */
    [[nodiscard]] const Language* FindLanguage(const std::string& place) const;
};

/* The part of a tag that names the language alone, as "es" of "es_419".
 */
[[nodiscard]] std::string Language_GetSubtag(const std::string& tag);

#endif /* LANGUAGE_HPP */
