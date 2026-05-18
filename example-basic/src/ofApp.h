#pragma once

#include "ofMain.h"
#include "ofxImGui.h"
#include "ofxImGuiVectorEditor.h"

// ---------------------------------------------------------------------------
// example-basic — ofxImGuiVectorEditor + ofxImGui::Viewport
//
// Layout
//   Left panel  "Canvas"  – OF background; renders the live ofPath.
//                           Scroll to zoom, middle-drag to pan.
//                           ofxImGui::Viewport tracks this area so input
//                           only fires when no ImGui window is under the mouse.
//
//   Right panel "Editor"  – ImVectorEditor::Editor (pen / select tools),
//                           style controls, live anchor data.
//
// Both panels share editorConfig_.transform, so pan/zoom is always in sync:
// scrolling in the Canvas zooms the Editor canvas too, and vice-versa.
// ---------------------------------------------------------------------------

class ofApp : public ofBaseApp {
public:
    void setup() override;
    void draw()  override;

private:
    void   seedPath();
    ofPath toOfPath()        const;  // ImVectorEditor::Path → ofPath (screen coords)
    void   handleCanvasInput();      // scroll-zoom + middle-drag-pan for the Canvas

    ofxImGui::Gui      gui_;
    ofxImGui::Viewport vp_;          // monitors the Canvas panel — no camera (identity)

    ImVectorEditor::Editor editor_;
    ImVectorEditor::Path   path_;
    ImVectorEditor::Config editorConfig_;

    // Canvas content-area origin captured each frame; used by toOfPath() and
    // by handleCanvasInput() to centre zoom on the mouse.
    ImVec2      canvasOrigin_     = {};
    ofRectangle canvasRect_;         // content rect for glScissor clipping

    ofFloatColor strokeColor_     = { 1.f, 0.78f, 0.f };
    float        strokeWidth_     = 3.f;
    bool         dockspaceBuilt_  = false;
};
