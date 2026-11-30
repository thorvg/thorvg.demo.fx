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

constexpr float Step = 1.0f / 120.0f;
constexpr float Gravity = 900;
constexpr float PotCapacity = 2400;
constexpr float BowlCapacity = PotCapacity;
constexpr float BowlX = 880;
constexpr float BowlScreenX = 800;
constexpr float BowlScale = 1.0f;
constexpr float BowlBase = 882;
constexpr float BowlFillHeight = 0.8f;
constexpr float BowlTop = BowlBase + (640 - BowlBase) * BowlScale;
constexpr float BowlBottom = BowlBase + (866 - BowlBase) * BowlScale;
constexpr float BowlRadius = 290 * BowlScale;
constexpr float FloorY = 936;
constexpr size_t WaveCount = 101;
constexpr Point PotMouth{248, -89};
constexpr float PotOutletAngle = 0;

struct Drop
{
    Point p, previous, velocity;
    float volume, age = 0;
    bool inside = false;
    float thickness = 1;
};
struct Spray
{
    Point p, velocity;
    float age, life, radius;
};
struct Ripple
{
    float x, age, strength;
};
struct Bubble
{
    Point p, velocity;
    float age, life, radius, phase;
};

struct MyApp : toolkit::App
{
    Scene* scene = nullptr;
    Scene* kettle = nullptr;
    Shape *water = nullptr, *surface = nullptr, *surfaceLine = nullptr;
    Shape *streamGlow = nullptr, *stream = nullptr, *streamLight = nullptr;
    Shape *sprayPaint = nullptr, *ripplePaint = nullptr;
    vector<Drop> drops;
    vector<Spray> spray;
    vector<Ripple> ripples;
    vector<Bubble> bubbles;
    struct BubbleInk
    {
        Shape *body, *rim, *shine;
    };
    array<BubbleInk, 6> bubbleInk{};
    array<float, WaveCount> wave{}, waveVelocity{};
    mt19937 random{2026};
    float targetAngle = 0, angle = 0, time = 0, accumulator = 0;
    float targetPotOffset = 0, potOffset = 0;
    float potVolume = PotCapacity, bowlVolume = 0, pendingVolume = 0, spilledVolume = 0;
    float level = BowlBottom, splashCooldown = 0;
    size_t previous = 0;
    size_t fullResetAt = 0;
    uint32_t windowWidth = 1600, windowHeight = 1024;

    MyApp() :
        App("ThorVG VFX Demo", {1600, 1024}, true) {}

    float range(float low, float high) { return uniform_real_distribution<float>(low, high)(random); }

    Shape* shape(Scene* parent, uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255)
    {
        auto paint = Shape::gen();
        paint->fill(r, g, b, a);
        parent->add(paint);
        return paint;
    }

    Shape* pen(Scene* parent, float width, Color color, uint8_t alpha = 255)
    {
        auto paint = shape(parent, 0, 0, 0, 0);
        paint->strokeWidth(width);
        paint->strokeFill(color.r, color.g, color.b, alpha);
        paint->strokeCap(StrokeCap::Round);
        paint->strokeJoin(StrokeJoin::Round);
        return paint;
    }

    void gradient(Shape* paint, Point a, Point b, initializer_list<Fill::ColorStop> stops)
    {
        auto fill = LinearGradient::gen();
        fill->linear(a.x, a.y, b.x, b.y);
        fill->colorStops(stops.begin(), stops.size());
        paint->fill(fill);
    }

    float halfWidth(float y) const
    {
        const float u = clamp((y - BowlTop) / (BowlBottom - BowlTop), 0.0f, 1.0f);
        return BowlRadius * sqrt(max(0.0f, 1 - u * u));
    }

    void updateLevel()
    {
        // Keep the transferable capacity equal to the jug, with headroom above it.
        const float fullU = 1 - BowlFillHeight;
        const float fullFraction = 1 - 2 / Pi * (asin(fullU) + fullU * sqrt(1 - fullU * fullU));
        const float fraction = bowlVolume / BowlCapacity * fullFraction;
        float low = 0, high = 1;
        for (int i = 0; i < 15; ++i) {
            const float u = (low + high) * 0.5f;
            const float filled = 1 - 2 / Pi * (asin(u) + u * sqrt(max(0.0f, 1 - u * u)));
            if (filled > fraction) low = u;
            else high = u;
        }
        level = BowlTop + (low + high) * 0.5f * (BowlBottom - BowlTop);
    }

    float waterWave(float x) const
    {
        const float index = clamp((x - BowlX + BowlRadius) / (2 * BowlRadius) * (WaveCount - 1),
                                  0.0f, float(WaveCount - 1));
        const size_t i = min(size_t(index), WaveCount - 2);
        const float blend = index - i;
        return wave[i] * (1 - blend) + wave[i + 1] * blend;
    }

    float surfaceY(float x) const
    {
        const float width = max(halfWidth(level), 0.01f);
        const float edge = max(0.0f, cos(clamp((x - BowlX) / width, -1.0f, 1.0f) * Pi * 0.5f));
        const float side = clamp((x - BowlX) / BowlRadius, -1.0f, 1.0f);
        const float bottom = BowlTop + (BowlBottom - BowlTop) * sqrt(1 - side * side);
        return clamp(level + edge * waterWave(x), BowlTop, bottom);
    }

    Point transformPot(Point p) const
    {
        const float c = cos(angle), s = sin(angle);
        return {590 + potOffset + c * p.x - s * p.y, 230 + 4 * sin(time * 0.8f) + s * p.x + c * p.y};
    }

