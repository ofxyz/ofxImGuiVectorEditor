#include "ofApp.h"
#include "imgui_internal.h"   // ImGui::DockBuilder*

namespace {

const char* hitPartName(ImVectorEditor::HitPart part) {
    switch (part) {
        case ImVectorEditor::HitPart::Anchor:    return "Anchor";
        case ImVectorEditor::HitPart::HandleIn:  return "HandleIn";
        case ImVectorEditor::HitPart::HandleOut: return "HandleOut";
        case ImVectorEditor::HitPart::Segment:   return "Segment";
        default:                                 return "None";
    }
}

bool styleColor(const char* label, ImU32& color) {
    ImVec4 v = ImGui::ColorConvertU32ToFloat4(color);
    if (!ImGui::ColorEdit4(label, &v.x,
                           ImGuiColorEditFlags_AlphaBar
                           | ImGuiColorEditFlags_NoInputs))
        return false;
    color = ImGui::ColorConvertFloat4ToU32(v);
    return true;
}

} // namespace

// ---------------------------------------------------------------------------
// toOfPath
//
// Converts the editor's path from local coordinates to screen coordinates
// using the same formula the editor uses internally:
//   screen = canvasOrigin_ + transform.LocalToCanvas(localPt)
// ---------------------------------------------------------------------------
ofPath ofApp::toOfPath() const {
    ofPath ofp;
    if (path_.empty()) return ofp;

    auto toScreen = [&](ImVec2 local) -> glm::vec2 {
        ImVec2 c = editorConfig_.transform.LocalToCanvas(local);
        return { canvasOrigin_.x + c.x, canvasOrigin_.y + c.y };
    };

    auto segmentTo = [&](const ImVectorEditor::Anchor& prev,
                         const ImVectorEditor::Anchor& curr) {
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

    for (const auto& contour : path_.contours) {
        if (contour.anchors.empty()) continue;
        const auto p0 = toScreen(contour.anchors[0].position);
        ofp.moveTo(p0.x, p0.y);
        for (size_t i = 1; i < contour.anchors.size(); ++i)
            segmentTo(contour.anchors[i - 1], contour.anchors[i]);
        if (contour.closed && contour.anchors.size() > 1) {
            segmentTo(contour.anchors.back(), contour.anchors[0]);
            ofp.close();
        }
    }
    return ofp;
}

void ofApp::handleCanvasInput() {
    // Called inside the Canvas window. The editor overlay is an item in this
    // window, so gate on window hover (not io.WantCaptureMouse) and allow the
    // overlay item to be hovered/active while panning or zooming.
    if (!ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem))
        return;

    ImGuiIO& io = ImGui::GetIO();

    if (io.MouseWheel != 0.f) {
        const float factor  = 1.f + io.MouseWheel * 0.12f;
        const float newZoom = std::max(0.05f,
                              std::min(20.f, editorConfig_.transform.zoom * factor));

        const float mx = io.MousePos.x - canvasOrigin_.x;
        const float my = io.MousePos.y - canvasOrigin_.y;
        const float zr = newZoom / editorConfig_.transform.zoom;

        editorConfig_.transform.pan.x = mx - zr * (mx - editorConfig_.transform.pan.x);
        editorConfig_.transform.pan.y = my - zr * (my - editorConfig_.transform.pan.y);
        editorConfig_.transform.zoom  = newZoom;
    }

    if (ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) {
        editorConfig_.transform.pan.x += io.MouseDelta.x;
        editorConfig_.transform.pan.y += io.MouseDelta.y;
    }
}

void ofApp::setup() {
    gui_.setup(nullptr, false);
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_DockingEnable;

    editorConfig_.transform.pan  = ImVec2(80.f, 80.f);
    editorConfig_.transform.zoom = 1.f;
    editorConfig_.tool           = ImVectorEditor::Tool::DirectSelect;

    seedPath();
}

