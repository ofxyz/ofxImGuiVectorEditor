#pragma once



#include "imgui.h"



#include <string>

#include <utility>

#include <vector>

// openFrameworks integration: when ofPath.h is reachable (always true inside an
// OF project) Path gains loadOfPath()/toOfPath() and the ofPath helpers below
// become available. Outside OF the file compiles as the pure ImGui widget.
// Define IM_VECTOR_EDITOR_NO_OFPATH to force the pure build.
#if !defined(IM_VECTOR_EDITOR_NO_OFPATH) && defined(__has_include)
#  if __has_include("ofPath.h")
#    define IM_VECTOR_EDITOR_OFPATH 1
#  endif
#endif

#if defined(IM_VECTOR_EDITOR_OFPATH)
#  include "ofPath.h"
#  include <functional>
#endif



namespace ImVectorEditor {



enum class Tool {

    Select,        ///< Whole-path / entity selection (app-level when not editing anchors).

    DirectSelect,  ///< Anchor and handle editing (Illustrator white arrow).

    Pen,

    PenAdd,        ///< Insert anchors on segments only.

    PenRemove,     ///< Delete anchors only.

    Pencil,        ///< Freehand stroke.

};

inline bool isPenFamilyTool(Tool tool) {
    return tool == Tool::Pen || tool == Tool::PenAdd || tool == Tool::PenRemove;
}

inline bool isAnchorEditTool(Tool tool) {
    return tool == Tool::DirectSelect || isPenFamilyTool(tool) || tool == Tool::Pencil;
}

enum class HitPart {

    None,

    Anchor,

    HandleIn,

    HandleOut,

    Segment,

};



enum class HandleMode {

    Corner,

    Mirrored,

    Free,

};



/// Marker shape used for on-curve anchors and off-curve handles.

enum class MarkerShape {

    Circle,

    Square,

    Diamond,

    Triangle,

};



struct Anchor {

    ImVec2 position = ImVec2(0.0f, 0.0f);

    ImVec2 handleIn = ImVec2(0.0f, 0.0f);

    ImVec2 handleOut = ImVec2(0.0f, 0.0f);

    bool hasHandleIn = false;

    bool hasHandleOut = false;

    HandleMode handleMode = HandleMode::Corner;

};



/// One contour (RoboFont-style subpath): open or closed bezier outline.

struct Contour {

    std::vector<Anchor> anchors;

    bool closed = false;

    /// Index of the on-curve start point (direction arrow / UFO start point).

    int startAnchor = 0;



    bool empty() const { return anchors.empty(); }

    void clear() {

        anchors.clear();

        closed = false;

        startAnchor = 0;

    }

};



struct Path {

    std::vector<Contour> contours;



    bool empty() const {

        for (const auto& c : contours)

            if (!c.empty()) return false;

        return true;

    }

    void clear() { contours.clear(); }



    size_t totalAnchorCount() const {

        size_t n = 0;

        for (const auto& c : contours) n += c.anchors.size();

        return n;

    }



    /// True when at least one contour has drawable geometry.

    bool hasDrawableGeometry() const {

        for (const auto& c : contours) {

            if (c.closed && c.anchors.size() >= 3) return true;

            if (c.anchors.size() >= 2) return true;

        }

        return false;

    }



    Contour& appendContour() {

        contours.emplace_back();

        return contours.back();

    }

#if defined(IM_VECTOR_EDITOR_OFPATH)
    /// Replace contents from an ofPath. Lines and cubics map 1:1, quads are
    /// promoted to cubics, arcs are approximated with cubic segments
    /// (<= 90 degrees each) — any ofPath imports.
    void loadOfPath(const ofPath& src);

    /// Append ofPath commands as additional contours, keeping existing ones.
    void appendOfPath(const ofPath& src);

    /// Convert to an ofPath (moveTo/lineTo/bezierTo/close commands only).
    ofPath toOfPath() const;
    void toOfPath(ofPath& out) const;
#endif

};

/// Place mirrored bezier handles on @p contour[@p index] from neighbour tangents.
void smoothAnchor(Contour& contour, int index);

/// Smooth every anchor in @p path (Mirrored handle mode).
void smoothPath(Path& path);



// Host-provided transform state. Points are stored in path-local coordinates.

// The editor composes object transform first, then canvas pan/zoom.

struct Transform {

    ImVec2 pan = ImVec2(0.0f, 0.0f);

    float zoom = 1.0f;

    ImVec2 objectTranslation = ImVec2(0.0f, 0.0f);

    float objectRotationRadians = 0.0f;

    ImVec2 objectScale = ImVec2(1.0f, 1.0f);



    ImVec2 LocalToCanvas(const ImVec2& local) const;

    ImVec2 CanvasToLocal(const ImVec2& canvas) const;

};



struct Style {

    ImU32 backgroundColor = IM_COL32(31, 34, 42, 255);

    ImU32 gridColor = IM_COL32(255, 255, 255, 22);

    ImU32 pathColor = IM_COL32(245, 245, 245, 255);