    void makeKettle()
    {
        kettle = Scene::gen();
        scene->add(kettle);

        // Slim folded steel handle, behind the tapered body.
        auto handle = pen(kettle, 9, {106, 111, 112});
        handle->moveTo(-77, -86);
        handle->cubicTo(-118, -95, -139, -103, -148, -76);
        handle->lineTo(-177, 23);
        handle->cubicTo(-190, 71, -160, 80, -92, 88);
        auto handleFill = LinearGradient::gen();
        handleFill->linear(-186, 0, -78, 15);
        const Fill::ColorStop handleStops[] = {
            {0, 74, 80, 83, 255}, {0.15f, 221, 226, 227, 255}, {0.38f, 135, 143, 147, 255}, {0.72f, 206, 210, 208, 255}, {1, 81, 87, 88, 255}};
        handleFill->colorStops(handleStops, 5);
        handle->strokeFill(handleFill);
        auto handleEdge = pen(kettle, 2, {240, 244, 242}, 175);
        handleEdge->moveTo(-78, -89);
        handleEdge->cubicTo(-119, -98, -140, -104, -150, -77);
        handleEdge->lineTo(-180, 23);
        handleEdge->cubicTo(-192, 72, -158, 77, -92, 85);

        // Share the outlet tangent with the water's initial velocity.
        const Point outletAxis{cos(PotOutletAngle), sin(PotOutletAngle)};
        const Point upper{PotMouth.x + outletAxis.y * 3, PotMouth.y - outletAxis.x * 3};
        const Point lower{PotMouth.x - outletAxis.y * 3, PotMouth.y + outletAxis.x * 3};
        auto spout = shape(kettle, 155, 161, 162);
        spout->moveTo(83, 85);
        spout->cubicTo(134, 87, 151, 42, 167, -11);
        // A single arc reaches a level lip without curling back at the tip.
        spout->cubicTo(184, -68, upper.x - 45 * outletAxis.x,
                       upper.y - 45 * outletAxis.y, upper.x, upper.y);
        spout->lineTo(lower.x, lower.y);
        spout->cubicTo(lower.x - 45 * outletAxis.x, lower.y - 45 * outletAxis.y,
                       192, -57, 177, -7);
        spout->cubicTo(161, 51, 142, 103, 84, 100);
        spout->close();
        gradient(spout, {155, -95}, {179, 105}, {{0, 130, 138, 140, 255}, {0.22f, 219, 226, 225, 255}, {0.49f, 104, 113, 117, 255}, {0.76f, 207, 215, 216, 255}, {1, 95, 102, 104, 255}});
        auto spoutShine = pen(kettle, 2.2f, {245, 248, 244}, 205);
        spoutShine->moveTo(90, 88);
        spoutShine->cubicTo(138, 89, 155, 43, 171, -10);
        const Point shineTip{PotMouth.x + outletAxis.y * 1.5f, PotMouth.y - outletAxis.x * 1.5f};
        spoutShine->cubicTo(187, -66, shineTip.x - 45 * outletAxis.x,
                            shineTip.y - 45 * outletAxis.y, shineTip.x, shineTip.y);
        auto outlet = pen(kettle, 1.3f, {55, 63, 67});
        outlet->moveTo(upper.x, upper.y);
        outlet->lineTo(lower.x, lower.y);

        auto body = shape(kettle, 157, 163, 164);
        body->moveTo(-82, -107);
        body->cubicTo(-84, -37, -91, 62, -100, 128);
        body->cubicTo(-103, 143, -67, 153, 0, 154);
        body->cubicTo(66, 154, 103, 144, 104, 130);
        body->lineTo(85, -107);
        body->cubicTo(45, -116, -43, -116, -82, -107);
        body->close();
        gradient(body, {-101, 0}, {105, 15}, {{0, 66, 73, 77, 255}, {0.08f, 136, 144, 147, 255}, {0.22f, 185, 190, 189, 255}, {0.4f, 131, 139, 141, 255}, {0.57f, 171, 177, 177, 255}, {0.7f, 230, 232, 225, 255}, {0.77f, 207, 212, 209, 255}, {0.9f, 128, 137, 141, 255}, {1, 73, 81, 85, 255}});
        auto steel = Scene::gen();
        steel->clip(static_cast<Shape*>(body->duplicate()));
        kettle->add(steel);
        auto curvature = shape(steel, 0, 0, 0, 0);
        curvature->appendRect(-108, -120, 220, 285);
        gradient(curvature, {0, -110}, {0, 156}, {{0, 29, 37, 42, 60}, {0.13f, 29, 37, 42, 0}, {0.58f, 239, 241, 235, 5}, {0.87f, 29, 37, 42, 15}, {1, 29, 37, 42, 80}});
        // Fine brushing stays subordinate to the broad metallic reflections.
        mt19937 steelRandom{431};
        auto grain = [&steelRandom](float a, float b) {
            return uniform_real_distribution<float>(a, b)(steelRandom);
        };
        auto brushing = pen(steel, 0.45f, {238, 243, 240}, 17);
        auto darkGrain = pen(steel, 0.4f, {49, 60, 65}, 12);
        for (int i = 0; i < 240; ++i) {
            const float x = grain(-102, 105), y = grain(-106, 144);
            auto stroke = i % 2 ? brushing : darkGrain;
            stroke->moveTo(x, y);
            stroke->lineTo(x + grain(-0.6f, 0.6f), y + grain(4, 28));
        }
        auto baseEdge = pen(kettle, 1.7f, {207, 215, 215}, 165);
        baseEdge->moveTo(-98, 132);
        baseEdge->cubicTo(-82, 155, 79, 159, 101, 133);
        auto sideEdge = pen(kettle, 1.1f, {228, 234, 232}, 120);
        sideEdge->moveTo(83, -102);
        sideEdge->lineTo(101, 125);

        // Shallow domed lid and a small flared steel knob.
        auto lidSeam = pen(kettle, 3.4f, {42, 50, 53}, 210);
        lidSeam->moveTo(-83, -106);
        lidSeam->cubicTo(-40, -100, 42, -100, 86, -106);
        auto lid = shape(kettle, 164, 171, 172);
        lid->moveTo(-84, -110);
        lid->cubicTo(-60, -118, -27, -128, 2, -127);
        lid->cubicTo(32, -128, 64, -118, 87, -110);
        lid->cubicTo(51, -103, -47, -103, -84, -110);
        lid->close();
        gradient(lid, {-85, -115}, {88, -107}, {{0, 95, 103, 107, 255}, {0.3f, 173, 181, 182, 255}, {0.7f, 235, 239, 232, 255}, {1, 121, 130, 133, 255}});
        auto lidRim = pen(kettle, 1.5f, {239, 242, 237}, 220);
        lidRim->moveTo(-83, -109);
        lidRim->cubicTo(-40, -102, 43, -102, 86, -109);
        auto knobSocket = shape(kettle, 98, 106, 108);
        knobSocket->appendCircle(2, -127, 11, 3.3f);
        auto knob = shape(kettle, 146, 154, 155);
        knob->moveTo(-5, -128);
        knob->lineTo(-10, -153);
        knob->cubicTo(-6, -156, 9, -156, 14, -153);
        knob->lineTo(8, -128);
        knob->close();
        gradient(knob, {-10, -140}, {14, -140}, {{0, 88, 98, 103, 255}, {0.55f, 224, 230, 225, 255}, {1, 115, 127, 132, 255}});
        auto knobTop = shape(kettle, 187, 196, 195);
        knobTop->appendCircle(2, -153, 12, 2.5f);
    }

