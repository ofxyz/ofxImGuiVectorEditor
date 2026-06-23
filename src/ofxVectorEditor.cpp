#include "ofxVectorEditor.h"

#include "imgui.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <limits>

namespace ImVectorEditor {

namespace {

constexpr float kRulerStripPx = 20.0f;
constexpr float kMinViewZoom = 0.01f;
constexpr float kMaxViewZoom = 200.0f;

/// 1/2/5 ladder step so ruler ticks land >= @p minPx apart at @p zoom.
float niceRulerStep(float zoom, float minPx) {
    const float target = minPx / std::max(zoom, 1e-6f);
    float step = std::pow(10.0f, std::floor(std::log10(target)));
    if (step * 2.0f >= target) step *= 2.0f;
    else if (step * 5.0f >= target) step *= 5.0f;
    else step *= 10.0f;
    return step;
}

} // namespace

// ----------------------------------------------------------------------------
// PathEditor
// ----------------------------------------------------------------------------

void PathEditor::bind(ofPath& path) {
    bound_ = &path;
    syncFromPath();
}

void PathEditor::unbind() {
    bound_ = nullptr;
    scratch_.clear();
    editor_.ClearSelection();
}

void PathEditor::syncFromPath() {
    scratch_.clear();
    if (bound_)
        scratch_.loadOfPath(*bound_);
    editor_.ClearSelection();
}

void PathEditor::applyToPath() {
    if (!bound_) return;
    scratch_.toOfPath(*bound_);
}

void PathEditor::resetView() {
    config_.transform.pan = ImVec2(0.0f, 0.0f);
    config_.transform.zoom = 1.0f;
}

void PathEditor::fitToContent(float marginPx) {
    if (scratch_.empty() || lastCanvasSize_.x <= 0.0f || lastCanvasSize_.y <= 0.0f) {
        resetView();
        return;
    }

    float minX = std::numeric_limits<float>::max();
    float minY = std::numeric_limits<float>::max();
    float maxX = std::numeric_limits<float>::lowest();
    float maxY = std::numeric_limits<float>::lowest();
    auto consider = [&](const ImVec2& p) {
        minX = std::min(minX, p.x); minY = std::min(minY, p.y);
        maxX = std::max(maxX, p.x); maxY = std::max(maxY, p.y);
    };
    for (const auto& c : scratch_.contours) {
        for (const auto& a : c.anchors) {
            consider(a.position);
            if (a.hasHandleIn)
                consider(ImVec2(a.position.x + a.handleIn.x, a.position.y + a.handleIn.y));
            if (a.hasHandleOut)
                consider(ImVec2(a.position.x + a.handleOut.x, a.position.y + a.handleOut.y));
        }
    }
    const float w = std::max(maxX - minX, 1e-3f);
    const float h = std::max(maxY - minY, 1e-3f);
    const float availW = std::max(lastCanvasSize_.x - 2.0f * marginPx, 32.0f);
    const float availH = std::max(lastCanvasSize_.y - 2.0f * marginPx, 32.0f);
    const float zoom = std::clamp(std::min(availW / w, availH / h),
                                  kMinViewZoom, kMaxViewZoom);
    config_.transform.zoom = zoom;
    config_.transform.pan = ImVec2(
        lastCanvasSize_.x * 0.5f - (minX + w * 0.5f) * zoom,
        lastCanvasSize_.y * 0.5f - (minY + h * 0.5f) * zoom);
}

void PathEditor::handleViewInput(const ImVec2& canvasMin, const ImVec2& canvasMax,
                                 bool hovered) {
    ImGuiIO& io = ImGui::GetIO();
    auto& tf = config_.transform;

    if (hovered && io.MouseWheel != 0.0f) {
        const float factor = std::pow(1.1f, io.MouseWheel);
        const float newZoom = std::clamp(tf.zoom * factor, kMinViewZoom, kMaxViewZoom);
        const float applied = newZoom / std::max(tf.zoom, 1e-6f);
        const ImVec2 mouse(io.MousePos.x - canvasMin.x, io.MousePos.y - canvasMin.y);
        tf.pan = ImVec2(mouse.x - (mouse.x - tf.pan.x) * applied,
                        mouse.y - (mouse.y - tf.pan.y) * applied);
        tf.zoom = newZoom;
    }

    const bool inCanvas = io.MousePos.x >= canvasMin.x && io.MousePos.x <= canvasMax.x
                       && io.MousePos.y >= canvasMin.y && io.MousePos.y <= canvasMax.y;
    if ((hovered || panning_) && ImGui::IsMouseDown(ImGuiMouseButton_Middle)) {
        if (inCanvas || panning_) {
            tf.pan.x += io.MouseDelta.x;
            tf.pan.y += io.MouseDelta.y;
            panning_ = true;
        }
    } else {
        panning_ = false;
    }
}

void PathEditor::drawRulers(const ImVec2& canvasMin, const ImVec2& canvasMax) const {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const auto& tf = config_.transform;
    const float zoom = std::max(tf.zoom, 1e-6f);

    const ImU32 bgCol = ImGui::GetColorU32(ImGuiCol_TableHeaderBg);
    const ImU32 lineCol = ImGui::GetColorU32(ImGuiCol_Border);
    const ImU32 textCol = ImGui::GetColorU32(ImGuiCol_TextDisabled);

    const ImVec2 topMin(canvasMin.x, canvasMin.y - kRulerStripPx);
    const ImVec2 topMax(canvasMax.x, canvasMin.y);
    const ImVec2 leftMin(canvasMin.x - kRulerStripPx, canvasMin.y);
    const ImVec2 leftMax(canvasMin.x, canvasMax.y);
    const ImVec2 cornerMin(leftMin.x, topMin.y);

    dl->AddRectFilled(topMin, topMax, bgCol);
    dl->AddRectFilled(leftMin, leftMax, bgCol);
    dl->AddRectFilled(cornerMin, canvasMin, bgCol);
    dl->AddLine(ImVec2(topMin.x, topMax.y), ImVec2(topMax.x, topMax.y), lineCol);
    dl->AddLine(ImVec2(leftMax.x, leftMin.y), ImVec2(leftMax.x, leftMax.y), lineCol);

    if (!rulerUnit.empty()) {
        dl->PushClipRect(cornerMin, canvasMin, true);
        dl->AddText(ImVec2(cornerMin.x + 2.0f, cornerMin.y + 3.0f), textCol,
                    rulerUnit.c_str());
        dl->PopClipRect();
    }

    const float step = niceRulerStep(zoom, 56.0f);
    char label[32];

    // Horizontal ruler.
    dl->PushClipRect(topMin, topMax, true);
    {
        const float l0 = (0.0f - tf.pan.x) / zoom;
        const float l1 = (canvasMax.x - canvasMin.x - tf.pan.x) / zoom;
        for (float v = std::floor(l0 / step) * step; v <= l1; v += step) {
            const float x = canvasMin.x + v * zoom + tf.pan.x;
            dl->AddLine(ImVec2(x, topMax.y - 6.0f), ImVec2(x, topMax.y), lineCol);
            std::snprintf(label, sizeof(label), "%g", v);
            dl->AddText(ImVec2(x + 3.0f, topMin.y + 2.0f), textCol, label);
        }
    }
    dl->PopClipRect();

    // Vertical ruler.
    dl->PushClipRect(leftMin, leftMax, true);
    {
        const float l0 = (0.0f - tf.pan.y) / zoom;
        const float l1 = (canvasMax.y - canvasMin.y - tf.pan.y) / zoom;
        for (float v = std::floor(l0 / step) * step; v <= l1; v += step) {
            const float y = canvasMin.y + v * zoom + tf.pan.y;
            dl->AddLine(ImVec2(leftMax.x - 6.0f, y), ImVec2(leftMax.x, y), lineCol);
            std::snprintf(label, sizeof(label), "%g", v);
            dl->AddText(ImVec2(leftMin.x + 2.0f, y + 2.0f), textCol, label);
        }
    }
    dl->PopClipRect();
}

Result PathEditor::draw(const char* id, ImVec2 size) {
    ImVec2 avail = ImGui::GetContentRegionAvail();
    if (size.x > 0.0f) avail.x = size.x;
    if (size.y > 0.0f) avail.y = size.y;

    const float strip = showRulers ? kRulerStripPx : 0.0f;
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 canvasSize(std::max(avail.x - strip, 64.0f),
                            std::max(avail.y - strip, 64.0f));

    ImGui::SetCursorScreenPos(ImVec2(origin.x + strip, origin.y + strip));
    config_.canvasSize = canvasSize;
    lastCanvasSize_ = canvasSize;

    const Result res = editor_.Draw(id, scratch_, config_);
    const ImVec2 canvasMin = ImGui::GetItemRectMin();
    const ImVec2 canvasMax = ImGui::GetItemRectMax();

    handleViewInput(canvasMin, canvasMax, res.hovered);
    if (showRulers)
        drawRulers(canvasMin, canvasMax);

    if (res.changed && bound_) {
        applyToPath();
        if (onChange_)
            onChange_();
    }
    return res;
}

// ----------------------------------------------------------------------------
// PathDocument
// ----------------------------------------------------------------------------

PathLayer* PathDocument::active() {
    if (activeLayer < 0 || activeLayer >= (int)layers.size()) return nullptr;
    return &layers[(size_t)activeLayer];
}

const PathLayer* PathDocument::active() const {
    if (activeLayer < 0 || activeLayer >= (int)layers.size()) return nullptr;
    return &layers[(size_t)activeLayer];
}

int PathDocument::addLayer(const std::string& name) {
    PathLayer layer;
    layer.name = name.empty() ? "Layer " + ofToString(layers.size() + 1) : name;
    layers.push_back(std::move(layer));
    activeLayer = (int)layers.size() - 1;
    return activeLayer;
}

void PathDocument::removeLayer(int index) {
    if (index < 0 || index >= (int)layers.size()) return;
    layers.erase(layers.begin() + index);
    if (activeLayer >= (int)layers.size())
        activeLayer = (int)layers.size() - 1;
}

bool PathDocument::moveLayer(int from, int to) {
    if (from < 0 || from >= (int)layers.size()) return false;
    if (to < 0 || to >= (int)layers.size() || from == to) return false;
    PathLayer layer = std::move(layers[(size_t)from]);
    layers.erase(layers.begin() + from);
    layers.insert(layers.begin() + to, std::move(layer));
    if (activeLayer == from) activeLayer = to;
    else if (from < activeLayer && to >= activeLayer) --activeLayer;
    else if (from > activeLayer && to <= activeLayer) ++activeLayer;
    return true;
}

void PathDocument::draw(int skipIndex) {
    // Bottom of the list draws first so the top layer lands on top.
    for (int i = (int)layers.size() - 1; i >= 0; --i) {
        auto& layer = layers[(size_t)i];
        if (!layer.visible || i == skipIndex) continue;
        layer.path.setFilled(false);
        layer.path.setStrokeColor(layer.color);
        layer.path.setStrokeWidth(layer.strokeWidth);
        layer.path.draw();
    }
}

bool PathDocument::drawImGuiPanel(const char* id) {
    bool changed = false;
    ImGui::PushID(id);

    for (int i = 0; i < (int)layers.size(); ++i) {
        auto& layer = layers[(size_t)i];
        ImGui::PushID(i);

        ImGui::Checkbox("##vis", &layer.visible);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Visible");
        ImGui::SameLine();

        bool unlocked = !layer.locked;
        if (ImGui::Checkbox("##lock", &unlocked))
            layer.locked = !unlocked;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip(layer.locked ? "Locked" : "Unlocked");
        ImGui::SameLine();

        float col[3] = { layer.color.r / 255.f, layer.color.g / 255.f, layer.color.b / 255.f };
        if (ImGui::ColorEdit3("##col", col,
                              ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel)) {
            layer.color.set(col[0] * 255.f, col[1] * 255.f, col[2] * 255.f);
        }
        ImGui::SameLine();

        if (renamingLayer_ == i) {
            if (renameFocusPending_) {
                ImGui::SetKeyboardFocusHere();
                renameFocusPending_ = false;
            }
            char buf[128];
            std::snprintf(buf, sizeof(buf), "%s", layer.name.c_str());
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::InputText("##rename", buf, sizeof(buf),
                                 ImGuiInputTextFlags_EnterReturnsTrue
                                 | ImGuiInputTextFlags_AutoSelectAll)) {
                layer.name = buf;
                renamingLayer_ = -1;
            } else if (ImGui::IsItemDeactivated()) {
                layer.name = buf;
                renamingLayer_ = -1;
            }
        } else {
            const bool selected = (i == activeLayer);
            if (ImGui::Selectable(layer.name.c_str(), selected,
                                  ImGuiSelectableFlags_AllowDoubleClick)) {
                if (activeLayer != i) {
                    activeLayer = i;
                    changed = true;
                }
                if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                    renamingLayer_ = i;
                    renameFocusPending_ = true;
                }
            }

            if (ImGui::BeginDragDropSource()) {
                ImGui::SetDragDropPayload("PATHDOC_LAYER", &i, sizeof(int));
                ImGui::TextUnformatted(layer.name.c_str());
                ImGui::EndDragDropSource();
            }
            if (ImGui::BeginDragDropTarget()) {
                if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("PATHDOC_LAYER")) {
                    const int from = *(const int*)payload->Data;
                    if (moveLayer(from, i))
                        changed = true;
                }
                ImGui::EndDragDropTarget();
            }
        }

        ImGui::PopID();
    }

    if (ImGui::SmallButton("+")) {
        addLayer();
        changed = true;
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(active() == nullptr);
    if (ImGui::SmallButton("-")) {
        removeLayer(activeLayer);
        changed = true;
    }
    ImGui::EndDisabled();

    ImGui::PopID();
    return changed;
}

} // namespace ImVectorEditor
