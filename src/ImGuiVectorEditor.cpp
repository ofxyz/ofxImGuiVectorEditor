#include "ImGuiVectorEditor.h"

#include <algorithm>
#include <cmath>

#if defined(IM_VECTOR_EDITOR_OFPATH)
#  include <limits>
#  include <glm/gtc/constants.hpp>
#endif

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

static ImVec2 constrainToRightAngles(const ImVec2& v) {
    if (lengthSq(v) < 1e-6f)
        return v;
    const float angle = std::atan2(v.y, v.x);
    constexpr float kQuarter = 1.5707963267948966f;
    const float snapped = std::round(angle / kQuarter) * kQuarter;
    const float len = length(v);
    return ImVec2(std::cos(snapped) * len, std::sin(snapped) * len);
}

static ImVec2 constrainAxisLock(const ImVec2& v) {
    if (lengthSq(v) < 1e-6f)
        return v;
    if (std::abs(v.x) >= std::abs(v.y))
        return ImVec2(v.x, 0.0f);
    return ImVec2(0.0f, v.y);
}

static ImVec2 applyShiftConstraint(const ImVec2& v, bool shift, bool angleSnap) {
    if (!shift)
        return v;
    return angleSnap ? constrainToRightAngles(v) : constrainAxisLock(v);
}

static ImVec2 lerp(const ImVec2& a, const ImVec2& b, float t) {
    return add(a, mul(sub(b, a), t));
}

static bool snapActive(const Config& config) {
    // Ctrl (Cmd on macOS via io.ConfigMacOSXBehaviors) inverts the snap toggle.
    return config.snapToGrid != ImGui::GetIO().KeyCtrl;
}

static ImVec2 maybeSnapToGrid(const Config& config, const ImVec2& local) {
    if (!snapActive(config))
        return local;
    const float step = config.snapStep > 0.0f ? config.snapStep : config.style.gridStep;
    if (step <= 0.0f)
        return local;
    return ImVec2(std::round(local.x / step) * step,
                  std::round(local.y / step) * step);
}

static float distSqPointSegment(const ImVec2& p, const ImVec2& a, const ImVec2& b) {
    const ImVec2 ab = sub(b, a);
    const float lenSq = lengthSq(ab);
    if (lenSq < 1e-6f)
        return lengthSq(sub(p, a));
    float t = ((p.x - a.x) * ab.x + (p.y - a.y) * ab.y) / lenSq;
    t = std::clamp(t, 0.0f, 1.0f);
    return lengthSq(sub(p, add(a, mul(ab, t))));
}

static float distSqPointCubic(const ImVec2& p, const ImVec2& p0, const ImVec2& p1,
                              const ImVec2& p2, const ImVec2& p3, float& outT) {
    float best = 1e9f;
    outT = 0.5f;
    constexpr int kSamples = 24;
    for (int i = 0; i <= kSamples; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSamples);
        const float d = lengthSq(sub(p, cubic(p0, p1, p2, p3, t)));
        if (d < best) {
            best = d;
            outT = t;
        }
    }
    return best;
}

} // namespace

void smoothAnchor(Contour& contour, int index) {
    const int n = static_cast<int>(contour.anchors.size());
    if (index < 0 || index >= n) return;

    auto add = [](const ImVec2& a, const ImVec2& b) { return ImVec2(a.x + b.x, a.y + b.y); };
    auto sub = [](const ImVec2& a, const ImVec2& b) { return ImVec2(a.x - b.x, a.y - b.y); };
    auto mul = [](const ImVec2& a, float s) { return ImVec2(a.x * s, a.y * s); };
    auto lengthSq = [](const ImVec2& v) { return v.x * v.x + v.y * v.y; };
    auto length = [&](const ImVec2& v) { return std::sqrt(lengthSq(v)); };

    Anchor& a = contour.anchors[index];
    const bool hasPrev = contour.closed || index > 0;
    const bool hasNext = contour.closed || index < n - 1;
    const int prevIdx = contour.closed ? (index - 1 + n) % n : index - 1;
    const int nextIdx = contour.closed ? (index + 1) % n : index + 1;

    ImVec2 outDir(0.f, 0.f), inDir(0.f, 0.f);
    float outLen = 0.f, inLen = 0.f;
    if (hasNext) {
        const ImVec2 d = sub(contour.anchors[nextIdx].position, a.position);
        outLen = length(d);
        if (outLen > 1e-4f) outDir = mul(d, 1.f / outLen);
    }
    if (hasPrev) {
        const ImVec2 d = sub(a.position, contour.anchors[prevIdx].position);
        inLen = length(d);
        if (inLen > 1e-4f) inDir = mul(d, 1.f / inLen);
    }

    ImVec2 tangent(1.f, 0.f);
    if (hasPrev && hasNext) {
        tangent = add(inDir, outDir);
        if (lengthSq(tangent) < 1e-6f)
            tangent = outDir;
        else
            tangent = mul(tangent, 1.f / length(tangent));
    } else if (hasNext) {
        tangent = outDir;
    } else if (hasPrev) {
        tangent = mul(inDir, -1.f);
    }

    constexpr float kScale = 1.f / 3.f;
    constexpr float kMinHandle = 12.f;

    a.hasHandleIn = false;
    a.hasHandleOut = false;
    if (hasNext) {
        a.handleOut = mul(tangent, std::max(kMinHandle, outLen * kScale));
        a.hasHandleOut = true;
    }
    if (hasPrev) {
        a.handleIn = mul(tangent, -std::max(kMinHandle, inLen * kScale));
        a.hasHandleIn = true;
    }
    a.handleMode = HandleMode::Mirrored;
}

void smoothPath(Path& path) {
    for (auto& contour : path.contours) {
        for (int i = 0; i < static_cast<int>(contour.anchors.size()); ++i)
            smoothAnchor(contour, i);
    }
}

