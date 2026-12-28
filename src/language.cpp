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

#include "language.hpp"

#include <SDL3/SDL.h>
#include <unicode/localematcher.h>
#include <unicode/locid.h>

#include <format>
#include <nlohmann/json.hpp>
#include <stdexcept>

#include "message_formatter.hpp"
#include "rpk/rpk_unpack.hpp"

using json = nlohmann::json;

static void Language_AddTexts(const json& node, const std::string& place,
                              std::unordered_map<std::string, std::string>& texts);
static std::string Language_FindPluralForm(const json& forms);

/* Adds every text below a node.
 */
void Language_AddTexts(const json& node, const std::string& place,
                       std::unordered_map<std::string, std::string>& texts) {
    for (const auto& [key, value] : node.items()) {
        const std::string value_place = place + "/" + key;

        if (value.is_string()) {
            texts[value_place] = value.get<std::string>();

        } else if (value.is_structured()) {
            Language_AddTexts(value, value_place, texts);
        }
    }
}

/* The form of a noun that is its plural and nothing else, in the nominative if the language has cases.
 */
std::string Language_FindPluralForm(const json& forms) {
    std::string result;

    for (const auto& [form, features] : forms.items()) {
        json plural = {{"number", "plural"}};

        if (features.contains("case")) {
            plural["case"] = "nominative";
        }

        if (features == plural) {
            result = form;
        }
    }

    return result;
}

std::string Language_GetSubtag(const std::string& tag) { return tag.substr(0, tag.find('_')); }

Language::Language(const std::string& tag) : m_tag(tag) {}

bool Language::Load(const std::vector<uint8_t>& resource) {
    const std::vector<uint8_t> part = Rpk::UnpackPart(resource, m_tag);
    bool result{false};

    try {
        json content = json::parse(part.begin(), part.end());
        json& language = content.at("language");

        for (const auto& [key, message] : language.at("messages").items()) {
            m_messages[static_cast<uint32_t>(std::stoul(key, nullptr, 16))] = message.get<std::string>();
        }

        m_messages[Message_TextKey] = "{text}";
        m_messages[Message_LinesKey] = "{messages_lines}";

        language.erase("messages");

        m_plural_form =
            Language_FindPluralForm(language.value("grammar", json::object()).value("forms", json::object()));

        const json number_rules = language.value("numberRules", json::object());

        for (const auto& [name, rules] : number_rules.items()) {
            m_number_rules += name + ":" + rules.get<std::string>();
        }

        for (const auto& [type, texts] : content.items()) {
            Language_AddTexts(texts, type, m_texts);
        }

        result = true;

    } catch (const std::exception& e) {
        SDL_Log("Language: cannot load the texts of %s: %s.", m_tag.c_str(), e.what());
    }

    return result;
}

const std::string& Language::GetTag() const { return m_tag; }

const std::string& Language::GetPluralForm() const { return m_plural_form; }

const std::string& Language::GetNumberRules() const { return m_number_rules; }

const std::string* Language::FindMessage(const uint32_t key) const {
    const auto it = m_messages.find(key);

    return (it != m_messages.end()) ? &it->second : nullptr;
}

const std::string* Language::FindText(const std::string& place) const {
    const auto it = m_texts.find(place);

    return (it != m_texts.end()) ? &it->second : nullptr;
}

Languages::Languages(const MessageTeamLookup get_team) : m_get_team(get_team) {}

Languages::~Languages() {}

const LanguageInfo* Languages::FindInfo(const std::string& tag) const {
    const LanguageInfo* result{nullptr};

    for (const LanguageInfo& language : m_index) {
        if (language.tag == tag) {
            result = &language;
        }
    }

    return result;
}

bool Languages::LoadIndex(const std::vector<uint8_t>& resource) {
    const std::vector<uint8_t> part = Rpk::UnpackPart(resource, "index");

    m_index.clear();

    try {
        for (const json& language : json::parse(part.begin(), part.end())) {
            m_index.push_back({language.at("tag").get<std::string>(), language.at("name").get<std::string>(),
                               language.value("fallback", std::string()), language.at("complete").get<bool>()});
        }

    } catch (const std::exception& e) {
        SDL_Log("Languages: cannot load the index: %s.", e.what());

        m_index.clear();
    }

    return !m_index.empty();
}

const std::vector<LanguageInfo>& Languages::GetIndex() const { return m_index; }

