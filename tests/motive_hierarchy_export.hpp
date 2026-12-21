#pragma once

#include "../src/motive_r5b.hpp"

#include <algorithm>
#include <ostream>
#include <string>

namespace motive {
namespace diagnostics {

constexpr const char* nodeColumns =
    "hierarchy_type,node_id,parent,first_child,next_sibling,first_written,end_written,"
    "onset_num,onset_den,duration_num,duration_den,depth,node_kind,actual,normal,nominal_num,"
    "nominal_den,proportion,attacks,rests,gesture,source,repeat_of,importance,abbreviated,"
    "inferred,local_target,local_complexity\n";

inline double localComplexity(const Score& score, int group) {
    const auto& gesture = score.plan.gestures[group];
    RationalBeat notes[kMaxEvents], intervals[kMaxEvents], timeline[kMaxWrittenEvents];
    int timelineCount = 0;
    for (int i = 0; i < gesture.size; ++i) {
        const int attack = gesture.first + i;
        const auto& note = score.written.events[score.written.attackToWritten[attack]];
        notes[i] = note.duration;
        const RationalBeat next = attack + 1 < score.count ?
            score.written.events[score.written.attackToWritten[attack + 1]].onset : score.written.length;
        intervals[i] = next - note.onset;
    }
    for (int i = 0; i < score.written.count; ++i)
        if (score.written.events[i].gesture == group)
            timeline[timelineCount++] = score.written.events[i].duration;
    return std::min(1., .4 * r5b::nPvi(notes, gesture.size) / 200. +
        .3 * r5b::nPvi(intervals, gesture.size) / 200. +
        .3 * r5b::nPvi(timeline, timelineCount) / 200.);
}

inline void exportNodes(std::ostream& hierarchy, const std::string& id, const std::string& label,
                        const Score& score) {
    static const char* nodeKinds[] = {"group", "subdivision", "note", "rest"};
    for (int i = 0; i < score.metric.count; ++i) {
        const auto& node = score.metric.nodes[i];
        hierarchy << id << ',' << label << ",metric," << i << ','
                  << node.parent << ',' << node.firstChild << ',' << node.nextSibling
                  << ",-1,-1," << node.onset.numerator() << ','
                  << node.onset.denominator() << ',' << node.duration.numerator() << ','
                  << node.duration.denominator() << ',' << int(node.depth)
                  << ",metric-span,0,0,0,1,0,0,0,-1,-1," << node.repeatOf << ','
                  << node.importance << ',' << node.abbreviated << ','
                  << score.metric.inferred << ",0,0\n";
    }
    for (int i = 0; i < score.gestural.count; ++i) {
        const auto& node = score.gestural.nodes[i];
        RationalBeat onset, duration;
        if (node.firstWritten < score.written.count) {
            onset = score.written.events[node.firstWritten].onset;
            const RationalBeat end = node.endWritten < score.written.count ?
                score.written.events[node.endWritten].onset : score.written.length;
            duration = end - onset;
        }
        const double localTarget = node.gesture >= 0 ?
            r5b::localComplexityTarget(score.plan.rhythm,
                (onset.beats() + duration.beats() / 2.) / score.length) : 0.;
        const double localRealized = node.gesture >= 0 ? localComplexity(score, node.gesture) : 0.;
        hierarchy << id << ',' << label << ",gestural," << i << ','
                  << node.parent << ',' << node.firstChild << ',' << node.nextSibling
                  << ',' << node.firstWritten << ',' << node.endWritten << ','
                  << onset.numerator() << ',' << onset.denominator() << ','
                  << duration.numerator() << ',' << duration.denominator() << ','
                  << int(node.depth) << ',' << nodeKinds[int(node.kind)] << ','
                  << int(node.actual) << ',' << int(node.normal) << ','
                  << node.nominalUnit.numerator() << ',' << node.nominalUnit.denominator()
                  << ',' << node.proportion << ',' << node.attacks << ','
                  << std::max(0, node.endWritten - node.firstWritten - node.attacks)
                  << ',' << node.gesture << ',' << node.source << ",-1,0,0," << node.inferred << ','
                  << localTarget << ',' << localRealized << '\n';
    }
}

} // namespace diagnostics
} // namespace motive