namespace {

static void cycleAnchorHandleMode(Contour& contour, int index) {
    if (index < 0 || index >= static_cast<int>(contour.anchors.size())) return;

    auto mul = [](const ImVec2& a, float s) { return ImVec2(a.x * s, a.y * s); };

    Anchor& a = contour.anchors[index];
    switch (a.handleMode) {
    case HandleMode::Corner:
        if (!a.hasHandleIn && !a.hasHandleOut)
            smoothAnchor(contour, index);
        else {
            if (a.hasHandleOut && !a.hasHandleIn) {
                a.handleIn = mul(a.handleOut, -1.f);
                a.hasHandleIn = true;
            } else if (a.hasHandleIn && !a.hasHandleOut) {
                a.handleOut = mul(a.handleIn, -1.f);
                a.hasHandleOut = true;
            }
            a.handleMode = HandleMode::Mirrored;
        }
        break;
    case HandleMode::Mirrored:
        a.handleMode = HandleMode::Free;
        break;
    case HandleMode::Free:
        a.hasHandleIn = false;
        a.hasHandleOut = false;
        a.handleIn = ImVec2(0.f, 0.f);
        a.handleOut = ImVec2(0.f, 0.f);
        a.handleMode = HandleMode::Corner;
        break;
    }
}

static void splitCubicAt(const ImVec2& p0, const ImVec2& p1, const ImVec2& p2,
                         const ImVec2& p3, float t,
                         ImVec2& leftHandleOut, ImVec2& mid,
                         ImVec2& midHandleIn, ImVec2& midHandleOut,
                         ImVec2& rightHandleIn) {
    const ImVec2 q0 = lerp(p0, p1, t);
    const ImVec2 q1 = lerp(p1, p2, t);
    const ImVec2 q2 = lerp(p2, p3, t);
    const ImVec2 r0 = lerp(q0, q1, t);
    const ImVec2 r1 = lerp(q1, q2, t);
    mid = lerp(r0, r1, t);
    leftHandleOut = sub(q0, p0);
    midHandleIn = sub(r0, mid);
    midHandleOut = sub(r1, mid);
    rightHandleIn = sub(r1, p3);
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

static void drawMarker(ImDrawList* drawList, const ImVec2& c, float r,
                       MarkerShape shape, ImU32 color) {
    switch (shape) {
    case MarkerShape::Square:
        drawList->AddRectFilled(ImVec2(c.x - r, c.y - r),
                                ImVec2(c.x + r, c.y + r), color);
        break;
    case MarkerShape::Diamond:
        drawList->AddQuadFilled(ImVec2(c.x, c.y - r), ImVec2(c.x + r, c.y),
                                ImVec2(c.x, c.y + r), ImVec2(c.x - r, c.y),
                                color);
        break;
    case MarkerShape::Triangle:
        drawList->AddTriangleFilled(ImVec2(c.x, c.y - r),
                                    ImVec2(c.x + r * 0.95f, c.y + r * 0.8f),
                                    ImVec2(c.x - r * 0.95f, c.y + r * 0.8f),
                                    color);
        break;
    case MarkerShape::Circle:
    default:
        drawList->AddCircleFilled(c, r, color);
        break;
    }
}

static MarkerShape anchorShapeFor(const Style& style, const Anchor& a) {
    if (!a.hasHandleIn && !a.hasHandleOut)
        return style.cornerAnchorShape;
    if (a.hasHandleIn != a.hasHandleOut)
        return style.tangentAnchorShape;
    if (a.handleMode == HandleMode::Mirrored)
        return style.smoothAnchorShape;
    if (a.handleMode == HandleMode::Free)
        return style.freeAnchorShape;
    return style.cornerAnchorShape;
}

static void pruneEmptyContours(Path& path) {
    path.contours.erase(
        std::remove_if(path.contours.begin(), path.contours.end(),
                       [](const Contour& c) { return c.empty(); }),
        path.contours.end());
}

static int clampStartAnchor(const Contour& c) {
    if (c.anchors.empty()) return 0;
    int idx = c.startAnchor;
    if (idx < 0 || idx >= static_cast<int>(c.anchors.size())) idx = 0;
    return idx;
}

} // namespace

void reverseContour(Contour& contour) {
    if (contour.anchors.size() < 2) return;
    std::vector<Anchor> reversed;
    reversed.reserve(contour.anchors.size());
    for (int i = static_cast<int>(contour.anchors.size()) - 1; i >= 0; --i) {
        Anchor a = contour.anchors[static_cast<size_t>(i)];
        std::swap(a.handleIn, a.handleOut);
        std::swap(a.hasHandleIn, a.hasHandleOut);
        reversed.push_back(a);
    }
    contour.anchors = std::move(reversed);
    contour.startAnchor = 0;
}

void setContourStartPoint(Contour& contour, int anchorIdx) {
    const int n = static_cast<int>(contour.anchors.size());
    if (n == 0) return;
    anchorIdx = std::clamp(anchorIdx, 0, n - 1);
    if (anchorIdx == 0) {
        contour.startAnchor = 0;
        return;
    }
    std::rotate(contour.anchors.begin(),
                contour.anchors.begin() + anchorIdx,
                contour.anchors.end());
    contour.startAnchor = 0;
}

void breakContourAt(Path& path, int contourIdx, int anchorIdx) {
    if (contourIdx < 0 || contourIdx >= static_cast<int>(path.contours.size()))
        return;
    Contour& c = path.contours[static_cast<size_t>(contourIdx)];
    if (anchorIdx <= 0 || anchorIdx >= static_cast<int>(c.anchors.size()))
        return;

    Contour tail;
    tail.anchors.assign(c.anchors.begin() + anchorIdx, c.anchors.end());
    tail.closed = c.closed;
    tail.startAnchor = 0;
    c.anchors.erase(c.anchors.begin() + anchorIdx, c.anchors.end());
    c.closed = false;
    c.startAnchor = 0;
    path.contours.insert(path.contours.begin() + contourIdx + 1, tail);
}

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

Contour* Editor::contourAt(Path& path, int ci) {
    if (ci < 0 || ci >= static_cast<int>(path.contours.size())) return nullptr;
    return &path.contours[static_cast<size_t>(ci)];
}

const Contour* Editor::contourAt(const Path& path, int ci) const {
    if (ci < 0 || ci >= static_cast<int>(path.contours.size())) return nullptr;
    return &path.contours[static_cast<size_t>(ci)];
}

void Editor::ClearSelection() {
    selectedContour_ = -1;
    selectedAnchor_ = -1;
    selectedPart_ = HitPart::None;
    dragging_ = false;
    newAnchorDrag_ = false;
    multiSelected_.clear();
    marqueePending_ = false;
    marqueeActive_ = false;
}

void Editor::ResetInteractionState() {
    FinishPenContour();
    ClearSelection();
    postCloseHandleDrag_ = false;
    postCloseSkipRelease_ = false;
    penDeleteHoverContour_ = -1;
    penDeleteHoverAnchor_ = -1;
    penInsertHit_ = {};
    pencilActive_ = false;
    pencilContour_ = -1;
    pencilPoints_.clear();
}

bool Editor::isPenFamilyTool(Tool tool) const {
    return tool == Tool::Pen || tool == Tool::PenAdd || tool == Tool::PenRemove;
}

bool Editor::isAnchorEditTool(Tool tool) const {
    return tool == Tool::DirectSelect || isPenFamilyTool(tool) || tool == Tool::Pencil;
}

void Editor::commitPencilStroke(Path& path, Result& result) {
    if (pencilContour_ < 0 || pencilPoints_.size() < 2) {
        if (pencilContour_ >= 0 && pencilContour_ < static_cast<int>(path.contours.size())) {
            path.contours.erase(path.contours.begin() + pencilContour_);
            pruneEmptyContours(path);
        }
        pencilActive_ = false;
        pencilContour_ = -1;
        pencilPoints_.clear();
        return;
    }

    Contour* c = contourAt(path, pencilContour_);
    if (!c) {
        pencilActive_ = false;
        pencilContour_ = -1;
        pencilPoints_.clear();
        return;
    }

    c->anchors.clear();
    for (const ImVec2& p : pencilPoints_) {
        Anchor a;
        a.position = p;
        a.handleMode = HandleMode::Corner;
        c->anchors.push_back(a);
    }
    c->closed = false;

    pencilActive_ = false;
    pencilContour_ = -1;
    pencilPoints_.clear();
    result.committed = true;
    result.changed   = true;
}

bool Editor::isMultiSelected(int ci, int ai) const {
    for (const auto& sel : multiSelected_)
        if (sel.first == ci && sel.second == ai)
            return true;
    return false;
}

void Editor::removeFromMultiSelection(int ci, int ai) {
    multiSelected_.erase(
        std::remove(multiSelected_.begin(), multiSelected_.end(),
                    std::make_pair(ci, ai)),
        multiSelected_.end());
}

void Editor::applyMarqueeSelection(const Path& path, bool additive) {
    const float x0 = std::min(marqueeStartLocal_.x, marqueeEndLocal_.x);
    const float x1 = std::max(marqueeStartLocal_.x, marqueeEndLocal_.x);
    const float y0 = std::min(marqueeStartLocal_.y, marqueeEndLocal_.y);
    const float y1 = std::max(marqueeStartLocal_.y, marqueeEndLocal_.y);

    if (!additive)
        multiSelected_.clear();

    for (int ci = 0; ci < static_cast<int>(path.contours.size()); ++ci) {
        const Contour& c = path.contours[static_cast<size_t>(ci)];
        for (int i = 0; i < static_cast<int>(c.anchors.size()); ++i) {
            const ImVec2& p = c.anchors[static_cast<size_t>(i)].position;
            if (p.x >= x0 && p.x <= x1 && p.y >= y0 && p.y <= y1
                && !isMultiSelected(ci, i))
                multiSelected_.emplace_back(ci, i);
        }
    }

    if (multiSelected_.size() == 1) {
        selectedContour_ = multiSelected_[0].first;
        selectedAnchor_ = multiSelected_[0].second;
        selectedPart_ = HitPart::Anchor;
    } else {
        selectedContour_ = -1;
        selectedAnchor_ = -1;
        selectedPart_ = HitPart::None;
    }
}

void Editor::deleteMultiSelectedAnchors(Path& path) {
    // Erase highest indices first so earlier (contour, anchor) pairs stay valid.
    std::sort(multiSelected_.begin(), multiSelected_.end(),
              [](const std::pair<int, int>& a, const std::pair<int, int>& b) {
                  return a > b;
              });
    multiSelected_.erase(
        std::unique(multiSelected_.begin(), multiSelected_.end()),
        multiSelected_.end());

    for (const auto& sel : multiSelected_) {
        Contour* c = contourAt(path, sel.first);
        if (!c || sel.second < 0
            || sel.second >= static_cast<int>(c->anchors.size()))
            continue;
        c->anchors.erase(c->anchors.begin() + sel.second);
        if (c->startAnchor >= static_cast<int>(c->anchors.size()))
            c->startAnchor = 0;
    }
    pruneEmptyContours(path);
    ClearSelection();
}

void Editor::DrawMarquee(ImDrawList* drawList, const Config& config,
                         const ImVec2& canvasOrigin) const {
    if (!marqueeActive_) return;
    const ImVec2 a = LocalToScreen(config, canvasOrigin, marqueeStartLocal_);
    const ImVec2 b = LocalToScreen(config, canvasOrigin, marqueeEndLocal_);
    const ImVec2 mn(std::min(a.x, b.x), std::min(a.y, b.y));
    const ImVec2 mx(std::max(a.x, b.x), std::max(a.y, b.y));
    drawList->AddRectFilled(mn, mx, config.style.marqueeFillColor);
    drawList->AddRect(mn, mx, config.style.marqueeStrokeColor, 0.f, 0, 1.f);
}

void Editor::FinishPenContour() {
    penActive_ = false;
    penContour_ = -1;
}

void Editor::StartNewContour(Path& path) {
    FinishPenContour();
    path.appendContour();
    penContour_ = static_cast<int>(path.contours.size()) - 1;
}

void Editor::beginPostCloseHandleDrag(Contour& contour, int contourIdx, Result& result) {
    if (contour.anchors.size() < 3) return;
    const int lastIdx = static_cast<int>(contour.anchors.size()) - 1;
    contour.closed = true;
    postCloseHandleDrag_ = true;
    postCloseSkipRelease_ = true;
    penContour_ = contourIdx;
    selectedContour_ = contourIdx;
    selectedAnchor_ = lastIdx;
    selectedPart_ = HitPart::Anchor;
    penActive_ = true;
    dragging_ = true;
    newAnchorDrag_ = true;
    dragStartLocal_ = contour.anchors[static_cast<size_t>(lastIdx)].position;
    result.pathClosed = true;
}

Result Editor::Draw(const char* id, Path& path, const Config& config) {
    Result result;
    escapeHandledThisFrame_ = false;

    if (config.tool != lastTool_) {
        // Finish an in-progress pencil stroke onto @p path before wiping state,
        // otherwise switching tools drops the stroke that was only in pencilPoints_.
        if (pencilActive_)
            commitPencilStroke(path, result);
        ResetInteractionState();
        lastTool_ = config.tool;
    }

    // Drop multi-selection entries invalidated by structural edits (anchor
    // insert/delete, contour break/prune, external path rebuilds).
    multiSelected_.erase(
        std::remove_if(multiSelected_.begin(), multiSelected_.end(),
                       [&](const std::pair<int, int>& sel) {
                           const Contour* c = contourAt(path, sel.first);
                           return !c || sel.second < 0
                               || sel.second >= static_cast<int>(c->anchors.size());
                       }),
        multiSelected_.end());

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
    Hit segmentHit {};
    penDeleteHoverContour_ = -1;
    penDeleteHoverAnchor_ = -1;
    penInsertHit_ = {};
    if (isPenFamilyTool(config.tool) && !penActive_) {
        const bool allowPenInsert = config.tool == Tool::Pen || config.tool == Tool::PenAdd;
        const bool allowPenDelete = config.tool == Tool::Pen || config.tool == Tool::PenRemove;
        if (allowPenInsert) {
            for (int ci = 0; ci < static_cast<int>(path.contours.size()); ++ci) {
                const Hit h = HitTestSegments(path.contours[static_cast<size_t>(ci)],
                                              config, canvasOrigin, mouseScreen, inputHit, ci);
                if (h.part == HitPart::Segment
                    && (segmentHit.part != HitPart::Segment || h.distance < segmentHit.distance))
                    segmentHit = h;
            }
            if (segmentHit.part == HitPart::Segment)
                penInsertHit_ = segmentHit;
        }
        if (allowPenDelete && inputHit.part == HitPart::Anchor && inputHit.contour >= 0
            && inputHit.anchor >= 0) {
            const Contour& c = path.contours[static_cast<size_t>(inputHit.contour)];
            const int last = static_cast<int>(c.anchors.size()) - 1;
            const bool interior = inputHit.anchor > 0 && inputHit.anchor < last;
            if (c.closed || interior || c.anchors.size() <= 1) {
                penDeleteHoverContour_ = inputHit.contour;
                penDeleteHoverAnchor_ = inputHit.anchor;
            }
        }
    }

    if (!config.readOnly && isAnchorEditTool(config.tool)) {
        HandleKeyboard(path, config, result);
        HandleMouse(path, config, canvasOrigin, inputHit, segmentHit, result);
        if (config.tool == Tool::DirectSelect && hovered_
            && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
            DrawContextMenu(path, inputHit, result);
        }
    }

    const Hit hoveredHit = HitTest(path, config, canvasOrigin, mouseScreen);
    active_ = ImGui::IsItemActive() || dragging_ || penActive_ || pencilActive_ || marqueeActive_;
    result.hovered = hovered_;
    result.active = active_;

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    // Keep all editor drawing inside the canvas rect — path geometry can
    // extend well past it under pan/zoom.
    drawList->PushClipRect(canvasOrigin, add(canvasOrigin, canvasSize), true);
    drawList->AddRectFilled(canvasOrigin, add(canvasOrigin, canvasSize),
                            config.style.backgroundColor, 3.0f);
    if (config.showGrid) {
        DrawGrid(drawList, canvasOrigin, canvasSize, config);
    }
    for (int ci = 0; ci < static_cast<int>(path.contours.size()); ++ci) {
        const bool previewLast =
            penActive_ && ci == penContour_ && dragging_ && newAnchorDrag_;
        DrawContour(drawList, path.contours[static_cast<size_t>(ci)], config,
                    canvasOrigin, previewLast);
        DrawContourDirection(drawList, path.contours[static_cast<size_t>(ci)],
                             config, canvasOrigin);
    }
    DrawControls(drawList, path, config, canvasOrigin, hoveredHit);
    DrawMarquee(drawList, config, canvasOrigin);

    if (pencilActive_ && pencilPoints_.size() >= 1) {
        const ImVec2 mouseScreen = ImGui::GetIO().MousePos;
        const ImVec2 mouseLocal  = ScreenToLocal(config, canvasOrigin, mouseScreen);
        std::vector<ImVec2> pts = pencilPoints_;
        if (dragging_)
            pts.push_back(maybeSnapToGrid(config, mouseLocal));
        for (size_t i = 1; i < pts.size(); ++i) {
            const ImVec2 a = LocalToScreen(config, canvasOrigin, pts[i - 1]);
            const ImVec2 b = LocalToScreen(config, canvasOrigin, pts[i]);
            drawList->AddLine(a, b, config.style.previewColor, config.style.pathThickness);
        }
    }

    if (isPenFamilyTool(config.tool) && penInsertHit_.part == HitPart::Segment) {
        const Contour* c = contourAt(path, penInsertHit_.contour);
        if (c) {
            const int seg = penInsertHit_.segment;
            if (seg >= 0 && seg + 1 < static_cast<int>(c->anchors.size())) {
                const Anchor& a0 = c->anchors[static_cast<size_t>(seg)];
                const Anchor& a1 = c->anchors[static_cast<size_t>(seg + 1)];
                const ImVec2 p0 = LocalToScreen(config, canvasOrigin, a0.position);
                const ImVec2 p3 = LocalToScreen(config, canvasOrigin, a1.position);
                ImVec2 insertScreen = p0;
                if (hasCurveBetween(a0, a1)) {
                    const ImVec2 cp1 = LocalToScreen(
                        config, canvasOrigin,
                        add(a0.position, a0.hasHandleOut ? a0.handleOut : ImVec2(0.f, 0.f)));
                    const ImVec2 cp2 = LocalToScreen(
                        config, canvasOrigin,
                        add(a1.position, a1.hasHandleIn ? a1.handleIn : ImVec2(0.f, 0.f)));
                    insertScreen = cubic(p0, cp1, cp2, p3, penInsertHit_.segmentT);
                } else {
                    insertScreen = lerp(p0, p3, penInsertHit_.segmentT);
                }
                drawList->AddLine(
                    ImVec2(insertScreen.x - 5.f, insertScreen.y),
                    ImVec2(insertScreen.x + 5.f, insertScreen.y),
                    config.style.insertTargetColor, 2.f);
                drawList->AddLine(
                    ImVec2(insertScreen.x, insertScreen.y - 5.f),
                    ImVec2(insertScreen.x, insertScreen.y + 5.f),
                    config.style.insertTargetColor, 2.f);
            }
        }
    }
    drawList->AddRect(canvasOrigin, add(canvasOrigin, canvasSize),
                      IM_COL32(255, 255, 255, hovered_ ? 85 : 35), 3.0f);
    drawList->PopClipRect();

    wantsMouseCapture_ = hovered_ || dragging_ || penActive_ || pencilActive_
        || marqueePending_ || marqueeActive_;
    wantsKeyboardCapture_ = penActive_ || selectedAnchor_ >= 0 || dragging_
        || !multiSelected_.empty();
    result.wantsMouseCapture = wantsMouseCapture_;
    result.wantsKeyboardCapture = wantsKeyboardCapture_;

    return result;
}

Editor::Hit Editor::HitTest(const Path& path, const Config& config,
                            const ImVec2& canvasOrigin,
                            const ImVec2& mouseScreen) const {
    Hit best;
    best.distance = config.style.hitRadius;

    for (int ci = 0; ci < static_cast<int>(path.contours.size()); ++ci) {
        const Contour& contour = path.contours[static_cast<size_t>(ci)];
        for (int i = 0; i < static_cast<int>(contour.anchors.size()); ++i) {
            const Anchor& anchor = contour.anchors[static_cast<size_t>(i)];
            const ImVec2 anchorScreen = LocalToScreen(config, canvasOrigin, anchor.position);
            const float anchorDistance = length(sub(mouseScreen, anchorScreen));
            if (anchorDistance <= best.distance) {
                best.contour = ci;
                best.anchor = i;
                best.part = HitPart::Anchor;
                best.distance = anchorDistance;
            }

            if (anchor.hasHandleIn) {
                const ImVec2 handleScreen = LocalToScreen(config, canvasOrigin,
                                                          add(anchor.position, anchor.handleIn));
                const float handleDistance = length(sub(mouseScreen, handleScreen));
                if (handleDistance <= best.distance) {
                    best.contour = ci;
                    best.anchor = i;
                    best.part = HitPart::HandleIn;
                    best.distance = handleDistance;
                }
            }

            if (anchor.hasHandleOut) {
                const ImVec2 handleScreen = LocalToScreen(config, canvasOrigin,
                                                          add(anchor.position, anchor.handleOut));
                const float handleDistance = length(sub(mouseScreen, handleScreen));
                if (handleDistance <= best.distance) {
                    best.contour = ci;
                    best.anchor = i;
                    best.part = HitPart::HandleOut;
                    best.distance = handleDistance;
                }
            }
        }
    }

    return best;
}

Editor::Hit Editor::HitTestSegments(const Contour& contour, const Config& config,
                                    const ImVec2& canvasOrigin,
                                    const ImVec2& mouseScreen,
                                    const Hit& anchorHit, int contourIdx) const {
    Hit best;
    best.contour = contourIdx;
    if (contour.anchors.size() < 2)
        return best;

    const float threshold = config.style.hitRadius;
    const float thresholdSq = threshold * threshold;
    if (anchorHit.part == HitPart::Anchor && anchorHit.distance <= threshold
        && anchorHit.contour == contourIdx)
        return best;

    const ImVec2 mouseLocal = ScreenToLocal(config, canvasOrigin, mouseScreen);
    float bestDistSq = thresholdSq;

    const int lastOpen = contour.closed
        ? static_cast<int>(contour.anchors.size())
        : static_cast<int>(contour.anchors.size()) - 1;
    for (int i = 0; i < lastOpen; ++i) {
        const int j = (i + 1) % static_cast<int>(contour.anchors.size());
        const Anchor& a0 = contour.anchors[static_cast<size_t>(i)];
        const Anchor& a1 = contour.anchors[static_cast<size_t>(j)];

        const ImVec2 p0 = a0.position;
        const ImVec2 p3 = a1.position;
        float t = 0.5f;
        float distSq = 0.f;
        if (hasCurveBetween(a0, a1)) {
            const ImVec2 p1 = add(p0, a0.hasHandleOut ? a0.handleOut : ImVec2(0.f, 0.f));
            const ImVec2 p2 = add(p3, a1.hasHandleIn ? a1.handleIn : ImVec2(0.f, 0.f));
            distSq = distSqPointCubic(mouseLocal, p0, p1, p2, p3, t);
        } else {
            distSq = distSqPointSegment(mouseLocal, p0, p3);
            const ImVec2 ab = sub(p3, p0);
            const float lenSq = lengthSq(ab);
            t = lenSq > 1e-6f
                ? std::clamp(((mouseLocal.x - p0.x) * ab.x + (mouseLocal.y - p0.y) * ab.y) / lenSq,
                             0.0f, 1.0f)
                : 0.0f;
        }

        if (distSq <= thresholdSq && distSq < bestDistSq) {
            bestDistSq = distSq;
            best.anchor = i;
            best.segment = i;
            best.segmentT = t;
            best.part = HitPart::Segment;
            best.distance = std::sqrt(distSq);
        }
    }

    return best;
}

void Editor::InsertAnchorOnSegment(Contour& contour, const Hit& segmentHit) const {
    const int i = segmentHit.segment;
    if (i < 0 || i + 1 >= static_cast<int>(contour.anchors.size()))
        return;

    Anchor& a0 = contour.anchors[static_cast<size_t>(i)];
    Anchor& a1 = contour.anchors[static_cast<size_t>(i + 1)];
    const float t = segmentHit.segmentT;

    if (!hasCurveBetween(a0, a1)) {
        Anchor mid;
        mid.position = lerp(a0.position, a1.position, t);
        mid.handleMode = HandleMode::Corner;
        contour.anchors.insert(contour.anchors.begin() + i + 1, mid);
        return;
    }

    const ImVec2 p0 = a0.position;
    const ImVec2 p1 = add(p0, a0.hasHandleOut ? a0.handleOut : ImVec2(0.f, 0.f));
    const ImVec2 p3 = a1.position;
    const ImVec2 p2 = add(p3, a1.hasHandleIn ? a1.handleIn : ImVec2(0.f, 0.f));

    ImVec2 leftOut, mid, midIn, midOut, rightIn;
    splitCubicAt(p0, p1, p2, p3, t, leftOut, mid, midIn, midOut, rightIn);

    a0.handleOut = leftOut;
    a0.hasHandleOut = lengthSq(leftOut) > 1e-4f;

    Anchor inserted;
    inserted.position = mid;
    inserted.handleIn = midIn;
    inserted.handleOut = midOut;
    inserted.hasHandleIn = lengthSq(midIn) > 1e-4f;
    inserted.hasHandleOut = lengthSq(midOut) > 1e-4f;
    inserted.handleMode = (inserted.hasHandleIn && inserted.hasHandleOut)
        ? HandleMode::Mirrored
        : HandleMode::Corner;

    a1.handleIn = rightIn;
    a1.hasHandleIn = lengthSq(rightIn) > 1e-4f;

    contour.anchors.insert(contour.anchors.begin() + i + 1, inserted);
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

void Editor::DrawContour(ImDrawList* drawList, const Contour& contour, const Config& config,
                         const ImVec2& canvasOrigin, bool previewLastSegment) const {
    if (contour.anchors.empty()) return;

    for (int i = 1; i < static_cast<int>(contour.anchors.size()); ++i) {
        const bool activeClickDragSegment =
            previewLastSegment && i == static_cast<int>(contour.anchors.size()) - 1;
        drawSegment(drawList, config, canvasOrigin, contour.anchors[static_cast<size_t>(i - 1)],
                    contour.anchors[static_cast<size_t>(i)],
                    activeClickDragSegment ? config.style.previewColor : config.style.pathColor,
                    config.style.pathThickness);
    }

    if (contour.closed && contour.anchors.size() > 2) {
        drawSegment(drawList, config, canvasOrigin, contour.anchors.back(),
                    contour.anchors.front(), config.style.pathColor,
                    config.style.pathThickness);
    }
}

void Editor::DrawContourDirection(ImDrawList* drawList, const Contour& contour,
                                  const Config& config, const ImVec2& canvasOrigin) const {
    if (contour.anchors.size() < 2) return;
    const int startIdx = clampStartAnchor(contour);
    const int n = static_cast<int>(contour.anchors.size());
    int nextIdx = contour.closed ? (startIdx + 1) % n : startIdx + 1;
    if (nextIdx < 0 || nextIdx >= n) return;

    const ImVec2 startScr = LocalToScreen(config, canvasOrigin,
                                          contour.anchors[static_cast<size_t>(startIdx)].position);
    const ImVec2 nextScr = LocalToScreen(config, canvasOrigin,
                                         contour.anchors[static_cast<size_t>(nextIdx)].position);
    ImVec2 dir = sub(nextScr, startScr);
    const float len = length(dir);
    if (len < 4.f) return;
    dir = mul(dir, 1.f / len);
    const float arrowLen = 14.f;
    const ImVec2 tip = add(startScr, mul(dir, arrowLen));
    const ImVec2 perp(-dir.y, dir.x);
    const ImVec2 wingA = add(tip, add(mul(dir, -6.f), mul(perp, 4.f)));
    const ImVec2 wingB = add(tip, add(mul(dir, -6.f), mul(perp, -4.f)));
    drawList->AddTriangleFilled(tip, wingA, wingB, config.style.contourDirColor);
}

void Editor::DrawControls(ImDrawList* drawList, const Path& path, const Config& config,
                          const ImVec2& canvasOrigin, const Hit& hoveredHit) const {
    for (int ci = 0; ci < static_cast<int>(path.contours.size()); ++ci) {
        const Contour& contour = path.contours[static_cast<size_t>(ci)];
        const int startIdx = clampStartAnchor(contour);
        for (int i = 0; i < static_cast<int>(contour.anchors.size()); ++i) {
            const Anchor& anchor = contour.anchors[static_cast<size_t>(i)];
            const bool selected = ci == selectedContour_ && i == selectedAnchor_;
            const bool multiSel = isMultiSelected(ci, i);
            const bool closeTarget = isPenFamilyTool(config.tool) && penActive_ && ci == penContour_
                && i == 0 && hoveredHit.contour == ci && hoveredHit.anchor == 0
                && hoveredHit.part == HitPart::Anchor
                && contour.anchors.size() >= 3 && !contour.closed;
            const bool deleteTarget = isPenFamilyTool(config.tool) && !penActive_
                && penDeleteHoverContour_ == ci && penDeleteHoverAnchor_ == i;
            const bool isStartPoint = i == startIdx && contour.anchors.size() >= 2;
            const ImVec2 anchorScreen = LocalToScreen(config, canvasOrigin, anchor.position);

            if (anchor.hasHandleIn) {
                const ImVec2 handle = LocalToScreen(config, canvasOrigin,
                                                    add(anchor.position, anchor.handleIn));
                drawList->AddLine(anchorScreen, handle, config.style.handleLineColor,
                                  config.style.handleLineThickness);
                drawMarker(drawList, handle, config.style.handleRadius,
                           config.style.handleShape,
                           selected && selectedPart_ == HitPart::HandleIn
                               ? config.style.anchorSelectedColor
                               : config.style.handleColor);
            }

            if (anchor.hasHandleOut) {
                const ImVec2 handle = LocalToScreen(config, canvasOrigin,
                                                    add(anchor.position, anchor.handleOut));
                drawList->AddLine(anchorScreen, handle, config.style.handleLineColor,
                                  config.style.handleLineThickness);
                drawMarker(drawList, handle, config.style.handleRadius,
                           config.style.handleShape,
                           selected && selectedPart_ == HitPart::HandleOut
                               ? config.style.anchorSelectedColor
                               : config.style.handleColor);
            }

            ImU32 anchorColor = config.style.anchorColor;
            if ((selected && selectedPart_ == HitPart::Anchor) || multiSel) {
                anchorColor = config.style.anchorSelectedColor;
            } else if (closeTarget) {
                anchorColor = config.style.closeTargetColor;
            } else if (deleteTarget) {
                anchorColor = config.style.deleteTargetColor;
            }

            const MarkerShape shape = anchorShapeFor(config.style, anchor);
            drawMarker(drawList, anchorScreen, config.style.anchorRadius + 1.5f,
                       shape, IM_COL32(0, 0, 0, 180));
            drawMarker(drawList, anchorScreen, config.style.anchorRadius,
                       shape, anchorColor);

            if (isStartPoint) {
                drawList->AddCircle(anchorScreen, config.style.anchorRadius + 5.f,
                                    config.style.contourStartColor, 0, 2.f);
            }
        }
    }
}

void Editor::DrawContextMenu(Path& path, const Hit& hoveredHit, Result& result) {
    ImGui::OpenPopup("##vec_contour_ctx");
    if (!ImGui::BeginPopup("##vec_contour_ctx")) return;

    bool changed = false;
    if (ImGui::MenuItem("New Contour")) {
        StartNewContour(path);
        changed = true;
    }

    if (hoveredHit.contour >= 0) {
        const int ci = hoveredHit.contour;
        if (ImGui::MenuItem("Reverse Contour")) {
            if (Contour* c = contourAt(path, ci)) {
                reverseContour(*c);
                changed = true;
            }
        }
        if (hoveredHit.part == HitPart::Anchor && hoveredHit.anchor >= 0) {
            if (ImGui::MenuItem("Set Start Point")) {
                if (Contour* c = contourAt(path, ci)) {
                    setContourStartPoint(*c, hoveredHit.anchor);
                    changed = true;
                }
            }
            if (ImGui::MenuItem("Break Contour")) {
                breakContourAt(path, ci, hoveredHit.anchor);
                pruneEmptyContours(path);
                changed = true;
            }
        }
    }
    ImGui::EndPopup();
    result.changed = result.changed || changed;
}

bool Editor::HandleKeyboard(Path& path, const Config& config, Result& result) {
    if (!config.allowKeyboardShortcuts) {
        return false;
    }
    if (!hovered_ && !penActive_ && !dragging_) {
        return false;
    }

    bool changed = false;
    Contour* penContour = contourAt(path, penContour_);
    if (ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        escapeHandledThisFrame_ = true;
        postCloseHandleDrag_ = false;
        postCloseSkipRelease_ = false;
        if (pencilActive_) {
            if (pencilContour_ >= 0
                && pencilContour_ < static_cast<int>(path.contours.size())) {
                path.contours.erase(path.contours.begin() + pencilContour_);
                pruneEmptyContours(path);
            }
            pencilActive_ = false;
            pencilContour_ = -1;
            pencilPoints_.clear();
            dragging_ = false;
            result.canceled = true;
            changed = true;
        } else if (penActive_ && penContour) {
            if (penContour->anchors.size() <= 1) {
                path.contours.erase(path.contours.begin() + penContour_);
                pruneEmptyContours(path);
            }
            FinishPenContour();
            result.canceled = true;
            changed = true;
        } else {
            ClearSelection();
        }
    } else if (ImGui::IsKeyPressed(ImGuiKey_Enter)) {
        if (penActive_ && penContour && penContour->anchors.size() >= 2) {
            postCloseHandleDrag_ = false;
            postCloseSkipRelease_ = false;
            FinishPenContour();
            result.committed = true;
            changed = true;
        }
    } else if (ImGui::IsKeyPressed(ImGuiKey_N)) {
        StartNewContour(path);
        changed = true;
    } else if (ImGui::IsKeyPressed(ImGuiKey_Backspace) ||
               ImGui::IsKeyPressed(ImGuiKey_Delete)) {
        if (penActive_ && penContour && !penContour->anchors.empty()) {
            penContour->anchors.pop_back();
            selectedContour_ = penContour_;
            selectedAnchor_ = penContour->anchors.empty()
                ? -1
                : static_cast<int>(penContour->anchors.size()) - 1;
            selectedPart_ = selectedAnchor_ >= 0 ? HitPart::Anchor : HitPart::None;
            if (penContour->anchors.empty()) {
                path.contours.erase(path.contours.begin() + penContour_);
                pruneEmptyContours(path);
                FinishPenContour();
            }
            changed = true;
        } else if (multiSelected_.size() > 1) {
            deleteMultiSelectedAnchors(path);
            changed = true;
        } else if (selectedContour_ >= 0 && selectedAnchor_ >= 0) {
            if (Contour* c = contourAt(path, selectedContour_)) {
                if (selectedAnchor_ < static_cast<int>(c->anchors.size())) {
                    c->anchors.erase(c->anchors.begin() + selectedAnchor_);
                    if (c->startAnchor >= static_cast<int>(c->anchors.size()))
                        c->startAnchor = 0;
                    if (c->anchors.empty()) {
                        path.contours.erase(path.contours.begin() + selectedContour_);
                        pruneEmptyContours(path);
                        ClearSelection();
                    } else {
                        selectedAnchor_ = std::min(selectedAnchor_,
                                                   static_cast<int>(c->anchors.size()) - 1);
                        selectedPart_ = selectedAnchor_ >= 0 ? HitPart::Anchor : HitPart::None;
                    }
                    changed = true;
                }
            }
        }
    }

    result.changed = result.changed || changed;
    return changed;
}

bool Editor::HandleMouse(Path& path, const Config& config, const ImVec2& canvasOrigin,
                         const Hit& hoveredHit, const Hit& segmentHit, Result& result) {
    bool changed = false;
    const ImGuiIO& io = ImGui::GetIO();
    const ImVec2 mouseLocal = ScreenToLocal(config, canvasOrigin, io.MousePos);

    if (hovered_ && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
        if (config.tool == Tool::DirectSelect
            && hoveredHit.part == HitPart::Anchor
            && hoveredHit.contour >= 0 && hoveredHit.anchor >= 0) {
            if (Contour* c = contourAt(path, hoveredHit.contour)) {
                cycleAnchorHandleMode(*c, hoveredHit.anchor);
                selectedContour_ = hoveredHit.contour;
                selectedAnchor_ = hoveredHit.anchor;
                selectedPart_ = HitPart::Anchor;
                dragging_ = false;
                newAnchorDrag_ = false;
                changed = true;
            }
        }
    } else if (hovered_ && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        if (config.tool == Tool::Pencil) {
            path.appendContour();
            pencilContour_ = static_cast<int>(path.contours.size()) - 1;
            pencilActive_ = true;
            pencilPoints_.clear();
            pencilPoints_.push_back(maybeSnapToGrid(config, mouseLocal));
            dragging_ = true;
            changed = true;
        } else if (isPenFamilyTool(config.tool)) {
            const bool allowPenInsert = config.tool == Tool::Pen || config.tool == Tool::PenAdd;
            const bool allowPenDelete = config.tool == Tool::Pen || config.tool == Tool::PenRemove;
            const bool allowPenDraw   = config.tool == Tool::Pen;
            Contour* penC = contourAt(path, penContour_);
            const int lastIdx = penC ? static_cast<int>(penC->anchors.size()) - 1 : -1;
            if (penActive_ && postCloseHandleDrag_ && penC && lastIdx >= 0) {
                selectedContour_ = penContour_;
                selectedAnchor_ = lastIdx;
                selectedPart_ = HitPart::Anchor;
                dragging_ = true;
                newAnchorDrag_ = true;
                dragStartLocal_ = penC->anchors[static_cast<size_t>(lastIdx)].position;
                changed = true;
            } else if (allowPenDraw && penActive_ && penC
                && hoveredHit.contour == penContour_
                && hoveredHit.anchor == 0 && hoveredHit.part == HitPart::Anchor
                && penC->anchors.size() >= 3 && !penC->closed) {
                beginPostCloseHandleDrag(*penC, penContour_, result);
                changed = true;
            } else if (allowPenDraw && penActive_ && penC && hoveredHit.contour == penContour_
                       && hoveredHit.anchor == lastIdx
                       && hoveredHit.part == HitPart::Anchor && lastIdx > 0) {
                Anchor& anchor = penC->anchors.back();
                if (anchor.hasHandleOut || anchor.hasHandleIn) {
                    anchor.hasHandleOut = false;
                    anchor.hasHandleIn = false;
                    anchor.handleMode = HandleMode::Corner;
                    changed = true;
                }
            } else if (allowPenDelete && !penActive_ && hoveredHit.part == HitPart::Anchor
                       && hoveredHit.contour >= 0 && hoveredHit.anchor >= 0) {
                Contour& c = path.contours[static_cast<size_t>(hoveredHit.contour)];
                const int last = static_cast<int>(c.anchors.size()) - 1;
                const bool isLastOpenEnd =
                    !c.closed && hoveredHit.anchor == last && last > 0;
                const bool isFirstOpenEnd =
                    !c.closed && hoveredHit.anchor == 0 && c.anchors.size() >= 3;
                if (allowPenDraw && isLastOpenEnd) {
                    selectedContour_ = hoveredHit.contour;
                    selectedAnchor_ = last;
                    selectedPart_ = HitPart::Anchor;
                    penContour_ = hoveredHit.contour;
                    penActive_ = true;
                    changed = true;
                } else if (allowPenDraw && isFirstOpenEnd) {
                    beginPostCloseHandleDrag(c, hoveredHit.contour, result);
                    changed = true;
                } else if (c.anchors.size() <= 1) {
                    path.contours.erase(path.contours.begin() + hoveredHit.contour);
                    pruneEmptyContours(path);
                    ClearSelection();
                    changed = true;
                } else {
                    c.anchors.erase(c.anchors.begin() + hoveredHit.anchor);
                    selectedContour_ = hoveredHit.contour;
                    selectedAnchor_ = std::min(hoveredHit.anchor,
                                               static_cast<int>(c.anchors.size()) - 1);
                    selectedPart_ = selectedAnchor_ >= 0 ? HitPart::Anchor : HitPart::None;
                    changed = true;
                }
            } else if (allowPenInsert && !penActive_ && segmentHit.part == HitPart::Segment
                       && segmentHit.contour >= 0) {
                if (Contour* c = contourAt(path, segmentHit.contour)) {
                    InsertAnchorOnSegment(*c, segmentHit);
                    changed = true;
                }
            } else if (allowPenDraw) {
                if (!penActive_) {
                    path.appendContour();
                    penContour_ = static_cast<int>(path.contours.size()) - 1;
                    penC = contourAt(path, penContour_);
                }
                if (penC) {
                    Anchor anchor;
                    anchor.position = maybeSnapToGrid(config, mouseLocal);
                    penC->anchors.push_back(anchor);
                    selectedContour_ = penContour_;
                    selectedAnchor_ = static_cast<int>(penC->anchors.size()) - 1;
                    selectedPart_ = HitPart::Anchor;
                    penActive_ = true;
                    dragging_ = true;
                    newAnchorDrag_ = true;
                    dragStartLocal_ = anchor.position;
                    changed = true;
                }
            }
        } else if (config.tool == Tool::DirectSelect
                   && hoveredHit.part == HitPart::None && !io.KeyAlt) {
            // Press on empty canvas: clear (unless shift) and arm the marquee.
            // Alt is reserved for host pan gestures (Alt+LMB).
            marqueePending_ = true;
            marqueeActive_ = false;
            marqueeStartLocal_ = mouseLocal;
            marqueeEndLocal_ = mouseLocal;
            selectedContour_ = -1;
            selectedAnchor_ = -1;
            selectedPart_ = HitPart::None;
            if (!io.KeyShift)
                multiSelected_.clear();
            dragging_ = false;
            newAnchorDrag_ = false;
        } else if (config.tool == Tool::DirectSelect) {
            // Select-then-move: first click only selects; a later press on an
            // already-selected anchor/handle can start a drag. Shift-click only
            // toggles multi-selection (never drags).
            const bool hitAnchorSelected =
                hoveredHit.part == HitPart::Anchor
                && (isMultiSelected(hoveredHit.contour, hoveredHit.anchor)
                    || (selectedContour_ == hoveredHit.contour
                        && selectedAnchor_ == hoveredHit.anchor));
            const bool hitHandleOnSelectedAnchor =
                (hoveredHit.part == HitPart::HandleIn
                 || hoveredHit.part == HitPart::HandleOut)
                && selectedContour_ == hoveredHit.contour
                && selectedAnchor_ == hoveredHit.anchor;
            const bool canDrag = !io.KeyShift
                                 && (hitAnchorSelected || hitHandleOnSelectedAnchor);

            if (hoveredHit.part == HitPart::Anchor) {
                if (io.KeyShift) {
                    if (isMultiSelected(hoveredHit.contour, hoveredHit.anchor))
                        removeFromMultiSelection(hoveredHit.contour, hoveredHit.anchor);
                    else
                        multiSelected_.emplace_back(hoveredHit.contour, hoveredHit.anchor);
                } else if (!isMultiSelected(hoveredHit.contour, hoveredHit.anchor)) {
                    multiSelected_.clear();
                }
            } else if (!io.KeyShift) {
                multiSelected_.clear();
            }
            selectedContour_ = hoveredHit.contour;
            selectedAnchor_ = hoveredHit.anchor;
            selectedPart_ = hoveredHit.part;
            newAnchorDrag_ = false;
            dragging_ = canDrag;
            if (canDrag) {
                dragMouseStartLocal_ = mouseLocal;
                if (selectedContour_ >= 0 && selectedAnchor_ >= 0) {
                    if (const Contour* c = contourAt(path, selectedContour_)) {
                        if (selectedAnchor_ < static_cast<int>(c->anchors.size())) {
                            const Anchor& a = c->anchors[static_cast<size_t>(selectedAnchor_)];
                            dragStartLocal_ = a.position;
                            if (selectedPart_ == HitPart::HandleIn)
                                dragHandleStartLocal_ = a.handleIn;
                            else if (selectedPart_ == HitPart::HandleOut)
                                dragHandleStartLocal_ = a.handleOut;
                            else
                                dragHandleStartLocal_ = ImVec2(0.0f, 0.0f);
                        }
                    }
                }
            }
        }
    }

    // Marquee gesture (Direct Select tool, started on empty canvas).
    if (marqueePending_ && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        marqueeEndLocal_ = mouseLocal;
        if (!marqueeActive_) {
            const ImVec2 dragPx = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 0.0f);
            if (dragPx.x * dragPx.x + dragPx.y * dragPx.y >= 9.0f)
                marqueeActive_ = true;
        }
    }
    if (marqueePending_ && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
        if (marqueeActive_)
            applyMarqueeSelection(path, io.KeyShift);
        marqueePending_ = false;
        marqueeActive_ = false;
    }

    if (pencilActive_ && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.0f)) {
        const ImVec2 p = maybeSnapToGrid(config, mouseLocal);
        if (pencilPoints_.empty()
            || lengthSq(sub(p, pencilPoints_.back())) >= 4.0f) {
            pencilPoints_.push_back(p);
            changed = true;
        }
    }

