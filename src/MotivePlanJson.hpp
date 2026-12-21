#pragma once

#include "motive.hpp"
#include <jansson.h>
#include <cmath>
#include <limits>

namespace motive {
namespace planJson {

inline json_t* writeCurve(const Curve& curve) {
    json_t* result = json_object();
    json_object_set_new(result, "family", json_integer(int(curve.family)));
    json_object_set_new(result, "relation", json_integer(int(curve.relation)));
    json_object_set_new(result, "intensity", json_real(curve.intensity));
    json_object_set_new(result, "offset", json_real(curve.offset));
    json_object_set_new(result, "curvature", json_real(curve.curvature));
    json_t* points = json_array();
    for (int i = 0; i < curve.count; ++i)
        json_array_append_new(points, json_pack("[f,f]", curve.times[i], curve.values[i]));
    json_object_set_new(result, "points", points);
    return result;
}

inline json_t* write(const MotivePlan& plan) {
    json_t* result = json_object();
    json_object_set_new(result, "version", json_integer(4));
    json_t* rhythm = json_object();
    json_object_set_new(rhythm, "character", json_integer(int(plan.rhythm.character)));
    json_object_set_new(rhythm, "hierarchy", json_integer(int(plan.rhythm.hierarchy)));
    json_object_set_new(rhythm, "metricStrength", json_real(plan.rhythm.metricStrength));
    json_object_set_new(rhythm, "complexity", json_real(plan.rhythm.complexity));
    json_object_set_new(rhythm, "construction", json_integer(int(plan.rhythm.construction)));
    json_object_set_new(rhythm, "relationship", json_integer(int(plan.rhythm.relationship)));
    json_object_set_new(rhythm, "development", json_integer(int(plan.rhythm.development)));
    json_object_set_new(rhythm, "complexityTrajectory",
                        json_integer(int(plan.rhythm.complexityTrajectory)));
    json_object_set_new(rhythm, "targetComplexity", json_real(plan.rhythm.targetComplexity));
    json_object_set_new(rhythm, "localComplexityCeiling",
                        json_real(plan.rhythm.localComplexityCeiling));
    json_object_set_new(rhythm, "metricSeed", json_integer(plan.rhythm.metricSeed));
    json_object_set_new(result, "rhythm", rhythm);
    json_object_set_new(result, "primary", writeCurve(plan.primary));
    json_object_set_new(result, "form", json_integer(int(plan.form)));
    json_object_set_new(result, "climax", json_integer(int(plan.climax)));
    json_object_set_new(result, "closure", json_integer(int(plan.closure)));
    json_object_set_new(result, "expectation", json_integer(int(plan.expectation)));
    json_object_set_new(result, "strength", json_real(plan.strength));
    json_object_set_new(result, "peak", json_real(plan.peak));
    json_object_set_new(result, "secondary", json_real(plan.secondary));
    json_object_set_new(result, "fulfillment", json_real(plan.fulfillment));
    json_object_set_new(result, "direction", json_integer(plan.direction));
    json_object_set_new(result, "inferred", json_boolean(plan.inferred));
    json_t* dimensions = json_array();
    for (const auto& curve : plan.dimensions)
        json_array_append_new(dimensions, writeCurve(curve));
    json_object_set_new(result, "dimensions", dimensions);
    json_t* gestures = json_array();
    for (int i = 0; i < plan.groups; ++i) {
        const auto& g = plan.gestures[i];
        json_t* item = json_object();
        json_object_set_new(item, "first", json_integer(g.first));
        json_object_set_new(item, "size", json_integer(g.size));
        json_object_set_new(item, "transforms", json_integer(g.transforms));
        json_object_set_new(item, "source", json_integer(g.source));
        json_object_set_new(item, "direction", json_integer(g.direction));
        json_object_set_new(item, "expansion", json_integer(g.expansion));
        json_object_set_new(item, "target", json_integer(g.target));
        json_object_set_new(item, "cell", json_integer(int(g.cell)));
        json_array_append_new(gestures, item);
    }
    json_object_set_new(result, "gestures", gestures);
    json_t* skeleton = json_array();
    for (int i = 0; i < plan.skeletonCount; ++i) {
        const auto& note = plan.skeleton[i];
        json_array_append_new(skeleton, json_pack("[i,i,i,i,f,f]", int(note.attack),
            int(note.gesture), int(note.degree), int(note.function), note.position, note.importance));
    }
    json_object_set_new(result, "skeleton", skeleton);
    json_object_set_new(result, "skeletonInferred", json_boolean(plan.skeletonInferred));
    return result;
}

template <typename T>
inline bool integer(json_t* object, const char* key, T& out, int low, int high) {
    json_t* value = json_object_get(object, key);
    if (!json_is_integer(value) || json_integer_value(value) < low || json_integer_value(value) > high)
        return false;
    out = static_cast<T>(json_integer_value(value));
    return true;
}

template <typename T>
inline bool choice(json_t* object, const char* key, T& out) {
    return integer(object, key, out, 0, int(T::Count) - 1);
}

inline bool number(json_t* value, double& out) {
    if (!json_is_number(value) || !std::isfinite(json_number_value(value)))
        return false;
    out = json_number_value(value);
    return true;
}

inline bool number(json_t* value, float& out) {
    double decoded;
    if (!number(value, decoded)) return false;
    out = float(decoded);
    return std::isfinite(out);
}

inline json_t* writeBeat(const RationalBeat& beat) {
    json_t* result = json_array();
    json_array_append_new(result, json_integer(beat.numerator()));
    json_array_append_new(result, json_integer(beat.denominator()));
    return result;
}

inline bool readBeat(json_t* value, RationalBeat& beat) {
    if (!json_is_array(value) || json_array_size(value) != 2)
        return false;
    json_t* numerator = json_array_get(value, 0);
    json_t* denominator = json_array_get(value, 1);
    if (!json_is_integer(numerator) || !json_is_integer(denominator))
        return false;
    json_int_t n = json_integer_value(numerator), d = json_integer_value(denominator);
    if (n < std::numeric_limits<std::int32_t>::min() ||
        n > std::numeric_limits<std::int32_t>::max() || d <= 0 ||
        d > std::numeric_limits<std::int32_t>::max())
        return false;
    RationalBeat decoded(n, d);
    if (decoded.numerator() != n || decoded.denominator() != d)
        return false;
    beat = decoded;
    return true;
}

inline json_t* writeWritten(const WrittenTimeline& timeline) {
    json_t* result = json_object();
    json_object_set_new(result, "version", json_integer(1));
    json_object_set_new(result, "length", writeBeat(timeline.length));
    json_t* events = json_array();
    for (int i = 0; i < timeline.count; ++i) {
        const auto& written = timeline.events[i];
        json_t* event = json_object();
        json_object_set_new(event, "kind", json_integer(int(written.kind)));
        json_object_set_new(event, "onset", writeBeat(written.onset));
        json_object_set_new(event, "duration", writeBeat(written.duration));
        json_object_set_new(event, "attack", json_integer(written.attack));
        json_object_set_new(event, "gesture", json_integer(written.gesture));
        json_object_set_new(event, "hierarchy", json_integer(written.hierarchy));
        json_array_append_new(events, event);
    }
    json_object_set_new(result, "events", events);
    return result;
}

inline bool readWritten(json_t* object, Score& score) {
    int version;
    json_t* events = json_object_get(object, "events");
    WrittenTimeline timeline;
    if (!integer(object, "version", version, 1, 1) ||
        !readBeat(json_object_get(object, "length"), timeline.length) ||
        !json_is_array(events) || json_array_size(events) < 1 ||
        json_array_size(events) > kMaxWrittenEvents)
        return false;
    timeline.count = int(json_array_size(events));
    for (int i = 0; i < timeline.count; ++i) {
        json_t* event = json_array_get(events, i);
        auto& written = timeline.events[i];
        if (!json_is_object(event) ||
            !integer(event, "kind", written.kind, 0, 1) ||
            !readBeat(json_object_get(event, "onset"), written.onset) ||
            !readBeat(json_object_get(event, "duration"), written.duration) ||
            !integer(event, "attack", written.attack, -1, kMaxEvents - 1) ||
            !integer(event, "gesture", written.gesture, -1, kMaxEvents - 1) ||
            !integer(event, "hierarchy", written.hierarchy, -1, kMaxGesturalNodes - 1))
            return false;
    }
    score.written = timeline;
    return compileWrittenTimeline(score);
}

inline json_t* writeMetric(const MetricStructure& tree) {
    json_t* result = json_object();
    json_object_set_new(result, "version", json_integer(1));
    json_object_set_new(result, "inferred", json_boolean(tree.inferred));
    json_t* nodes = json_array();
    for (int i = 0; i < tree.count; ++i) {
        const auto& node = tree.nodes[i];
        json_t* item = json_object();
        json_object_set_new(item, "onset", writeBeat(node.onset));
        json_object_set_new(item, "duration", writeBeat(node.duration));
        json_object_set_new(item, "parent", json_integer(node.parent));
        json_object_set_new(item, "child", json_integer(node.firstChild));
        json_object_set_new(item, "next", json_integer(node.nextSibling));
        json_object_set_new(item, "repeat", json_integer(node.repeatOf));
        json_object_set_new(item, "depth", json_integer(node.depth));
        json_object_set_new(item, "abbreviated", json_boolean(node.abbreviated));
        json_object_set_new(item, "importance", json_real(node.importance));
        json_array_append_new(nodes, item);
    }
    json_object_set_new(result, "nodes", nodes);
    return result;
}

inline bool readMetric(json_t* object, Score& score) {
    int version;
    json_t* nodes = json_object_get(object, "nodes");
    json_t* inferred = json_object_get(object, "inferred");
    MetricStructure tree;
    if (!integer(object, "version", version, 1, 1) || !json_is_boolean(inferred) ||
        !json_is_array(nodes) || json_array_size(nodes) < 1 || json_array_size(nodes) > kMaxMetricNodes)
        return false;
    tree.inferred = json_is_true(inferred);
    tree.count = int(json_array_size(nodes));
    for (int i = 0; i < tree.count; ++i) {
        json_t* item = json_array_get(nodes, i);
        auto& node = tree.nodes[i];
        json_t* abbreviated = json_object_get(item, "abbreviated");
        if (!json_is_object(item) || !readBeat(json_object_get(item, "onset"), node.onset) ||
            !readBeat(json_object_get(item, "duration"), node.duration) ||
            !integer(item, "parent", node.parent, -1, tree.count - 1) ||
            !integer(item, "child", node.firstChild, -1, tree.count - 1) ||
            !integer(item, "next", node.nextSibling, -1, tree.count - 1) ||
            !integer(item, "repeat", node.repeatOf, -1, tree.count - 1) ||
            !integer(item, "depth", node.depth, 0, kMaxHierarchyDepth) ||
            !json_is_boolean(abbreviated) ||
            !number(json_object_get(item, "importance"), node.importance))
            return false;
        node.abbreviated = json_is_true(abbreviated);
    }
    score.metric = tree;
    return validMetricStructure(score);
}

inline json_t* writeGestural(const GesturalStructure& tree) {
    json_t* result = json_object();
    json_object_set_new(result, "version", json_integer(1));
    json_object_set_new(result, "inferred", json_boolean(tree.inferred));
    json_t* nodes = json_array();
    for (int i = 0; i < tree.count; ++i) {
        const auto& node = tree.nodes[i];
        json_t* item = json_object();
        json_object_set_new(item, "parent", json_integer(node.parent));
        json_object_set_new(item, "child", json_integer(node.firstChild));
        json_object_set_new(item, "next", json_integer(node.nextSibling));
        json_object_set_new(item, "first", json_integer(node.firstWritten));
        json_object_set_new(item, "end", json_integer(node.endWritten));
        json_object_set_new(item, "gesture", json_integer(node.gesture));
        json_object_set_new(item, "source", json_integer(node.source));
        json_object_set_new(item, "attacks", json_integer(node.attacks));
        json_object_set_new(item, "nominal", writeBeat(node.nominalUnit));
        json_object_set_new(item, "proportion", json_integer(node.proportion));
        json_object_set_new(item, "depth", json_integer(node.depth));
        json_object_set_new(item, "actual", json_integer(node.actual));
        json_object_set_new(item, "normal", json_integer(node.normal));
        json_object_set_new(item, "kind", json_integer(int(node.kind)));
        json_object_set_new(item, "inferred", json_boolean(node.inferred));
        json_array_append_new(nodes, item);
    }
    json_object_set_new(result, "nodes", nodes);
    return result;
}

inline bool readGestural(json_t* object, Score& score) {
    int version;
    json_t* nodes = json_object_get(object, "nodes");
    json_t* inferred = json_object_get(object, "inferred");
    GesturalStructure tree;
    if (!integer(object, "version", version, 1, 1) || !json_is_boolean(inferred) ||
        !json_is_array(nodes) || json_array_size(nodes) < 1 ||
        json_array_size(nodes) > kMaxGesturalNodes)
        return false;
    tree.inferred = json_is_true(inferred);
    tree.count = int(json_array_size(nodes));
    for (int i = 0; i < tree.count; ++i) {
        json_t* item = json_array_get(nodes, i);
        auto& node = tree.nodes[i];
        json_t* inferredNode = json_object_get(item, "inferred");
        if (!json_is_object(item) ||
            !integer(item, "parent", node.parent, -1, tree.count - 1) ||
            !integer(item, "child", node.firstChild, -1, tree.count - 1) ||
            !integer(item, "next", node.nextSibling, -1, tree.count - 1) ||
            !integer(item, "first", node.firstWritten, 0, score.written.count) ||
            !integer(item, "end", node.endWritten, 0, score.written.count) ||
            !integer(item, "gesture", node.gesture, -1, kMaxEvents - 1) ||
            !integer(item, "source", node.source, -1, kMaxEvents - 1) ||
            !integer(item, "attacks", node.attacks, 0, kMaxEvents) ||
            !readBeat(json_object_get(item, "nominal"), node.nominalUnit) ||
            !integer(item, "proportion", node.proportion, 0, UINT16_MAX) ||
            !integer(item, "depth", node.depth, 0, kMaxHierarchyDepth) ||
            !integer(item, "actual", node.actual, 0, UINT8_MAX) ||
            !integer(item, "normal", node.normal, 0, UINT8_MAX) ||
            !choice(item, "kind", node.kind) || !json_is_boolean(inferredNode))
            return false;
        node.inferred = json_is_true(inferredNode);
    }
    score.gestural = tree;
    return validGesturalStructure(score);
}

inline bool readCurve(json_t* object, Curve& curve) {
    json_t* points = json_object_get(object, "points");
    if (!choice(object, "family", curve.family) || !choice(object, "relation", curve.relation) ||
        !number(json_object_get(object, "intensity"), curve.intensity) ||
        !number(json_object_get(object, "offset"), curve.offset) ||
        !number(json_object_get(object, "curvature"), curve.curvature) ||
        json_array_size(points) < 2 || json_array_size(points) > curve.times.size())
        return false;
    curve.count = int(json_array_size(points));
    for (int i = 0; i < curve.count; ++i) {
        json_t* pair = json_array_get(points, i);
        if (json_array_size(pair) != 2 || !number(json_array_get(pair, 0), curve.times[i]) ||
            !number(json_array_get(pair, 1), curve.values[i]))
            return false;
    }
    return true;
}

inline bool read(json_t* object, Score& score) {
    auto& plan = score.plan;
    json_t* dimensions = json_object_get(object, "dimensions");
    json_t* gestures = json_object_get(object, "gestures");
    json_t* inferred = json_object_get(object, "inferred");
    int version;
    if (!integer(object, "version", version, 1, 4) || !json_is_boolean(inferred) ||
        !readCurve(json_object_get(object, "primary"), plan.primary) ||
        !choice(object, "form", plan.form) || !choice(object, "climax", plan.climax) ||
        !choice(object, "closure", plan.closure) || !choice(object, "expectation", plan.expectation) ||
        !number(json_object_get(object, "strength"), plan.strength) ||
        !number(json_object_get(object, "peak"), plan.peak) ||
        !number(json_object_get(object, "secondary"), plan.secondary) ||
        !number(json_object_get(object, "fulfillment"), plan.fulfillment) ||
        !integer(object, "direction", plan.direction, -1, 1) ||
        json_array_size(dimensions) != plan.dimensions.size() ||
        json_array_size(gestures) < 1 || json_array_size(gestures) > size_t(score.count))
        return false;
    plan.inferred = json_is_true(inferred);
    for (int i = 0; i < Dimensions; ++i)
        if (!readCurve(json_array_get(dimensions, i), plan.dimensions[i]))
            return false;
    plan.groups = int(json_array_size(gestures));
    for (int i = 0; i < plan.groups; ++i) {
        json_t* item = json_array_get(gestures, i);
        auto& g = plan.gestures[i];
        if (!integer(item, "first", g.first, 0, score.count - 1) ||
            !integer(item, "size", g.size, 1, score.count) ||
            !integer(item, "transforms", g.transforms, 0, UINT16_MAX) ||
            !integer(item, "source", g.source, -1, i - 1) ||
            !integer(item, "direction", g.direction, INT8_MIN, INT8_MAX) ||
            !integer(item, "expansion", g.expansion, INT8_MIN, INT8_MAX) ||
            !integer(item, "target", g.target, INT8_MIN, INT8_MAX) ||
            !choice(item, "cell", g.cell))
            return false;
    }
    if (version == 1) {
        inferRhythmPlan(score);
    }
    else {
        json_t* rhythm = json_object_get(object, "rhythm");
        if (!choice(rhythm, "character", plan.rhythm.character) ||
            !choice(rhythm, "hierarchy", plan.rhythm.hierarchy) ||
            !number(json_object_get(rhythm, "metricStrength"), plan.rhythm.metricStrength) ||
            !number(json_object_get(rhythm, "complexity"), plan.rhythm.complexity))
            return false;
        if (version >= 3) {
            std::uint32_t metricSeed;
            json_t* seed = json_object_get(rhythm, "metricSeed");
            if (!choice(rhythm, "construction", plan.rhythm.construction) ||
                !choice(rhythm, "relationship", plan.rhythm.relationship) ||
                !choice(rhythm, "development", plan.rhythm.development) ||
                !choice(rhythm, "complexityTrajectory", plan.rhythm.complexityTrajectory) ||
                !number(json_object_get(rhythm, "targetComplexity"),
                        plan.rhythm.targetComplexity) ||
                !number(json_object_get(rhythm, "localComplexityCeiling"),
                        plan.rhythm.localComplexityCeiling) ||
                !json_is_integer(seed) || json_integer_value(seed) < 1 ||
                std::uint64_t(json_integer_value(seed)) > UINT32_MAX)
                return false;
            metricSeed = std::uint32_t(json_integer_value(seed));
            plan.rhythm.metricSeed = metricSeed;
        }
    }
    if (version >= 4) {
        json_t* skeleton = json_object_get(object, "skeleton");
        json_t* skeletonInferred = json_object_get(object, "skeletonInferred");
        if (!json_is_array(skeleton) || json_array_size(skeleton) > size_t(score.count) ||
            !json_is_boolean(skeletonInferred))
            return false;
        plan.skeletonCount = int(json_array_size(skeleton));
        plan.skeletonInferred = json_is_true(skeletonInferred);
        for (int i = 0; i < plan.skeletonCount; ++i) {
            json_t* item = json_array_get(skeleton, i);
            if (!json_is_array(item) || json_array_size(item) != 6)
                return false;
            const auto integerAt = [&](size_t index, int low, int high, int& value) {
                json_t* field = json_array_get(item, index);
                if (!json_is_integer(field) || json_integer_value(field) < low ||
                    json_integer_value(field) > high)
                    return false;
                value = int(json_integer_value(field));
                return true;
            };
            int attack, gesture, degree, function;
            if (!integerAt(0, 0, score.count - 1, attack) ||
                !integerAt(1, 0, plan.groups - 1, gesture) ||
                !integerAt(2, INT8_MIN, INT8_MAX, degree) ||
                !integerAt(3, 0, int(StructuralFunction::Count) - 1, function))
                return false;
            auto& note = plan.skeleton[i];
            note.attack = std::uint16_t(attack);
            note.gesture = std::int16_t(gesture);
            note.degree = std::int8_t(degree);
            note.function = StructuralFunction(function);
            if (!number(json_array_get(item, 4), note.position) ||
                !number(json_array_get(item, 5), note.importance))
                return false;
        }
        if (!plan.skeletonCount && !buildMelodicSkeleton(score, true))
            return false;
    }
    else if (!buildMelodicSkeleton(score, true)) {
        return false;
    }
    return validPlan(score);
}

inline json_t* writeExpression(const ExpressionPlan& p) {
    json_t* result = json_object();
    json_object_set_new(result, "version", json_integer(4));
    json_object_set_new(result, "accentDepth", json_real(p.accentDepth));
    auto writePoints = [](const ExpressionPoint* points, int count) {
        json_t* array = json_array();
        for (int i = 0; i < count; ++i)
            json_array_append_new(array, json_pack("[f,f,f,f]", points[i].beat, points[i].value,
                                                   points[i].slope, points[i].detailBeats));
        return array;
    };
    json_object_set_new(result, "motive", writePoints(p.motive.data(), p.motiveCount));
    json_object_set_new(result, "gesture", writePoints(p.gesture.data(), p.gestureCount));
    json_t* accents = json_array();
    for (int i = 0; i < p.accentCount; ++i) {
        const auto& a = p.accents[i];
        json_array_append_new(accents, json_pack("[f,f,f,f,f,f,b,i]", a.center, a.attack, a.release,
                                                 a.amplitude, a.importance, a.duration, a.structural,
                                                 int(a.emphasis)));
    }
    json_object_set_new(result, "accents", accents);
    json_t* gestures = json_array();
    for (int i = 0; i < p.groups; ++i) {
        const auto& g = p.gestures[i];
        json_array_append_new(gestures, json_pack("[i,f,f,f,i]", int(g.shape), g.destination,
                                                  g.directionalChange, g.curvature, g.source));
    }
    json_object_set_new(result, "interpretations", gestures);
    return result;
}

inline bool readExpression(json_t* object, Score& score) {
    int version;
    if (!integer(object, "version", version, 1, 4)) return false;
    ExpressionPlan plan;
    if (version >= 3 && !number(json_object_get(object, "accentDepth"), plan.accentDepth))
        return false;
    auto readPoints = [](json_t* array, ExpressionPoint* points, int capacity, int& count) {
        if (!json_is_array(array) || json_array_size(array) < 2 ||
            json_array_size(array) > std::size_t(capacity)) return false;
        count = int(json_array_size(array));
        for (int i = 0; i < count; ++i) {
            json_t* p = json_array_get(array, i);
            if (!json_is_array(p) || json_array_size(p) != 4 ||
                !number(json_array_get(p, 0), points[i].beat) ||
                !number(json_array_get(p, 1), points[i].value) ||
                !number(json_array_get(p, 2), points[i].slope) ||
                !number(json_array_get(p, 3), points[i].detailBeats)) return false;
        }
        return true;
    };
    if (!readPoints(json_object_get(object, "motive"), plan.motive.data(), int(plan.motive.size()), plan.motiveCount) ||
        !readPoints(json_object_get(object, "gesture"), plan.gesture.data(), int(plan.gesture.size()), plan.gestureCount))
        return false;
    json_t* accents = json_object_get(object, "accents");
    json_t* gestures = json_object_get(object, "interpretations");
    if (!json_is_array(accents) || json_array_size(accents) != std::size_t(score.count) ||
        !json_is_array(gestures) || json_array_size(gestures) != std::size_t(score.plan.groups))
        return false;
    plan.accentCount = score.count;
    plan.groups = score.plan.groups;
    for (int i = 0; i < plan.accentCount; ++i) {
        json_t* item = json_array_get(accents, i);
        auto& a = plan.accents[i];
        if (!json_is_array(item) || json_array_size(item) != (version >= 4 ? 8u : 7u) ||
            !number(json_array_get(item, 0), a.center) || !number(json_array_get(item, 1), a.attack) ||
            !number(json_array_get(item, 2), a.release) || !number(json_array_get(item, 3), a.amplitude) ||
            !number(json_array_get(item, 4), a.importance) || !number(json_array_get(item, 5), a.duration) ||
            !json_is_boolean(json_array_get(item, 6))) return false;
        a.structural = json_is_true(json_array_get(item, 6));
        if (version >= 4) {
            json_t* emphasis = json_array_get(item, 7);
            if (!json_is_integer(emphasis) || json_integer_value(emphasis) < 0 ||
                json_integer_value(emphasis) >= int(Emphasis::Count)) return false;
            a.emphasis = Emphasis(json_integer_value(emphasis));
        }
        else
            a.emphasis = inferLegacyEmphasis(a, plan.accentDepth);
    }
    for (int i = 0; i < plan.groups; ++i) {
        json_t* item = json_array_get(gestures, i);
        auto& g = plan.gestures[i];
        json_t* shape = json_array_get(item, 0);
        json_t* source = json_array_get(item, version == 1 ? 3 : 4);
        float oldAmplitude;
        if (!json_is_array(item) || json_array_size(item) != (version == 1 ? 4u : 5u) ||
            !json_is_integer(shape) || json_integer_value(shape) < 0 ||
            json_integer_value(shape) >= int(ExpressionShape::Count) ||
            !number(json_array_get(item, 1), g.destination) ||
            (version == 1 ? !number(json_array_get(item, 2), oldAmplitude) :
             (!number(json_array_get(item, 2), g.directionalChange) ||
              !number(json_array_get(item, 3), g.curvature))) ||
            !json_is_integer(source) || json_integer_value(source) < -1 ||
            json_integer_value(source) >= i) return false;
        g.shape = ExpressionShape(json_integer_value(shape));
        g.source = int(json_integer_value(source));
        if (version == 1) {
            auto at = [&](double beat) {
                int j = 0;
                while (j + 1 < plan.gestureCount - 1 && plan.gesture[j + 1].beat < beat) ++j;
                const auto& a = plan.gesture[j];
                const auto& b = plan.gesture[j + 1];
                double fraction = (beat - a.beat) / (b.beat - a.beat);
                return a.value + fraction * (b.value - a.value);
            };
            double beginBeat = score.events[score.plan.gestures[i].first].onset;
            double endBeat = i + 1 < plan.groups ?
                score.events[score.plan.gestures[i + 1].first].onset : score.length;
            double begin = at(beginBeat), end = at(endBeat);
            g.directionalChange = end - begin;
            g.curvature = at(g.destination) - .5 * (begin + end);
        }
    }
    score.expression = plan;
    if (validExpression(score)) return true;
    score.expression = ExpressionPlan{};
    return false;
}

inline json_t* writePerformance(const PerformancePlan& plan) {
    json_t* result = json_object();
    json_object_set_new(result, "version", json_integer(1));
    const float weights[] = {plan.motivePhrasing, plan.gesturePhrasing, plan.durationContrast,
        plan.harmonicEmphasis, plan.agogicEmphasis, plan.punctuation, plan.repeatedNotes,
        plan.timingStrength, plan.connectedness, plan.dynamicTiming, plan.expectation, plan.accentStrength};
    json_t* character = json_array();
    for (float weight : weights) json_array_append_new(character, json_real(weight));
    json_object_set_new(result, "character", character);
    json_object_set_new(result, "timingRelation", json_integer(plan.timingRelation));
    json_t* groups = json_array();
    for (int i = 0; i < plan.groups; ++i)
        json_array_append_new(groups, json_integer(int(plan.gestures[i])));
    json_object_set_new(result, "gestures", groups);
    json_t* events = json_array();
    for (int i = 0; i < plan.count; ++i) {
        const auto& e = plan.events[i];
        json_array_append_new(events, json_pack("[f,f,f,f,f,f,f,f,i]", e.onset, e.importance,
            e.harmonicTension, e.modalHeight, e.structuralHeight, e.localHeight,
            e.gapSeconds, e.gapFraction, int(e.articulation)));
    }
    json_object_set_new(result, "events", events);
    return result;
}

inline bool readPerformance(json_t* object, Score& score) {
    int version;
    PerformancePlan plan;
    json_t* character = json_object_get(object, "character");
    json_t* groups = json_object_get(object, "gestures");
    json_t* events = json_object_get(object, "events");
    if (!integer(object, "version", version, 1, 1) ||
        !integer(object, "timingRelation", plan.timingRelation, 0, 4) ||
        !json_is_array(character) || json_array_size(character) != 12 ||
        !json_is_array(groups) || json_array_size(groups) != std::size_t(score.plan.groups) ||
        !json_is_array(events) || json_array_size(events) != std::size_t(score.count))
        return false;
    float* weights[] = {&plan.motivePhrasing, &plan.gesturePhrasing, &plan.durationContrast,
        &plan.harmonicEmphasis, &plan.agogicEmphasis, &plan.punctuation, &plan.repeatedNotes,
        &plan.timingStrength, &plan.connectedness, &plan.dynamicTiming, &plan.expectation, &plan.accentStrength};
    for (int i = 0; i < 12; ++i)
        if (!number(json_array_get(character, i), *weights[i])) return false;
    plan.groups = score.plan.groups;
    plan.count = score.count;
    for (int i = 0; i < plan.groups; ++i) {
        json_t* value = json_array_get(groups, i);
        if (!json_is_integer(value) || json_integer_value(value) < 0 ||
            json_integer_value(value) >= int(Articulation::Count)) return false;
        plan.gestures[i] = Articulation(json_integer_value(value));
    }
    for (int i = 0; i < plan.count; ++i) {
        json_t* item = json_array_get(events, i);
        if (!json_is_array(item) || json_array_size(item) != 9) return false;
        auto& e = plan.events[i];
        json_t* articulation = json_array_get(item, 8);
        if (!number(json_array_get(item, 0), e.onset) ||
            !number(json_array_get(item, 1), e.importance) ||
            !number(json_array_get(item, 2), e.harmonicTension) ||
            !number(json_array_get(item, 3), e.modalHeight) ||
            !number(json_array_get(item, 4), e.structuralHeight) ||
            !number(json_array_get(item, 5), e.localHeight) ||
            !number(json_array_get(item, 6), e.gapSeconds) ||
            !number(json_array_get(item, 7), e.gapFraction) ||
            !json_is_integer(articulation) || json_integer_value(articulation) < 0 ||
            json_integer_value(articulation) >= int(Articulation::Count)) return false;
        e.articulation = Articulation(json_integer_value(articulation));
    }
    score.interpretation = plan;
    if (validPerformance(score)) return true;
    score.interpretation = PerformancePlan{};
    return false;
}

} // namespace planJson
} // namespace motive