    void background()
    {
        auto backdrop = shape(scene, 91, 95, 96);
        backdrop->appendRect(0, 0, 1600, 1024);
        gradient(backdrop, {0, 0}, {0, 1024}, {{0.0f, 74, 77, 79, 255}, {0.42f, 99, 104, 106, 255}, {0.76f, 127, 133, 134, 255}, {1.0f, 148, 152, 151, 255}});
        // Broad softbox illumination fades toward the corners of the studio.
        auto softbox = shape(scene, 0, 0, 0, 0);
        softbox->appendRect(0, 0, 1600, 1024);
        auto light = RadialGradient::gen();
        light->radial(790, 465, 970, 790, 465, 0);
        const Fill::ColorStop lightStops[] = {
            {0.0f, 237, 233, 222, 48},
            {0.45f, 237, 233, 222, 25},
            {1.0f, 237, 233, 222, 0}};
        light->colorStops(lightStops, 3);
        softbox->fill(light);
        // The brighter tabletop blends into the backdrop without a hard horizon.
        auto tabletop = shape(scene, 0, 0, 0, 0);
        tabletop->appendRect(0, 715, 1600, 309);
        gradient(tabletop, {0, 715}, {0, 1024}, {{0.0f, 211, 213, 209, 0}, {0.35f, 211, 213, 209, 16}, {0.72f, 211, 213, 209, 46}, {1.0f, 211, 213, 209, 58}});
        auto backgroundShade = shape(scene, 0, 0, 0, 51);
        backgroundShade->appendRect(0, 0, 1600, 1024);
        // Broad ambient shadow and a tighter contact shadow under the glass base.
        for (int layer = 0; layer < 2; ++layer) {
            auto shadow = shape(scene, 0, 0, 0, 0);
            shadow->appendCircle(0, 0, 1, 1);
            auto fill = RadialGradient::gen();
            fill->radial(0, 0, 1, 0, 0, 0);
            const uint8_t alpha = layer == 0 ? 66 : 83;
            const Fill::ColorStop stops[] = {
                {0.0f, 35, 39, 41, alpha},
                {0.35f, 35, 39, 41, uint8_t(alpha * 0.65f)},
                {0.72f, 35, 39, 41, uint8_t(alpha * 0.20f)},
                {1.0f, 35, 39, 41, 0}};
            fill->colorStops(stops, 4);
            shadow->fill(fill);
            const float rx = (layer == 0 ? 320.0f : 125.0f) * BowlScale;
            const float ry = (layer == 0 ? 32.0f : 7.0f) * BowlScale;
            const float y = layer == 0 ? 893.0f : 885.0f;
            const Matrix placement{rx, 0, BowlScreenX + (layer == 0 ? 22.0f : 0.0f), 0, ry, y, 0, 0, 1};
            shadow->transform(placement);
        }
    }

    Scene* glassLayer()
    {
        auto layer = Scene::gen();
        scene->add(layer);
        const Matrix placement{BowlScale, 0, BowlX * (1 - BowlScale),
                               0, BowlScale, BowlBase * (1 - BowlScale), 0, 0, 1};
        layer->transform(placement);
        return layer;
    }

