#pragma once

#include "simulator/AIFSSimulator.hpp"

#include <algorithm>
#include <string>

namespace graphstyle {
    inline std::string html(const std::string &s) {
        std::string out;
        for (char c: s) {
            if (c == '&') out += "&amp;";
            else if (c == '<') out += "&lt;";
            else if (c == '>') out += "&gt;";
            else if (c == '"') out += "&quot;";
            else out += c;
        }
        return out;
    }

    // A rounded card: coloured header, then one row per changed variable
    inline std::string card(const std::string &id, const std::string &header,
                            const std::string &rows, const std::string &accent) {
        return "  " + id + " [label=<<TABLE BORDER=\"2\" COLOR=\"" + accent +
               "\" BGCOLOR=\"#101B45\" STYLE=\"ROUNDED\" CELLBORDER=\"0\" CELLSPACING=\"0\" CELLPADDING=\"6\" WIDTH=\"170\">"
               "<TR><TD COLSPAN=\"2\"><FONT POINT-SIZE=\"14\" COLOR=\"" + accent + "\"><B>" +
               html(header) + "</B></FONT></TD></TR><HR/>" + rows + "</TABLE>>];\n";
    }

    inline std::string note(const std::string &text) {
        return "<TR><TD COLSPAN=\"2\"><FONT COLOR=\"#7F95CC\">" + html(text) + "</FONT></TD></TR>";
    }

    template<class Trace>
    std::string build(const std::string &title, const Trace *trace, const std::string &prefix) {
        std::string dot =
                "digraph G {\n"
                "  graph [bgcolor=\"#060A1E\", dpi=180, pad=0.6, nodesep=0.5, ranksep=0.7,"
                " fontname=\"Helvetica\", fontcolor=\"#EEF3FF\", labelloc=t,\n"
                "         label=<<FONT POINT-SIZE=\"24\"><B>" + html(title) + "</B></FONT><BR/> <BR/>>];\n"
                "  node [shape=plain, fontname=\"Helvetica\", fontcolor=\"#EEF3FF\", fontsize=12];\n"
                "  edge [color=\"#4169E1\", penwidth=2, arrowsize=0.8];\n";

        if (!trace || trace->empty()) {
            dot += card("empty", "No trace yet", note("Run a simulation first"), "#6E9BFF");
            return dot + "}\n";
        }

        constexpr size_t perRow = 5; // wrap long traces into a grid
        const size_t n = trace->size();
        for (size_t i = 0; i < n; ++i) {
            const auto &frame = (*trace)[i];
            std::string rows;
            for (const auto &name: frame.changedVariables) {
                const auto it = frame.state.values.find(name);
                const std::string value = it != frame.state.values.end()
                                              ? kiesel::sim::valueToString(it->second)
                                              : "?";
                rows += "<TR><TD ALIGN=\"LEFT\" WIDTH=\"75\"><FONT COLOR=\"#A9BCF0\">" + html(name) +
                        "</FONT></TD><TD ALIGN=\"RIGHT\" WIDTH=\"75\"><B>" + html(value) + "</B></TD></TR>";
            }
            if (rows.empty())
                rows = note("no change");
            const std::string accent = i == 0 ? "#7FE0FF" : i + 1 == n ? "#C3A6FF" : "#6E9BFF";
            const std::string header = prefix + std::to_string(i) +
                                       (i == 0 ? "  · start" : i + 1 == n ? "  · end" : "");
            dot += card("n" + std::to_string(i), header, rows, accent);
        }

        for (size_t first = 0; first < n; first += perRow) {
            dot += "  { rank=same;";
            for (size_t i = first; i < std::min(n, first + perRow); ++i)
                dot += " n" + std::to_string(i) + ";";
            dot += " }\n";
        }
        for (size_t i = 0; i + 1 < n; ++i)
            dot += "  n" + std::to_string(i) + " -> n" + std::to_string(i + 1) +
                    ((i + 1) % perRow == 0 ? " [style=dashed, constraint=false];\n" : ";\n");
        for (size_t i = 0; i + perRow < n; ++i) // keep columns aligned
            dot += "  n" + std::to_string(i) + " -> n" + std::to_string(i + perRow) + " [style=invis];\n";
        return dot + "}\n";
    }
}
