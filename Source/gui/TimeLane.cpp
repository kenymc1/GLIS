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
const char* chopTip (int k)
{
    static const char* t[] = { "nothing, the lane plays on",
                               "RPT (lime): plays this step again, a stutter",
                               "GATE (slate): cuts the warped sound for the step",
                               "SKIP (orange): jumps ahead at double speed",
                               "GLCH (pink): a burst of glitchy grains" };
    return t[juce::jlimit (0, 4, k)];
}
/** Where a stretch of the lane gets its name: 0 normal, 1 slower, 2 stopped, 3 reverse, 4 faster. */
int labelZone (float s)
{
    if (s < -0.08f) return 3;
    if (std::abs (s) <= 0.08f) return 2;
    if (s < 0.92f) return 1;
    if (s > 1.08f) return 4;
    return 0;
}
constexpr float kCurveBend = 1.0f / 3.0f;   // CURVE's ramp: starts gently, like a tape stop
constexpr float kNodeHit = 8.0f, kBendHit = 7.0f;
constexpr float kFooterX = 116.0f;           // where GRID starts in FULL, whichever lane is open
constexpr float kPadLabelW = 72.0f;          // the pad names left of the PADS rows

juce::String laneSub (int lane, int n)
{
    if (lane == 0) return "the whole picture";
    if (n == 0) return "off";
    return n == 1 ? juce::String ("1 node") : juce::String (n) + " nodes";
}
} // namespace

juce::Colour TimeLane::laneColour (int lane)
{
    switch (lane)
    {
        case laneFast:  return col::fxFast;
        case laneSlow:  return col::fxSlow;
        case laneStop:  return col::fxStop;
        case laneRev:   return col::fxRev;
        case laneChops: return col::fxRpt;
        case lanePads:  return col::fxGlch;
        default:        return col::acc;
    }
}

const char* TimeLane::laneName (int lane)
{
    static const char* n[] = { "ALL", "FAST", "SLOW", "STOP", "REVERSE", "CHOPS", "PADS" };
    return n[juce::jlimit (0, (int) numLanes - 1, lane)];
}

TimeLane::TimeLane (GlisAudioProcessor& p)
    : proc (p), motion (p.apvts, "glide", { "STEP", "GLIDE" }),
      grid (p.apvts, "grid", { "AUTO", "1/4", "1/8", "1/16" }), catchUp (p.apvts, "catch_up", "CATCH UP"),
      laneLock ([&p] { return p.isLocked (0); }, [&p] (bool b) { p.setLocked (0, b); }),
      chopLock ([&p] { return p.isLocked (1); }, [&p] (bool b) { p.setLocked (1, b); })
{
    for (auto* b : { &nodesButton, &draw, &line, &curve })
    {
        b->setClickingTogglesState (false);
        b->getProperties().set ("radius", 9.0);
        b->getProperties().set ("fontSize", 8.5f);
    }
    for (auto* b : { &clear, &flip, &shapesButton, &dragMidi, &shapeName, &shapePrev, &shapeNext })
    {
        b->getProperties().set ("radius", 9.0);
        b->getProperties().set ("fontSize", 8.5f);
    }
    nodesButton.onClick = [this] { setTool (Tool::nodes); };
    draw.onClick = [this] { setTool (Tool::draw); };
    line.onClick = [this] { setTool (Tool::line); };
    curve.onClick = [this] { setTool (Tool::curve); };
    nodesButton.setTooltip ("NODES: click the lane to add a node, drag a node to move it, double-click or right-click it to delete it. "
                            "Drag the small dot between two nodes to bend the slide. Nodes snap to the GRID: hold SHIFT to place one freely.");
    draw.setTooltip ("DRAW: drag across the lane to paint it, one grid step at a time. What you paint turns into nodes.");
    line.setTooltip ("LINE: drag from one place to another for a straight ramp. It leaves two nodes.");
    curve.setTooltip ("CURVE: drag from one place to another for a bent ramp that starts gently, like a tape stop. It leaves two nodes.");
    clear.setTooltip ("CLEAR: empties the lane you're editing (ALL goes back to normal speed).");
    flip.setTooltip ("FLIP: plays the lane you're editing back to front.");
    clear.onClick = [this] { clearEdit(); };
    flip.onClick = [this] { flipEdit(); };
    shapesButton.setTooltip ("SHAPES: ready-made speed curves for the ALL lane: stops, speed-ups, reverses, rhythms and drifts. Each one turns into nodes you can move.");
    shapesButton.onClick = [this] { shapesMenu (shapesButton); };
    shapeName.setTooltip ("SHAPE: pick a ready-made speed curve. FULL shows it as nodes you can move.");
    shapeName.onClick = [this] { shapesMenu (shapeName); };
    shapePrev.setTooltip ("The shape before.");
    shapeNext.setTooltip ("The next shape.");
    auto stepShape = [this] (int d)
    {
        const int n = (int) shapes().size();
        int i = proc.getShapeIndex();
        i = i < 0 ? (d > 0 ? 0 : n - 1) : (i + d + n) % n;
        proc.loadShape (i);
        repaint();
    };
    shapePrev.onClick = [stepShape] { stepShape (-1); };
    shapeNext.onClick = [stepShape] { stepShape (1); };
    dragMidi.setTooltip ("DRAG MIDI: drag this onto a MIDI track to drop the pad rows there as notes on the pad keys.");
    dragMidi.addMouseListener (this, false);
    dragMidi.setMouseCursor (juce::MouseCursor::DraggingHandCursor);

    const char* zl[] = { "ALL", "1", "2", "4" };
    for (int i = 0; i < 4; ++i)
    {
        auto& b = zoomButtons[(size_t) i];
        b.setButtonText (zl[i]);
        b.getProperties().set ("radius", 8.0);
        b.getProperties().set ("fontSize", 7.5f);
        b.setTooltip (i == 0 ? "ZOOM: the whole pattern." : "ZOOM: " + juce::String (zl[i]) + (i == 1 ? " bar" : " bars") + " at a time. Scroll the mouse wheel over the lane to move along.");
        const int bars = i == 0 ? 0 : (1 << (i - 1)) * (i == 3 ? 1 : 1);
        b.onClick = [this, i] { setZoom (i == 0 ? 0 : (i == 1 ? 1 : (i == 2 ? 2 : 4))); };
        (void) bars;
        addAndMakeVisible (b);
    }
    grid.setFontSize (7.5f);
    grid.gap = 3;
    for (auto* b : grid.buttons) b->getProperties().set ("radius", 8.0);
    catchUp.getProperties().set ("radius", 8.0);
    catchUp.getProperties().set ("fontSize", 7.5f);
    motion.setFontSize (8.0f);
    motion.gap = 3;
    for (auto* b : motion.buttons) b->getProperties().set ("radius", 9.0);
    laneLock.setTooltip ("LOCK: RANDOMISE leaves the speed lanes alone while it's locked.");
    chopLock.setTooltip ("LOCK: RANDOMISE leaves the chop steps alone while it's locked.");
    for (juce::Component* c : std::initializer_list<juce::Component*> { &nodesButton, &draw, &line, &curve, &motion, &clear, &flip,
                                                                          &shapesButton, &grid, &catchUp, &laneLock, &chopLock, &dragMidi,
                                                                          &shapePrev, &shapeNext, &shapeName })
        addAndMakeVisible (c);
    setTool (Tool::nodes);
    setMouseCursor (juce::MouseCursor::CrosshairCursor);
    layout();
}

// ---------------------------------------------------------------------------- views
void TimeLane::setSimple (bool s)
{
    if (s == simple) return;
    simple = s;
    if (simple) zoomBars = 0;
    drag = Drag::none;
    layout();
    resized();
    repaint();
}

void TimeLane::setEditLane (int lane)
{
    lane = juce::jlimit (0, (int) numLanes - 1, lane);
    if (lane == editLane) return;
    editLane = lane;
    proc.apvts.state.setProperty ("edit_lane", lane, nullptr);   // the lane you were on comes back with the set
    drag = Drag::none;
    hoverNode = hoverBend = hoverStep = hoverPadRow = hoverPadStep = -1;
    shown = readEdit();
    layout();
    resized();
    repaint();
}

void TimeLane::setZoom (int bars)
{
    zoomBars = bars;
    layout();
    repaint();
}

void TimeLane::layout()
{
    if (simple)
    {
        gx = 220.0f; gw = 738.0f; gy = 40.0f; gh = 70.0f; cy = 118.0f; ch = 26.0f;
    }
    else
    {
        gx = editLane == lanePads ? 116.0f + kPadLabelW : 116.0f;
        gw = 958.0f - gx;
        gy = 42.0f; gh = 128.0f; cy = 176.0f; ch = 26.0f;
    }
    const int bars = juce::jmax (1, shownBars);
    if (zoomBars <= 0 || zoomBars >= bars) { vl = 1.0; v0 = 0.0; }
    else
    {
        vl = (double) zoomBars / (double) bars;
        v0 = juce::jlimit (0.0, 1.0 - vl, std::floor (v0 / vl + 1.0e-9) * vl);
    }
    for (int i = 0; i < 4; ++i)
    {
        const int zb = i == 0 ? 0 : (i == 1 ? 1 : (i == 2 ? 2 : 4));
        auto& b = zoomButtons[(size_t) i];
        b.setToggleState (zb == zoomBars || (i == 0 && vl >= 1.0), juce::dontSendNotification);
        b.setEnabled (i == 0 || zb < bars);
    }
    const bool full = ! simple;
    for (juce::Component* c : std::initializer_list<juce::Component*> { &nodesButton, &draw, &line, &curve, &motion, &clear, &flip,
                                                                          &shapesButton, &laneLock })
        c->setVisible (full);
    for (auto& b : zoomButtons) b.setVisible (full);
    dragMidi.setVisible (full && editLane == lanePads);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &shapePrev, &shapeNext, &shapeName })
        c->setVisible (simple);
    const bool nodesOn = full && editLane <= laneRev;
    for (auto* b : { &nodesButton, &draw, &line, &curve }) b->setEnabled (nodesOn);
    shapesButton.setEnabled (full && editLane == laneAll);
    flip.setEnabled (editLane <= laneRev);
}