    if (pencilActive_ && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
        commitPencilStroke(path, result);
        dragging_ = false;
        changed = true;
    }

    // Pen pull-out-handles uses a 0px lock so motion starts immediately; Direct
    // Select uses ImGui's default drag threshold so a plain click can select
    // without nudging the point.
    const float dragLockPx = newAnchorDrag_ ? 0.0f : -1.0f;
    if (!pencilActive_ && dragging_ && ImGui::IsMouseDragging(ImGuiMouseButton_Left, dragLockPx)
        && selectedContour_ >= 0 && selectedAnchor_ >= 0) {
        if (Contour* c = contourAt(path, selectedContour_)) {
            if (selectedAnchor_ < static_cast<int>(c->anchors.size())) {
                const bool shift = config.constrainWithShift && io.KeyShift;
                Anchor& anchor = c->anchors[static_cast<size_t>(selectedAnchor_)];
                if (selectedPart_ == HitPart::Anchor) {
                    if (newAnchorDrag_) {
                        if (ImGui::IsKeyDown(ImGuiKey_Space)) {
                            anchor.position = maybeSnapToGrid(config, mouseLocal);
                            anchor.hasHandleOut = false;
                            anchor.hasHandleIn = false;
                            anchor.handleMode = HandleMode::Corner;
                            dragStartLocal_ = anchor.position;
                            changed = true;
                        } else {
                            ImVec2 delta = sub(mouseLocal, dragStartLocal_);
                            delta = applyShiftConstraint(delta, shift, true);
                            if (lengthSq(delta) > 9.0f) {
                                if (io.KeyAlt) {
                                    anchor.handleOut = delta;
                                    anchor.hasHandleOut = true;
                                    anchor.handleMode = HandleMode::Corner;
                                } else {
                                    anchor.handleOut = delta;
                                    anchor.handleIn = mul(delta, -1.0f);
                                    anchor.hasHandleOut = true;
                                    anchor.hasHandleIn = true;
                                    anchor.handleMode = HandleMode::Mirrored;
                                }
                                changed = true;
                            }
                        }
                    } else {
                        ImVec2 delta = sub(mouseLocal, dragMouseStartLocal_);
                        if (shift)
                            delta = constrainAxisLock(delta);
                        const ImVec2 pos = add(dragStartLocal_, delta);
                        const ImVec2 prevPos = anchor.position;
                        anchor.position = maybeSnapToGrid(config, pos);
                        // Move every marquee-selected anchor by the primary
                        // anchor's effective delta (keeps snap consistent).
                        if (multiSelected_.size() > 1
                            && isMultiSelected(selectedContour_, selectedAnchor_)) {
                            const ImVec2 d = sub(anchor.position, prevPos);
                            if (d.x != 0.f || d.y != 0.f) {
                                for (const auto& sel : multiSelected_) {
                                    if (sel.first == selectedContour_
                                        && sel.second == selectedAnchor_)
                                        continue;
                                    Contour* mc = contourAt(path, sel.first);
                                    if (!mc || sel.second < 0
                                        || sel.second >= static_cast<int>(mc->anchors.size()))
                                        continue;
                                    Anchor& ma = mc->anchors[static_cast<size_t>(sel.second)];
                                    ma.position = add(ma.position, d);
                                }
                            }
                        }
                        changed = true;
                    }
                } else if (selectedPart_ == HitPart::HandleIn) {
                    ImVec2 handle = add(dragHandleStartLocal_,
                                        sub(mouseLocal, dragMouseStartLocal_));
                    handle = applyShiftConstraint(handle, shift, true);
                    anchor.handleIn = handle;
                    anchor.hasHandleIn = true;
                    if (io.KeyAlt || anchor.handleMode != HandleMode::Mirrored) {
                        anchor.handleMode = HandleMode::Free;
                    } else {
                        anchor.handleOut = mul(anchor.handleIn, -1.0f);
                        anchor.hasHandleOut = true;
                    }
                    changed = true;
                } else if (selectedPart_ == HitPart::HandleOut) {
                    ImVec2 handle = add(dragHandleStartLocal_,
                                        sub(mouseLocal, dragMouseStartLocal_));
                    handle = applyShiftConstraint(handle, shift, true);
                    anchor.handleOut = handle;
                    anchor.hasHandleOut = true;
                    if (io.KeyAlt || anchor.handleMode != HandleMode::Mirrored) {
                        anchor.handleMode = HandleMode::Free;
                    } else {
                        anchor.handleIn = mul(anchor.handleOut, -1.0f);
                        anchor.hasHandleIn = true;
                    }
                    changed = true;
                }
            }
        }
    }

