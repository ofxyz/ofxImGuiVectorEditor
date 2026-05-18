#include "ofApp.h"
#include "imgui_internal.h"   // ImGui::DockBuilder*

// ---------------------------------------------------------------------------
// toOfPath
//
// Converts the editor's path from local coordinates to screen coordinates
// using the same formula the editor uses internally:
//   screen = canvasOrigin_ + transform.LocalToCanvas(localPt)
//
// canvasOrigin_ is the content-area top-left of the Canvas panel, captured
// each frame just before the panel is built. Handles are relative offsets
// from their anchor position.
// ---------------------------------------------------------------------------
ofPath ofApp::toOfPath() const {
    ofPath ofp;
    const auto& anchors = path_.anchors;
    if (anchors.empty()) return ofp;

    auto toScreen = [&](ImVec2 local) -> glm::vec2 {
        ImVec2 c = editorConfig_.transform.LocalToCanvas(local);
        return { canvasOrigin_.x + c.x, canvasOrigin_.y + c.y };
    };

    const auto p0 = toScreen(anchors[0].position);
    ofp.moveTo(p0.x, p0.y);

    auto segmentTo = [&](const ImVectorEditor::Anchor& prev,
                         const ImVectorEditor::Anchor& curr) {
        // handles are stored as offsets from anchor position
        ImVec2 cp1 = prev.hasHandleOut
            ? ImVec2(prev.position.x + prev.handleOut.x, prev.position.y + prev.handleOut.y)
            : prev.position;
        ImVec2 cp2 = curr.hasHandleIn
            ? ImVec2(curr.position.x + curr.handleIn.x,  curr.position.y + curr.handleIn.y)
            : curr.position;

        auto c1 = toScreen(cp1);
        auto c2 = toScreen(cp2);
        auto p  = toScreen(curr.position);
        ofp.bezierTo(c1.x, c1.y, c2.x, c2.y, p.x, p.y);
    };

    for (size_t i = 1; i < anchors.size(); ++i)
        segmentTo(anchors[i - 1], anchors[i]);

    if (path_.closed && anchors.size() > 1) {
        segmentTo(anchors.back(), anchors[0]);
        ofp.close();
    }
    return ofp;
}

// ---------------------------------------------------------------------------
// handleCanvasInput
//
// Called inside the ImGui frame while the Canvas window is open, so ImGui's
// mouse state is current. Viewport::isHovered() gates everything: input is
// ignored whenever an ImGui window (including the Editor panel) is under
// the cursor.
//
// Scroll  – zoom toward mouse position (zoom centred on the world point under
//           the mouse so the view doesn't jump).
// Middle  – drag to pan.
// ---------------------------------------------------------------------------
void ofApp::handleCanvasInput() {
    if (!vp_.isHovered()) return;

    ImGuiIO& io = ImGui::GetIO();

    // Scroll-to-zoom: keep the world point under the mouse stationary.
    if (io.MouseWheel != 0.f) {
        const float factor  = 1.f + io.MouseWheel * 0.12f;
        const float newZoom = std::max(0.05f,
                              std::min(20.f, editorConfig_.transform.zoom * factor));

        // Mouse relative to the canvas content origin.
        const float mx = vp_.getScreenMouse().x - canvasOrigin_.x;
        const float my = vp_.getScreenMouse().y - canvasOrigin_.y;
        const float zr = newZoom / editorConfig_.transform.zoom;

        editorConfig_.transform.pan.x = mx - zr * (mx - editorConfig_.transform.pan.x);
        editorConfig_.transform.pan.y = my - zr * (my - editorConfig_.transform.pan.y);
        editorConfig_.transform.zoom  = newZoom;
    }

    // Middle-drag to pan.
    if (ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) {
        editorConfig_.transform.pan.x += io.MouseDelta.x;
        editorConfig_.transform.pan.y += io.MouseDelta.y;
    }
}

// ---------------------------------------------------------------------------

void ofApp::setup() {
    gui_.setup(nullptr, false);   // manual draw — we control the layer order
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_DockingEnable;

    // Initial transform: pan places local (0,0) at a comfortable offset within
    // whichever canvas is rendering (both Canvas panel and Editor widget share
    // this transform, so (80,80) means "80px from the respective top-left").
    editorConfig_.transform.pan  = ImVec2(80.f, 80.f);
    editorConfig_.transform.zoom = 1.f;

    seedPath();
}