    ImU32 previewColor = IM_COL32(245, 245, 245, 120);

    ImU32 anchorColor = IM_COL32(255, 255, 255, 255);

    ImU32 anchorSelectedColor = IM_COL32(255, 190, 84, 255);

    ImU32 handleColor = IM_COL32(112, 174, 255, 255);

    ImU32 handleLineColor = IM_COL32(112, 174, 255, 130);

    ImU32 closeTargetColor = IM_COL32(120, 240, 160, 255);

    ImU32 insertTargetColor = IM_COL32(100, 210, 255, 255);

    ImU32 deleteTargetColor = IM_COL32(255, 90, 90, 255);

    ImU32 contourStartColor = IM_COL32(255, 120, 200, 255);

    ImU32 contourDirColor = IM_COL32(255, 120, 200, 200);

    float pathThickness = 2.0f;

    float handleLineThickness = 1.0f;

    float anchorRadius = 5.0f;

    float handleRadius = 3.5f;

    float hitRadius = 9.0f;

    float gridStep = 32.0f;

    ImU32 marqueeFillColor = IM_COL32(100, 180, 255, 30);

    ImU32 marqueeStrokeColor = IM_COL32(100, 180, 255, 200);

    // RoboFont-style point shapes, chosen per anchor from its handle state:

    //   no handles → corner, one handle → tangent, mirrored → smooth,

    //   free (both handles, unlinked) → free.

    MarkerShape smoothAnchorShape = MarkerShape::Circle;

    MarkerShape cornerAnchorShape = MarkerShape::Square;

    MarkerShape tangentAnchorShape = MarkerShape::Triangle;

    MarkerShape freeAnchorShape = MarkerShape::Diamond;

    MarkerShape handleShape = MarkerShape::Circle;

};



struct Config {

    ImVec2 canvasSize = ImVec2(0.0f, 360.0f);

    Tool tool = Tool::DirectSelect;

    Transform transform;

    Style style;

    bool showGrid = true;

    /// Snap anchors to the grid while placing (pen) or moving (select) them.

    /// Holding Ctrl/Cmd temporarily inverts this, IcoMoon-style.

    bool snapToGrid = false;

    /// Grid step used for snapping, in path-local units. 0 = use style.gridStep.

    float snapStep = 0.0f;

    bool allowKeyboardShortcuts = true;

    bool readOnly = false;

    /// Shift while dragging handles snaps direction to 90° steps; shift while moving

    /// an anchor locks to horizontal or vertical.

    bool constrainWithShift = true;

};



struct Result {

    bool changed = false;

    bool committed = false;

    bool canceled = false;

    bool pathClosed = false;

    bool hovered = false;

    bool active = false;

    bool wantsMouseCapture = false;

    bool wantsKeyboardCapture = false;

};



/// Reverse winding of a contour (swap handle roles).

void reverseContour(Contour& contour);



/// Rotate closed/open contour so @p anchorIdx becomes the start point.

void setContourStartPoint(Contour& contour, int anchorIdx);



/// Split a contour at @p anchorIdx into two open contours.

void breakContourAt(Path& path, int contourIdx, int anchorIdx);

#if defined(IM_VECTOR_EDITOR_OFPATH)

/// Squared distance from point @p p to segment @p a - @p b.
float distSqPointSegment(glm::vec2 p, glm::vec2 a, glm::vec2 b);

/// Point on a cubic bezier at parameter @p t.
glm::vec2 cubicPoint(const glm::vec2& p0, const glm::vec2& p1,
                     const glm::vec2& p2, const glm::vec2& p3, float t);

/// Squared distance from (x, y) to the nearest point on @p path.
float distSqToPath(const ofPath& path, float x, float y);

/// True if (x, y) lies inside the filled region of @p path (even-odd over
/// tessellated outlines). Open / unfilled hairlines return false.
bool pathContainsPoint(const ofPath& path, float x, float y);

/// Bounding-box test between @p path and the given rect.
bool pathIntersectsRect(const ofPath& path, float rx0, float ry0, float rx1, float ry1);

/// Free-function equivalents of Path::loadOfPath / Path::toOfPath.
void loadAnchorsFromPath(const ofPath& src, Path& out);
void ofPathFromEditorPath(const Path& src, ofPath& out);

/// Tessellate @p path to ImDrawList segments via @p toScreen (path space -> screen px).
void drawPathOnDrawList(const ofPath& path, ImDrawList* dl, ImU32 col, float thickness,
                        const std::function<ImVec2(float x, float y)>& toScreen);

#endif // IM_VECTOR_EDITOR_OFPATH



class Editor {

public:

    Result Draw(const char* id, Path& path, const Config& config = Config());



    bool IsHovered() const { return hovered_; }

    bool IsActive() const { return active_; }

    bool WantsMouseCapture() const { return wantsMouseCapture_; }

    bool WantsKeyboardCapture() const { return wantsKeyboardCapture_; }

    bool IsPenActive() const { return penActive_; }

