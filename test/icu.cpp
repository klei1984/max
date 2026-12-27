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

#include <gtest/gtest.h>
#include <unicode/brkiter.h>
#include <unicode/bytestream.h>
#include <unicode/casemap.h>
#include <unicode/listformatter.h>
#include <unicode/locid.h>
#include <unicode/msgfmt.h>
#include <unicode/normalizer2.h>
#include <unicode/plurrule.h>
#include <unicode/uchar.h>
#include <unicode/ugender.h>
#include <unicode/ures.h>
#include <unicode/uversion.h>

#include <iterator>
#include <memory>
#include <ostream>
#include <set>
#include <string>
#include <vector>

#include "language.hpp"
#include "rpk/rpk_res.hpp"
#include "rpk/rpk_unpack.hpp"
#include "test_main.hpp"

struct IcuTestLocale {
    const char* tag;
    const char* cardinal;
    const char* ordinal;
    const char* message;
    const char* list;
    UGender mixed_list;
    UGender female_list;
};

/* The language variants with their plural categories, a formatted message and list, and list genders. */
static const IcuTestLocale IcuTest_Locales[] = {
    {"en_us", "one other", "one two few other", "1.5|other", "A, B, and C", UGENDER_OTHER, UGENDER_OTHER},
    {"en_gb", "one other", "one two few other", "1.5|other", "A, B and C", UGENDER_OTHER, UGENDER_OTHER},
    {"en_au", "one other", "one two few other", "1.5|other", "A, B and C", UGENDER_OTHER, UGENDER_OTHER},
    {"ru_ru", "one few many other", "other", "1,5|few", "A, B и C", UGENDER_MALE, UGENDER_FEMALE},
    {"es_es", "one many other", "one other", "1,5|other", "A, B y C", UGENDER_MALE, UGENDER_FEMALE},
    {"es_419", "one many other", "one other", "1.5|other", "A, B y C", UGENDER_MALE, UGENDER_FEMALE},
    {"pt_br", "one many other", "other", "1,5|other", "A, B e C", UGENDER_MALE, UGENDER_FEMALE},
    {"pt_pt", "one many other", "other", "1,5|other", "A, B e C", UGENDER_MALE, UGENDER_FEMALE},
    {"de_de", "one other", "other", "1,5|other", "A, B und C", UGENDER_OTHER, UGENDER_OTHER},
    {"fr_fr", "one many other", "one other", "1,5|other", "A, B et C", UGENDER_MALE, UGENDER_FEMALE},
    {"pl_pl", "one few many other", "other", "1,5|few", "A, B i C", UGENDER_MALE, UGENDER_FEMALE},
    {"tr_tr", "one other", "other", "1,5|other", "A, B ve C", UGENDER_OTHER, UGENDER_OTHER},
    {"uk_ua", "one few many other", "few other", "1,5|few", "A, B і C", UGENDER_MALE, UGENDER_FEMALE},
    {"it_it", "one many other", "many other", "1,5|other", "A, B e C", UGENDER_MALE, UGENDER_FEMALE},
    {"cs_cz", "one few many other", "other", "1,5|few", "A, B a C", UGENDER_MALE, UGENDER_FEMALE},
    {"sk_sk", "one few many other", "other", "1,5|few", "A, B a C", UGENDER_MALE, UGENDER_FEMALE},
    {"hu_hu", "one other", "one other", "1,5|other", "A, B és C", UGENDER_OTHER, UGENDER_OTHER},
    {"sr_rs", "one few other", "other", "1,5|few", "A, B и C", UGENDER_MALE, UGENDER_FEMALE},
    {"sr_latn_rs", "one few other", "other", "1,5|few", "A, B i C", UGENDER_MALE, UGENDER_FEMALE},
    {"bg_bg", "one other", "one two few other", "1,5|other", "A, B и C", UGENDER_OTHER, UGENDER_OTHER},
    {"nl_nl", "one other", "other", "1,5|other", "A, B en C", UGENDER_MALE, UGENDER_FEMALE},
};

