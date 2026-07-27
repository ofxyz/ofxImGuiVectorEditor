#pragma once

// openFrameworks-facing layer of ofxVectorEditor.
//
// ImGuiVectorEditor.h/.cpp is the pure ImGui widget (with optional built-in
// ofPath conversion when compiled inside OF). This header adds the OF
// conveniences: an ofPath-first PathEditor panel, a layered PathDocument, and
// SVG import. Everything is instantiable — no singletons, no global state.

#include "ImGuiVectorEditor.h"
#include "ofMain.h"

#include <functional>
#include <string>
#include <vector>

namespace ImVectorEditor {

// ----------------------------------------------------------------------------
// PathEditor — bind an ofPath, edit it in a self-contained ImGui panel.
// ----------------------------------------------------------------------------
//
//   ImVectorEditor::PathEditor pathEditor;
//   pathEditor.bind(myPath);                 // setup
//   pathEditor.draw("##editor");             // each frame, inside ImGui window
//
// Edits write straight back to the bound ofPath; onChange fires after each
// change. The panel handles pan (middle-drag / Alt+LMB), zoom (wheel, about
// the cursor), optional rulers, and the grid/snap options from Config.
class PathEditor {
public:
    /// Bind @p path and sync the editor contents from it.
    void bind(ofPath& path);
    void unbind();
    ofPath* boundPath() const { return bound_; }

    /// Re-read the bound ofPath (e.g. after external modification).
    void syncFromPath();
    /// Write the editor contents back to the bound ofPath.
    void applyToPath();

    /// Called after every change that was applied to the bound path.
    void setOnChange(std::function<void()> fn) { onChange_ = std::move(fn); }

    /// Draw panel filling @p size (0 = available space). Call inside a window.
    Result draw(const char* id, ImVec2 size = ImVec2(0.0f, 0.0f));

    void resetView();
    /// Frame the current geometry in the canvas (uses the last drawn size).
    void fitToContent(float marginPx = 24.0f);

    Editor& editor() { return editor_; }
    const Editor& editor() const { return editor_; }
    Config& config() { return config_; }
    Style& style() { return config_.style; }
    Path& path() { return scratch_; }
    const Path& path() const { return scratch_; }

    bool showRulers = true;
    /// Unit label drawn in the ruler corner (display only).
    std::string rulerUnit = "px";

private:
    void handleViewInput(const ImVec2& canvasMin, const ImVec2& canvasMax,
                         bool hovered);
    void drawRulers(const ImVec2& canvasMin, const ImVec2& canvasMax) const;

    Editor editor_;
    Path scratch_;
    Config config_;
    ofPath* bound_ = nullptr;
    std::function<void()> onChange_;
    ImVec2 lastCanvasSize_ = ImVec2(0.0f, 0.0f);
    bool panning_ = false;
};

// ----------------------------------------------------------------------------
// PathDocument — ordered ofPath layers with an ImGui layers panel.
// ----------------------------------------------------------------------------

struct PathLayer {
    std::string name = "Layer";
    bool visible = true;
    bool locked = false;
    ofColor color = ofColor(235, 235, 235);
    float strokeWidth = 2.0f;
    ofPath path;
};

class PathDocument {
public:
    std::vector<PathLayer> layers;
    int activeLayer = -1;

    bool empty() const { return layers.empty(); }
    PathLayer* active();
    const PathLayer* active() const;

    /// Append a layer (auto-named when @p name is empty) and make it active.
    int addLayer(const std::string& name = "");
    void removeLayer(int index);
    bool moveLayer(int from, int to);

    /// Draw visible layers bottom-up as outlines with each layer's color and
    /// stroke width. @p skipIndex hides one layer (e.g. shown by an editor).
    void draw(int skipIndex = -1);

    /// Layer rows: select, visibility, lock, double-click rename, drag to
    /// reorder, +/- buttons. Returns true when the list or active layer
    /// changed (rebind any PathEditor pointing at a layer path).
    bool drawImGuiPanel(const char* id = "##pathdoc_layers");

private:
    int renamingLayer_ = -1;
    bool renameFocusPending_ = false;
};

// SVG import/export lives in ofxVectorEditorSvg.h (header-only, opt-in): include
// it from your app and add ofxSvg to that project's addons.make. It is kept out
// of this compiled .cpp so apps that never touch SVGs don't need ofxSvg.

} // namespace ImVectorEditor
