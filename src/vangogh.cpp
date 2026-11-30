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

constexpr std::array<Color, 12> Sky = {{{18, 30, 66}, {25, 42, 91}, {32, 54, 115}, {39, 66, 132}, {49, 82, 147}, {65, 102, 156}, {85, 123, 164}, {110, 144, 175}, {139, 163, 180}, {169, 184, 181}, {191, 197, 170}, {209, 210, 178}}};
constexpr Color LightYellow{249, 226, 153};
constexpr std::array<Color, 6> Gold = {{{104, 126, 126}, {158, 158, 108}, {201, 183, 96}, {229, 201, 112}, {247, 222, 147}, {255, 238, 179}}};

struct MyApp : ::App
{
    std::mt19937 random{1889};
    Scene* painting = nullptr;
    std::array<Scene*, 2> trees{};
    std::array<std::array<Shape*, 3>, Sky.size()> skyBrush{};
    struct SkyVertex
    {
        Point origin, sine, cosine;
    };
    struct SkyMotion
    {
        Shape* shape;
        std::vector<PathCommand> commands;
        std::vector<SkyVertex> vertices;
        std::vector<Point> points;
    };
    std::vector<SkyMotion> skyMotion;
    struct Light
    {
        Paint* emitter;
        Shape* glow;
        float phase, speed, minimum;
    };
    std::vector<Light> lights;
    size_t previous = 0;
    bool skyAnimation = true;

    MyApp() :
        App("ThorVG VFX Demo", {1600, 1024}, true) {}

    float range(float a, float b)
    {
        return std::uniform_real_distribution<float>(a, b)(random);
    }

    Shape* brush(Scene* scene, Color color, float width, uint8_t alpha = 255)
    {
        auto shape = Shape::gen();
        shape->fill(0, 0, 0, 0);
        shape->strokeFill(color.r, color.g, color.b, alpha);
        shape->strokeWidth(width);
        shape->strokeCap(StrokeCap::Round);
        scene->add(shape);
        return shape;
    }

    void stroke(Shape* shape, Point p, float angle, float length, float bend = 0)
    {
        const float dx = std::cos(angle) * length, dy = std::sin(angle) * length;
        shape->moveTo(p.x, p.y);
        shape->cubicTo(p.x + dx * 0.33f - dy * bend, p.y + dy * 0.33f + dx * bend,
                       p.x + dx * 0.67f - dy * bend, p.y + dy * 0.67f + dx * bend,
                       p.x + dx, p.y + dy);
    }

    Shape* polygon(const std::vector<Point>& points, Color color)
    {
        auto shape = Shape::gen();
        shape->moveTo(points[0].x, points[0].y);
        for (size_t i = 1; i < points.size(); ++i)
            shape->lineTo(points[i].x, points[i].y);
        shape->close();
        shape->fill(color.r, color.g, color.b);
        painting->add(shape);
        return shape;
    }

    struct SkyGuide
    {
        Point p, tangent;
        float width, strength, along;
    };
    struct SkyFlow
    {
        float x, y, light, windX, windY;
    };
    static constexpr int FlowColumns = 102;
    static constexpr int FlowRows = 52;
    std::array<SkyFlow, FlowColumns * FlowRows> skyFlow{};

