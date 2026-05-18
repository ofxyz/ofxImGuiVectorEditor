#include "ImGuiVectorEditor.h"

#include <algorithm>
#include <cmath>

namespace ImVectorEditor {
namespace {

static constexpr float kMinZoom = 0.0001f;

static ImVec2 add(const ImVec2& a, const ImVec2& b) {
    return ImVec2(a.x + b.x, a.y + b.y);
}

static ImVec2 sub(const ImVec2& a, const ImVec2& b) {
    return ImVec2(a.x - b.x, a.y - b.y);
}

static ImVec2 mul(const ImVec2& a, float s) {
    return ImVec2(a.x * s, a.y * s);
}

static ImVec2 mul(const ImVec2& a, const ImVec2& b) {
    return ImVec2(a.x * b.x, a.y * b.y);
}

static float lengthSq(const ImVec2& v) {
    return v.x * v.x + v.y * v.y;
}

static float length(const ImVec2& v) {
    return std::sqrt(lengthSq(v));
}

static ImVec2 rotate(const ImVec2& p, float radians) {
    const float c = std::cos(radians);
    const float s = std::sin(radians);
    return ImVec2(p.x * c - p.y * s, p.x * s + p.y * c);
}

static ImVec2 cubic(const ImVec2& p0, const ImVec2& p1,
                    const ImVec2& p2, const ImVec2& p3, float t) {
    const float u = 1.0f - t;
    const float uu = u * u;
    const float tt = t * t;
    const float uuu = uu * u;
    const float ttt = tt * t;
    return ImVec2(
        uuu * p0.x + 3.0f * uu * t * p1.x + 3.0f * u * tt * p2.x + ttt * p3.x,
        uuu * p0.y + 3.0f * uu * t * p1.y + 3.0f * u * tt * p2.y + ttt * p3.y);
}

static bool hasCurveBetween(const Anchor& a, const Anchor& b) {
    return a.hasHandleOut || b.hasHandleIn;
}

static void drawSegment(ImDrawList* drawList, const Config& config,
                        const ImVec2& origin, const Anchor& a, const Anchor& b,
                        ImU32 color, float thickness) {
    const ImVec2 p0 = add(origin, config.transform.LocalToCanvas(a.position));
    const ImVec2 p3 = add(origin, config.transform.LocalToCanvas(b.position));

    if (!hasCurveBetween(a, b)) {
        drawList->AddLine(p0, p3, color, thickness);
        return;
    }

    const ImVec2 cp1Local = add(a.position, a.hasHandleOut ? a.handleOut : ImVec2(0.0f, 0.0f));
    const ImVec2 cp2Local = add(b.position, b.hasHandleIn ? b.handleIn : ImVec2(0.0f, 0.0f));
    const ImVec2 cp1 = add(origin, config.transform.LocalToCanvas(cp1Local));
    const ImVec2 cp2 = add(origin, config.transform.LocalToCanvas(cp2Local));
    drawList->AddBezierCubic(p0, cp1, cp2, p3, color, thickness, 32);
}

} // namespace

ImVec2 Transform::LocalToCanvas(const ImVec2& local) const {
    const float safeZoom = std::max(zoom, kMinZoom);
    ImVec2 p = mul(local, objectScale);
    p = rotate(p, objectRotationRadians);
    p = add(p, objectTranslation);
    p = mul(p, safeZoom);
    return add(p, pan);
}

ImVec2 Transform::CanvasToLocal(const ImVec2& canvas) const {
    const float safeZoom = std::max(zoom, kMinZoom);
    ImVec2 p = sub(canvas, pan);
    p = mul(p, 1.0f / safeZoom);
    p = sub(p, objectTranslation);
    p = rotate(p, -objectRotationRadians);
    const float sx = std::abs(objectScale.x) < kMinZoom ? kMinZoom : objectScale.x;
    const float sy = std::abs(objectScale.y) < kMinZoom ? kMinZoom : objectScale.y;
    return ImVec2(p.x / sx, p.y / sy);
}

Result Editor::Draw(const char* id, Path& path, const Config& config) {
    Result result;

    ImVec2 canvasSize = config.canvasSize;
    if (canvasSize.x <= 0.0f) {
        canvasSize.x = ImGui::GetContentRegionAvail().x;
    }
    if (canvasSize.y <= 0.0f) {
        canvasSize.y = ImGui::GetContentRegionAvail().y;
    }
    canvasSize.x = std::max(canvasSize.x, 64.0f);
    canvasSize.y = std::max(canvasSize.y, 64.0f);

    const ImVec2 canvasOrigin = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton(id, canvasSize,
                           ImGuiButtonFlags_MouseButtonLeft |
                           ImGuiButtonFlags_MouseButtonRight);

    hovered_ = ImGui::IsItemHovered();
    const ImVec2 mouseScreen = ImGui::GetIO().MousePos;
    const Hit inputHit = HitTest(path, config, canvasOrigin, mouseScreen);

    if (!config.readOnly) {
        HandleKeyboard(path, config, result);
        HandleMouse(path, config, canvasOrigin, inputHit, result);
    }

    const Hit hoveredHit = HitTest(path, config, canvasOrigin, mouseScreen);
    active_ = ImGui::IsItemActive() || dragging_ || penActive_;
    result.hovered = hovered_;
    result.active = active_;

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    drawList->AddRectFilled(canvasOrigin, add(canvasOrigin, canvasSize),
                            config.style.backgroundColor, 3.0f);
    if (config.showGrid) {
        DrawGrid(drawList, canvasOrigin, canvasSize, config);
    }
    DrawPath(drawList, path, config, canvasOrigin);
    DrawControls(drawList, path, config, canvasOrigin, hoveredHit);
    drawList->AddRect(canvasOrigin, add(canvasOrigin, canvasSize),
                      IM_COL32(255, 255, 255, hovered_ ? 85 : 35), 3.0f);

    wantsMouseCapture_ = hovered_ || dragging_ || penActive_;
    wantsKeyboardCapture_ = penActive_ || selectedAnchor_ >= 0;
    result.wantsMouseCapture = wantsMouseCapture_;
    result.wantsKeyboardCapture = wantsKeyboardCapture_;

    return result;
}

void Editor::ClearSelection() {
    selectedAnchor_ = -1;
    selectedPart_ = HitPart::None;
    dragging_ = false;
    newAnchorDrag_ = false;
}

Editor::Hit Editor::HitTest(const Path& path, const Config& config,
                            const ImVec2& canvasOrigin,
                            const ImVec2& mouseScreen) const {
    Hit best;
    best.distance = config.style.hitRadius;

    for (int i = 0; i < static_cast<int>(path.anchors.size()); ++i) {
        const Anchor& anchor = path.anchors[i];
        const ImVec2 anchorScreen = LocalToScreen(config, canvasOrigin, anchor.position);
        const float anchorDistance = length(sub(mouseScreen, anchorScreen));
        if (anchorDistance <= best.distance) {
            best = {i, HitPart::Anchor, anchorDistance};
        }

        if (anchor.hasHandleIn) {
            const ImVec2 handleScreen = LocalToScreen(config, canvasOrigin,
                                                      add(anchor.position, anchor.handleIn));
            const float handleDistance = length(sub(mouseScreen, handleScreen));
            if (handleDistance <= best.distance) {
                best = {i, HitPart::HandleIn, handleDistance};
            }
        }

        if (anchor.hasHandleOut) {
            const ImVec2 handleScreen = LocalToScreen(config, canvasOrigin,
                                                      add(anchor.position, anchor.handleOut));
            const float handleDistance = length(sub(mouseScreen, handleScreen));
            if (handleDistance <= best.distance) {
                best = {i, HitPart::HandleOut, handleDistance};
            }
        }
    }

    return best;
}

ImVec2 Editor::LocalToScreen(const Config& config, const ImVec2& canvasOrigin,
                             const ImVec2& local) const {
    return add(canvasOrigin, config.transform.LocalToCanvas(local));
}

ImVec2 Editor::ScreenToLocal(const Config& config, const ImVec2& canvasOrigin,
                             const ImVec2& screen) const {
    return config.transform.CanvasToLocal(sub(screen, canvasOrigin));
}

void Editor::DrawGrid(ImDrawList* drawList, const ImVec2& origin, const ImVec2& size,
                      const Config& config) const {
    const float step = std::max(4.0f, config.style.gridStep * config.transform.zoom);
    const ImVec2 end = add(origin, size);
    const float startX = origin.x + std::fmod(config.transform.pan.x, step);
    const float startY = origin.y + std::fmod(config.transform.pan.y, step);

    for (float x = startX; x < end.x; x += step) {
        drawList->AddLine(ImVec2(x, origin.y), ImVec2(x, end.y), config.style.gridColor);
    }
    for (float y = startY; y < end.y; y += step) {
        drawList->AddLine(ImVec2(origin.x, y), ImVec2(end.x, y), config.style.gridColor);
    }
}

void Editor::DrawPath(ImDrawList* drawList, const Path& path, const Config& config,
                      const ImVec2& canvasOrigin) const {
    if (path.anchors.empty()) {
        return;
    }

    for (int i = 1; i < static_cast<int>(path.anchors.size()); ++i) {
        const bool activeClickDragSegment =
            dragging_ && newAnchorDrag_ && selectedAnchor_ == i;
        drawSegment(drawList, config, canvasOrigin, path.anchors[i - 1],
                    path.anchors[i],
                    activeClickDragSegment ? config.style.previewColor : config.style.pathColor,
                    config.style.pathThickness);
    }

    if (path.closed && path.anchors.size() > 2) {
        drawSegment(drawList, config, canvasOrigin, path.anchors.back(),
                    path.anchors.front(), config.style.pathColor,
                    config.style.pathThickness);
    }
}

void Editor::DrawControls(ImDrawList* drawList, const Path& path, const Config& config,
                          const ImVec2& canvasOrigin, const Hit& hoveredHit) const {
    for (int i = 0; i < static_cast<int>(path.anchors.size()); ++i) {
        const Anchor& anchor = path.anchors[i];
        const bool selected = i == selectedAnchor_;
        const bool closeTarget = i == 0 &&
                                 hoveredHit.anchor == 0 &&
                                 hoveredHit.part == HitPart::Anchor &&
                                 path.anchors.size() >= 3 &&
                                 !path.closed;
        const ImVec2 anchorScreen = LocalToScreen(config, canvasOrigin, anchor.position);

        if (anchor.hasHandleIn) {
            const ImVec2 handle = LocalToScreen(config, canvasOrigin,
                                                add(anchor.position, anchor.handleIn));
            drawList->AddLine(anchorScreen, handle, config.style.handleLineColor,
                              config.style.handleLineThickness);
            drawList->AddCircleFilled(handle, config.style.handleRadius,
                                      selected && selectedPart_ == HitPart::HandleIn
                                          ? config.style.anchorSelectedColor
                                          : config.style.handleColor);
        }

        if (anchor.hasHandleOut) {
            const ImVec2 handle = LocalToScreen(config, canvasOrigin,
                                                add(anchor.position, anchor.handleOut));
            drawList->AddLine(anchorScreen, handle, config.style.handleLineColor,
                              config.style.handleLineThickness);
            drawList->AddCircleFilled(handle, config.style.handleRadius,
                                      selected && selectedPart_ == HitPart::HandleOut
                                          ? config.style.anchorSelectedColor
                                          : config.style.handleColor);
        }

        ImU32 anchorColor = config.style.anchorColor;
        if (selected && selectedPart_ == HitPart::Anchor) {
            anchorColor = config.style.anchorSelectedColor;
        } else if (closeTarget) {
            anchorColor = config.style.closeTargetColor;
        }

        drawList->AddCircleFilled(anchorScreen, config.style.anchorRadius + 1.5f,
                                  IM_COL32(0, 0, 0, 180));
        drawList->AddCircleFilled(anchorScreen, config.style.anchorRadius, anchorColor);
    }
}

bool Editor::HandleKeyboard(Path& path, const Config& config, Result& result) {
    if (!config.allowKeyboardShortcuts || !wantsKeyboardCapture_) {
        return false;
    }

    bool changed = false;
    if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        if (penActive_) {
            path.clear();
            penActive_ = false;
            result.canceled = true;
            changed = true;
        }
        ClearSelection();
    } else if (ImGui::IsKeyPressed(ImGuiKey_Enter)) {
        if (penActive_ && path.anchors.size() >= 2) {
            penActive_ = false;
            result.committed = true;
        }
    } else if (ImGui::IsKeyPressed(ImGuiKey_Backspace) ||
               ImGui::IsKeyPressed(ImGuiKey_Delete)) {
        if (penActive_ && !path.anchors.empty()) {
            path.anchors.pop_back();
            selectedAnchor_ = path.anchors.empty()
                ? -1
                : static_cast<int>(path.anchors.size()) - 1;
            selectedPart_ = selectedAnchor_ >= 0 ? HitPart::Anchor : HitPart::None;
            if (path.anchors.empty()) {
                penActive_ = false;
            }
            changed = true;
        } else if (selectedAnchor_ >= 0 &&
                   selectedAnchor_ < static_cast<int>(path.anchors.size())) {
            path.anchors.erase(path.anchors.begin() + selectedAnchor_);
            selectedAnchor_ = std::min(selectedAnchor_,
                                       static_cast<int>(path.anchors.size()) - 1);
            selectedPart_ = selectedAnchor_ >= 0 ? HitPart::Anchor : HitPart::None;
            changed = true;
        }
    }

