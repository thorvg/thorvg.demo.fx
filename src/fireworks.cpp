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

constexpr float Step = 1.0f / 60.0f;
constexpr size_t TrailLength = 24;
constexpr size_t MaxParticles = 3200;
constexpr size_t MaxFireworks = 20;
constexpr int Levels = 7;

constexpr std::array<Color, 7> Colors = {{{255, 181, 65}, {255, 72, 92}, {100, 175, 255}, {105, 255, 170}, {210, 125, 255}, {255, 225, 165}, {255, 250, 230}}};

struct Star
{
    Point p;
    float radius, phase, speed, brightness;
};
struct Particle
{
    Point p, velocity;
    float age = 0, life = 0, drag = 0, gravity = 0, phase = 0;
    int color = 0;
    bool glitter = false;
    std::array<Point, TrailLength> trail{};
    size_t head = 0, count = 1;
};
struct Rocket
{
    Point p, velocity;
    float fuse, emission = 0;
    int color, style;
    size_t slot;
};
struct Cloud
{
    Shape* shape = nullptr;
    Point p{}, velocity{};
    float age = 100, life = 1, radius = 1;
    bool flash = false;
};
struct Ink
{
    Shape* trail;
    Shape* glow;
    Shape* core;
};

struct MyApp : App
{
    std::mt19937 random{std::random_device{}()};
    std::vector<Star> stars;
    std::vector<Particle> particles;
    std::vector<Rocket> rockets;
    std::array<float, MaxFireworks> fireworkUntil{};
    int emittingSlot = -1;
    std::array<Shape*, 12> starInk{};
    std::array<std::array<Ink, Levels>, Colors.size()> ink{};
    std::array<Cloud, 48> clouds{};
    struct ClickTarget
    {
        Shape* shape = nullptr;
        Point p{};
        float age = 1;
    };
    std::array<ClickTarget, 20> clickTargets{};
    size_t clickCursor = 0;
    Size extent{};
    size_t previous = 0, cloudCursor = 0;
    float accumulator = 0, time = 0, nextLaunch = 0.15f;

    MyApp() :
        App("ThorVG VFX Demo", {1600, 1024}, true) {}

    float range(float low, float high)
    {
        return std::uniform_real_distribution<float>(low, high)(random);
    }

    bool content(Canvas* canvas, const Size& size) override
    {
        extent = size;
        auto background = Shape::gen();
        background->appendRect(0, 0, size.w, size.h);
        background->fill(0, 0, 0);
        canvas->add(background);

        for (size_t i = 0; i < starInk.size(); ++i) {
            auto shape = starInk[i] = Shape::gen();
            shape->fill(195 + i * 5, 212 + i * 3, 255, 22 + i * 20);
            canvas->add(shape);
        }
        for (int i = 0; i < 750; ++i) {
            stars.push_back({{range(0, size.w), range(0, size.h)},
                             range(0.35f, 1.15f),
                             range(0, 2 * Pi),
                             range(0.5f, 2.2f),
                             range(0.2f, 1.0f)});
        }
        for (auto& cloud : clouds) {
            cloud.shape = Shape::gen();
            cloud.shape->opacity(0);
            canvas->add(cloud.shape);
        }
        // Reuse a small set of paths, batching sparks by color and brightness.
        // Broad halos render first, followed by tails and incandescent cores.
        for (int layer = 0; layer < 3; ++layer) {
            for (size_t c = 0; c < Colors.size(); ++c) {
                for (int level = 0; level < Levels; ++level) {
                    auto shape = Shape::gen();
                    const auto color = Colors[c];
                    const auto alpha = uint8_t(255.0f * (level + 1) / Levels);
                    shape->fill(0, 0, 0, 0);
                    shape->strokeCap(StrokeCap::Round);
                    if (layer == 0) {
                        ink[c][level].glow = shape;
                        shape->strokeWidth(5.0f);
                        shape->strokeFill(color.r, color.g, color.b, alpha / 9);
                    } else if (layer == 1) {
                        ink[c][level].trail = shape;
                        shape->strokeWidth(1.25f);
                        shape->strokeFill(color.r, color.g, color.b, alpha);
                    } else {
                        ink[c][level].core = shape;
                        shape->strokeWidth(1.65f);
                        shape->strokeFill((color.r + 255) / 2, (color.g + 255) / 2,
                                          (color.b + 255) / 2, alpha);
                    }
                    canvas->add(shape);
                }
            }
        }
        for (auto& target : clickTargets) {
            target.shape = Shape::gen();
            target.shape->fill(0, 0, 0, 0);
            target.shape->strokeFill(235, 223, 166);
            target.shape->strokeWidth(1.2f);
            target.shape->appendCircle(0, 0, 18, 18);
            target.shape->appendCircle(0, 0, 5, 5);
            line(target.shape, {-23, 0}, {-14, 0});
            line(target.shape, {14, 0}, {23, 0});
            line(target.shape, {0, -23}, {0, -14});
            line(target.shape, {0, 14}, {0, 23});
            target.shape->opacity(0);
            canvas->add(target.shape);
        }
        canvas->add(title("ThorVG VFX Demo - Fireworks", 20, float(size.h) - 20));
        particles.reserve(MaxParticles);
        render();
        return true;
    }