class IcuLocaleTest : public ::testing::TestWithParam<IcuTestLocale> {
protected:
    void SetUp() override { ASSERT_TRUE(TestMain_SetIcuLanguage(GetParam().tag)); }
};

static void PrintTo(const IcuTestLocale& locale, std::ostream* const stream) { *stream << locale.tag; }

static std::string IcuTest_LocaleName(const ::testing::TestParamInfo<IcuTestLocale>& info) { return info.param.tag; }

/* Plural categories of a locale in the order of CLDR, separated by spaces. */
static std::string IcuTest_PluralCategories(const icu::Locale& locale, const UPluralType type) {
    static constexpr const char* Categories[] = {"zero", "one", "two", "few", "many", "other"};
    UErrorCode status = U_ZERO_ERROR;
    const std::unique_ptr<icu::PluralRules> rules(icu::PluralRules::forLocale(locale, type, status));
    std::string result;

    EXPECT_TRUE(U_SUCCESS(status)) << u_errorName(status);

    for (const char* const category : Categories) {
        if (rules && rules->isKeyword(icu::UnicodeString::fromUTF8(category))) {
            if (!result.empty()) {
                result += ' ';
            }

            result += category;
        }
    }

    return result;
}

/* The status of opening the main resource bundle of a locale; U_USING_DEFAULT_WARNING means it fell back to root. */
static UErrorCode IcuTest_OpenBundle(const icu::Locale& locale) {
    UErrorCode status = U_ZERO_ERROR;
    UResourceBundle* const bundle = ures_open(nullptr, locale.getName(), &status);

    ures_close(bundle);

    return status;
}

/* A message with a number and a plural argument. ICU reports U_USING_DEFAULT_WARNING for every value that a locale
 * inherits from root, so only failures count.
 */
static std::string IcuTest_FormatMessage(const icu::Locale& locale) {
    const icu::Formattable arguments[] = {icu::Formattable(1.5), icu::Formattable(static_cast<int32_t>(2))};
    UErrorCode status = U_ZERO_ERROR;
    UParseError parse_error;
    const icu::MessageFormat format(
        icu::UnicodeString::fromUTF8("{0, number}|{1, plural, one {one} few {few} many {many} other {other}}"), locale,
        parse_error, status);
    icu::FieldPosition position;
    icu::UnicodeString text;
    std::string result;

    format.format(arguments, static_cast<int32_t>(std::size(arguments)), text, position, status);

    EXPECT_TRUE(U_SUCCESS(status)) << u_errorName(status);

    return text.toUTF8String(result);
}

/* Three items joined by the "and" pattern of a locale. */
static std::string IcuTest_FormatList(const icu::Locale& locale) {
    const icu::UnicodeString items[] = {icu::UnicodeString::fromUTF8("A"), icu::UnicodeString::fromUTF8("B"),
                                        icu::UnicodeString::fromUTF8("C")};
    UErrorCode status = U_ZERO_ERROR;
    const std::unique_ptr<icu::ListFormatter> formatter(
        icu::ListFormatter::createInstance(locale, ULISTFMT_TYPE_AND, ULISTFMT_WIDTH_WIDE, status));
    icu::UnicodeString text;
    std::string result;

    if (formatter) {
        formatter->format(items, static_cast<int32_t>(std::size(items)), text, status);
    }

    EXPECT_TRUE(U_SUCCESS(status)) << u_errorName(status);

    return text.toUTF8String(result);
}

/* The gender of a list of two items by the list gender rule of a locale. */
static UGender IcuTest_ListGender(const icu::Locale& locale, const UGender first, const UGender second) {
    const UGender genders[] = {first, second};
    UErrorCode status = U_ZERO_ERROR;
    const UGenderInfo* const info = ugender_getInstance(locale.getName(), &status);
    UGender result = UGENDER_OTHER;

    if (info) {
        result = ugender_getListGender(info, genders, static_cast<int32_t>(std::size(genders)), &status);
    }

    EXPECT_TRUE(U_SUCCESS(status)) << u_errorName(status);

    return result;
}