std::string Languages::Select(const std::string& tag, const std::vector<std::string>& preferred) const {
    std::string result{tag};

    if (!FindInfo(tag)) {
        std::vector<std::string> tags;
        std::vector<icu::Locale> supported;
        std::vector<icu::Locale> desired;
        UErrorCode status{U_ZERO_ERROR};

        for (const LanguageInfo& language : m_index) {
            if (language.is_complete) {
                tags.push_back(language.tag);
                supported.emplace_back(language.tag.c_str());
            }
        }

        for (const std::string& locale : preferred) {
            desired.emplace_back(locale.c_str());
        }

        const icu::LocaleMatcher matcher =
            icu::LocaleMatcher::Builder().setSupportedLocales(supported.begin(), supported.end()).build(status);
        icu::Locale::RangeIterator<std::vector<icu::Locale>::const_iterator> locales(desired.cbegin(), desired.cend());
        const int32_t index = matcher.getBestMatchResult(locales, status).getSupportedIndex();

        result = (U_SUCCESS(status) && index >= 0) ? tags[index] : m_index.front().tag;
    }

    return result;
}

std::vector<std::string> Languages::GetChain(const std::string& tag) const {
    std::vector<std::string> result;

    for (const LanguageInfo* language = FindInfo(tag); language; language = FindInfo(language->fallback)) {
        result.push_back(language->tag);
    }

    return result;
}

bool Languages::SetLanguage(const std::string& tag, const std::vector<uint8_t>& resource) {
    const std::vector<std::string> chain = GetChain(tag);
    std::vector<const Language*> languages;

    for (const std::string& variant : chain) {
        auto it = m_languages.find(variant);

        if (it == m_languages.end()) {
            auto language = std::make_unique<Language>(variant);

            if (language->Load(resource)) {
                it = m_languages.emplace(variant, std::move(language)).first;
            }
        }

        if (it != m_languages.end()) {
            languages.push_back(it->second.get());
        }
    }

    const bool result = !chain.empty() && languages.size() == chain.size();

    if (result) {
        ReleaseFormatter();

        m_active = std::move(languages);
    }

    return result;
}

const std::string& Languages::GetLanguage() const { return m_active.empty() ? m_empty : m_active.front()->GetTag(); }

void Languages::ReleaseFormatter() { m_formatter.reset(); }

MessageFormatter& Languages::GetFormatter() {
    if (!m_formatter) {
        m_formatter = std::make_unique<MessageFormatter>(m_active, m_get_team);
    }

    return *m_formatter;
}

/* The pattern of a message in the active language, or in the first of its fallbacks where it is not empty.
 */
const std::string* Languages::FindMessage(const uint32_t key) const {
    const std::string* result{nullptr};

    for (size_t i = 0; i < m_active.size() && (!result || result->empty()); ++i) {
        const std::string* const message = m_active[i]->FindMessage(key);

        if (message) {
            result = message;
        }
    }

    return result;
}

/* Only a pattern with a quote or a brace differs from its text, which the game keeps like the pattern.
 */
const std::string& Languages::GetMessage(const uint32_t key) {
    const std::string* result = FindMessage(key);

    if (!result) {
        result = &GetMissingMessage(key);

    } else if (result->find_first_of("'{") != std::string::npos) {
        const auto [it, inserted] = m_formatted.try_emplace(result);

        if (inserted) {
            it->second = GetFormatter().Format(Message(key));
        }

        result = &it->second;
    }

    return *result;
}

std::string Languages::Format(const Message& message) {
    return FindMessage(message.GetKey()) ? GetFormatter().Format(message) : GetMissingMessage(message.GetKey());
}

const std::string& Languages::GetMissingMessage(const uint32_t key) {
    auto [it, inserted] = m_missing.try_emplace(key);

    if (inserted) {
        /* Several call sites pass language entries to printf style formatters, so the placeholder must not contain
         * any conversion specifier. It carries the key in the same notation the _() macro uses in the sources. */
        it->second = std::format("<missing string {:04x}>", key);

        SDL_Log("Languages: no language has message %04x.", key);
    }

    return it->second;
}

const std::string& Languages::GetText(const std::string& place) const {
    const Language* const language = FindLanguage(place);

    return language ? *language->FindText(place) : m_empty;
}

const std::string& Languages::GetPlural(const std::string& noun) const {
    const std::string name = noun + "/name";
    const Language* const language = FindLanguage(name);
    const std::string* result{&m_empty};

    if (language) {
        const std::string* const plural = language->FindText(noun + "/forms/" + language->GetPluralForm());

        result = plural ? plural : language->FindText(name);
    }

    return *result;
}

const Language* Languages::FindLanguage(const std::string& place) const {
    const Language* result{nullptr};

    for (size_t i = 0; i < m_active.size() && !result; ++i) {
        const std::string* const text = m_active[i]->FindText(place);

        if (text && !text->empty()) {
            result = m_active[i];
        }
    }

    return result;
}
