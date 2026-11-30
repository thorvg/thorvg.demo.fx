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
    Scene* art = nullptr;
    array<Scene*, 2> eyes{};
    array<Shape*, 2> eyeClips{}, eyelids{};
    mt19937 blinkRandom{std::random_device{}()};
    float nextBlink = 2, blinkStart = -1;
    size_t previous = 0;
    struct Strand
    {
        Shape* shape;
        LinearGradient* tint;
        array<Point, 25> rest, position, previous;
        array<float, 24> lengths;
    };
    // Shared by every strand; these factors depend only on the node index.
    static constexpr auto NodeFactors = [] {
        array<array<float, 2>, 25> values{};
        for (size_t j = 0; j < values.size(); ++j) {
            const float t = float(j) / (values.size() - 1);
            values[j][0] = t;
            values[j][1] = 12 + 65 * (1 - t) * (1 - t);
        }
        return values;
    }();
    vector<Strand> strands;
    Point cursor{800, 420}, viewOffset{};
    float viewScale = 1, accumulator = 0, physicsTime = 0;
    bool windActive = false, cursorKnown = false, windArrowDirty = false;
    Shape* windArrow = nullptr;
    static constexpr float WindStrength = 2800, HeadOffset = 86;
    float windScale = 1;

    Shape* shape(Color color)
    {
        auto p = Shape::gen();
        p->fill(color.r, color.g, color.b);
        art->add(p);
        return p;
    }

    Shape* ellipse(float x, float y, float rx, float ry, Color color)
    {
        auto p = shape(color);
        p->appendCircle(x, y, rx, ry);
        return p;
    }

    Shape* stroke(Color color, float width)
    {
        auto p = shape(color);
        p->fill(0, 0, 0, 0);
        p->strokeFill(color.r, color.g, color.b);
        p->strokeWidth(width);
        p->strokeCap(StrokeCap::Round);
        return p;
    }

    Shape* curve(Point a, Point b, Point c, Point d, Color color, float width)
    {
        auto p = stroke(color, width);
        p->moveTo(a.x, a.y);
        p->cubicTo(b.x, b.y, c.x, c.y, d.x, d.y);
        return p;
    }

    void character()
    {
        constexpr float faceWidth = .88f;
        auto parent = art;
        auto head = Scene::gen();
        head->transform(Matrix{faceWidth, 0, 800 * (1 - faceWidth), 0, 1, 0, 0, 0, 1});
        parent->add(head);
        art = head;
        // Rounded vinyl-doll features, with restrained shading rather than ink outlines.
        const Color skin{223, 153, 102};
        for (float side : {-1.0f, 1.0f}) {
            auto ear = shape(skin);
            ear->moveTo(800 + side * 143, 673);
            ear->cubicTo(800 + side * 218, 649, 800 + side * 216, 694, 800 + side * 200, 727);
            ear->cubicTo(800 + side * 182, 759, 800 + side * 164, 766, 800 + side * 140, 762);
            ear->close();
            curve({800 + side * 180, 683}, {800 + side * 166, 697}, {800 + side * 185, 719}, {800 + side * 168, 735}, {198, 126, 80}, 12);
            curve({800 + side * 187, 684}, {800 + side * 183, 705}, {800 + side * 190, 715}, {800 + side * 177, 733}, {238, 169, 111}, 5);
        }
        auto face = shape(skin);
        face->moveTo(638, 667);
        face->cubicTo(651, 601, 745, 615, 800, 628);
        face->cubicTo(873, 605, 950, 616, 964, 668);
        face->cubicTo(983, 715, 972, 773, 926, 795);
        face->cubicTo(892, 813, 858, 850, 802, 851);
        face->cubicTo(746, 851, 716, 824, 680, 803);
        face->cubicTo(641, 782, 618, 724, 638, 667);
        face->close();
        auto fill = RadialGradient::gen();
        fill->radial(0, 0, 1, 0, 0, 0);
        fill->transform(Matrix{179, 0, 790, 0, 192, 687, 0, 0, 1});
        const Fill::ColorStop stops[] = {{0, 246, 188, 137, 255}, {.55f, 232, 164, 110, 255}, {.83f, 211, 138, 88, 255}, {1, 176, 106, 65, 255}};
        fill->colorStops(stops, 4);
        face->fill(fill);
        for (float side : {-1.0f, 1.0f}) {
            const float x = 800 + side * 61;
            curve({x - 40, 734}, {x - 55, 640}, {x + 44, 628}, {x + 40, 727}, {207, 134, 88}, 9);
            curve({x - 42, 708}, {x - 41, 651}, {x + 27, 643}, {x + 37, 698}, {242, 180, 122}, 6);
            const size_t index = side < 0 ? 0 : 1;
            auto faceLayer = art;
            eyes[index] = Scene::gen();
            faceLayer->add(eyes[index]);
            eyeClips[index] = Shape::gen();
            eyeClips[index]->appendCircle(x, 708, 30, 35);
            eyeClips[index]->fill(255, 255, 255);
            eyes[index]->clip(eyeClips[index]);
            art = eyes[index];
            ellipse(x, 708, 30, 35, {188, 119, 77});
            ellipse(x, 708, 25, 29, {108, 82, 55});
            ellipse(x, 708, 21, 25, {29, 33, 30});
            ellipse(x + 1, 712, 16, 20, {14, 23, 24});
            ellipse(x - 7, 699, 7, 8, {236, 239, 214});
            ellipse(x + 10, 722, 3, 3, {135, 156, 139});
            art = faceLayer;
            auto lid = eyelids[index] = curve({x - 25, 715}, {x - 12, 722}, {x + 12, 722}, {x + 25, 715}, {167, 100, 65}, 2.5f);
            lid->opacity(0);
        }
        curve({719, 785}, {737, 813}, {767, 831}, {801, 831}, {202, 128, 84}, 5);
        curve({801, 831}, {837, 832}, {864, 813}, {885, 785}, {202, 128, 84}, 5);
        auto softShade = [&](float x, float y, float rx, float ry, Color color, uint8_t alpha) {
            auto p = ellipse(x, y, rx, ry, color);
            auto fade = RadialGradient::gen();
            fade->radial(0, 0, 1, 0, 0, 0);
            fade->transform(Matrix{rx, 0, x, 0, ry, y, 0, 0, 1});
            const Fill::ColorStop stops[] = {{0, color.r, color.g, color.b, alpha}, {.4f, color.r, color.g, color.b, uint8_t(alpha * .7f)}, {1, color.r, color.g, color.b, 0}};
            fade->colorStops(stops, 3);
            p->fill(fade);
        };
        for (float side : {-1.0f, 1.0f})
            softShade(800 + side * 105, 759, 36, 23, {221, 91, 83}, 85);
        // A broad tip and two rounded wings give the nose its distinctive three-lobed shape.
        auto faceLayer = art;
        auto noseLayer = Scene::gen();
        noseLayer->transform(Matrix{.9f, 0, 80, 0, .9f, 77.7f, 0, 0, 1});
        faceLayer->add(noseLayer);
        art = noseLayer;
        softShade(800, 797, 86, 27, {125, 72, 45}, 105);
        auto nose = shape(skin);
        nose->moveTo(726, 777);
        nose->cubicTo(728, 754, 768, 739, 798, 742);
        nose->cubicTo(829, 739, 865, 755, 874, 777);
        nose->cubicTo(883, 797, 857, 807, 839, 800);
        nose->cubicTo(823, 815, 779, 816, 760, 800);
        nose->cubicTo(740, 807, 721, 797, 726, 777);
        nose->close();
        auto noseFill = RadialGradient::gen();
        noseFill->radial(0, 0, 1, 0, 0, 0);
        noseFill->transform(Matrix{92, 0, 786, 0, 59, 756, 0, 0, 1});
        const Fill::ColorStop noseStops[] = {{0, 250, 193, 142, 255}, {.48f, 234, 167, 114, 255}, {.8f, 212, 140, 90, 255}, {1, 175, 102, 63, 255}};
        noseFill->colorStops(noseStops, 4);
        nose->fill(noseFill);
        curve({728, 783}, {730, 795}, {745, 800}, {760, 797}, {180, 107, 68}, 2.5f);
        curve({839, 797}, {856, 801}, {871, 794}, {873, 783}, {180, 107, 68}, 2.5f);
        softShade(786, 758, 29, 10, {255, 216, 167}, 72);
        art = faceLayer;
        // Small recessed dimples terminate the smile on both cheeks.
        for (float side : {-1.0f, 1.0f}) {
            const float x = side < 0 ? 719 : 885;
            constexpr float y = 785;
            softShade(x, y, 14, 16, {141, 79, 48}, 104);
            curve({x - side * 5, y - 2}, {x + side * 2, y - 7}, {x + side * 6, y - 2}, {x + side * 4, y + 6}, {181, 108, 68}, 2.5f);
            curve({x + side * 9, y}, {x + side * 10, y + 6}, {x + side * 6, y + 12}, {x + side * 2, y + 14}, {238, 168, 111}, 2);
        }

        art = parent;
        // Individual wispy strands fan upward in loose, intermingled color bands.
        mt19937 random{87};
        uniform_real_distribution<float> unit(0, 1);
        const array<Color, 5> palette{{{35, 140, 159}, {213, 190, 45}, {234, 91, 145}, {34, 153, 180}, {93, 167, 132}}};
        // Opaque coverage across the full root span; only the upper edge fades out.
        const float halfWidth = 161 * faceWidth;
        auto scalp = shape(palette[0]);
        scalp->moveTo(800 - halfWidth, 668);
        scalp->cubicTo(800 - halfWidth / 3, 620, 800 + halfWidth / 3, 620, 800 + halfWidth, 668);
        scalp->lineTo(800 + halfWidth, 575);
        scalp->lineTo(800 - halfWidth, 575);
        scalp->close();
        auto colors = LinearGradient::gen();
        colors->linear(800 - 161 * faceWidth, 0, 800 + 161 * faceWidth, 0);
        const Fill::ColorStop scalpColors[] = {
            {0, 25, 108, 126, 255}, {.16f, 25, 108, 126, 255}, {.28f, 169, 151, 36, 255}, {.37f, 169, 151, 36, 255}, {.49f, 187, 68, 111, 255}, {.58f, 187, 68, 111, 255}, {.70f, 25, 116, 140, 255}, {.86f, 25, 116, 140, 255}, {1, 69, 129, 100, 255}};
        colors->colorStops(scalpColors, 9);
        scalp->fill(colors);
        auto mask = Shape::gen();
        mask->appendRect(800 - halfWidth, 575, halfWidth * 2, 96);
        auto fade = LinearGradient::gen();
        fade->linear(0, 575, 0, 620);
        const Fill::ColorStop opacity[] = {{0, 255, 255, 255, 0}, {.35f, 255, 255, 255, 65}, {1, 255, 255, 255, 255}};
        fade->colorStops(opacity, 3);
        mask->fill(fade);
        scalp->mask(mask, MaskMethod::Alpha);
        for (int i = 0; i < 1100; ++i) {
            const float u = unit(random) * 2 - 1;
            const float length = 325 + unit(random) * 180;
            const float phase = unit(random) * 2 * Pi;
            const float spread = u * (110 + unit(random) * 95);
            const float drift = (unit(random) - .35f) * 130;
            const float rootX = 800 + u * 161 * faceWidth;
            const float rootY = 624 + 36 * u * u + unit(random) * 11;
            const float tint = clamp((u + 1) * .5f + (unit(random) - .5f) * .18f, 0.0f, .999f);
            const auto base = palette[tint < .22f ? 0 : tint < .43f ? 1
                                          : tint < .64f             ? 2
                                          : tint < .91f             ? 3
                                                                    : 4];
            const float shade = .78f + unit(random) * .36f;
            const Color color{uint8_t(min(255.0f, base.r * shade)), uint8_t(min(255.0f, base.g * shade)), uint8_t(min(255.0f, base.b * shade))};
            array<Point, 25> points;
            for (size_t j = 0; j < points.size(); ++j) {
                const float t = float(j) / (points.size() - 1);
                const float frizz = (3 + 10 * t) * sin(phase + t * (15 + i % 11)) + (unit(random) - .5f) * 5 * t;
                points[j] = {rootX + spread * sin(t * Pi * .5f) + drift * t * t + frizz * t,
                             rootY - length * t + 4 * sin(phase + t * 19) * t};
            }
            auto strand = shape(color);
            strand->fill(0, 0, 0, 0);
            auto tintFill = LinearGradient::gen();
            // Strand shading follows the moving roots and tips.
            const Fill::ColorStop hairStops[] = {
                {0, uint8_t(color.r * .65f), uint8_t(color.g * .65f), uint8_t(color.b * .65f), 255},
                {.18f, color.r, color.g, color.b, 235},
                {.55f, color.r, color.g, color.b, 195},
                {1, color.r, color.g, color.b, 65}};
            tintFill->colorStops(hairStops, 4);
            strand->strokeFill(tintFill);
            strand->strokeWidth(.65f + unit(random) * .85f);
            strand->strokeCap(StrokeCap::Round);
            Strand hair{strand, tintFill, points, points, points, {}};
            for (size_t j = 0; j < hair.lengths.size(); ++j)
                hair.lengths[j] = hypot(points[j + 1].x - points[j].x, points[j + 1].y - points[j].y);
            strands.push_back(hair);
            drawStrand(strands.back());
        }
    }

    void drawStrand(Strand& hair)
    {
        const auto& points = hair.position;
        hair.shape->reset();
        hair.shape->moveTo(points[0].x, points[0].y);
        for (size_t j = 0; j + 1 < points.size(); ++j) {
            const auto a = points[j ? j - 1 : j], b = points[j], c = points[j + 1], d = points[min(j + 2, points.size() - 1)];
            hair.shape->cubicTo(b.x + (c.x - a.x) / 6, b.y + (c.y - a.y) / 6,
                                c.x - (d.x - b.x) / 6, c.y - (d.y - b.y) / 6, c.x, c.y);
        }
        hair.tint->linear(points.front().x, points.front().y, points.back().x, points.back().y);
    }

    void simulateHair(float dt)
    {
        constexpr float step = 1.0f / 120;
        accumulator += dt;
        const float dx = 800 - cursor.x, dy = 420 - cursor.y;
        const float distance = hypot(dx, dy);
        const Point wind = windActive && distance > 1 ? Point{dx / distance * WindStrength * windScale, dy / distance * WindStrength * windScale} : Point{0, 0};
        while (accumulator >= step) {
            accumulator -= step;
            physicsTime += step;
            for (size_t i = 0; i < strands.size(); ++i) {
                auto& hair = strands[i];
                for (size_t j = 1; j < hair.position.size(); ++j) {
                    const float t = NodeFactors[j][0];
                    const auto p = hair.position[j], old = hair.previous[j], rest = hair.rest[j];
                    const float stiffness = NodeFactors[j][1];
                    const float flutter = windActive ? sin(physicsTime * 5 + t * 8 + i * .13f) * t * 160 * windScale : 0;
                    const float ax = (rest.x - p.x) * stiffness + wind.x * t + flutter;
                    const float ay = (rest.y - p.y) * stiffness + wind.y * t + 90 * t;
                    hair.previous[j] = p;
                    hair.position[j] = {p.x + (p.x - old.x) * .974f + ax * step * step,
                                        p.y + (p.y - old.y) * .974f + ay * step * step};
                }
                // Fixed roots and length constraints keep the strands elastic but inextensible.
                for (int pass = 0; pass < 4; ++pass) {
                    for (size_t j = 1; j < hair.position.size(); ++j) {
                        auto& a = hair.position[j - 1];
                        auto& b = hair.position[j];
                        const float x = b.x - a.x, y = b.y - a.y;
                        const float length = max(.001f, hypot(x, y));
                        const float correction = (length - hair.lengths[j - 1]) / length;
                        const float weight = j == 1 ? 1.0f : .5f;
                        b.x -= x * correction * weight;
                        b.y -= y * correction * weight;
                        if (j > 1) {
                            a.x += x * correction * .5f;
                            a.y += y * correction * .5f;
                        }
                        // Reject points outside the face bounds before computing ellipse distance.
                        if (b.y <= hair.rest[0].y + 12 || b.x <= 649 || b.x >= 951 || b.y <= 607 || b.y >= 853) continue;
                        const float nx = (b.x - 800) / 151, ny = (b.y - 730) / 123;
                        const float radius = hypot(nx, ny);
                        if (radius < 1 && radius > .001f) {
                            b = {800 + nx / radius * 151, 730 + ny / radius * 123};
                            hair.previous[j] = b;
                        }
                    }
                }
                // Finish from the pinned root so residual solver error cannot stretch the hair.
                for (size_t j = 1; j < hair.position.size(); ++j) {
                    const auto a = hair.position[j - 1];
                    auto& b = hair.position[j];
                    const float dx = b.x - a.x, dy = b.y - a.y;
                    const float scale = hair.lengths[j - 1] / max(.001f, hypot(dx, dy));
                    b = {a.x + dx * scale, a.y + dy * scale};
                }
            }
        }
        for (auto& hair : strands)
            drawStrand(hair);
    }

    bool motion(Canvas*, float x, float y) override
    {
        const Point next{(x - viewOffset.x) / viewScale, (y - viewOffset.y) / viewScale};
        if (!cursorKnown || next.x != cursor.x || next.y != cursor.y) windArrowDirty = true;
        cursor = next;
        cursorKnown = true;
        return false;
    }

    bool clickdown(Canvas* canvas, float x, float y, uint8_t) override
    {
        motion(canvas, x, y);
        if (!windActive) windArrowDirty = true;
        windActive = true;
        return false;
    }

    bool clickup(Canvas* canvas, float x, float y, uint8_t) override
    {
        motion(canvas, x, y);
        if (windActive) windArrowDirty = true;
        windActive = false;
        return false;
    }

    bool wheel(Canvas*, float, float steps) override
    {
        const float next = clamp(windScale * pow(1.15f, float(clamp(steps, -40.0f, 40.0f))), .25f, 3.0f);
        if (next != windScale) windArrowDirty = true;
        windScale = next;
        return false;
    }

    void updateWindArrow()
    {
        windArrowDirty = false;
        const float dx = 800 - cursor.x, dy = 420 - cursor.y;
        const float distance = hypot(dx, dy);
        windArrow->opacity(cursorKnown && distance > 1 ? (windActive ? 255 : 120) : 0);
        if (!cursorKnown || distance <= 1) return;
        const float length = 38 * windScale;
        const float tip = 8 + length, head = min(11.0f, length * .6f);
        windArrow->reset();
        windArrow->moveTo(8, 0);
        windArrow->lineTo(tip, 0);
        windArrow->moveTo(tip - head, -head * .73f);
        windArrow->lineTo(tip, 0);
        windArrow->lineTo(tip - head, head * .73f);
        const float x = dx / distance, y = dy / distance;
        windArrow->transform(Matrix{x, -y, cursor.x, y, x, cursor.y, 0, 0, 1});
    }

    MyApp() :
        App("ThorVG VFX Demo", {1600, 1024}, true) {}

    bool content(Canvas* canvas, const App::Size& size) override
    {
        auto background = Shape::gen();
        background->appendRect(0, 0, float(size.w), float(size.h));
        background->fill(238, 233, 220);
        canvas->add(background);
        art = Scene::gen();
        viewScale = min(size.w / 1600.0f, size.h / 1024.0f);
        viewOffset = {(size.w - 1600 * viewScale) / 2, (size.h - 1024 * viewScale) / 2 + HeadOffset * viewScale};
        art->transform(Matrix{viewScale, 0, viewOffset.x, 0, viewScale, viewOffset.y, 0, 0, 1});
        canvas->add(art);
        character();
        windArrow = stroke({56, 115, 130}, 2.5f);
        windArrow->strokeJoin(StrokeJoin::Round);
        windArrow->opacity(0);
        canvas->add(title("ThorVG VFX Demo - Hair", 24, float(size.h) - 20, 134, 111, 119));
        return true;
    }

    void animateBlink(float time)
    {
        if (blinkStart < 0) {
            if (time < nextBlink) return;
            blinkStart = time;
        }
        const float age = time - blinkStart;
        float closure;
        if (age < .075f) closure = age / .075f;
        else if (age < .115f) closure = 1;
        else closure = 1 - clamp((age - .115f) / .14f, 0.0f, 1.0f);
        closure = closure * closure * (3 - 2 * closure);
        for (size_t i = 0; i < eyes.size(); ++i) {
            const float x = i == 0 ? 739 : 861;
            eyeClips[i]->reset();
            eyeClips[i]->appendCircle(x, 708 + closure * 10, 30, max(.1f, 35 * (1 - closure)));
            eyes[i]->opacity(closure >= .999f ? 0 : 255);
            eyelids[i]->opacity(uint8_t(255 * closure * closure));
        }
        if (age >= .255f) {
            blinkStart = -1;
            nextBlink = time + uniform_real_distribution<float>(2.2f, 5.0f)(blinkRandom);
        }
    }

    bool update(Canvas* canvas, size_t elapsed) override
    {
        const size_t delta = elapsed >= previous ? elapsed - previous : 0;
        if (delta < 16) return false;
        previous = elapsed;
        if (windArrowDirty) updateWindArrow();
        simulateHair(min(delta * .001f, .05f));
        animateBlink(elapsed * .001f);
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