#include "TimeLane.h"
#include "../PluginProcessor.h"
#include "../Shapes.h"

namespace glis::ui
{
namespace
{
juce::String speedText (float s)
{
    if (std::abs (s) < 0.04f) return "STOP";
    if (s < 0.0f) return "REV " + juce::String (-s, 2) + "x";
    return juce::String (s, 2) + "x";
}
juce::Colour chopColour (int k) { return (k == chopSkip || k == chopGlitch) ? col::blue : col::acc; }
const char* chopTip (int k)
{
    static const char* t[] = { "nothing, the lane plays on",
                               "RPT: plays this step again, a stutter",
                               "GATE: cuts the warped sound for the step",
                               "SKIP: jumps ahead at double speed",
                               "GLCH: a burst of tiny looping grains" };
    return t[juce::jlimit (0, 4, k)];
}
}

TimeLane::TimeLane (GlisAudioProcessor& p)
    : proc (p), motion (p.apvts, "glide", { "STEP", "GLIDE" }),
      grid (p.apvts, "grid", { "AUTO", "1/4", "1/8", "1/16" }), catchUp (p.apvts, "catch_up", "CATCH UP"),
      laneLock ([&p] { return p.isLocked (0); }, [&p] (bool b) { p.setLocked (0, b); }),
      chopLock ([&p] { return p.isLocked (1); }, [&p] (bool b) { p.setLocked (1, b); })
{
    for (auto* b : { &draw, &line, &curve })
    {
        b->setClickingTogglesState (false);
        b->getProperties().set ("radius", 9.0);
        b->getProperties().set ("fontSize", 8.5f);
    }
    for (auto* b : { &clear, &flip, &shapesButton })
    {
        b->getProperties().set ("radius", 9.0);
        b->getProperties().set ("fontSize", 8.5f);
    }
    draw.onClick = [this] { setTool (Tool::draw); };
    line.onClick = [this] { setTool (Tool::line); };
    curve.onClick = [this] { setTool (Tool::curve); };
    draw.setTooltip ("DRAW: drag across the lane to paint the speed point by point.");
    line.setTooltip ("LINE: drag from one point to another for a straight ramp, like a slow-down or a speed-up.");
    curve.setTooltip ("CURVE: drag from one point to another for a curved ramp that starts gently, like a tape stop.");
    clear.setTooltip ("CLEAR: back to normal speed everywhere. Shift-click clears the chop steps instead.");
    flip.setTooltip ("FLIP: plays the lane back to front.");
    clear.onClick = [this]
    {
        if (juce::ModifierKeys::currentModifiers.isShiftDown()) proc.clearChops();
        else proc.clearLane();
    };
    flip.onClick = [this] { proc.flipLane(); };
    shapesButton.setTooltip ("SHAPES: ready-made speed curves for the lane: stops, speed-ups, reverses, rhythms and drifts.");
    shapesButton.onClick = [this] { shapesMenu(); };
    grid.setFontSize (7.5f);
    grid.gap = 3;
    for (auto* b : grid.buttons) b->getProperties().set ("radius", 8.0);
    catchUp.getProperties().set ("radius", 8.0);
    catchUp.getProperties().set ("fontSize", 7.5f);
    motion.setFontSize (8.0f);
    motion.gap = 3;
    for (auto* b : motion.buttons) b->getProperties().set ("radius", 9.0);
    laneLock.setTooltip ("LOCK: RANDOMISE leaves the time lane alone while it's locked.");
    chopLock.setTooltip ("LOCK: RANDOMISE leaves the chop steps alone while it's locked.");
    for (juce::Component* c : std::initializer_list<juce::Component*> { &draw, &line, &curve, &motion, &clear, &flip, &shapesButton,
                                                                          &grid, &catchUp, &laneLock, &chopLock })
        addAndMakeVisible (c);
    setTool (Tool::draw);
    setMouseCursor (juce::MouseCursor::CrosshairCursor);
}

void TimeLane::resized()
{
    shapesButton.setBounds (440, 10, 62, 18);
    draw.setBounds (520, 10, 50, 18);
    line.setBounds (574, 10, 44, 18);
    curve.setBounds (622, 10, 52, 18);
    motion.setBounds (730, 10, 100, 18);
    clear.setBounds (842, 10, 50, 18);
    flip.setBounds (896, 10, 42, 18);
    laneLock.setBounds (944, 12, 12, 14);
    chopLock.setBounds (34, (int) (cy + ch) - 12, 10, 12);
    grid.setBounds (84, (int) (cy + ch) + 6, 164, 16);
    catchUp.setBounds (256, (int) (cy + ch) + 6, 70, 16);
}

void TimeLane::setTool (Tool t)
{
    tool = t;
    draw.setToggleState (t == Tool::draw, juce::dontSendNotification);
    line.setToggleState (t == Tool::line, juce::dontSendNotification);
    curve.setToggleState (t == Tool::curve, juce::dontSendNotification);
}

int TimeLane::xToPoint (float x) const
{
    return juce::jlimit (0, kNumPoints - 1, (int) std::floor ((x - gx) / gw * (float) kNumPoints));
}

float TimeLane::cellW() const
{
    return shownGrid > 0 ? gw * shownCellFrac : gw / (float) kNumSteps;
}

int TimeLane::xToCell (float x) const
{
    return juce::jlimit (0, cells() - 1, (int) std::floor ((x - gx) / cellW()));
}

int TimeLane::cellOfPoint (int i) const
{
    // with fewer grid cells than lane points, drawing snaps to the cells
    if (shownGrid <= 0 || cells() >= kNumPoints) return i;
    return juce::jlimit (0, cells() - 1, (int) std::floor ((float) i / (float) kNumPoints / shownCellFrac + 1.0e-4f));
}

juce::Rectangle<float> TimeLane::stepCell (int step) const
{
    const float w = cellW();
    const float x0 = gx + w * (float) step;
    return { x0, cy, std::max (1.0f, std::min (w, gx + gw - x0)), ch };
}

void TimeLane::shapesMenu()
{
    const auto& list = shapes();
    juce::PopupMenu m;
    m.addSectionHeader ("SHAPES  replace the lane with a ready-made curve");
    juce::StringArray groups;
    std::vector<juce::PopupMenu> subs;
    for (int i = 0; i < (int) list.size(); ++i)
    {
        const auto& sh = list[(size_t) i];
        int gi = groups.indexOf (sh.group);
        if (gi < 0) { groups.add (sh.group); subs.emplace_back(); gi = groups.size() - 1; }
        subs[(size_t) gi].addItem (i + 1, juce::String (sh.name) + "   " + juce::String (sh.line));
    }
    for (int gi = 0; gi < groups.size(); ++gi) m.addSubMenu (groups[gi], subs[(size_t) gi]);
    m.addSeparator();
    m.addItem (1000, "Undo goes back to your own lane", false);
    juce::Component::SafePointer<TimeLane> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&shapesButton), [safe] (int r)
    {
        if (safe == nullptr || r <= 0 || r >= 1000) return;
        safe->proc.loadShape (r - 1);
        safe->repaint();
    });
}