/* Line break positions of a text by the rules of a locale. */
static std::vector<int32_t> IcuTest_LineBreaks(const icu::Locale& locale, const char* const text) {
    const icu::UnicodeString string = icu::UnicodeString::fromUTF8(text);
    UErrorCode status = U_ZERO_ERROR;
    const std::unique_ptr<icu::BreakIterator> iterator(icu::BreakIterator::createLineInstance(locale, status));
    std::vector<int32_t> result;

    EXPECT_TRUE(U_SUCCESS(status)) << u_errorName(status);

    if (iterator) {
        iterator->setText(string);

        for (int32_t position = iterator->first(); position != icu::BreakIterator::DONE; position = iterator->next()) {
            result.push_back(position);
        }
    }

    return result;
}

/* Upper case by the case rules of a locale. */
static std::string IcuTest_ToUpper(const char* locale, const char* text) {
    std::string result;
    icu::StringByteSink<std::string> sink(&result);
    UErrorCode status = U_ZERO_ERROR;

    icu::CaseMap::utf8ToUpper(locale, 0, text, sink, nullptr, status);

    EXPECT_TRUE(U_SUCCESS(status)) << u_errorName(status);

    return result;
}

/* Capital first letter by the case rules of a locale, the rest unchanged. */
static std::string IcuTest_ToCapital(const char* locale, const char* text) {
    std::string result;
    icu::StringByteSink<std::string> sink(&result);
    UErrorCode status = U_ZERO_ERROR;

    icu::CaseMap::utf8ToTitle(locale, U_TITLECASE_WHOLE_STRING | U_TITLECASE_NO_LOWERCASE, nullptr, text, sink, nullptr,
                              status);

    EXPECT_TRUE(U_SUCCESS(status)) << u_errorName(status);

    return result;
}

/* Normalization Form C. */
static std::string IcuTest_ToNfc(const char* text) {
    std::string result;
    icu::StringByteSink<std::string> sink(&result);
    UErrorCode status = U_ZERO_ERROR;
    const icu::Normalizer2* nfc = icu::Normalizer2::getNFCInstance(status);

    if (U_SUCCESS(status)) {
        nfc->normalizeUTF8(0, text, sink, nullptr, status);
    }

    EXPECT_TRUE(U_SUCCESS(status)) << u_errorName(status);

    return result;
}

TEST(IcuTest, Version) {
    UVersionInfo version;
    char text[U_MAX_VERSION_STRING_LENGTH];

    EXPECT_STREQ(U_ICU_VERSION, "79.1");

    u_getVersion(version);
    u_versionToString(version, text);

    EXPECT_STREQ(text, "79.1");

    u_getUnicodeVersion(version);
    u_versionToString(version, text);

    EXPECT_STREQ(text, "18.0");
}

TEST(IcuTest, Nfc) {
    EXPECT_EQ(IcuTest_ToNfc("e\u0301"), "\u00E9");
    EXPECT_EQ(IcuTest_ToNfc("o\u030B"), "\u0151");
    EXPECT_EQ(IcuTest_ToNfc("\u212B"), "\u00C5");
    EXPECT_EQ(IcuTest_ToNfc("\u00E9t\u00E9"), "\u00E9t\u00E9");
    EXPECT_EQ(IcuTest_ToNfc(""), "");
}

TEST(IcuTest, Casing) {
    EXPECT_EQ(IcuTest_ToUpper("", "istasyon"), "ISTASYON");
    EXPECT_EQ(IcuTest_ToUpper("tr", "istasyon"), "\u0130STASYON");
    EXPECT_EQ(IcuTest_ToCapital("tr", "istasyon"), "\u0130stasyon");
    EXPECT_EQ(IcuTest_ToUpper("de", "stra\u00DFe"), "STRASSE");
    EXPECT_EQ(IcuTest_ToCapital("nl", "ijsselmeer"), "IJsselmeer");
    EXPECT_EQ(IcuTest_ToCapital("en", "ijsselmeer"), "Ijsselmeer");
    EXPECT_EQ(IcuTest_ToCapital("hu", "\u0151shaj\u00F3k"), "\u0150shaj\u00F3k");
}

