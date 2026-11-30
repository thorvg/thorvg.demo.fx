/*
 * Copyright (c) 2026 ThorVG project. All rights reserved.

 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:

 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.

 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include "common.h"

struct MyApp : toolkit::App
{
    Shape *outer = nullptr, *inner = nullptr, *aura = nullptr, *edgeGlow = nullptr;
    Shape *floorGlow = nullptr, *warmth = nullptr, *floorHot = nullptr, *background = nullptr;
    int firePalette = 0;
    Scene* fireScene = nullptr;
    float targetLean = 0, lean = 0;
    float windowWidth = 1600, windowHeight = 1024;
    struct Ember
    {
        Shape *shell, *core;
        float phase, side;
        Point origin{800, 200};
        int generation = -1;
    };
    Point flameTip{800, 200};
    vector<Ember> embers;
    size_t previous = 0;
    static constexpr float MotionSpeed = 3.0f;

    static void gradient(Shape* shape, Point a, Point b, initializer_list<Fill::ColorStop> stops)
    {
        auto fill = LinearGradient::gen();
        fill->linear(a.x, a.y, b.x, b.y);
        fill->colorStops(stops.begin(), stops.size());
        shape->fill(fill);
    }

    Shape* glow(Scene* scene, float x, float y, float rx, float ry, Color color, uint8_t alpha)
    {
        auto shape = Shape::gen();
        shape->appendCircle(0, 0, 1, 1);
        auto fill = RadialGradient::gen();
        fill->radial(0, 0, 1, 0, 0, 0);
        const Fill::ColorStop stops[] = {
            {0, color.r, color.g, color.b, alpha},
            {0.3f, color.r, color.g, color.b, uint8_t(alpha * 0.65f)},
            {0.65f, color.r, color.g, color.b, uint8_t(alpha * 0.2f)},
            {1, color.r, color.g, color.b, 0}};
        fill->colorStops(stops, 4);
        shape->fill(fill);
        const Matrix transform{rx, 0, x, 0, ry, y, 0, 0, 1};
        shape->transform(transform);
        scene->add(shape);
        return shape;
    }

    static void floorGradient(Shape* shape, Color color, uint8_t alpha)
    {
        auto fill = RadialGradient::gen();
        fill->radial(0, 0, 1, 0, 0, 0);
        array<Fill::ColorStop, 17> stops;
        for (size_t i = 0; i < stops.size(); ++i) {
            const float radius = float(i) / (stops.size() - 1);
            // Gaussian spread with a smooth tail reaching zero at the boundary.
            const float tail = clamp((radius - .65f) / .35f, 0.0f, 1.0f);
            const float fade = expf(-4.5f * radius * radius) * (1 - tail * tail * (3 - 2 * tail));
            stops[i] = {radius, color.r, color.g, color.b, uint8_t(alpha * fade)};
        }
        fill->colorStops(stops.data(), stops.size());
        shape->fill(fill);
    }

    // Sample an evolving flame field and extract its contours. Unlike a warped
    // outline, this permits tongues to split, reconnect and burn away.
    static constexpr int Columns = 129, Rows = 145;
    array<float, Columns * Rows> heat{};

    void flameField(float time)
    {
        const float height = 0.88f + 0.08f * sin(time * 4.7f) + 0.035f * sin(time * 9.1f);
        const auto axis = [&](float v) {
            return v * (0.32f * sin(v * 6 - time * 4.6f) + 0.27f * sin(v * 3 - time * 2.9f));
        };
        struct Eddy
        {
            float x, y, rx, ry;
        };
        array<Eddy, 4> eddies;
        for (size_t k = 0; k < eddies.size(); ++k) {
            const float v = fmod(time * (0.39f + k * 0.013f) + k * 0.267f, 1.35f) - 0.13f;
            const float side = k % 2 ? -1.0f : 1.0f;
            const float width = 0.52f * pow(max(0.0f, sin(Pi * clamp(v / height, 0.0f, 1.0f))), 0.6f) * (1 - 0.4f * v);
            eddies[k] = {axis(v) + side * (width * 0.88f + 0.02f), v,
                         0.30f + 0.12f * sin(time * 3.1f + k * 2.1f), 0.13f + k * 0.012f};
        }
        for (int row = 0; row < Rows; ++row) {
            const float y = 50 + row * 6.0f;
            const float v = (893 - y) / 760;
            for (int col = 0; col < Columns; ++col) {
                const float u = (416 + col * 6.0f - 800) / 430;
                float field = -1;
                if (v > 0 && v < height) {
                    const float width = 0.52f * pow(sin(Pi * v / height), 0.6f) * (1 - 0.4f * v);
                    const float turbulence = (0.012f + v * 0.025f) * sin(v * 31 - time * 14 + u * 7)
                        + v * 0.012f * sin(v * 57 - time * 23 - u * 13);
                    field = width - abs(u - axis(v)) + turbulence;
                    for (const auto& e : eddies) {
                        const float dx = (u - e.x) / e.rx, dy = (v - e.y) / e.ry;
                        field = min(field, (sqrt(dx * dx + dy * dy) - 1) * 0.23f);
                    }
                }
                heat[row * Columns + col] = field;
            }
        }
    }

    void contour(Shape* shape, float threshold)
    {
        constexpr int Horizontal = (Columns - 1) * Rows;
        constexpr int Edges = Horizontal + Columns * (Rows - 1);
        vector<array<int, 2>> links(Edges, {{-1, -1}});
        vector<Point> vertices(Edges);
        const auto join = [&](int a, int b) {
            links[a][links[a][0] < 0 ? 0 : 1] = b;
            links[b][links[b][0] < 0 ? 0 : 1] = a;
        };
        for (int y = 0; y < Rows - 1; ++y) {
            for (int x = 0; x < Columns - 1; ++x) {
                const array<int, 4> indices = {{y * Columns + x, y * Columns + x + 1,
                                                (y + 1) * Columns + x + 1, (y + 1) * Columns + x}};
                const array<int, 4> edges = {{y * (Columns - 1) + x,
                                              Horizontal + y * Columns + x + 1, (y + 1) * (Columns - 1) + x,
                                              Horizontal + y * Columns + x}};
                const array<Point, 4> corners = {{{416 + x * 6.0f, 50 + y * 6.0f},
                                                  {422 + x * 6.0f, 50 + y * 6.0f},
                                                  {422 + x * 6.0f, 56 + y * 6.0f},
                                                  {416 + x * 6.0f, 56 + y * 6.0f}}};
                array<int, 4> crossing;
                int count = 0;
                for (int e = 0; e < 4; ++e) {
                    const int next = (e + 1) % 4;
                    const float a = heat[indices[e]], b = heat[indices[next]];
                    if ((a > threshold) == (b > threshold)) continue;
                    const float t = (threshold - a) / (b - a);
                    vertices[edges[e]] = {corners[e].x + (corners[next].x - corners[e].x) * t,
                                          corners[e].y + (corners[next].y - corners[e].y) * t};
                    crossing[count++] = edges[e];
                }
                if (count == 2) join(crossing[0], crossing[1]);
                else if (count == 4) {
                    const float middle = (heat[indices[0]] + heat[indices[1]] + heat[indices[2]] + heat[indices[3]]) * 0.25f;
                    if ((middle > threshold) == (heat[indices[0]] > threshold)) {
                        join(crossing[0], crossing[1]);
                        join(crossing[2], crossing[3]);
                    } else {
                        join(crossing[0], crossing[3]);
                        join(crossing[1], crossing[2]);
                    }
                }
            }
        }
        shape->reset();
        shape->fillRule(FillRule::EvenOdd);
        vector<bool> visited(Edges, false);
        for (int start = 0; start < Edges; ++start) {
            if (visited[start] || links[start][0] < 0) continue;
            int current = start, previous = -1;
            shape->moveTo(vertices[start].x, vertices[start].y);
            do {
                visited[current] = true;
                const int next = links[current][0] == previous ? links[current][1] : links[current][0];
                if (next < 0 || visited[next]) break;
                shape->lineTo(vertices[next].x, vertices[next].y);
                previous = current;
                current = next;
            } while (current != start);
            shape->close();
        }
    }

    void rebuildFlame(float time)
    {
        flameField(time);
        contour(outer, 0);
        // Hotter streams have their own traveling cavities, not a uniform inset.
        for (int row = 0; row < Rows; ++row) {
            const float v = (893 - (50 + row * 6.0f)) / 760;
            for (int col = 0; col < Columns; ++col) {
                const float u = (416 + col * 6.0f - 800) / 430;
                const float pocket = 0.5f + 0.5f * sin(v * 13 - time * 8 + u * 8);
                heat[row * Columns + col] -= 0.025f + 0.13f * pocket * pocket;
            }
        }
        contour(inner, 0.015f);
        const PathCommand* commands = nullptr;
        const Point* points = nullptr;
        uint32_t commandCount = 0, pointCount = 0;
        outer->path(&commands, &commandCount, &points, &pointCount);
        flameTip = {800, 893};
        for (uint32_t i = 0; i < pointCount; ++i) {
            if (points[i].y < flameTip.y) flameTip = points[i];
        }
        for (auto glow : {aura, edgeGlow}) {
            glow->reset();
            glow->fillRule(FillRule::EvenOdd);
            glow->appendPath(commands, commandCount, points, pointCount);
        }
    }

    void animate(float time)
    {
        rebuildFlame(time);
        const float pulse = 0.5f + 0.5f * sin(time * 3.1f) * sin(time * 1.7f + 1);
        floorGlow->opacity(uint8_t(190 + 65 * pulse));
        warmth->opacity(uint8_t(205 + 50 * pulse));
        for (auto& ember : embers) {
            // Brief appearances use real seconds, independent of the flame speed.
            const float lifetime = 0.65f + 1.05f * ember.phase;
            const float cycle = lifetime + 0.4f + 0.6f * ember.phase;
            const float clock = time / MotionSpeed + ember.phase * cycle;
            const float elapsed = fmod(clock, cycle);
            const int generation = int(floor(clock / cycle));
            if (elapsed >= lifetime) {
                ember.shell->opacity(0);
                ember.core->opacity(0);
                continue;
            }
            if (ember.generation != generation) {
                // Emit one third of the way up from the base; sparks then fly freely.
                constexpr float heightRatio = 1.0f / 3.0f;
                const float y = 893 + (flameTip.y - 893) * heightRatio;
                const float v = (893 - y) / 760;
                const float axis = v * (0.32f * sin(v * 6 - time * 4.6f) + 0.27f * sin(v * 3 - time * 2.9f));
                ember.origin = {800 + axis * 430 + 5 * sin(ember.phase * 37), y};
                ember.generation = generation;
            }
            const float age = elapsed / lifetime;
            const float motionAge = age * 3.0f;
            const float travel = 240 + 180 * ember.phase;
            const float drift = 15 * (sin(motionAge * 7 + ember.phase * 15) - sin(ember.phase * 15));
            const float x = ember.origin.x + ember.side * motionAge * 82.5f + drift;
            const float y = ember.origin.y - motionAge * travel;
            const float radius = (3 + 11 * pow(sin(ember.phase * 37), 2)) * (1 - age * 0.55f);
            // Align the tapered streak with its rising, outward-curving trajectory.
            const float dx = ember.side * 82.5f + 105 * cos(motionAge * 7 + ember.phase * 15);
            const float angle = atan2(dx, travel);
            const float c = cos(angle), s = sin(angle);
            const Matrix placement{c * radius, -s * radius, x, s * radius, c * radius, y, 0, 0, 1};
            const auto alpha = uint8_t(220 * pow(1 - age, 1.4f));
            ember.shell->transform(placement);
            ember.core->transform(placement);
            ember.shell->opacity(alpha);
            ember.core->opacity(alpha);
        }
    }

    void applyPalette(int palette)
    {
        firePalette = palette;
        if (palette == 1) {
            gradient(outer, {800, 125}, {800, 893}, {{0, 22, 45, 166, 255}, {0.25f, 15, 101, 241, 255}, {0.55f, 20, 163, 255, 255}, {1, 63, 211, 255, 255}});
            gradient(inner, {800, 165}, {800, 880}, {{0, 76, 157, 230, 255}, {0.35f, 130, 226, 255, 255}, {0.65f, 211, 252, 255, 255}, {1, 235, 255, 255, 255}});
            gradient(background, {0, 0}, {0, 1024}, {{0, 9, 12, 23, 255}, {1, 13, 23, 43, 255}});
            aura->fill(12, 85, 255, 125);
            edgeGlow->fill(20, 165, 255, 160);
        } else if (palette == 2) {
            gradient(outer, {800, 125}, {800, 893}, {{0, 16, 105, 38, 255}, {0.25f, 21, 187, 66, 255}, {0.55f, 64, 239, 95, 255}, {1, 135, 255, 127, 255}});
            gradient(inner, {800, 165}, {800, 880}, {{0, 117, 210, 98, 255}, {0.35f, 181, 255, 145, 255}, {0.65f, 226, 255, 199, 255}, {1, 243, 255, 223, 255}});
            gradient(background, {0, 0}, {0, 1024}, {{0, 9, 18, 12, 255}, {1, 15, 36, 23, 255}});
            aura->fill(23, 211, 54, 125);
            edgeGlow->fill(75, 255, 105, 160);
        } else {
            gradient(outer, {800, 125}, {800, 893}, {{0, 154, 64, 7, 255}, {0.25f, 232, 91, 0, 255}, {0.55f, 255, 123, 0, 255}, {1, 255, 158, 12, 255}});
            gradient(inner, {800, 165}, {800, 880}, {{0, 220, 182, 61, 255}, {0.35f, 255, 238, 85, 255}, {0.65f, 255, 255, 133, 255}, {1, 255, 249, 156, 255}});
            gradient(background, {0, 0}, {0, 1024}, {{0, 20, 10, 15, 255}, {1, 42, 17, 22, 255}});
            aura->fill(255, 58, 0, 125);
            edgeGlow->fill(255, 100, 0, 160);
        }
        const auto recolor = [](Shape* shape, Color color, uint8_t alpha) {
            auto fill = RadialGradient::gen();
            fill->radial(0, 0, 1, 0, 0, 0);
            const Fill::ColorStop stops[] = {
                {0, color.r, color.g, color.b, alpha},
                {0.3f, color.r, color.g, color.b, uint8_t(alpha * 0.65f)},
                {0.65f, color.r, color.g, color.b, uint8_t(alpha * 0.2f)},
                {1, color.r, color.g, color.b, 0}};
            fill->colorStops(stops, 4);
            shape->fill(fill);
        };
        const array<Color, 3> ambient = {{{184, 46, 9}, {15, 67, 190}, {25, 151, 48}}};
        const array<Color, 3> floor = {{{255, 66, 40}, {30, 126, 255}, {55, 231, 94}}};
        const array<Color, 3> hot = {{{255, 122, 48}, {80, 207, 255}, {158, 255, 148}}};
        const array<Color, 3> shell = {{{255, 114, 8}, {34, 155, 255}, {88, 239, 82}}};
        const array<Color, 3> core = {{{255, 232, 106}, {177, 243, 255}, {215, 255, 175}}};
        recolor(warmth, ambient[palette], 100);
        floorGradient(floorGlow, floor[palette], 205);
        floorGradient(floorHot, hot[palette], 90);
        for (auto& ember : embers) {
            ember.shell->fill(shell[palette].r, shell[palette].g, shell[palette].b);
            ember.core->fill(core[palette].r, core[palette].g, core[palette].b);
        }
    }

    void buildFire(Canvas* canvas, const App::Size& size)
    {
        auto scene = Scene::gen();
        const Matrix fit{size.w / 1600.0f, 0, 0, 0, size.h / 1024.0f, 0, 0, 0, 1};
        scene->transform(fit);
        canvas->add(scene);
        background = Shape::gen();
        background->appendRect(0, 0, 1600, 1024);
        gradient(background, {0, 0}, {0, 1024}, {{0, 20, 10, 15, 255}, {1, 42, 17, 22, 255}});
        scene->add(background);
        warmth = glow(scene, 800, 540, 650, 690, {184, 46, 9}, 100);
        auto floorLight = Scene::gen();
        scene->add(floorLight);
        floorLight->add(SceneEffect::GaussianBlur, 8.0, 0, 0, 50);
        floorGlow = glow(floorLight, 800, 938, 550, 100, {255, 66, 40}, 205);
        floorHot = glow(floorLight, 800, 933, 260, 42, {255, 122, 48}, 90);
        fireScene = Scene::gen();
        scene->add(fireScene);
        scene = fireScene;
        auto particles = Scene::gen();
        scene->add(particles);
        particles->add(SceneEffect::GaussianBlur, 4.0, 0, 0, 30);
        auto particleCores = Scene::gen();
        scene->add(particleCores);
        particleCores->add(SceneEffect::GaussianBlur, 0.6, 0, 0, 30);
        auto haze = Scene::gen();
        scene->add(haze);
        haze->add(SceneEffect::GaussianBlur, 32.0, 0, 0, 30);
        aura = Shape::gen();
        aura->fill(255, 58, 0, 125);
        haze->add(aura);
        auto bloom = Scene::gen();
        scene->add(bloom);
        bloom->add(SceneEffect::GaussianBlur, 11.0, 0, 0, 30);
        edgeGlow = Shape::gen();
        edgeGlow->fill(255, 100, 0, 160);
        bloom->add(edgeGlow);
        outer = Shape::gen();
        inner = Shape::gen();
        scene->add(outer);
        scene->add(inner);
        // Populate paths before assigning gradient fills.
        rebuildFlame(0);
        for (int i = 0; i < 40; ++i) {
            auto shell = Shape::gen();
            // Mix tiny grains with long, tapered streaks of incandescent material.
            const float length = i % 4 == 0 ? 0.4f : 1.25f;
            shell->moveTo(0, -length);
            shell->cubicTo(0.38f, -length * 0.25f, 0.30f, length * 0.4f, 0, length);
            shell->cubicTo(-0.30f, length * 0.3f, -0.38f, -length * 0.3f, 0, -length);
            shell->close();
            shell->fill(255, 114, 8);
            particles->add(shell);
            auto core = Shape::gen();
            core->moveTo(0, -length * 0.85f);
            core->cubicTo(0.12f, -length * 0.2f, 0.12f, length * 0.2f, 0, length * 0.8f);
            core->cubicTo(-0.12f, length * 0.2f, -0.12f, -length * 0.2f, 0, -length * 0.85f);
            core->close();
            core->fill(255, 232, 106);
            particleCores->add(core);
            embers.push_back({shell, core, i / 40.0f, (i % 2 ? -1.0f : 1.0f) * (0.45f + (i % 7) * 0.21f)});
        }
        applyPalette(0);
        animate(0);
    }

    MyApp() :
        App("ThorVG VFX Demo", {1600, 1024}, true) {}

    bool content(Canvas* canvas, const App::Size& size) override
    {
        windowWidth = float(size.w);
        windowHeight = float(size.h);
        buildFire(canvas, size);
        canvas->add(title("ThorVG VFX Demo - Fire", 20, float(size.h) - 20));

        return true;
    }

    bool motion(Canvas*, float x, float y) override
    {
        const float dx = float(x) * 1600 / windowWidth - 800;
        const float dy = 893 - float(y) * 1024 / windowHeight;
        // Cursor direction biases the rising flow, rather than overturning the flame.
        targetLean = 0.528f * dx / sqrt(dx * dx + dy * dy + 180 * 180);
        return false;
    }

    bool update(Canvas* canvas, size_t elapsed) override
    {
        if (elapsed - previous < 16) return false;
        const float dt = min(float(elapsed - previous) * 0.001f, 0.08f);
        previous = elapsed;
        lean += (targetLean - lean) * (1 - exp(-4 * dt));
        // Anchor the base at y=893 and carry flame, glow and spark trajectories together.
        const Matrix wind{1, -lean, 893 * lean, 0, 1, 0, 0, 0, 1};
        fireScene->transform(wind);
        const Matrix ambient{650, -690 * lean, 800 + (893 - 540) * lean,
                             0, 690, 540, 0, 0, 1};
        warmth->transform(ambient);
        // Color holds use real seconds, independent of the 3x motion speed.
        // Red -> blue -> green, three seconds each.
        const int palette = (elapsed / 3000) % 3;
        if (palette != firePalette) applyPalette(palette);
        animate(elapsed * 0.001f * MotionSpeed);
        canvas->update();
        return true;
    }

    bool keydown(Canvas*, toolkit::Key key) override
    {
        if (key == toolkit::Key::Escape) quit();
        return false;
    }
};

int main(int argc, char** argv)
{
    Initializer::init(4);
    run(new MyApp, engine(argc, argv), EngineOption::None);
    Initializer::term();
    return 0;
}