    if (dragging_ && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
        if (postCloseSkipRelease_) {
            postCloseSkipRelease_ = false;
            dragging_ = false;
            newAnchorDrag_ = false;
        } else if (postCloseHandleDrag_) {
            postCloseHandleDrag_ = false;
            FinishPenContour();
            result.committed = true;
            dragging_ = false;
            newAnchorDrag_ = false;
        } else {
            dragging_ = false;
            newAnchorDrag_ = false;
        }
    }

    result.changed = result.changed || changed;
    return changed;
}

// ----------------------------------------------------------------------------
// openFrameworks integration (ofPath <-> Path)
// ----------------------------------------------------------------------------

#if defined(IM_VECTOR_EDITOR_OFPATH)

float distSqPointSegment(glm::vec2 p, glm::vec2 a, glm::vec2 b) {
    glm::vec2 ab = b - a;
    float len2 = glm::dot(ab, ab);
    float t = len2 > 0.f ? std::clamp(glm::dot(p - a, ab) / len2, 0.f, 1.f) : 0.f;
    glm::vec2 c = a + ab * t;
    glm::vec2 d = p - c;
    return glm::dot(d, d);
}

glm::vec2 cubicPoint(const glm::vec2& p0, const glm::vec2& p1,
                     const glm::vec2& p2, const glm::vec2& p3, float t) {
    const float u = 1.f - t;
    const float uu = u * u;
    const float tt = t * t;
    return uu * u * p0 + 3.f * uu * t * p1 + 3.f * u * tt * p2 + tt * t * p3;
}