/* PATCHES.RES holds the generated packages, one that all languages share and one for each language. */
TEST(IcuTest, PackedData) {
    std::vector<uint8_t> image;
    std::vector<uint8_t> generated;
    std::vector<uint8_t> packed;
    std::vector<Rpk::ResEntry> entries;
    std::set<std::string> parts;
    std::string error;

    ASSERT_TRUE(Rpk::ReadFile(MAX_TESTS_PATCHES, image, error)) << error;
    ASSERT_TRUE(Rpk::ParseRes(image, entries, error)) << error;
    ASSERT_TRUE(Rpk::ReadFile(MAX_TESTS_ICU_DATA, generated, error)) << error;

    for (const auto& entry : entries) {
        if (entry.name == "ICU_DATA") {
            packed = entry.data;
        }
    }

    EXPECT_EQ(packed, generated);

    for (const auto& part : Rpk::ReadPartTable(packed)) {
        parts.insert(part.name);
    }

    EXPECT_TRUE(parts.contains("shared"));

    for (const IcuTestLocale& locale : IcuTest_Locales) {
        EXPECT_TRUE(parts.contains(Language_GetSubtag(locale.tag))) << locale.tag;
    }
}

/* ICU has the data of the chosen languages only, and keeps it when a language without data is asked for. */
TEST(IcuTest, LanguagesComeAndGo) {
    for (const char* const tag : {"hu_hu", "tr_tr", "hu_hu"}) {
        ASSERT_TRUE(TestMain_SetIcuLanguage(tag));
        EXPECT_NE(IcuTest_OpenBundle(icu::Locale(tag)), U_USING_DEFAULT_WARNING) << tag;
        EXPECT_NE(IcuTest_OpenBundle(icu::Locale("en_us")), U_USING_DEFAULT_WARNING) << tag;
        EXPECT_EQ(IcuTest_OpenBundle(icu::Locale("de_de")), U_USING_DEFAULT_WARNING) << tag;
    }

    EXPECT_FALSE(TestMain_SetIcuLanguage("xx_yy"));
    EXPECT_NE(IcuTest_OpenBundle(icu::Locale("hu_hu")), U_USING_DEFAULT_WARNING);
}

TEST_P(IcuLocaleTest, LocaleData) {
    const UErrorCode status = IcuTest_OpenBundle(icu::Locale(GetParam().tag));

    EXPECT_TRUE(U_SUCCESS(status) && status != U_USING_DEFAULT_WARNING) << u_errorName(status);
}

TEST_P(IcuLocaleTest, PluralCategories) {
    const icu::Locale locale = icu::Locale(GetParam().tag);

    EXPECT_EQ(IcuTest_PluralCategories(locale, UPLURAL_TYPE_CARDINAL), GetParam().cardinal);
    EXPECT_EQ(IcuTest_PluralCategories(locale, UPLURAL_TYPE_ORDINAL), GetParam().ordinal);
}

TEST_P(IcuLocaleTest, Message) {
    EXPECT_EQ(IcuTest_FormatMessage(icu::Locale(GetParam().tag)), GetParam().message);
}

TEST_P(IcuLocaleTest, List) { EXPECT_EQ(IcuTest_FormatList(icu::Locale(GetParam().tag)), GetParam().list); }

TEST_P(IcuLocaleTest, ListGender) {
    const icu::Locale locale = icu::Locale(GetParam().tag);

    EXPECT_EQ(IcuTest_ListGender(locale, UGENDER_MALE, UGENDER_FEMALE), GetParam().mixed_list);
    EXPECT_EQ(IcuTest_ListGender(locale, UGENDER_FEMALE, UGENDER_FEMALE), GetParam().female_list);
}

TEST_P(IcuLocaleTest, LineBreak) {
    EXPECT_EQ(IcuTest_LineBreaks(icu::Locale(GetParam().tag), "one two-three"),
              (std::vector<int32_t>{0, 4, 8, 13}));
}

INSTANTIATE_TEST_SUITE_P(Tags, IcuLocaleTest, ::testing::ValuesIn(IcuTest_Locales), IcuTest_LocaleName);