    void skyGuide(std::vector<SkyGuide>& guides, const std::vector<Point>& points,
                  float width, float strength)
    {
        float along = 0;
        Point previous = points.front();
        for (size_t i = 0; i + 1 < points.size(); ++i) {
            const auto a = points[i == 0 ? 0 : i - 1];
            const auto b = points[i];
            const auto c = points[i + 1];
            const auto d = points[std::min(i + 2, points.size() - 1)];
            for (int step = 0; step < 20; ++step) {
                const float t = step / 20.0f, t2 = t * t, t3 = t2 * t;
                auto sample = [=](float p0, float p1, float p2, float p3) {
                    return 0.5f * (2 * p1 + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t2 + (-p0 + 3 * p1 - 3 * p2 + p3) * t3);
                };
                auto tangent = [=](float p0, float p1, float p2, float p3) {
                    return 0.5f * ((-p0 + p2) + 2 * (2 * p0 - 5 * p1 + 4 * p2 - p3) * t + 3 * (-p0 + 3 * p1 - 3 * p2 + p3) * t2);
                };
                Point p{sample(a.x, b.x, c.x, d.x), sample(a.y, b.y, c.y, d.y)};
                Point direction{tangent(a.x, b.x, c.x, d.x), tangent(a.y, b.y, c.y, d.y)};
                const float length = std::hypot(direction.x, direction.y);
                direction.x /= length;
                direction.y /= length;
                along += std::hypot(p.x - previous.x, p.y - previous.y);
                guides.push_back({p, direction, width * (0.85f + 0.2f * std::sin(along * 0.007f)), strength, along});
                previous = p;
            }
        }
    }

    SkyFlow flow(Point p)
    {
        const float gx = std::clamp(p.x / 16, 0.0f, float(FlowColumns - 2));
        const float gy = std::clamp(p.y / 16, 0.0f, float(FlowRows - 2));
        const int x = int(gx), y = int(gy);
        const float u = gx - x, v = gy - y;
        const auto& a = skyFlow[y * FlowColumns + x];
        const auto& b = skyFlow[y * FlowColumns + x + 1];
        const auto& c = skyFlow[(y + 1) * FlowColumns + x];
        const auto& d = skyFlow[(y + 1) * FlowColumns + x + 1];
        auto mix = [=](float aa, float bb, float cc, float dd) {
            return (aa * (1 - u) + bb * u) * (1 - v) + (cc * (1 - u) + dd * u) * v;
        };
        const float angle = 0.5f * std::atan2(mix(a.y, b.y, c.y, d.y), mix(a.x, b.x, c.x, d.x));
        return {std::cos(angle), std::sin(angle), mix(a.light, b.light, c.light, d.light),
                mix(a.windX, b.windX, c.windX, d.windX), mix(a.windY, b.windY, c.windY, d.windY)};
    }

    void skyDab(Shape* shape, Point p, float length, float width)
    {
        // Tapered, slightly ragged bristles replace uniform round-ended dashes.
        std::array<Point, 7> left, right;
        Point lastDirection{};
        for (int i = 0; i < 7; ++i) {
            auto direction = flow(p);
            if (i > 0 && direction.x * lastDirection.x + direction.y * lastDirection.y < 0) {
                direction.x = -direction.x;
                direction.y = -direction.y;
            }
            const float taper = 0.25f + 0.75f * std::sin(Pi * (i + 0.3f) / 6.6f);
            const float halfWidth = width * 0.5f * taper * range(0.75f, 1.2f);
            left[i] = {p.x - direction.y * halfWidth, p.y + direction.x * halfWidth};
            right[i] = {p.x + direction.y * halfWidth, p.y - direction.x * halfWidth};
            p.x += direction.x * length / 6;
            p.y += direction.y * length / 6;
            lastDirection = {direction.x, direction.y};
        }
        shape->moveTo(left[0].x, left[0].y);
        for (int i = 1; i < 7; ++i)
            shape->lineTo(left[i].x, left[i].y);
        for (int i = 6; i >= 0; --i)
            shape->lineTo(right[i].x, right[i].y);
        shape->close();
    }

