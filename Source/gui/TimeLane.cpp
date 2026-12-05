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
                               "GLCH (pink): a burst of tiny looping grains" };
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
} // namespace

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
    for (auto* b : { &clear, &flip, &shapesButton })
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
    draw.setTooltip ("DRAW: drag across the lane to paint the speed, one grid step at a time. What you paint turns into nodes.");
    line.setTooltip ("LINE: drag from one place to another for a straight ramp, like a slow-down or a speed-up. It leaves two nodes.");
    curve.setTooltip ("CURVE: drag from one place to another for a bent ramp that starts gently, like a tape stop. It leaves two nodes.");
    clear.setTooltip ("CLEAR: back to normal speed everywhere. Shift-click clears the chop steps instead.");
    flip.setTooltip ("FLIP: plays the lane back to front.");
    clear.onClick = [this]
    {
        if (juce::ModifierKeys::currentModifiers.isShiftDown()) proc.clearChops();
        else proc.clearLane();
    };
    flip.onClick = [this] { proc.flipLane(); };
    shapesButton.setTooltip ("SHAPES: ready-made speed curves for the lane: stops, speed-ups, reverses, rhythms and drifts. Each one turns into nodes you can move.");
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
    for (juce::Component* c : std::initializer_list<juce::Component*> { &nodesButton, &draw, &line, &curve, &motion, &clear, &flip,
                                                                          &shapesButton, &grid, &catchUp, &laneLock, &chopLock })
        addAndMakeVisible (c);
    setTool (Tool::nodes);
    setMouseCursor (juce::MouseCursor::CrosshairCursor);
}

void TimeLane::resized()
{
    shapesButton.setBounds (372, 10, 62, 18);
    nodesButton.setBounds (444, 10, 54, 18);
    draw.setBounds (502, 10, 48, 18);
    line.setBounds (554, 10, 42, 18);
    curve.setBounds (600, 10, 52, 18);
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
    nodesButton.setToggleState (t == Tool::nodes, juce::dontSendNotification);
    draw.setToggleState (t == Tool::draw, juce::dontSendNotification);
    line.setToggleState (t == Tool::line, juce::dontSendNotification);
    curve.setToggleState (t == Tool::curve, juce::dontSendNotification);
    repaint();
}

float TimeLane::cellW() const
{
    return shownGrid > 0 ? gw * shownCellFrac : gw / (float) kNumSteps;
}

int TimeLane::xToCell (float x) const
{
    return juce::jlimit (0, cells() - 1, (int) std::floor ((x - gx) / cellW()));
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

juce::Rectangle<float> TimeLane::stepCell (int step) const
{
    const float w = cellW();
    const float x0 = gx + w * (float) step;
    return { x0, cy, std::max (1.0f, std::min (w, gx + gw - x0)), ch };
}

juce::Point<float> TimeLane::nodePos (int i) const
{
    if (i < 0 || i >= shown.n) return {};
    return { tToX (shown.t[(size_t) i]), uToY (shown.u[(size_t) i]) };
}

juce::Point<float> TimeLane::bendHandle (int i) const
{
    const double t0 = shown.t[(size_t) i];
    const double t1 = i + 1 < shown.n ? (double) shown.t[(size_t) i + 1] : (double) shown.t[0] + 1.0;
    double mid = (t0 + t1) * 0.5;
    if (mid >= 1.0) mid -= 1.0;
    return { tToX (mid), uToY (speedToLane (speedAt (mid))) };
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
        if ((t1 - t0) * gw < 22.0) continue;
        const float s0 = laneToSpeed (shown.u[(size_t) i]), s1 = laneToSpeed (shown.u[(size_t) ((i + 1) % shown.n)]);
        if (std::abs (s1 - s0) < 1.0e-3f) continue;   // a flat stretch has nothing to bend
        if (bendHandle (i).getDistanceFrom (p) <= kBendHit) return i;
    }
    return -1;
}

void TimeLane::push (const LaneNodes& L)
{
    proc.writeNodes (L);
    shown = L;
    shown.tidy();
    repaint();
}

int TimeLane::addNode (LaneNodes& L, double t, float u) const
{
    for (int k = 0; k < L.n; ++k)
        if (std::abs ((double) L.t[(size_t) k] - t) < 1.0e-6) { L.u[(size_t) k] = u; return k; }
    if (! L.add ((float) t, u)) return -1;
    L.tidy();
    for (int k = 0; k < L.n; ++k)
        if (std::abs ((double) L.t[(size_t) k] - t) < 1.0e-6) return k;
    return -1;
}

