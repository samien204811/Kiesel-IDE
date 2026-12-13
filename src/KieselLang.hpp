#pragma once
#include "TextEditor.h"

inline TextEditor::LanguageDefinition GetQuartzLanguageDefinition() {
    TextEditor::LanguageDefinition lang;
    lang.mName = "Quartz";

    static const char* const keywords[] = {
        "module", "input", "output", "inout", "event", "mem",
        "bool", "nat", "int", "real", "bv", "bitvector",
        "pause", "emit", "next", "now", "if", "else", "then",
        "loop", "while", "do", "for", "abort", "when", "immediate",
        "weak", "suspend", "await", "par", "choose", "assert",
        "assume", "during", "true", "false"
    };
    for (const char* k : keywords) lang.mKeywords.insert(k);

    static const char* const identifiers[] = {
        "qrz2aifs", "qrz2aifm", "aif2mnc", "aif2smv", "aif2crc",
        "mnc2dpn", "mnc2cfg", "mnc2cdfg", "simul", "check"
    };
    for (const char* id : identifiers) {
        TextEditor::Identifier info;
        info.mDeclaration = "Averest toolchain / Quartz construct";
        lang.mIdentifiers.insert(std::make_pair(std::string(id), info));
    }

    lang.mSingleLineComment = "//";
    lang.mCommentStart = "/*";
    lang.mCommentEnd = "*/";
    lang.mCaseSensitive = true;
    lang.mAutoIndentation = true;
    lang.mPreprocChar = '#';

    lang.mTokenRegexStrings.push_back(std::make_pair(
        std::string("\\b(0[xX][0-9a-fA-F]+|[0-9]+(\\.[0-9]+)?)\\b"),
        TextEditor::PaletteIndex::Number));
    lang.mTokenRegexStrings.push_back(std::make_pair(
        std::string("(==|!=|<=|>=|<->|->|&&|\\|\\||:=|::=|\\+|-|\\*|/|&|\\||!|~|=)"),
        TextEditor::PaletteIndex::Punctuation));

    return lang;
}