    void sky()
    {
        polygon({{0, 0}, {1600, 0}, {1600, 1024}, {0, 1024}}, {24, 40, 85});
        std::vector<SkyGuide> guides;
        // A rolling wave curls inward; its surrounding paint follows the same flow.
        skyGuide(guides, {{-100, 210}, {90, 326}, {245, 312}, {425, 215}, {600, 180}, {775, 205}, {870, 305}, {835, 405}, {730, 435}, {650, 365}, {667, 285}, {730, 265}, {781, 308}, {757, 350}, {718, 335}}, 83, 1.0f);
        skyGuide(guides, {{570, 618}, {750, 585}, {930, 495}, {1080, 443}, {1150, 463}, {1160, 528}, {1095, 559}, {1045, 520}, {1080, 485}, {1117, 505}, {1100, 528}}, 57, 0.85f);
        skyGuide(guides, {{-100, 550}, {200, 675}, {440, 700}, {800, 650}, {1150, 595}, {1380, 515}, {1660, 410}}, 75, 1.1f);
        for (int y = 0; y < FlowRows; ++y) {
            for (int x = 0; x < FlowColumns; ++x) {
                const Point p{float(x * 16), float(y * 16)};
                const SkyGuide* nearest = &guides.front();
                float distance2 = 1e12f;
                for (const auto& guide : guides) {
                    const float dx = p.x - guide.p.x, dy = p.y - guide.p.y;
                    const float d = dx * dx + dy * dy;
                    if (d < distance2) {
                        distance2 = d;
                        nearest = &guide;
                    }
                }
                const auto& g = *nearest;
                const float angle = std::atan2(g.tangent.y, g.tangent.x);
                const float base = 0.28f * std::sin(p.x * 0.006f + p.y * 0.009f)
                    - 0.28f * std::sin(p.y * 0.011f);
                const float influence = std::exp(-distance2 / (g.width * g.width * 5));
                // A doubled angle blends brush orientation without reversing the flow.
                const float dx = std::cos(base * 2) * (1 - influence) + std::cos(angle * 2) * influence;
                const float dy = std::sin(base * 2) * (1 - influence) + std::sin(angle * 2) * influence;
                const float across = (p.x - g.p.x) * -g.tangent.y + (p.y - g.p.y) * g.tangent.x;
                const float veins = 0.70f + 0.18f * std::sin(across * 0.13f + g.along * 0.007f)
                    + 0.12f * std::sin(across * 0.29f - g.along * 0.011f);
                const float light = std::exp(-distance2 / (g.width * g.width)) * veins * g.strength;
                skyFlow[y * FlowColumns + x] = {
                    dx, dy, light,
                    std::cos(base) * (1 - influence) + g.tangent.x * influence,
                    std::sin(base) * (1 - influence) + g.tangent.y * influence};
            }
        }
        // Interleave colors in three paint layers so highlights never form a solid band.
        for (int layer = 0; layer < 3; ++layer) {
            for (size_t c = 0; c < Sky.size(); ++c) {
                auto shape = skyBrush[c][layer] = Shape::gen();
                shape->fill(Sky[c].r, Sky[c].g, Sky[c].b, layer == 0 ? 230 : 205);
                painting->add(shape);
            }
            for (int i = 0; i < 10500; ++i) {
                const Point p{range(-25, 1620), range(-15, 805)};
                const auto current = flow(p);
                const float mottling = 0.65f * std::sin(p.x * 0.026f + std::sin(p.y * 0.017f))
                    + 0.45f * std::cos(p.y * 0.037f + p.x * 0.009f);
                const int color = std::clamp(int(2.3f + current.light * 5.9f + mottling + range(-2.5f, 2.5f)), 0, 11);
                const float length = range(14, 48) * (layer == 2 ? 0.8f : 1.0f);
                const float width = range(2.0f, 5.8f) * (layer == 0 ? 1.45f : 0.75f);
                skyDab(skyBrush[color][layer], p, length, width);
            }
        }
    }

    void prepareSkyMotion()
    {
        // Cache the original paint once: animation never resamples its random grain.
        for (const auto& color : skyBrush) {
            for (auto shape : color) {
                SkyMotion motion;
                motion.shape = shape;
                const PathCommand* commands = nullptr;
                const Point* points = nullptr;
                uint32_t commandCount = 0, pointCount = 0;
                shape->path(&commands, &commandCount, &points, &pointCount);
                motion.commands.reserve(commandCount);
                for (uint32_t i = 0; i < commandCount; ++i)
                    motion.commands.push_back(commands[i]);
                motion.vertices.reserve(pointCount);
                motion.points.resize(pointCount);
                for (uint32_t i = 0; i < pointCount; ++i) {
                    const auto p = points[i];
                    const auto current = flow({p.x, p.y});
                    const float phase = p.x * 0.004f + p.y * 0.003f;
                    const float amplitude = 8.0f + 6.0f * current.light;
                    const float a = amplitude * std::cos(phase);
                    const float b = amplitude * std::sin(phase);
                    motion.vertices.push_back({p, {current.windX * a, current.windY * a}, {current.windX * b, current.windY * b}});
                }
                skyMotion.push_back(std::move(motion));
            }
        }
    }