    bool keydown(Canvas*, Key key) override
    {
        if (key == Key::Escape) quit();
        return false;
    }

    void spark(Point p, Point velocity, float life, int color,
               float drag, float gravity, bool glitter = false)
    {
        if (particles.size() >= MaxParticles) return;
        Particle particle;
        particle.p = p;
        particle.velocity = velocity;
        particle.life = life;
        particle.color = color;
        particle.drag = drag;
        particle.gravity = gravity;
        particle.glitter = glitter;
        particle.phase = range(0, 2 * Pi);
        particle.trail.fill(p);
        particles.push_back(particle);
        if (emittingSlot >= 0)
            fireworkUntil[emittingSlot] = std::max(fireworkUntil[emittingSlot], time + life + Step);
    }

    void cloud(Point p, int color, bool flash, Point velocity = {})
    {
        auto& c = clouds[cloudCursor++ % clouds.size()];
        c.p = p;
        c.velocity = velocity;
        c.age = 0;
        c.life = flash ? 0.24f : range(3.0f, 5.0f);
        if (emittingSlot >= 0)
            fireworkUntil[emittingSlot] = std::max(fireworkUntil[emittingSlot], time + c.life + Step);
        c.radius = flash ? range(85, 130) : range(45, 80);
        c.flash = flash;
        auto tint = Colors[color];
        auto gradient = RadialGradient::gen();
        gradient->radial(0, 0, 1, 0, 0, 0);
        const Fill::ColorStop stops[] = {
            {0.0f, tint.r, tint.g, tint.b, uint8_t(flash ? 190 : 18)},
            {0.22f, tint.r, tint.g, tint.b, uint8_t(flash ? 70 : 13)},
            {1.0f, tint.r, tint.g, tint.b, 0}};
        gradient->colorStops(stops, 3);
        c.shape->reset();
        c.shape->appendCircle(0, 0, 1, 1);
        c.shape->fill(gradient);
    }

    void burst(const Rocket& rocket)
    {
        const bool willow = rocket.style == 1;
        const bool ring = rocket.style == 2;
        const int burstColor = willow ? 0 : rocket.color;
        cloud(rocket.p, burstColor, true);
        for (int i = 0; i < 5; ++i) {
            cloud({rocket.p.x + range(-45, 45), rocket.p.y + range(-35, 35)},
                  burstColor, false, {rocket.velocity.x * 0.15f, range(4, 9)});
        }
        const int count = willow ? 210 : 260;
        const float speed = range(190, 280);
        const float tilt = range(0.35f, 0.85f);
        const float rotation = range(0, Pi);
        for (int i = 0; i < count; ++i) {
            // Project a spherical shell so depth gives a naturally filled burst.
            const float angle = range(0, 2 * Pi);
            const float z = range(-1, 1);
            const float radius = ring ? 1.0f : std::sqrt(1 - z * z);
            const float v = speed * range(0.82f, 1.12f);
            float vx = std::cos(angle) * radius * v;
            float vy = std::sin(angle) * radius * v;
            if (ring) {
                vy *= tilt;
                const float x = vx * std::cos(rotation) - vy * std::sin(rotation);
                vy = vx * std::sin(rotation) + vy * std::cos(rotation);
                vx = x;
            }
            const int color = (!willow && i % 7 == 0) ? 5 : burstColor;
            spark(rocket.p, {vx + rocket.velocity.x * 0.15f, vy},
                  willow ? range(3.0f, 4.8f) : range(1.7f, 3.3f),
                  color, willow ? 0.48f : 0.78f, willow ? 42 : 32, i % 4 == 0);
        }
        for (int i = 0; i < 35; ++i) {
            const float angle = range(0, 2 * Pi), v = range(15, 85);
            spark(rocket.p, {std::cos(angle) * v, std::sin(angle) * v},
                  range(0.35f, 0.8f), 6, 1.2f, 25);
        }
    }