    void glassBack()
    {
        auto parent = scene;
        scene = glassLayer();
        auto back = shape(scene, 115, 174, 194, 18);
        back->moveTo(577, 640);
        back->cubicTo(590, 793, 711, 882, BowlX, 882);
        back->cubicTo(1049, 882, 1170, 793, 1183, 640);
        back->close();
        gradient(back, {580, 690}, {1180, 850}, {{0, 161, 174, 178, 18}, {0.4f, 190, 198, 200, 3}, {1, 164, 181, 185, 16}});
        auto rimBack = pen(scene, 1.25f, {128, 146, 151}, 95);
        rimBack->moveTo(577, 640);
        rimBack->cubicTo(577, 629.5f, 1183, 629.5f, 1183, 640);
        scene = parent;
        water = shape(scene, 163, 188, 193, 65);
        // Submerged bubbles sit behind the water surface and front glass reflections.
        for (size_t i = 0; i < bubbleInk.size(); ++i) {
            const float opacity = float(i + 1) / bubbleInk.size();
            bubbleInk[i].body = shape(scene, 201, 242, 248, uint8_t(18 * opacity));
            bubbleInk[i].rim = pen(scene, 0.8f, {164, 225, 237}, uint8_t(135 * opacity));
            bubbleInk[i].shine = pen(scene, 1.0f, {235, 253, 255}, uint8_t(205 * opacity));
        }
        surface = shape(scene, 219, 237, 239, 32);
        surfaceLine = pen(scene, 1.5f, {226, 244, 246}, 160);
        ripplePaint = pen(scene, 1.2f, {195, 251, 255}, 125);
    }

    void glassFront()
    {
        auto parent = scene;
        scene = glassLayer();
        auto outline = pen(scene, 2.5f, {133, 153, 158}, 95);
        outline->moveTo(577, 640);
        outline->cubicTo(590, 793, 711, 882, BowlX, 882);
        outline->cubicTo(1049, 882, 1170, 793, 1183, 640);
        auto inner = pen(scene, 1, {144, 161, 166}, 65);
        inner->moveTo(593, 660);
        inner->cubicTo(614, 783, 724, 868, BowlX, 868);
        inner->cubicTo(1036, 868, 1146, 783, 1167, 660);
        auto rim = pen(scene, 3.2f, {160, 177, 182});
        auto reflection = LinearGradient::gen();
        reflection->linear(577, 640, 1183, 640);
        const Fill::ColorStop rimStops[] = {
            {0.0f, 106, 126, 131, 150},
            {0.18f, 210, 223, 225, 140},
            {0.43f, 255, 255, 255, 225},
            {0.72f, 170, 187, 192, 140},
            {1.0f, 91, 112, 120, 175}};
        reflection->colorStops(rimStops, 5);
        rim->strokeFill(reflection);
        rim->moveTo(577, 640);
        rim->cubicTo(577, 650.5f, 1183, 650.5f, 1183, 640);
        // Fade reflections into the glass at both ends of each stroke.
        const auto fadeReflection = [](Shape* paint, Point a, Point b, Color color, uint8_t alpha) {
            auto fill = LinearGradient::gen();
            fill->linear(a.x, a.y, b.x, b.y);
            const Fill::ColorStop stops[] = {
                {0.0f, color.r, color.g, color.b, 0},
                {0.12f, color.r, color.g, color.b, uint8_t(alpha * 0.5f)},
                {0.28f, color.r, color.g, color.b, alpha},
                {0.65f, color.r, color.g, color.b, alpha},
                {0.85f, color.r, color.g, color.b, uint8_t(alpha * 0.4f)},
                {1.0f, color.r, color.g, color.b, 0}};
            fill->colorStops(stops, 6);
            paint->strokeFill(fill);
        };
        auto edge = pen(scene, 1, {255, 255, 255}, 225);
        edge->moveTo(600, 643.9f);
        edge->cubicTo(725, 649.3f, 1025, 649.3f, 1158, 643.3f);
        auto shine = pen(scene, 8, {229, 235, 237}, 55);
        shine->moveTo(605, 675);
        shine->cubicTo(617, 743, 665, 804, 712, 826);
        auto shineThin = pen(scene, 2, {255, 255, 255}, 175);
        shineThin->moveTo(616, 680);
        shineThin->cubicTo(630, 739, 662, 779, 679, 790);
        auto rightShine = pen(scene, 5, {230, 238, 240}, 80);
        rightShine->moveTo(1150, 683);
        rightShine->cubicTo(1136, 738, 1114, 764, 1095, 784);
        auto foot = pen(scene, 4, {147, 170, 177}, 75);
        foot->moveTo(791, 875);
        foot->cubicTo(839, 888, 923, 888, 971, 875);
        fadeReflection(edge, {600, 0}, {1158, 0}, {255, 255, 255}, 225);
        fadeReflection(shine, {0, 675}, {0, 826}, {229, 235, 237}, 55);
        fadeReflection(shineThin, {0, 680}, {0, 790}, {255, 255, 255}, 175);
        fadeReflection(rightShine, {0, 683}, {0, 784}, {230, 238, 240}, 80);
        fadeReflection(foot, {791, 0}, {971, 0}, {147, 170, 177}, 75);
        scene = parent;
    }