    void animateSky(float time)
    {
        // A slow traveling wave follows the eddies, with no wrap or restart seam.
        const float sine = std::sin(time * 0.60f);
        const float cosine = std::cos(time * 0.60f) - 1;
        for (auto& motion : skyMotion) {
            for (size_t i = 0; i < motion.vertices.size(); ++i) {
                const auto& v = motion.vertices[i];
                motion.points[i] = {v.origin.x + v.sine.x * sine + v.cosine.x * cosine,
                                    v.origin.y + v.sine.y * sine + v.cosine.y * cosine};
            }
            motion.shape->reset();
            motion.shape->appendPath(motion.commands.data(), motion.commands.size(),
                                     motion.points.data(), motion.points.size());
        }
    }

    Shape* neonGlow(float x, float y, float radius)
    {
        auto glow = Shape::gen();
        glow->appendCircle(x, y, radius, radius);
        auto gradient = RadialGradient::gen();
        gradient->radial(x, y, radius, x, y, 0);
        const Fill::ColorStop stops[] = {
            {0.0f, 255, 240, 170, 155},
            {0.22f, 255, 218, 104, 110},
            {0.55f, 247, 182, 62, 40},
            {1.0f, 247, 182, 62, 0}};
        gradient->colorStops(stops, 4);
        glow->fill(gradient);
        painting->add(glow);
        return glow;
    }

    void neonWindow(float x, float y, float w, float h)
    {
        auto glow = neonGlow(x + w * 0.5f, y + h * 0.5f, h * 2.0f);
        auto window = Shape::gen();
        window->appendRect(x, y, w, h);
        window->fill(255, 235, 163);
        painting->add(window);
        // Independent phases keep the village from blinking in unison.
        const float phase = std::fmod(float(lights.size()) * 2.399963f, Pi * 2);
        lights.push_back({window, glow, phase, 1.1f + 0.4f * std::sin(phase), 0.16f});
    }