    void launch(Point target)
    {
        const auto available = std::find_if(fireworkUntil.begin(), fireworkUntil.end(),
                                            [this](float until) { return until <= time; });
        if (available == fireworkUntil.end()) return;
        const size_t slot = size_t(available - fireworkUntil.begin());
        const float flight = range(1.25f, 1.75f);
        Point start{range(extent.w * 0.18f, extent.w * 0.82f), extent.h + 12.0f};
        // Reserve through flight, then extend until the last emitted effect expires.
        fireworkUntil[slot] = time + flight + Step;
        rockets.push_back({start, {(target.x - start.x) / flight, (target.y - start.y) / flight - 95 * flight}, flight, 0, int(range(0, 6)), int(range(0, 4)), slot});
    }

    void launch()
    {
        launch({range(extent.w * 0.2f, extent.w * 0.8f),
                range(extent.h * 0.18f, extent.h * 0.46f)});
    }

    bool clickdown(Canvas* canvas, float x, float y, uint8_t) override
    {
        const Point position{std::clamp(float(x), 0.0f, float(extent.w)),
                             std::clamp(float(y), 0.0f, float(extent.h))};
        launch(position);
        auto& target = clickTargets[clickCursor++ % clickTargets.size()];
        target.p = position;
        target.age = 0;
        target.shape->transform(Matrix{1, 0, position.x, 0, 1, position.y, 0, 0, 1});
        target.shape->opacity(190);
        canvas->update();
        return true;
    }

    void simulate()
    {
        time += Step;
        nextLaunch -= Step;
        if (nextLaunch <= 0) {
            launch();
            if (range(0, 1) < 0.22f) launch();
            nextLaunch = range(0.75f, 1.45f);
        }
        for (auto& p : particles) {
            p.age += Step;
            const float damping = std::exp(-p.drag * Step);
            p.velocity.x *= damping;
            p.velocity.y = p.velocity.y * damping + p.gravity * Step;
            p.p.x += (p.velocity.x + 5.0f) * Step;
            p.p.y += p.velocity.y * Step;
            p.head = (p.head + 1) % TrailLength;
            p.trail[p.head] = p.p;
            p.count = std::min(p.count + 1, TrailLength);
        }
        particles.erase(std::remove_if(particles.begin(), particles.end(),
                                       [this](const Particle& p) { return p.age >= p.life || p.p.y > extent.h + 60; }),
                        particles.end());
        for (auto& rocket : rockets) {
            emittingSlot = int(rocket.slot);
            // Integrate only to the fuse endpoint so the burst hits its target.
            const float dt = std::min(Step, rocket.fuse);
            rocket.fuse -= dt;
            rocket.p.x += rocket.velocity.x * dt;
            rocket.p.y += rocket.velocity.y * dt + 95 * dt * dt;
            rocket.velocity.y += 190 * dt;
            rocket.emission += dt;
            while (rocket.emission >= 0.008f) {
                rocket.emission -= 0.008f;
                spark(rocket.p, {range(-25, 25), range(25, 85)},
                      range(0.2f, 0.65f), rocket.style == 1 ? 0 : rocket.color, 1.8f, 45);
            }
            if (rocket.fuse <= 0) burst(rocket);
        }
        emittingSlot = -1;
        rockets.erase(std::remove_if(rockets.begin(), rockets.end(),
                                     [](const Rocket& r) { return r.fuse <= 0; }),
                      rockets.end());
        for (auto& c : clouds) {
            if (c.age >= c.life) continue;
            c.age += Step;
            if (!c.flash) {
                // Follow the burst's drift and settle with its falling embers.
                const float damping = std::exp(-0.48f * Step);
                c.velocity.x *= damping;
                c.velocity.y = c.velocity.y * damping + 18.0f * Step;
                c.p.x += (c.velocity.x + 5.0f) * Step;
                c.p.y += c.velocity.y * Step;
            }
        }
    }

