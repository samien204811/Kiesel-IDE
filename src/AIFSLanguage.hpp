#pragma once

#include "TextEditor.h"

#include <string>
#include <utility>

inline const TextEditor::LanguageDefinition &GetAIFSLanguageDefinition() {
    static const TextEditor::LanguageDefinition lang = []() {
        TextEditor::LanguageDefinition def;
        def.mName = "AIFS";

        // Keywords & autocomplete candidates
        static constexpr const char *kKeywords[] = {
            "system", "interface", "locals", "abbreviations", "ctrlFlow",
            "dataFlow", "asserts", "absReacts", "invar", "specifications",
            "drivers", "abbrev", "label", "locvar", "basic", "macro",
            "state", "transition", "guard", "var", "if", "assign",
            "boolExpr", "intExpr", "conj", "disj", "neg", "impl", "equiv",
            "intLes", "intLeq", "intEq", "add", "sub", "mul", "div", "mod",
            "boolConst", "intConst", "qBool", "qInt", "qReal", "qBit", "qEnum",
            "name", "storage", "type", "val", "event", "memorized",
            "input", "output", "now", "nxt", "true", "false"
        };
        for (const char *kw: kKeywords) {
            def.mKeywords.insert(kw);
        }

        // Known identifiers for autocomplete / hover hints
        static constexpr std::pair<const char *, const char *> kIdentifiers[] = {
            {"event", "AIFS storage: instantaneous signal"},
            {"memorized", "AIFS storage: latched state variable"},
            {"now", "AIFS temporal reference: current tick"},
            {"nxt", "AIFS temporal reference: next tick"},
            {"qBool", "AIFS type: boolean"},
            {"qInt", "AIFS type: integer"},
            {"qReal", "AIFS type: real/floating-point"},
            {"qBit", "AIFS type: bit-vector"},
            {"ctrlFlow", "AIFS section: control-flow automaton"},
            {"dataFlow", "AIFS section: data-flow equations"},
            {"absReacts", "AIFS section: abstract reactions"},
            {"specifications", "AIFS section: temporal properties"}
        };
        for (const auto &[ident, desc]: kIdentifiers) {
            TextEditor::Identifier id;
            id.mDeclaration = desc;
            def.mIdentifiers.emplace(ident, std::move(id));
        }

        // 1. Top-level & flow section tags
        def.mTokenRegexStrings.emplace_back(
            R"(</?(system|interface|locals|abbreviations|ctrlFlow|dataFlow|asserts|absReacts|invar|specifications|drivers|macro|state|transition|guard)\b)",
            TextEditor::PaletteIndex::Keyword
        );

        // 2. Expression, assignment, and declaration tags
        def.mTokenRegexStrings.emplace_back(
            R"(</?(abbrev|label|locvar|basic|var|if|assign|boolExpr|intExpr|conj|disj|neg|impl|equiv|intLes|intLeq|intEq|add|sub|mul|div|mod|boolConst|intConst)\b)",
            TextEditor::PaletteIndex::PreprocIdentifier
        );

        // 3. AIFS type tags (qBool, qInt, qReal, etc.)
        def.mTokenRegexStrings.emplace_back(
            R"(</?q[A-Z][A-Za-z0-9_]*\b)",
            TextEditor::PaletteIndex::KnownIdentifier
        );

        // 4. Common AIFS attribute names
        def.mTokenRegexStrings.emplace_back(
            R"(\b(name|storage|type|val|id|ref|kind|op|line|col)\b)",
            TextEditor::PaletteIndex::Preprocessor
        );

        // 5. Quoted attribute values
        def.mTokenRegexStrings.emplace_back(
            R"("[^"\\]*(?:\\.[^"\\]*)*")",
            TextEditor::PaletteIndex::String
        );

        // 6. XML character/entity references
        def.mTokenRegexStrings.emplace_back(
            R"(&(?:amp|lt|gt|quot|apos|#x?[0-9A-Fa-f]+);)",
            TextEditor::PaletteIndex::CharLiteral
        );

        // 7. Numeric literals inside tags/expressions
        def.mTokenRegexStrings.emplace_back(
            R"(\b0[xX][0-9A-Fa-f]+\b|\b[0-9]+(?:\.[0-9]+)?\b)",
            TextEditor::PaletteIndex::Number
        );

        // 8. Tag brackets, slashes, and assignment
        def.mTokenRegexStrings.emplace_back(
            R"(</|/>|<|>|=)",
            TextEditor::PaletteIndex::Punctuation
        );

        def.mCommentStart = "<!--";
        def.mCommentEnd = "-->";
        def.mSingleLineComment.clear();

        def.mCaseSensitive = true;
        def.mAutoIndentation = true;

        return def;
    }();

    return lang;
}