void TimeLane::resized()
{
    if (simple)
    {
        shapePrev.setBounds (16, 50, 22, 20);
        shapeName.setBounds (42, 50, 132, 20);
        shapeNext.setBounds (178, 50, 22, 20);
        grid.setBounds (16, 92, 184, 18);
        catchUp.setBounds (16, 120, 80, 18);
        chopLock.setBounds (198, (int) cy + 7, 10, 12);
        return;
    }
    shapesButton.setBounds (488, 10, 62, 18);
    nodesButton.setBounds (558, 10, 52, 18);
    draw.setBounds (614, 10, 44, 18);
    line.setBounds (662, 10, 40, 18);
    curve.setBounds (706, 10, 52, 18);
    motion.setBounds (766, 10, 96, 18);
    clear.setBounds (870, 10, 46, 18);
    flip.setBounds (920, 10, 38, 18);
    laneLock.setBounds (352, 12, 12, 14);
    chopLock.setBounds (400, 12, 12, 14);
    const int fy = 212;
    grid.setBounds ((int) kFooterX + 30, fy, 160, 18);
    catchUp.setBounds ((int) kFooterX + 198, fy, 74, 18);
    for (int i = 0; i < 4; ++i) zoomButtons[(size_t) i].setBounds ((int) kFooterX + 322 + i * 33, fy, 30, 18);
    dragMidi.setBounds (858, fy, 100, 18);
}

void TimeLane::setTool (Tool t)
{
    tool = t;
    nodesButton.setToggleState (t == Tool::nodes, juce::dontSendNotification);
    draw.setToggleState (t == Tool::draw, juce::dontSendNotification);
    line.setToggleState (t == Tool::line, juce::dontSendNotification);
    curve.setToggleState (t == Tool::curve, juce::dontSendNotification);
    repaint();
}

juce::String TimeLane::editHint() const
{
    if (simple) return "PATTERN: pick a shape, click the steps. FULL has every lane to edit on its own.";
    switch (editLane)
    {
        case laneFast:  return "FAST: raise it to speed the pattern up, up to 2x. The other lanes stay faint behind it.";
        case laneSlow:  return "SLOW: raise it to slow the pattern down, to a quarter at the top.";
        case laneStop:  return "STOP: raise it to bring the pattern to a stop, like a tape stop. Ramps make the slow-downs.";
        case laneRev:   return "REVERSE: half way stops it, the top plays it backwards.";
        case laneChops: return "CHOPS: click a step for RPT, GATE, SKIP or GLCH. Drag to paint more, shift-click to clear.";
        case lanePads:  return "PADS: each row fires its pad on the beat. Click the name to switch a row off, drag DRAG MIDI onto a track.";
        default:        return "ALL: the whole picture. Nodes here set the main speed, the FAST, SLOW, STOP and REVERSE lanes play on top.";
    }
}

// ---------------------------------------------------------------------------- the lane being edited
LaneNodes TimeLane::readEdit() const
{
    if (fxEdit()) return proc.getFxNodes (editLane - laneFast);
    return proc.getNodes();
}

void TimeLane::writeEdit (const LaneNodes& L)
{
    if (fxEdit()) proc.writeFxNodes (editLane - laneFast, L);
    else proc.writeNodes (L);
}

void TimeLane::showEdit (const LaneNodes& L)
{
    shown = L;
    shown.tidy();
    if (fxEdit()) shownFx[(size_t) (editLane - laneFast)] = shown;
    else shownAll = shown;
}

float TimeLane::valueOf (float u) const { return fxEdit() ? u : laneToSpeed (u); }

float TimeLane::editUOf (const LaneNodes& L, double t) const
{
    if (fxEdit()) return nodeValueAt (L, shownGlide > 0, t);
    return speedToLane (nodeSpeedAt (L, shownGlide > 0, t));
}

float TimeLane::editU (double t) const { return editUOf (shown, t); }

float TimeLane::speedAt (double t) const
{
    const bool glide = shownGlide > 0;
    float s = nodeSpeedAt (shownAll, glide, t);
    for (int k = 0; k < kNumFxLanes; ++k)
        if (shownFx[(size_t) k].n > 0) s *= fxFactor (k, nodeValueAt (shownFx[(size_t) k], glide, t));
    return s;
}

juce::Colour TimeLane::nodeColour (float u) const
{
    return fxEdit() ? laneColour (editLane) : zoneColour (speedZone (laneToSpeed (u)));
}

juce::String TimeLane::valueText (float u) const
{
    if (! fxEdit()) return speedText (laneToSpeed (u));
    const int k = editLane - laneFast;
    if (u < 0.005f) return juce::String (laneName (editLane)) + " off";
    return juce::String (laneName (editLane)) + " " + juce::String (juce::roundToInt (u * 100.0f)) + "%  (" + speedText (fxFactor (k, u)) + ")";
}

// ---------------------------------------------------------------------------- geometry
float TimeLane::cellW() const { return gw * shownCellFrac / (float) vl; }

int TimeLane::xToCell (float x) const
{
    return juce::jlimit (0, cells() - 1, (int) std::floor (xToT (x) / (double) shownCellFrac + 1.0e-9));
}

int TimeLane::stepOfCell (int cell) const { return cell % juce::jmax (1, shownChopLen); }

juce::Rectangle<float> TimeLane::stepsArea() const
{
    if (! simple && editLane == laneChops) return { gx, gy, gw, cy + ch - gy };
    return { gx, cy, gw, ch };
}

double TimeLane::snapFrac() const
{
    return shownGrid > 0 ? (double) shownCellFrac : 1.0 / (double) kNumPoints;
}

double TimeLane::snapT (double t, bool free) const
{
    if (free) return juce::jlimit (0.0, 1.0 - 1.0e-4, t);
    const double f = snapFrac();
    const int last = juce::jmax (0, (int) std::ceil (1.0 / f - 1.0e-6) - 1);
    const int k = juce::jlimit (0, last, (int) std::lround (t / f));
    return (double) k * f;
}

float TimeLane::snapU (float u, bool free) const
{
    if (free) return u;
    for (float m : { 1.0f, 0.75f, 0.5f, 0.25f, 0.0f })
        if (std::abs (uToY (u) - uToY (m)) < 5.0f) return m;
    return u;
}

juce::Rectangle<float> TimeLane::stepCell (int cell) const
{
    const auto area = stepsArea();
    const float x0 = tToX ((double) cell * (double) shownCellFrac);
    const float w = cellW();
    return { x0, area.getY(), std::max (1.0f, std::min (w, tToX (1.0) - x0)), area.getHeight() };
}

juce::Point<float> TimeLane::nodePos (int i) const
{
    if (i < 0 || i >= shown.n) return {};
    return { tToX (shown.t[(size_t) i]), uToY (shown.u[(size_t) i]) };
}

juce::Rectangle<float> TimeLane::columnButton (int lane) const
{
    return { 10.0f, 34.0f + (float) lane * 28.0f + (lane >= laneChops ? 4.0f : 0.0f), 96.0f, 24.0f };
}

int TimeLane::columnAt (juce::Point<float> p) const
{
    if (simple) return -1;
    for (int i = 0; i < numLanes; ++i)
        if (columnButton (i).contains (p)) return i;
    return -1;
}

int TimeLane::padSteps() const { return juce::jlimit (1, kPadRowSteps, (int) std::ceil (shownPatternQ / 0.5 - 1.0e-6)); }

juce::Rectangle<float> TimeLane::padCell (int row, int step) const
{
    const float rh = gh / (float) kNumMoves;
    const double f = 0.5 / shownPatternQ;
    const float x0 = tToX ((double) step * f);
    const float w = std::min (gw * (float) (f / vl), tToX (1.0) - x0);
    return { x0, gy + (float) row * rh, std::max (1.0f, w), rh };
}

int TimeLane::padRowAt (float y) const
{
    if (y < gy || y >= gy + gh) return -1;
    return juce::jlimit (0, kNumMoves - 1, (int) ((y - gy) / (gh / (float) kNumMoves)));
}

int TimeLane::padStepAt (float x) const
{
    if (x < gx || x > gx + gw) return -1;
    return juce::jlimit (0, padSteps() - 1, (int) std::floor (xToT (x) * shownPatternQ / 0.5 + 1.0e-9));
}

juce::Point<float> TimeLane::bendHandle (int i) const
{
    const double t0 = shown.t[(size_t) i];
    const double t1 = i + 1 < shown.n ? (double) shown.t[(size_t) i + 1] : (double) shown.t[0] + 1.0;
    double mid = (t0 + t1) * 0.5;
    if (mid >= 1.0) mid -= 1.0;
    return { tToX (mid), uToY (editU (mid)) };
}

int TimeLane::hitNode (juce::Point<float> p) const
{
    int best = -1;
    float bestD = kNodeHit;
    for (int i = 0; i < shown.n; ++i)
    {
        const float d = nodePos (i).getDistanceFrom (p);
        if (d <= bestD) { bestD = d; best = i; }
    }
    return best;
}

int TimeLane::hitBend (juce::Point<float> p) const
{
    if (! showBends()) return -1;
    for (int i = 0; i < shown.n; ++i)
    {
        const double t0 = shown.t[(size_t) i];
        const double t1 = i + 1 < shown.n ? (double) shown.t[(size_t) i + 1] : (double) shown.t[0] + 1.0;
        if ((t1 - t0) * gw / vl < 22.0) continue;
        const float s0 = valueOf (shown.u[(size_t) i]), s1 = valueOf (shown.u[(size_t) ((i + 1) % shown.n)]);
        if (std::abs (s1 - s0) < 1.0e-3f) continue;   // a flat stretch has nothing to bend
        if (bendHandle (i).getDistanceFrom (p) <= kBendHit) return i;
    }
    return -1;
}

// ---------------------------------------------------------------------------- editing
void TimeLane::push (const LaneNodes& L)
{
    writeEdit (L);
    showEdit (L);
    repaint();
}

int TimeLane::addNode (LaneNodes& L, double t, float u) const
{
    for (int k = 0; k < L.n; ++k)
        if (std::abs ((double) L.t[(size_t) k] - t) < 1.0e-6) { L.u[(size_t) k] = u; return k; }
    // the first node on an empty lane: the lane rests at "off" before it, so one node doesn't fill the whole pattern
    if (fxEdit() && L.n == 0 && t > 1.0e-6) L.add (0.0f, 0.0f);
    if (fxEdit() && L.n >= kFxNodes) return -1;
    if (! L.add ((float) t, u)) return -1;
    L.tidy();
    for (int k = 0; k < L.n; ++k)
        if (std::abs ((double) L.t[(size_t) k] - t) < 1.0e-6) return k;
    return -1;
}

