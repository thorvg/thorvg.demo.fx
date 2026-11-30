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
    // Coordinates follow the supplied 698 x 253 reference. Keep each glyph
    // independent so later fragmentation can retain its original geometry.
    static constexpr float LogoWidth = 644, LogoHeight = 192;
    Scene* logo = nullptr;
    vector<Shape*> logoParts;
    size_t wiggleStart = 0;
    float boltArrivalSeconds = 0;
    bool boltAssembled = false;
    static constexpr float WiggleFrequency = 5.0f;
    static constexpr float WiggleAngle = 5.0f;  // Degrees around the bolt center.
    static constexpr float WiggleDistance = 4.0f;  // Logo coordinates.
    struct Fragment
    {
        Picture* image;
        Point offset, scatter;
        float width, height, spin, phase, delay;
        bool flying = false;
    };
    vector<Fragment> fragments;
    Scene* debris = nullptr;
    Scene* settled = nullptr;
    Point center{}, source{}, destination{}, requestedCenter{};
    float logoScale = 1;
    float fragmentSpeed = 0;
    struct ClickTarget
    {
        Shape* shape = nullptr;
        Point p{};
        float age = 1;
    };
    array<ClickTarget, 20> clickTargets{};
    size_t clickCursor = 0, previous = 0;
    size_t transitionStart = 0;
    bool moving = false, requested = false;
    static constexpr float TravelSeconds = 1.05f;
    // Time for the erosion front to sweep from the left edge to the right.
    static constexpr float ReleaseSeconds = 1.25f;
    static constexpr float SampleScale = 2;
    static constexpr double MotionBlurShutter = .036;
    static constexpr double MaxMotionBlur = 54.0;

    static float smooth(float t)
    {
        t = clamp(t, 0.0f, 1.0f);
        return t * t * (3 - 2 * t);
    }

    void placeLogo(Point position)
    {
        logo->transform({logoScale, 0, position.x - 334 * logoScale,
                         0, logoScale, position.y - 139 * logoScale, 0, 0, 1});
    }

    void wiggleBolt(size_t elapsed)
    {
        const float seconds = float(elapsed - wiggleStart) * .001f;
        const float phase = 2 * Pi * WiggleFrequency * seconds;
        const float strength = smooth(seconds / .3f);
        // Mix frequencies to avoid a rigid, repetitive pendulum motion.
        const float angle = WiggleAngle * Pi / 180 * strength
                            * (.7f * sinf(phase) + .3f * sinf(phase * 1.73f));
        const float dx = WiggleDistance * strength * sinf(phase * 1.31f);
        const float dy = WiggleDistance * .45f * strength * sinf(phase * .87f);
        const float c = cosf(angle), s = sinf(angle);
        constexpr float cx = 101.5f, cy = 139;
        const Matrix pose{c, -s, cx + dx - c * cx + s * cy,
                          s, c, cy + dy - s * cx - c * cy, 0, 0, 1};
        // The base gradient and warm overlay must move as one symbol.
        logoParts[0]->transform(pose);
        logoParts[1]->transform(pose);
    }

    bool buildFragments()
    {
        // Sample once, retaining the exact symbol gradient, glyph holes and
        // antialiased edges. Idle and completed logos stay vector-sharp.
        constexpr int width = int(LogoWidth * SampleScale);
        constexpr int height = int(LogoHeight * SampleScale);
        vector<uint32_t> pixels(width * height, 0);
        auto raster = SwCanvas::gen(EngineOption::None);
        if (raster->target(pixels.data(), width, width, height, ColorSpace::ARGB8888) != Result::Success) {
            delete raster;
            return false;
        }
        auto model = logo->duplicate();
        model->transform({SampleScale, 0, -12 * SampleScale, 0, SampleScale, -43 * SampleScale, 0, 0, 1});
        raster->add(model);
        if (raster->draw(true) != Result::Success || raster->sync() != Result::Success) {
            delete raster;
            return false;
        }
        delete raster;
        mt19937 random{8143};
        auto unit = [&]() {
            return uniform_real_distribution<float>(0, 1)(random);
        };
        for (int y = 0; y < height;) {
            const int h = min(height - y, 5 + int(unit() * 3));
            for (int x = 0; x < width;) {
                const int w = min(width - x, 4 + int(unit() * 7));
                vector<uint32_t> tile(w * h);
                bool visible = false;
                for (int j = 0; j < h; ++j) {
                    for (int i = 0; i < w; ++i) {
                        const auto pixel = pixels[(y + j) * width + x + i];
                        tile[j * w + i] = pixel;
                        visible |= (pixel >> 24) != 0;
                    }
                }
                if (visible) {
                    auto image = Picture::gen();
                    if (image->load(tile.data(), w, h, ColorSpace::ARGB8888, true) != Result::Success) {
                        delete image;
                        return false;
                    }
                    settled->add(image);
                    fragments.push_back({image, {(x + w * .5f) / SampleScale - LogoWidth * .5f, (y + h * .5f) / SampleScale - LogoHeight * .5f}, {(unit() - .5f) * 300, (unit() - .5f) * 360}, float(w), float(h), (unit() - .5f) * 12, unit() * 2 * Pi, unit() * .1f});
                }
                x += w;
            }
            y += h;
        }
        // The symbol ends at x=191; text starts at x=222 in logo coordinates.
        for (const auto& fragment : fragments) {
            if (fragment.offset.x + 334 >= 206) continue;
            const float wave = .5f + fragment.offset.x / LogoWidth;
            boltArrivalSeconds = max(boltArrivalSeconds, TravelSeconds + ReleaseSeconds * (wave * .9f + fragment.delay));
        }
        return !fragments.empty();
    }

    void poseFragments(float seconds)
    {
        fragmentSpeed = 0;
        const Point delta{destination.x - source.x, destination.y - source.y};
        for (auto& fragment : fragments) {
            const float wave = .5f + fragment.offset.x / LogoWidth;
            const float delay = ReleaseSeconds * (wave * .9f + fragment.delay);
            const float t = clamp((seconds - delay) / TravelSeconds, 0.0f, 1.0f);
            const float travel = smooth(t);
            const float spread = sinf(Pi * travel);
            // Independent dispersal paths preserve the logo's orientation.
            const float flutter = spread * sinf(t * 3 * Pi + fragment.phase);
            const float x = source.x + delta.x * travel + logoScale * (fragment.offset.x + spread * fragment.scatter.x + flutter * 18);
            const float y = source.y + delta.y * travel + logoScale * (fragment.offset.y + spread * fragment.scatter.y - spread * 55);
            const float scale = logoScale / SampleScale * (1 - .2f * spread);
            const float angle = fragment.spin * spread;
            const float a = cosf(angle) * scale, b = sinf(angle) * scale;
            const Matrix transform{a, -b, x - a * fragment.width * .5f + b * fragment.height * .5f,
                                   b, a, y - b * fragment.width * .5f - a * fragment.height * .5f,
                                   0, 0, 1};
            // Keep unreleased and assembled pieces out of the motion blur.
            const bool flying = t > 0 && t < 1;
            if (flying) {
                // Different release times keep particles moving across the full sweep.
                const float velocity = 6 * t * (1 - t) / TravelSeconds;
                const float spreadVelocity = Pi * cosf(Pi * travel) * velocity;
                const float flutterVelocity = spreadVelocity * sinf(t * 3 * Pi + fragment.phase)
                    + spread * cosf(t * 3 * Pi + fragment.phase) * 3 * Pi / TravelSeconds;
                const float vx = delta.x * velocity + logoScale * (spreadVelocity * fragment.scatter.x + flutterVelocity * 18);
                const float vy = delta.y * velocity + logoScale * spreadVelocity * (fragment.scatter.y - 55);
                fragmentSpeed = max(fragmentSpeed, hypotf(vx, vy));
            }
            if (flying != fragment.flying) {
                fragment.image->ref();
                (fragment.flying ? debris : settled)->remove(fragment.image);
                (flying ? debris : settled)->add(fragment.image);
                fragment.image->unref();
                fragment.flying = flying;
            }
            fragment.image->transform(transform);
            fragment.image->opacity(boltAssembled && fragment.offset.x + 334 < 206 ? 0 : 255);
        }
    }

    void blurFragments()
    {
        // Clear before replacing: effects otherwise accumulate every frame.
        debris->add(SceneEffect::Clear);
        if (fragmentSpeed > 0) {
            const Point delta{destination.x - source.x, destination.y - source.y};
            const double blur = min(MaxMotionBlur, fragmentSpeed * MotionBlurShutter);
            const double angle = atan2(double(delta.y), double(delta.x)) * 180.0 / Pi;
            debris->add(SceneEffect::MotionBlur, blur, angle, 50);
        }
    }

    bool clickdown(Canvas*, float x, float y, uint8_t button) override
    {
        if (button != 1) return false;
        // During a transition, retain the latest click without teleporting pieces.
        requestedCenter = {float(x), float(y)};
        requested = true;
        auto& target = clickTargets[clickCursor++ % clickTargets.size()];
        target.p = requestedCenter;
        target.age = 0;
        target.shape->transform({1, 0, target.p.x, 0, 1, target.p.y, 0, 0, 1});
        target.shape->opacity(190);
        // The frame update submits the target and fragment changes together.
        return false;
    }

    bool update(Canvas* canvas, size_t elapsed) override
    {
        const float dt = float(elapsed - previous) * .001f;
        previous = elapsed;
        for (auto& target : clickTargets) {
            if (target.age >= 1) continue;
            target.age = min(1.0f, target.age + dt / .5f);
            const float scale = 1 + .2f * target.age;
            target.shape->transform({scale, 0, target.p.x, 0, scale, target.p.y, 0, 0, 1});
            target.shape->opacity(uint8_t(190 * (1 - target.age)));
        }
        if (!moving && requested && hypotf(requestedCenter.x - center.x, requestedCenter.y - center.y) < 1) requested = false;
        if (!moving && requested) {
            requested = false;
            source = center;
            destination = requestedCenter;
            transitionStart = elapsed;
            moving = true;
            boltAssembled = false;
            logoParts[0]->transform({1, 0, 0, 0, 1, 0, 0, 0, 1});
            logoParts[1]->transform({1, 0, 0, 0, 1, 0, 0, 0, 1});
            poseFragments(0);
            logo->opacity(0);
            debris->opacity(255);
            settled->opacity(255);
        }
        if (!moving) {
            wiggleBolt(elapsed);
            canvas->update();
            return true;
        }
        const float seconds = float(elapsed - transitionStart) * .001f;
        if (!boltAssembled && seconds >= boltArrivalSeconds) {
            boltAssembled = true;
            wiggleStart = transitionStart + size_t(ceilf(boltArrivalSeconds * 1000));
            placeLogo(destination);
            // Reveal only the completed vector symbol while text keeps assembling.
            for (size_t i = 2; i < logoParts.size(); ++i) logoParts[i]->opacity(0);
            logo->opacity(255);
        }
        if (boltAssembled) wiggleBolt(elapsed);
        if (seconds >= TravelSeconds + ReleaseSeconds) {
            center = destination;
            placeLogo(center);
            logo->opacity(255);
            debris->opacity(0);
            settled->opacity(0);
            debris->add(SceneEffect::Clear);
            moving = false;
            for (size_t i = 2; i < logoParts.size(); ++i) logoParts[i]->opacity(255);
        } else {
            poseFragments(seconds);
            blurFragments();
        }
        canvas->update();
        return true;
    }

    MyApp() :
        App("ThorVG VFX Demo - Deformation", {1600, 1024}, true) {}

    Shape* part()
    {
        auto shape = Shape::gen();
        shape->fill(255, 255, 255);
        logo->add(shape);
        logoParts.push_back(shape);
        return shape;
    }

    void buildLogo()
    {
        auto mark = part();
        mark->moveTo(48, 43);
        mark->lineTo(191, 43);
        mark->cubicTo(167, 74, 147, 96, 104, 98);
        mark->lineTo(179, 98);
        mark->lineTo(139, 152);
        mark->lineTo(165, 152);
        mark->lineTo(82, 235);
        mark->lineTo(82, 197);
        mark->cubicTo(82, 172, 99, 155, 123, 152);
        mark->lineTo(53, 152);
        mark->lineTo(85, 98);
        mark->lineTo(12, 98);
        mark->close();
        auto spectrum = LinearGradient::gen();
        spectrum->linear(23, 66, 170, 121);
        const Fill::ColorStop colors[] = {
            {0, 0, 116, 239, 255}, {.12f, 0, 126, 239, 255}, {.3f, 0, 190, 207, 255}, {.46f, 0, 233, 163, 255}, {.7f, 177, 238, 137, 255}, {.87f, 248, 246, 188, 255}, {1, 255, 253, 235, 255}};
        spectrum->colorStops(colors, 7);
        mark->fill(spectrum);
        auto fire = static_cast<Shape*>(mark->duplicate());
        auto warm = LinearGradient::gen();
        warm->linear(90, 130, 90, 227);
        const Fill::ColorStop warmth[] = {
            {0, 255, 216, 90, 0}, {.2f, 255, 192, 54, 60}, {.48f, 255, 123, 25, 220}, {.8f, 255, 62, 0, 255}, {1, 255, 51, 0, 255}};
        warm->colorStops(warmth, 5);
        fire->fill(warm);
        logo->add(fire);
        logoParts.push_back(fire);

        auto t = part();
        t->moveTo(222, 85);
        t->lineTo(294, 85);
        t->lineTo(294, 105);
        t->lineTo(270, 105);
        t->lineTo(270, 152);
        t->lineTo(246, 152);
        t->lineTo(246, 105);
        t->lineTo(222, 105);
        t->close();

        auto h = part();
        h->moveTo(301, 85);
        h->lineTo(324, 85);
        h->lineTo(324, 105);
        h->cubicTo(330, 99, 337, 97, 345, 100);
        h->cubicTo(359, 103, 366, 112, 366, 126);
        h->lineTo(366, 152);
        h->lineTo(343, 152);
        h->lineTo(343, 126);
        h->cubicTo(343, 120, 340, 117, 334, 117);
        h->cubicTo(328, 117, 324, 120, 324, 127);
        h->lineTo(324, 152);
        h->lineTo(301, 152);
        h->close();

        auto o = part();
        o->appendCircle(405, 126.5f, 34, 27.5f);
        o->appendCircle(405, 126.5f, 11.5f, 11);
        o->fillRule(FillRule::EvenOdd);

        auto r = part();
        r->moveTo(442, 101);
        r->lineTo(464, 101);
        r->lineTo(467, 112);
        r->cubicTo(471, 102, 480, 97, 490, 100);
        r->lineTo(500, 120);
        r->cubicTo(486, 116, 478, 117, 470, 124);
        r->lineTo(470, 152);
        r->lineTo(446, 152);
        r->lineTo(446, 122);
        r->cubicTo(446, 114, 444, 106, 442, 101);
        r->close();

        auto v = part();
        v->moveTo(492, 85);
        v->lineTo(517, 85);
        v->lineTo(536, 130);
        v->lineTo(555, 85);
        v->lineTo(579, 85);
        v->lineTo(550, 152);
        v->lineTo(521, 152);
        v->close();

        auto g = part();
        g->moveTo(656, 110);
        g->cubicTo(650, 91, 635, 83, 614, 83);
        g->cubicTo(590, 83, 575, 96, 575, 118);
        g->cubicTo(575, 141, 592, 154, 615, 154);
        g->cubicTo(627, 154, 637, 151, 643, 145);
        g->lineTo(645, 152);
        g->lineTo(656, 152);
        g->lineTo(656, 116);
        g->lineTo(616, 116);
        g->lineTo(616, 130);
        g->lineTo(635, 130);
        g->cubicTo(631, 134, 625, 136, 617, 136);
        g->cubicTo(605, 136, 598, 130, 598, 118);
        g->cubicTo(598, 108, 604, 102, 615, 102);
        g->cubicTo(624, 102, 630, 104, 633, 110);
        g->close();
    }

    bool content(Canvas* canvas, const App::Size& size) override
    {
        auto background = Shape::gen();
        background->appendRect(0, 0, size.w, size.h);
        auto backdrop = LinearGradient::gen();
        backdrop->linear(0, 0, 0, float(size.h));
        const Fill::ColorStop backdropStops[] = {
            {0.0f, 15, 16, 16, 255},
            {0.42f, 20, 21, 22, 255},
            {0.76f, 26, 27, 27, 255},
            {1.0f, 30, 31, 31, 255}};
        backdrop->colorStops(backdropStops, 4);
        background->fill(backdrop);
        canvas->add(background);
        // Match waterpot's broad studio light without a visible horizon.
        auto softbox = Shape::gen();
        softbox->appendRect(0, 0, size.w, size.h);
        auto light = RadialGradient::gen();
        const float cx = size.w * (790.0f / 1600);
        const float cy = size.h * (465.0f / 1024);
        light->radial(cx, cy, max(size.w / 1600.0f, size.h / 1024.0f) * 970, cx, cy, 0);
        const Fill::ColorStop lightStops[] = {
            {0.0f, 48, 47, 45, 48},
            {0.45f, 48, 47, 45, 25},
            {1.0f, 48, 47, 45, 0}};
        light->colorStops(lightStops, 3);
        softbox->fill(light);
        canvas->add(softbox);
        logo = Scene::gen();
        buildLogo();
        logoScale = .5f * min(size.w * .78f / LogoWidth, size.h * .45f / LogoHeight);
        center = {size.w * .5f, size.h * .5f};
        debris = Scene::gen();
          //debris->blend(BlendMethod::Add);
        settled = Scene::gen();
        if (!buildFragments()) {
            delete debris;
            delete settled;
            delete logo;
            debris = nullptr;
            settled = nullptr;
            logo = nullptr;
            return false;
        }
        placeLogo(center);
        canvas->add(logo);
        settled->opacity(0);
        canvas->add(settled);
        debris->opacity(0);
        canvas->add(debris);
        for (auto& target : clickTargets) {
            target.shape = Shape::gen();
            target.shape->fill(0, 0, 0, 0);
            target.shape->strokeFill(235, 223, 166);
            target.shape->strokeWidth(1.2f);
            target.shape->appendCircle(0, 0, 18, 18);
            target.shape->appendCircle(0, 0, 5, 5);
            target.shape->moveTo(-23, 0);
            target.shape->lineTo(-14, 0);
            target.shape->moveTo(14, 0);
            target.shape->lineTo(23, 0);
            target.shape->moveTo(0, -23);
            target.shape->lineTo(0, -14);
            target.shape->moveTo(0, 14);
            target.shape->lineTo(0, 23);
            target.shape->opacity(0);
            canvas->add(target.shape);
        }
        canvas->add(title("ThorVG VFX Demo - Deformation", 24, float(size.h) - 20));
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