    bool content(Canvas* canvas, const App::Size& size) override
    {
        windowWidth = size.w;
        windowHeight = size.h;
        scene = Scene::gen();
        canvas->add(scene);
        const Matrix fit{size.w / 1600.0f, 0, 0, 0, size.h / 1024.0f, 0, 0, 0, 1};
        scene->transform(fit);
        background();
        auto root = scene;
        scene = Scene::gen();
        root->add(scene);
        // Mirror the complete simulation together: the nozzle and stream stay aligned.
        const Matrix placement{-1, 0, BowlX + BowlScreenX, 0, 1, 0, 0, 0, 1};
        scene->transform(placement);
        glassBack();
        auto streamSoft = Scene::gen();
        scene->add(streamSoft);
        streamGlow = shape(streamSoft, 186, 221, 229, 24);
        stream = shape(streamSoft, 185, 216, 224, 95);
        streamSoft->add(SceneEffect::GaussianBlur, 1.0, 0, 0, 70);
        streamLight = pen(scene, 1.0f, {241, 252, 253}, 160);
        sprayPaint = shape(scene, 174, 237, 249, 200);
        makeKettle();
        glassFront();
        scene = root;
        scene->add(title("ThorVG VFX Demo - WaterPot", 24, float(size.h) - 20, 179, 198, 208));
        drops.reserve(1000);
        spray.reserve(256);
        ripples.reserve(48);
        bubbles.reserve(192);
        render();
        return true;
    }

    void splash(float x, float y, float strength)
    {
        if (splashCooldown > 0) return;
        splashCooldown = 0.045f;
        const int index = clamp(int((x - BowlX + BowlRadius) / (2 * BowlRadius) * (WaveCount - 1)), 1, int(WaveCount) - 2);
        // A central trough pushes neighboring crests outward without adding water.
        for (int offset = -5; offset <= 5; ++offset) {
            const int i = index + offset;
            if (i <= 0 || i >= int(WaveCount) - 1) continue;
            const float u = offset / 1.5f;
            waveVelocity[i] += strength * 100 * (1 - u * u) * exp(-0.5f * u * u);
        }
        if (ripples.size() < 48) ripples.push_back({x, 0, min(strength, 1.8f)});
        entrainBubbles(x, strength);
        for (int i = 0; i < 3 && spray.size() < 256; ++i) {
            spray.push_back({{x, y - 1}, {range(-100, 100), range(-155, -55)}, 0, range(0.2f, 0.6f), range(1, 2.4f)});
        }
    }

    void entrainBubbles(float x, float strength)
    {
        for (int i = 0; i < 3 && bubbles.size() < 192; ++i) {
            const float bx = x + range(-9, 9);
            const float side = clamp((bx - BowlX) / BowlRadius, -1.0f, 1.0f);
            const float bottom = BowlTop + (BowlBottom - BowlTop) * sqrt(1 - side * side);
            const float top = surfaceY(bx);
            const float depth = bottom - top;
            if (depth < 20) continue;
            const float radius = range(1.0f, 3.6f);
            const float submerged = range(10, min(34.0f, depth - 7));
            bubbles.push_back({{bx, top + submerged}, {range(-14, 14), range(28, 70) * strength}, 0, range(0.8f, 1.7f), radius, range(0, 2 * Pi)});
        }
    }

    void updateBubbles()
    {
        for (auto& bubble : bubbles) {
            bubble.age += Step;
            // The impact first carries air down; buoyancy then turns it upward.
            const float riseSpeed = -(24 + bubble.radius * 8);
            bubble.velocity.y += (riseSpeed - bubble.velocity.y) * (1 - exp(-3.4f * Step));
            bubble.velocity.x *= exp(-1.8f * Step);
            bubble.p.x += (bubble.velocity.x + 7 * sin(bubble.age * 5 + bubble.phase)) * Step;
            bubble.p.y += bubble.velocity.y * Step;
            const float side = clamp((bubble.p.x - BowlX) / BowlRadius, -1.0f, 1.0f);
            const float bottom = BowlTop + (BowlBottom - BowlTop) * sqrt(1 - side * side);
            if (bubble.p.y > bottom - bubble.radius - 2) {
                bubble.p.y = bottom - bubble.radius - 2;
                bubble.velocity.y = min(bubble.velocity.y, -10.0f);
            }
        }
        bubbles.erase(remove_if(bubbles.begin(), bubbles.end(), [this](const Bubble& bubble) {
                          return bubble.age >= bubble.life || bubble.p.y - bubble.radius <= surfaceY(bubble.p.x) + 3;
                      }),
                      bubbles.end());
    }

    void drawBubbles()
    {
        for (auto& ink : bubbleInk) {
            ink.body->reset();
            ink.rim->reset();
            ink.shine->reset();
        }
        for (const auto& bubble : bubbles) {
            const float depth = bubble.p.y - bubble.radius - surfaceY(bubble.p.x);
            const float fadeIn = min(1.0f, bubble.age / 0.12f);
            const float fadeOut = clamp((bubble.life - bubble.age) / 0.55f, 0.0f, 1.0f);
            const float submerged = clamp((depth - 3) / 15, 0.0f, 1.0f);
            const float opacity = fadeIn * fadeOut * submerged;
            if (opacity < 0.03f) continue;
            const float radius = bubble.radius * (0.45f + 0.55f * min(fadeOut, submerged));
            auto& ink = bubbleInk[min(size_t(opacity * bubbleInk.size()), bubbleInk.size() - 1)];
            ink.body->appendCircle(bubble.p.x, bubble.p.y, radius, radius * 1.08f);
            ink.rim->appendCircle(bubble.p.x, bubble.p.y, radius, radius * 1.08f);
            ink.shine->moveTo(bubble.p.x - radius * 0.65f, bubble.p.y - radius * 0.2f);
            ink.shine->cubicTo(bubble.p.x - radius * 0.65f, bubble.p.y - radius * 0.65f,
                               bubble.p.x - radius * 0.15f, bubble.p.y - radius * 0.8f,
                               bubble.p.x + radius * 0.25f, bubble.p.y - radius * 0.65f);
        }
    }