float TimeLane::lane (int i) const { return proc.getPlain (laneId (i)); }

void TimeLane::setPoint (int i, float u)
{
    if (auto* param = proc.apvts.getParameter (laneId (i)))
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->convertTo0to1 (u));
        param->endChangeGesture();
    }
}

void TimeLane::writeShape (int i0, float u0, int i1, float u1, bool curved)
{
    if (i1 < i0) { std::swap (i0, i1); std::swap (u0, u1); }
    // on a GRID coarser than the lane, every point in a cell takes the cell's value, so the speed moves in steps
    const int c0 = cellOfPoint (i0), c1 = cellOfPoint (i1);
    while (i0 > 0 && cellOfPoint (i0 - 1) == c0) --i0;
    while (i1 < kNumPoints - 1 && cellOfPoint (i1 + 1) == c1) ++i1;
    const int n = c1 - c0;
    for (int i = i0; i <= i1; ++i)
    {
        float t = n == 0 ? 1.0f : (float) (cellOfPoint (i) - c0) / (float) n;
        if (curved) t = t * t;
        setPoint (i, u0 + (u1 - u0) * t);
    }
}

// ---------------------------------------------------------------------------- mouse
void TimeLane::mouseDown (const juce::MouseEvent& e)
{
    const auto pos = e.position;
    if (e.mods.isPopupMenu())
    {
        if (inSteps (pos)) stepMenu (xToStep (pos.x));
        else if (inGraph (pos) && Learnable::host() != nullptr) Learnable::host()->learnMenu (laneId (xToPoint (pos.x)), *this);
        return;
    }
    if (inSteps (pos))
    {
        const int c = xToCell (pos.x);
        const int k = (int) std::lround (proc.getPlain (chopId (c % kNumSteps)));
        paintKind = e.mods.isShiftDown() ? 0 : (k + 1) % (int) chopNames().size();
        proc.beginEdit();
        dragging = true;
        proc.setParamPlain (chopId (c % kNumSteps), (float) paintKind);
        lastPoint = c;
        return;
    }
    if (! inGraph (pos)) return;
    proc.beginEdit();
    dragging = true;
    paintKind = -1;
    dragFrom = lastPoint = xToPoint (pos.x);
    dragFromU = lastU = yToU (pos.y);
    dragNow = pos;
    if (tool == Tool::draw) writeShape (dragFrom, dragFromU, dragFrom, dragFromU, false);
    repaint();
}