void TimeLane::deleteNode (int i)
{
    auto L = readEdit();
    if (i < 0 || i >= L.n) return;
    if (L.n <= 1) { L.clear(); if (! fxEdit()) L.add (0.0f, kLaneNormal); }
    else L.remove (i);
    proc.beginEdit();
    push (L);
    proc.endEdit();
    hoverNode = -1;
}

void TimeLane::straighten (int i)
{
    auto L = readEdit();
    if (i < 0 || i >= L.n) return;
    L.b[(size_t) i] = 0.0f;
    proc.beginEdit();
    push (L);
    proc.endEdit();
}

void TimeLane::clearEdit()
{
    if (juce::ModifierKeys::currentModifiers.isShiftDown() || editLane == laneChops) { proc.clearChops(); return; }
    if (editLane == lanePads) { proc.clearPadRows(); return; }
    if (fxEdit()) proc.clearFxLane (editLane - laneFast);
    else proc.clearLane();
    repaint();
}

void TimeLane::flipEdit()
{
    if (fxEdit()) proc.flipFxLane (editLane - laneFast);
    else if (editLane == laneAll) proc.flipLane();
    repaint();
}

void TimeLane::simplifyRange (LaneNodes& L, double t0, double t1) const
{
    // drops nodes the painting left that change nothing: the same value as the one before (STEP), or sitting on the
    // straight slide between their neighbours (GLIDE). Only inside what was just painted, so your own nodes stay.
    const bool glide = shownGlide > 0;
    bool again = true;
    while (again && L.n > 1)
    {
        again = false;
        for (int j = 0; j < L.n && L.n > 1; ++j)
        {
            const double tj = L.t[(size_t) j];
            if (tj < t0 - 1.0e-6 || tj > t1 + 1.0e-6) continue;
            const int pv = (j + L.n - 1) % L.n, nx = (j + 1) % L.n;
            const float sp = valueOf (L.u[(size_t) pv]), sj = valueOf (L.u[(size_t) j]), sn = valueOf (L.u[(size_t) nx]);
            bool drop = false;
            if (! glide) drop = std::abs (sj - sp) < 1.0e-5f;
            else if (std::abs (L.b[(size_t) pv]) < 1.0e-4f && std::abs (L.b[(size_t) j]) < 1.0e-4f)
            {
                double tp = L.t[(size_t) pv], tn = L.t[(size_t) nx];
                if (tp >= tj) tp -= 1.0;
                if (tn <= tj) tn += 1.0;
                const double f = (tj - tp) / std::max (1.0e-9, tn - tp);
                drop = std::abs (sp + (sn - sp) * (float) f - sj) < 1.0e-4f;
            }
            if (drop) { L.remove (j); again = true; break; }
        }
    }
}

void TimeLane::paintCells (double fromT, float fromU, double toT, float toU)
{
    const double f = snapFrac();
    if (toT < fromT) { std::swap (fromT, toT); std::swap (fromU, toU); }
    const int last = juce::jmax (0, (int) std::ceil (1.0 / f - 1.0e-6) - 1);
    const int c0 = juce::jlimit (0, last, (int) std::floor (fromT / f + 1.0e-9));
    const int c1 = juce::jlimit (0, last, (int) std::floor (toT / f + 1.0e-9));
    const int cap = fxEdit() ? kFxNodes : kMaxNodes;
    for (int c = c0; c <= c1; ++c)
    {
        const double cs = (double) c * f, ce = std::min (1.0, (double) (c + 1) * f);
        const float u = c1 == c0 ? toU : fromU + (toU - fromU) * (float) (c - c0) / (float) (c1 - c0);
        for (int k = work.n - 1; k >= 0; --k)
        {
            const double tk = work.t[(size_t) k];
            if (tk >= cs - 1.0e-6 && tk < ce - 1.0e-6) work.remove (k);
        }
        if (work.n >= cap - 1) break;
        // what came after this step plays on as it did, so painting one step leaves the next one alone
        if (ce < 1.0 - 1.0e-6)
        {
            bool has = false;
            for (int k = 0; k < work.n; ++k) has = has || std::abs ((double) work.t[(size_t) k] - ce) < 1.0e-6;
            if (! has) work.add ((float) ce, editUOf (before, ce));
        }
        if (fxEdit() && work.n == 0 && cs > 1.0e-6) work.add (0.0f, 0.0f);
        work.add ((float) cs, u);
        work.tidy();
        paintLo = std::min (paintLo, cs);
        paintHi = std::max (paintHi, ce);
    }
}

void TimeLane::shapesMenu (juce::Component& target)
{
    const auto& list = shapes();
    juce::PopupMenu m;
    m.addSectionHeader ("SHAPES  replace the ALL lane with a ready-made curve");
    juce::StringArray groups;
    std::vector<juce::PopupMenu> subs;
    const int current = proc.getShapeIndex();
    for (int i = 0; i < (int) list.size(); ++i)
    {
        const auto& sh = list[(size_t) i];
        int gi = groups.indexOf (sh.group);
        if (gi < 0) { groups.add (sh.group); subs.emplace_back(); gi = groups.size() - 1; }
        subs[(size_t) gi].addItem (i + 1, juce::String (sh.name) + "   " + juce::String (sh.line), true, i == current);
    }
    for (int gi = 0; gi < groups.size(); ++gi) m.addSubMenu (groups[gi], subs[(size_t) gi]);
    m.addSeparator();
    m.addItem (1000, "Each shape turns into nodes you can move. Undo goes back to your own lane.", false);
    juce::Component::SafePointer<TimeLane> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target), [safe] (int r)
    {
        if (safe == nullptr || r <= 0 || r >= 1000) return;
        safe->proc.loadShape (r - 1);
        safe->repaint();
    });
}

void TimeLane::laneMenu (juce::Point<float> pos)
{
    juce::PopupMenu m;
    m.addSectionHeader (juce::String (laneName (editLane)) + " LANE");
    m.addItem (1, "Add a node here");
    m.addItem (2, "Straighten every bend", showBends());
    m.addItem (3, "Flip the lane back to front");
    m.addItem (4, fxEdit() ? "Clear the lane (off)" : "Clear the lane (normal speed)");
    const double t = snapT (xToT (pos.x), juce::ModifierKeys::currentModifiers.isShiftDown());
    const float u = snapU (yToU (pos.y), false);
    juce::Component::SafePointer<TimeLane> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe, t, u] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto& p = safe->proc;
        if (r == 1 || r == 2)
        {
            auto L = safe->readEdit();
            if (r == 1) safe->addNode (L, t, u);
            else for (int k = 0; k < L.n; ++k) L.b[(size_t) k] = 0.0f;
            p.beginEdit();
            safe->push (L);
            p.endEdit();
        }
        if (r == 3) safe->flipEdit();
        if (r == 4) safe->clearEdit();
        safe->repaint();
    });
}

void TimeLane::padRowMenu (int row)
{
    juce::PopupMenu m;
    m.addSectionHeader (juce::String (moveName (row)) + " ROW");
    const bool on = proc.getPlain (padRowOnId (row)) > 0.5f;
    m.addItem (1, on ? "Switch this row off (its steps stay)" : "Switch this row on");
    m.addItem (2, "Clear this row");
    m.addItem (3, "Clear every row");
    juce::Component::SafePointer<TimeLane> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe, row, on] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto& p = safe->proc;
        if (r == 1) p.setParamPlain (padRowOnId (row), on ? 0.0f : 1.0f);
        if (r == 2)
        {
            std::vector<std::pair<juce::String, float>> v;
            for (int w = 0; w < kPadRowWords; ++w) v.push_back ({ padRowId (row, w), 0.0f });
            p.setParamsAsOne (v);
        }
        if (r == 3) p.clearPadRows();
        safe->repaint();
    });
}

void TimeLane::stepMenu (int cell)
{
    const int step = stepOfCell (cell);
    juce::PopupMenu m;
    m.addSectionHeader ("STEP " + juce::String (step + 1));
    const int k = proc.chopAt (cell);
    static const char* names[] = { "Nothing", "RPT  repeat this step", "GATE  cut the warped sound", "SKIP  jump ahead", "GLCH  glitch burst" };
    for (int i = 0; i < 5; ++i) m.addItem (1 + i, names[i], true, i == k);
    m.addSeparator();
    const int cc = proc.ccFor (chopId (step));
    m.addItem (10, "MIDI learn: turn a knob to change this step");
    if (cc >= 0) m.addItem (11, "Forget CC " + juce::String (cc));
    m.addItem (12, "Clear every chop step");
    juce::Component::SafePointer<TimeLane> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe, cell, step] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto& p = safe->proc;
        if (r >= 1 && r <= 5) { p.beginEdit(); p.setChop (cell, r - 1); p.endEdit(); }
        if (r == 10) p.learnFor (chopId (step));
        if (r == 11) p.forget (chopId (step));
        if (r == 12) p.clearChops();
        safe->repaint();
    });
}

// ---------------------------------------------------------------------------- mouse
void TimeLane::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (vl >= 1.0) { Component::mouseWheelMove (e, w); return; }
    const double step = 1.0 / (double) juce::jmax (1, shownBars);
    const float d = std::abs (w.deltaX) > std::abs (w.deltaY) ? -w.deltaX : w.deltaY;
    if (std::abs (d) < 1.0e-4f) return;
    v0 = juce::jlimit (0.0, 1.0 - vl, v0 + (d < 0 ? step : -step));
    v0 = std::round (v0 / step) * step;
    repaint();
}