void TimeLane::deleteNode (int i)
{
    auto L = proc.getNodes();
    if (i < 0 || i >= L.n) return;
    if (L.n <= 1) { L.clear(); L.add (0.0f, kLaneNormal); }
    else L.remove (i);
    proc.beginEdit();
    push (L);
    proc.endEdit();
    hoverNode = -1;
}

void TimeLane::straighten (int i)
{
    auto L = proc.getNodes();
    if (i < 0 || i >= L.n) return;
    L.b[(size_t) i] = 0.0f;
    proc.beginEdit();
    push (L);
    proc.endEdit();
}

void TimeLane::simplifyRange (LaneNodes& L, double t0, double t1) const
{
    // drops nodes the painting left that change nothing: the same speed as the one before (STEP), or sitting on the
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
            const float sp = laneToSpeed (L.u[(size_t) pv]), sj = laneToSpeed (L.u[(size_t) j]), sn = laneToSpeed (L.u[(size_t) nx]);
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
    const bool glide = shownGlide > 0;
    for (int c = c0; c <= c1; ++c)
    {
        const double cs = (double) c * f, ce = std::min (1.0, (double) (c + 1) * f);
        const float u = c1 == c0 ? toU : fromU + (toU - fromU) * (float) (c - c0) / (float) (c1 - c0);
        for (int k = work.n - 1; k >= 0; --k)
        {
            const double tk = work.t[(size_t) k];
            if (tk >= cs - 1.0e-6 && tk < ce - 1.0e-6) work.remove (k);
        }
        // what came after this step plays on as it did, so painting one step leaves the next one alone
        if (ce < 1.0 - 1.0e-6)
        {
            bool has = false;
            for (int k = 0; k < work.n; ++k) has = has || std::abs ((double) work.t[(size_t) k] - ce) < 1.0e-6;
            if (! has) work.add ((float) ce, speedToLane (nodeSpeedAt (before, glide, ce)));
        }
        work.add ((float) cs, u);
        work.tidy();
        paintLo = std::min (paintLo, cs);
        paintHi = std::max (paintHi, ce);
    }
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
    m.addItem (1000, "Each shape turns into nodes you can move. Undo goes back to your own lane.", false);
    juce::Component::SafePointer<TimeLane> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&shapesButton), [safe] (int r)
    {
        if (safe == nullptr || r <= 0 || r >= 1000) return;
        safe->proc.loadShape (r - 1);
        safe->repaint();
    });
}

void TimeLane::laneMenu (juce::Point<float> pos)
{
    juce::PopupMenu m;
    m.addSectionHeader ("TIME LANE");
    m.addItem (1, "Add a node here");
    m.addItem (2, "Straighten every bend", showBends());
    m.addItem (3, "Flip the lane back to front");
    m.addItem (4, "Clear the lane (normal speed)");
    const double t = snapT (xToT (pos.x), juce::ModifierKeys::currentModifiers.isShiftDown());
    const float u = snapU (yToU (pos.y), false);
    juce::Component::SafePointer<TimeLane> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe, t, u] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto& p = safe->proc;
        if (r == 1 || r == 2)
        {
            auto L = p.getNodes();
            if (r == 1) safe->addNode (L, t, u);
            else for (int k = 0; k < L.n; ++k) L.b[(size_t) k] = 0.0f;
            p.beginEdit();
            safe->push (L);
            p.endEdit();
        }
        if (r == 3) p.flipLane();
        if (r == 4) p.clearLane();
        safe->repaint();
    });
}