static void ofPathBounds(const ofPath& path, float& minX, float& minY, float& maxX, float& maxY) {
    minX = minY = std::numeric_limits<float>::max();
    maxX = maxY = std::numeric_limits<float>::lowest();
    auto consider = [&](float x, float y) {
        minX = std::min(minX, x); minY = std::min(minY, y);
        maxX = std::max(maxX, x); maxY = std::max(maxY, y);
    };
    for (const auto& cmd : path.getCommands()) {
        consider(cmd.to.x, cmd.to.y);
        if (cmd.type == ofPath::Command::bezierTo) {
            consider(cmd.cp1.x, cmd.cp1.y);
            consider(cmd.cp2.x, cmd.cp2.y);
        } else if (cmd.type == ofPath::Command::quadBezierTo) {
            consider(cmd.cp2.x, cmd.cp2.y);
        }
    }
}

float distSqToPath(const ofPath& path, float x, float y) {
    glm::vec2 prev {0.f, 0.f};
    glm::vec2 subpathStart {0.f, 0.f};
    bool hasPrev = false;
    float best = std::numeric_limits<float>::max();
    const glm::vec2 pt {x, y};

    auto considerSegment = [&](const glm::vec2& a, const glm::vec2& b) {
        best = std::min(best, distSqPointSegment(pt, a, b));
    };

    for (const auto& cmd : path.getCommands()) {
        if (cmd.type == ofPath::Command::moveTo) {
            prev = {cmd.to.x, cmd.to.y};
            subpathStart = prev;
            hasPrev = true;
        } else if (cmd.type == ofPath::Command::lineTo && hasPrev) {
            glm::vec2 p {cmd.to.x, cmd.to.y};
            considerSegment(prev, p);
            prev = p;
        } else if (cmd.type == ofPath::Command::bezierTo && hasPrev) {
            const glm::vec2 p0 = prev;
            const glm::vec2 p1 {cmd.cp1.x, cmd.cp1.y};
            const glm::vec2 p2 {cmd.cp2.x, cmd.cp2.y};
            const glm::vec2 p3 {cmd.to.x, cmd.to.y};
            for (int i = 0; i < 32; ++i) {
                const float t0 = static_cast<float>(i) / 32.f;
                const float t1 = static_cast<float>(i + 1) / 32.f;
                best = std::min(best, distSqPointSegment(pt,
                    cubicPoint(p0, p1, p2, p3, t0),
                    cubicPoint(p0, p1, p2, p3, t1)));
            }
            prev = p3;
        } else if (cmd.type == ofPath::Command::close && hasPrev) {
            considerSegment(prev, subpathStart);
            prev = subpathStart;
        }
    }
    return best;
}

