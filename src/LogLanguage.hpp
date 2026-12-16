#pragma once

#include "TextEditor.h"

#include <string>
#include <utility>

inline TextEditor::LanguageDefinition GetLogLanguageDefinition()
{
    TextEditor::LanguageDefinition lang;
    lang.mName = "KieselLog";

    // Keywords used by Kiesel/Averest log output.
    static const char *const keywords[] = {"System",
                                           "Engine",
                                           "Frames",
                                           "Variables",
                                           "Execution",
                                           "trace",
                                           "Step",
                                           "bool",
                                           "int",
                                           "nat",
                                           "real",
                                           "bv",
                                           "abbreviation",
                                           "event",
                                           "local",
                                           "default",
                                           "memorized",
                                           "true",
                                           "false"};

    for (const char *kw : keywords)
        lang.mKeywords.insert(kw);

    // 1. Main banner
    lang.mTokenRegexStrings.push_back({R"(===.*===)", TextEditor::PaletteIndex::Keyword});

    // 2. Section headings
    lang.mTokenRegexStrings.push_back(
        {R"(^(Variables:|Execution trace:))", TextEditor::PaletteIndex::Keyword});
    // 3. Metadata labels
    lang.mTokenRegexStrings.push_back(
        {R"(\b(System|Engine|Frames|Step):?)", TextEditor::PaletteIndex::Preprocessor});

    // 4. Status tags
    lang.mTokenRegexStrings.push_back(
        {R"(\[(Success|Initialization|Kiesel|Renamed|Created|Deleted)\])",
         TextEditor::PaletteIndex::Preprocessor});

    lang.mTokenRegexStrings.push_back(
        {R"(\[(Error|Failed|Warning|Info)\])", TextEditor::PaletteIndex::PreprocIdentifier});

    // 5. Variable types and metadata
    lang.mTokenRegexStrings.push_back(
        {R"(\[(bool|int|nat|real|bv)[^\]]*\])", TextEditor::PaletteIndex::KnownIdentifier});

    // 6. Boolean values
    lang.mTokenRegexStrings.push_back({R"(\b(true|false)\b)", TextEditor::PaletteIndex::Keyword});

    // 7. Internal variable identifiers
    lang.mTokenRegexStrings.push_back(
        {R"(\b__[A-Za-z0-9_]+\b)", TextEditor::PaletteIndex::Identifier});

    // 8. Numeric values
    lang.mTokenRegexStrings.push_back({R"(\b[0-9]+\b)", TextEditor::PaletteIndex::Number});

    // 9. Table separators
    lang.mTokenRegexStrings.push_back({R"(\t+)", TextEditor::PaletteIndex::Punctuation});

    lang.mCaseSensitive = true;
    lang.mAutoIndentation = false;

    return lang;
}