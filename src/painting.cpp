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
    struct Stroke
    {
        Shape* shape;
        float start;
        float duration;
        float progress = -1;
        bool wash = false;
    };
    vector<Stroke> strokes;
    Scene* drawing = nullptr;
    static constexpr double DrawingBlur = 0.5;
    // Playback multiplier: higher values draw faster (must be positive).
    static constexpr float DrawingSpeed = 4.5f;
    float duration = .4f;
    size_t started = 0;
    Point cursor{}, pressPosition{}, viewOffset{};
    float zoom = 1, fitScale = 1;
    bool pressed = false, dragging = false;
    bool completed = false, restart = false, viewDirty = false;

    MyApp() :
        App("ThorVG VFX Demo - Painting", {1600, 1024}, true) {}

    // Each entry is one pen stroke: a start point followed by cubic controls.
    Shape* line(initializer_list<Point> points, float width = .65f)
    {
        auto shape = Shape::gen();
        shape->fill(0, 0, 0, 0);
        shape->strokeFill(116, 105, 92, 220);
        shape->strokeWidth(width);
        shape->strokeCap(StrokeCap::Round);
        shape->strokeJoin(StrokeJoin::Round);
        auto p = points.begin();
        shape->moveTo(p->x, p->y);
        auto previous = *p++;
        float length = 0;
        while (p != points.end()) {
            auto a = *p++, b = *p++, c = *p++;
            shape->cubicTo(a.x, a.y, b.x, b.y, c.x, c.y);
            length += hypot(a.x - previous.x, a.y - previous.y) + hypot(b.x - a.x, b.y - a.y) + hypot(c.x - b.x, c.y - b.y);
            previous = c;
        }
        const float seconds = max(.18f, length / 100);
        shape->trimpath(0, 0);
        shape->opacity(0);
        drawing->add(shape);
        strokes.push_back({shape, duration, seconds});
        duration += seconds + .09f;
        return shape;
    }

    Shape* fadedLine(initializer_list<Point> points, float width)
    {
        auto shape = line(points, width);
        auto fade = LinearGradient::gen();
        fade->linear(points.begin()->x, 0, (points.end() - 1)->x, 0);
        const Fill::ColorStop colors[] = {
            {0, 116, 105, 92, 0}, {.2f, 116, 105, 92, 220}, {.7f, 116, 105, 92, 220}, {1, 116, 105, 92, 0}};
        fade->colorStops(colors, 4);
        shape->strokeFill(fade);
        return shape;
    }

    void iris(Point center, float radius)
    {
        auto shape = Shape::gen();
        shape->appendCircle(center.x, center.y, radius, radius);
        auto tint = RadialGradient::gen();
        tint->radial(center.x, center.y - 1, radius, center.x, center.y - 1, 0);
        const Fill::ColorStop colors[] = {
            {0, 113, 108, 98, 175}, {.55f, 142, 134, 116, 145}, {1, 166, 156, 135, 90}};
        tint->colorStops(colors, 3);
        shape->fill(tint);
        shape->opacity(0);
        drawing->add(shape);
        strokes.push_back({shape, duration, .3f, -1, true});
        duration += .35f;
        auto reflection = Shape::gen();
        reflection->appendCircle(center.x - radius * .43f, center.y - radius * .45f, radius * .15f, radius * .15f);
        reflection->fill(255, 255, 255, 235);
        reflection->opacity(0);
        drawing->add(reflection);
        strokes.push_back({reflection, duration, .15f, -1, true});
        duration += .2f;
    }

    void pupil(Point center, float radius)
    {
        auto shape = Shape::gen();
        shape->appendCircle(center.x, center.y, radius, radius);
        auto tint = RadialGradient::gen();
        tint->radial(center.x, center.y, radius, center.x, center.y, 0);
        const Fill::ColorStop colors[] = {
            {0, 153, 124, 99, 255}, {.65f, 153, 124, 99, 255}, {.85f, 153, 124, 99, 160}, {1, 153, 124, 99, 0}};
        tint->colorStops(colors, 4);
        shape->fill(tint);
        shape->opacity(0);
        drawing->add(shape);
        strokes.push_back({shape, duration, .18f, -1, true});
        duration += .27f;
        auto reflection = Shape::gen();
        reflection->appendCircle(center.x - radius * .28f, center.y - radius * .3f, radius * .4f, radius * .4f);
        reflection->fill(255, 255, 255, 225);
        reflection->opacity(0);
        drawing->add(reflection);
        strokes.push_back({reflection, duration, .12f, -1, true});
        duration += .16f;
    }

    // Transparent washes retain the paper underneath the rose pigment.
    void shirtWash(Scene* layer)
    {
        auto cloth = Shape::gen();
        cloth->moveTo(-16, 160);
        cloth->cubicTo(-27, 173, -37, 188, -52, 201);
        cloth->cubicTo(-76, 222, -97, 235, -109, 254);
        cloth->cubicTo(-121, 288, -172, 352, -190, 388);
        cloth->cubicTo(-201, 410, -209, 426, -213, 440);
        cloth->cubicTo(-211, 446, -201, 452, -196, 454);
        cloth->cubicTo(-180, 445, -170, 438, -161, 437);
        cloth->cubicTo(-177, 465, -196, 490, -214, 513);
        cloth->cubicTo(-219, 521, -222, 529, -220, 534);
        cloth->cubicTo(-219, 536, -217, 536, -215, 535);
        cloth->cubicTo(-218, 545, -213, 559, -205, 567);
        cloth->cubicTo(-196, 569, -185, 565, -176, 565);
        cloth->cubicTo(-158, 556, -137, 544, -117.625f, 533.25f);
        cloth->cubicTo(-97, 544, -66, 548, -40, 539);
        cloth->cubicTo(-33, 537, -23.3f, 533, -23, 527);
        cloth->cubicTo(-22.7f, 519, -22.7f, 501, -22.649875f, 483.076f);
        cloth->cubicTo(12, 457, 62, 414, 85, 391);
        cloth->cubicTo(89, 343, 102, 306, 116, 273);
        cloth->cubicTo(112, 267, 108, 260, 107, 252);
        cloth->cubicTo(107, 246, 109, 241, 110, 234);
        cloth->cubicTo(107, 230, 101, 226, 96, 222);
        cloth->cubicTo(79, 213, 59, 196, 47, 177);
        cloth->cubicTo(24, 163, 3, 151, -16, 160);
        cloth->close();
        cloth->fill(255, 255, 255);
        // Choose coverage once per drawing; keep it stable during playback.
        mt19937 coverageRandom{random_device{}()};
        const float coverage = uniform_real_distribution<float>(.98f, 1.02f)(coverageRandom);
        cloth->transform({coverage, 0, -50 * (1 - coverage),
                          0, coverage, 365 * (1 - coverage), 0, 0, 1});
        layer->clip(cloth);
        // Share the sleeve blur instead of filtering both sleeves separately.
        layer->add(SceneEffect::GaussianBlur, 1.8, 0, 0, 70);

        const float start = duration;
        // Repeatable uneven brushwork, so replay never changes the drawing.
        uint32_t seed = 713;
        auto random = [&]() {
            seed = seed * 1664525u + 1013904223u;
            return float(seed >> 8) / 16777216.0f;
        };
        // Separate fabric panels: the sleeve pattern turns at the armhole.
        auto sleeve = Shape::gen();
        sleeve->moveTo(15, 314);
        sleeve->cubicTo(45, 319, 76, 336, 94, 350);
        sleeve->lineTo(140, 400);
        sleeve->lineTo(-180, 600);
        sleeve->lineTo(-240, 565);
        sleeve->lineTo(-215, 535);
        sleeve->cubicTo(-188, 499, -146, 459, -126, 434);
        sleeve->cubicTo(-107, 409, -91, 386, -68, 380);
        sleeve->cubicTo(-70, 374, -60, 364, -53, 356);
        sleeve->cubicTo(-34, 343, -7, 327, 15, 314);
        sleeve->close();
        sleeve->fill(255, 255, 255);

        auto farSleeve = Shape::gen();
        farSleeve->moveTo(-109, 254);
        farSleeve->cubicTo(-121, 288, -151, 338, -178, 375);
        farSleeve->cubicTo(-184, 383, -180, 390, -174, 394);
        farSleeve->cubicTo(-172, 406, -174, 423, -161, 437);
        farSleeve->lineTo(-196, 454);
        farSleeve->lineTo(-240, 455);
        farSleeve->lineTo(-240, 250);
        farSleeve->close();
        farSleeve->fill(255, 255, 255);

        // Exclude both sleeves with geometry instead of two offscreen masks.
        auto backClip = Shape::gen();
        backClip->appendRect(-500, 100, 900, 550);
        for (auto panel : {sleeve, farSleeve}) {
            const PathCommand* commands;
            const Point* points;
            uint32_t commandCount, pointCount;
            panel->path(&commands, &commandCount, &points, &pointCount);
            backClip->appendPath(commands, commandCount, points, pointCount);
        }
        backClip->fill(255, 255, 255);
        backClip->fillRule(FillRule::EvenOdd);
        auto back = Scene::gen();
        back->clip(backClip);
        layer->add(back);
        auto nearArm = Scene::gen();
        nearArm->clip(sleeve);
        layer->add(nearArm);
        auto farArm = Scene::gen();
        farArm->clip(farSleeve);
        layer->add(farArm);

        auto wash = [&](Scene* panel, float y0, float y1, float firstX, int count,
                        float slope, float bow, float phase, float spacing) {
            const float height = y1 - y0;
            for (int i = 0; i < count; ++i) {
                const float x = firstX + i * spacing;
                const float width = (15 + random() * 5) * 1.75f;
                const float bend = bow * (.9f + random() * .2f);
                // Omit the cuff stripe and the two previously removed sleeve stripes.
                if (panel == nearArm && i <= 2) {
                    // Preserve the brush variation of all remaining stripes.
                    for (int sample = 0; sample < 48 * 3; ++sample)
                        random();
                    continue;
                }
                const float time = start + phase + i * .12f;
                const float angle = slope + (panel == back ? 0 : .075f * sinf(i * 1.73f + phase));
                // Locate this brush stroke at the shoulder seam. Fade pigment
                // before it reaches the cut edge, without blurring the texture.
                float lo = 0, hi = 1;
                for (int step = 0; step < 16; ++step) {
                    const float t = (lo + hi) * .5f;
                    const float cx = x + t * height * angle + 3 * bend * t * (1 - t);
                    const float seamSlope = cx < 15 ? -.78f : .455f;
                    if (y0 + t * height < 314 + (cx - 15) * seamSlope) lo = t;
                    else hi = t;
                }
                const float t = (lo + hi) * .5f;
                const float seamX = x + t * height * angle + 3 * bend * t * (1 - t);
                const bool shoulder = panel != farArm && seamX > -230;
                const float seamSlope = seamX < 15 ? -.78f : .455f;
                const float seamY = 314 + (seamX - 15) * seamSlope;
                const float normalScale = 1 / sqrtf(1 + seamSlope * seamSlope);
                const float nx = -seamSlope * normalScale, ny = normalScale;

                // Nested translucent brush strokes soften the curved edges.
                for (int pass = 0; pass < 6; ++pass) {
                    auto band = Shape::gen();
                    band->moveTo(x, y0);
                    band->cubicTo(x + height * angle / 3 + bend, y0 + height / 3,
                                  x + height * angle * 2 / 3 + bend, y0 + height * 2 / 3,
                                  x + height * angle, y1);
                    band->fill(0, 0, 0, 0);
                    band->strokeWidth(width * (1 - pass * .115f));
                    band->strokeCap(StrokeCap::Round);
                    const uint8_t alpha = uint8_t(12 + pass * 2);
                    if (shoulder) {
                        auto fade = LinearGradient::gen();
                        fade->linear(seamX - nx * 40, seamY - ny * 40, seamX + nx * 40, seamY + ny * 40);
                        const Fill::ColorStop stops[] = {
                            {0, 233, 158, 150, uint8_t(panel == back ? alpha : 0)},
                            {.35f, 233, 158, 150, 0},
                            {.65f, 233, 158, 150, 0},
                            {1, 233, 158, 150, alpha}};
                        fade->colorStops(stops, 4);
                        band->strokeFill(fade);
                    } else band->strokeFill(233, 158, 150, alpha);
                    band->opacity(0);
                    panel->add(band);
                    strokes.push_back({band, time, .65f, -1, true});
                }
                // Subpixel grains share one path; separate radial gradients
                // are indistinguishable after the wash blur at this size.
                auto grains = Shape::gen();
                grains->fill(208, 126, 125, 10);
                grains->opacity(0);
                // Pigment follows the bend, with no individual stripe masks.
                for (int j = 0; j < 48; ++j) {
                    const float t = random();
                    const float y = y0 + t * height;
                    const float cx = x + t * height * angle + 3 * bend * t * (1 - t) + width * (random() - .5f) * .7f;
                    const bool grain = j >= 16;
                    const float radius = grain ? .35f + random() * 1.1f : 5 + random() * 13;
                    const bool lift = !grain && j % 3 != 0;
                    const float distance = (cx - seamX) * nx + (y - seamY) * ny;
                    const float feather = shoulder ? clamp((fabsf(distance) - 12) / 28, 0.0f, 1.0f) : 1.0f;
                    if (grain) {
                        const float r = radius * sqrtf(feather);
                        if (r > 0) grains->appendCircle(cx, y, r, r);
                        continue;
                    }
                    auto bloom = Shape::gen();
                    bloom->appendCircle(cx, y, radius, radius);
                    auto pigment = RadialGradient::gen();
                    pigment->radial(cx, y, radius, cx, y, 0);
                    const Fill::ColorStop colors[] = {
                        {0, uint8_t(lift ? 252 : 208), uint8_t(lift ? 250 : 126), uint8_t(lift ? 246 : 125), uint8_t((lift ? 85 : (grain ? 30 : 32)) * feather)},
                        {1, uint8_t(lift ? 252 : 208), uint8_t(lift ? 250 : 126), uint8_t(lift ? 246 : 125), 0}};
                    pigment->colorStops(colors, 2);
                    bloom->fill(pigment);
                    bloom->opacity(0);
                    panel->add(bloom);
                    strokes.push_back({bloom, time, .8f, -1, true});
                }
                panel->add(grains);
                strokes.push_back({grains, time, .8f, -1, true});
            }
        };
        wash(back, 145, 555, -340, 9, .38f, -37, 0, 80.0f / 1.5f);
        wash(nearArm, 290, 585, -316, 5, .62f, -24, .3f, 112);
        wash(farArm, 250, 470, -250, 3, .3f, -18, .5f, 112);
        duration += 2.6f;
    }

    Shape* skinContour(initializer_list<Point> points)
    {
        auto shape = Shape::gen();
        auto p = points.begin();
        shape->moveTo(p->x, p->y);
        ++p;
        while (p != points.end()) {
            auto a = *p++, b = *p++, c = *p++;
            shape->cubicTo(a.x, a.y, b.x, b.y, c.x, c.y);
        }
        shape->close();
        return shape;
    }

    void skinWash(Scene* layer, Shape* shape, Point top, Point bottom, bool fadeOut = false, uint8_t shade = 65)
    {
        auto tint = LinearGradient::gen();
        tint->linear(top.x, top.y, bottom.x, bottom.y);
        Fill::ColorStop colors[] = {
            {0, 221, 167, 139, shade}, {.3f, 244, 207, 174, 85}, {.65f, 244, 204, 175, uint8_t(fadeOut ? 48 : 70)}, {1, 242, 204, 176, uint8_t(fadeOut ? 0 : 40)}};
        // Lift the skin pigment 20% toward white, preserving wash opacity.
        constexpr float brightness = .2f;
        for (auto& color : colors) {
            color.r = uint8_t(color.r + (255 - color.r) * brightness + .5f);
            color.g = uint8_t(color.g + (255 - color.g) * brightness + .5f);
            color.b = uint8_t(color.b + (255 - color.b) * brightness + .5f);
        }
        tint->colorStops(colors, 4);
        shape->fill(tint);
        shape->opacity(0);
        layer->add(shape);
        strokes.push_back({shape, duration, .85f, -1, true});
        duration += .95f;
    }

    void hairWash(Scene* layer)
    {
        auto hair = skinContour({{3, 38}, {10, 1}, {22, -35}, {52, -55}, {64, -63}, {76, -68}, {87, -67}, {95, -67}, {100, -64.5f}, {107, -64.5f}, {114, -64.5f}, {116, -66}, {123, -65.75f}, {139, -64}, {153, -54}, {165, -40}, {177, -26}, {182, -10}, {199, -7}, {226, -1}, {264, -10}, {298, -3}, {316, 0}, {326, 8}, {334, 16}, {304, -5}, {260, 8}, {222, 17}, {252, 29}, {286, 43}, {305, 67}, {315, 80}, {320, 97}, {323, 113}, {303, 87}, {281, 72}, {253, 61}, {273, 83}, {282, 104}, {276, 123}, {276, 140}, {287, 150}, {298, 158}, {276, 159}, {257, 141}, {246, 124}, {256, 147}, {269, 161}, {281, 169}, {276, 168}, {269, 164}, {263, 158}, {263, 164}, {266, 170}, {269, 173}, {259, 173}, {253, 166}, {248, 159}, {250, 168}, {251, 173}, {253, 175}, {247, 176}, {241, 173}, {236, 168}, {237, 173}, {236, 176}, {235, 178}, {221, 165}, {209, 145}, {199, 117}, {196, 128}, {197, 145}, {206, 187}, {194, 183}, {184, 172}, {180, 162}, {180, 174}, {184, 187}, {190, 198}, {177, 194}, {168, 184}, {165, 173}, {179, 152}, {188, 132}, {190, 112}, {192, 93}, {191, 73}, {190, 58}, {171, 49}, {158, 32}, {152, 13}, {152, 27}, {156, 37}, {158, 49}, {150, 42}, {142, 31}, {137, 16}, {134, 16}, {132, 17}, {130, 17}, {131, 27}, {134, 43}, {132, 61}, {129, 47}, {124, 30}, {119, 12}, {118, 12}, {116, 13}, {115, 14}, {117, 26}, {115, 42}, {111, 55}, {110, 43}, {107, 29}, {105, 13}, {104, 14}, {102, 16}, {101, 17}, {94, 41}, {74, 64}, {55, 77}, {48, 84}, {42, 89}, {36.244f, 94.196f}, {27.244f, 77.696f}, {15.244f, 80.696f}, {15.244f, 95.696f}, {15.244f, 109.196f}, {24.244f, 121.196f}, {36.244f, 125.696f}, {42.244f, 128.696f}, {51.244f, 130.196f}, {56.512f, 126.608f}, {54, 149}, {60, 169}, {75, 181}, {64, 176}, {58, 167}, {55, 159}, {48, 167}, {49, 184}, {55, 197}, {34, 183}, {20, 171}, {9, 149}, {-2, 136}, {-2, 117}, {3, 97}, {-11, 125}, {-14, 150}, {-11, 178}, {-21, 167}, {-28, 153}, {-27, 134}, {-34, 150}, {-39, 167}, {-37, 181}, {-48, 158}, {-41, 133}, {-27, 108}, {-16, 85}, {-3, 64}, {3, 38}});
        auto boundary = static_cast<Shape*>(hair->duplicate());
        boundary->fill(255, 255, 255);
        layer->clip(boundary);
        auto tint = LinearGradient::gen();
        tint->linear(-20, 5, 235, 90);
        Fill::ColorStop colors[] = {
            {0, 237, 220, 174, 90}, {.35f, 218, 185, 125, 125}, {.7f, 185, 142, 78, 165}, {1, 177, 132, 73, 155}};
        // Lift all hair pigment halfway toward white.
        for (auto& color : colors) {
            color.r = uint8_t((int(color.r) + 255) / 2);
            color.g = uint8_t((int(color.g) + 255) / 2);
            color.b = uint8_t((int(color.b) + 255) / 2);
        }
        tint->colorStops(colors, 4);
        hair->fill(tint);
        hair->opacity(0);
        layer->add(hair);
        strokes.push_back({hair, duration, 1.0f, -1, true});

        auto bloom = [&](float x, float y, float radius, bool lift, uint8_t alpha) {
            auto patch = Shape::gen();
            patch->appendCircle(x, y, radius, radius);
            auto wash = RadialGradient::gen();
            wash->radial(x, y, radius, x, y, 0);
            const uint8_t r = lift ? 252 : 209, g = lift ? 250 : 185, b = lift ? 246 : 158;
            const Fill::ColorStop stops[] = {{0, r, g, b, alpha}, {.4f, r, g, b, uint8_t(alpha * .7f)}, {1, r, g, b, 0}};
            wash->colorStops(stops, 3);
            patch->fill(wash);
            patch->opacity(0);
            layer->add(patch);
            strokes.push_back({patch, duration, 1.1f, -1, true});
        };
        bloom(35, -12, 87, true, 240);
        bloom(-9, 97, 55, true, 195);
        bloom(80, -48, 38, true, 200);
        // Transparent brush passes overlap visibly, following each hair lock.
        // Uneven ribbon edges replace the circular white marks at the tips.
        mt19937 pigmentRandom{719};
        uniform_real_distribution<float> unit(0, 1);
        int passIndex = 0;
        auto glaze = [&](Point a, Point b, Point c, Point d, float width, uint8_t alpha, bool lift = false) {
            constexpr int steps = 18;
            array<Point, steps + 1> left, right;
            for (int i = 0; i <= steps; ++i) {
                const float t = float(i) / steps, u = 1 - t;
                const Point p = {u * u * u * a.x + 3 * u * u * t * b.x + 3 * u * t * t * c.x + t * t * t * d.x,
                                 u * u * u * a.y + 3 * u * u * t * b.y + 3 * u * t * t * c.y + t * t * t * d.y};
                const Point tangent = {3 * u * u * (b.x - a.x) + 6 * u * t * (c.x - b.x) + 3 * t * t * (d.x - c.x),
                                       3 * u * u * (b.y - a.y) + 6 * u * t * (c.y - b.y) + 3 * t * t * (d.y - c.y)};
                const float length = max(1.0f, hypotf(tangent.x, tangent.y));
                const float taper = min(1.0f, min(.25f + t * 5, .12f + (1 - t) * 5));
                const float l = width * .5f * taper * (.8f + unit(pigmentRandom) * .3f);
                const float r = width * .5f * taper * (.8f + unit(pigmentRandom) * .3f);
                left[i] = {p.x - tangent.y / length * l, p.y + tangent.x / length * l};
                right[i] = {p.x + tangent.y / length * r, p.y - tangent.x / length * r};
            }
            auto patch = Shape::gen();
            patch->moveTo(left[0].x, left[0].y);
            for (int i = 1; i <= steps; ++i)
                patch->lineTo(left[i].x, left[i].y);
            for (int i = steps; i >= 0; --i)
                patch->lineTo(right[i].x, right[i].y);
            patch->close();
            auto pigment = LinearGradient::gen();
            pigment->linear(a.x, a.y, d.x, d.y);
            const uint8_t red = lift ? 252 : 192, green = lift ? 250 : 151, blue = lift ? 246 : 88;
            const Fill::ColorStop stops[] = {
                {0, red, green, blue, 0}, {.18f, red, green, blue, alpha}, {.64f, red, green, blue, uint8_t(alpha * .85f)}, {.88f, red, green, blue, uint8_t(alpha * .55f)}, {1, red, green, blue, 0}};
            pigment->colorStops(stops, 5);
            patch->fill(pigment);
            patch->opacity(0);
            layer->add(patch);
            strokes.push_back({patch, duration + .7f + passIndex++ * .12f, .8f, -1, true});
        };
        glaze({100, -43}, {143, -20}, {158, 13}, {199, 29}, 34, 60);
        glaze({121, -32}, {149, 0}, {177, 27}, {232, 43}, 28, 55);
        glaze({163, 13}, {196, 18}, {264, 28}, {301, 72}, 27, 52);
        glaze({202, 52}, {224, 68}, {246, 116}, {264, 157}, 43, 65);
        glaze({213, 62}, {240, 99}, {236, 137}, {265, 167}, 32, 55);
        glaze({196, 85}, {193, 129}, {197, 155}, {210, 180}, 20, 50);
        glaze({49, 9}, {31, 39}, {10, 77}, {22, 119}, 27, 55);
        glaze({21, 78}, {14, 119}, {23, 151}, {49, 181}, 22, 45);
        glaze({72, -20}, {53, 10}, {40, 54}, {23, 78}, 22, 38);
        // Sparse dry-brush gaps run with the strands, rather than dotting edges.
        glaze({235, 98}, {246, 125}, {257, 150}, {280, 170}, 8, 105, true);
        glaze({191, 137}, {196, 158}, {202, 176}, {209, 190}, 5, 100, true);
        glaze({24, 132}, {29, 154}, {40, 177}, {55, 197}, 6, 100, true);
        // Additional overlapping passes on the upper sweep and lower right locks.
        glaze({132, -38}, {153, -19}, {170, 4}, {206, 16}, 26, 58);
        glaze({177, -2}, {213, 7}, {267, -2}, {316, 8}, 16, 52);
        glaze({187, 22}, {229, 29}, {272, 51}, {309, 91}, 24, 58);
        glaze({205, 67}, {215, 98}, {225, 133}, {251, 166}, 28, 62);
        glaze({237, 81}, {261, 105}, {268, 137}, {291, 153}, 20, 56);
        glaze({191, 116}, {195, 142}, {199, 168}, {207, 182}, 16, 48);
        glaze({174, 160}, {178, 172}, {182, 183}, {189, 195}, 12, 43);
        // Finish the lifted tip, hair around the ear, and the lower strands.
        glaze({251, 2}, {281, -2}, {311, 4}, {334, 16}, 10, 58);
        glaze({275, 48}, {295, 61}, {314, 86}, {323, 112}, 14, 52);
        glaze({39, 43}, {22, 58}, {12, 76}, {12, 100}, 19, 55);
        glaze({11, 92}, {9, 110}, {17, 129}, {29, 148}, 17, 58);
        glaze({33, 125}, {39, 147}, {52, 168}, {72, 180}, 15, 50);
        glaze({-18, 118}, {-22, 139}, {-17, 161}, {-11, 178}, 13, 45);
        glaze({24, 151}, {32, 170}, {43, 187}, {55, 197}, 15, 48);
        glaze({230, 130}, {245, 149}, {262, 163}, {280, 169}, 19, 57);
        glaze({268, 122}, {273, 141}, {284, 150}, {298, 158}, 12, 50);
        // Fill the pale ear-side patch, fringe roots, and uppermost tip.
        glaze({8, 54}, {-7, 74}, {-14, 99}, {-10, 126}, 25, 66);
        glaze({-9, 91}, {-19, 109}, {-25, 135}, {-30, 157}, 18, 52);
        glaze({79, -17}, {100, -11}, {121, -1}, {145, 16}, 29, 62);
        glaze({111, -13}, {133, -4}, {149, 13}, {166, 28}, 23, 55);
        glaze({290, 0}, {311, 1}, {329, 10}, {343, 21}, 12, 67);
        // Curved crown washes leave a light ridge between the two sides.
        glaze({110, -65}, {139, -57}, {153, -26}, {188, 7}, 39, 84);
        glaze({60, -45}, {35, -18}, {17, 12}, {8, 49}, 25, 57);

        // A continuous shadow unifies the entire face-side hair mass.
        auto sideShadow = Shape::gen();
        sideShadow->appendRect(-50, -80, 410, 290);
        auto shade = LinearGradient::gen();
        shade->linear(160, 0, 215, 90);
        const Fill::ColorStop shadowColors[] = {
            {0, 155, 115, 66, 0}, {.35f, 155, 115, 66, 20}, {.7f, 155, 115, 66, 90}, {1, 155, 115, 66, 125}};
        shade->colorStops(shadowColors, 4);
        sideShadow->fill(shade);
        sideShadow->opacity(0);
        layer->add(sideShadow);
        strokes.push_back({sideShadow, duration + .7f + passIndex++ * .12f, .8f, -1, true});
        glaze({185, 46}, {204, 83}, {211, 138}, {235, 176}, 34, 72);
        glaze({220, 49}, {254, 78}, {261, 125}, {289, 159}, 30, 65);
        // Keep the upper-left crown light and taper the lower lock into strands.
        bloom(45, -43, 62, true, 240);
        strokes.back().start = duration + .7f + passIndex++ * .12f;
        glaze({243, 148}, {252, 157}, {261, 170}, {270, 178}, 5, 175, true);
        glaze({233, 151}, {239, 161}, {246, 173}, {253, 182}, 4, 155, true);
        glaze({133, -48}, {150, -33}, {161, -9}, {197, 7}, 25, 55);
        duration += 1.5f + passIndex * .12f;
    }

    void skinColors(Scene* layer)
    {
        // Follow the fringe, cheek and jaw, including the mouth in the wash.
        // Leave the eyes clear to preserve the iris colors and reflections.
        auto face = skinContour({{44, 108}, {41, 99}, {44, 91}, {55, 77}, {74, 64}, {94, 41}, {101, 17}, {102, 16}, {104, 14}, {105, 13}, {107, 29}, {110, 43}, {111, 55}, {115, 42}, {117, 26}, {115, 14}, {116, 13}, {118, 12}, {119, 12}, {124, 30}, {129, 47}, {132, 61}, {134, 43}, {131, 27}, {130, 17}, {139, 30}, {145, 42}, {150, 48}, {148, 35}, {149, 23}, {152, 13}, {158, 32}, {171, 49}, {190, 58}, {191, 73}, {192, 93}, {190, 112}, {188, 132}, {179, 152}, {164, 166}, {158, 173}, {151, 178}, {142, 177}, {124, 175}, {101, 163}, {82, 149}, {67, 138}, {52, 125}, {44, 108}});
        face->appendCircle(95.5f, 88, 11, 12);
        face->appendCircle(162, 72, 9, 11);
        face->fillRule(FillRule::EvenOdd);
        skinWash(layer, face, {70, 30}, {155, 178});

        auto cheeks = Shape::gen();
        cheeks->appendCircle(77, 117, 23, 23);
        auto blush = RadialGradient::gen();
        blush->radial(77, 117, 23, 77, 117, 0);
        const Fill::ColorStop blushColors[] = {{0, 227, 150, 137, 35}, {1, 227, 150, 137, 0}};
        blush->colorStops(blushColors, 2);
        cheeks->fill(blush);
        cheeks->clip(static_cast<Shape*>(face->duplicate()));
        cheeks->opacity(0);
        layer->add(cheeks);
        strokes.push_back({cheeks, duration - .55f, .5f, -1, true});

        // Preserve a broad paper-white highlight across the near cheek.
        auto cheekLight = Shape::gen();
        cheekLight->appendCircle(106, 102, 71.5f, 71.5f);
        auto light = RadialGradient::gen();
        light->radial(106, 102, 71.5f, 102, 101, 0);
        const Fill::ColorStop lightColors[] = {
            {0, 255, 254, 251, 250}, {.42f, 255, 254, 251, 235}, {.75f, 255, 254, 251, 100}, {1, 255, 254, 251, 0}};
        light->colorStops(lightColors, 4);
        cheekLight->fill(light);
        cheekLight->clip(static_cast<Shape*>(face->duplicate()));
        cheekLight->opacity(0);
        layer->add(cheekLight);
        strokes.push_back({cheekLight, duration - .55f, .5f, -1, true});

        auto rightCheek = Shape::gen();
        rightCheek->appendCircle(185, 98, 19, 19);
        auto pink = RadialGradient::gen();
        pink->radial(185, 98, 19, 185, 98, 0);
        const Fill::ColorStop pinkColors[] = {
            {0, 232, 145, 143, 65}, {.4f, 232, 145, 143, 42}, {1, 232, 145, 143, 0}};
        pink->colorStops(pinkColors, 3);
        rightCheek->fill(pink);
        rightCheek->clip(static_cast<Shape*>(face->duplicate()));
        rightCheek->opacity(0);
        layer->add(rightCheek);
        strokes.push_back({rightCheek, duration - .45f, .45f, -1, true});

        auto ear = skinContour({{36.244f, 94.196f}, {27.244f, 77.696f}, {15.244f, 80.696f}, {15.244f, 95.696f}, {15.244f, 109.196f}, {24.244f, 121.196f}, {36.244f, 125.696f}, {42.244f, 128.696f}, {51.244f, 130.196f}, {56.512f, 126.608f}, {47, 116}, {40, 104}, {36.244f, 94.196f}});
        skinWash(layer, ear, {18, 92}, {53, 128}, false, 80);

        // Reach the jaw and the ear-side edge instead of stopping midway
        // across the exposed neck.
        auto neck = skinContour({{56.512f, 126.608f}, {64, 135}, {72, 142}, {82, 149}, {101, 163}, {124, 175}, {142, 177}, {136, 177}, {130, 176}, {124, 175}, {115, 190}, {105, 209}, {96, 222}, {71, 208}, {54, 185}, {54, 165}, {50, 151}, {51, 138}, {56.512f, 126.608f}});
        skinWash(layer, neck, {88, 168}, {94, 221}, false, 105);

        auto rearLeg = skinContour({{-259.5f, 743.875f}, {-237, 756}, {-212, 761}, {-186, 749}, {-184, 760}, {-181, 771}, {-177, 778}, {-192, 808}, {-211, 835}, {-226, 863}, {-237, 885}, {-244, 904}, {-253, 918}, {-276, 911}, {-304, 895}, {-325, 884}, {-313, 865}, {-291, 847}, {-279, 830}, {-265, 807}, {-267, 774}, {-259.5f, 743.875f}});
        skinWash(layer, rearLeg, {-218, 753}, {-278, 907}, true, 90);
        auto frontLeg = skinContour({{-78.3792f, 787.4906f}, {-42, 775}, {-5, 754}, {25.5568f, 739.6197f}, {32, 771}, {38, 797}, {40, 829}, {20, 854}, {-5, 870}, {-34, 875}, {-44, 846}, {-61, 812}, {-78.3792f, 787.4906f}});
        skinWash(layer, frontLeg, {-15, 755}, {6, 862}, true, 100);
    }

    bool content(Canvas* canvas, const App::Size& size) override
    {
        auto paper = Shape::gen();
        paper->appendRect(0, 0, size.w, size.h);
        paper->fill(252, 250, 246);
        canvas->add(paper);

        drawing = Scene::gen();
        drawing->add(SceneEffect::GaussianBlur, DrawingBlur, 0, 0, 70);
        // Fit the full reference composition, not the cropped face study.
        constexpr float referenceWidth = 1023, referenceHeight = 1250;
        const float scale = min(size.w / referenceWidth, size.h / referenceHeight);
        const float left = (size.w - referenceWidth * scale) * .5f;
        const float top = (size.h - referenceHeight * scale) * .5f;
        fitScale = scale;
        viewOffset = {left + 659 * scale, top + 287 * scale};
        cursor = {size.w * .5f, size.h * .5f};
        transformView();
        canvas->add(drawing);

        auto skinColor = Scene::gen();
        drawing->add(skinColor);
        auto hairColor = Scene::gen();
        drawing->add(hairColor);
        auto shirtColor = Scene::gen();
        drawing->add(shirtColor);

        // The near cheek is broad; the chin is rounded and shifted to the right.
        line({{44, 108}, {52, 125}, {67, 138}, {82, 149}, {101, 163}, {124, 175}, {142, 177}, {151, 178}, {158, 173}, {164, 166}, {179, 152}, {188, 132}, {190, 112}, {192, 93}, {191, 73}, {190, 58}}, .85f);
        line({{36.244f, 94.196f}, {27.244f, 77.696f}, {15.244f, 80.696f}, {15.244f, 95.696f}, {15.244f, 109.196f}, {24.244f, 121.196f}, {36.244f, 125.696f}, {42.244f, 128.696f}, {51.244f, 130.196f}, {56.512f, 126.608f}}, .6f);
        line({{28.744f, 94.196f}, {19.744f, 86.696f}, {19.744f, 98.696f}, {28.744f, 106.196f}}, .5f);
        // Small eyes with heavier upper lids and open, understated lower edges.
        fadedLine({{68.080f, 74.608f}, {73.724f, 69.750f}, {79.356f, 64.894f}, {85.347f, 61.612f}, {96.156f, 60.214f}, {107.151f, 59.798f}, {116.620f, 60.159f}}, 2.55f);
        auto rightBrow = fadedLine({{150.000f, 56.527f}, {157.000f, 48.527f}, {164.000f, 42.527f}, {170.000f, 42.527f}, {172.000f, 42.527f}, {174.000f, 43.027f}, {176.000f, 44.527f}}, 2.4f);
        // Hide the eyebrow tail behind the face-side edge of the fringe.
        auto fringeMask = Shape::gen();
        fringeMask->moveTo(152, 13);
        fringeMask->cubicTo(158, 32, 171, 49, 190, 58);
        fringeMask->lineTo(230, 0);
        fringeMask->lineTo(152, 0);
        fringeMask->close();
        fringeMask->fill(255, 255, 255);
        rightBrow->mask(fringeMask, MaskMethod::InvAlpha);
        // The reference suggests the nose with a broken bridge and tiny tip marks.
        line({{146, 79}, {145.5f, 85}, {147, 92}, {149, 97}}, .45f);
        auto nostril = line({{143, 109}, {144, 108}, {145.5f, 108}, {146, 108.5f}}, .55f);
        nostril->strokeFill(77, 70, 61, 220);
        line({{153, 103}, {156, 106}, {154, 108}, {151, 108}}, .45f);

        // A shallow upper arc and rounded lower arc form the half-moon smile.
        line({{113.800f, 131.400f}, {130.600f, 133.200f}, {149.800f, 129.600f}, {164.200f, 126.000f}}, .6f);
        line({{164.200f, 126.000f}, {163.000f, 138.000f}, {152.200f, 147.600f}, {140.200f, 148.800f}, {128.200f, 150.000f}, {117.400f, 142.800f}, {113.800f, 131.400f}}, .6f);

        // The tongue rises softly on the far side of the open smile.
        line({{131.800f, 147.600f}, {137.800f, 139.200f}, {148.600f, 136.800f}, {155.800f, 141.600f}}, .45f);
        // Short cast shadow directly beneath the lower lip.
        line({{137.200f, 156.480f}, {139.720f, 158.160f}, {143.080f, 158.160f}, {145.600f, 156.480f}}, .8f);

        // Complete both eyes before drawing any hair.
        iris({95.5f, 88.5f}, 9);
        fadedLine({{79.4f, 89}, {83, 77}, {98.6f, 70}, {110.6f, 80}}, 2.0f);
        line({{91, 78}, {86, 81}, {85, 92}, {90, 96}, {94, 99}, {101, 98}, {104, 93}, {107, 87}, {103, 81}, {99, 79}}, .7f);
        pupil({95.5f, 88.5f}, 6.4f);
        fadedLine({{88, 93.8f}, {91.5f, 100}, {100.5f, 100}, {104, 93.7f}}, 1.3f);
        iris({161.2512f, 72.5902f}, 8.5f);
        // Rise toward the right, then turn down in a shorter outer tail.
        fadedLine({{151.9f, 77}, {152.5f, 69}, {160.5f, 59.5f}, {168.5f, 59.5f}, {172, 59.5f}, {175.2f, 62.5f}, {177.1f, 66}}, 2.0f);
        line({{154, 77}, {156, 81}, {163, 83}, {167, 79}, {171, 75}, {170, 67}, {165, 64}}, .75f);
        pupil({161.2512f, 72.5902f}, 6.4f);
        fadedLine({{154.1f, 77.6f}, {157.4f, 83.3f}, {165.6f, 83.3f}, {168.9f, 77.5f}}, 1.3f);

        // Reference-space coordinates retain the tilted head and offset chin.
        // The fringe breaks into short, irregular locks rather than a smooth cap.
        line({{3, 38}, {10, 1}, {22, -35}, {52, -55}, {64, -63}, {76, -68}, {87, -67}, {95, -67}, {100, -64.5f}, {107, -64.5f}, {114, -64.5f}, {116, -66}, {123, -65.75f}, {139, -64}, {153, -54}, {165, -40}, {177, -26}, {182, -10}, {199, -7}}, .65f);
        line({{67, 50}, {61, 72}, {45, 94}, {28, 103}, {34, 97}, {41, 93}, {48, 87}}, .75f);
        line({{101, 17}, {94, 41}, {74, 64}, {55, 77}}, .65f);
        line({{105, 13}, {107, 29}, {110, 43}, {111, 55}, {115, 42}, {117, 26}, {115, 14}}, .6f);
        line({{119, 12}, {124, 30}, {129, 47}, {132, 61}, {134, 43}, {131, 27}, {130, 17}}, .65f);
        line({{137, 16}, {142, 31}, {150, 42}, {158, 49}, {156, 37}, {152, 27}, {151, 19}}, .6f);
        line({{152, 13}, {158, 32}, {171, 49}, {190, 58}, {202, 64}, {215, 69}, {225, 72}}, .75f);
        line({{167, 12}, {181, 27}, {199, 37}, {222, 39}}, .55f);
        line({{177, 6}, {194, 18}, {207, 22}, {225, 24}}, .5f);

        line({{27, 105}, {22, 123}, {25, 143}, {33, 158}, {30, 143}, {33, 132}, {36, 129}}, .65f);
        line({{40, 132}, {42, 147}, {48, 161}, {55, 169}, {47, 150}, {49, 139}, {49, 136}}, .55f);
        line({{55, 143}, {57, 158}, {63, 174}, {75, 181}}, .5f);
        line({{188, 133}, {196, 143}, {204, 150}, {216, 153}, {209, 140}, {204, 123}, {205, 110}}, .6f);

        // Wind lifts the upper locks; the heavier bob falls behind the cheek.
        line({{199, -7}, {226, -1}, {264, -10}, {298, -3}, {316, 0}, {326, 8}, {334, 16}}, .65f);
        line({{326, 10}, {299, -7}, {260, 8}, {222, 17}, {252, 29}, {286, 43}, {305, 67}, {315, 80}, {320, 97}, {323, 113}, {303, 87}, {281, 72}, {253, 61}}, .75f);
        line({{253, 61}, {273, 83}, {282, 104}, {276, 123}, {276, 140}, {287, 150}, {298, 158}, {276, 159}, {257, 141}, {246, 124}}, .7f);
        line({{246, 124}, {256, 147}, {269, 161}, {281, 169}}, .7f);
        line({{199, 117}, {204, 137}, {215, 159}, {235, 178}}, .7f);
        line({{189, 132}, {194, 154}, {196, 174}, {206, 187}, {194, 183}, {184, 172}, {180, 162}}, .6f);
        line({{176, 155}, {180, 174}, {184, 187}, {190, 198}, {177, 194}, {168, 184}, {165, 173}}, .55f);

        // A continuous outer mass falls from the crown behind the left ear.
        line({{3, 38}, {-3, 64}, {-17, 88}, {-19, 111}, {-21, 128}, {-19, 145}, {-16, 160}}, .65f);
        line({{-16, 160}, {-15, 166}, {-13, 172}, {-11, 178}}, .3f);
        line({{-10, 78}, {-25, 105}, {-41, 132}, {-42, 152}, {-43, 160}, {-42, 167}, {-40, 173}}, .45f);
        line({{-40, 173}, {-39, 176}, {-38, 179}, {-37, 181}}, .22f);
        line({{3, 97}, {-2, 117}, {2, 136}, {9, 149}}, .4f);
        line({{9, 149}, {12, 155}, {15, 161}, {19, 165}}, .22f);
        line({{14, 133}, {15, 150}, {21, 166}, {30, 177}}, .5f);
        line({{30, 177}, {34, 182}, {39, 187}, {43, 190}}, .25f);
        line({{29, 155}, {34, 171}, {44, 187}, {55, 197}}, .45f);

        // Sparse directional lines describe the sweep without dense hatching.
        line({{136, -39}, {149, -20}, {171, 3}, {195, 14}}, .45f);
        line({{205, 4}, {234, 5}, {267, -2}, {290, -1}}, .4f);
        line({{225, 35}, {262, 48}, {291, 66}, {309, 90}}, .45f);
        line({{217, 69}, {237, 89}, {252, 115}, {260, 135}}, .45f);
        line({{218, 101}, {227, 125}, {241, 148}, {258, 160}}, .4f);
        line({{202, 131}, {209, 145}, {222, 163}, {234, 171}}, .4f);

        hairWash(hairColor);

        // The neck leans toward the shoulder in the full reference composition.
        line({{124, 175}, {115, 190}, {105, 209}, {96, 222}}, .7f);
        line({{54, 165}, {54, 185}, {71, 208}, {96, 222}}, .65f);

        // The loose shirt follows the forward lean, with both sleeves swept back.
        line({{-16, 160}, {-27, 173}, {-37, 188}, {-52, 201}, {-76, 222}, {-97, 235}, {-109, 254}}, .7f);
        // The collar wraps the neck, then turns into a narrow folded point.
        line({{47, 177}, {59, 196}, {79, 213}, {96, 222}, {101, 226}, {107, 230}, {110, 234}}, .65f);
        line({{110, 234}, {109, 241}, {107, 246}, {107, 252}, {108, 260}, {112, 267}, {116, 273}}, .65f);
        line({{47, 187}, {59, 205}, {77, 216}, {91, 231}, {97, 238}, {102, 246}, {107, 252}}, .55f);
        line({{116, 273}, {102, 306}, {89, 343}, {85, 391}}, .7f);

        // Far sleeve and its narrow cuff behind the nearer arm.
        line({{-109, 254}, {-121, 288}, {-151, 338}, {-178, 375}, {-184, 383}, {-180, 390}, {-174, 394}, {-172, 406}, {-174, 423}, {-161, 437}}, .65f);
        line({{-111, 270}, {-112, 286}, {-117, 304}, {-116, 317}}, .45f);
        line({{-118, 282}, {-141, 323}, {-172, 352}, {-190, 388}, {-201, 410}, {-209, 426}, {-213, 440}}, .65f);
        line({{-213, 440}, {-211, 446}, {-201, 452}, {-196, 454}, {-180, 445}, {-170, 438}, {-161, 437}}, .65f);
        line({{-169, 390}, {-166, 399}, {-168, 410}, {-166, 418}, {-160, 423}, {-150, 426}, {-142, 431}}, .5f);
        line({{-209, 432}, {-205, 438}, {-197, 444}, {-188, 448}}, .4f);

        // Near sleeve overlaps the far arm and widens around the bent elbow.
        line({{15, 314}, {-7, 327}, {-34, 343}, {-53, 356}, {-60, 364}, {-70, 374}, {-68, 380}}, .6f);
        line({{-23, 318}, {-35, 329}, {-50, 341}, {-53, 356}}, .5f);
        line({{85, 391}, {64, 412}, {20, 450}, {-16, 478}, {-32, 490}, {-39, 497}, {-54, 503}, {-94, 517}, {-143, 549}, {-176, 565}, {-188, 568}, {-197, 565}, {-205, 559}}, .7f);
        line({{-68, 380}, {-91, 386}, {-107, 409}, {-126, 434}, {-146, 459}, {-188, 499}, {-215, 535}}, .7f);
        line({{-215, 535}, {-218, 545}, {-213, 559}, {-205, 567}, {-196, 569}, {-185, 565}, {-176, 562}}, .65f);
        line({{-204, 523}, {-207, 536}, {-201, 549}, {-193, 556}}, .45f);

        // A few long creases describe the fabric without filling it with detail.
        line({{-60, 365}, {-38, 352}, {-8, 344}, {20, 341}}, .5f);
        line({{-68, 380}, {-50, 369}, {-31, 362}, {-16, 356}}, .45f);
        // The back of the shirt drops behind the forearm to the front hem's
        // height; the intervening hem is concealed by the crossing sleeve.
        line({{-161, 437}, {-177, 465}, {-196, 490}, {-214, 513}, {-219, 521}, {-222, 529}, {-220, 534}, {-219, 536}, {-217, 536}, {-215, 535}}, .6f);

        // The shorts sit below the draped shirt and crossed hands.
        // Exposed shirt hem joins the sleeve silhouette at both ends.
        line({{-22.649875f, 483.076000f}, {-22.7f, 501}, {-22.7f, 519}, {-23, 527}, {-23.3f, 533}, {-33, 537}, {-40, 539}, {-66, 548}, {-97, 544}, {-117.625f, 533.25f}}, .6f);
        shirtWash(shirtColor);
        // The shorts emerge directly from the shirt's side hem.
        line({{-40, 539}, {-39, 546}, {-34, 552}, {-29, 558}, {-16, 598}, {3, 653}, {25.00000f, 698.00000f}, {31.72000f, 711.44000f}, {37.73440f, 719.94080f}, {42.45050f, 726.46592f}, {44.09067f, 728.73524f}, {41.64171f, 731.67769f}, {39.13408f, 732.92339f}}, .7f);
        line({{-257, 603}, {-262, 635}, {-281, 671}, {-296, 699}, {-298, 707}, {-299, 714}, {-300, 721}}, .65f);

        // The nearer leg overlaps the far leg at the soft crotch fold.
        line({{-224, 600}, {-211, 628}, {-193, 654}, {-192, 682}, {-193, 710}, {-189, 748}, {-177, 778}}, .6f);
        line({{39.13408f, 732.92339f}, {-3.71557f, 754.20962f}, {-74.61000f, 787.94500f}, {-130.00000f, 808.00000f}, {-148, 802}, {-168, 789}, {-177, 778}}, .7f);
        line({{-300, 721}, {-273, 739}, {-245, 753}, {-222, 754}, {-210, 754}, {-198, 750}, {-188, 746}}, .65f);

        // Raised fold lines give the turned hems a deeper fabric band.
        line({{28.532f, 704.75f}, {-19, 730}, {-84, 759}, {-134, 766}, {-152, 762}, {-166, 757}, {-185.568f, 750.0f}}, .45f);
        line({{-288.988f, 685.8f}, {-274.6f, 698.4f}, {-259.2f, 707.4f}, {-246.8f, 711.2f}}, .45f);
        line({{-222, 715.6f}, {-211.4f, 712}, {-201.4f, 709.6f}, {-191.590f, 707.6f}}, .45f);
        line({{-244, 613}, {-238, 632}, {-230, 646}, {-225, 661}}, .4f);
        line({{-80.828125f, 543.53125f}, {-77, 560}, {-74, 577}, {-74, 595}}, .45f);

        // The reference leaves the lower legs unfinished, fading into the paper.
        auto leg = [&](initializer_list<Point> points) {
            auto stroke = line(points, .65f);
            auto fade = LinearGradient::gen();
            const auto first = *points.begin(), last = *(points.end() - 1);
            fade->linear(first.x, first.y, last.x, last.y);
            const Fill::ColorStop stops[] = {{0, 116, 105, 92, 200}, {.65f, 116, 105, 92, 150}, {1, 116, 105, 92, 0}};
            fade->colorStops(stops, 3);
            stroke->strokeFill(fade);
        };
        leg({{-259.5f, 743.875f}, {-267, 774}, {-265, 807}, {-279, 830}, {-291, 847}, {-313, 865}, {-325, 884}});
        leg({{-177, 778}, {-192, 808}, {-211, 835}, {-226, 863}, {-237, 885}, {-244, 904}, {-253, 918}});
        leg({{25.5568f, 739.6197f}, {32, 771}, {38, 797}, {40, 829}});
        leg({{-78.3792f, 787.4906f}, {-61, 812}, {-44, 846}, {-34, 875}});

        // A long, slim wrist leads into the far palm rather than a short cuff-to-hand jump.
        line({{-213, 440}, {-223, 462}, {-235, 480}, {-248, 498}, {-254, 505}, {-262, 511}, {-269, 518}}, .6f);
        line({{-196, 454}, {-207, 480}, {-221, 507}, {-235, 523}, {-239, 529}, {-241, 535}, {-244, 540}}, .6f);
        // Thumb and two extended fingers are separated at the knuckles.
        line({{-269, 518}, {-272, 521}, {-274, 526}, {-270, 527}, {-266, 528}, {-259, 521}, {-254, 518}}, .5f);
        line({{-254, 518}, {-256, 526}, {-261, 532}, {-263, 538}, {-264, 541}, {-261, 544}, {-258, 542}}, .5f);
        line({{-246, 516}, {-248, 525}, {-252, 534}, {-254, 540}}, .45f);
        line({{-258, 522}, {-261, 527}, {-262, 530}, {-263, 532}}, .3f);

        // The near thumb lies over those fingertips, closing the grip.
        line({{-215, 535}, {-225, 541}, {-236, 548}, {-247, 546}, {-253, 545}, {-257, 541}, {-261, 539}}, .6f);
        line({{-236, 544}, {-240, 539}, {-240, 532}, {-244, 530}, {-247, 528}, {-250, 531}, {-248, 535}, {-247, 540}, {-244, 544}, {-241, 547}}, .5f);
        line({{-205, 567}, {-217, 576}, {-232, 580}, {-246, 580}, {-257, 581}, {-267, 585}, {-275, 585}, {-279, 585}, {-280, 582}, {-277, 580}}, .6f);
        // Bent index finger, followed by three shorter, overlapping fingertips.
        line({{-261, 539}, {-268, 540}, {-273, 548}, {-275, 554}, {-277, 560}, {-278, 565}, {-275, 566}, {-272, 567}, {-269, 562}, {-266, 557}, {-264, 553}, {-260, 550}, {-256, 549}}, .55f);
        line({{-275, 566}, {-279, 570}, {-279, 573}, {-275, 573}, {-267, 572}, {-257, 566}, {-251, 562}}, .45f);
        line({{-275, 573}, {-280, 577}, {-279, 580}, {-274, 579}, {-266, 577}, {-257, 572}, {-251, 568}}, .45f);
        line({{-277, 580}, {-268, 578}, {-258, 575}, {-252, 572}}, .4f);
        line({{-257, 552}, {-253, 555}, {-249, 557}, {-245, 557}}, .35f);
        line({{-231, 553}, {-234, 557}, {-238, 561}, {-243, 562}}, .3f);

        skinColors(skinColor);

        canvas->add(title("ThorVG VFX Demo - Painting", 24, float(size.h) - 20, 134, 124, 111));

        return true;
    }

    void transformView()
    {
        const float scale = fitScale * zoom;
        drawing->transform({scale, 0, viewOffset.x, 0, scale, viewOffset.y, 0, 0, 1});
    }

    bool clickdown(Canvas*, float x, float y, uint8_t) override
    {
        cursor = {float(x), float(y)};
        pressPosition = cursor;
        pressed = true;
        dragging = false;
        return false;
    }

    bool motion(Canvas*, float x, float y) override
    {
        const Point next{float(x), float(y)};
        if (pressed) {
            if (!dragging && hypot(next.x - pressPosition.x, next.y - pressPosition.y) > 4) {
                dragging = true;
                cursor = pressPosition;
            }
            if (dragging) {
                viewOffset.x += next.x - cursor.x;
                viewOffset.y += next.y - cursor.y;
                viewDirty = true;
            }
        }
        cursor = next;
        return false;
    }

    bool clickup(Canvas* canvas, float x, float y, uint8_t) override
    {
        if (!pressed) return false;
        motion(canvas, x, y);
        pressed = dragging = false;
        return false;
    }

    bool wheel(Canvas*, float, float steps) override
    {
        if (steps == 0) return false;
        const float next = clamp(zoom * pow(1.12f, float(clamp(steps, -40.0f, 40.0f))), .65f, 3.5f);
        if (next == zoom) return false;
        // Keep the point under the cursor fixed while zooming.
        const Point anchor{(cursor.x - viewOffset.x) / zoom, (cursor.y - viewOffset.y) / zoom};
        viewOffset = {cursor.x - anchor.x * next, cursor.y - anchor.y * next};
        zoom = next;
        viewDirty = true;
        return false;
    }

    bool update(Canvas* canvas, size_t time) override
    {
        bool changed = viewDirty;
        if (viewDirty) {
            transformView();
            viewDirty = false;
        }
        if (restart) {
            started = time;
            completed = false;
            restart = false;
        }
        const float seconds = float(time - started) * .001f * DrawingSpeed;
        for (auto& stroke : strokes) {
            const float progress = completed ? 1.0f : clamp((seconds - stroke.start) / stroke.duration, 0.0f, 1.0f);
            if (progress == stroke.progress) continue;
            stroke.shape->opacity(stroke.wash ? uint8_t(progress * 255) : (progress > 0 ? 255 : 0));
            if (!stroke.wash) stroke.shape->trimpath(0, progress);
            stroke.progress = progress;
            changed = true;
        }
        if (changed) canvas->update();
        return changed;
    }

    bool keydown(Canvas*, toolkit::Key key) override
    {
        if (key == toolkit::Key::Escape) quit();
        else if (key == toolkit::Key::Space) {
            if (completed) {
                completed = false;
                restart = true;
            } else {
                completed = true;
                restart = false;
            }
        }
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