    bool EscapeHandledThisFrame() const { return escapeHandledThisFrame_; }



    void ClearSelection();

    int GetSelectedContour() const { return selectedContour_; }

    int GetSelectedAnchor() const { return selectedAnchor_; }

    HitPart GetSelectedPart() const { return selectedPart_; }

    /// (contour, anchor) pairs selected via the Select-tool marquee / shift-click.

    const std::vector<std::pair<int, int>>& GetSelectedAnchors() const { return multiSelected_; }



    /// Finish the open contour currently being drawn with the pen (Enter key).

    void FinishPenContour();



    /// Begin a new empty contour for the next pen click.

    void StartNewContour(Path& path);

    /// Cancel in-progress pen/pencil gestures and clear anchor selection.

    void ResetInteractionState();



private:

    struct Hit {

        int contour = -1;

        int anchor = -1;

        int segment = -1;

        float segmentT = 0.0f;

        HitPart part = HitPart::None;

        float distance = 0.0f;

    };



    Contour* contourAt(Path& path, int ci);

    const Contour* contourAt(const Path& path, int ci) const;



    Hit HitTest(const Path& path, const Config& config, const ImVec2& canvasOrigin,

                const ImVec2& mouseScreen) const;

    Hit HitTestSegments(const Contour& contour, const Config& config,

                        const ImVec2& canvasOrigin, const ImVec2& mouseScreen,

                        const Hit& anchorHit, int contourIdx) const;

    void InsertAnchorOnSegment(Contour& contour, const Hit& segmentHit) const;

    ImVec2 LocalToScreen(const Config& config, const ImVec2& canvasOrigin,

                         const ImVec2& local) const;

    ImVec2 ScreenToLocal(const Config& config, const ImVec2& canvasOrigin,

                         const ImVec2& screen) const;



    void DrawGrid(ImDrawList* drawList, const ImVec2& origin, const ImVec2& size,

                  const Config& config) const;

    void DrawContour(ImDrawList* drawList, const Contour& contour, const Config& config,

                     const ImVec2& canvasOrigin, bool previewLastSegment) const;

    void DrawControls(ImDrawList* drawList, const Path& path, const Config& config,

                      const ImVec2& canvasOrigin, const Hit& hoveredHit) const;

    void DrawContourDirection(ImDrawList* drawList, const Contour& contour,

                              const Config& config, const ImVec2& canvasOrigin) const;

    void DrawContextMenu(Path& path, const Hit& hoveredHit, Result& result);



    bool HandleKeyboard(Path& path, const Config& config, Result& result);

    bool HandleMouse(Path& path, const Config& config, const ImVec2& canvasOrigin,

                     const Hit& hoveredHit, const Hit& segmentHit, Result& result);

    void beginPostCloseHandleDrag(Contour& contour, int contourIdx, Result& result);

    bool isMultiSelected(int ci, int ai) const;

    void removeFromMultiSelection(int ci, int ai);

    void applyMarqueeSelection(const Path& path, bool additive);

    void deleteMultiSelectedAnchors(Path& path);

    void DrawMarquee(ImDrawList* drawList, const Config& config,

                     const ImVec2& canvasOrigin) const;

    void commitPencilStroke(Path& path, Result& result);

    bool isPenFamilyTool(Tool tool) const;

    bool isAnchorEditTool(Tool tool) const;



    Tool lastTool_ = Tool::DirectSelect;

    int selectedContour_ = -1;

    int selectedAnchor_ = -1;

    HitPart selectedPart_ = HitPart::None;

    bool dragging_ = false;

    bool penActive_ = false;

    int penContour_ = -1;

    bool newAnchorDrag_ = false;

    bool postCloseHandleDrag_ = false;

    bool postCloseSkipRelease_ = false;

    bool escapeHandledThisFrame_ = false;

    ImVec2 dragStartLocal_ = ImVec2(0.0f, 0.0f);

    /// Mouse position in path-local space at press; used so click-select does not
    /// jump the anchor to the click offset within the hit radius.
    ImVec2 dragMouseStartLocal_ = ImVec2(0.0f, 0.0f);

    /// Handle offset at press (HandleIn / HandleOut), for delta-based handle drags.
    ImVec2 dragHandleStartLocal_ = ImVec2(0.0f, 0.0f);

    std::vector<std::pair<int, int>> multiSelected_;

    bool marqueePending_ = false;

    bool marqueeActive_ = false;

    ImVec2 marqueeStartLocal_ = ImVec2(0.0f, 0.0f);

    ImVec2 marqueeEndLocal_ = ImVec2(0.0f, 0.0f);



    bool hovered_ = false;

    bool active_ = false;

    bool wantsMouseCapture_ = false;

    bool wantsKeyboardCapture_ = false;



    int penDeleteHoverContour_ = -1;

    int penDeleteHoverAnchor_ = -1;

    Hit penInsertHit_ {};

    bool pencilActive_ = false;

    int pencilContour_ = -1;

    std::vector<ImVec2> pencilPoints_;

};



} // namespace ImVectorEditor