void TimeLane::mouseDown (const juce::MouseEvent& e)
{
    if (e.eventComponent == &dragMidi) return;
    const auto pos = e.position;
    const bool free = e.mods.isShiftDown();
    drag = Drag::none;

    if (const int c = columnAt (pos); c >= 0) { setEditLane (c); return; }

    if (! simple && editLane == lanePads)
    {
        // the names on the left switch a row on or off
        if (pos.x >= gx - kPadLabelW && pos.x < gx - 2.0f)
        {
            if (const int row = padRowAt (pos.y); row >= 0)
            {
                if (e.mods.isPopupMenu()) padRowMenu (row);
                else proc.setParamPlain (padRowOnId (row), proc.getPlain (padRowOnId (row)) > 0.5f ? 0.0f : 1.0f);
            }
            return;
        }
        const int row = padRowAt (pos.y), st = padStepAt (pos.x);
        if (row >= 0 && st >= 0)
        {
            if (e.mods.isPopupMenu()) { padRowMenu (row); return; }
            padPaintOn = e.mods.isShiftDown() ? false : ! proc.padStep (row, st);
            proc.beginEdit();
            drag = Drag::pads;
            padRow = row;
            lastPadStep = st;
            proc.setPadStep (row, st, padPaintOn);
            return;
        }
    }

    if (e.mods.isPopupMenu())
    {
        if (inSteps (pos)) stepMenu (xToCell (pos.x));
        else if (nodesEdit() && inGraph (pos))
        {
            if (const int k = hitNode (pos); k >= 0) deleteNode (k);
            else if (const int b = hitBend (pos); b >= 0) straighten (b);
            else laneMenu (pos);
        }
        return;
    }
    if (inSteps (pos))
    {
        const int c = xToCell (pos.x);
        const int k = proc.chopAt (c);
        paintKind = e.mods.isShiftDown() ? 0 : (k + 1) % (int) chopNames().size();
        proc.beginEdit();
        drag = Drag::chops;
        proc.setChop (c, paintKind);
        lastCell = c;
        return;
    }
    if (! nodesEdit() || ! inGraph (pos)) return;

    before = work = readEdit();
    showEdit (work);
    dragStart = dragNow = pos;
    proc.beginEdit();
    if (tool == Tool::nodes)
    {
        if (const int k = hitNode (pos); k >= 0)
        {
            drag = Drag::node;
            dragNode = k;
        }
        else if (const int b = hitBend (pos); b >= 0)
        {
            drag = Drag::bend;
            dragNode = b;
            bendFrom = work.b[(size_t) b];
            const float s0 = valueOf (work.u[(size_t) b]), s1 = valueOf (work.u[(size_t) ((b + 1) % work.n)]);
            bendSign = s1 >= s0 ? 1.0f : -1.0f;   // dragging up always bows the slide upwards
        }
        else
        {
            const int k2 = addNode (work, snapT (xToT (pos.x), free), snapU (yToU (pos.y), free));
            if (k2 >= 0)
            {
                push (work);
                drag = Drag::node;
                dragNode = lastAdded = k2;
                lastAddedAt = juce::Time::getMillisecondCounter();
            }
        }
    }
    else if (tool == Tool::draw)
    {
        drag = Drag::paint;
        paintLo = 1.0; paintHi = 0.0;
        lastT = xToT (pos.x);
        lastU = snapU (yToU (pos.y), free);
        paintCells (lastT, lastU, lastT, lastU);
        push (work);
    }
    else
    {
        drag = Drag::line;
        dragFromT = snapT (xToT (pos.x), free);
        dragFromU = snapU (yToU (pos.y), free);
    }
    if (drag == Drag::none) proc.endEdit();
    repaint();
}

void TimeLane::mouseDrag (const juce::MouseEvent& e)
{
    if (e.eventComponent == &dragMidi)
    {
        if (e.getDistanceFromDragStart() < 4 || drag != Drag::none) return;
        juce::File made;
        auto r = proc.writePadRowsMidi (made);
        dragNote = r.failed() ? r.getErrorMessage() : "Drop it on a MIDI track: " + made.getFileName();
        dragNoteUntil = juce::Time::getMillisecondCounter() + 6000;
        repaint();
        if (r.wasOk()) juce::DragAndDropContainer::performExternalDragDropOfFiles ({ made.getFullPathName() }, false, &dragMidi);
        return;
    }
    const auto pos = e.position;
    const bool free = e.mods.isShiftDown();
    dragNow = pos;
    switch (drag)
    {
        case Drag::pads:
        {
            const int st = padStepAt (juce::jlimit (gx, gx + gw - 0.5f, pos.x));
            if (st >= 0 && st != lastPadStep)
            {
                for (int i = std::min (st, lastPadStep); i <= std::max (st, lastPadStep); ++i) proc.setPadStep (padRow, i, padPaintOn);
                lastPadStep = st;
            }
            return;
        }
        case Drag::chops:
        {
            const int c = xToCell (pos.x);
            if (c != lastCell)
            {
                for (int i = std::min (c, lastCell); i <= std::max (c, lastCell); ++i) proc.setChop (i, paintKind);
                lastCell = c;
            }
            return;
        }
        case Drag::node:
        {
            const int k = dragNode;
            if (k < 0 || k >= work.n) return;
            double t = snapT (xToT (pos.x), free);
            const double gap = free ? 0.002 : snapFrac();
            const double lo = k > 0 ? (double) work.t[(size_t) k - 1] + gap : 0.0;
            const double hi = k + 1 < work.n ? (double) work.t[(size_t) k + 1] - gap : 1.0 - (free ? 1.0e-4 : gap * 0.5);
            if (lo <= hi) t = juce::jlimit (lo, hi, t);
            else t = work.t[(size_t) k];   // no room between its neighbours: it only moves up and down
            work.t[(size_t) k] = (float) t;
            work.u[(size_t) k] = snapU (yToU (pos.y), free);
            push (work);
            return;
        }
        case Drag::bend:
        {
            const int k = dragNode;
            if (k < 0 || k >= work.n) return;
            const float dy = pos.y - dragStart.y;
            work.b[(size_t) k] = juce::jlimit (-1.0f, 1.0f, bendFrom + bendSign * dy / (free ? 160.0f : 50.0f));
            push (work);
            return;
        }
        case Drag::paint:
        {
            const double t = xToT (pos.x);
            const float u = snapU (yToU (pos.y), free);
            paintCells (lastT, lastU, t, u);
            lastT = t; lastU = u;
            push (work);
            return;
        }
        case Drag::line:
        case Drag::none:
            repaint();
            return;
    }
}

void TimeLane::mouseUp (const juce::MouseEvent& e)
{
    if (e.eventComponent == &dragMidi)
    {
        if (e.mouseWasClicked())
        {
            dragNote = "Drag DRAG MIDI out of GLIS and onto a MIDI track to drop the pad rows there.";
            dragNoteUntil = juce::Time::getMillisecondCounter() + 6000;
            repaint();
        }
        return;
    }
    if (drag == Drag::none) return;
    const bool free = e.mods.isShiftDown();
    if (drag == Drag::paint)
    {
        simplifyRange (work, paintLo, paintHi);
        push (work);
    }
    else if (drag == Drag::line)
    {
        double a = dragFromT, b = snapT (xToT (e.position.x), free);
        float ua = dragFromU, ub = snapU (yToU (e.position.y), free);
        if (b < a) { std::swap (a, b); std::swap (ua, ub); }
        for (int k = work.n - 1; k >= 0; --k)
            if ((double) work.t[(size_t) k] > a + 1.0e-6 && (double) work.t[(size_t) k] < b - 1.0e-6) work.remove (k);
        addNode (work, b, ub);
        const int ka = addNode (work, a, ua);
        if (ka >= 0) work.b[(size_t) ka] = (tool == Tool::curve && b > a + 1.0e-6) ? kCurveBend : 0.0f;
        push (work);
    }
    drag = Drag::none;
    paintKind = -1;
    dragNode = -1;
    padRow = -1;
    proc.endEdit();
    repaint();
}

void TimeLane::mouseMove (const juce::MouseEvent& e)
{
    if (e.eventComponent == &dragMidi) return;
    const auto pos = e.position;
    const bool g = nodesEdit() && inGraph (pos);
    const int hn = g && tool == Tool::nodes ? hitNode (pos) : -1;
    const int hb = g && tool == Tool::nodes && hn < 0 ? hitBend (pos) : -1;
    const int hs = inSteps (pos) ? xToCell (pos.x) : -1;
    const int hc = columnAt (pos);
    const bool pads = ! simple && editLane == lanePads;
    const int hpr = pads ? padRowAt (pos.y) : -1;
    const int hps = pads && hpr >= 0 ? padStepAt (pos.x) : -1;
    if (hn != hoverNode || hb != hoverBend || hs != hoverStep || hc != hoverColumn || hpr != hoverPadRow || hps != hoverPadStep
        || (g && pos.getDistanceFrom (hoverPos) > 2.0f))
    {
        hoverNode = hn; hoverBend = hb; hoverStep = hs; hoverColumn = hc; hoverPadRow = hpr; hoverPadStep = hps;
        hoverPos = g ? pos : juce::Point<float> { -1.0f, -1.0f };
        const bool click = hs >= 0 || hc >= 0 || hps >= 0 || (pads && hpr >= 0);
        setMouseCursor (hn >= 0 ? juce::MouseCursor::DraggingHandCursor
                                : (hb >= 0 ? juce::MouseCursor::UpDownResizeCursor
                                           : (click ? juce::MouseCursor::PointingHandCursor
                                                    : (g ? juce::MouseCursor::CrosshairCursor : juce::MouseCursor::NormalCursor))));
        repaint();
    }
}

void TimeLane::mouseExit (const juce::MouseEvent& e)
{
    if (e.eventComponent == &dragMidi) return;
    hoverNode = hoverBend = hoverStep = hoverColumn = hoverPadRow = hoverPadStep = -1;
    hoverPos = { -1.0f, -1.0f };
    repaint();
}

void TimeLane::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.eventComponent == &dragMidi) return;
    if (tool != Tool::nodes || ! nodesEdit() || ! inGraph (e.position) || e.mods.isPopupMenu()) return;
    if (const int k = hitNode (e.position); k >= 0)
    {
        // a double-click on empty lane: the first click made this node, so it stays
        if (k == lastAdded && juce::Time::getMillisecondCounter() - lastAddedAt < 700) { lastAdded = -1; return; }
        deleteNode (k);
    }
    else if (const int b = hitBend (e.position); b >= 0) straighten (b);
    repaint();
}