void TimeLane::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging) return;
    const auto pos = e.position;
    if (paintKind >= 0)
    {
        const int c = xToCell (pos.x);
        if (c != lastPoint)
        {
            for (int i = std::min (c, lastPoint); i <= std::max (c, lastPoint); ++i)
                proc.setParamPlain (chopId (i % kNumSteps), (float) paintKind);
            lastPoint = c;
        }
        return;
    }
    dragNow = pos;
    const int i = xToPoint (pos.x);
    const float u = yToU (pos.y);
    if (tool == Tool::draw)
    {
        writeShape (lastPoint, lastU, i, u, false);
        lastPoint = i;
        lastU = u;
    }
    hoverPoint = i;
    repaint();
}

void TimeLane::mouseUp (const juce::MouseEvent& e)
{
    if (! dragging) return;
    if (paintKind < 0 && tool != Tool::draw)
    {
        const int i = xToPoint (e.position.x);
        writeShape (dragFrom, dragFromU, i, yToU (e.position.y), tool == Tool::curve);
    }
    dragging = false;
    paintKind = -1;
    proc.endEdit();
    repaint();
}

void TimeLane::mouseMove (const juce::MouseEvent& e)
{
    const int hp = inGraph (e.position) ? xToPoint (e.position.x) : -1;
    const int hs = inSteps (e.position) ? xToCell (e.position.x) : -1;
    if (hp != hoverPoint || hs != hoverStep) { hoverPoint = hp; hoverStep = hs; repaint(); }
}

void TimeLane::mouseExit (const juce::MouseEvent&)
{
    if (hoverPoint >= 0 || hoverStep >= 0) { hoverPoint = hoverStep = -1; repaint(); }
}

void TimeLane::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (inGraph (e.position) && ! e.mods.isPopupMenu())
    {
        proc.setParamPlain (laneId (xToPoint (e.position.x)), kLaneNormal);
        repaint();
    }
}

void TimeLane::stepMenu (int step)
{
    juce::PopupMenu m;
    m.addSectionHeader ("STEP " + juce::String (step + 1));
    const int k = (int) std::lround (proc.getPlain (chopId (step)));
    static const char* names[] = { "Nothing", "RPT  repeat this step", "GATE  cut the warped sound", "SKIP  jump ahead", "GLCH  grain burst" };
    for (int i = 0; i < 5; ++i) m.addItem (1 + i, names[i], true, i == k);
    m.addSeparator();
    const int cc = proc.ccFor (chopId (step));
    m.addItem (10, "MIDI learn: turn a knob to change this step");
    if (cc >= 0) m.addItem (11, "Forget CC " + juce::String (cc));
    m.addItem (12, "Clear every chop step");
    juce::Component::SafePointer<TimeLane> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe, step] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto& p = safe->proc;
        if (r >= 1 && r <= 5) p.setParamPlain (chopId (step), (float) (r - 1));
        if (r == 10) p.learnFor (chopId (step));
        if (r == 11) p.forget (chopId (step));
        if (r == 12) p.clearChops();
        safe->repaint();
    });
}