    void moon(float x, float y, float radius)
    {
        radius *= 1.16f;
        auto glow = neonGlow(x, y, radius * 3.0f);
        auto halo = Scene::gen();
        painting->add(halo);
        lights.push_back({halo, glow, range(0, Pi * 2), 0.55f, 0.88f});

        // A broad painted aureole joins the moon to the surrounding blue sky.
        auto wash = Shape::gen();
        wash->appendCircle(x, y, radius * 2.65f, radius * 2.65f);
        auto gradient = RadialGradient::gen();
        gradient->radial(x, y, radius * 2.65f, x, y, 0);
        const Fill::ColorStop stops[] = {
            {0.0f, LightYellow.r, LightYellow.g, LightYellow.b, 255},
            {0.34f, Gold[4].r, Gold[4].g, Gold[4].b, 240},
            {0.57f, Gold[2].r, Gold[2].g, Gold[2].b, 205},
            {0.79f, 108, 158, 152, 130},
            {1.0f, 54, 97, 147, 0}};
        gradient->colorStops(stops, 5);
        wash->fill(gradient);
        halo->add(wash);
        const std::array<Color, 10> colors = {{{50, 85, 131}, {78, 115, 148}, {106, 148, 154}, {137, 167, 151}, Gold[0], Gold[1], Gold[2], Gold[3], Gold[4], Gold[5]}};
        for (int layer = 0; layer < 2; ++layer) {
            std::array<std::array<Shape*, 4>, 10> marks{};
            for (size_t c = 0; c < colors.size(); ++c) {
                for (int opacity = 0; opacity < 4; ++opacity) {
                    marks[c][opacity] = Shape::gen();
                    marks[c][opacity]->fill(colors[c].r, colors[c].g, colors[c].b, 55 * (opacity + 1));
                    halo->add(marks[c][opacity]);
                }
            }
            for (int i = 0; i < 1500; ++i) {
                const float r = radius * range(0.83f, 2.65f);
                const float angle = range(0, Pi * 2);
                const float sweep = range(12, 36) / r;
                const float width = range(1.0f, 3.6f);
                const int color = std::clamp(int(11 - r / radius * 3.5f + range(-2.5f, 2.5f)), 0, 9);
                std::array<Point, 7> left, right;
                for (int j = 0; j < 7; ++j) {
                    const float a = angle + sweep * j / 6;
                    const float orbit = r + 3 * std::sin(a * 3 + r * 0.07f);
                    const float taper = width * (0.2f + 0.8f * std::sin(Pi * j / 6)) * range(0.75f, 1.15f);
                    left[j] = {x + (orbit - taper) * std::cos(a), y + (orbit - taper) * std::sin(a) * 1.04f};
                    right[j] = {x + (orbit + taper) * std::cos(a), y + (orbit + taper) * std::sin(a) * 1.04f};
                }
                const float edgeFade = std::clamp((2.65f - r / radius) / 0.85f, 0.0f, 1.0f);
                auto shape = marks[color][std::min(3, int(edgeFade * 4))];
                shape->moveTo(left[0].x, left[0].y);
                for (int j = 1; j < 7; ++j)
                    shape->lineTo(left[j].x, left[j].y);
                for (int j = 6; j >= 0; --j)
                    shape->lineTo(right[j].x, right[j].y);
                shape->close();
            }
        }
        // The lit left edge opens to a pale interior on the right.
        auto disc = Shape::gen();
        disc->appendCircle(x, y, radius, radius);
        disc->fill(Gold[3].r, Gold[3].g, Gold[3].b);
        halo->add(disc);
        constexpr float inset = 0.50f, innerRadius = 0.88f;
        const float intersection = (1 - innerRadius * innerRadius + inset * inset) / (2 * inset);
        const float outerAngle = std::acos(intersection);
        const float innerAngle = std::atan2(std::sqrt(1 - intersection * intersection), intersection - inset);
        auto crescent = Shape::gen();
        crescent->moveTo(x + radius * intersection, y - radius * std::sin(outerAngle));
        for (int i = 1; i <= 80; ++i) {
            const float a = -outerAngle - (2 * Pi - 2 * outerAngle) * i / 80;
            crescent->lineTo(x + radius * std::cos(a), y + radius * std::sin(a));
        }
        for (int i = 0; i <= 60; ++i) {
            const float a = innerAngle + (2 * Pi - 2 * innerAngle) * i / 60;
            crescent->lineTo(x + radius * (inset + innerRadius * std::cos(a)),
                             y + radius * innerRadius * std::sin(a));
        }
        crescent->close();
        crescent->fill(LightYellow.r, LightYellow.g, LightYellow.b);
        crescent->blend(BlendMethod::ColorDodge);
        halo->add(crescent);

        const std::array<Color, 6> bodyColors = {{Gold[3], Gold[4], Gold[5],
                                                  Gold[2], Gold[3], Gold[4]}};
        std::array<Shape*, 6> bodyMarks{};
        for (size_t c = 0; c < bodyColors.size(); ++c)
            bodyMarks[c] = brush(halo, bodyColors[c], 1.2f, 210);
        for (int i = 0; i < 1000; ++i) {
            const float r = radius * range(0.1f, 1.5f), a = range(0, Pi * 2);
            const float sweep = range(6, 19) / r;
            Point start{x + radius * inset + r * std::cos(a), y + r * std::sin(a)};
            Point end{x + radius * inset + r * std::cos(a + sweep), y + r * std::sin(a + sweep)};
            if (std::hypot(start.x - x, start.y - y) > radius - 2 || std::hypot(end.x - x, end.y - y) > radius - 2) continue;
            const int color = int(range(0, 3)) + (r < radius * innerRadius ? 3 : 0);
            stroke(bodyMarks[color], start, a + Pi / 2, r * sweep, 0.13f);
        }
    }