void ofApp::draw() {
    ofBackground(22, 22, 30);

    gui_.begin();

    // --- Full-window dockspace ------------------------------------------------
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    ImGui::SetNextWindowViewport(vp->ID);

    constexpr ImGuiWindowFlags hostFlags =
        ImGuiWindowFlags_NoTitleBar  | ImGuiWindowFlags_NoCollapse   |
        ImGuiWindowFlags_NoResize    | ImGuiWindowFlags_NoMove        |
        ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus |
        ImGuiWindowFlags_NoBackground;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,   0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    ImGui::Begin("__dockhost", nullptr, hostFlags);
    ImGui::PopStyleVar(2);

    const ImGuiID dsId = ImGui::GetID("VectorEditorDS");
    ImGui::DockSpace(dsId, {}, ImGuiDockNodeFlags_None);

    if (!dockspaceBuilt_) {
        dockspaceBuilt_ = true;
        ImGui::DockBuilderRemoveNode(dsId);
        ImGui::DockBuilderAddNode(dsId, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(dsId, vp->WorkSize);

        ImGuiID mainId = dsId;
        ImGuiID rightId = ImGui::DockBuilderSplitNode(mainId, ImGuiDir_Right,
                                                      0.35f, nullptr, &mainId);
        ImGui::DockBuilderDockWindow("Canvas", mainId);
        ImGui::DockBuilderDockWindow("Editor", rightId);
        ImGui::DockBuilderFinish(dsId);
    }
    ImGui::End();

    // --- Canvas panel (left) --------------------------------------------------
    // Transparent background so the OF scene shows through. The panel itself
    // carries no content; its purpose is to give Viewport a rect to monitor
    // and to provide canvasOrigin_ for toOfPath().
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.f, 0.f, 0.f, 0.f));
    ImGui::Begin("Canvas");
    ImGui::PopStyleColor();

    // Content area origin — used by toOfPath() and zoom centring.
    // GetCursorScreenPos() skips the title bar / padding.
    canvasOrigin_ = ImGui::GetCursorScreenPos();
    const ImVec2 contentSize = ImGui::GetContentRegionAvail();
    canvasRect_ = ofRectangle(canvasOrigin_.x, canvasOrigin_.y,
                              contentSize.x,   contentSize.y);

    vp_.update(canvasRect_);   // no camera → screen coords == world coords
    handleCanvasInput();

    ImGui::End();

    // --- Editor panel (right) -------------------------------------------------
    ImGui::Begin("Editor");

    if (ImGui::RadioButton("Pen",    editorConfig_.tool == ImVectorEditor::Tool::Pen))
        editorConfig_.tool = ImVectorEditor::Tool::Pen;
    ImGui::SameLine();
    if (ImGui::RadioButton("Select", editorConfig_.tool == ImVectorEditor::Tool::Select))
        editorConfig_.tool = ImVectorEditor::Tool::Select;
    ImGui::SameLine();
    if (ImGui::Button("Reset")) {
        seedPath();
        editor_.ClearSelection();
        editorConfig_.tool = ImVectorEditor::Tool::Select;
    }
    ImGui::SameLine();
    if (ImGui::Button("Clear")) {
        path_.clear();
        editor_.ClearSelection();
        editorConfig_.tool = ImVectorEditor::Tool::Pen;
    }

    ImGui::SeparatorText("OF Stroke");
    ImGui::ColorEdit3("Color", &strokeColor_.r);
    ImGui::SliderFloat("Width", &strokeWidth_, 0.5f, 10.f, "%.1f");
    ImGui::Checkbox("Grid", &editorConfig_.showGrid);

    ImGui::SeparatorText("Path");
    ImGui::Text("Anchors: %d   Closed: %s",
                (int)path_.anchors.size(), path_.closed ? "yes" : "no");
    for (int i = 0; i < (int)path_.anchors.size(); ++i) {
        const auto& a = path_.anchors[i];
        ImGui::Text("[%d]  (%.0f, %.0f)", i, a.position.x, a.position.y);
        if (a.hasHandleIn)  ImGui::Text("      in  (%.0f, %.0f)", a.handleIn.x,  a.handleIn.y);
        if (a.hasHandleOut) ImGui::Text("      out (%.0f, %.0f)", a.handleOut.x, a.handleOut.y);
    }

    ImGui::SeparatorText("Edit");
    editorConfig_.canvasSize.x = ImGui::GetContentRegionAvail().x;
    editorConfig_.canvasSize.y = ImGui::GetContentRegionAvail().y;
    editor_.Draw("##editor", path_, editorConfig_);

    ImGui::End();

    gui_.end();
    gui_.draw();   // ImGui renders — Canvas panel is now on screen (transparent)

    // --- Draw ofPath clipped to the Canvas content area ----------------------
    // Rendered AFTER gui_.draw() so it sits on top of the transparent Canvas
    // panel but underneath nothing (it's the final layer).
    // glScissor prevents the stroke from bleeding into the Editor panel.
    if (!path_.anchors.empty()) {
        const int winH = ofGetHeight();
        glEnable(GL_SCISSOR_TEST);
        glScissor(
            static_cast<GLint>(canvasRect_.x),
            static_cast<GLint>(winH - canvasRect_.y - canvasRect_.height),
            static_cast<GLsizei>(canvasRect_.width),
            static_cast<GLsizei>(canvasRect_.height)
        );

        ofPath ofp = toOfPath();
        ofp.setFilled(false);
        ofp.setStrokeColor(ofFloatColor(strokeColor_.r, strokeColor_.g,
                                        strokeColor_.b, 0.85f));
        ofp.setStrokeWidth(strokeWidth_);
        ofp.draw();

        glDisable(GL_SCISSOR_TEST);
    }
}

// ---------------------------------------------------------------------------

void ofApp::seedPath() {
    path_.clear();

    ImVectorEditor::Anchor a;
    a.position     = { 0.f, 0.f };
    a.handleOut    = { 70.f, -90.f };
    a.hasHandleOut = true;

    ImVectorEditor::Anchor b;
    b.position     = { 180.f, 0.f };
    b.handleIn     = { -70.f, -90.f };
    b.handleOut    = {  60.f,  90.f };
    b.hasHandleIn  = b.hasHandleOut = true;
    b.handleMode   = ImVectorEditor::HandleMode::Free;

    ImVectorEditor::Anchor c;
    c.position    = { 320.f, 120.f };
    c.handleIn    = { -60.f, 90.f };
    c.hasHandleIn = true;

    path_.anchors = { a, b, c };
}
