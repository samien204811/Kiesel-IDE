#pragma once

#include "TextEditor.h"

#include <string>
#include <utility>

inline TextEditor::LanguageDefinition GetQuartzLanguageDefinition()
{
    TextEditor::LanguageDefinition lang;
    lang.mName = "Quartz";

    // --------------------------------------------------
    // Keywords
    // --------------------------------------------------

    static const char *const keywords[] = { // Modules and ports
                                            "module",
                                            "input",
                                            "output",
                                            "inout",

                                            // Memory and events
                                            "event",
                                            "mem",
                                            "emit",

                                            // Types
                                            "bool",
                                            "nat",
                                            "int",
                                            "real",
                                            "bv",
                                            "bitvector",

                                            // Temporal constructs
                                            "pause",
                                            "next",
                                            "now",
                                            "await",

                                            // Control flow
                                            "if",
                                            "else",
                                            "then",
                                            "loop",
                                            "while",
                                            "do",
                                            "for",

                                            // Abortion and synchronization
                                            "abort",
                                            "when",
                                            "immediate",
                                            "weak",
                                            "suspend",

                                            // Concurrency and choices
                                            "par",
                                            "choose",

                                            // Verification
                                            "assert",
                                            "assume",
                                            "during",

                                            // Boolean literals
                                            "true",
                                            "false"};

    for (const char *keyword : keywords)
        lang.mKeywords.insert(keyword);

    // 1. Declarations
    lang.mTokenRegexStrings.push_back(
        {R"(\b(module|input|output|inout|event|mem)\b)", TextEditor::PaletteIndex::Keyword});

    // 2. Control flow
    lang.mTokenRegexStrings.push_back(
        {R"(\b(if|else|then|loop|while|do|for|abort|when|immediate|weak|suspend)\b)",
         TextEditor::PaletteIndex::PreprocIdentifier});

    // 3. Reactive and temporal operators
    lang.mTokenRegexStrings.push_back({R"(\b(pause|await|next|now|emit|par|choose|during)\b)",
                                       TextEditor::PaletteIndex::Preprocessor});

    // 4. Data types
    lang.mTokenRegexStrings.push_back(
        {R"(\b(bool|nat|int|real|bv|bitvector)\b)", TextEditor::PaletteIndex::KnownIdentifier});

    // 5. Boolean literals
    lang.mTokenRegexStrings.push_back({R"(\b(true|false)\b)", TextEditor::PaletteIndex::Number});

    // 6. Assertions
    lang.mTokenRegexStrings.push_back({R"(\b(assert|assume)\b)", TextEditor::PaletteIndex::Keyword});
    lang.mTokenRegexStrings.push_back(
        std::make_pair(std::string("\\b(bool|nat|int|real|bv|bitvector)\\b"),
                       TextEditor::PaletteIndex::KnownIdentifier));

    // --------------------------------------------------
    // Averest toolchain identifiers
    // --------------------------------------------------

    static const char *const identifiers[] = {"qrz2aifs",
                                              "qrz2aifm",
                                              "aif2mnc",
                                              "aif2smv",
                                              "aif2crc",
                                              "mnc2dpn",
                                              "mnc2cfg",
                                              "mnc2cdfg",
                                              "simul",
                                              "check"};

    for (const char *identifier : identifiers) {
        TextEditor::Identifier info;
        info.mDeclaration = "Averest toolchain command";

        lang.mIdentifiers.insert(std::make_pair(std::string(identifier), info));
    }

    // --------------------------------------------------
    // Comments
    // --------------------------------------------------

    lang.mSingleLineComment = "//";
    lang.mCommentStart = "/*";
    lang.mCommentEnd = "*/";

    // --------------------------------------------------
    // Language settings
    // --------------------------------------------------

    lang.mCaseSensitive = true;
    lang.mAutoIndentation = true;
    lang.mPreprocChar = '#';

    // --------------------------------------------------
    // Strings
    // --------------------------------------------------

    lang.mTokenRegexStrings.push_back(
        std::make_pair(std::string("L?\"(\\\\.|[^\"\\\\])*\""), TextEditor::PaletteIndex::String));

    // --------------------------------------------------
    // Character literals
    // --------------------------------------------------

    lang.mTokenRegexStrings.push_back(
        std::make_pair(std::string("'(\\\\.|[^'\\\\])'"), TextEditor::PaletteIndex::CharLiteral));

    // --------------------------------------------------
    // Numbers
    // --------------------------------------------------

    lang.mTokenRegexStrings.push_back(
        std::make_pair(std::string("\\b(0[xX][0-9a-fA-F]+|[0-9]+(\\.[0-9]+)?)\\b"),
                       TextEditor::PaletteIndex::Number));

    // --------------------------------------------------
    // Preprocessor directives
    // --------------------------------------------------

    lang.mTokenRegexStrings.push_back(std::make_pair(std::string("[ \\t]*#[ \\t]*[a-zA-Z_]+"),
                                                     TextEditor::PaletteIndex::Preprocessor));

    // --------------------------------------------------
    // Operators
    // --------------------------------------------------

    lang.mTokenRegexStrings.push_back(
        std::make_pair(std::string("(<->|->|==|!=|<=|>=|&&|\\|\\||"
                                   ":=|::=|\\+|-|\\*|/|%|&|\\||!|~|=|<|>)"),
                       TextEditor::PaletteIndex::Punctuation));

    return lang;
}