    void star(float x, float y, float radius, bool isMoon = false)
    {
        if (isMoon) {
            moon(x, y, radius);
            return;
        }
        auto glow = neonGlow(x, y, radius * 2.8f);
        auto halo = Scene::gen();
        painting->add(halo);
        const float phase = range(0, Pi * 2);
        lights.push_back({halo, glow, phase, 1.0f + 0.25f * std::sin(phase), 0.32f});
        std::array<Shape*, Gold.size()> rings{};
        for (size_t i = 0; i < Gold.size(); ++i)
            rings[i] = brush(halo, Gold[i], 3.8f);
        for (int band = 0; band < 9; ++band) {
            float r = radius * (0.42f + band * 0.14f);
            for (float a = range(0, 0.2f); a < Pi * 2; a += range(0.15f, 0.33f)) {
                const float jitter = range(-2, 2);
                const int color = std::max(0, 5 - band / 2 - int(range(0, 2)));
                stroke(rings[color], {x + (r + jitter) * std::cos(a), y + (r + jitter) * std::sin(a)},
                       a + Pi / 2, range(5, 12), 0.12f);
            }
        }
        auto core = Shape::gen();
        core->appendCircle(x, y, radius * 0.48f, radius * 0.43f);
        core->fill(LightYellow.r, LightYellow.g, LightYellow.b);
        core->blend(BlendMethod::ColorDodge);
        halo->add(core);
        for (int i = 0; i < 24; ++i) {
            stroke(rings[5], {x + range(-radius * 0.3f, radius * 0.3f), y + range(-radius * 0.3f, radius * 0.3f)},
                   range(0, Pi), range(3, 8));
        }
    }

    float ridge(float x, int layer)
    {
        return 665 + layer * 82 + 30 * std::sin(x * 0.005f + layer * 1.5f)
            + 19 * std::sin(x * 0.013f + layer) - 70 * std::exp(-std::pow((x - 1240) / 210, 2));
    }

    void hills()
    {
        const std::array<Color, 3> bases = {{{25, 49, 77}, {26, 52, 66}, {22, 41, 49}}};
        for (int layer = 0; layer < 3; ++layer) {
            std::vector<Point> points{{0, 1024}};
            for (float x = 0; x <= 1600; x += 10)
                points.push_back({x, ridge(x, layer)});
            points.push_back({1600, 1024});
            polygon(points, bases[layer]);
            std::array<Shape*, 5> marks{};
            for (int c = 0; c < 5; ++c) {
                Color color = {uint8_t(32 + c * 8), uint8_t(61 + c * 9), uint8_t(78 + c * 12 - layer * 12)};
                marks[c] = brush(painting, color, range(2, 4));
            }
            for (int i = 0; i < 1550; ++i) {
                float x = range(0, 1600), y = ridge(x, layer) + range(5, 145);
                float slope = (ridge(x + 2, layer) - ridge(x, layer)) / 2;
                stroke(marks[int(range(0, 5))], {x, y}, std::atan(slope) * 0.6f, range(7, 29), 0.08f);
            }
        }
    }

    void house(float x, float y, float w, float h)
    {
        const int tone = int(range(0, 35));
        polygon({{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}},
                {uint8_t(51 + tone), uint8_t(65 + tone), uint8_t(73 + tone)});
        polygon({{x - 5, y}, {x + w * 0.45f, y - h * 0.55f}, {x + w + 5, y}}, {22, 33, 45});
        auto roof = brush(painting, {66, 84, 104}, 2);
        stroke(roof, {x - 3, y - 2}, std::atan2(-h * 0.55f, w * 0.45f), w * 0.52f);
        for (float wx = x + 7; wx < x + w - 6; wx += 12) {
            if (range(0, 1) < 0.58f) neonWindow(wx, y + 7, 4, 7);
        }
        auto wall = brush(painting, {36, 47, 59}, 2);
        for (float wx = x + 3; wx < x + w; wx += 7)
            stroke(wall, {wx, y + h - 2}, -Pi / 2, range(5, h * 0.6f));
    }

