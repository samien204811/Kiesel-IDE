#pragma once

#include "TextEditor.h"

#include <string>
#include <utility>

inline TextEditor::LanguageDefinition GetAIFSLanguageDefinition()
{
    TextEditor::LanguageDefinition lang;
    lang.mName = "AIFS";

    static const char *const keywords[]
        = {"system",    "interface", "locals",    "abbreviations", "ctrlFlow",
           "dataFlow",  "asserts",   "absReacts", "invar",         "specifications",
           "drivers",   "abbrev",    "label",     "locvar",        "basic",
           "var",       "if",        "assign",    "boolExpr",      "intExpr",
           "conj",      "neg",       "intLes",    "add",           "mul",
           "boolConst", "intConst",  "qBool",     "qInt",          "name",
           "storage",   "type",      "val",       "event",         "memorized",
           "now",       "nxt",       "true",      "false"};

    for (const char *kw : keywords) {
        lang.mKeywords.insert(kw);
    }

    // 1. Top-level & flow section tags
    lang.mTokenRegexStrings.push_back(
        {R"(</?(system|interface|locals|abbreviations|ctrlFlow|dataFlow|asserts|absReacts|invar|specifications|drivers)\b)",
         TextEditor::PaletteIndex::Keyword});

    // 2. Expression, assignment, and declaration tags
    lang.mTokenRegexStrings.push_back(
        {R"(</?(abbrev|label|locvar|basic|var|if|assign|boolExpr|intExpr|conj|neg|intLes|add|mul|boolConst|intConst)\b)",
         TextEditor::PaletteIndex::PreprocIdentifier});

    // 3. AIFS type tags (qBool, qInt, etc.)
    lang.mTokenRegexStrings.push_back(
        {R"(</?q[A-Z][A-Za-z0-9_]*\b)", TextEditor::PaletteIndex::KnownIdentifier});

    // 4. Attribute names (name=, storage=, type=, val=)
    lang.mTokenRegexStrings.push_back(
        {R"(\b(name|storage|type|val)(?=\s*=))", TextEditor::PaletteIndex::Preprocessor});

    // 5. Quoted attribute values
    lang.mTokenRegexStrings.push_back({R"("[^"]*")", TextEditor::PaletteIndex::String});

    // 6. XML comments
    lang.mCommentStart = "<!--";
    lang.mCommentEnd = "-->";
    lang.mSingleLineComment = "";

    // 7. Tag brackets & slashes
    lang.mTokenRegexStrings.push_back({R"((</|/>|<|>|=))", TextEditor::PaletteIndex::Punctuation});

    lang.mCaseSensitive = true;
    lang.mAutoIndentation = true;

    return lang;
}