// ---------------------------------------------------------------------------- mouse
void TimeLane::mouseDown (const juce::MouseEvent& e)
{
    const auto pos = e.position;
    const bool free = e.mods.isShiftDown();
    drag = Drag::none;
    if (e.mods.isPopupMenu())
    {
        if (inSteps (pos)) stepMenu (xToStep (pos.x));
        else if (inGraph (pos))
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
        const int k = (int) std::lround (proc.getPlain (chopId (c % kNumSteps)));
        paintKind = e.mods.isShiftDown() ? 0 : (k + 1) % (int) chopNames().size();
        proc.beginEdit();
        drag = Drag::chops;
        proc.setParamPlain (chopId (c % kNumSteps), (float) paintKind);
        lastCell = c;
        return;
    }
    if (! inGraph (pos)) return;

    before = work = proc.getNodes();
    shown = work;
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
            const float s0 = laneToSpeed (work.u[(size_t) b]), s1 = laneToSpeed (work.u[(size_t) ((b + 1) % work.n)]);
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
    const auto pos = e.position;
    const bool free = e.mods.isShiftDown();
    dragNow = pos;
    switch (drag)
    {
        case Drag::chops:
        {
            const int c = xToCell (pos.x);
            if (c != lastCell)
            {
                for (int i = std::min (c, lastCell); i <= std::max (c, lastCell); ++i)
                    proc.setParamPlain (chopId (i % kNumSteps), (float) paintKind);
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
    proc.endEdit();
    repaint();
}

void TimeLane::mouseMove (const juce::MouseEvent& e)
{
    const auto pos = e.position;
    const bool g = inGraph (pos);
    const int hn = g && tool == Tool::nodes ? hitNode (pos) : -1;
    const int hb = g && tool == Tool::nodes && hn < 0 ? hitBend (pos) : -1;
    const int hs = inSteps (pos) ? xToCell (pos.x) : -1;
    if (hn != hoverNode || hb != hoverBend || hs != hoverStep || (g && pos.getDistanceFrom (hoverPos) > 2.0f))
    {
        hoverNode = hn; hoverBend = hb; hoverStep = hs; hoverPos = g ? pos : juce::Point<float> { -1.0f, -1.0f };
        setMouseCursor (hn >= 0 ? juce::MouseCursor::DraggingHandCursor
                                : (hb >= 0 ? juce::MouseCursor::UpDownResizeCursor
                                           : (hs >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::CrosshairCursor)));
        repaint();
    }
}

void TimeLane::mouseExit (const juce::MouseEvent&)
{
    if (hoverNode >= 0 || hoverBend >= 0 || hoverStep >= 0 || hoverPos.x >= 0.0f)
    {
        hoverNode = hoverBend = hoverStep = -1;
        hoverPos = { -1.0f, -1.0f };
        repaint();
    }
}

void TimeLane::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (tool != Tool::nodes || ! inGraph (e.position) || e.mods.isPopupMenu()) return;
    if (const int k = hitNode (e.position); k >= 0)
    {
        // a double-click on empty lane: the first click made this node, so it stays
        if (k == lastAdded && juce::Time::getMillisecondCounter() - lastAddedAt < 700) { lastAdded = -1; return; }
        deleteNode (k);
    }
    else if (const int b = hitBend (e.position); b >= 0) straighten (b);
    repaint();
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
    const int beats = patternBars (shownPattern < 0 ? 1 : shownPattern) * shownNum;
    auto where = [this, beats] (double t)
    {
        const float at = (float) t * (float) beats;
        const int bar = (int) (at / (float) shownNum) + 1;
        const float beat = std::fmod (at, (float) shownNum) + 1.0f;
        const bool whole = std::abs (beat - std::round (beat)) < 0.01f;
        return "Bar " + juce::String (bar) + " beat " + (whole ? juce::String ((int) std::round (beat)) : juce::String (beat, 2));
    };
    if (hoverNode >= 0 && hoverNode < shown.n)
        return "Node at " + where (shown.t[(size_t) hoverNode]) + ": " + speedText (laneToSpeed (shown.u[(size_t) hoverNode]))
             + ". Drag to move it (it snaps to the GRID, hold SHIFT to place it freely). Double-click or right-click to delete it.";
    if (hoverBend >= 0)
        return "Drag up or down to bend this slide, like a curve in your DAW's automation. Double-click or right-click straightens it.";
    if (hoverPos.x >= 0.0f)
    {
        const double t = xToT (hoverPos.x);
        const juce::String here = where (t) + ": " + speedText (speedAt (t)) + ". ";
        switch (tool)
        {
            case Tool::nodes: return here + "Click to add a node (it snaps to the GRID, hold SHIFT to place it freely). Right-click for more.";
            case Tool::draw:  return here + "Drag to paint the speed one grid step at a time.";
            default:          return here + "Drag from here to where the ramp should end.";
        }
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
    if (drag == Drag::none)
    {
        const auto L = proc.getNodes();
        bool same = L.n == shown.n;
        for (int i = 0; same && i < L.n; ++i)
            same = std::abs (L.t[(size_t) i] - shown.t[(size_t) i]) < 1.0e-6f && std::abs (L.u[(size_t) i] - shown.u[(size_t) i]) < 1.0e-6f
                && std::abs (L.b[(size_t) i] - shown.b[(size_t) i]) < 1.0e-6f;
        if (! same) { shown = L; changed = true; }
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

void TimeLane::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    drawPanel (g, r, true, false);
    text (g, 16.0f, 12.0f, "TIME LANE", col::acc, 10.5f, W::extraBold, -1, 3.2f);
    text (g, 112.0f, 13.5f, "add nodes to bend time, drop chops below", col::label, 8.5f, W::regular);
    smallLabel (g, 726.0f, 15.0f, "MOTION", 1);

    const juce::Rectangle<float> graph (gx, gy, gw, gh);
    g.setColour (col::bg.withAlpha (0.55f));
    g.fillRect (graph);

    // speed lines, each in the colour of what it does
    struct Mark { float u; const char* label; juce::Colour c; };
    const Mark marks[] = { { 1.0f, "2x", col::fxFast }, { 0.75f, "1x", col::acc }, { 0.5f, "\xc2\xbd", col::fxSlow },
                           { 0.25f, "STOP", col::fxStop }, { 0.0f, "REV", col::fxRev } };
    for (const auto& m : marks)
    {
        const float y = uToY (m.u);
        g.setColour (m.u == 0.75f ? col::acc.withAlpha (0.3f) : col::edge.withAlpha (0.8f));
        g.drawHorizontalLine ((int) std::round (y), gx, gx + gw);
        text (g, gx - 8.0f, y - 5.5f, juce::String (juce::CharPointer_UTF8 (m.label)), m.c.withAlpha (0.9f), 7.5f, W::bold, 1);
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

    // where nodes snap: the GRID (or 1/32 of the pattern on AUTO)
    {
        const float w = gw * (float) snapFrac();
        if (w >= 5.0f)
        {
            g.setColour (col::edge.withAlpha (shownGrid > 0 ? 0.3f : 0.16f));
            for (float x = gx + w; x < gx + gw - 0.5f; x += w) g.drawVerticalLine ((int) std::round (x), gy, gy + gh);
        }
    }

    // the output's level along the pattern
    {
        const float mid = uToY (0.62f);
        g.setColour (col::label.withAlpha (0.11f));
        const int n = (int) wave.size();
        const float w = gw / (float) n;
        for (int k = 0; k < n; ++k)
        {
            const float a = std::sqrt (wave[(size_t) k]) * gh * 0.42f;
            if (a > 0.5f) g.fillRect (gx + (float) k * w, mid - a, std::max (1.0f, w * 0.55f), a * 2.0f);
        }
    }

    // the moves you play, in their pad colours, while they play (and for a moment after)
    for (int m = 0; m < kNumMoves; ++m)
    {
        const auto& tr = trails[(size_t) m];
        if (tr.fade <= 0.0f || tr.from < 0.0f) continue;
        const auto c = moveColour (m);
        auto band = [&] (float a, float b)
        {
            if (b - a <= 0.0005f) return;
            const juce::Rectangle<float> rr (tToX (a), gy, gw * (b - a), gh);
            g.setColour (c.withAlpha (0.2f * tr.fade));
            g.fillRect (rr);
            g.setColour (c.withAlpha (0.8f * tr.fade));
            g.fillRect (rr.withHeight (2.0f));
        };
        float a = tr.from, b = tr.on ? tr.to : tr.to;
        if (b >= a) band (a, std::max (b, a + 0.004f));
        else { band (a, 1.0f); band (0.0f, b); }
        text (g, tToX (a) + 4.0f, gy + gh - 12.0f, moveName (m), c.withAlpha (tr.fade), 7.0f, W::extraBold, -1, 1.2f);
    }

    // the lane: sampled exactly as it plays, coloured by what each stretch does
    constexpr int M = 450;
    std::array<float, M + 1> ys {};
    std::array<int, M + 1> zs {};
    for (int i = 0; i <= M; ++i)
    {
        const double t = (double) i / (double) M;
        const float s = speedAt (std::min (t, 1.0 - 1.0e-9));
        ys[(size_t) i] = uToY (speedToLane (s));
        zs[(size_t) i] = speedZone (s);
    }
    const float y1x = uToY (kLaneNormal);
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (graph.toNearestInt());
        int i = 0;
        while (i < M)
        {
            const int z = zs[(size_t) i];
            int j = i;
            while (j + 1 < M && zs[(size_t) (j + 1)] == z) ++j;
            const int end = j + 1;   // the run covers samples i..end
            if (z != 0)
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
            g.setColour (c.withAlpha (0.18f));
            g.strokePath (seg, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (c);
            g.strokePath (seg, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            i = end;
        }
    }

    // names for what each stretch does, in its colour
    {
        constexpr int S = 64;
        std::array<float, S> sp {};
        std::array<int, S> cl {};
        for (int k = 0; k < S; ++k) { sp[(size_t) k] = speedAt (((double) k + 0.5) / S); cl[(size_t) k] = labelZone (sp[(size_t) k]); }
        float lastRight = -1000.0f;
        auto label = [&] (int i0, int i1, const juce::String& t, int zone)
        {
            const float x0 = gx + gw * (float) i0 / S, x1 = gx + gw * (float) (i1 + 1) / S;
            const float w = juce::GlyphArrangement::getStringWidth (LnF::inter (W::extraBold, 6.5f), t) + 6.0f;
            const float cx = (x0 + x1) * 0.5f;
            if (cx - w * 0.5f < lastRight) return;
            lastRight = cx + w * 0.5f;
            text (g, cx, gy + 11.0f, t, zoneColour (zone), 6.5f, W::extraBold, 0, 1.4f);
        };
        int i = 0;
        while (i < S)
        {
            const int c = cl[(size_t) i];
            int j = i;
            while (j + 1 < S && cl[(size_t) (j + 1)] == c) ++j;
            if (c == 3)
            {
                // reverse that keeps flipping back to forwards reads as scratching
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

    // bend handles, between nodes, on GLIDE
    if (showBends() && tool == Tool::nodes)
    {
        for (int i = 0; i < shown.n; ++i)
        {
            const double t0 = shown.t[(size_t) i];
            const double t1 = i + 1 < shown.n ? (double) shown.t[(size_t) i + 1] : (double) shown.t[0] + 1.0;
            if ((t1 - t0) * gw < 22.0) continue;
            const float s0 = laneToSpeed (shown.u[(size_t) i]), s1 = laneToSpeed (shown.u[(size_t) ((i + 1) % shown.n)]);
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

    // the nodes
    for (int i = 0; i < shown.n; ++i)
    {
        const auto p = nodePos (i);
        const bool hot = i == hoverNode || ((drag == Drag::node) && i == dragNode);
        const auto c = zoneColour (speedZone (laneToSpeed (shown.u[(size_t) i])));
        const float d = hot ? 11.0f : (tool == Tool::nodes ? 8.0f : 6.0f);
        g.setColour (col::bg);
        g.fillEllipse (p.x - d * 0.5f - 1.5f, p.y - d * 0.5f - 1.5f, d + 3.0f, d + 3.0f);
        g.setColour (c);
        g.fillEllipse (p.x - d * 0.5f, p.y - d * 0.5f, d, d);
        g.setColour (hot ? juce::Colours::white : c.brighter (0.6f));
        g.drawEllipse (p.x - d * 0.5f, p.y - d * 0.5f, d, d, hot ? 1.5f : 0.8f);
    }

    // the node being moved: where it is and how fast
    if (drag == Drag::node && dragNode >= 0 && dragNode < shown.n)
    {
        const auto p = nodePos (dragNode);
        const float at = shown.t[(size_t) dragNode] * (float) beats;
        const float beat = std::fmod (at, (float) shownNum) + 1.0f;
        const bool whole = std::abs (beat - std::round (beat)) < 0.01f;
        const juce::String t = juce::String ((int) (at / (float) shownNum) + 1) + "." + (whole ? juce::String ((int) std::round (beat)) : juce::String (beat, 2))
                             + "   " + speedText (laneToSpeed (shown.u[(size_t) dragNode]));
        const auto f = LnF::inter (W::bold, 7.5f);
        const float tw = juce::GlyphArrangement::getStringWidth (f, t) + 14.0f;
        float bx = p.x + 10.0f;
        if (bx + tw > gx + gw) bx = p.x - 10.0f - tw;
        const float by = juce::jlimit (gy, gy + gh - 15.0f, p.y - 22.0f < gy ? p.y + 8.0f : p.y - 22.0f);
        const juce::Rectangle<float> box (bx, by, tw, 15.0f);
        g.setColour (col::bg.withAlpha (0.95f));
        g.fillRoundedRectangle (box, 4.0f);
        g.setColour (zoneColour (speedZone (laneToSpeed (shown.u[(size_t) dragNode]))));
        g.drawRoundedRectangle (box, 4.0f, 1.0f);
        text (g, box.getCentreX(), box.getY() + 3.0f, t, col::ink, 7.5f, W::bold, 0);
    }

    // a LINE or CURVE being drawn
    if (drag == Drag::line)
    {
        const bool free = juce::ModifierKeys::currentModifiers.isShiftDown();
        double a = dragFromT, b = snapT (xToT (dragNow.x), free);
        float ua = dragFromU, ub = snapU (yToU (dragNow.y), free);
        if (b < a) { std::swap (a, b); std::swap (ua, ub); }
        const float sa = laneToSpeed (ua), sb = laneToSpeed (ub);
        juce::Path pre;
        for (int i = 0; i <= 48; ++i)
        {
            const float f = (float) i / 48.0f;
            const float s = sa + (sb - sa) * bendCurve (f, tool == Tool::curve ? kCurveBend : 0.0f);
            const juce::Point<float> pt (tToX (a + (b - a) * f), uToY (speedToLane (s)));
            if (i == 0) pre.startNewSubPath (pt); else pre.lineTo (pt);
        }
        juce::Path dashed;
        const float dash[] = { 4.0f, 3.0f };
        juce::PathStrokeType (1.5f).createDashedStroke (dashed, pre, dash, 2);
        g.setColour (juce::Colours::white.withAlpha (0.85f));
        g.fillPath (dashed);
    }

    // chop steps, each kind in its own colour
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
            juce::ColourGradient gr (c.brighter (0.2f), 0.0f, cell.getY(), c.darker (0.2f), 0.0f, cell.getBottom(), false);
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
        const auto zc = zoneColour (speedZone (shownSpeed));
        g.setColour (zc.withAlpha (0.4f));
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
        g.setColour (zc.withAlpha (0.8f));
        g.drawRoundedRectangle (box, 4.0f, 1.0f);
        text (g, box.getCentreX(), box.getY() + 3.0f, t, col::ink, 7.5f, W::bold, 0);
    }

    // GRID, then the colour key: the same colours as the lane, the steps and the pads
    smallLabel (g, gx, cy + ch + 9.5f, "GRID");
    {
        float x = 342.0f;
        const float y = cy + ch + 8.0f;
        auto key = [&] (juce::Colour c, const char* name)
        {
            g.setColour (c);
            g.fillRoundedRectangle (x, y + 1.0f, 7.0f, 7.0f, 2.0f);
            x = text (g, x + 10.0f, y, name, col::label, 7.5f, W::bold, -1, 0.6f) + 9.0f;
        };
        auto heading = [&] (const char* name) { x = text (g, x, y, name, col::faint, 7.0f, W::extraBold, -1, 1.2f) + 7.0f; };
        heading ("SPEED");
        key (col::fxFast, "FAST"); key (col::fxSlow, "SLOW"); key (col::fxStop, "STOP"); key (col::fxRev, "REV");
        x += 8.0f;
        heading ("CHOPS");
        key (col::fxRpt, "RPT"); key (col::fxGate, "GATE"); key (col::fxSkip, "SKIP"); key (col::fxGlch, "GLCH");
        juce::String right;
        if (shownGrid > 0 && cells() > kNumSteps) right = juce::String (cells()) + " steps: the 32 play again";
        else if (shownGrid > 0 && cells() < kNumSteps) right = juce::String (cells()) + " steps: 1 to " + juce::String (cells()) + " play";
        else right = shown.n == 1 ? juce::String ("1 node") : juce::String (shown.n) + " nodes";
        text (g, gx + gw, y, right, col::faint, 7.5f, W::regular, 1);
    }
}
} // namespace glis::ui