    result.changed = result.changed || changed;
    return changed;
}

bool Editor::HandleMouse(Path& path, const Config& config, const ImVec2& canvasOrigin,
                         const Hit& hoveredHit, Result& result) {
    bool changed = false;
    const ImGuiIO& io = ImGui::GetIO();
    const ImVec2 mouseLocal = ScreenToLocal(config, canvasOrigin, io.MousePos);

    if (hovered_ && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        if (config.tool == Tool::Pen) {
            if (penActive_ &&
                hoveredHit.anchor == 0 && hoveredHit.part == HitPart::Anchor &&
                path.anchors.size() >= 3) {
                path.closed = true;
                penActive_ = false;
                result.pathClosed = true;
                result.committed = true;
                changed = true;
            } else {
                if (!penActive_ && path.closed) {
                    path.clear();
                    ClearSelection();
                }
                Anchor anchor;
                anchor.position = mouseLocal;
                path.anchors.push_back(anchor);
                selectedAnchor_ = static_cast<int>(path.anchors.size()) - 1;
                selectedPart_ = HitPart::Anchor;
                penActive_ = true;
                dragging_ = true;
                newAnchorDrag_ = true;
                dragStartLocal_ = mouseLocal;
                changed = true;
            }
        } else {
            selectedAnchor_ = hoveredHit.anchor;
            selectedPart_ = hoveredHit.part;
            dragging_ = hoveredHit.part != HitPart::None;
            newAnchorDrag_ = false;
        }
    }

    if (dragging_ && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.0f) &&
        selectedAnchor_ >= 0 && selectedAnchor_ < static_cast<int>(path.anchors.size())) {
        Anchor& anchor = path.anchors[selectedAnchor_];
        if (selectedPart_ == HitPart::Anchor) {
            if (newAnchorDrag_) {
                const ImVec2 delta = sub(mouseLocal, dragStartLocal_);
                if (lengthSq(delta) > 9.0f) {
                    anchor.handleOut = delta;
                    anchor.handleIn = mul(delta, -1.0f);
                    anchor.hasHandleOut = true;
                    anchor.hasHandleIn = true;
                    anchor.handleMode = HandleMode::Mirrored;
                    changed = true;
                }
            } else {
                anchor.position = mouseLocal;
                changed = true;
            }
        } else if (selectedPart_ == HitPart::HandleIn) {
            anchor.handleIn = sub(mouseLocal, anchor.position);
            anchor.hasHandleIn = true;
            if (anchor.handleMode == HandleMode::Mirrored) {
                anchor.handleOut = mul(anchor.handleIn, -1.0f);
                anchor.hasHandleOut = true;
            } else {
                anchor.handleMode = HandleMode::Free;
            }
            changed = true;
        } else if (selectedPart_ == HitPart::HandleOut) {
            anchor.handleOut = sub(mouseLocal, anchor.position);
            anchor.hasHandleOut = true;
            if (anchor.handleMode == HandleMode::Mirrored) {
                anchor.handleIn = mul(anchor.handleOut, -1.0f);
                anchor.hasHandleIn = true;
            } else {
                anchor.handleMode = HandleMode::Free;
            }
            changed = true;
        }
    }

    if (dragging_ && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
        dragging_ = false;
        newAnchorDrag_ = false;
    }

    result.changed = result.changed || changed;
    return changed;
}

} // namespace ImVectorEditor