juce::String TimeLane::getTooltip()
{
    if (dragNote.isNotEmpty() && juce::Time::getMillisecondCounter() < dragNoteUntil && dragMidi.isMouseOver()) return dragNote;
    const int beats = shownBars * shownNum;
    auto where = [this, beats] (double t)
    {
        const float at = (float) t * (float) beats;
        const int bar = (int) (at / (float) shownNum) + 1;
        const float beat = std::fmod (at, (float) shownNum) + 1.0f;
        const bool whole = std::abs (beat - std::round (beat)) < 0.01f;
        return "Bar " + juce::String (bar) + " beat " + (whole ? juce::String ((int) std::round (beat)) : juce::String (beat, 2));
    };
    if (hoverColumn >= 0)
    {
        static const char* tips[] = {
            "ALL: the whole picture. Its nodes set the main speed, and the lanes below play on top.",
            "FAST: its own lane. Raise it where the pattern should speed up, up to 2x.",
            "SLOW: its own lane. Raise it where the pattern should slow down, to a quarter speed at the top.",
            "STOP: its own lane. Raise it where the pattern should stop, ramps make tape stops.",
            "REVERSE: its own lane. Half way stops it, the top plays it backwards.",
            "CHOPS: the steps under the lane, big enough to click. RPT, GATE, SKIP and GLCH.",
            "PADS: a row of 1/8 steps for each pad. A lit step plays that pad on the beat." };
        return tips[hoverColumn];
    }
    if (hoverPadRow >= 0)
    {
        if (hoverPadStep < 0) return juce::String (moveName (hoverPadRow)) + ": click to switch this row off or on, right-click for more.";
        return juce::String (moveName (hoverPadRow)) + ", " + where ((double) hoverPadStep * 0.5 / shownPatternQ)
             + ": click to light this 1/8 step, drag to light more, shift-drag to clear.";
    }
    if (hoverNode >= 0 && hoverNode < shown.n)
        return "Node at " + where (shown.t[(size_t) hoverNode]) + ": " + valueText (shown.u[(size_t) hoverNode])
             + ". Drag to move it (it snaps to the GRID, hold SHIFT to place it freely). Double-click or right-click to delete it.";
    if (hoverBend >= 0)
        return "Drag up or down to bend this slide, like a curve in your DAW's automation. Double-click or right-click straightens it.";
    if (hoverPos.x >= 0.0f)
    {
        const double t = xToT (hoverPos.x);
        const juce::String here = where (t) + ": " + (fxEdit() ? valueText (editU (t)) : speedText (speedAt (t))) + ". ";
        switch (tool)
        {
            case Tool::nodes: return here + "Click to add a node (it snaps to the GRID, hold SHIFT to place it freely). Right-click for more.";
            case Tool::draw:  return here + "Drag to paint the lane one grid step at a time.";
            default:          return here + "Drag from here to where the ramp should end.";
        }
    }
    if (hoverStep >= 0)
    {
        const int st = stepOfCell (hoverStep);
        const int k = proc.chopAt (hoverStep);
        const juce::String again = hoverStep >= shownChopLen ? " (step " + juce::String (st + 1) + " playing again)" : juce::String();
        return "Step " + juce::String (st + 1) + again + ": " + juce::String (chopTip (k))
             + ". Click to change it, drag to paint more steps, shift-click to clear, right-click for the list.";
    }
    return {};
}

// ---------------------------------------------------------------------------- update
void TimeLane::update()
{
    if (const int want = (int) proc.apvts.state.getProperty ("edit_lane", 0); want != editLane) setEditLane (want);
    bool changed = false;
    auto same = [] (const LaneNodes& a, const LaneNodes& b)
    {
        if (a.n != b.n) return false;
        for (int i = 0; i < a.n; ++i)
            if (std::abs (a.t[(size_t) i] - b.t[(size_t) i]) > 1.0e-6f || std::abs (a.u[(size_t) i] - b.u[(size_t) i]) > 1.0e-6f
                || std::abs (a.b[(size_t) i] - b.b[(size_t) i]) > 1.0e-6f) return false;
        return true;
    };
    if (drag == Drag::none)
    {
        const auto all = proc.getNodes();
        if (! same (all, shownAll)) { shownAll = all; changed = true; }
        for (int k = 0; k < kNumFxLanes; ++k)
        {
            const auto L = proc.getFxNodes (k);
            if (! same (L, shownFx[(size_t) k])) { shownFx[(size_t) k] = L; changed = true; }
        }
        const auto& ed = fxEdit() ? shownFx[(size_t) (editLane - laneFast)] : shownAll;
        if (! same (ed, shown)) { shown = ed; changed = true; }
    }
    const int len = proc.chopLength();
    if (len != shownChopLen) { shownChopLen = len; changed = true; }
    for (int i = 0; i < kMaxSteps; ++i)
    {
        const int k = (int) std::lround (proc.getPlain (chopId (i)));
        if (k != shownChop[(size_t) i]) { shownChop[(size_t) i] = k; changed = true; }
    }
    for (int m = 0; m < kNumMoves; ++m)
    {
        const bool on = proc.getPlain (padRowOnId (m)) > 0.5f;
        if (on != shownPadOn[(size_t) m]) { shownPadOn[(size_t) m] = on; changed = true; }
        for (int w = 0; w < kPadRowWords; ++w)
        {
            const int bits = (int) std::lround (proc.getPlain (padRowId (m, w)));
            for (int b = 0; b < 16; ++b)
            {
                const bool lit = ((bits >> b) & 1) != 0;
                auto& s = shownPad[(size_t) m][(size_t) (w * 16 + b)];
                if (lit != s) { s = lit; changed = true; }
            }
        }
    }
    const int sh = proc.getShapeIndex();
    if (sh != shownShape)
    {
        shownShape = sh;
        shapeName.setButtonText (sh >= 0 && sh < (int) shapes().size() ? juce::String (shapes()[(size_t) sh].name) : juce::String ("Your own lane"));
    }

    auto& e = proc.getEngine();
    const int pat = (int) std::lround (proc.getPlain ("pattern"));
    const int lng = (int) std::lround (proc.getPlain ("long_len"));
    const int gl = (int) std::lround (proc.getPlain ("glide"));
    const int num = e.sigNum.load(), den = e.sigDen.load();
    const int gr = (int) std::lround (proc.getPlain ("grid"));
    if (pat != shownPattern || lng != shownLong || gl != shownGlide || num != shownNum || den != shownDen || gr != shownGrid)
    {
        const bool barsChanged = lengthBars (pat, lng) != shownBars;
        shownPattern = pat; shownLong = lng; shownGlide = gl; shownNum = juce::jlimit (1, 16, num); shownDen = den; shownGrid = gr;
        shownBars = lengthBars (pat, lng);
        shownPatternQ = (double) shownBars * (double) shownNum * 4.0 / (double) juce::jmax (1, den);
        shownCells = gridStepCount (gr, shownPatternQ);
        shownCellFrac = (float) (gridStepQ (gr, shownPatternQ) / shownPatternQ);
        if (barsChanged) { wave.fill (0.0f); layout(); }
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

    // zoomed in: the view follows the playhead while you aren't working on the lane
    if (vl < 1.0 && drag == Drag::none && hoverPos.x < 0.0f && hoverStep < 0 && hoverPadStep < 0 && ph >= 0.0f
        && ((double) ph < v0 || (double) ph >= v0 + vl))
    {
        v0 = juce::jlimit (0.0, 1.0 - vl, std::floor ((double) ph / vl) * vl);
        changed = true;
    }

    // a move that plays leaves its colour on the lane
    const int active = e.movesActive.load();
    for (int m = 0; m < kNumMoves; ++m)
    {
        auto& tr = trails[(size_t) m];
        const bool on = (active >> m) & 1;
        if (on && ! tr.on) { tr.on = true; tr.from = tr.to = ph; tr.fade = 1.0f; changed = true; }
        else if (on) { tr.to = ph; tr.fade = 1.0f; }
        else if (tr.on) tr.on = false;
        else if (tr.fade > 0.0f) { tr.fade = std::max (0.0f, tr.fade - 0.06f); changed = true; }
    }

    const float sp = e.speedNow.load();
    if (std::abs (ph - shownPhase) > 1.0e-4f || std::abs (sp - shownSpeed) > 1.0e-3f) changed = true;
    shownPhase = ph;
    shownSpeed = sp;
    if (changed) repaint();
}

// ---------------------------------------------------------------------------- paint
void TimeLane::paintColumn (juce::Graphics& g)
{
    for (int i = 0; i < numLanes; ++i)
    {
        const auto r = columnButton (i);
        const bool sel = i == editLane, hot = i == hoverColumn;
        const auto c = laneColour (i);
        g.setColour (sel ? c.withAlpha (0.2f) : (hot ? col::panel2.brighter (0.08f) : col::panel2));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (sel ? c : (hot ? col::edge.brighter (0.4f) : col::edge));
        g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, sel ? 1.4f : 1.0f);
        juce::String sub;
        bool has = true;
        if (i == laneAll) sub = laneSub (0, 0);
        else if (i <= laneRev) { const int n = shownFx[(size_t) (i - 1)].n; sub = laneSub (i, n); has = n > 0; }
        else if (i == laneChops)
        {
            int n = 0;
            for (int s = 0; s < shownChopLen; ++s) n += shownChop[(size_t) s] > 0 ? 1 : 0;
            sub = n == 0 ? juce::String ("empty") : (n == 1 ? juce::String ("1 step") : juce::String (n) + " steps");
            has = n > 0;
        }
        else
        {
            int hits = 0, rows = 0;
            for (int m = 0; m < kNumMoves; ++m)
            {
                bool any = false, last = false;
                for (int s = 0; s < kPadRowSteps; ++s) { const bool on = shownPad[(size_t) m][(size_t) s]; if (on && ! last) ++hits; any = any || on; last = on; }
                rows += any ? 1 : 0;
            }
            sub = hits == 0 ? juce::String ("empty") : juce::String (rows) + (rows == 1 ? " row, " : " rows, ") + juce::String (hits) + (hits == 1 ? " hit" : " hits");
            has = hits > 0;
        }
        g.setColour (has || i == laneAll ? c : c.withAlpha (0.35f));
        g.fillEllipse (r.getX() + 8.0f, r.getY() + 6.0f, 6.0f, 6.0f);
        text (g, r.getX() + 20.0f, r.getY() + 2.5f, laneName (i), sel ? col::ink : col::label, 8.0f, W::extraBold, -1, 1.2f);
        text (g, r.getX() + 20.0f, r.getY() + 13.0f, sub, sel ? col::label : col::faint, 6.5f, W::regular);
    }
}

