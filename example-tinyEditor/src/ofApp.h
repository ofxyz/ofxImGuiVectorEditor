#pragma once

#include "ofMain.h"
#include "ofxImGui.h"
#include "ofxVectorEditor.h"

/// ImGui-only path sketch for 2D geometry
class ofApp : public ofBaseApp {
public:
    void setup()  override;
    void update() override;
    void draw()   override;
    void dragEvent(ofDragInfo info) override;

private:
    void seedDocument();
    void bindActiveLayer();
    void drawUi();
    void openSvg();
    void saveSvgAs();

    ofxImGui::Gui gui_;
    ImVectorEditor::PathDocument doc_;
    ImVectorEditor::PathEditor pathEditor_;
    int boundLayer_ = -1;
    std::string status_;
};