    static void line(Shape* shape, Point a, Point b)
    {
        shape->moveTo(a.x, a.y);
        shape->lineTo(b.x, b.y);
    }

    void render()
    {
        for (auto shape : starInk)
            shape->reset();
        for (const auto& star : stars) {
            const float wave = 0.5f + 0.5f * std::sin(time * star.speed + star.phase);
            const float brightness = star.brightness * (0.3f + 0.7f * wave * wave);
            const int level = std::clamp(int(brightness * 11), 0, 11);
            starInk[level]->appendCircle(star.p.x, star.p.y, star.radius, star.radius);
            if (star.radius > 1.02f && level > 7) {
                starInk[level / 3]->appendRect(star.p.x - 3, star.p.y - 0.3f, 6, 0.6f);
                starInk[level / 3]->appendRect(star.p.x - 0.3f, star.p.y - 3, 0.6f, 6);
            }
        }
        for (auto& c : clouds) {
            if (c.age >= c.life) {
                c.shape->opacity(0);
                continue;
            }
            const float progress = c.age / c.life;
            // The afterglow spreads quickly, then slows as it dissipates.
            const float spread = progress * (2.0f - progress);
            const float radius = c.radius * 1.875f * (c.flash ? 1 + progress : (1 + spread * 3.0f) * 1.25f);
            const Matrix matrix{radius, 0, c.p.x, 0, radius, c.p.y, 0, 0, 1};
            c.shape->transform(matrix);
            const float fade = c.flash ? (1 - progress) * (1 - progress)
                                       : 1 - progress * progress * (3 - 2 * progress);
            c.shape->opacity(uint8_t(255 * fade * 0.375f));
        }
        for (auto& color : ink) {
            for (auto& paths : color) {
                paths.trail->reset();
                paths.glow->reset();
                paths.core->reset();
            }
        }
        for (const auto& p : particles) {
            const float life = p.age / p.life;
            float brightness = std::pow(1 - life, 0.65f);
            if (p.glitter && life > 0.45f) {
                brightness *= 0.3f + 0.7f * std::pow(std::sin(time * 24 + p.phase), 2);
            }
            // Keep the burst hue consistent with its afterglow while fading.
            const int color = p.color;
            for (size_t j = 1; j < p.count; ++j) {
                const float tail = 1.0f - float(j) / p.count;
                const float alpha = brightness * tail * tail;
                if (alpha < 0.025f) continue;
                const int level = std::clamp(int(alpha * Levels), 0, Levels - 1);
                auto a = p.trail[(p.head + TrailLength - j) % TrailLength];
                auto b = p.trail[(p.head + TrailLength - j + 1) % TrailLength];
                line(ink[color][level].trail, a, b);
                if (j < 5) line(ink[color][level].glow, a, b);
            }
            const int level = std::clamp(int(brightness * Levels), 0, Levels - 1);
            line(ink[color][level].core, p.p, {p.p.x + 0.25f, p.p.y + 0.35f});
        }
        for (const auto& r : rockets) {
            line(ink[5][6].glow, r.p, {r.p.x - r.velocity.x * 0.025f, r.p.y - r.velocity.y * 0.025f});
            line(ink[6][6].core, r.p, {r.p.x - r.velocity.x * 0.012f, r.p.y - r.velocity.y * 0.012f});
        }
    }

    bool update(Canvas* canvas, size_t elapsed) override
    {
        if (elapsed - previous < 16) return false;
        // Click feedback fades over 0.5 seconds, independently of physics catch-up.
        const float clickDt = float(elapsed - previous) * 0.001f;
        for (auto& target : clickTargets) {
            target.age = std::min(1.0f, target.age + clickDt / 0.5f);
            const float scale = 1 + 0.2f * target.age;
            target.shape->transform(Matrix{scale, 0, target.p.x, 0, scale, target.p.y, 0, 0, 1});
            target.shape->opacity(uint8_t(190 * (1 - target.age)));
        }
        // Bound catch-up after pauses; fixed steps keep physics and tails stable.
        accumulator += std::min(float(elapsed - previous) / 1000.0f, 0.1f);
        previous = elapsed;
        while (accumulator >= Step) {
            simulate();
            accumulator -= Step;
        }
        render();
        canvas->update();
        return true;
    }
};

int main(int argc, char** argv)
{
    Initializer::init(4);
    run(new MyApp, engine(argc, argv), EngineOption::None);
    Initializer::term();
    return 0;
}