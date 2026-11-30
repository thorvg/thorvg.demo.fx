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
    struct Dust
    {
        Shape* paint;
        float x, y, speed, radius, phase, depth, brightness;
        float twinkleSpeed = 0;
        Point velocity{0, 0};
    };
    vector<Dust> dust;
    Scene* beam = nullptr;
    mt19937 random{2026};
    size_t previous = 0;
    float beamAngle = 0.53f;
    float windowWidth = 1600, windowHeight = 1024;

    float range(float low, float high)
    {
        return uniform_real_distribution<float>(low, high)(random);
    }

    void recycleDust(Dust& d, float c, float s, float sourceX, float sourceY)
    {
        // Feed the opposite viewport edges; randomize the entry to avoid converging lanes.
        const float sideWeight = abs(c) * 1184;
        const float verticalWeight = abs(s) * 1760;
        if (range(0, sideWeight + verticalWeight) < sideWeight) {
            d.x = c >= 0 ? 1780 : 20;
            d.y = range(20, 1204);
        } else {
            d.x = range(20, 1780);
            d.y = s >= 0 ? 1204 : 20;
        }
        const float dx = sourceX - (d.x - 100), dy = sourceY - (d.y - 100);
        const float distance = max(1.0f, hypot(dx, dy));
        d.velocity = {dx / distance * d.speed * 13.6f, dy / distance * d.speed * 13.6f};
    }

    void animate(float time, float dt = 0)
    {
        const float c = cos(beamAngle), s = sin(beamAngle);
        // Keep the source outside the viewport and the beam axis through its center.
        const float sourceX = 800 - 1100 * c, sourceY = 512 - 1100 * s;
        const Matrix lightTransform{c, -s, sourceX, s, c, sourceY, 0, 0, 1};
        beam->transform(lightTransform);
        beam->opacity(uint8_t(240 + 10 * sin(time * 0.21f)));
        for (auto& d : dust) {
            // Steer toward the source without repositioning dust when the light rotates.
            const float toX = sourceX - (d.x - 100);
            const float toY = sourceY - (d.y - 100);
            const float distance = max(1.0f, hypot(toX, toY));
            const float follow = 1 - exp(-2.5f * dt);
            const float proximity = clamp(1 - distance / 1800.0f, 0.0f, 1.0f);
            const float suction = 1 + 3.2f * proximity * proximity;
            const float speed = d.speed * 13.6f * suction;
            d.velocity.x += (toX / distance * speed - d.velocity.x) * follow;
            d.velocity.y += (toY / distance * speed - d.velocity.y) * follow;
            d.x += d.velocity.x * dt;
            d.y += d.velocity.y * dt;
            // Replace absorbed or offscreen grains with a fresh, continuous incoming flow.
            if (dt > 0 && (distance < 100 || d.x < 20 || d.x > 1780 || d.y < 20 || d.y > 1204))
                recycleDust(d, c, s, sourceX, sourceY);
            const float x = d.x - 100 + 7 * sin(time * (0.19f + d.depth * 0.07f) + d.phase);
            const float y = d.y - 100 + 4 * sin(time * 0.31f + d.phase * 1.7f);
            const float dx = x - sourceX, dy = y - sourceY;
            const float along = dx * c + dy * s;
            const float across = -dx * s + dy * c;
            const float width = 50 + 0.30f * max(0.0f, along);
            const float illumination = along < 0 ? 0 : exp(-pow(across / width, 2) * 2.2f) * exp(-pow(along / 2400, 4));
            const float glint = 0.75f + 0.25f * pow(0.5f + 0.5f * sin(time * 0.85f + d.phase), 3);
            // Sparse, independent highlights as individual dust grains catch the light.
            const float twinkle = d.twinkleSpeed > 0 ? pow(0.5f + 0.5f * sin(time * d.twinkleSpeed + d.phase), 24) : 0;
            float brightness = min(255.0f, glint * d.brightness + 210 * twinkle);
            if (d.depth < 2) {
                // Brighten toward the inlet while retaining the beam's lateral falloff.
                const float approach = clamp(1 - hypot(dx, dy) / 1400.0f, 0.0f, 1.0f);
                const float lightGain = approach * approach * (3 - 2 * approach);
                brightness += (255 - brightness) * 0.85f * lightGain;
            }
            d.paint->opacity(uint8_t(clamp(illumination * brightness, 0.0f, 255.0f)));
            const float flutter = (1 + 0.06f * sin(time * 1.3f + d.phase)) * (1 + 0.1f * twinkle);
            const float tilt = d.phase + time * 0.12f;
            const float ct = cos(tilt), st = sin(tilt);
            const float radius = d.radius * flutter;
            const Matrix transform{ct * radius, -st * radius * 0.94f, x,
                                   st * radius, ct * radius * 0.94f, y, 0, 0, 1};
            d.paint->transform(transform);
        }
    }

    void buildBeam(Canvas* canvas, const App::Size& size)
    {
        auto scene = Scene::gen();
        const Matrix fit{size.w / 1600.0f, 0, 0, 0, size.h / 1024.0f, 0, 0, 0, 1};
        scene->transform(fit);
        canvas->add(scene);
        auto background = Shape::gen();
        background->appendRect(0, 0, 1600, 1024);
        background->fill(0, 0, 0);
        scene->add(background);
        // Nested tapered shafts soften the angular edge while widening with distance.
        beam = Scene::gen();
        scene->add(beam);
        beam->add(SceneEffect::GaussianBlur, 9.0, 0, 0, 30);
        constexpr float length = 2600;
        auto shafts = Scene::gen();
        beam->add(shafts);
        auto fade = Shape::gen();
        fade->appendRect(0, -1200, length, 2400);
        auto falloff = LinearGradient::gen();
        falloff->linear(0, 0, length, 0);
        const Fill::ColorStop fadeStops[] = {
            {0, 255, 255, 255, 255}, {0.25f, 255, 255, 255, 245}, {0.60f, 255, 255, 255, 145}, {1, 255, 255, 255, 0}};
        falloff->colorStops(fadeStops, 4);
        fade->fill(falloff);
        shafts->mask(fade, MaskMethod::Alpha);
        for (int i = 0; i < 28; ++i) {
            const float spread = 0.18f + i * 0.042f;
            const float nearWidth = 50 * spread;
            const float farWidth = (50 + length * 0.30f) * spread;
            auto shaft = Shape::gen();
            shaft->moveTo(0, -nearWidth);
            shaft->lineTo(length, -farWidth);
            shaft->lineTo(length, farWidth);
            shaft->lineTo(0, nearWidth);
            shaft->close();
            shaft->fill(180, 180, 175, 3);
            shafts->add(shaft);
        }
        dust.reserve(720);
        // Mostly fine, focused grains with sparse, round out-of-focus motes.
        for (int layer = 0; layer < 3; ++layer) {
            auto particles = Scene::gen();
            scene->add(particles);
            if (layer == 1) particles->add(SceneEffect::GaussianBlur, 1.1, 0, 0, 30);
            if (layer == 2) particles->add(SceneEffect::GaussianBlur, 10.2, 0, 0, 30);
            const int count = layer == 0 ? 520 : (layer == 1 ? 165 : 35);
            for (int i = 0; i < count; ++i) {
                auto paint = Shape::gen();
                paint->appendCircle(0, 0, 1, 1);
                if (layer == 2) {
                    auto gradient = RadialGradient::gen();
                    gradient->radial(0, 0, 1, 0, 0, 0);
                    const Fill::ColorStop stops[] = {
                        {0, 225, 224, 216, 225}, {0.35f, 223, 224, 218, 180}, {0.7f, 217, 221, 217, 60}, {1, 217, 221, 217, 0}};
                    gradient->colorStops(stops, 4);
                    paint->fill(gradient);
                } else paint->fill(222, 224, 218);
                particles->add(paint);
                const float radius = layer == 0 ? range(0.65f, 1.65f) : (layer == 1 ? range(1.8f, 3.5f) : range(3.0f, 8.0f));
                const float brightness = layer == 2 ? range(65, 140) : range(90, 225);
                dust.push_back({paint, range(0, 1800), range(0, 1224), range(5, 13) * (1 + layer * 0.45f),
                                radius, range(0, Pi * 2), float(layer), brightness});
                if (i % 6 == 0 && layer < 2)
                    dust.back().twinkleSpeed = 0.9f + 1.1f * dust.back().phase / (2 * Pi);
            }
        }
        animate(0);
    }

    MyApp() :
        App("ThorVG VFX Demo", {1600, 1024}, true) {}

    bool content(Canvas* canvas, const App::Size& size) override
    {
        windowWidth = float(size.w);
        windowHeight = float(size.h);
        buildBeam(canvas, size);
        canvas->add(title("ThorVG VFX Demo - Dust", 20, float(size.h) - 20, 180, 185, 195));

        return true;
    }

    bool motion(Canvas*, float x, float y) override
    {
        const float dx = 800 - float(x) * 1600 / windowWidth;
        const float dy = 512 - float(y) * 1024 / windowHeight;
        // The cursor side is the source; at the center keep the last direction.
        if (dx * dx + dy * dy > 16) beamAngle = atan2(dy, dx);
        return false;
    }

    bool update(Canvas* canvas, size_t elapsed) override
    {
        if (elapsed - previous < 16) return false;
        const float dt = min(float(elapsed - previous) * 0.001f, 0.05f);
        previous = elapsed;
        animate(elapsed * 0.001f, dt);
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