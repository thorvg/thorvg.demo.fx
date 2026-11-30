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
    struct Channel
    {
        vector<Point> points;
        int depth;
    };
    vector<Channel> channels;
    array<Shape*, 3> cores{}, edges{}, halos{};
    Scene* bolt = nullptr;
    Shape *skyFlash = nullptr, *cloudLight = nullptr, *groundLight = nullptr;
    Shape* ambientVeil = nullptr;
    Shape* cloudSeed = nullptr;
    float leaderDelay = 0;
    Shape* lightningRod = nullptr;
    static constexpr float RodHeight = 10;
    array<Shape*, 3> lightScatter{};
    mt19937 random{std::random_device{}()};
    float strikeTime = 0, nextStrike = 0, revealed = 0;
    array<float, 4> pulses{};
    size_t previous = 0;
    float targetX = 800, cursorX = 800, windowWidth = 1600;
    bool rodLocked = false;
    array<Scene*, 2> fog{};
    array<Shape*, 24> wisps{};
    Matrix cloudPose(size_t i, float time) const
    {
        const bool front = i % 3 == 0;
        const float phase = i * 2.39996f;
        const float x = fmod(i * 107.0f + time * 3 * (12 + i % 5 * 3), 2624.0f) - 512;
        const float y = front ? groundY(x) + 1.5f * (16 + 12 * sin(time * .45f + phase))
                              : groundY(x) - 3 * (14 + (i % 3) * 15 - 7 * sin(time * .45f + phase));
        const float width = 1.5f * (180 + (i % 5) * 27 + 24 * sin(time * .27f + phase));
        const float height = 1.5f * (front ? 1.3f : 2.0f) * (26 + (i % 4) * 8 + 5 * sin(time * .38f + phase));
        return {width, width * .35f * sin(time * .19f + phase), x, 0, height, y, 0, 0, 1};
    }

    void animateFog(float time, float brightness)
    {
        const float strikeX = channels.front().points.front().x;
        for (size_t i = 0; i < wisps.size(); ++i) {
            const bool front = i % 3 == 0;
            const float phase = i * 2.39996f;
            const auto pose = cloudPose(i, time);
            wisps[i]->transform(pose);
            const float flash = brightness * exp(-(pose.e13 - strikeX) * (pose.e13 - strikeX) / 220000);
            wisps[i]->opacity(uint8_t((front ? .75f : 1.0f) * (100 + 24 * sin(time * .52f + phase) + 125 * flash)));
        }
    }

    float groundY(float x) const
    {
        return 936 + 4 * sin(x * 0.012f) + 2 * sin(x * 0.039f);
    }

    float range(float low, float high)
    {
        return uniform_real_distribution<float>(low, high)(random);
    }

    Shape* stroke(Scene* scene, float width, Color color)
    {
        auto shape = Shape::gen();
        shape->fill(0, 0, 0, 0);
        shape->strokeFill(color.r, color.g, color.b);
        shape->strokeWidth(width);
        shape->strokeCap(StrokeCap::Round);
        shape->strokeJoin(StrokeJoin::Round);
        scene->add(shape);
        return shape;
    }

    Shape* glow(Scene* scene, Color color, uint8_t alpha)
    {
        auto shape = Shape::gen();
        shape->appendCircle(0, 0, 1, 1);
        auto fill = RadialGradient::gen();
        fill->radial(0, 0, 1, 0, 0, 0);
        const Fill::ColorStop stops[] = {
            {0, color.r, color.g, color.b, alpha},
            {0.25f, color.r, color.g, color.b, uint8_t(alpha * 0.45f)},
            {0.65f, color.r, color.g, color.b, uint8_t(alpha * 0.1f)},
            {1, color.r, color.g, color.b, 0}};
        fill->colorStops(stops, 4);
        shape->fill(fill);
        scene->add(shape);
        return shape;
    }

    vector<Point> fracture(Point start, Point end, float roughness, int levels)
    {
        vector<Point> points{start, end};
        for (int level = 0; level < levels; ++level) {
            vector<Point> split;
            split.reserve(points.size() * 2 - 1);
            for (size_t i = 0; i + 1 < points.size(); ++i) {
                const auto a = points[i], b = points[i + 1];
                const float dx = b.x - a.x, dy = b.y - a.y;
                const float length = max(1.0f, hypot(dx, dy));
                const float t = range(0.36f, 0.64f);
                const float offset = range(-roughness, roughness);
                split.push_back(a);
                split.push_back({a.x + dx * t - dy / length * offset,
                                 a.y + dy * t + dx / length * offset});
            }
            split.push_back(points.back());
            points = std::move(split);
            roughness *= 0.49f;
        }
        return points;
    }

    void strike(float time)
    {
        targetX = cursorX;
        rodLocked = true;
        lightningRod->translate(targetX, groundY(targetX));
        strikeTime = time;
        nextStrike = time + range(1.7f, 3.5f);
        pulses = {{0.065f, range(0.14f, 0.19f), range(0.25f, 0.32f), range(0.39f, 0.47f)}};
        channels.clear();
        Point start{range(540, 1060), -25};
        leaderDelay = 0;
        vector<Point> origins;
        for (size_t i = 0; i < wisps.size(); ++i) {
            const auto pose = cloudPose(i, time);
            const Point p{pose.e13, pose.e23 - 740 + pose.e22 * .18f};
            if (p.x > 200 && p.x < 1400 && p.y > 20 && p.y < 300) origins.push_back(p);
        }
        if (!origins.empty()) {
            start = origins[random() % origins.size()];
            leaderDelay = .10f;
        }
        for (auto& pulse : pulses)
            pulse += leaderDelay;
        const Point end{targetX, groundY(targetX)};
        channels.push_back({fracture(start, end, 175, 7), 0});
        const auto main = channels.front().points;
        for (int i = 0; i < 14; ++i) {
            const size_t index = size_t(range(12, 111));
            const auto origin = main[index];
            const float side = range(0, 1) < 0.5f ? -1.0f : 1.0f;
            const Point tip{origin.x + side * range(75, 265), min(917.0f, origin.y + range(80, 240))};
            auto path = fracture(origin, tip, range(22, 48), 4);
            channels.push_back({path, 1});
            for (int j = 0; j < 2; ++j) {
                const auto fork = path[size_t(range(4, 13))];
                channels.push_back({fracture(fork, {fork.x + side * range(25, 105), min(923.0f, fork.y + range(30, 100))}, 13, 3), 2});
            }
        }
        const Matrix cloud{420, 0, start.x, 0, 180, start.y, 0, 0, 1};
        cloudSeed->transform(Matrix{150, 0, start.x, 0, 85, start.y, 0, 0, 1});
        cloudLight->transform(cloud);
        for (size_t i = 0; i < lightScatter.size(); ++i) {
            const auto p = main[(i + 1) * (main.size() - 1) / 4];
            const Matrix scattering{520, 0, p.x, 0, 390, p.y, 0, 0, 1};
            lightScatter[i]->transform(scattering);
        }
        const Matrix ground{310, 0, end.x, 0, 42, groundY(end.x) + 10, 0, 0, 1};
        groundLight->transform(ground);
        drawChannels(1);
    }

    void drawChannels(float progress)
    {
        revealed = progress;
        for (int i = 0; i < 3; ++i) {
            cores[i]->reset();
            edges[i]->reset();
            halos[i]->reset();
        }
        for (const auto& channel : channels) {
            const auto& points = channel.points;
            const auto& main = channels.front().points;
            const float limit = main.front().y + (main.back().y - main.front().y) * progress;
            if (points[0].y > limit) continue;
            for (auto paint : {cores[channel.depth], edges[channel.depth], halos[channel.depth]}) {
                paint->moveTo(points[0].x, points[0].y);
                for (size_t i = 1; i < points.size(); ++i) {
                    if (points[i].y > limit) break;
                    paint->lineTo(points[i].x, points[i].y);
                }
            }
        }
    }

    void animate(float time)
    {
        if (time >= nextStrike) strike(time);
        const float age = time - strikeTime;
        // A dim descending leader is followed by several fast return strokes.
        float brightness = age >= leaderDelay && age < pulses[0] ? 0.12f : 0;
        for (size_t i = 0; i < pulses.size(); ++i) {
            const float dt = age - pulses[i];
            if (dt >= 0) {
                const float strength = i == 0 ? 1.0f : (0.75f - i * 0.12f);
                brightness += strength * exp(-dt / (i == 0 ? 0.043f : 0.028f));
            }
        }
        brightness = clamp(brightness, 0.0f, 1.0f);
        if (age < pulses[0] || revealed < 1) drawChannels(clamp((age - leaderDelay) / (pulses[0] - leaderDelay), 0.0f, 1.0f));
        bolt->opacity(uint8_t(255 * brightness));
        // Keep the rod fixed through the gaps between pulses, until the final stroke fades.
        if (rodLocked && age >= pulses.back() && uint8_t(255 * brightness) == 0) {
            rodLocked = false;
            targetX = cursorX;
            lightningRod->translate(targetX, groundY(targetX));
        }
        for (int i = 1; i < 3; ++i) {
            const uint8_t alpha = uint8_t(255 * pow(brightness, 0.6f + i * 0.3f) * (i == 1 ? 0.8f : 0.5f));
            cores[i]->opacity(alpha);
            edges[i]->opacity(alpha);
            halos[i]->opacity(alpha);
        }
        // Broad atmospheric scattering accompanies every lightning flash.
        skyFlash->opacity(uint8_t(48 * brightness));
        ambientVeil->opacity(uint8_t(3 + 16 * brightness));
        for (auto scatter : lightScatter)
            scatter->opacity(uint8_t(210 * brightness));
        const float charge = leaderDelay > 0 && age < leaderDelay ? sin(Pi * .5f * age / leaderDelay) : 0;
        cloudLight->opacity(uint8_t(235 * sqrt(max(brightness, charge * .22f))));
        cloudSeed->opacity(leaderDelay > 0 ? uint8_t(230 * max(charge, brightness)) : 0);
        groundLight->opacity(uint8_t(255 * brightness));
        animateFog(time, max(brightness, charge * .5f));
    }

    void buildLightning(Canvas* canvas, const App::Size& size)
    {
        auto scene = Scene::gen();
        const Matrix fit{size.w / 1600.0f, 0, 0, 0, size.h / 1024.0f, 0, 0, 0, 1};
        scene->transform(fit);
        canvas->add(scene);
        auto background = Shape::gen();
        background->appendRect(0, 0, 1600, 1024);
        auto sky = LinearGradient::gen();
        sky->linear(0, 0, 0, 1024);
        const Fill::ColorStop stops[] = {{0, 4, 6, 15, 255}, {0.65f, 12, 16, 29, 255}, {1, 23, 28, 41, 255}};
        sky->colorStops(stops, 3);
        background->fill(sky);
        scene->add(background);
        cloudLight = glow(scene, {131, 156, 226}, 100);
        for (int i = 0; i < 16; ++i) {
            auto cloud = glow(scene, {2, 4, 10}, 175);
            const Matrix place{range(230, 450), 0, range(-100, 1700), 0, range(90, 185), range(-70, 230), 0, 0, 1};
            cloud->transform(place);
        }
        skyFlash = Shape::gen();
        skyFlash->appendRect(0, 0, 1600, 1024);
        skyFlash->fill(153, 176, 231);
        scene->add(skyFlash);
        for (auto& scatter : lightScatter)
            scatter = glow(scene, {109, 143, 216}, 85);
        // Move both mist layers into the upper sky for the cloud preview.
        fog[0] = Scene::gen();
        fog[0]->translate(0, -740);
        auto ground = Shape::gen();
        ground->moveTo(0, groundY(0));
        for (int x = 0; x <= 1600; x += 20)
            ground->lineTo(float(x), groundY(float(x)));
        ground->lineTo(1600, 1024);
        ground->lineTo(0, 1024);
        ground->close();
        ground->fill(3, 5, 10);
        scene->add(ground);
        groundLight = glow(scene, {112, 157, 255}, 140);
        ambientVeil = Shape::gen();
        ambientVeil->appendRect(0, 0, 1600, 1024);
        ambientVeil->fill(104, 130, 178);
        scene->add(ambientVeil);
        // Preserve the foreground layer's motion and density.
        fog[1] = Scene::gen();
        fog[1]->translate(0, -740);
        for (size_t i = 0; i < wisps.size(); ++i)
            wisps[i] = glow(fog[i % 3 == 0 ? 1 : 0], {145, 166, 190}, 95);
        lightningRod = stroke(scene, 1, {255, 218, 65});
        lightningRod->opacity(128);
        lightningRod->moveTo(0, 0.5f);
        lightningRod->lineTo(0, -RodHeight);
        lightningRod->translate(targetX, groundY(targetX));
        bolt = Scene::gen();
        scene->add(bolt);
        auto diffuse = Scene::gen();
        bolt->add(diffuse);
        diffuse->add(SceneEffect::GaussianBlur, 12.0, 0, 0, 70);
        auto bloom = Scene::gen();
        bolt->add(bloom);
        bloom->add(SceneEffect::GaussianBlur, 2.5, 0, 0, 70);
        for (int i = 2; i >= 0; --i) {
            const float width = i == 0 ? 2.2f : (i == 1 ? 1.0f : 0.55f);
            halos[i] = stroke(diffuse, width * 7, {64, 101, 235});
            edges[i] = stroke(bloom, width * 2.7f, {127, 175, 255});
            cores[i] = stroke(bolt, width, {238, 247, 255});
        }
        cloudSeed = glow(scene, {180, 205, 255}, 180);
        // Cloud layers veil both the bolt core and its bloom.
        scene->add(fog[0]);
        scene->add(fog[1]);
        strike(0);
        animate(0);
    }

    MyApp() :
        App("ThorVG VFX Demo", {1600, 1024}, true) {}

    bool content(Canvas* canvas, const App::Size& size) override
    {
        windowWidth = float(size.w);
        buildLightning(canvas, size);
        canvas->add(title("ThorVG VFX Demo - Lightning", 20, float(size.h) - 20));
        return true;
    }

    bool motion(Canvas* canvas, float x, float) override
    {
        cursorX = clamp(float(x) * 1600 / windowWidth, 0.0f, 1600.0f);
        if (rodLocked) return false;
        targetX = cursorX;
        lightningRod->translate(targetX, groundY(targetX));
        canvas->update();
        return true;
    }

    bool update(Canvas* canvas, size_t elapsed) override
    {
        if (elapsed - previous < 16) return false;
        previous = elapsed;
        animate(elapsed * 0.001f);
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