    void collect(const Drop& drop)
    {
        const float accepted = min(drop.volume, BowlCapacity - bowlVolume);
        bowlVolume += accepted;
        spilledVolume += drop.volume - accepted;
        splash(drop.p.x, level, min(1.8f, 0.5f + drop.velocity.y / 800));
    }

    void simulate()
    {
        time += Step;
        const float oldOffset = potOffset;
        const float desiredOffset = bowlVolume >= BowlCapacity * 0.1f ? targetPotOffset : 0;
        potOffset += clamp((desiredOffset - potOffset) * (1 - exp(-5 * Step)), -80 * Step, 80 * Step);
        const float lateralSpeed = (potOffset - oldOffset) / Step;
        const float oldAngle = angle;
        angle += (targetAngle - angle) * (1 - exp(-7 * Step));
        const float omega = (angle - oldAngle) / Step;
        splashCooldown -= Step;
        updateLevel();
        for (auto& drop : drops) {
            drop.previous = drop.p;
            drop.age += Step;
            drop.velocity.y += Gravity * Step;
            drop.p.x += drop.velocity.x * Step;
            drop.p.y += drop.velocity.y * Step;
            if (!drop.inside && drop.previous.y < BowlTop && drop.p.y >= BowlTop) {
                const float t = (BowlTop - drop.previous.y) / (drop.p.y - drop.previous.y);
                const float x = drop.previous.x + (drop.p.x - drop.previous.x) * t;
                drop.inside = abs(x - BowlX) < BowlRadius;
            }
            if (drop.inside) {
                if (drop.p.y >= surfaceY(drop.p.x)) {
                    collect(drop);
                    drop.volume = 0;
                } else {
                    // Water hitting the inside wall runs down to the pool.
                    const float width = max(0.0f, halfWidth(drop.p.y) - 3);
                    if (abs(drop.p.x - BowlX) > width) {
                        const float side = drop.p.x < BowlX ? -1.0f : 1.0f;
                        drop.p.x = BowlX + side * width;
                        drop.velocity.x = (drop.p.x - drop.previous.x) / Step;
                        drop.velocity.y *= 0.96f;
                    }
                }
            }
            if (drop.p.y > FloorY || drop.age > 5) {
                spilledVolume += drop.volume;
                drop.volume = 0;
            }
        }
        drops.erase(remove_if(drops.begin(), drops.end(), [](const Drop& d) { return d.volume == 0; }), drops.end());

        const float empty = 1 - potVolume / PotCapacity;
        const float threshold = (18 + 30 * empty) * Pi / 180;
        const float opening = clamp((angle - threshold) / (45 * Pi / 180), 0.0f, 1.0f);
        const float flowRate = 330 * pow(opening, 1.25f);
        const float amount = min(potVolume, flowRate * Step);
        potVolume -= amount;
        pendingVolume += amount;
        const Point nozzle = transformPot(PotMouth);
        const float direction = angle + PotOutletAngle;
        const float speed = 75 + 70 * opening;
        const Point arm{nozzle.x - (590 + potOffset), nozzle.y - 230};
        while (pendingVolume >= 1.3f || (amount == 0 && pendingVolume > 0)) {
            const float volume = min(pendingVolume, 1.3f);
            pendingVolume -= volume;
            const Point velocity{cos(direction) * speed - arm.y * omega * 0.35f + lateralSpeed,
                                 sin(direction) * speed + arm.x * omega * 0.35f};
            const float offset = range(0, Step);
            const Point p{nozzle.x + velocity.x * offset + range(-0.7f, 0.7f), nozzle.y + velocity.y * offset};
            drops.push_back({p, p, velocity, volume, 0, false, 0.3f + 0.7f * sqrt(opening)});
        }
        for (size_t i = 1; i + 1 < WaveCount; ++i) {
            const float curve = wave[i - 1] + wave[i + 1] - 2 * wave[i];
            waveVelocity[i] += (curve * 1000 - wave[i] * 5 - waveVelocity[i] * 1.7f) * Step;
        }
        for (size_t i = 1; i + 1 < WaveCount; ++i) {
            wave[i] += waveVelocity[i] * Step;
            if (abs(wave[i]) > 14) {
                wave[i] = clamp(wave[i], -14.0f, 14.0f);
                waveVelocity[i] *= -0.2f;
            }
        }
        for (auto& particle : spray) {
            particle.age += Step;
            particle.velocity.y += Gravity * Step;
            particle.p.x += particle.velocity.x * Step;
            particle.p.y += particle.velocity.y * Step;
        }
        spray.erase(remove_if(spray.begin(), spray.end(), [this](const Spray& p) {
                        return p.age >= p.life || (p.velocity.y > 0 && p.p.y >= level);
                    }),
                    spray.end());
        for (auto& ripple : ripples)
            ripple.age += Step;
        ripples.erase(remove_if(ripples.begin(), ripples.end(), [](const Ripple& r) { return r.age >= 1.4f; }), ripples.end());
        updateLevel();
        updateBubbles();
    }

