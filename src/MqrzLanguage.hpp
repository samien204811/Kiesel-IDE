#pragma once

#include "TextEditor.h"

#include <string>
#include <utility>

inline const TextEditor::LanguageDefinition &GetMqrzLanguageDefinition() {
    static const TextEditor::LanguageDefinition lang = []() {
        TextEditor::LanguageDefinition def;
        def.mName = "MQrz";

        // Language keywords and declarations
        static constexpr const char *keywords[] = {
            "pin",
            "const",
            "input",
            "output",
            "write",
            "pause",
            "loop",
            "halt",
            "int",
            "bool",
            "true",
            "false"
        };

        for (const char *keyword: keywords)
            def.mKeywords.insert(keyword);

        // 1. Pin and constant declarations
        def.mTokenRegexStrings.emplace_back(
            R"(\b(pin|const)\b)",
            TextEditor::PaletteIndex::Keyword
        );

        // 2. Hardware directions and operations
        def.mTokenRegexStrings.emplace_back(
            R"(\b(input|output|write|pause)\b)",
            TextEditor::PaletteIndex::Preprocessor
        );

        // 3. Control flow
        def.mTokenRegexStrings.emplace_back(
            R"(\b(loop|halt)\b)",
            TextEditor::PaletteIndex::PreprocIdentifier
        );

        // 4. Data types
        def.mTokenRegexStrings.emplace_back(
            R"(\b(int|bool)\b)",
            TextEditor::PaletteIndex::KnownIdentifier
        );

        // 5. Boolean literals
        def.mTokenRegexStrings.emplace_back(
            R"(\b(true|false)\b)",
            TextEditor::PaletteIndex::Number
        );

        // 6. Strings
        def.mTokenRegexStrings.emplace_back(
            R"("(\\.|[^"\\])*")",
            TextEditor::PaletteIndex::String
        );

        // 7. Numeric literals
        def.mTokenRegexStrings.emplace_back(
            R"(\b(0[xX][0-9a-fA-F]+|[0-9]+)\b)",
            TextEditor::PaletteIndex::Number
        );

        // 8. Operators and punctuation
        def.mTokenRegexStrings.emplace_back(
            R"((==|!=|<=|>=|=|\+|-|\*|/|%|<|>|!|&&|\|\||\{|\}|\(|\)|;|,))",
            TextEditor::PaletteIndex::Punctuation
        );

        // Comments
        def.mSingleLineComment = "//";
        def.mCommentStart = "/*";
        def.mCommentEnd = "*/";

        def.mCaseSensitive = true;
        def.mAutoIndentation = true;

        return def;
    }();

    return lang;
}