void TimeLane::paintRuler (juce::Graphics& g, float top, float bottom)
{
    const int beats = shownBars * shownNum;
    const float pxBeat = gw / (float) ((double) beats * vl);
    const float pxBar = pxBeat * (float) shownNum;
    int labelEvery = 1;   // in bars
    while (pxBar * (float) labelEvery < 22.0f && labelEvery < 16) labelEvery *= 2;
    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (juce::Rectangle<float> (gx, top - 14.0f, gw + 1.0f, bottom - top + 14.0f).toNearestInt());
    for (int b = 0; b <= beats; ++b)
    {
        const float x = tToX ((double) b / (double) beats);
        if (x < gx - 1.0f || x > gx + gw + 1.0f) continue;
        const bool barLine = b % shownNum == 0;
        if (! barLine && pxBeat < 6.0f) continue;
        if (b > 0 && b < beats)
        {
            g.setColour (barLine ? col::edge.brighter (0.35f) : col::edge.withAlpha (0.55f));
            g.drawVerticalLine ((int) std::round (x), top, bottom);
        }
        if (b >= beats) continue;
        const int bar = b / shownNum;
        if (pxBeat >= 30.0f)
            text (g, x + 3.0f, top - 11.0f, juce::String (bar + 1) + "." + juce::String (b % shownNum + 1), barLine ? col::label : col::faint, 6.5f, W::bold);
        else if (barLine && bar % labelEvery == 0)
        {
            g.setColour (col::label);
            g.fillRect (x, top - 11.0f, 1.0f, 8.0f);
            text (g, x + 3.0f, top - 11.0f, juce::String (bar + 1), col::label, 6.5f, W::bold);
        }
    }
}