juce::String TimeLane::getTooltip()
{
    if (hoverPoint >= 0)
    {
        const int beats = patternBars (shownPattern < 0 ? 1 : shownPattern) * shownNum;
        const float at = (float) hoverPoint / kNumPoints * (float) beats;
        const int bar = (int) (at / (float) shownNum) + 1;
        const int beat = (int) std::fmod (at, (float) shownNum) + 1;
        return "Bar " + juce::String (bar) + " beat " + juce::String (beat) + ": " + speedText (laneToSpeed (lane (hoverPoint)))
             + ". Drag to draw the speed, double-click for normal speed, right-click to tie this point to a MIDI knob.";
    }
    if (hoverStep >= 0)
    {
        const int st = hoverStep % kNumSteps;
        const int k = (int) std::lround (proc.getPlain (chopId (st)));
        const juce::String again = hoverStep >= kNumSteps ? " (step " + juce::String (st + 1) + " playing again)" : juce::String();
        return "Step " + juce::String (st + 1) + again + ": " + juce::String (chopTip (k))
             + ". Click to change it, drag to paint more steps, shift-click to clear, right-click for the list.";
    }
    return {};
}

// ---------------------------------------------------------------------------- update and paint
void TimeLane::update()
{
    bool changed = false;
    for (int i = 0; i < kNumPoints; ++i)
    {
        const float u = lane (i);
        if (std::abs (u - shownLane[(size_t) i]) > 1.0e-4f) { shownLane[(size_t) i] = u; changed = true; }
    }
    for (int i = 0; i < kNumSteps; ++i)
    {
        const int k = (int) std::lround (proc.getPlain (chopId (i)));
        if (k != shownChop[(size_t) i]) { shownChop[(size_t) i] = k; changed = true; }
    }
    auto& e = proc.getEngine();
    const int pat = (int) std::lround (proc.getPlain ("pattern"));
    const int gl = (int) std::lround (proc.getPlain ("glide"));
    const int num = e.sigNum.load(), den = e.sigDen.load();
    const int gr = (int) std::lround (proc.getPlain ("grid"));
    if (pat != shownPattern || gl != shownGlide || num != shownNum || den != shownDen || gr != shownGrid)
    {
        shownPattern = pat; shownGlide = gl; shownNum = juce::jlimit (1, 16, num); shownDen = den; shownGrid = gr;
        const double patternQ = (double) patternBars (pat) * (double) shownNum * 4.0 / (double) juce::jmax (1, den);
        shownCells = gridStepCount (gr, patternQ);
        shownCellFrac = (float) (gridStepQ (gr, patternQ) / patternQ);
        changed = true;
    }

    // the output's level, painted along the pattern as it plays
    const float ph = e.phaseNow.load();
    const float lvl = std::max (e.outPeak[0].load(), e.outPeak[1].load());
    if (shownPhase >= 0.0f)
    {
        const int n = (int) wave.size();
        int a = (int) (shownPhase * (float) n), b = (int) (ph * (float) n);
        a = juce::jlimit (0, n - 1, a); b = juce::jlimit (0, n - 1, b);
        if (b != a)
        {
            for (int k = (a + 1) % n, guard = 0; guard < n; k = (k + 1) % n, ++guard)
            {
                wave[(size_t) k] = std::min (1.0f, lvl);
                if (k == b) break;
            }
        }
    }
    const float sp = e.speedNow.load();
    if (std::abs (ph - shownPhase) > 1.0e-4f || std::abs (sp - shownSpeed) > 1.0e-3f) changed = true;
    shownPhase = ph;
    shownSpeed = sp;
    if (changed) repaint();
}