    void village()
    {
        struct Building
        {
            Scene* scene;
            float ground;
        };
        std::vector<Building> buildings;
        auto villageScene = painting;
        for (int row = 0; row < 5; ++row) {
            for (float x = 400 + range(0, 25); x < 1510; x += range(42, 73)) {
                const float y = 780 + row * 42 + 18 * std::sin(x * 0.012f) + range(-9, 9);
                const float w = range(25, 49), h = range(23, 38);
                painting = Scene::gen();
                house(x, y, w, h);
                buildings.push_back({painting, y + h});
            }
        }
        // Keep the tower, nave and lights together at the church's ground depth.
        painting = Scene::gen();
        polygon({{764, 884}, {764, 761}, {779, 688}, {795, 761}, {795, 884}}, {35, 48, 60});
        polygon({{767, 760}, {779, 688}, {780, 884}, {767, 884}}, {74, 91, 106});
        house(735, 870, 94, 64);
        neonWindow(777, 779, 4, 13);
        buildings.push_back({painting, 870 + 64});
        painting = villageScene;

        // Paint from back to front using the building base, not its roof height.
        std::stable_sort(buildings.begin(), buildings.end(),
                         [](const Building& a, const Building& b) { return a.ground < b.ground; });
        for (const auto& building : buildings)
            painting->add(building.scene);
    }

    float treeCenter(float t) { return 262 + 27 * std::sin(t * 8) + 40 * t; }
    float treeWidth(float t) { return 3 + 110 * std::pow(t, 0.78f) + 17 * std::sin(t * 23) * t; }

    void cypress()
    {
        auto foreground = painting;
        trees[0] = Scene::gen();
        foreground->add(trees[0]);
        painting = trees[0];
        std::vector<Point> edge;
        for (int i = 0; i <= 100; ++i) {
            const float t = i / 100.0f;
            edge.push_back({treeCenter(t) - treeWidth(t), 118 + t * 920});
        }
        for (int i = 100; i >= 0; --i) {
            const float t = i / 100.0f;
            edge.push_back({treeCenter(t) + treeWidth(t), 118 + t * 920});
        }
        polygon(edge, {13, 26, 28});
        const std::array<Color, 7> colors = {{{22, 42, 39}, {31, 51, 43}, {44, 59, 44}, {62, 68, 43}, {78, 77, 46}, {28, 46, 53}, {43, 61, 65}}};
        for (auto color : colors) {
            auto marks = brush(painting, color, range(2, 4));
            for (int i = 0; i < 125; ++i) {
                const float t = range(0.07f, 0.99f), side = range(-0.92f, 0.92f);
                const float end = std::max(0.015f, t - range(0.025f, 0.10f));
                const Point a{treeCenter(t) + treeWidth(t) * side, 118 + t * 920};
                const Point b{treeCenter(end) + treeWidth(end) * side, 118 + end * 920};
                marks->moveTo(a.x, a.y);
                marks->cubicTo(a.x - 9, a.y - 20, b.x + 8, b.y + 18, b.x, b.y);
            }
        }
        trees[1] = Scene::gen();
        foreground->add(trees[1]);
        painting = trees[1];
        // Use the same tapered profile for the silhouette and its brushwork.
        auto branchPoint = [](float t, float side) -> Point {
            const float center = 399 + 8 * t + 6 * std::sin(t * 7) * t;
            const float width = 0.5f + 62 * std::pow(t, 0.9f) * (1 + 0.1f * std::sin(t * 19));
            return {center + width * side, 444 + t * 580};
        };
        edge.clear();
        for (int i = 0; i <= 100; ++i)
            edge.push_back(branchPoint(i / 100.0f, -1));
        for (int i = 100; i >= 0; --i)
            edge.push_back(branchPoint(i / 100.0f, 1));
        polygon(edge, {15, 29, 29});
        for (auto color : colors) {
            for (int band = 0; band < 3; ++band) {
                auto marks = brush(painting, color, 1.0f + band * 0.9f);
                for (int i = 0; i < 40; ++i) {
                    const float t = (band + (i + range(0.15f, 0.85f)) / 40) / 3;
                    const float end = std::max(0.008f, t - range(0.025f, 0.095f));
                    const float side = range(-0.85f, 0.85f);
                    const auto a = branchPoint(t, side);
                    const auto b = branchPoint(end, side);
                    const auto c1 = branchPoint(t + (end - t) / 3, side - 0.05f);
                    const auto c2 = branchPoint(t + (end - t) * 2 / 3, side + 0.05f);
                    marks->moveTo(a.x, a.y);
                    marks->cubicTo(c1.x, c1.y, c2.x, c2.y, b.x, b.y);
                }
            }
        }
        painting = foreground;
    }