bool pathContainsPoint(const ofPath& path, float x, float y) {
    // Even-odd over tessellated outlines so holes punch through correctly.
    // getOutline() forces tessellation; empty/open hairlines return false.
    const auto& outlines = path.getOutline();
    int insideCount = 0;
    for (const auto& pl : outlines) {
        if (pl.size() < 3) continue;
        if (pl.inside(x, y)) ++insideCount;
    }
    return (insideCount % 2) == 1;
}

bool pathIntersectsRect(const ofPath& path, float rx0, float ry0, float rx1, float ry1) {
    float minX, minY, maxX, maxY;
    ofPathBounds(path, minX, minY, maxX, maxY);
    const float bx0 = std::min(rx0, rx1), bx1 = std::max(rx0, rx1);
    const float by0 = std::min(ry0, ry1), by1 = std::max(ry0, ry1);
    return !(maxX < bx0 || minX > bx1 || maxY < by0 || minY > by1);
}

namespace {

void appendAnchorFromLine(Contour& contour, float x, float y) {
    Anchor a;
    a.position = ImVec2(x, y);
    contour.anchors.push_back(a);
}

void appendAnchorFromBezier(Contour& contour,
                            float cp1x, float cp1y, float cp2x, float cp2y,
                            float x, float y) {
    if (!contour.anchors.empty()) {
        auto& prev = contour.anchors.back();
        prev.handleOut = ImVec2(cp1x - prev.position.x, cp1y - prev.position.y);
        prev.hasHandleOut = true;
    }
    Anchor a;
    a.position = ImVec2(x, y);
    a.handleIn = ImVec2(cp2x - x, cp2y - y);
    a.hasHandleIn = true;
    contour.anchors.push_back(a);
}

/// Append an elliptical arc (degrees, ofPath semantics) as cubic segments.
void appendArcAsCubics(Contour& contour, glm::vec2 center, float rx, float ry,
                       float angleBeginDeg, float angleEndDeg, bool negative) {
    float a0 = glm::radians(angleBeginDeg);
    float a1 = glm::radians(angleEndDeg);
    if (!negative) {
        while (a1 < a0) a1 += glm::two_pi<float>();
    } else {
        while (a1 > a0) a1 -= glm::two_pi<float>();
    }

    auto pointAt = [&](float a) {
        return center + glm::vec2(rx * std::cos(a), ry * std::sin(a));
    };
    auto tangentAt = [&](float a) {
        return glm::vec2(-rx * std::sin(a), ry * std::cos(a));
    };

    const glm::vec2 start = pointAt(a0);
    if (contour.anchors.empty()) {
        appendAnchorFromLine(contour, start.x, start.y);
    } else {
        const auto& last = contour.anchors.back().position;
        if (std::abs(last.x - start.x) > 1e-4f || std::abs(last.y - start.y) > 1e-4f)
            appendAnchorFromLine(contour, start.x, start.y);
    }

    const float sweep = a1 - a0;
    const int segments = std::max(1, (int)std::ceil(std::abs(sweep) / glm::half_pi<float>()));
    const float step = sweep / segments;

    for (int i = 0; i < segments; ++i) {
        const float s0 = a0 + step * i;
        const float s1 = s0 + step;
        // Standard arc-to-cubic: control points along the tangents, scaled by
        // k = 4/3 * tan(delta / 4).
        const float k = (4.f / 3.f) * std::tan(step / 4.f);
        const glm::vec2 p0 = pointAt(s0);
        const glm::vec2 p3 = pointAt(s1);
        const glm::vec2 c1 = p0 + k * tangentAt(s0);
        const glm::vec2 c2 = p3 - k * tangentAt(s1);
        appendAnchorFromBezier(contour, c1.x, c1.y, c2.x, c2.y, p3.x, p3.y);
    }
}

/// Closed ofPath contours often keep a wrap-around duplicate of the start as
/// the last vertex (ellipse / SVG / close-after-bezierTo). The editor model
/// wants unique anchors + a closed flag — fold the duplicate into the start
/// so DrawControls shows one marker, not two stacked triangles.
void foldClosedWrapDup(Contour& c) {
    if (!c.closed || c.anchors.size() < 2) return;
    const Anchor& last = c.anchors.back();
    Anchor& first = c.anchors.front();
    const float dx = last.position.x - first.position.x;
    const float dy = last.position.y - first.position.y;
    if (dx * dx + dy * dy >= 1e-6f) return; // ~1e-3 mm

    // Closing segment's in-handle lived on the duplicate; move it onto start.
    if (last.hasHandleIn) {
        first.handleIn = last.handleIn;
        first.hasHandleIn = true;
    }
    c.anchors.pop_back();
    if (c.startAnchor >= static_cast<int>(c.anchors.size()))
        c.startAnchor = 0;
}

void appendCommandsToPath(const ofPath& src, Path& out) {
    Contour current;
    auto flushContour = [&] {
        if (!current.empty()) {
            foldClosedWrapDup(current);
            out.contours.push_back(current);
            current.clear();
        }
    };

    for (const auto& cmd : src.getCommands()) {
        if (cmd.type == ofPath::Command::moveTo) {
            flushContour();
            appendAnchorFromLine(current, cmd.to.x, cmd.to.y);
        } else if (cmd.type == ofPath::Command::lineTo) {
            appendAnchorFromLine(current, cmd.to.x, cmd.to.y);
        } else if (cmd.type == ofPath::Command::bezierTo) {
            appendAnchorFromBezier(current, cmd.cp1.x, cmd.cp1.y, cmd.cp2.x, cmd.cp2.y,
                                   cmd.to.x, cmd.to.y);
        } else if (cmd.type == ofPath::Command::quadBezierTo) {
            glm::vec2 p0(cmd.cp1.x, cmd.cp1.y);
            glm::vec2 cp(cmd.cp2.x, cmd.cp2.y);
            glm::vec2 p2(cmd.to.x, cmd.to.y);
            glm::vec2 cp1 = p0 + (2.f / 3.f) * (cp - p0);
            glm::vec2 cp2 = p2 + (2.f / 3.f) * (cp - p2);
            appendAnchorFromBezier(current, cp1.x, cp1.y, cp2.x, cp2.y, p2.x, p2.y);
        } else if (cmd.type == ofPath::Command::arc) {
            appendArcAsCubics(current, {cmd.to.x, cmd.to.y}, cmd.radiusX, cmd.radiusY,
                              cmd.angleBegin, cmd.angleEnd, false);
        } else if (cmd.type == ofPath::Command::arcNegative) {
            appendArcAsCubics(current, {cmd.to.x, cmd.to.y}, cmd.radiusX, cmd.radiusY,
                              cmd.angleBegin, cmd.angleEnd, true);
        } else if (cmd.type == ofPath::Command::close) {
            current.closed = true;
        }
    }

    flushContour();
}

} // namespace