    void drawWater()
    {
        water->reset();
        surface->reset();
        surfaceLine->reset();
        ripplePaint->reset();
        if (bowlVolume < 0.1f) return;
        gradient(water, {0, BowlTop}, {0, BowlBottom}, {{0, 197, 222, 224, 40}, {0.5f, 153, 185, 191, 65}, {1, 101, 137, 150, 95}});
        const float width = halfWidth(level);
        const float left = BowlX - width, right = BowlX + width;
        water->moveTo(left, level);
        surfaceLine->moveTo(left, level);
        for (float x = left + 4; x < right; x += 4) {
            const float y = surfaceY(x);
            water->lineTo(x, y);
            surfaceLine->lineTo(x, y);
        }
        water->lineTo(right, level);
        surfaceLine->lineTo(right, level);
        // Follow the vessel's inner ellipse directly, including its curved base.
        const float start = asin(clamp((level - BowlTop) / (BowlBottom - BowlTop), 0.0f, 1.0f));
        for (int i = 1; i <= 80; ++i) {
            const float a = start + (Pi - 2 * start) * i / 80;
            water->lineTo(BowlX + BowlRadius * cos(a), BowlTop + (BowlBottom - BowlTop) * sin(a));
        }
        water->close();
        const float depth = min(width * 0.032f, (BowlBottom - level) * 0.35f);
        surface->moveTo(left, level);
        for (float x = left + 4; x < right; x += 4)
            surface->lineTo(x, surfaceY(x));
        surface->lineTo(right, level);
        for (float x = right - 4; x > left; x -= 4) {
            const float edge = sin(Pi * (x - left) / (right - left));
            const float side = (x - BowlX) / BowlRadius;
            const float bottom = BowlTop + (BowlBottom - BowlTop) * sqrt(max(0.0f, 1 - side * side));
            surface->lineTo(x, min(bottom, surfaceY(x) + depth * edge));
        }
        surface->close();
        for (const auto& ripple : ripples) {
            const float r = 4 + ripple.age * 125;
            const float fade = 1 - ripple.age / 1.4f;
            // Short arcs become finer as the impact spreads across the surface.
            if (fade < 0.15f) continue;
            const float cx = clamp(ripple.x, left, right);
            const float a = max(cx - r, left + 1), b = min(cx + r, right - 1);
            const float depth = min(r * 0.10f * fade, (BowlBottom - level) * 0.3f);
            if (b <= a) continue;
            for (int i = 0; i <= 24; ++i) {
                const float t = i / 24.0f;
                const float x = a + (b - a) * t;
                const float side = (x - BowlX) / BowlRadius;
                const float bottom = BowlTop + (BowlBottom - BowlTop) * sqrt(max(0.0f, 1 - side * side));
                const float y = min(bottom, surfaceY(x) + 1 + sin(Pi * t) * depth * ripple.strength);
                if (i == 0) ripplePaint->moveTo(x, y);
                else ripplePaint->lineTo(x, y);
            }
        }
    }

    static void line(Shape* paint, Point a, Point b)
    {
        paint->moveTo(a.x, a.y);
        paint->lineTo(b.x, b.y);
    }