void TimeLane::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    drawPanel (g, r, true, false);
    text (g, 16.0f, 12.0f, "TIME LANE", col::acc, 10.5f, W::extraBold, -1, 3.2f);
    text (g, 112.0f, 13.5f, "draw how fast your audio plays, drop chops below", col::label, 8.5f, W::regular);
    smallLabel (g, 726.0f, 15.0f, "MOTION", 1);

    const juce::Rectangle<float> graph (gx, gy, gw, gh);
    g.setColour (col::bg.withAlpha (0.55f));
    g.fillRect (graph);

    // speed lines
    struct Mark { float u; const char* label; bool strong; };
    const Mark marks[] = { { 1.0f, "2x", false }, { 0.75f, "1x", false }, { 0.5f, "\xc2\xbd", false }, { 0.25f, "STOP", true }, { 0.0f, "REV", false } };
    for (const auto& m : marks)
    {
        const float y = uToY (m.u);
        g.setColour (m.strong ? col::acc.withAlpha (0.35f) : col::edge.withAlpha (0.8f));
        g.drawHorizontalLine ((int) std::round (y), gx, gx + gw);
        text (g, gx - 8.0f, y - 5.5f, juce::String (juce::CharPointer_UTF8 (m.label)), m.strong ? col::acc : col::muted, 7.5f, W::bold, 1);
    }

    // beats and bars
    const int bars = patternBars (shownPattern < 0 ? 1 : shownPattern);
    const int beats = bars * shownNum;
    for (int b = 0; b <= beats; ++b)
    {
        const float x = gx + gw * (float) b / (float) beats;
        const bool barLine = b % shownNum == 0;
        if (b > 0 && b < beats)
        {
            g.setColour (barLine ? col::edge.brighter (0.35f) : col::edge.withAlpha (0.55f));
            g.drawVerticalLine ((int) std::round (x), gy, cy + ch);
        }
        if (b < beats && (beats <= 16 || b % 2 == 0))
            text (g, x + 3.0f, gy + 2.0f, juce::String (b / shownNum + 1) + "." + juce::String (b % shownNum + 1),
                  barLine ? col::label : col::faint, 6.5f, W::bold);
    }

    // GRID lines, where drawing snaps
    if (shownGrid > 0 && cellW() >= 5.0f)
    {
        g.setColour (col::edge.withAlpha (0.28f));
        for (int c = 1; c < cells(); ++c)
            g.drawVerticalLine ((int) std::round (gx + cellW() * (float) c), gy, gy + gh);
    }

    // the output's level along the pattern
    {
        const float mid = uToY (0.62f);
        g.setColour (col::label.withAlpha (0.13f));
        const int n = (int) wave.size();
        const float w = gw / (float) n;
        for (int k = 0; k < n; ++k)
        {
            const float a = std::sqrt (wave[(size_t) k]) * gh * 0.42f;
            if (a > 0.5f) g.fillRect (gx + (float) k * w, mid - a, std::max (1.0f, w * 0.55f), a * 2.0f);
        }
    }

    // the lane
    const bool glide = shownGlide > 0;
    juce::Path path;
    path.startNewSubPath (gx, uToY (shownLane[0]));
    for (int i = 0; i < kNumPoints; ++i)
    {
        const float u = shownLane[(size_t) i];
        const float x1 = pointX (i + 1);
        if (glide)
        {
            path.lineTo (pointX (i), uToY (u));
            const float next = shownLane[(size_t) ((i + 1) % kNumPoints)];
            path.lineTo (x1, uToY (next));
        }
        else
        {
            path.lineTo (pointX (i), uToY (u));
            path.lineTo (x1, uToY (u));
        }
    }
    {
        juce::Path fill (path);
        const float stopY = uToY (0.25f);
        fill.lineTo (gx + gw, stopY);
        fill.lineTo (gx, stopY);
        fill.closeSubPath();
        g.saveState();
        g.reduceClipRegion (graph.toNearestInt());
        juce::ColourGradient gr (col::acc.withAlpha (0.38f), 0.0f, gy, col::lo.withAlpha (0.16f), 0.0f, gy + gh, false);
        g.setGradientFill (gr);
        g.fillPath (fill);
        g.restoreState();
    }
    g.setColour (col::acc.withAlpha (0.18f));
    g.strokePath (path, juce::PathStrokeType (5.0f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
    g.setColour (col::acc);
    g.strokePath (path, juce::PathStrokeType (1.8f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
    for (int i = 0; i < kNumPoints; ++i)
    {
        const float x = pointX (i), y = uToY (shownLane[(size_t) i]);
        const bool hot = i == hoverPoint;
        const float d = hot ? 7.0f : 3.0f;
        g.setColour (hot ? juce::Colours::white : col::hi.withAlpha (0.75f));
        g.fillEllipse (x - d * 0.5f, y - d * 0.5f, d, d);
        if (hot) { g.setColour (col::acc); g.drawEllipse (x - 5.5f, y - 5.5f, 11.0f, 11.0f, 1.2f); }
    }

    // names for what each stretch does
    {
        auto cls = [this] (int i)
        {
            const float s = laneToSpeed (shownLane[(size_t) i]);
            if (s < -0.08f) return 3;
            if (std::abs (s) <= 0.08f) return 2;
            if (s < 0.92f) return 1;
            if (s > 1.08f) return 4;
            return 0;
        };
        auto label = [&] (int i0, int i1, const juce::String& t)
        {
            const float cx = (pointX (i0) + pointX (i1 + 1)) * 0.5f;
            text (g, cx, gy + 11.0f, t, col::blue, 6.5f, W::extraBold, 0, 1.4f);
        };
        int i = 0;
        while (i < kNumPoints)
        {
            const int c = cls (i);
            int j = i;
            while (j + 1 < kNumPoints && cls (j + 1) == c) ++j;
            if (c == 3)
            {
                // reverse that keeps flipping back to forwards reads as scratching
                int k = j, flips = 1;
                for (int q = j + 1; q < std::min (kNumPoints, j + 10); ++q)
                    if (cls (q) == 3 && cls (q - 1) != 3) { ++flips; k = q; while (k + 1 < kNumPoints && cls (k + 1) == 3) ++k; q = k; }
                if (flips >= 2) { label (i, k, "SCRATCH"); i = k + 1; continue; }
                label (i, j, "REV");
            }
            else if (c == 1)
            {
                const float s0 = laneToSpeed (shownLane[(size_t) i]), s1 = laneToSpeed (shownLane[(size_t) j]);
                const bool intoStop = j + 1 < kNumPoints && cls (j + 1) == 2;
                if (j > i && s1 < s0 - 0.25f && (intoStop || s1 < 0.3f)) label (i, j, "TAPE STOP");
                else if (j > i && s1 > s0 + 0.25f) label (i, j, "SPIN UP");
                else if (std::abs (s0 - 0.5f) < 0.06f && std::abs (s1 - 0.5f) < 0.06f) label (i, j, "HALF");
                else label (i, j, "SLOW");
            }
            else if (c == 2 && (i == 0 || cls (i - 1) != 1)) label (i, j, "STOP");
            else if (c == 4)
            {
                const float s0 = laneToSpeed (shownLane[(size_t) i]), s1 = laneToSpeed (shownLane[(size_t) j]);
                label (i, j, s0 > 1.85f && s1 > 1.85f ? "2x" : (j > i && s1 > s0 + 0.25f ? "SPIN UP" : "FAST"));
            }
            i = j + 1;
        }
    }

    // a LINE or CURVE being drawn
    if (dragging && paintKind < 0 && tool != Tool::draw)
    {
        const int i1 = xToPoint (dragNow.x);
        const float u1 = yToU (dragNow.y);
        int a = dragFrom, b = i1;
        float ua = dragFromU, ub = u1;
        if (b < a) { std::swap (a, b); std::swap (ua, ub); }
        juce::Path pre;
        for (int i = a; i <= b; ++i)
        {
            float t = b == a ? 1.0f : (float) (i - a) / (float) (b - a);
            if (tool == Tool::curve) t = t * t;
            const juce::Point<float> pt (pointX (i), uToY (ua + (ub - ua) * t));
            if (i == a) pre.startNewSubPath (pt); else pre.lineTo (pt);
        }
        juce::Path dashed;
        const float dash[] = { 4.0f, 3.0f };
        juce::PathStrokeType (1.5f).createDashedStroke (dashed, pre, dash, 2);
        g.setColour (col::blueHi);
        g.fillPath (dashed);
    }

    // chop steps
    text (g, gx - 8.0f, cy + 8.0f, "CHOP", col::label, 7.5f, W::extraBold, 1, 1.2f);
    text (g, gx - 8.0f, cy + 19.0f, "STEPS", col::muted, 6.0f, W::bold, 1, 1.2f);
    for (int i = 0; i < cells(); ++i)
    {
        const auto full = stepCell (i);
        if (full.getWidth() < 2.0f) continue;
        const auto cell = full.withTrimmedLeft (1.0f).withTrimmedRight (1.0f);
        const int k = shownChop[(size_t) (i % kNumSteps)];
        const bool hot = i == hoverStep;
        const bool again = i >= kNumSteps;   // over 32 cells, the steps play again
        juce::Graphics::ScopedSaveState ss (g);
        if (again) g.setOpacity (0.55f);
        if (k == 0)
        {
            g.setColour (hot ? col::track.brighter (0.25f) : col::track.withAlpha (0.85f));
            g.fillRoundedRectangle (cell, 3.0f);
        }
        else
        {
            const auto c = chopColour (k);
            juce::ColourGradient gr (c.brighter (0.25f), 0.0f, cell.getY(), c.darker (0.15f), 0.0f, cell.getBottom(), false);
            g.setGradientFill (gr);
            g.fillRoundedRectangle (cell, 3.0f);
            if (cell.getWidth() >= 16.0f)
                text (g, cell.getCentreX(), cell.getCentreY() - 4.5f, chopNames()[(size_t) k], col::onInk, cell.getWidth() >= 24.0f ? 6.0f : 5.0f, W::extraBold, 0, 0.3f);
            if (hot) { g.setColour (juce::Colours::white.withAlpha (0.7f)); g.drawRoundedRectangle (cell, 3.0f, 1.0f); }
        }
    }

    // playhead
    if (shownPhase >= 0.0f)
    {
        const float x = gx + gw * juce::jlimit (0.0f, 1.0f, shownPhase);
        g.setColour (juce::Colours::white.withAlpha (0.85f));
        g.fillRect (x - 0.5f, gy, 1.2f, cy + ch - gy);
        const float u = speedToLane (shownSpeed);
        const float y = uToY (u);
        g.setColour (col::acc.withAlpha (0.35f));
        g.fillEllipse (x - 7.0f, y - 7.0f, 14.0f, 14.0f);
        g.setColour (juce::Colours::white);
        g.fillEllipse (x - 4.0f, y - 4.0f, 8.0f, 8.0f);

        const float at = shownPhase * (float) beats;
        const int bar = (int) (at / (float) shownNum) + 1;
        const int beat = (int) std::fmod (at, (float) shownNum) + 1;
        const juce::String t = juce::String (bar) + "." + juce::String (beat) + "   " + speedText (shownSpeed);
        const auto f = LnF::inter (W::bold, 7.5f);
        const float tw = juce::GlyphArrangement::getStringWidth (f, t) + 14.0f;
        float bx = x + 8.0f;
        if (bx + tw > gx + gw) bx = x - 8.0f - tw;
        const juce::Rectangle<float> box (bx, gy + 22.0f, tw, 15.0f);
        g.setColour (col::bg.withAlpha (0.92f));
        g.fillRoundedRectangle (box, 4.0f);
        g.setColour (col::edge.brighter (0.3f));
        g.drawRoundedRectangle (box, 4.0f, 1.0f);
        text (g, box.getCentreX(), box.getY() + 3.0f, t, col::ink, 7.5f, W::bold, 0);
    }

    smallLabel (g, gx, cy + ch + 9.5f, "GRID");
    text (g, 340.0f, cy + ch + 8.0f,
          juce::String (juce::CharPointer_UTF8 ("RPT repeat  \xc2\xb7  GATE cut  \xc2\xb7  SKIP jump  \xc2\xb7  GLCH burst")),
          col::muted, 7.5f, W::regular);
    juce::String right;
    if (shownGrid > 0 && cells() > kNumSteps) right = juce::String (cells()) + " steps: the 32 play again";
    else if (shownGrid > 0 && cells() < kNumSteps) right = juce::String (cells()) + " steps: steps 1 to " + juce::String (cells()) + " play";
    else right = "every step and point is MIDI-learnable";
    text (g, gx + gw, cy + ch + 8.0f, right, col::faint, 7.5f, W::regular, 1);
}
} // namespace glis::ui