void TimeLane::paintSpeed (juce::Graphics& g, bool main)
{
    // what plays: sampled exactly as the engine plays it, coloured by what each stretch does
    constexpr int M = 450;
    std::array<float, M + 1> ys {};
    std::array<int, M + 1> zs {};
    for (int i = 0; i <= M; ++i)
    {
        const double t = v0 + vl * (double) i / (double) M;
        const float s = speedAt (std::min (t, 1.0 - 1.0e-9));
        ys[(size_t) i] = uToY (speedToLane (s));
        zs[(size_t) i] = speedZone (s);
    }
    const float y1x = uToY (kLaneNormal);
    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (juce::Rectangle<float> (gx, gy - 2.0f, gw, gh + 4.0f).toNearestInt());
    if (! main) g.setOpacity (0.28f);
    int i = 0;
    while (i < M)
    {
        const int z = zs[(size_t) i];
        int j = i;
        while (j + 1 < M && zs[(size_t) (j + 1)] == z) ++j;
        const int end = j + 1;
        if (z != 0 && main)
        {
            juce::Path fill;
            fill.startNewSubPath (gx + gw * (float) i / M, y1x);
            for (int k = i; k <= end; ++k) fill.lineTo (gx + gw * (float) k / M, ys[(size_t) k]);
            fill.lineTo (gx + gw * (float) end / M, y1x);
            fill.closeSubPath();
            const auto c = zoneColour (z);
            const float yMost = z == 4 ? gy : gy + gh;
            g.setGradientFill (juce::ColourGradient (c.withAlpha (0.1f), 0.0f, y1x, c.withAlpha (0.36f), 0.0f, yMost, false));
            g.fillPath (fill);
        }
        juce::Path seg;
        seg.startNewSubPath (gx + gw * (float) i / M, ys[(size_t) i]);
        for (int k = i + 1; k <= end; ++k) seg.lineTo (gx + gw * (float) k / M, ys[(size_t) k]);
        const auto c = zoneColour (z);
        if (main)
        {
            g.setColour (c.withAlpha (0.18f));
            g.strokePath (seg, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setColour (c);
        g.strokePath (seg, juce::PathStrokeType (main ? 1.8f : 1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        i = end;
    }
}

void TimeLane::paintFxLanes (juce::Graphics& g)
{
    // FAST, SLOW, STOP and REVERSE on their own scale (bottom: off, top: all of it): the one being edited bright,
    // the others faint behind it
    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (juce::Rectangle<float> (gx, gy - 2.0f, gw, gh + 4.0f).toNearestInt());
    constexpr int M = 400;
    const bool glide = shownGlide > 0;
    for (int pass = 0; pass < 2; ++pass)
        for (int k = 0; k < kNumFxLanes; ++k)
        {
            const bool sel = editLane == laneFast + k;
            if ((pass == 0) == sel) continue;
            const auto& L = sel ? shown : shownFx[(size_t) k];
            if (L.n == 0) continue;
            const auto c = laneColour (laneFast + k);
            juce::Path p, fill;
            for (int i = 0; i <= M; ++i)
            {
                const double t = v0 + vl * (double) i / (double) M;
                const float y = uToY (nodeValueAt (L, glide, std::min (t, 1.0 - 1.0e-9)));
                const float x = gx + gw * (float) i / M;
                if (i == 0) { p.startNewSubPath (x, y); fill.startNewSubPath (x, gy + gh); fill.lineTo (x, y); }
                else { p.lineTo (x, y); fill.lineTo (x, y); }
            }
            fill.lineTo (gx + gw, gy + gh);
            fill.closeSubPath();
            if (sel)
            {
                g.setGradientFill (juce::ColourGradient (c.withAlpha (0.38f), 0.0f, gy, c.withAlpha (0.08f), 0.0f, gy + gh, false));
                g.fillPath (fill);
                g.setColour (c.withAlpha (0.2f));
                g.strokePath (p, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.setColour (c);
                g.strokePath (p, juce::PathStrokeType (1.9f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            else
            {
                g.setColour (c.withAlpha (0.35f));
                g.strokePath (p, juce::PathStrokeType (1.1f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
        }
    if (fxEdit() && shown.n == 0)
    {
        g.setColour (laneColour (editLane).withAlpha (0.8f));
        g.fillRect (gx, gy + gh - 1.5f, gw, 1.5f);
        text (g, gx + gw * 0.5f, gy + gh * 0.5f - 6.0f, juce::String (laneName (editLane)) + " is off: click to add a node, or DRAW, LINE or CURVE",
              col::faint, 8.0f, W::medium, 0);
    }
}

void TimeLane::paintNodes (juce::Graphics& g)
{
    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (juce::Rectangle<float> (gx - 8.0f, gy - 8.0f, gw + 16.0f, gh + 16.0f).toNearestInt());
    // bend handles, between nodes, on GLIDE
    if (showBends() && tool == Tool::nodes)
    {
        for (int i = 0; i < shown.n; ++i)
        {
            const double t0 = shown.t[(size_t) i];
            const double t1 = i + 1 < shown.n ? (double) shown.t[(size_t) i + 1] : (double) shown.t[0] + 1.0;
            if ((t1 - t0) * gw / vl < 22.0) continue;
            const float s0 = valueOf (shown.u[(size_t) i]), s1 = valueOf (shown.u[(size_t) ((i + 1) % shown.n)]);
            if (std::abs (s1 - s0) < 1.0e-3f) continue;
            const auto p = bendHandle (i);
            const bool hot = i == hoverBend || (drag == Drag::bend && i == dragNode);
            const bool bent = std::abs (shown.b[(size_t) i]) > 1.0e-3f;
            g.setColour (col::bg);
            g.fillEllipse (p.x - 4.0f, p.y - 4.0f, 8.0f, 8.0f);
            g.setColour (hot ? juce::Colours::white : (bent ? col::ink.withAlpha (0.85f) : col::label.withAlpha (0.6f)));
            g.drawEllipse (p.x - 3.5f, p.y - 3.5f, 7.0f, 7.0f, hot ? 1.6f : 1.1f);
            if (bent || hot) g.fillEllipse (p.x - 1.5f, p.y - 1.5f, 3.0f, 3.0f);
        }
    }

    // ALL with lanes on top: the ALL lane's own line, so its nodes have something to sit on
    if (editLane == laneAll)
    {
        bool anyFx = false;
        for (auto& L : shownFx) anyFx = anyFx || L.n > 0;
        if (anyFx)
        {
            juce::Path p;
            for (int i = 0; i <= 300; ++i)
            {
                const double t = v0 + vl * (double) i / 300.0;
                const juce::Point<float> pt (gx + gw * (float) i / 300.0f, uToY (editU (std::min (t, 1.0 - 1.0e-9))));
                if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
            }
            juce::Path dashed;
            const float dash[] = { 3.0f, 3.0f };
            juce::PathStrokeType (1.0f).createDashedStroke (dashed, p, dash, 2);
            g.setColour (col::ink.withAlpha (0.45f));
            g.fillPath (dashed);
        }
    }

    for (int i = 0; i < shown.n; ++i)
    {
        const auto p = nodePos (i);
        const bool hot = i == hoverNode || ((drag == Drag::node) && i == dragNode);
        const auto c = nodeColour (shown.u[(size_t) i]);
        const float d = hot ? 11.0f : (tool == Tool::nodes ? 8.0f : 6.0f);
        g.setColour (col::bg);
        g.fillEllipse (p.x - d * 0.5f - 1.5f, p.y - d * 0.5f - 1.5f, d + 3.0f, d + 3.0f);
        g.setColour (c);
        g.fillEllipse (p.x - d * 0.5f, p.y - d * 0.5f, d, d);
        g.setColour (hot ? juce::Colours::white : c.brighter (0.6f));
        g.drawEllipse (p.x - d * 0.5f, p.y - d * 0.5f, d, d, hot ? 1.5f : 0.8f);
    }

    const int beats = shownBars * shownNum;
    if (drag == Drag::node && dragNode >= 0 && dragNode < shown.n)
    {
        const auto p = nodePos (dragNode);
        const float at = shown.t[(size_t) dragNode] * (float) beats;
        const float beat = std::fmod (at, (float) shownNum) + 1.0f;
        const bool whole = std::abs (beat - std::round (beat)) < 0.01f;
        const juce::String t = juce::String ((int) (at / (float) shownNum) + 1) + "." + (whole ? juce::String ((int) std::round (beat)) : juce::String (beat, 2))
                             + "   " + valueText (shown.u[(size_t) dragNode]);
        const auto f = LnF::inter (W::bold, 7.5f);
        const float tw = juce::GlyphArrangement::getStringWidth (f, t) + 14.0f;
        float bx = p.x + 10.0f;
        if (bx + tw > gx + gw) bx = p.x - 10.0f - tw;
        const float by = juce::jlimit (gy, gy + gh - 15.0f, p.y - 22.0f < gy ? p.y + 8.0f : p.y - 22.0f);
        const juce::Rectangle<float> box (bx, by, tw, 15.0f);
        g.setColour (col::bg.withAlpha (0.95f));
        g.fillRoundedRectangle (box, 4.0f);
        g.setColour (nodeColour (shown.u[(size_t) dragNode]));
        g.drawRoundedRectangle (box, 4.0f, 1.0f);
        text (g, box.getCentreX(), box.getY() + 3.0f, t, col::ink, 7.5f, W::bold, 0);
    }

    if (drag == Drag::line)
    {
        const bool free = juce::ModifierKeys::currentModifiers.isShiftDown();
        double a = dragFromT, b = snapT (xToT (dragNow.x), free);
        float ua = dragFromU, ub = snapU (yToU (dragNow.y), free);
        if (b < a) { std::swap (a, b); std::swap (ua, ub); }
        const float sa = valueOf (ua), sb = valueOf (ub);
        juce::Path pre;
        for (int i = 0; i <= 48; ++i)
        {
            const float f = (float) i / 48.0f;
            const float s = sa + (sb - sa) * bendCurve (f, tool == Tool::curve ? kCurveBend : 0.0f);
            const juce::Point<float> pt (tToX (a + (b - a) * f), uToY (fxEdit() ? s : speedToLane (s)));
            if (i == 0) pre.startNewSubPath (pt); else pre.lineTo (pt);
        }
        juce::Path dashed;
        const float dash[] = { 4.0f, 3.0f };
        juce::PathStrokeType (1.5f).createDashedStroke (dashed, pre, dash, 2);
        g.setColour (juce::Colours::white.withAlpha (0.85f));
        g.fillPath (dashed);
    }
}

void TimeLane::paintSteps (juce::Graphics& g)
{
    const auto area = stepsArea();
    const bool tall = area.getHeight() > 40.0f;
    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (area.toNearestInt());
    const float w = cellW();
    const int first = juce::jmax (0, (int) std::floor (v0 / (double) shownCellFrac) - 1);
    const int last = juce::jmin (cells() - 1, (int) std::ceil ((v0 + vl) / (double) shownCellFrac) + 1);
    for (int i = first; i <= last; ++i)
    {
        const auto full = stepCell (i);
        if (full.getWidth() < 1.5f) continue;
        const auto cell = full.withTrimmedLeft (w >= 4.0f ? 1.0f : 0.0f).withTrimmedRight (w >= 4.0f ? 1.0f : 0.0f);
        const int k = shownChop[(size_t) stepOfCell (i)];
        const bool hot = i == hoverStep;
        const bool again = i >= shownChopLen;
        juce::Graphics::ScopedSaveState s2 (g);
        if (again) g.setOpacity (0.55f);
        const float rad = std::min (3.0f, cell.getWidth() * 0.3f);
        if (k == 0)
        {
            g.setColour (hot ? col::track.brighter (0.25f) : col::track.withAlpha (0.85f));
            g.fillRoundedRectangle (cell, rad);
        }
        else
        {
            const auto c = chopColour (k);
            g.setGradientFill (juce::ColourGradient (c.brighter (0.2f), 0.0f, cell.getY(), c.darker (0.2f), 0.0f, cell.getBottom(), false));
            g.fillRoundedRectangle (cell, rad);
            if (cell.getWidth() >= 16.0f)
                text (g, cell.getCentreX(), cell.getCentreY() - 4.5f, chopNames()[(size_t) k], col::onInk,
                      cell.getWidth() >= 24.0f ? (tall ? 7.0f : 6.0f) : 5.0f, W::extraBold, 0, 0.3f);
            if (hot) { g.setColour (juce::Colours::white.withAlpha (0.7f)); g.drawRoundedRectangle (cell, rad, 1.0f); }
        }
        if (tall && cell.getWidth() >= 14.0f && i < shownChopLen)
            text (g, cell.getCentreX(), cell.getBottom() - 11.0f, juce::String (stepOfCell (i) + 1), k == 0 ? col::faint : col::onInk.withAlpha (0.7f), 6.0f, W::bold, 0);
    }
}

void TimeLane::paintPads (juce::Graphics& g)
{
    const int steps = padSteps();
    // names on the left: a dot that switches the row off and on
    for (int m = 0; m < kNumMoves; ++m)
    {
        const auto r = padCell (m, 0);
        const auto c = moveColour (m);
        const bool on = shownPadOn[(size_t) m];
        const float y = r.getCentreY();
        const bool hot = hoverPadRow == m && hoverPadStep < 0;
        g.setColour (on ? c : col::faint);
        g.fillEllipse (gx - kPadLabelW + 2.0f, y - 3.5f, 7.0f, 7.0f);
        text (g, gx - kPadLabelW + 14.0f, y - 5.0f, moveName (m), on ? (hot ? col::ink : col::label) : col::faint, 7.0f, W::extraBold, -1, 0.8f);
    }
    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (juce::Rectangle<float> (gx, gy, gw, gh).toNearestInt());
    const double f = 0.5 / shownPatternQ;
    const int first = juce::jmax (0, (int) std::floor (v0 / f) - 1);
    const int last = juce::jmin (steps - 1, (int) std::ceil ((v0 + vl) / f) + 1);
    for (int m = 0; m < kNumMoves; ++m)
    {
        const auto c = moveColour (m);
        const bool on = shownPadOn[(size_t) m];
        for (int i = first; i <= last; ++i)
        {
            auto cell = padCell (m, i).reduced (cellW() >= 0.0f ? 0.8f : 0.0f, 1.5f);
            const bool lit = shownPad[(size_t) m][(size_t) i];
            const bool hot = hoverPadRow == m && hoverPadStep == i;
            if (! lit)
            {
                g.setColour (hot ? col::track.brighter (0.3f) : ((i / 2) % 2 == 0 ? col::track.withAlpha (0.75f) : col::track.withAlpha (0.55f)));
                g.fillRoundedRectangle (cell, 2.0f);
                continue;
            }
            // a run of lit steps reads as one bar of colour
            const bool prev = i > 0 && shownPad[(size_t) m][(size_t) (i - 1)];
            const bool next = i + 1 < steps && shownPad[(size_t) m][(size_t) (i + 1)];
            if (prev) cell.setLeft (cell.getX() - 1.6f);
            if (next) cell.setRight (cell.getRight() + 1.6f);
            g.setColour (on ? c : c.withAlpha (0.3f));
            g.fillRoundedRectangle (cell, 2.5f);
            if (hot) { g.setColour (juce::Colours::white.withAlpha (0.7f)); g.drawRoundedRectangle (cell, 2.5f, 1.0f); }
        }
    }
}

void TimeLane::paintPlayhead (juce::Graphics& g)
{
    if (shownPhase < 0.0f) return;
    const float x = tToX (juce::jlimit (0.0f, 1.0f, shownPhase));
    if (x < gx - 1.0f || x > gx + gw + 1.0f) return;
    const auto area = stepsArea();
    g.setColour (juce::Colours::white.withAlpha (0.85f));
    g.fillRect (x - 0.5f, gy, 1.2f, area.getBottom() - gy);
    if (editLane == lanePads || editLane == laneChops) return;
    const float y = uToY (speedToLane (shownSpeed));
    const auto zc = zoneColour (speedZone (shownSpeed));
    if (! fxEdit())
    {
        g.setColour (zc.withAlpha (0.4f));
        g.fillEllipse (x - 7.0f, y - 7.0f, 14.0f, 14.0f);
        g.setColour (juce::Colours::white);
        g.fillEllipse (x - 4.0f, y - 4.0f, 8.0f, 8.0f);
    }
    const int beats = shownBars * shownNum;
    const float at = shownPhase * (float) beats;
    const int bar = (int) (at / (float) shownNum) + 1;
    const int beat = (int) std::fmod (at, (float) shownNum) + 1;
    const juce::String t = juce::String (bar) + "." + juce::String (beat) + "   " + speedText (shownSpeed);
    const auto f = LnF::inter (W::bold, 7.5f);
    const float tw = juce::GlyphArrangement::getStringWidth (f, t) + 14.0f;
    float bx = x + 8.0f;
    if (bx + tw > gx + gw) bx = x - 8.0f - tw;
    const juce::Rectangle<float> box (bx, gy + 4.0f, tw, 15.0f);
    g.setColour (col::bg.withAlpha (0.92f));
    g.fillRoundedRectangle (box, 4.0f);
    g.setColour (zc.withAlpha (0.8f));
    g.drawRoundedRectangle (box, 4.0f, 1.0f);
    text (g, box.getCentreX(), box.getY() + 3.0f, t, col::ink, 7.5f, W::bold, 0);
}

void TimeLane::paintFooter (juce::Graphics& g)
{
    if (simple)
    {
        text (g, gx + gw, cy + ch + 8.0f, "click a step: RPT, GATE, SKIP, GLCH", col::faint, 7.5f, W::regular, 1);
        return;
    }
    const float y = 216.0f;
    smallLabel (g, kFooterX, y, "GRID");
    smallLabel (g, kFooterX + 290.0f, y, "ZOOM");
    if (editLane == lanePads)
    {
        const bool note = dragNote.isNotEmpty() && juce::Time::getMillisecondCounter() < dragNoteUntil;
        text (g, 850.0f, y - 1.0f, note ? dragNote : juce::String ("each row fires its pad on the beat"), note ? col::acc : col::muted, 7.5f, W::regular, 1);
        return;
    }
    float x = kFooterX + 462.0f;
    auto key = [&] (juce::Colour c, const char* name)
    {
        g.setColour (c);
        g.fillRoundedRectangle (x, y + 1.0f, 7.0f, 7.0f, 2.0f);
        x = text (g, x + 10.0f, y, name, col::label, 7.0f, W::bold, -1, 0.5f) + 8.0f;
    };
    key (col::fxFast, "FAST"); key (col::fxSlow, "SLOW"); key (col::fxStop, "STOP"); key (col::fxRev, "REV");
    x += 4.0f;
    x = text (g, x, y, "CHOPS", col::faint, 6.5f, W::extraBold, -1, 1.0f) + 7.0f;
    key (col::fxRpt, "RPT"); key (col::fxGate, "GATE"); key (col::fxSkip, "SKIP"); key (col::fxGlch, "GLCH");
}

void TimeLane::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    drawPanel (g, r, true, false);
    if (simple)
    {
        text (g, 16.0f, 12.0f, "PATTERN", col::acc, 10.5f, W::extraBold, -1, 3.2f);
        text (g, 100.0f, 13.5f, "pick a shape, click the steps", col::label, 8.5f, W::regular);
        smallLabel (g, 16.0f, 38.0f, "SHAPE");
        smallLabel (g, 16.0f, 80.0f, "GRID");
        text (g, 104.0f, 123.0f, "every lane in FULL", col::faint, 7.5f, W::regular);
    }
    else
    {
        text (g, 16.0f, 12.0f, "TIME LANE", col::acc, 10.5f, W::extraBold, -1, 3.2f);
        text (g, 112.0f, 13.5f, "pick a lane on the left, edit it on its own", col::label, 8.5f, W::regular);
        text (g, 367.0f, 14.5f, "LANES", col::faint, 6.5f, W::bold, -1, 1.0f);
        text (g, 415.0f, 14.5f, "STEPS", col::faint, 6.5f, W::bold, -1, 1.0f);
        smallLabel (g, 732.0f, 15.0f, "", 1);
        paintColumn (g);
    }

    const juce::Rectangle<float> graph (gx, gy, gw, gh);
    const bool pads = ! simple && editLane == lanePads;
    const bool chops = ! simple && editLane == laneChops;
    if (! chops)
    {
        g.setColour (col::bg.withAlpha (0.55f));
        g.fillRect (graph);
    }
    paintRuler (g, gy, stepsArea().getBottom());

    if (pads) paintPads (g);
    else if (! chops)
    {
        // the scale on the left of the graph
        struct Mark { float u; juce::String label; juce::Colour c; };
        std::vector<Mark> marks;
        if (fxEdit())
        {
            const auto c = laneColour (editLane);
            static const char* top[] = { "2x", "\xc2\xbc" "x", "STOP", "REV" };
            static const char* mid[] = { "1.5x", "\xe2\x85\x9dx", "\xc2\xbd", "STOP" };
            const int k = editLane - laneFast;
            marks = { { 1.0f, juce::String (juce::CharPointer_UTF8 (top[k])), c }, { 0.5f, juce::String (juce::CharPointer_UTF8 (mid[k])), c.withAlpha (0.7f) },
                      { 0.0f, "OFF", col::muted } };
        }
        else
            marks = { { 1.0f, "2x", col::fxFast }, { 0.75f, "1x", col::acc }, { 0.5f, juce::String (juce::CharPointer_UTF8 ("\xc2\xbd")), col::fxSlow },
                      { 0.25f, "STOP", col::fxStop }, { 0.0f, "REV", col::fxRev } };
        for (const auto& m : marks)
        {
            const float y = uToY (m.u);
            g.setColour ((! fxEdit() && m.u == 0.75f) ? col::acc.withAlpha (0.3f) : col::edge.withAlpha (0.8f));
            g.drawHorizontalLine ((int) std::round (y), gx, gx + gw);
            if (simple) text (g, gx - 6.0f, y - 5.5f, m.label, m.c.withAlpha (0.9f), 7.0f, W::bold, 1);
            else text (g, gx + 4.0f, y - (m.u > 0.9f ? -2.0f : 10.0f), m.label, m.c.withAlpha (0.75f), 6.5f, W::bold, -1);
        }

        // where nodes snap: the GRID (or 1/32 of the pattern on AUTO)
        if (nodesEdit())
        {
            const float w = gw * (float) (snapFrac() / vl);
            if (w >= 5.0f)
            {
                juce::Graphics::ScopedSaveState ss (g);
                g.reduceClipRegion (graph.toNearestInt());
                g.setColour (col::edge.withAlpha (shownGrid > 0 ? 0.3f : 0.16f));
                const double f = snapFrac();
                for (int k = 1; (double) k * f < 1.0 - 1.0e-9; ++k)
                {
                    const float x = tToX ((double) k * f);
                    if (x > gx && x < gx + gw) g.drawVerticalLine ((int) std::round (x), gy, gy + gh);
                }
            }
        }

        if (! fxEdit())
        {
            // the output's level along the pattern
            {
                juce::Graphics::ScopedSaveState ss (g);
                g.reduceClipRegion (graph.toNearestInt());
                const float mid = uToY (0.62f);
                g.setColour (col::label.withAlpha (0.11f));
                const int n = (int) wave.size();
                for (int k = 0; k < n; ++k)
                {
                    const float x0 = tToX ((double) k / n), x1 = tToX ((double) (k + 1) / n);
                    if (x1 < gx || x0 > gx + gw) continue;
                    const float a = std::sqrt (wave[(size_t) k]) * gh * 0.42f;
                    if (a > 0.5f) g.fillRect (x0, mid - a, std::max (1.0f, (x1 - x0) * 0.55f), a * 2.0f);
                }
            }
            // the moves you play, in their pad colours, while they play (and for a moment after)
            {
                juce::Graphics::ScopedSaveState ss (g);
                g.reduceClipRegion (graph.toNearestInt());
                for (int m = 0; m < kNumMoves; ++m)
                {
                    const auto& tr = trails[(size_t) m];
                    if (tr.fade <= 0.0f || tr.from < 0.0f) continue;
                    const auto c = moveColour (m);
                    auto band = [&] (float a, float b)
                    {
                        if (b - a <= 0.0005f) return;
                        const juce::Rectangle<float> rr (tToX (a), gy, tToX (b) - tToX (a), gh);
                        g.setColour (c.withAlpha (0.2f * tr.fade));
                        g.fillRect (rr);
                        g.setColour (c.withAlpha (0.8f * tr.fade));
                        g.fillRect (rr.withHeight (2.0f));
                    };
                    const float a = tr.from, b = tr.to;
                    if (b >= a) band (a, std::max (b, a + 0.004f));
                    else { band (a, 1.0f); band (0.0f, b); }
                    text (g, tToX (a) + 4.0f, gy + gh - 12.0f, moveName (m), c.withAlpha (tr.fade), 7.0f, W::extraBold, -1, 1.2f);
                }
            }
            if (! simple)
            {
                // the lanes on top, faint, under the speed
                for (int k = 0; k < kNumFxLanes; ++k)
                    if (shownFx[(size_t) k].n > 0)
                    {
                        juce::Graphics::ScopedSaveState ss (g);
                        g.reduceClipRegion (graph.toNearestInt());
                        const auto c = laneColour (laneFast + k);
                        juce::Path p;
                        for (int i = 0; i <= 200; ++i)
                        {
                            const double t = v0 + vl * (double) i / 200.0;
                            const float y = uToY (nodeValueAt (shownFx[(size_t) k], shownGlide > 0, std::min (t, 1.0 - 1.0e-9)));
                            if (i == 0) p.startNewSubPath (gx, y); else p.lineTo (gx + gw * (float) i / 200.0f, y);
                        }
                        g.setColour (c.withAlpha (0.22f));
                        g.strokePath (p, juce::PathStrokeType (1.0f));
                    }
            }
            paintSpeed (g, true);

            // names for what each stretch does, in its colour
            {
                constexpr int S = 64;
                std::array<float, S> sp {};
                std::array<int, S> cl {};
                for (int k = 0; k < S; ++k) { sp[(size_t) k] = speedAt (v0 + vl * ((double) k + 0.5) / S); cl[(size_t) k] = labelZone (sp[(size_t) k]); }
                float lastRight = -1000.0f;
                const float ly = gy + (simple ? 3.0f : 11.0f);
                auto label = [&] (int i0, int i1, const juce::String& t, int zone)
                {
                    const float x0 = gx + gw * (float) i0 / S, x1 = gx + gw * (float) (i1 + 1) / S;
                    const float w = juce::GlyphArrangement::getStringWidth (LnF::inter (W::extraBold, 6.5f), t) + 6.0f;
                    const float cx = (x0 + x1) * 0.5f;
                    if (cx - w * 0.5f < lastRight) return;
                    lastRight = cx + w * 0.5f;
                    text (g, cx, ly, t, zoneColour (zone), 6.5f, W::extraBold, 0, 1.4f);
                };
                int i = 0;
                while (i < S)
                {
                    const int c = cl[(size_t) i];
                    int j = i;
                    while (j + 1 < S && cl[(size_t) (j + 1)] == c) ++j;
                    if (c == 3)
                    {
                        int k = j, flips = 1;
                        for (int q = j + 1; q < std::min (S, j + 20); ++q)
                            if (cl[(size_t) q] == 3 && cl[(size_t) (q - 1)] != 3) { ++flips; k = q; while (k + 1 < S && cl[(size_t) (k + 1)] == 3) ++k; q = k; }
                        if (flips >= 2) { label (i, k, "SCRATCH", 3); i = k + 1; continue; }
                        label (i, j, "REV", 3);
                    }
                    else if (c == 1)
                    {
                        const float s0 = sp[(size_t) i], s1 = sp[(size_t) j];
                        const bool intoStop = j + 1 < S && cl[(size_t) (j + 1)] == 2;
                        if (j > i && s1 < s0 - 0.25f && (intoStop || s1 < 0.3f)) label (i, j, "TAPE STOP", 1);
                        else if (j > i && s1 > s0 + 0.25f) label (i, j, "SPIN UP", 1);
                        else if (std::abs (s0 - 0.5f) < 0.06f && std::abs (s1 - 0.5f) < 0.06f) label (i, j, "HALF", 1);
                        else label (i, j, "SLOW", 1);
                    }
                    else if (c == 2 && (i == 0 || cl[(size_t) (i - 1)] != 1)) label (i, j, "STOP", 2);
                    else if (c == 4)
                    {
                        const float s0 = sp[(size_t) i], s1 = sp[(size_t) j];
                        label (i, j, s0 > 1.85f && s1 > 1.85f ? "2x" : (j > i && s1 > s0 + 0.25f ? "SPIN UP" : "FAST"), 4);
                    }
                    i = j + 1;
                }
            }
        }
        else
        {
            paintSpeed (g, false);
            paintFxLanes (g);
            // which lane is open, in its colour
            const auto c = laneColour (editLane);
            const juce::String t = "EDITING: " + juce::String (laneName (editLane));
            const float tw = juce::GlyphArrangement::getStringWidth (LnF::inter (W::extraBold, 7.0f, 1.2f), t) + 16.0f;
            const juce::Rectangle<float> box (gx + gw - tw - 6.0f, gy + 5.0f, tw, 15.0f);
            g.setColour (c.withAlpha (0.18f));
            g.fillRoundedRectangle (box, 4.0f);
            g.setColour (c);
            g.drawRoundedRectangle (box.reduced (0.5f), 4.0f, 1.0f);
            text (g, box.getCentreX(), box.getY() + 3.5f, t, col::ink, 7.0f, W::extraBold, 0, 1.2f);
        }
        if (nodesEdit()) paintNodes (g);
    }

    paintSteps (g);
    if (! simple && ! chops && ! pads) text (g, gx - 6.0f, cy + 9.0f, "", col::label, 7.0f, W::bold, 1);
    paintPlayhead (g);
    paintFooter (g);
}
} // namespace glis::ui
