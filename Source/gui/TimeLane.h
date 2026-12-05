#pragma once
#include "Widgets.h"
#include "../dsp/LaneNodes.h"

class GlisAudioProcessor;

namespace glis::ui
{
/** The TIME LANE panel. In FULL: lanes picked on the left (ALL, FAST, SLOW, STOP, REVERSE, CHOPS, PADS), each edited on
    its own while the others stay faint behind it. In SIMPLE it becomes PATTERN: a shape picker, the GRID, a read-only
    picture of the speed and the clickable chop steps. Every effect has its own colour, the same everywhere. */
class TimeLane final : public juce::Component, public juce::TooltipClient
{
public:
    explicit TimeLane (GlisAudioProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void update();

    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    juce::String getTooltip() override;

    /** The lane being edited: 0 ALL, 1 FAST, 2 SLOW, 3 STOP, 4 REVERSE, 5 CHOPS, 6 PADS. */
    enum Lane { laneAll = 0, laneFast, laneSlow, laneStop, laneRev, laneChops, lanePads, numLanes };
    void setEditLane (int lane);
    int getEditLane() const { return editLane; }
    /** SIMPLE shows PATTERN: no lane picker, nothing to drag on the speed, just shapes, GRID and steps. */
    void setSimple (bool s);
    bool isSimple() const { return simple; }
    /** ZOOM: 0 shows the whole pattern, or 1, 2 or 4 bars at a time. */
    void setZoom (int bars);

    /** The cell a chop step shows in first, in this panel's coordinates (it follows the GRID). */
    juce::Rectangle<float> stepCell (int cell) const;
    /** Where node i of the lane being edited sits, in this panel's coordinates. */
    juce::Point<float> nodePos (int i) const;
    /** Where a point of the pattern (0..1) is across the panel. */
    float xOf (double t) const { return tToX (t); }
    /** One line on the lane being edited, for the info bar. */
    juce::String editHint() const;

    /** Where the graph and the chop steps sit, in this panel's coordinates (they move with the view). */
    float gx = 116.0f, gw = 842.0f, gy = 42.0f, gh = 118.0f, cy = 168.0f, ch = 26.0f;

    enum class Tool { nodes, draw, line, curve };
    void setTool (Tool t);

    static juce::Colour laneColour (int lane);
    static const char* laneName (int lane);

private:
    float tToX (double t) const { return gx + gw * (float) ((t - v0) / vl); }
    double xToT (float x) const { return juce::jlimit (0.0, 1.0, v0 + vl * (double) ((x - gx) / gw)); }
    float uToY (float u) const { return gy + gh * (1.0f - u); }
    float yToU (float y) const { return juce::jlimit (0.0f, 1.0f, 1.0f - (y - gy) / gh); }
    bool fxEdit() const { return editLane >= laneFast && editLane <= laneRev; }
    bool nodesEdit() const { return ! simple && editLane <= laneRev; }
    int xToCell (float x) const;
    int cells() const { return juce::jmax (1, shownCells); }
    float cellW() const;
    int stepOfCell (int cell) const;
    /** The spacing nodes snap to: the GRID, or 1/32 of the pattern on AUTO. */
    double snapFrac() const;
    double snapT (double t, bool free) const;
    float snapU (float u, bool free) const;
    void layout();
    void shapesMenu (juce::Component& target);
    void laneMenu (juce::Point<float> pos);
    void padRowMenu (int row);
    bool inGraph (juce::Point<float> p) const { return p.x >= gx - 6 && p.x <= gx + gw + 6 && p.y >= gy - 6 && p.y <= gy + gh + 6; }
    juce::Rectangle<float> stepsArea() const;
    bool inSteps (juce::Point<float> p) const { return stepsArea().contains (p); }
    int columnAt (juce::Point<float> p) const;
    juce::Rectangle<float> columnButton (int lane) const;
    void stepMenu (int step);
    // pad rows (PADS lane)
    int padSteps() const;
    int padRowAt (float y) const;
    int padStepAt (float x) const;
    juce::Rectangle<float> padCell (int row, int step) const;

    // the lane being edited, as nodes, and what it means
    juce::String valueText (float u) const;
    float valueOf (float u) const;                  // a node's height as the speed (ALL) or the lane's amount
    float editU (double t) const;                   // the edited lane's height along the pattern
    float editUOf (const LaneNodes& L, double t) const;
    float speedAt (double t) const;                 // what plays: ALL with every lane on top
    LaneNodes readEdit() const;
    void writeEdit (const LaneNodes& L);
    void showEdit (const LaneNodes& L);
    juce::Colour nodeColour (float u) const;

    // nodes
    int hitNode (juce::Point<float> p) const;
    int hitBend (juce::Point<float> p) const;
    juce::Point<float> bendHandle (int i) const;
    bool showBends() const { return shownGlide > 0 && shown.n > 1; }
    void push (const LaneNodes& L);
    int addNode (LaneNodes& L, double t, float u) const;
    void deleteNode (int i);
    void straighten (int i);
    void paintCells (double fromT, float fromU, double toT, float toU);
    void simplifyRange (LaneNodes& L, double t0, double t1) const;
    void clearEdit();
    void flipEdit();

    // painting
    void paintColumn (juce::Graphics&);
    void paintRuler (juce::Graphics&, float top, float bottom);
    void paintSpeed (juce::Graphics&, bool main);
    void paintFxLanes (juce::Graphics&);
    void paintNodes (juce::Graphics&);
    void paintSteps (juce::Graphics&);
    void paintPads (juce::Graphics&);
    void paintFooter (juce::Graphics&);
    void paintPlayhead (juce::Graphics&);

    GlisAudioProcessor& proc;
    juce::TextButton nodesButton { "NODES" }, draw { "DRAW" }, line { "LINE" }, curve { "CURVE" },
                     clear { "CLEAR" }, flip { "FLIP" }, shapesButton { "SHAPES" }, dragMidi { "DRAG MIDI" };
    juce::TextButton shapePrev { "<" }, shapeNext { ">" }, shapeName { "Your own lane" };
    std::array<juce::TextButton, 4> zoomButtons;
    ChoiceChips motion, grid;
    ParamToggle catchUp;
    LockButton laneLock, chopLock;
    Tool tool = Tool::nodes;
    int editLane = laneAll;
    bool simple = false;
    int zoomBars = 0;
    double v0 = 0.0, vl = 1.0;

    // dragging
    enum class Drag { none, node, bend, paint, line, chops, pads };
    Drag drag = Drag::none;
    LaneNodes before, work;       // the lane when the drag began, and as it is now
    int dragNode = -1, lastAdded = -1;
    juce::uint32 lastAddedAt = 0;
    double dragFromT = 0.0, lastT = 0.0;
    float dragFromU = 0.0f, lastU = 0.0f, bendFrom = 0.0f, bendSign = 1.0f;
    juce::Point<float> dragStart, dragNow;
    double paintLo = 1.0, paintHi = 0.0;
    int paintKind = -1, lastCell = -1;   // dragging across chop steps paints this kind
    int padRow = -1, lastPadStep = -1;
    bool padPaintOn = false;
    int hoverNode = -1, hoverBend = -1, hoverStep = -1, hoverColumn = -1, hoverPadRow = -1, hoverPadStep = -1;
    juce::Point<float> hoverPos { -1.0f, -1.0f };
    juce::String dragNote;
    juce::uint32 dragNoteUntil = 0;

    // what's drawn
    LaneNodes shown;                                  // the lane being edited
    LaneNodes shownAll;                               // ALL
    std::array<LaneNodes, kNumFxLanes> shownFx {};    // FAST, SLOW, STOP, REVERSE
    std::array<int, kMaxSteps> shownChop {};
    std::array<std::array<bool, kPadRowSteps>, kNumMoves> shownPad {};
    std::array<bool, kNumMoves> shownPadOn {};
    int shownChopLen = kNumSteps, shownShape = -2;
    float shownPhase = -1.0f, shownSpeed = 0.0f;
    int shownPattern = -1, shownLong = -1, shownBars = 2, shownGlide = -1, shownNum = 4, shownDen = 4, shownGrid = -1, shownCells = kNumSteps;
    float shownCellFrac = 1.0f / (float) kNumSteps;
    double shownPatternQ = 8.0;
    std::array<float, 256> wave {};   // the output's level across the pattern, for the backdrop

    // the moves, shown on the lane while they play
    struct MoveTrail { float from = -1.0f, to = -1.0f, fade = 0.0f; bool on = false; };
    std::array<MoveTrail, kNumMoves> trails {};
};
} // namespace glis::ui
