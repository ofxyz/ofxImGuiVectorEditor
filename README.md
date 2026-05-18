# ofxImGuiVectorEditor

`ofxImGuiVectorEditor` packages a small, generic `ImVectorEditor` path editor
widget for openFrameworks projects. The core widget follows the ImPlot /
ImNodes / ImGuizmo style: reusable immediate-mode types live in the
`ImVectorEditor` namespace, while the addon provides OF packaging and examples.

- Pen tool: click to place corners, click-drag to create mirrored handles.
  The editor does not draw a passive rubber-band line; only click-dragged
  curve creation is previewed.
- Close path: click the first anchor after at least three anchors.
- Finish/cancel: press Enter to commit an open path, Escape to cancel while
  drawing. A closed path is treated as complete; the next Pen click starts a
  new path in the same document.
- Direct edit: switch to Select and drag anchors or handles.
- Host transforms: compose canvas pan/zoom with object translation, rotation,
  and scale through `Config::transform`.

## Basic Use

```cpp
#include "ofxImGui.h"
#include "ofxImGuiVectorEditor.h"

ofxImGui::Gui gui;
ImVectorEditor::Editor editor;
ImVectorEditor::Path path;
ImVectorEditor::Config config;

void ofApp::draw() {
    gui.begin();
    ImGui::Begin("Vector Editor");

    config.tool = ImVectorEditor::Tool::Pen;
    config.canvasSize = ImVec2(800, 500);
    auto result = editor.Draw("##editor", path, config);

    if (result.changed) {
        // Convert or consume `path` in your host application.
    }

    ImGui::End();
    gui.end();
}
```

## Coordinate Model

Path anchors are stored in local path space. `Config::transform` maps that local
space into the ImGui canvas:

1. Apply `objectScale`.
2. Apply `objectRotationRadians`.
3. Apply `objectTranslation`.
4. Apply canvas `zoom`.
5. Apply canvas `pan`.

This split is intentional: object transforms belong to the host application,
while anchor and handle edits belong to the vector editor.

## ImGuizmo Compatibility

The widget does not depend on ImGuizmo, but it is designed to compose with it.
Use ImGuizmo for object transforms and feed the resulting values into
`Config::transform`. Use the capture flags to decide who receives pointer input:

```cpp
auto result = editor.Draw("##editor", path, config);

if (!editor.WantsMouseCapture()) {
    // Safe for the host to route mouse input to ImGuizmo.
}
```

Recommended host behavior:

- Let ImGuizmo translate, rotate, and scale the object.
- Let `ofxImGuiVectorEditor` edit local path anchors and handles.
- Do not run object gizmo manipulation for the same pointer event when
  `WantsMouseCapture()` is true.
- Treat `WantsKeyboardCapture()` as a signal that Enter, Escape, Backspace, and
  Delete are currently meaningful to the vector editor.

## Example

Run `example-basic` to test the generic widget API. It demonstrates pen drawing,
direct anchor/handle editing, transform controls, capture flags, and keyboard
shortcuts.

## Current Scope

This addon intentionally does not include SVG import/export, layer management,
boolean operations, gradients, text tools, or `ofxBapp` adapters yet. Those can
be built on top of the generic path model after the core editing behavior feels
right.
