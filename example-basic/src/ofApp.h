#pragma once

#include "ofMain.h"
#include "ofxImGui.h"
#include "ofxVectorEditor.h"

// ---------------------------------------------------------------------------
// example-basic — ofxVectorEditor feature showcase
//
// Layout
//   Left panel  "Canvas"  – OF background renders the live ofPath, with a
//                           transparent editor overlay on top: edit directly
//                           over the native stroke. Scroll to zoom,
//                           middle-drag to pan.
//
//   Right panel "Editor"  – a second ImVectorEditor::Editor over the same
//                           path, plus collapsible sections covering every
//                           Config / Style / Transform option, selection
//                           introspection, and shortcut help.
//
// Both editors share one Path and editorConfig_.transform, so edits and
// pan/zoom stay in sync between the two views (each Editor instance keeps
// its own selection/drag state).
// ---------------------------------------------------------------------------

class ofApp : public ofBaseApp {
public:
    void setup() override;
    void draw()  override;

private:
    void   seedPath();
    ofPath toOfPath()        const;  // ImVectorEditor::Path → ofPath (screen coords)
    void   handleCanvasInput();      // scroll-zoom + middle-drag-pan for the Canvas
    void   drawEditorPanel();

    ofxImGui::Gui gui_;

    ImVectorEditor::Editor editor_;        // right "Editor" panel
    ImVectorEditor::Editor canvasEditor_;  // overlay on the "Canvas" panel
    ImVectorEditor::Path   path_;
    ImVectorEditor::Config editorConfig_;
    ImVectorEditor::Result lastResult_;

    // Canvas content-area origin captured each frame; used by toOfPath() and
    // by handleCanvasInput() to centre zoom on the mouse.
    ImVec2      canvasOrigin_     = {};
    ofRectangle canvasRect_;         // content rect for glScissor clipping

    ofFloatColor strokeColor_     = { 1.f, 0.78f, 0.f };
    float        strokeWidth_     = 3.f;
    float        objectRotDeg_    = 0.f;   // mirrors transform.objectRotationRadians
    bool         uniformScale_    = true;
    bool         dockspaceBuilt_  = false;
};
