#pragma once

#include "imgui.h"

#include <string>
#include <vector>

namespace ImVectorEditor {

enum class Tool {
    Select,
    Pen,
};

enum class HitPart {
    None,
    Anchor,
    HandleIn,
    HandleOut,
};

enum class HandleMode {
    Corner,
    Mirrored,
    Free,
};

struct Anchor {
    ImVec2 position = ImVec2(0.0f, 0.0f);
    ImVec2 handleIn = ImVec2(0.0f, 0.0f);
    ImVec2 handleOut = ImVec2(0.0f, 0.0f);
    bool hasHandleIn = false;
    bool hasHandleOut = false;
    HandleMode handleMode = HandleMode::Corner;
};

struct Path {
    std::vector<Anchor> anchors;
    bool closed = false;

    bool empty() const { return anchors.empty(); }
    void clear() {
        anchors.clear();
        closed = false;
    }
};

// Host-provided transform state. Points are stored in path-local coordinates.
// The editor composes object transform first, then canvas pan/zoom.
struct Transform {
    ImVec2 pan = ImVec2(0.0f, 0.0f);
    float zoom = 1.0f;
    ImVec2 objectTranslation = ImVec2(0.0f, 0.0f);
    float objectRotationRadians = 0.0f;
    ImVec2 objectScale = ImVec2(1.0f, 1.0f);

    ImVec2 LocalToCanvas(const ImVec2& local) const;
    ImVec2 CanvasToLocal(const ImVec2& canvas) const;
};

struct Style {
    ImU32 backgroundColor = IM_COL32(31, 34, 42, 255);
    ImU32 gridColor = IM_COL32(255, 255, 255, 22);
    ImU32 pathColor = IM_COL32(245, 245, 245, 255);
    ImU32 previewColor = IM_COL32(245, 245, 245, 120);
    ImU32 anchorColor = IM_COL32(255, 255, 255, 255);
    ImU32 anchorSelectedColor = IM_COL32(255, 190, 84, 255);
    ImU32 handleColor = IM_COL32(112, 174, 255, 255);
    ImU32 handleLineColor = IM_COL32(112, 174, 255, 130);
    ImU32 closeTargetColor = IM_COL32(120, 240, 160, 255);
    float pathThickness = 2.0f;
    float handleLineThickness = 1.0f;
    float anchorRadius = 5.0f;
    float handleRadius = 3.5f;
    float hitRadius = 9.0f;
    float gridStep = 32.0f;
};

struct Config {
    ImVec2 canvasSize = ImVec2(0.0f, 360.0f);
    Tool tool = Tool::Pen;
    Transform transform;
    Style style;
    bool showGrid = true;
    bool allowKeyboardShortcuts = true;
    bool readOnly = false;
};

struct Result {
    bool changed = false;
    bool committed = false;
    bool canceled = false;
    bool pathClosed = false;
    bool hovered = false;
    bool active = false;
    bool wantsMouseCapture = false;
    bool wantsKeyboardCapture = false;
};

class Editor {
public:
    Result Draw(const char* id, Path& path, const Config& config = Config());

    bool IsHovered() const { return hovered_; }
    bool IsActive() const { return active_; }
    bool WantsMouseCapture() const { return wantsMouseCapture_; }
    bool WantsKeyboardCapture() const { return wantsKeyboardCapture_; }

    void ClearSelection();
    int GetSelectedAnchor() const { return selectedAnchor_; }
    HitPart GetSelectedPart() const { return selectedPart_; }

private:
    struct Hit {
        int anchor = -1;
        HitPart part = HitPart::None;
        float distance = 0.0f;
    };

    Hit HitTest(const Path& path, const Config& config, const ImVec2& canvasOrigin,
                const ImVec2& mouseScreen) const;
    ImVec2 LocalToScreen(const Config& config, const ImVec2& canvasOrigin,
                         const ImVec2& local) const;
    ImVec2 ScreenToLocal(const Config& config, const ImVec2& canvasOrigin,
                         const ImVec2& screen) const;

    void DrawGrid(ImDrawList* drawList, const ImVec2& origin, const ImVec2& size,
                  const Config& config) const;
    void DrawPath(ImDrawList* drawList, const Path& path, const Config& config,
                  const ImVec2& canvasOrigin) const;
    void DrawControls(ImDrawList* drawList, const Path& path, const Config& config,
                      const ImVec2& canvasOrigin, const Hit& hoveredHit) const;

    bool HandleKeyboard(Path& path, const Config& config, Result& result);
    bool HandleMouse(Path& path, const Config& config, const ImVec2& canvasOrigin,
                     const Hit& hoveredHit, Result& result);

    int selectedAnchor_ = -1;
    HitPart selectedPart_ = HitPart::None;
    bool dragging_ = false;
    bool penActive_ = false;
    bool newAnchorDrag_ = false;
    ImVec2 dragStartLocal_ = ImVec2(0.0f, 0.0f);

    bool hovered_ = false;
    bool active_ = false;
    bool wantsMouseCapture_ = false;
    bool wantsKeyboardCapture_ = false;
};

} // namespace ImVectorEditor