void loadAnchorsFromPath(const ofPath& src, Path& out) {
    out.clear();
    appendCommandsToPath(src, out);
}

void ofPathFromEditorPath(const Path& src, ofPath& out) {
    out.clear();
    for (const auto& contour : src.contours) {
        if (contour.anchors.empty()) continue;
        for (size_t ai = 0; ai < contour.anchors.size(); ++ai) {
            const auto& cur = contour.anchors[ai];
            glm::vec3 p(cur.position.x, cur.position.y, 0.f);
            if (ai == 0) {
                out.moveTo(p);
            } else {
                const auto& prev = contour.anchors[ai - 1];
                if (cur.hasHandleIn || prev.hasHandleOut) {
                    glm::vec3 cp1(prev.position.x + prev.handleOut.x,
                                  prev.position.y + prev.handleOut.y, 0.f);
                    glm::vec3 cp2(cur.position.x + cur.handleIn.x,
                                  cur.position.y + cur.handleIn.y, 0.f);
                    out.bezierTo(cp1, cp2, p);
                } else {
                    out.lineTo(p);
                }
            }
        }
        if (contour.closed) {
            // Emit the closing segment's curve explicitly when handles exist;
            // ofPath::close() alone draws a straight line back to the start.
            const auto& last = contour.anchors.back();
            const auto& first = contour.anchors.front();
            if (contour.anchors.size() >= 2 && (last.hasHandleOut || first.hasHandleIn)) {
                glm::vec3 cp1(last.position.x + last.handleOut.x,
                              last.position.y + last.handleOut.y, 0.f);
                glm::vec3 cp2(first.position.x + first.handleIn.x,
                              first.position.y + first.handleIn.y, 0.f);
                out.bezierTo(cp1, cp2,
                             glm::vec3(first.position.x, first.position.y, 0.f));
            }
            out.close();
        }
    }
}