    bool content(Canvas* canvas, const Size& size) override
    {
        painting = Scene::gen();
        canvas->add(painting);
        const auto detailRandom = random;
        sky();
        prepareSkyMotion();
        random = detailRandom;
        star(140, 178, 32);
        star(401, 109, 29);
        star(579, 171, 25);
        star(829, 102, 27);
        star(1040, 165, 34);
        star(1190, 96, 22);
        star(1448, 171, 63, true);
        star(118, 416, 34);
        star(445, 330, 25);
        star(1310, 431, 28);
        star(1487, 563, 25);
        hills();
        village();
        cypress();
        const Matrix fit{size.w / 1600.0f, 0, 0, 0, size.h / 1024.0f, 0, 0, 0, 1};
        painting->transform(fit);
        canvas->add(title("ThorVG VFX Demo - Van Gogh", 20, float(size.h) - 20));
        return true;
    }

    bool update(Canvas* canvas, size_t elapsed) override
    {
        if (elapsed - previous < 33) return false;
        previous = elapsed;
        const float time = elapsed * 0.001f;
        if (skyAnimation) animateSky(time);
        const std::array<float, 2> sway = {
            0.014f * std::sin(time * 0.72f) + 0.003f * std::sin(time * 1.37f),
            0.018f * std::sin(time * 0.83f) + 0.004f * std::sin(time * 1.61f)};
        for (size_t i = 0; i < trees.size(); ++i) {
            // Horizontal displacement grows with height; the base stays at y=1024.
            const Matrix wind{1, -sway[i], 1024 * sway[i], 0, 1, 0, 0, 0, 1};
            trees[i]->transform(wind);
        }
        for (const auto& light : lights) {
            const float phase = time * light.speed + light.phase;
            const float pulse = 0.5f + 0.5f * std::sin(phase);
            const float cycle = std::fmod(phase, Pi * 2);
            // Two brief, smooth dips evoke a neon tube flickering back on.
            const float dip = 0.48f * std::exp(-std::pow((cycle - 4.5f) / 0.09f, 2))
                + 0.30f * std::exp(-std::pow((cycle - 4.8f) / 0.07f, 2));
            const float intensity = light.minimum + (1 - light.minimum) * pulse * pulse;
            const float shimmer = 0.95f + 0.05f * std::sin(phase * 13.0f);
            const float brightness = intensity * shimmer * (1 - dip);
            light.emitter->opacity(uint8_t(255 * brightness));
            light.glow->opacity(uint8_t(255 * brightness * brightness));
        }
        // Gently vary the lighter brushwork without rotating the painting.
        for (size_t c = 6; c < skyBrush.size(); ++c) {
            for (auto shape : skyBrush[c])
                shape->opacity(uint8_t(229 + 26 * std::sin(time * 0.35f + c * 0.45f)));
        }
        canvas->update();
        return true;
    }

    bool keydown(Canvas*, Key key) override
    {
        if (key == Key::Escape) quit();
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