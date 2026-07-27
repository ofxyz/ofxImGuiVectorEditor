#pragma once

// Header-only SVG import for PathDocument — opt-in because it requires ofxSvg.
//
// Include this from your app (not from addon code) and add ofxSvg to the
// project's addons.make. Kept out of ofxVectorEditor.cpp on purpose: the
// compiled addon objects are shared between projects, so the addon itself must
// not link against addons only some apps use.

#include "ofxVectorEditor.h"
#include "ofxSvg.h"

namespace ImVectorEditor {

/// Append each drawable path in @p file as a new document layer and make the
/// first one active. Returns the index of the first added layer, or -1.
inline int loadSvg(const of::filesystem::path& file, PathDocument& doc) {
    ofxSvg svg;
    if (!svg.load(file)) {
        ofLogError("ImVectorEditor::loadSvg") << "could not load " << file;
        return -1;
    }

    const std::string base = file.stem().string();
    int firstNew = -1;
    for (int i = 0; i < svg.getNumPath(); ++i) {
        ofPath& src = svg.getPathAt(i);
        if (src.getCommands().empty()) continue;

        const int idx = doc.addLayer(
            svg.getNumPath() > 1 ? base + " " + ofToString(i + 1) : base);
        auto& layer = doc.layers[(size_t)idx];
        layer.path = src;
        layer.path.setFilled(false);
        layer.color = src.getStrokeWidth() > 0.f
            ? ofColor(src.getStrokeColor())
            : ofColor(src.getFillColor());
        if (firstNew < 0) firstNew = idx;
    }

    if (firstNew >= 0)
        doc.activeLayer = firstNew;
    return firstNew;
}

/// Replace @p doc contents with paths from @p file. Returns first layer index, or -1.
inline int loadSvgReplace(const of::filesystem::path& file, PathDocument& doc) {
    doc.layers.clear();
    doc.activeLayer = -1;
    return loadSvg(file, doc);
}

/// Write visible layers as stroked paths. Geometry only — no Z / height.
inline bool saveSvg(const of::filesystem::path& file, const PathDocument& doc) {
    ofxSvg svg;
    ofRectangle bounds;
    bool haveBounds = false;

    for (const auto& layer : doc.layers) {
        if (!layer.visible || layer.path.getCommands().empty())
            continue;

        ofPath p = layer.path;
        p.setFilled(false);
        p.setStrokeColor(layer.color);
        p.setStrokeWidth(layer.strokeWidth > 0.f ? layer.strokeWidth : 1.f);
        svg.add(p);

        ofRectangle layerBounds;
        bool any = false;
        for (const auto& poly : p.getOutline()) {
            const ofRectangle pb = poly.getBoundingBox();
            if (!any) {
                layerBounds = pb;
                any = true;
            } else {
                layerBounds.growToInclude(pb);
            }
        }
        if (!any)
            continue;
        if (!haveBounds) {
            bounds = layerBounds;
            haveBounds = true;
        } else {
            bounds.growToInclude(layerBounds);
        }
    }

    if (haveBounds) {
        const float pad = 2.f;
        bounds.x -= pad;
        bounds.y -= pad;
        bounds.width += pad * 2.f;
        bounds.height += pad * 2.f;
        svg.setViewBox(bounds);
        svg.setBounds(bounds);
    }

    if (!svg.save(file)) {
        ofLogError("ImVectorEditor::saveSvg") << "could not save " << file;
        return false;
    }
    return true;
}

} // namespace ImVectorEditor
