#pragma once
#include "Widgets.h"

class GlisAudioProcessor;

namespace glis::ui
{
/** The TIME LANE panel: draw how fast your track plays across the pattern, and drop chops on the 32 steps under it. */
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

    /** Where the graph and the chop steps sit, in this panel's coordinates. */
    static constexpr float gx = 54.0f, gw = 900.0f, gy = 40.0f, gh = 94.0f, cy = 142.0f, ch = 38.0f;

private:
    enum class Tool { draw, line, curve };
    float pointX (int i) const { return gx + gw * (float) i / (float) kNumPoints; }
    float uToY (float u) const { return gy + gh * (1.0f - u); }
    float yToU (float y) const { return juce::jlimit (0.0f, 1.0f, 1.0f - (y - gy) / gh); }
    int xToPoint (float x) const;
    int xToStep (float x) const { return xToCell (x) % kNumSteps; }
    int xToCell (float x) const;
    int cells() const { return juce::jmax (1, shownCells); }
    float cellW() const;
    int cellOfPoint (int i) const;
    void shapesMenu();
    bool inGraph (juce::Point<float> p) const { return p.x >= gx - 6 && p.x <= gx + gw + 6 && p.y >= gy - 6 && p.y <= gy + gh + 6; }
    bool inSteps (juce::Point<float> p) const { return p.x >= gx && p.x <= gx + gw && p.y >= cy && p.y <= cy + ch; }
    float lane (int i) const;
    void setPoint (int i, float u);
    void writeShape (int i0, float u0, int i1, float u1, bool curved);
    void stepMenu (int step);
    void setTool (Tool t);

    GlisAudioProcessor& proc;
    juce::TextButton draw { "DRAW" }, line { "LINE" }, curve { "CURVE" }, clear { "CLEAR" }, flip { "FLIP" }, shapesButton { "SHAPES" };
    ChoiceChips motion, grid;
    ParamToggle catchUp;
    LockButton laneLock, chopLock;
    Tool tool = Tool::draw;

    // dragging
    bool dragging = false;
    int dragFrom = -1, lastPoint = -1;
    float dragFromU = 0.0f, lastU = 0.0f;
    juce::Point<float> dragNow;
    int paintKind = -1;           // dragging across chop steps paints this kind
    int hoverPoint = -1, hoverStep = -1;   // hoverStep is a cell: over 32 cells, the steps play again

    // what's drawn
    std::array<float, kNumPoints> shownLane {};
    std::array<int, kNumSteps> shownChop {};
    float shownPhase = -1.0f, shownSpeed = 0.0f;
    int shownPattern = -1, shownGlide = -1, shownNum = 4, shownDen = 4, shownGrid = -1, shownCells = kNumSteps;
    float shownCellFrac = 1.0f / (float) kNumSteps;
    std::array<float, 256> wave {};   // the output's level across the pattern, for the backdrop
};
} // namespace glis::ui
