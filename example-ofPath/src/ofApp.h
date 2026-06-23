#pragma once

#include "ofMain.h"
#include "ofxImGui.h"
#include "ofxVectorEditor.h"

// ---------------------------------------------------------------------------
// example-ofPath — the ofPath-first workflow
//
//   ImVectorEditor::PathDocument  doc        layered ofPaths, drawn natively
//   ImVectorEditor::PathEditor    editor     binds the active layer's ofPath
//
// The OF window renders the document with plain ofPath::draw(); the "Editor"
// ImGui window edits the active layer through PathEditor (edits write back to
// the bound ofPath every change). The "Layers" window manages the document.
// The seed art includes ofPath::arc — imported as cubics, so arcs round-trip.
// ---------------------------------------------------------------------------

class ofApp : public ofBaseApp {
public:
    void setup() override;
    void update() override;
    void draw() override;

private:
    void seedDocument();
    void bindActiveLayer();
    void drawEditorWindow();
    void drawLayersWindow();
    void openSvgDialog();

    ofxImGui::Gui gui_;
    ImVectorEditor::PathDocument doc_;
    ImVectorEditor::PathEditor pathEditor_;
    int boundLayer_ = -1;
    int editCount_ = 0;
};