    void render()
    {
        const float c = cos(angle), s = sin(angle);
        const Matrix tilt{c, -s, 590 + potOffset, s, c, 230 + 4 * sin(time * 0.8f), 0, 0, 1};
        kettle->transform(tilt);
        drawWater();
        drawBubbles();
        streamGlow->reset();
        stream->reset();
        streamLight->reset();
        // Draw each continuous stream as one spline instead of separate capped lines.
        vector<Point> points;
        points.reserve(drops.size() + 1);
        vector<float> thicknesses;
        thicknesses.reserve(drops.size() + 1);
        const auto appendPoint = [&](Point p, float thickness) {
            points.push_back(p);
            thicknesses.push_back(thickness);
        };
        const auto drawStream = [&]() {
            if (points.empty()) return;
            auto smooth = points;
            for (size_t i = 1; i + 1 < points.size(); ++i) {
                smooth[i] = {(points[i - 1].x + 2 * points[i].x + points[i + 1].x) * 0.25f,
                             (points[i - 1].y + 2 * points[i].y + points[i + 1].y) * 0.25f};
            }
            vector<Point> samples;
            samples.reserve(smooth.size() * 4);
            for (size_t i = 0; i + 1 < smooth.size(); ++i) {
                const auto p0 = smooth[i == 0 ? 0 : i - 1];
                const auto p1 = smooth[i], p2 = smooth[i + 1];
                const auto p3 = smooth[min(i + 2, smooth.size() - 1)];
                for (int j = 0; j < 4; ++j) {
                    const float t = j * 0.25f, t2 = t * t, t3 = t2 * t;
                    const auto interpolate = [&](float a, float b, float c, float d) {
                        return 0.5f * (2 * b + (-a + c) * t + (2 * a - 5 * b + 4 * c - d) * t2 + (-a + 3 * b - 3 * c + d) * t3);
                    };
                    samples.push_back({interpolate(p0.x, p1.x, p2.x, p3.x), interpolate(p0.y, p1.y, p2.y, p3.y)});
                }
            }
            samples.push_back(smooth.back());
            const auto nozzle = transformPot(PotMouth);
            vector<Point> left, right, glowLeft, glowRight;
            left.reserve(samples.size());
            right.reserve(samples.size());
            bool highlight = false;
            for (size_t i = 0; i < samples.size(); ++i) {
                const auto p = samples[i];
                const auto before = samples[i == 0 ? 0 : i - 1];
                const auto after = samples[min(i + 1, samples.size() - 1)];
                const float length = max(0.01f, hypot(after.x - before.x, after.y - before.y));
                const Point normal{-(after.y - before.y) / length, (after.x - before.x) / length};
                const float fall = max(0.0f, p.y - nozzle.y);
                const float spread = clamp(fall / 450, 0.0f, 1.0f);
                // Advect uneven edges downward; the lower jet separates into thin glints.
                const float phase = fall * 0.065f - time * 17;
                const size_t segment = min(i / 4, thicknesses.size() - 1);
                const float blend = (i % 4) * 0.25f;
                const float thickness = thicknesses[segment] * (1 - blend) + thicknesses[min(segment + 1, thicknesses.size() - 1)] * blend;
                const float width = thickness * (2.2f + spread * (1.4f + 1.1f * sin(phase) + 0.6f * sin(phase * 2.3f)));
                left.push_back({p.x + normal.x * width, p.y + normal.y * width});
                right.push_back({p.x - normal.x * width, p.y - normal.y * width});
                glowLeft.push_back({p.x + normal.x * width * 1.7f, p.y + normal.y * width * 1.7f});
                glowRight.push_back({p.x - normal.x * width * 1.7f, p.y - normal.y * width * 1.7f});
                const float glint = sin(phase * 0.7f);
                const float offset = width * (0.35f + 0.3f * sin(phase * 0.4f));
                const Point shine{p.x + normal.x * offset, p.y + normal.y * offset};
                if (glint > -0.25f || spread < 0.15f) {
                    if (highlight) streamLight->lineTo(shine.x, shine.y);
                    else streamLight->moveTo(shine.x, shine.y);
                    highlight = true;
                } else highlight = false;
            }
            stream->moveTo(left.front().x, left.front().y);
            for (size_t i = 1; i < left.size(); ++i)
                stream->lineTo(left[i].x, left[i].y);
            for (auto i = right.rbegin(); i != right.rend(); ++i)
                stream->lineTo(i->x, i->y);
            stream->close();
            streamGlow->moveTo(glowLeft.front().x, glowLeft.front().y);
            for (size_t i = 1; i < glowLeft.size(); ++i)
                streamGlow->lineTo(glowLeft[i].x, glowLeft[i].y);
            for (auto i = glowRight.rbegin(); i != glowRight.rend(); ++i)
                streamGlow->lineTo(i->x, i->y);
            streamGlow->close();
            points.clear();
            thicknesses.clear();
        };
        for (size_t i = 0; i < drops.size(); ++i) {
            const auto& d = drops[i];
            // Preserve actual gaps when the flow breaks into separate droplets.
            if (i > 0 && (abs(d.age - drops[i - 1].age) >= 0.035f || hypot(d.p.x - drops[i - 1].p.x, d.p.y - drops[i - 1].p.y) >= 40)) {
                if (points.size() == 1) appendPoint(drops[i - 1].previous, drops[i - 1].thickness);
                drawStream();
            }
            appendPoint(d.p, d.thickness);
        }
        if (!drops.empty()) {
            const auto nozzle = transformPot(PotMouth);
            const auto& last = drops.back();
            if (last.age < 0.035f && hypot(last.p.x - nozzle.x, last.p.y - nozzle.y) < 40)
                appendPoint(nozzle, last.thickness);
            else if (points.size() == 1) appendPoint(last.previous, last.thickness);
        }
        drawStream();
        // Small peripheral droplets follow each parcel rather than flickering randomly.
        for (const auto& d : drops) {
            const float birth = time - d.age;
            if (d.age < 0.22f || sin(birth * 93) < 0.35f) continue;
            const float spread = min(9.0f, (d.age - 0.22f) * 18);
            const float side = sin(birth * 137) > 0 ? 1.0f : -1.0f;
            const float x = d.p.x + side * (3 + spread) * d.thickness;
            if (d.p.y + 4 >= surfaceY(x)) continue;
            const float radius = d.thickness * (0.6f + 0.35f * (1 + sin(birth * 71)));
            stream->appendCircle(x, d.p.y, radius, radius * 2);
            if (sin(birth * 119) > 0.3f)
                line(streamLight, {x, d.p.y - radius}, {x, d.p.y + radius});
        }
        sprayPaint->reset();
        for (const auto& particle : spray) {
            const float radius = particle.radius * (1 - particle.age / particle.life);
            sprayPaint->appendCircle(particle.p.x, particle.p.y, radius, radius * 1.35f);
        }
    }

    void reset()
    {
        fullResetAt = 0;
        potVolume = PotCapacity;
        bowlVolume = pendingVolume = spilledVolume = 0;
        targetAngle = angle = 0;
        targetPotOffset = potOffset = 0;
        level = BowlBottom;
        drops.clear();
        spray.clear();
        ripples.clear();
        bubbles.clear();
        wave.fill(0);
        waveVelocity.fill(0);
    }

    bool motion(Canvas*, float x, float y) override
    {
        const float position = clamp((float(y) / windowHeight - 0.12f) / 0.70f, 0.0f, 1.0f);
        targetAngle = position * 82 * Pi / 180;
        // The simulation is mirrored, so negate the screen-space movement.
        targetPotOffset = -clamp(2 * float(x) / windowWidth - 1, -1.0f, 1.0f) * 65;
        return false;
    }

    bool update(Canvas* canvas, size_t elapsed) override
    {
        if (elapsed - previous < 16) return false;
        accumulator += min(float(elapsed - previous) * 0.001f, 0.08f);
        previous = elapsed;
        while (accumulator >= Step) {
            simulate();
            accumulator -= Step;
        }
        // Allow for accumulated floating-point rounding when the jug empties.
        if (fullResetAt == 0 && bowlVolume >= BowlCapacity * 0.9999f)
            fullResetAt = elapsed + 5000;
        if (fullResetAt != 0 && elapsed >= fullResetAt) reset();
        render();
        canvas->update();
        return true;
    }

    bool keydown(Canvas*, toolkit::Key key) override
    {
        if (key == toolkit::Key::Escape) quit();
        if (int32_t(key) == 'r' || int32_t(key) == 'R') reset();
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