void ofApp::draw() {
    ofBackground(22, 22, 30);

    // Native ofPath stroke drawn BEFORE the GUI so ImGui windows, popups and
    // colour pickers always stay on top. Uses last frame's canvas rect and
    // transform (one frame of lag is imperceptible); the transparent Canvas
    // window and editor overlay let it show through.
    if (!path_.empty() && canvasRect_.width > 0.f && canvasRect_.height > 0.f) {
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

    gui_.begin();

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
                                                      0.38f, nullptr, &mainId);
        ImGui::DockBuilderDockWindow("Canvas", mainId);
        ImGui::DockBuilderDockWindow("Editor", rightId);
        ImGui::DockBuilderFinish(dsId);
    }
    ImGui::End();

    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.f, 0.f, 0.f, 0.f));
    ImGui::Begin("Canvas");
    ImGui::PopStyleColor();

    canvasOrigin_ = ImGui::GetCursorScreenPos();
    const ImVec2 contentSize = ImGui::GetContentRegionAvail();
    canvasRect_ = ofRectangle(canvasOrigin_.x, canvasOrigin_.y,
                              contentSize.x,   contentSize.y);

    // Transparent editor overlay — edit directly over the native OF stroke.
    // Shares path + transform with the Editor panel; own selection state.
    {
        ImVectorEditor::Config cfg = editorConfig_;
        cfg.canvasSize = contentSize;
        cfg.style.backgroundColor = IM_COL32(0, 0, 0, 0);
        ImGui::SetCursorScreenPos(canvasOrigin_);
        canvasEditor_.Draw("##canvas_editor", path_, cfg);
    }

    handleCanvasInput();

    ImGui::End();

    drawEditorPanel();

    gui_.end();
    gui_.draw();
}

