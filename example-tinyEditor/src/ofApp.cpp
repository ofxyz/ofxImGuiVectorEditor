#include "ofApp.h"
#include "ofxVectorEditorSvg.h"

void ofApp::setup() {
    ofSetFrameRate(60);
    ofSetBackgroundColor(18, 18, 20);
    ofSetWindowTitle("tinyEditor sample");

    gui_.setup(nullptr, false);

    auto& cfg = pathEditor_.config();
    cfg.tool = ImVectorEditor::Tool::Pen;
    cfg.showGrid = true;
    cfg.style.gridStep = 25.f;
    pathEditor_.rulerUnit = "mm";
    pathEditor_.showRulers = true;

    seedDocument();
    bindActiveLayer();
    pathEditor_.fitToContent();
    status_ = "Draw a path, or Open SVG. Save SVG to keep edits.";
}

void ofApp::seedDocument() {
    const int idx = doc_.addLayer("Mark");
    auto& layer = doc_.layers[(size_t)idx];
    layer.color = ofColor(255, 200, 60);
    layer.strokeWidth = 1.5f;
    layer.path.moveTo(40.f, 40.f);
    layer.path.lineTo(120.f, 40.f);
    layer.path.lineTo(120.f, 100.f);
    layer.path.bezierTo({120.f, 140.f, 0.f}, {40.f, 140.f, 0.f}, {40.f, 100.f, 0.f});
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
    bindActiveLayer();
    if (auto* layer = doc_.active())
        pathEditor_.config().readOnly = layer->locked;
}

void ofApp::draw() {
    // ImGui only — no OF ofPath draw in the window.
    gui_.begin();
    drawUi();
    gui_.end();
    gui_.draw();
}

void ofApp::drawUi() {
    ImGui::SetNextWindowPos(ImVec2(12, 12), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(780, 620), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("tinyEditor")) {
        auto& cfg = pathEditor_.config();

        const bool pen = (cfg.tool == ImVectorEditor::Tool::Pen);
        if (ImGui::RadioButton("Select", !pen))
            cfg.tool = ImVectorEditor::Tool::DirectSelect;
        ImGui::SameLine();
        if (ImGui::RadioButton("Pen", pen))
            cfg.tool = ImVectorEditor::Tool::Pen;

        ImGui::SameLine(0.f, 16.f);
        ImGui::Checkbox("Grid", &cfg.showGrid);
        ImGui::SameLine();
        ImGui::Checkbox("Snap", &cfg.snapToGrid);

        ImGui::SameLine(0.f, 16.f);
        if (ImGui::SmallButton("Open SVG…"))
            openSvg();
        ImGui::SameLine();
        if (ImGui::SmallButton("Save SVG…"))
            saveSvgAs();
        ImGui::SameLine();
        if (ImGui::SmallButton("Fit"))
            pathEditor_.fitToContent();

        if (!status_.empty()) {
            ImGui::TextDisabled("%s", status_.c_str());
        }

        pathEditor_.draw("##tiny_path");
    }
    ImGui::End();

    ImGui::SetNextWindowPos(ImVec2(810, 12), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(260, 320), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Layers")) {
        if (doc_.drawImGuiPanel())
            bindActiveLayer();
        ImGui::Separator();
        if (auto* layer = doc_.active()) {
            ImGui::DragFloat("Stroke", &layer->strokeWidth, 0.05f, 0.1f, 12.f, "%.2f");
            float col[3] = {
                layer->color.r / 255.f,
                layer->color.g / 255.f,
                layer->color.b / 255.f
            };
            if (ImGui::ColorEdit3("Colour", col, ImGuiColorEditFlags_NoInputs)) {
                layer->color.r = (unsigned char)(col[0] * 255.f);
                layer->color.g = (unsigned char)(col[1] * 255.f);
                layer->color.b = (unsigned char)(col[2] * 255.f);
            }
        }
    }
    ImGui::End();
}

void ofApp::openSvg() {
    auto res = ofSystemLoadDialog("Open SVG", false);
    if (!res.bSuccess)
        return;
    if (ImVectorEditor::loadSvgReplace(res.getPath(), doc_) >= 0) {
        bindActiveLayer();
        pathEditor_.fitToContent();
        status_ = "Loaded " + res.getPath();
    } else {
        status_ = "Failed to load SVG";
    }
}

void ofApp::saveSvgAs() {
    auto res = ofSystemSaveDialog("path.svg", "Save SVG");
    if (!res.bSuccess)
        return;
    if (ImVectorEditor::saveSvg(res.getPath(), doc_))
        status_ = "Saved " + res.getPath();
    else
        status_ = "Failed to save SVG";
}

void ofApp::dragEvent(ofDragInfo info) {
    if (info.files.empty())
        return;
    const std::string path = info.files[0].string();
    if (ofFilePath::getFileExt(path) != "svg")
        return;
    if (ImVectorEditor::loadSvgReplace(path, doc_) >= 0) {
        bindActiveLayer();
        pathEditor_.fitToContent();
        status_ = "Loaded " + path;
    }
}
