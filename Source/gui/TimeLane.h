#pragma once
#include "Widgets.h"
#include "../dsp/LaneNodes.h"

class GlisAudioProcessor;

namespace glis::ui
{
/** The TIME LANE panel: nodes that set how fast your track plays across the pattern, and chops on the steps
    under it. Every effect has its own colour, the same on the lane, the steps, the legend and the pads. */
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
    juce::String getTooltip() override;

    /** The cell a chop step shows in first, in this panel's coordinates (it follows the GRID). */
    juce::Rectangle<float> stepCell (int step) const;
    /** Where node i of the lane sits, in this panel's coordinates. */
    juce::Point<float> nodePos (int i) const;

    /** Where the graph and the chop steps sit, in this panel's coordinates. */
    static constexpr float gx = 54.0f, gw = 900.0f, gy = 40.0f, gh = 94.0f, cy = 142.0f, ch = 38.0f;

    enum class Tool { nodes, draw, line, curve };
    void setTool (Tool t);

private:
    float tToX (double t) const { return gx + gw * (float) t; }
    double xToT (float x) const { return juce::jlimit (0.0, 1.0, (double) ((x - gx) / gw)); }
    float uToY (float u) const { return gy + gh * (1.0f - u); }
    float yToU (float y) const { return juce::jlimit (0.0f, 1.0f, 1.0f - (y - gy) / gh); }
    int xToStep (float x) const { return xToCell (x) % kNumSteps; }
    int xToCell (float x) const;
    int cells() const { return juce::jmax (1, shownCells); }
    float cellW() const;
    /** The spacing nodes snap to: the GRID, or 1/32 of the pattern on AUTO. */
    double snapFrac() const;
    double snapT (double t, bool free) const;
    float snapU (float u, bool free) const;
    void shapesMenu();
    void laneMenu (juce::Point<float> pos);
    bool inGraph (juce::Point<float> p) const { return p.x >= gx - 6 && p.x <= gx + gw + 6 && p.y >= gy - 6 && p.y <= gy + gh + 6; }
    bool inSteps (juce::Point<float> p) const { return p.x >= gx && p.x <= gx + gw && p.y >= cy && p.y <= cy + ch; }
    void stepMenu (int step);

    // nodes
    int hitNode (juce::Point<float> p) const;
    int hitBend (juce::Point<float> p) const;
    juce::Point<float> bendHandle (int i) const;
    bool showBends() const { return shownGlide > 0 && shown.n > 1; }
    float speedAt (double t) const { return nodeSpeedAt (shown, shownGlide > 0, t); }
    void push (const LaneNodes& L);
    int addNode (LaneNodes& L, double t, float u) const;
    void deleteNode (int i);
    void straighten (int i);
    void paintCells (double fromT, float fromU, double toT, float toU);
    void simplifyRange (LaneNodes& L, double t0, double t1) const;

    GlisAudioProcessor& proc;
    juce::TextButton nodesButton { "NODES" }, draw { "DRAW" }, line { "LINE" }, curve { "CURVE" },
                     clear { "CLEAR" }, flip { "FLIP" }, shapesButton { "SHAPES" };
    ChoiceChips motion, grid;
    ParamToggle catchUp;
    LockButton laneLock, chopLock;
    Tool tool = Tool::nodes;

    // dragging
    enum class Drag { none, node, bend, paint, line, chops };
    Drag drag = Drag::none;
    LaneNodes before, work;       // the lane when the drag began, and as it is now
    int dragNode = -1, lastAdded = -1;
    juce::uint32 lastAddedAt = 0;
    double dragFromT = 0.0, lastT = 0.0;
    float dragFromU = 0.0f, lastU = 0.0f, bendFrom = 0.0f, bendSign = 1.0f;
    juce::Point<float> dragStart, dragNow;
    double paintLo = 1.0, paintHi = 0.0;
    int paintKind = -1, lastCell = -1;   // dragging across chop steps paints this kind
    int hoverNode = -1, hoverBend = -1, hoverStep = -1;   // hoverStep is a cell: over 32 cells, the steps play again
    juce::Point<float> hoverPos { -1.0f, -1.0f };

    // what's drawn
    LaneNodes shown;
    std::array<int, kNumSteps> shownChop {};
    float shownPhase = -1.0f, shownSpeed = 0.0f;
    int shownPattern = -1, shownGlide = -1, shownNum = 4, shownDen = 4, shownGrid = -1, shownCells = kNumSteps;
    float shownCellFrac = 1.0f / (float) kNumSteps;
    std::array<float, 256> wave {};   // the output's level across the pattern, for the backdrop

    // the moves, shown on the lane while they play
    struct MoveTrail { float from = -1.0f, to = -1.0f, fade = 0.0f; bool on = false; };
    std::array<MoveTrail, kNumMoves> trails {};
};
} // namespace glis::ui
