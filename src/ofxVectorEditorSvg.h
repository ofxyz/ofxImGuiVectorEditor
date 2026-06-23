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

} // namespace ImVectorEditor
