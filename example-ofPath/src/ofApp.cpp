#include "ofApp.h"

#include "imgui.h"
#include "ofxVectorEditorSvg.h"

void ofApp::setup() {
    ofSetFrameRate(60);
    ofSetBackgroundColor(24, 24, 28);

    gui_.setup(nullptr, false);

    auto& cfg = pathEditor_.config();
    cfg.tool = ImVectorEditor::Tool::DirectSelect;
    cfg.showGrid = true;
    cfg.style.gridStep = 25.0f;
    pathEditor_.rulerUnit = "px";
    pathEditor_.setOnChange([this] { ++editCount_; });

    seedDocument();
    bindActiveLayer();
    pathEditor_.fitToContent();
}

void ofApp::seedDocument() {
    // Layer 1 — open stroke mixing lines and a cubic.
    int idx = doc_.addLayer("Stroke");
    {
        auto& layer = doc_.layers[(size_t)idx];
        layer.color = ofColor(255, 200, 50);
        layer.path.moveTo(80.f, 120.f);
        layer.path.lineTo(240.f, 80.f);
        layer.path.bezierTo({300.f, 60.f, 0.f}, {360.f, 180.f, 0.f}, {280.f, 230.f, 0.f});
        layer.path.lineTo(120.f, 290.f);
    }

    // Layer 2 — built from ofPath::arc: imports as cubic segments, proving
    // that arc commands survive the trip into the editor and back.
    idx = doc_.addLayer("Dish (arc)");
    {
        auto& layer = doc_.layers[(size_t)idx];
        layer.color = ofColor(90, 200, 255);
        layer.path.moveTo(420.f, 160.f);
        layer.path.arc(glm::vec3(500.f, 160.f, 0.f), 80.f, 80.f, 180.f, 360.f);
        layer.path.lineTo(580.f, 200.f);
        layer.path.arcNegative(glm::vec3(500.f, 200.f, 0.f), 80.f, 40.f, 0.f, 180.f);
        layer.path.close();
    }

    doc_.activeLayer = 0;
}

void ofApp::bindActiveLayer() {
    auto* layer = doc_.active();
    if (!layer) {
        pathEditor_.unbind();
        boundLayer_ = -1;
        return;
    }
    if (boundLayer_ != doc_.activeLayer || pathEditor_.boundPath() != &layer->path)
        pathEditor_.bind(layer->path);
    boundLayer_ = doc_.activeLayer;
}

void ofApp::update() {
    // Layer storage reallocates on add/remove/reorder — never hold a stale
    // ofPath pointer across frames.
    bindActiveLayer();
    if (auto* layer = doc_.active())
        pathEditor_.config().readOnly = layer->locked;
}

void ofApp::draw() {
    // Native rendering first; ImGui draws on top.
    doc_.draw();

    gui_.begin();
    drawEditorWindow();
    drawLayersWindow();
    gui_.end();
    gui_.draw();
}

void ofApp::drawEditorWindow() {
    ImGui::SetNextWindowPos(ImVec2(40, 40), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(720, 560), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Editor")) {
        ImGui::End();
        return;
    }

    auto& cfg = pathEditor_.config();

    bool pen = (cfg.tool == ImVectorEditor::Tool::Pen);
    if (ImGui::RadioButton("Direct Select", !pen))
        cfg.tool = ImVectorEditor::Tool::DirectSelect;
    ImGui::SameLine();
    if (ImGui::RadioButton("Pen", pen)) cfg.tool = ImVectorEditor::Tool::Pen;

    ImGui::SameLine(0.0f, 16.0f);
    ImGui::Checkbox("Grid", &cfg.showGrid);
    ImGui::SameLine();
    ImGui::Checkbox("Snap", &cfg.snapToGrid);
    ImGui::SameLine();
    ImGui::Checkbox("Rulers", &pathEditor_.showRulers);

    ImGui::SameLine(0.0f, 16.0f);
    if (ImGui::SmallButton("Fit")) pathEditor_.fitToContent();
    ImGui::SameLine();
    if (ImGui::SmallButton("1:1")) pathEditor_.resetView();
    ImGui::SameLine();
    if (ImGui::SmallButton("Open SVG...")) openSvgDialog();

    ImGui::SameLine(0.0f, 16.0f);
    ImGui::TextDisabled("edits: %d  zoom: %.0f%%", editCount_, cfg.transform.zoom * 100.f);

    pathEditor_.draw("##path_editor");

    ImGui::End();
}

void ofApp::drawLayersWindow() {
    ImGui::SetNextWindowPos(ImVec2(790, 40), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(300, 280), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Layers")) {
        ImGui::End();
        return;
    }

    if (doc_.drawImGuiPanel())
        bindActiveLayer();

    ImGui::Separator();
    if (auto* layer = doc_.active()) {
        ImGui::DragFloat("Stroke width", &layer->strokeWidth, 0.05f, 0.1f, 12.f, "%.2f");
        ImGui::TextDisabled("%zu contour(s), %zu anchor(s)",
                            pathEditor_.path().contours.size(),
                            pathEditor_.path().totalAnchorCount());
    } else {
        ImGui::TextDisabled("No layers — add one with +");
    }

    ImGui::End();
}

void ofApp::openSvgDialog() {
    auto res = ofSystemLoadDialog("Open SVG", false);
    if (!res.bSuccess) return;
    if (ImVectorEditor::loadSvg(res.getPath(), doc_) >= 0) {
        bindActiveLayer();
        pathEditor_.fitToContent();
    }
}
