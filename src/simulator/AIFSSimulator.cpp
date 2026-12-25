#include "simulator/AIFSSimulator.hpp"

#include <algorithm>
#include <fstream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace kiesel::sim {
    namespace {
        struct XmlNode {
            std::string name;
            std::map<std::string, std::string> attributes;
            std::vector<XmlNode> children;
            std::string text;
        };

        class XmlParser {
        public:
            explicit XmlParser(std::string source)
                : source_(std::move(source)) {
            }

            XmlNode parse() {
                skipMisc();
                XmlNode root = parseElement();
                skipMisc();
                if (pos_ != source_.size())
                    fail("Unexpected content after root XML element");
                return root;
            }

        private:
            std::string source_;
            std::size_t pos_ = 0;

            [[noreturn]] void fail(const std::string &message) const {
                throw std::runtime_error("AIFS XML parse error at byte " + std::to_string(pos_) + ": "
                                         + message);
            }

            [[nodiscard]] bool starts(const std::string &token) const {
                return source_.compare(pos_, token.size(), token) == 0;
            }

            void skipWhitespace() {
                while (pos_ < source_.size() && std::isspace(static_cast<unsigned char>(source_[pos_])))
                    ++pos_;
            }

            void skipMisc() {
                for (;;) {
                    skipWhitespace();
                    if (starts("<?")) {
                        auto end = source_.find("?>", pos_ + 2);
                        if (end == std::string::npos)
                            fail("Unterminated XML declaration");
                        pos_ = end + 2;
                    } else if (starts("<!--")) {
                        auto end = source_.find("-->", pos_ + 4);
                        if (end == std::string::npos)
                            fail("Unterminated XML comment");
                        pos_ = end + 3;
                    } else {
                        break;
                    }
                }
            }

            std::string parseName() {
                const std::size_t start = pos_;
                while (pos_ < source_.size()) {
                    const auto c = static_cast<unsigned char>(source_[pos_]);
                    if (!(std::isalnum(c) || c == '_' || c == '-' || c == ':' || c == '.'))
                        break;
                    ++pos_;
                }
                if (start == pos_)
                    fail("Expected XML name");
                return source_.substr(start, pos_ - start);
            }

            std::string parseQuoted() {
                if (pos_ >= source_.size() || (source_[pos_] != '"' && source_[pos_] != '\''))
                    fail("Expected quoted attribute value");
                const char quote = source_[pos_++];
                const std::size_t start = pos_;
                while (pos_ < source_.size() && source_[pos_] != quote)
                    ++pos_;
                if (pos_ == source_.size())
                    fail("Unterminated attribute value");
                std::string value = source_.substr(start, pos_ - start);
                ++pos_;
                return decodeEntities(value);
            }

            static std::string decodeEntities(const std::string &input) {
                std::string out;
                for (std::size_t i = 0; i < input.size();) {
                    if (input.compare(i, 5, "&amp;") == 0) {
                        out += '&';
                        i += 5;
                    } else if (input.compare(i, 4, "&lt;") == 0) {
                        out += '<';
                        i += 4;
                    } else if (input.compare(i, 4, "&gt;") == 0) {
                        out += '>';
                        i += 4;
                    } else if (input.compare(i, 6, "&quot;") == 0) {
                        out += '"';
                        i += 6;
                    } else if (input.compare(i, 6, "&apos;") == 0) {
                        out += '\'';
                        i += 6;
                    } else {
                        out += input[i++];
                    }
                }
                return out;
            }

            XmlNode parseElement() {
                if (pos_ >= source_.size() || source_[pos_] != '<')
                    fail("Expected '<'");
                ++pos_;
                if (pos_ < source_.size() && source_[pos_] == '/')
                    fail("Unexpected closing tag");

                XmlNode node;
                node.name = parseName();

                for (;;) {
                    skipWhitespace();
                    if (starts("/>")) {
                        pos_ += 2;
                        return node;
                    }
                    if (pos_ < source_.size() && source_[pos_] == '>') {
                        ++pos_;
                        break;
                    }
                    std::string key = parseName();
                    skipWhitespace();
                    if (pos_ >= source_.size() || source_[pos_] != '=')
                        fail("Expected '='");
                    ++pos_;
                    skipWhitespace();
                    node.attributes.emplace(std::move(key), parseQuoted());
                }

                for (;;) {
                    if (pos_ >= source_.size())
                        fail("Unterminated element <" + node.name + ">");
                    if (starts("<!--")) {
                        skipMisc();
                        continue;
                    }
                    if (starts("</")) {
                        pos_ += 2;
                        std::string closing = parseName();
                        skipWhitespace();
                        if (pos_ >= source_.size() || source_[pos_] != '>')
                            fail("Expected '>'");
                        ++pos_;
                        if (closing != node.name)
                            fail("Mismatched closing tag </" + closing + ">");
                        return node;
                    }
                    if (source_[pos_] == '<') {
                        node.children.push_back(parseElement());
                    } else {
                        const std::size_t start = pos_;
                        while (pos_ < source_.size() && source_[pos_] != '<')
                            ++pos_;
                        node.text += decodeEntities(source_.substr(start, pos_ - start));
                    }
                }
            }
        };

        const XmlNode *child(const XmlNode &node, const std::string &name) {
            for (const auto &c: node.children)
                if (c.name == name)
                    return &c;
            return nullptr;
        }

        std::string attribute(const XmlNode &node, const std::string &key, const std::string &fallback = {}) {
            auto it = node.attributes.find(key);
            return it == node.attributes.end() ? fallback : it->second;
        }

        std::string basicName(const XmlNode &node) {
            if (const XmlNode *basic = child(node, "basic"))
                return attribute(*basic, "name");
            return {};
        }

        std::string typeName(const XmlNode &node) {
            if (child(node, "qBool"))
                return "bool";
            if (child(node, "qInt"))
                return "int";
            throw std::runtime_error("Unsupported or missing AIFS type in <" + node.name + ">");
        }

        Value defaultValue(const std::string &type) {
            if (type == "bool")
                return false;
            if (type == "int")
                return std::int64_t{0};
            throw std::runtime_error("Unsupported variable type: " + type);
        }

        const Value &lookup(const State &state, const std::string &name) {
            auto it = state.values.find(name);
            if (it == state.values.end())
                throw std::runtime_error("Expression references unknown variable '" + name + "'");
            return it->second;
        }

        bool asBool(const Value &value, const std::string &context) {
            if (const auto *b = std::get_if<bool>(&value))
                return *b;
            throw std::runtime_error(context + " expected bool but received int");
        }

        std::int64_t asInt(const Value &value, const std::string &context) {
            if (const auto *i = std::get_if<std::int64_t>(&value))
                return *i;
            throw std::runtime_error(context + " expected int but received bool");
        }

        Value eval(const XmlNode &node, const State &state) {
            if (node.name == "boolConst") {
                const std::string v = attribute(node, "val");
                if (v == "true" || v == "1")
                    return true;
                if (v == "false" || v == "0")
                    return false;
                throw std::runtime_error("Invalid boolConst value '" + v + "'");
            }
            if (node.name == "intConst") {
                const std::string v = attribute(node, "val");

                try {
                    if (v.empty())
                        throw std::runtime_error("empty integer constant");

                    // Averest represents integer constants as binary bit strings.
                    const bool isBinary = v.find_first_not_of("01") == std::string::npos;

                    std::size_t used = 0;
                    long long parsed = std::stoll(v, &used, isBinary ? 2 : 10);

                    if (used != v.size())
                        throw std::runtime_error("trailing characters");

                    return static_cast<std::int64_t>(parsed);
                } catch (...) {
                    throw std::runtime_error("Invalid intConst value '" + v + "'");
                }
            }
            if (node.name == "var") {
                const std::string name = basicName(node);
                if (name.empty())
                    throw std::runtime_error("Variable expression has no <basic name>");
                return lookup(state, name);
            }
            if (node.name == "neg") {
                if (node.children.size() != 1)
                    throw std::runtime_error("<neg> expects one operand");
                return !asBool(eval(node.children[0], state), "Boolean negation");
            }
            if (node.name == "add" || node.name == "sub" || node.name == "mul" || node.name == "div"
                || node.name == "mod") {
                if (node.children.size() != 2)
                    throw std::runtime_error("<" + node.name + "> expects two operands");
                const auto lhs = asInt(eval(node.children[0], state), node.name);
                const auto rhs = asInt(eval(node.children[1], state), node.name);
                if (node.name == "add") {
                    if ((rhs > 0 && lhs > std::numeric_limits<std::int64_t>::max() - rhs)
                        || (rhs < 0 && lhs < std::numeric_limits<std::int64_t>::min() - rhs))
                        throw std::runtime_error("Integer overflow in addition");
                    return lhs + rhs;
                }
                if (node.name == "sub") {
                    if ((rhs < 0 && lhs > std::numeric_limits<std::int64_t>::max() + rhs)
                        || (rhs > 0 && lhs < std::numeric_limits<std::int64_t>::min() + rhs))
                        throw std::runtime_error("Integer overflow in subtraction");
                    return lhs - rhs;
                }
                if (node.name == "mul")
                    return lhs * rhs;
                if (node.name == "div" || node.name == "mod") {
                    if (rhs == 0)
                        throw std::runtime_error("Division by zero");
                    if (lhs == std::numeric_limits<std::int64_t>::min() && rhs == -1)
                        throw std::runtime_error("Integer overflow in division");
                    return node.name == "div" ? lhs / rhs : lhs % rhs;
                }
            }

            // ----------------------------------------------------
            // BOOLEAN LOGICAL EXPRESSIONS
            // ----------------------------------------------------

            if (node.name == "and" || node.name == "conj" || node.name == "or" || node.name == "disj") {
                if (node.children.empty())
                    throw std::runtime_error("<" + node.name + "> expects at least one operand");

                const bool isAnd = node.name == "and" || node.name == "conj";

                bool result = isAnd;

                for (const auto &operand: node.children) {
                    const bool value = asBool(eval(operand, state), node.name);

                    if (isAnd)
                        result = result && value;
                    else
                        result = result || value;
                }

                return result;
            }

            if (node.name == "eq" || node.name == "neq" || node.name == "intEqu" || node.name == "lt"
                || node.name == "intLes" || node.name == "le" || node.name == "gt" || node.name == "ge") {
                if (node.children.size() != 2)
                    throw std::runtime_error("<" + node.name + "> expects two operands");
                Value a = eval(node.children[0], state);
                Value b = eval(node.children[1], state);
                if (a.index() != b.index())
                    throw std::runtime_error("Comparison operands have different types");
                bool result = false;
                if (std::holds_alternative<bool>(a)) {
                    const bool x = std::get<bool>(a), y = std::get<bool>(b);
                    if (node.name == "eq" || node.name == "intEqu")
                        result = x == y;
                    else if (node.name == "neq")
                        result = x != y;
                    else
                        throw std::runtime_error("Ordering comparison on bool is unsupported");
                } else {
                    const auto x = std::get<std::int64_t>(a), y = std::get<std::int64_t>(b);
                    if (node.name == "eq")
                        result = x == y;
                    else if (node.name == "neq")
                        result = x != y;
                    else if (node.name == "lt" || node.name == "intLes")
                        result = x < y;
                    else if (node.name == "le")
                        result = x <= y;
                    else if (node.name == "gt")
                        result = x > y;
                    else if (node.name == "ge")
                        result = x >= y;
                }
                return result;
            }

            throw std::runtime_error("Unsupported AIFS expression <" + node.name + ">");
        }

        struct Assignment {
            std::string target;
            std::string kind;
            Value value;
        };

        struct GuardedAssignment {
            std::string expression;
            std::string target;
            std::string kind;
        };

        std::string formatExpression(const XmlNode &node) {
            if (node.name == "boolConst") {
                const std::string value = attribute(node, "val");
                if (value == "true" || value == "1")
                    return "true";
                if (value == "false" || value == "0")
                    return "false";
                return value; // NOLINT(*-no-automatic-move)
            }

            if (node.name == "intConst") {
                const std::string value = attribute(node, "val");

                if (value.empty())
                    return "?";

                const bool binary = value.find_first_not_of("01") == std::string::npos;

                try {
                    return std::to_string(std::stoll(value, nullptr, binary ? 2 : 10));
                } catch (...) {
                    return value; // NOLINT(*-no-automatic-move)
                }
            }

            if (node.name == "var") {
                const std::string name = basicName(node);
                return name.empty() ? "?" : name;
            }

            if (node.children.empty())
                return node.name;

            if (node.name == "neg") {
                if (node.children.size() != 1)
                    return "!";
                return "!(" + formatExpression(node.children.front()) + ")";
            }

            std::string op;

            if (node.name == "and" || node.name == "conj")
                op = " && ";
            else if (node.name == "or" || node.name == "disj")
                op = " || ";
            else if (node.name == "eq" || node.name == "intEqu")
                op = " == ";
            else if (node.name == "neq")
                op = " != ";
            else if (node.name == "lt" || node.name == "intLes")
                op = " < ";
            else if (node.name == "le")
                op = " <= ";
            else if (node.name == "gt")
                op = " > ";
            else if (node.name == "ge")
                op = " >= ";
            else if (node.name == "add")
                op = " + ";
            else if (node.name == "sub")
                op = " - ";
            else if (node.name == "mul")
                op = " * ";
            else if (node.name == "div")
                op = " / ";
            else if (node.name == "mod")
                op = " % ";
            else
                return node.name + "(...)";

            std::string result = "(";

            for (std::size_t i = 0; i < node.children.size(); ++i) {
                if (i != 0)
                    result += op;

                result += formatExpression(node.children[i]);
            }

            result += ')';
            return result;
        }


        void collectDeclarations(const XmlNode &root, Result &result, State &initial) {
            const XmlNode *interfaceNode = child(root, "interface");
            const XmlNode *localsNode = child(root, "locals");

            auto add = [&](const XmlNode &declaration, const std::string &section) {
                const std::string name = basicName(declaration);
                if (name.empty())
                    throw std::runtime_error("AIFS variable declaration has no name");
                const std::string type = typeName(declaration);
                if (initial.values.count(name))
                    throw std::runtime_error("Duplicate AIFS variable declaration '" + name + "'");
                const std::string storage = attribute(declaration, "storage", "default");
                result.variables.push_back({name, type, storage, section});
                initial.values.emplace(name, defaultValue(type));
                if (storage == "memorized" || declaration.name == "label") {
                    result.warnings.push_back("Initialized '" + name + "' to "
                                              + valueToString(defaultValue(type))
                                              + " because this AIFS subset has no explicit initial value.");
                }
            };

            if (interfaceNode) {
                for (const auto &declaration: interfaceNode->children) {
                    if (declaration.name == "input")
                        add(declaration, "input");
                    else if (declaration.name == "output")
                        add(declaration, "output");
                    else if (declaration.name == "inout")
                        add(declaration, "inout");
                    else
                        throw std::runtime_error("Unsupported interface declaration <" + declaration.name
                                                 + ">");
                }
            }
            if (localsNode) {
                for (const auto &declaration: localsNode->children) {
                    if (declaration.name == "locvar" || declaration.name == "label")
                        add(declaration, "local");
                    else if (declaration.name == "abbrev")
                        add(declaration, "abbreviation");
                    else
                        throw std::runtime_error("Unsupported local declaration <" + declaration.name + ">");
                }
            }
        }

        std::vector<Assignment> evaluateSection(const XmlNode *section,
                                                State &current,
                                                const std::map<std::string, Variable> &declarations,
                                                const std::string &sectionName,
                                                std::vector<GuardedAssignment> &executedGuards) {
            std::vector<Assignment> assignments;

            if (!section)
                return assignments;

            std::size_t i = 0;

            while (i < section->children.size()) {
                const XmlNode &guardNode = section->children[i++];

                if (guardNode.name != "if" || guardNode.children.size() != 1)
                    throw std::runtime_error(sectionName + " expects alternating <if>/<assign> elements");

                if (i >= section->children.size())
                    throw std::runtime_error(sectionName + " has a guard without an assignment");

                const XmlNode &assignNode = section->children[i++];

                if (assignNode.name != "assign")
                    throw std::runtime_error(sectionName + " expected <assign> after <if>");

                // Evaluate the guard against the current working state.
                const bool enabled = asBool(eval(guardNode.children.front(), current),
                                            sectionName + " guard");

                if (!enabled)
                    continue;

                const XmlNode *targetNode = child(assignNode, "var");

                if (!targetNode)
                    throw std::runtime_error("AIFS assignment has no target variable");

                const std::string target = basicName(*targetNode);

                if (target.empty())
                    throw std::runtime_error("AIFS assignment target has no name");

                auto decl = declarations.find(target);

                if (decl == declarations.end())
                    throw std::runtime_error("Assignment targets undeclared variable '" + target + "'");

                const std::string kind = attribute(assignNode, "type", "nxt");

                const XmlNode *expression = nullptr;

                for (const auto &c: assignNode.children) {
                    if (c.name == "var" || c.name == "qBool" || c.name == "qInt")
                        continue;

                    expression = &c;
                    break;
                }

                if (!expression || expression->children.size() != 1)
                    throw std::runtime_error("Unsupported assignment expression for '" + target + "'");

                // Evaluate against the current working state.
                Value value = eval(expression->children.front(), current);

                if ((decl->second.type == "bool") != std::holds_alternative<bool>(value)) {
                    throw std::runtime_error("Type mismatch assigning to '" + target + "'");
                }

                executedGuards.push_back({
                    formatExpression(guardNode.children.front()),
                    target,
                    kind
                });

                if (kind == "now") {
                    // Immediate assignment: update the current state.
                    // Subsequent expressions can observe this value.
                    current.values[target] = value;
                } else if (kind == "nxt") {
                    // Delayed assignment: commit at the next macro-step.
                    assignments.push_back({target, kind, value});
                } else {
                    throw std::runtime_error("Unsupported assignment type '" + kind + "'");
                }
            }

            return assignments;
        }

        void evaluateAbbreviations(const XmlNode *section,
                                   State &state,
                                   const std::map<std::string, Variable> &declarations) {
            if (!section)
                return;

            std::size_t i = 0;

            while (i < section->children.size()) {
                const XmlNode &guardNode = section->children[i++];

                if (guardNode.name != "if" || guardNode.children.size() != 1)
                    throw std::runtime_error("abbreviations expects alternating <if>/<assign> elements");

                if (i >= section->children.size())
                    throw std::runtime_error("Abbreviation guard has no assignment");

                const XmlNode &assignNode = section->children[i++];

                if (assignNode.name != "assign")
                    throw std::runtime_error("Expected <assign> in abbreviations");

                // Abbreviation guards are evaluated against the current
                // working state.
                const bool enabled = asBool(eval(guardNode.children.front(), state), "Abbreviation guard");

                if (!enabled)
                    continue;

                const std::string kind = attribute(assignNode, "type", "nxt");

                if (kind != "now")
                    throw std::runtime_error("Abbreviation assignment must use type='now'");

                const XmlNode *targetNode = child(assignNode, "var");

                if (!targetNode)
                    throw std::runtime_error("Abbreviation assignment has no target");

                const std::string target = basicName(*targetNode);

                if (target.empty())
                    throw std::runtime_error("Abbreviation target has no variable name");

                auto declaration = declarations.find(target);

                if (declaration == declarations.end())
                    throw std::runtime_error("Abbreviation targets undeclared variable '" + target + "'");

                const XmlNode *expression = nullptr;

                for (const auto &c: assignNode.children) {
                    if (c.name == "var" || c.name == "qBool" || c.name == "qInt")
                        continue;

                    expression = &c;
                    break;
                }

                if (!expression || expression->children.size() != 1)
                    throw std::runtime_error("Invalid abbreviation expression for '" + target + "'");

                // Evaluate immediately. This is intentional: later
                // abbreviations may depend on earlier abbreviations.
                Value value = eval(expression->children.front(), state);

                if ((declaration->second.type == "bool") != std::holds_alternative<bool>(value)) {
                    throw std::runtime_error("Type mismatch in abbreviation '" + target + "'");
                }

                state.values[target] = value;
            }
        }

        void applyAssignments(State &state,
                              const std::vector<Assignment> &assignments,
                              const std::string &phase) {
            std::map<std::string, Value> writes;
            for (const auto &assignment: assignments) {
                auto existing = writes.find(assignment.target);
                if (existing != writes.end() && existing->second != assignment.value)
                    throw std::runtime_error("Conflicting simultaneous assignments to '" + assignment.target
                                             + "' during " + phase);
                writes[assignment.target] = assignment.value;
            }
            for (const auto &write: writes)
                state.values[write.first] = write.second;
        }
    } // namespace

    std::string valueToString(const Value &value) {
        if (const auto *b = std::get_if<bool>(&value))
            return *b ? "true" : "false";
        return std::to_string(std::get<std::int64_t>(value));
    }

    Result AIFSSimulator::run(const std::filesystem::path &aifsFile, std::size_t maxSteps) {
        Result result;

        try {
            std::ifstream input(aifsFile, std::ios::binary);

            if (!input)
                throw std::runtime_error("Cannot open AIFS file: " + aifsFile.string());

            std::ostringstream contents;
            contents << input.rdbuf();

            XmlNode root = XmlParser(contents.str()).parse();

            if (root.name != "system")
                throw std::runtime_error("AIFS root element must be <system>");

            result.systemName = attribute(root, "name", "<unnamed>");

            State current;
            collectDeclarations(root, result, current);

            std::map<std::string, Variable> declarations;

            for (const auto &variable: result.variables)
                declarations.emplace(variable.name, variable);

            const XmlNode *abbreviations = child(root, "abbreviations");
            const XmlNode *ctrlFlow = child(root, "ctrlFlow");
            const XmlNode *dataFlow = child(root, "dataFlow");

            // ------------------------------------------------
            // INITIAL MACRO-STEP
            // ------------------------------------------------

            evaluateAbbreviations(abbreviations, current, declarations);

            std::vector<GuardedAssignment> initialGuards;

            auto controlWrites = evaluateSection(
                ctrlFlow, current, declarations, "ctrlFlow", initialGuards
            );

            auto dataWrites = evaluateSection(
                dataFlow, current, declarations, "dataFlow", initialGuards
            );

            std::vector<Assignment> nextWrites;

            nextWrites.insert(nextWrites.end(), controlWrites.begin(), controlWrites.end());
            nextWrites.insert(nextWrites.end(), dataWrites.begin(), dataWrites.end());

            // Refresh combinational abbreviations.
            evaluateAbbreviations(abbreviations, current, declarations);

            // Prepare the state for the next macro-step.
            State pendingNext = current;
            applyAssignments(pendingNext, nextWrites, "initial next-state transition");

            // Only delayed guards carry forward. Immediate assignments are
            // already reflected in the initialized frame.
            std::vector<GuardedAssignment> pendingGuards;

            for (const auto &guard: initialGuards) {
                if (guard.kind == "nxt")
                    pendingGuards.push_back(guard);
            }

            // Record the initialized current state.
            result.trace.push_back({0, current, {}, {}});

            // ------------------------------------------------
            // MACRO-STEP EXECUTION
            // ------------------------------------------------

            for (std::size_t step = 1; step <= maxSteps; ++step) {
                State previous = current;

                // Delayed assignments from the previous reaction
                // become the current state.
                current = std::move(pendingNext);

                evaluateAbbreviations(abbreviations, current, declarations);

                std::vector<GuardedAssignment> reactionGuards;

                // Execute control-flow actions.
                controlWrites = evaluateSection(
                    ctrlFlow, current, declarations, "ctrlFlow", reactionGuards
                );

                // Execute data-flow actions.
                // Immediate assignments update current in order.
                dataWrites = evaluateSection(
                    dataFlow, current, declarations, "dataFlow", reactionGuards
                );

                // Refresh abbreviations for the resulting state.
                evaluateAbbreviations(abbreviations, current, declarations);

                // Collect delayed assignments for the next reaction.
                nextWrites.clear();

                nextWrites.insert(nextWrites.end(), controlWrites.begin(), controlWrites.end());
                nextWrites.insert(nextWrites.end(), dataWrites.begin(), dataWrites.end());

                pendingNext = current;
                applyAssignments(pendingNext, nextWrites, "next-state transition");

                // Identify changes in the current macro-step.
                std::vector<std::string> changed;

                for (const auto &entry: current.values) {
                    auto old = previous.values.find(entry.first);

                    if (old == previous.values.end() || old->second != entry.second)
                        changed.push_back(entry.first);
                }

                // The visible transition combines:
                // 1. Delayed guards from the previous reaction.
                // 2. Immediate guards from the current reaction.
                std::vector<GuardedAssignment> visibleGuards = pendingGuards;

                for (const auto &guard: reactionGuards) {
                    if (guard.kind == "now")
                        visibleGuards.push_back(guard);
                }

                std::vector<std::string> transitionGuards;

                for (const auto &guard: visibleGuards) {
                    const bool targetChanged =
                            std::find(changed.begin(), changed.end(), guard.target) != changed.end();

                    if (!targetChanged)
                        continue;

                    if (std::find(
                            transitionGuards.begin(),
                            transitionGuards.end(),
                            guard.expression
                        ) == transitionGuards.end()) {
                        transitionGuards.push_back(guard.expression);
                    }
                }

                // Save this reaction's delayed guards for the next frame.
                pendingGuards.clear();

                for (const auto &guard: reactionGuards) {
                    if (guard.kind == "nxt")
                        pendingGuards.push_back(guard);
                }

                result.trace.push_back({
                    step,
                    current,
                    std::move(changed),
                    std::move(transitionGuards)
                });
            }

            result.success = true;
        } catch (const std::exception &e) {
            result.success = false;
            result.error = e.what();
        }

        return result;
    }

    std::string formatTrace(const Result &result) {
        std::ostringstream out;
        out << "=== KIESEL SIMULATOR ===\n";
        out << "System: " << result.systemName << "\n";
        out << "Engine: native AIFS interpreter\n";
        out << "Frames: " << result.trace.size() << "\n\n";

        if (!result.variables.empty()) {
            out << "Variables:\n";
            for (const auto &v: result.variables)
                out << "  " << v.name << " [" << v.type << ", " << v.section << ", " << v.storage
                        << "]\n";
            out << "\n";
        }

        for (const auto &warning: result.warnings)
            out << "[Initialization] " << warning << "\n";
        if (!result.warnings.empty())
            out << "\n";

        if (!result.trace.empty()) {
            out << "Execution trace:\n";
            out << "Step";
            for (const auto &v: result.variables)
                out << "\t" << v.name;
            out << "\n";

            for (const auto &frame: result.trace) {
                out << frame.step;
                for (const auto &v: result.variables) {
                    auto it = frame.state.values.find(v.name);
                    out << "\t"
                            << (it == frame.state.values.end() ? "<missing>" : valueToString(it->second));
                }
                out << "\n";
            }
        }

        if (result.success)
            out << "\n[Success] Simulation completed.\n";
        else
            out << "\n[Simulation error] " << result.error << "\n";
        return out.str();
    }
} // namespace kiesel::sim