void drawPathOnDrawList(const ofPath& path, ImDrawList* dl, ImU32 col, float thickness,
                        const std::function<ImVec2(float x, float y)>& toScreen) {
    if (!dl) return;
    glm::vec2 prev {};
    bool hasPrev = false;
    auto drawSeg = [&](glm::vec2 a, glm::vec2 b) {
        dl->AddLine(toScreen(a.x, a.y), toScreen(b.x, b.y), col, thickness);
    };
    for (const auto& cmd : path.getCommands()) {
        if (cmd.type == ofPath::Command::moveTo) {
            prev = {cmd.to.x, cmd.to.y};
            hasPrev = true;
        } else if (cmd.type == ofPath::Command::lineTo && hasPrev) {
            glm::vec2 p {cmd.to.x, cmd.to.y};
            drawSeg(prev, p);
            prev = p;
        } else if (cmd.type == ofPath::Command::bezierTo && hasPrev) {
            const glm::vec2 p0 = prev;
            const glm::vec2 p1 {cmd.cp1.x, cmd.cp1.y};
            const glm::vec2 p2 {cmd.cp2.x, cmd.cp2.y};
            const glm::vec2 p3 {cmd.to.x, cmd.to.y};
            glm::vec2 last = p0;
            for (int i = 1; i <= 24; ++i) {
                const float t = static_cast<float>(i) / 24.f;
                glm::vec2 pt = cubicPoint(p0, p1, p2, p3, t);
                drawSeg(last, pt);
                last = pt;
            }
            prev = p3;
        } else if (cmd.type == ofPath::Command::quadBezierTo && hasPrev) {
            glm::vec2 p0(cmd.cp1.x, cmd.cp1.y);
            glm::vec2 cp(cmd.cp2.x, cmd.cp2.y);
            glm::vec2 p2(cmd.to.x, cmd.to.y);
            glm::vec2 cp1 = p0 + (2.f / 3.f) * (cp - p0);
            glm::vec2 cp2 = p2 + (2.f / 3.f) * (cp - p2);
            glm::vec2 last = p0;
            for (int i = 1; i <= 24; ++i) {
                const float t = static_cast<float>(i) / 24.f;
                glm::vec2 pt = cubicPoint(p0, cp1, cp2, p2, t);
                drawSeg(last, pt);
                last = pt;
            }
            prev = p2;
        }
    }
}

void Path::loadOfPath(const ofPath& src) {
    loadAnchorsFromPath(src, *this);
}

void Path::appendOfPath(const ofPath& src) {
    appendCommandsToPath(src, *this);
}

ofPath Path::toOfPath() const {
    ofPath out;
    ofPathFromEditorPath(*this, out);
    return out;
}

void Path::toOfPath(ofPath& out) const {
    ofPathFromEditorPath(*this, out);
}

#endif // IM_VECTOR_EDITOR_OFPATH

} // namespace ImVectorEditor