void ofApp::drawEditorPanel() {
    ImGui::Begin("Editor");

    // ---- Tools --------------------------------------------------------------
    if (ImGui::RadioButton("Direct Select",
                           editorConfig_.tool == ImVectorEditor::Tool::DirectSelect))
        editorConfig_.tool = ImVectorEditor::Tool::DirectSelect;
    ImGui::SameLine();
    if (ImGui::RadioButton("Pen",    editorConfig_.tool == ImVectorEditor::Tool::Pen))
        editorConfig_.tool = ImVectorEditor::Tool::Pen;
    ImGui::SameLine();
    if (ImGui::Button("Reset")) {
        seedPath();
        editor_.ClearSelection();
        canvasEditor_.ClearSelection();
        editorConfig_.tool = ImVectorEditor::Tool::DirectSelect;
    }
    ImGui::SameLine();
    if (ImGui::Button("Clear")) {
        path_.clear();
        editor_.ClearSelection();
        canvasEditor_.ClearSelection();
        editorConfig_.tool = ImVectorEditor::Tool::Pen;
    }

    // ---- View & snap ----------------------------------------------------------
    if (ImGui::CollapsingHeader("View & Snap", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Checkbox("Grid", &editorConfig_.showGrid);
        ImGui::SameLine();
        ImGui::Checkbox("Snap to grid", &editorConfig_.snapToGrid);
        ImGui::DragFloat("Grid step", &editorConfig_.style.gridStep,
                         1.f, 4.f, 256.f, "%.0f px");
        ImGui::DragFloat("Snap step", &editorConfig_.snapStep,
                         1.f, 0.f, 256.f, "%.0f px (0 = grid)");
        ImGui::Checkbox("Shift constrains", &editorConfig_.constrainWithShift);
        ImGui::SameLine();
        ImGui::Checkbox("Read-only", &editorConfig_.readOnly);
        ImGui::TextDisabled("Ctrl inverts snap while dragging.");
    }

    // ---- Object transform (host-owned; composes with pan/zoom) ----------------
    if (ImGui::CollapsingHeader("Object Transform")) {
        auto& t = editorConfig_.transform;
        ImGui::DragFloat2("Translate", &t.objectTranslation.x, 1.f);
        if (ImGui::DragFloat("Rotate", &objectRotDeg_, 0.5f, -360.f, 360.f, "%.1f deg"))
            t.objectRotationRadians = glm::radians(objectRotDeg_);
        if (ImGui::DragFloat2("Scale", &t.objectScale.x, 0.01f, 0.05f, 10.f, "%.2f")
            && uniformScale_) {
            t.objectScale.y = t.objectScale.x;
        }
        ImGui::SameLine();
        ImGui::Checkbox("Uniform", &uniformScale_);
        if (ImGui::Button("Reset transform")) {
            t.objectTranslation     = ImVec2(0.f, 0.f);
            t.objectRotationRadians = 0.f;
            t.objectScale           = ImVec2(1.f, 1.f);
            objectRotDeg_           = 0.f;
        }
        ImGui::TextDisabled("Pan %.0f / %.0f   Zoom %.2f",
                            t.pan.x, t.pan.y, t.zoom);
    }

    // ---- Style ----------------------------------------------------------------
    if (ImGui::CollapsingHeader("Style")) {
        auto& s = editorConfig_.style;

        ImGui::SeparatorText("Colours");
        styleColor("Background",      s.backgroundColor);
        styleColor("Grid",            s.gridColor);
        styleColor("Path",            s.pathColor);
        styleColor("Preview",         s.previewColor);
        styleColor("Anchor",          s.anchorColor);
        styleColor("Anchor selected", s.anchorSelectedColor);
        styleColor("Handle",          s.handleColor);
        styleColor("Handle line",     s.handleLineColor);
        styleColor("Close target",    s.closeTargetColor);
        styleColor("Insert target",   s.insertTargetColor);
        styleColor("Delete target",   s.deleteTargetColor);
        styleColor("Contour start",   s.contourStartColor);
        styleColor("Direction arrow", s.contourDirColor);
        styleColor("Marquee fill",    s.marqueeFillColor);
        styleColor("Marquee stroke",  s.marqueeStrokeColor);

        ImGui::SeparatorText("Point Shapes");
        auto shapeCombo = [](const char* label, ImVectorEditor::MarkerShape& shape) {
            static const char* names[] = { "Circle", "Square", "Diamond", "Triangle" };
            int idx = (int)shape;
            if (ImGui::Combo(label, &idx, names, IM_ARRAYSIZE(names)))
                shape = (ImVectorEditor::MarkerShape)idx;
        };
        shapeCombo("Smooth anchor",  s.smoothAnchorShape);
        shapeCombo("Corner anchor",  s.cornerAnchorShape);
        shapeCombo("Tangent anchor", s.tangentAnchorShape);
        shapeCombo("Free anchor",    s.freeAnchorShape);
        shapeCombo("Handle",         s.handleShape);
        ImGui::TextDisabled("Picked per anchor from its handle state\n"
                            "(RoboFont-style point types).");

        ImGui::SeparatorText("Metrics");
        ImGui::SliderFloat("Path thickness",   &s.pathThickness,       0.5f, 8.f,  "%.1f");
        ImGui::SliderFloat("Handle line",      &s.handleLineThickness, 0.5f, 4.f,  "%.1f");
        ImGui::SliderFloat("Anchor radius",    &s.anchorRadius,        2.f,  12.f, "%.1f");
        ImGui::SliderFloat("Handle radius",    &s.handleRadius,        2.f,  10.f, "%.1f");
        ImGui::SliderFloat("Hit radius",       &s.hitRadius,           4.f,  24.f, "%.1f");

        if (ImGui::Button("Reset style")) {
            const float gridStep = s.gridStep;   // keep the View & Snap setting
            s = ImVectorEditor::Style{};
            s.gridStep = gridStep;
        }
    }

    // ---- OF stroke (Canvas panel render) ---------------------------------------
    if (ImGui::CollapsingHeader("OF Stroke")) {
        ImGui::ColorEdit3("Colour", &strokeColor_.r);
        ImGui::SliderFloat("Width", &strokeWidth_, 0.5f, 10.f, "%.1f");
        ImGui::TextDisabled("Drawn as a native ofPath in the Canvas panel.");
    }

    // ---- Selection & path inspector ---------------------------------------------
    if (ImGui::CollapsingHeader("Selection & Path")) {
        ImGui::Text("Panel : contour %d  anchor %d  (%s)  marquee %d",
                    editor_.GetSelectedContour(),
                    editor_.GetSelectedAnchor(),
                    hitPartName(editor_.GetSelectedPart()),
                    (int)editor_.GetSelectedAnchors().size());
        ImGui::Text("Canvas: contour %d  anchor %d  (%s)  marquee %d",
                    canvasEditor_.GetSelectedContour(),
                    canvasEditor_.GetSelectedAnchor(),
                    hitPartName(canvasEditor_.GetSelectedPart()),
                    (int)canvasEditor_.GetSelectedAnchors().size());
        ImGui::Text("hovered %d  active %d  mouse %d  keys %d",
                    lastResult_.hovered, lastResult_.active,
                    lastResult_.wantsMouseCapture, lastResult_.wantsKeyboardCapture);
        ImGui::Separator();
        ImGui::Text("Contours: %d   Anchors: %d",
                    (int)path_.contours.size(), (int)path_.totalAnchorCount());
        for (int ci = 0; ci < (int)path_.contours.size(); ++ci) {
            const auto& contour = path_.contours[(size_t)ci];
            ImGui::Text("Contour %d — %d anchors, %s", ci + 1,
                        (int)contour.anchors.size(),
                        contour.closed ? "closed" : "open");
        }
    }

    // ---- Shortcuts ----------------------------------------------------------------
    if (ImGui::CollapsingHeader("Shortcuts")) {
        ImGui::BulletText("Pen: click corners, click-drag curves; click first\n"
                          "anchor to close; Enter finishes; N starts a contour.");
        ImGui::BulletText("Select: drag anchors/handles; drag empty canvas to\n"
                          "marquee-select; Shift adds; Delete removes selection.");
        ImGui::BulletText("Double-click anchor: Corner > Smooth > Free.");
        ImGui::BulletText("Right-click: Reverse / Set Start / Break contour.");
        ImGui::BulletText("Space repositions while placing; Alt breaks handles;\n"
                          "Shift constrains; Ctrl inverts grid snap.");
    }

    // ---- Editor canvas (fills the rest of the panel) ---------------------------
    ImGui::SeparatorText("Edit");
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    editorConfig_.canvasSize.x = avail.x;
    editorConfig_.canvasSize.y = std::max(240.f, avail.y);
    lastResult_ = editor_.Draw("##editor", path_, editorConfig_);

    ImGui::End();
}

void ofApp::seedPath() {
    path_.clear();

    // Contour 1 — open S-curve with mixed handle modes.
    {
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

        ImVectorEditor::Contour contour;
        contour.anchors = { a, b, c };
        path_.contours.push_back(contour);
    }

    // Contour 2 — closed diamond (corner anchors), shows start point + direction
    // and gives the marquee something to grab.
    {
        ImVectorEditor::Contour contour;
        contour.closed = true;
        const ImVec2 centre(120.f, 240.f);
        const ImVec2 pts[4] = {
            { centre.x,        centre.y - 60.f },
            { centre.x + 60.f, centre.y        },
            { centre.x,        centre.y + 60.f },
            { centre.x - 60.f, centre.y        },
        };
        for (const ImVec2& p : pts) {
            ImVectorEditor::Anchor a;
            a.position = p;
            contour.anchors.push_back(a);
        }
        path_.contours.push_back(contour);
    }
}
