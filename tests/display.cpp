#include "../player.cpp"
#include "../display.cpp"
#include <cassert>
#include <cstring>

int main() {
    using namespace chance;
    using namespace opxy::draw;
    State player{};
    DisplayState screen{};
    chance::Frame frame{};
    Controls controls{};
    Plan plan{};
    Input input{};
    auto tick = [&](int elapsed) {
        input.elapsed = elapsed;
        display(screen, player, controls, input, frame);
        assert(valid(frame));
    };
    auto travel = [&](int pixels) {
        while (pixels > 25) { tick(100); pixels -= 25; }
        tick(pixels*4);
    };
    auto visible = [&](int node) { return frame.nodes[node].paint != hidden; };
    auto packages = [&]() {
        int count = 0;
        for (int i = 37; i < 147; i += 11) {
            if (!visible(i)) continue;
            const auto& n = frame.nodes[i];
            assert(n.x >= 84*unit && n.x <= 427*unit);
            assert(n.y >= 68*unit && n.y < 190*unit);
            assert(n.a == unit && n.d == unit);
            ++count;
        }
        return count;
    };
    int completions = 0, dockArrivals = 0;
    bool watching = false;
    int watchedX = 0, watchedY = 0, watchedCount = 0;
    auto resetWatch = [&]() {
        completions = dockArrivals = 0;
        watching = false;
        watchedX = watchedY = watchedCount = 0;
    };
    auto boxes = [&]() {
        const int count = packages();
        for (int i = 1; i < count; ++i) {
            const int node = 37 + i*11;
            assert(frame.nodes[node-11].x - frame.nodes[node].x >= 36*unit);
        }
        return count;
    };
    auto watch = [&]() {
        const int count = boxes();
        const auto& lead = frame.nodes[37];
        if (watching) {
            const bool replaced = count == 0 || lead.x < watchedX;
            const bool dropped = count < watchedCount;
            if (replaced || dropped) {
                assert(replaced);
                assert(watchedCount - count <= 1);
                ++completions;
                if (watchedX >= 415*unit) {
                    assert(watchedY >= 100*unit);
                    ++dockArrivals;
                }
            }
        }
        if (count) { watchedX = lead.x; watchedY = lead.y; }
        watching = count > 0;
        watchedCount = count;
        return count;
    };
    display_reset(screen);
    tick(0);
    assert(!packages() && !std::strcmp(frame.header[0], "0"));
    const auto low = frame.nodes[0].a;
    controls.value[0] = 0x7fffffff;
    tick(100);
    assert(!std::strcmp(frame.header[0], "100") && low < 0 && frame.nodes[0].a > 0);
    const auto belt = frame.nodes[34].x;
    tick(100);
    assert(!packages() && frame.nodes[34].x == belt);
    for (int route = 0; route < 4; ++route) {
        const int octave = route == 1 ? 2 : route == 2 ? -4 : 0;
        record(player,route,octave);
        tick(0);
        assert(packages() == 1 && !visible(41));
        travel(79);
        assert(frame.nodes[37].x == 163*unit && frame.nodes[37].y == 150*unit + unit/2);
        assert((frame.nodes[12].a < 0) == (route == 3));
        travel(56);
        if (route == 3) {
            assert(frame.nodes[37].x == 107*unit && !visible(41));
            travel(2);
            assert(!packages());
            continue;
        }
        assert(frame.nodes[37].x == 219*unit && frame.nodes[4].y > 88*unit);
        const int mag = octave < 0 ? -octave : octave;
        assert(visible(5+mag) && visible(41+mag));
        // The baseline follows the visible face, not the seam of the lid.
        const auto& mark = frame.nodes[41+mag];
        const auto& box = frame.nodes[37];
        assert(mark.y == box.y + (mark.x - box.x)/2);
        assert(visible(46) == (octave < 0) && visible(47) == (octave > 0));
        const int outlet = route == 0 ? 1 : route == 1 ? 0 : 2;
        travel(23);
        for (int j = 0; j < 3; ++j) {
            assert((frame.nodes[18+2*j].shade == 1) == (j == outlet));
            assert((frame.nodes[19+2*j].d < 0) == (j < outlet));
        }
        travel(50*outlet+84);
        assert(frame.nodes[37].x == (326+50*outlet)*unit);
        assert(frame.nodes[37].y == (69+25*outlet)*unit);
        travel(1);
        assert(!packages());
    }
    // A later high note must not reroute a lower note at switch two.
    record(player, kRouteDown, -1);
    record(player, kRouteUp, 1);
    tick(0);
    travel(206);
    assert(packages() == 2 && frame.nodes[19].d > 0 && frame.nodes[21].d < 0);
    display_reset(screen);
    tick(0);
    assert(!packages());
    // A chord is spaced only on screen. No stale replay after serial wrap.
    player.serial = 0xfffffff8u;
    display_reset(screen);
    tick(0);
    assert(!packages());
    resetWatch();
    for (int i = 0; i < 20; ++i) record(player,kRouteDown,-1);
    for (int i = 0; i < 1200; ++i) {
        tick(16);
        assert(watch() <= 10);
    }
    assert(!packages());
    assert(completions == 16 && dockArrivals == 16);
    for (int i = 0; i < 300; ++i) {
        press(player,controls,60+i%12,100,plan);
        tick(33);
        assert(packages() <= 10);
    }
    travel(1000);
    assert(!packages());
    // A full 16-step down pattern stays lossless across many bars at both tempi.
    auto bars = [&](int bpm, int count) {
        display_reset(screen);
        tick(0);
        assert(!packages());
        resetWatch();
        const int steps = count * 16;
        int next = 0, frame = 0;
        while (next < steps) {
            frame += 51;
            while (next < steps && next * 15360 / bpm <= frame) {
                record(player, kRouteDown, -1);
                ++next;
            }
            tick(51);
            assert(watch() <= 10);
        }
        for (int i = 0; i < 600; ++i) {
            tick(51);
            assert(watch() <= 10);
        }
        assert(!packages());
        assert(completions == steps && dockArrivals == steps);
    };
    bars(120, 16);
    bars(180, 16);
    // A moving down carton still reaches the dock through a burst of up routes.
    display_reset(screen);
    tick(0);
    assert(!packages());
    record(player, kRouteDown, -1);
    tick(0);
    tick(16);
    assert(packages() == 1 && frame.nodes[37].x > 84*unit);
    for (int i = 0; i < 18; ++i) record(player, kRouteUp, 1);
    bool crowded = false, delivered = false;
    int previous = frame.nodes[37].x;
    for (int i = 0; i < 1200; ++i) {
        tick(16);
        const int count = boxes();
        // The shorter upper lane can empty before the first box does.
        // Follow that box rather than inferring its arrival from count.
        if (delivered) continue;
        const auto& lead = frame.nodes[37];
        assert(count && lead.x >= previous);
        if (count > 1) crowded = true;
        delivered = lead.x >= 415*unit && lead.y >= 100*unit;
        previous = lead.x;
    }
    assert(crowded && delivered && !packages());
}
