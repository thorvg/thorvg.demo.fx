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

// Small impulse solver for the demo's circles and oriented boxes (pixel units).
namespace explosion
{
constexpr float BallBounceScale = 1.125f;
struct Vec
{
    float x = 0, y = 0;
    Vec operator+(Vec b) const { return {x + b.x, y + b.y}; }
    Vec operator-(Vec b) const { return {x - b.x, y - b.y}; }
    Vec operator*(float s) const { return {x * s, y * s}; }
};
inline float dot(Vec a, Vec b)
{
    return a.x * b.x + a.y * b.y;
}
inline float cross(Vec a, Vec b)
{
    return a.x * b.y - a.y * b.x;
}
inline Vec spin(float w, Vec r)
{
    return {-w * r.y, w * r.x};
}
inline Vec rotate(Vec p, float a)
{
    return {cos(a) * p.x - sin(a) * p.y, sin(a) * p.x + cos(a) * p.y};
}
struct Body
{
    Vec p, v, half;
    float radius = 0, angle = 0, omega = 0;
    float inverseMass = 0, inverseInertia = 0, bounce = 0.2f, friction = 0.6f;
    unsigned id = 0;
    bool debris = false;
    bool ball = false;
    void mass(float m)
    {
        inverseMass = 1 / m;
        inverseInertia = radius > 0 ? 2 / (m * radius * radius) : 3 / (m * (half.x * half.x + half.y * half.y));
    }
    Vec local(Vec q) const { return rotate(q - p, -angle); }
    Vec world(Vec q) const { return p + rotate(q, angle); }
    Vec closest(Vec q) const
    {
        if (radius > 0) {
            Vec d = q - p;
            float len = hypot(d.x, d.y);
            return len <= radius ? q : p + d * (radius / len);
        }
        Vec l = local(q);
        return world({clamp(l.x, -half.x, half.x), clamp(l.y, -half.y, half.y)});
    }
    void impulse(Vec j, Vec at)
    {
        v = v + j * inverseMass;
        omega += cross(at - p, j) * inverseInertia;
    }
};
struct Contact
{
    Body *a, *b;
    Vec normal;
    array<Vec, 2> points;
    array<float, 2> normalImpulse{}, tangentImpulse{}, rebound{};
    float depth = 0;
    int count = 0;
};
inline float extent(const Body& b, Vec axis)
{
    return b.radius > 0 ? b.radius : abs(dot(rotate({1, 0}, b.angle), axis)) * b.half.x + abs(dot(rotate({0, 1}, b.angle), axis)) * b.half.y;
}
inline bool collide(Body& a, Body& b, Contact& c)
{
    c.a = &a;
    c.b = &b;
    if (a.radius > 0 && b.radius > 0) {
        Vec d = b.p - a.p;
        float len = hypot(d.x, d.y);
        c.depth = a.radius + b.radius - len;
        if (c.depth <= 0) return false;
        c.normal = len > 0.001f ? d * (1 / len) : Vec{1, 0};
        c.points[0] = a.p + c.normal * (a.radius - c.depth * 0.5f);
        c.count = 1;
    } else if (a.radius > 0 || b.radius > 0) {
        Body& ball = a.radius > 0 ? a : b;
        Body& box = a.radius > 0 ? b : a;
        Vec q = box.closest(ball.p), d = ball.p - q;
        float len = hypot(d.x, d.y);
        Vec n;
        if (len > 0.001f) {
            n = d * (1 / len);
            c.depth = ball.radius - len;
        } else {
            Vec l = box.local(ball.p);
            float dx = box.half.x - abs(l.x), dy = box.half.y - abs(l.y);
            Vec localNormal = dx < dy ? Vec{l.x >= 0 ? 1.0f : -1.0f, 0} : Vec{0, l.y >= 0 ? 1.0f : -1.0f};
            n = rotate(localNormal, box.angle);
            c.depth = ball.radius + min(dx, dy);
            q = ball.p + n * min(dx, dy);
        }
        if (c.depth <= 0) return false;
        c.normal = a.radius > 0 ? n * -1 : n;
        c.points[0] = q;
        c.count = 1;
    } else {
        c.depth = 1e9f;
        for (Vec axis : {rotate({1, 0}, a.angle), rotate({0, 1}, a.angle), rotate({1, 0}, b.angle), rotate({0, 1}, b.angle)}) {
            float overlap = extent(a, axis) + extent(b, axis) - abs(dot(b.p - a.p, axis));
            if (overlap <= 0) return false;
            if (overlap < c.depth) {
                c.depth = overlap;
                c.normal = dot(b.p - a.p, axis) >= 0 ? axis : axis * -1;
            }
        }
        // Clip the intersection polygon and retain its two tangent extremes.
        vector<Vec> poly;
        for (Vec v : {Vec{-a.half.x, -a.half.y}, Vec{a.half.x, -a.half.y}, Vec{a.half.x, a.half.y}, Vec{-a.half.x, a.half.y}})
            poly.push_back(a.world(v));
        for (Vec n : {Vec{1, 0}, Vec{-1, 0}, Vec{0, 1}, Vec{0, -1}}) {
            vector<Vec> clipped;
            float limit = n.x != 0 ? b.half.x : b.half.y;
            for (size_t i = 0; i < poly.size(); ++i) {
                Vec p = poly[i], q = poly[(i + 1) % poly.size()];
                float dp = dot(b.local(p), n) - limit, dq = dot(b.local(q), n) - limit;
                if (dp <= 0) clipped.push_back(p);
                if ((dp < 0 && dq > 0) || (dp > 0 && dq < 0)) clipped.push_back(p + (q - p) * (dp / (dp - dq)));
            }
            poly = std::move(clipped);
        }
        if (poly.empty()) return false;
        Vec tangent{-c.normal.y, c.normal.x};
        Vec lo = poly[0], hi = poly[0];
        for (Vec p : poly) {
            if (dot(p, tangent) < dot(lo, tangent)) lo = p;
            if (dot(p, tangent) > dot(hi, tangent)) hi = p;
        }
        float plane = (dot(a.p, c.normal) + extent(a, c.normal) + dot(b.p, c.normal) - extent(b, c.normal)) * 0.5f;
        c.points[0] = lo + c.normal * (plane - dot(lo, c.normal));
        c.points[1] = hi + c.normal * (plane - dot(hi, c.normal));
        c.count = dot(hi - lo, tangent) > 1 ? 2 : 1;
    }
    const bool ballPair = a.ball && b.ball;
    const float bounceThreshold = ballPair ? 12.0f : 80.0f;
    const float restitution = ballPair ? min(0.98f * BallBounceScale, max(a.bounce, b.bounce) + 0.12f * BallBounceScale) : max(a.bounce, b.bounce);
    for (int i = 0; i < c.count; ++i) {
        Vec va = a.v + spin(a.omega, c.points[i] - a.p), vb = b.v + spin(b.omega, c.points[i] - b.p);
        float speed = dot(vb - va, c.normal);
        c.rebound[i] = speed < -bounceThreshold ? -speed * restitution : 0;
    }
    return true;
}
inline void solve(Contact& c)
{
    Body& a = *c.a;
    Body& b = *c.b;
    Vec tangent{-c.normal.y, c.normal.x};
    for (int i = 0; i < c.count; ++i) {
        Vec ra = c.points[i] - a.p, rb = c.points[i] - b.p;
        auto effective = [&](Vec n) {
            return a.inverseMass + b.inverseMass + pow(cross(ra, n), 2) * a.inverseInertia + pow(cross(rb, n), 2) * b.inverseInertia;
        };
        auto speed = [&]() {
            return b.v + spin(b.omega, rb) - a.v - spin(a.omega, ra);
        };
        float j = (c.rebound[i] - dot(speed(), c.normal)) / effective(c.normal);
        float old = c.normalImpulse[i];
        c.normalImpulse[i] = max(0.0f, old + j);
        j = c.normalImpulse[i] - old;
        a.impulse(c.normal * -j, c.points[i]);
        b.impulse(c.normal * j, c.points[i]);
        float friction = sqrt(a.friction * b.friction) * c.normalImpulse[i];
        float jt = -dot(speed(), tangent) / effective(tangent);
        old = c.tangentImpulse[i];
        c.tangentImpulse[i] = clamp(old + jt, -friction, friction);
        jt = c.tangentImpulse[i] - old;
        a.impulse(tangent * -jt, c.points[i]);
        b.impulse(tangent * jt, c.points[i]);
    }
}
struct Solver
{
    struct Cached
    {
        unsigned a, b;
        Vec normal, localPoint;
        float normalImpulse, tangentImpulse;
    };
    vector<Cached> cache;
    void step(vector<Body*>& bodies, array<Body, 4>& walls, float dt)
    {
        for (auto b : bodies) {
            b->v.y += 1000 * dt;
            b->v = b->v * exp(-0.12f * dt);
            b->omega *= exp(-0.3f * dt);
            b->p = b->p + b->v * dt;
            b->angle += b->omega * dt;
        }
        vector<Contact> contacts;
        for (size_t i = 0; i < bodies.size(); ++i) {
            for (size_t j = i + 1; j < bodies.size(); ++j) {
                auto& a = *bodies[i];
                auto& b = *bodies[j];
                if (a.debris && b.debris) continue;
                const float ra = a.radius > 0 ? a.radius : hypot(a.half.x, a.half.y);
                const float rb = b.radius > 0 ? b.radius : hypot(b.half.x, b.half.y);
                if (abs(a.p.x - b.p.x) > ra + rb || abs(a.p.y - b.p.y) > ra + rb) continue;
                Contact c{};
                if (collide(a, b, c)) contacts.push_back(c);
            }
            for (auto& wall : walls) {
                Contact c{};
                if (collide(*bodies[i], wall, c)) contacts.push_back(c);
            }
        }
        // Reuse last substep's support impulses so heavy-on-light stacks converge.
        for (auto& c : contacts)
            for (int i = 0; i < c.count; ++i) {
                Vec local = c.a->local(c.points[i]);
                for (const auto& old : cache) {
                    Vec delta = local - old.localPoint;
                    if (old.a != c.a->id || old.b != c.b->id || dot(old.normal, c.normal) < 0.98f || dot(delta, delta) > 16) continue;
                    c.normalImpulse[i] = old.normalImpulse;
                    c.tangentImpulse[i] = old.tangentImpulse;
                    Vec j = c.normal * old.normalImpulse + Vec{-c.normal.y, c.normal.x} * old.tangentImpulse;
                    c.a->impulse(j * -1, c.points[i]);
                    c.b->impulse(j, c.points[i]);
                    break;
                }
            }
        for (int iteration = 0; iteration < 32; ++iteration)
            for (auto& c : contacts)
                solve(c);
        cache.clear();
        for (const auto& c : contacts)
            for (int i = 0; i < c.count; ++i)
                cache.push_back({c.a->id, c.b->id, c.normal, c.a->local(c.points[i]), c.normalImpulse[i], c.tangentImpulse[i]});
        // Separate interpenetration without injecting kinetic energy into resting stacks.
        for (auto& c : contacts) {
            float correction = max(c.depth - 0.15f, 0.0f) * 0.65f / (c.a->inverseMass + c.b->inverseMass);
            c.a->p = c.a->p - c.normal * (correction * c.a->inverseMass);
            c.b->p = c.b->p + c.normal * (correction * c.b->inverseMass);
        }
    }
};
}  // namespace explosion

struct MyApp : toolkit::App
{
    static constexpr float FloorY = 864;
    struct Crate
    {
        Scene* scene;
        float x, y, width, height;
    };
    array<Crate, 9> crates{};
    mt19937 random{std::random_device{}()};
    static constexpr float ObjectScale = 0.81f;
    static constexpr float BombRadius = 64 * 0.8f * ObjectScale;
    enum class Item
    {
        Wood,
        Box,
        Ball,
        Bomb
    };
    Item selected = Item::Bomb;
    struct Spawn
    {
        Point p;
        Item item;
        int variant;
    };
    vector<Spawn> pendingItems;
    array<Shape*, 4> buttons{};
    bool selectionDirty = false;
    static constexpr float MenuX = 1248, MenuY = 48, MenuPitch = 80, MenuSize = 72;
    Point shakeOffset{};
    struct Prop
    {
        explosion::Body body;
        Scene* scene;
        Shape* shadow = nullptr;
        bool wooden = false;
        float blastImpulse = 0;
    };
    vector<Prop> props;
    static constexpr float WoodBreakImpulse = 480;
    static constexpr size_t FragmentLifetime = 5000;
    static constexpr size_t MaxFragments = 200;
    static constexpr bool FadeFragments = false;
    struct Fragment
    {
        explosion::Body body;
        Scene* scene;
        Shape* shadow;
        size_t born;
    };
    vector<Fragment> fragments;
    array<explosion::Body, 4> walls{};
    unsigned nextBodyId = 1;
    explosion::Solver physics;
    static constexpr size_t MaxBombs = 5;
    struct Ember
    {
        Shape* shape;
        Point p{}, velocity{};
        float age = 0, lifetime = 0, radius = 1;
    };
    struct Bomb
    {
        Scene* scene;
        Shape *shadow, *fuse, *spark, *sparkCore;
        explosion::Body body;
        size_t born;
        Scene* embers = nullptr;
        array<Ember, 8> particles{};
        size_t particleTime = 0;
    };
    struct Puff
    {
        Shape* shape;
        Point direction;
        float radius, speed, delay, lifetime, spin, phase;
    };
    struct Blast
    {
        Scene* scene;
        Shape* flash;
        Point p;
        size_t born;
        vector<Puff> puffs;
        vector<unsigned> touched;
    };
    vector<Bomb> bombs;
    vector<Blast> blasts;
    Scene *propLayer = nullptr, *world = nullptr, *bombLayer = nullptr, *smokeLayer = nullptr, *shadowLayer = nullptr;
    float scaleX = 1, scaleY = 1;
    size_t previous = 0, shakeStart = 0;
    bool shaking = false;

    float range(float low, float high)
    {
        return uniform_real_distribution<float>(low, high)(random);
    }

    Shape* rect(Scene* scene, float x, float y, float w, float h, Color color, float outline = 0, float radius = 0)
    {
        auto shape = Shape::gen();
        shape->appendRect(x, y, w, h, radius, radius);
        shape->fill(color.r, color.g, color.b);
        if (outline > 0) {
            shape->strokeWidth(outline);
            shape->strokeFill(103, 72, 40);
            shape->strokeJoin(StrokeJoin::Round);
        }
        scene->add(shape);
        return shape;
    }

    Shape* stroke(Scene* scene, float width, Color color)
    {
        auto shape = Shape::gen();
        shape->fill(0, 0, 0, 0);
        shape->strokeWidth(width);
        shape->strokeFill(color.r, color.g, color.b);
        shape->strokeCap(StrokeCap::Round);
        shape->strokeJoin(StrokeJoin::Round);
        scene->add(shape);
        return shape;
    }

    void makeCrate(Scene* parent, Crate& crate, bool physical = true)
    {
        const float w = crate.width, h = crate.height;
        auto scene = crate.scene = Scene::gen();
        scene->translate(crate.x, crate.y);
        parent->add(scene);
        const uint8_t variation = uint8_t(range(0, 10));
        rect(scene, 0, 0, w, h, {uint8_t(162 + variation), uint8_t(113 + variation), 62}, 3, 3);
        // Broad wooden planks inside a simple frame.
        rect(scene, 12, 12, w - 24, (h - 24) / 3, {181, 131, 76});
        rect(scene, 12, h * 0.5f, w - 24, h * 0.5f - 12, {170, 119, 67});
        auto joints = stroke(scene, 2, {119, 82, 44});
        for (int i = 1; i < 3; ++i) {
            const float y = 12 + (h - 24) * i / 3;
            joints->moveTo(11, y);
            joints->cubicTo(w * 0.35f, y + 1, w * 0.7f, y - 1, w - 11, y);
        }
        rect(scene, 1, 1, 12, h - 2, {191, 144, 86}, 2, 2);
        rect(scene, w - 13, 1, 12, h - 2, {166, 116, 64}, 2, 2);
        rect(scene, 1, 1, w - 2, 12, {202, 155, 96}, 2, 2);
        rect(scene, 1, h - 13, w - 2, 12, {182, 131, 75}, 2, 2);
        auto nails = Shape::gen();
        for (float x : {7.0f, w - 7}) {
            for (float y : {7.0f, h - 7})
                nails->appendCircle(x, y, 1.6f, 1.6f);
        }
        nails->fill(111, 79, 45);
        scene->add(nails);
        if (physical) addCrateBody(crate, true);
    }

    void makeStarCrate(Scene* parent, Crate& crate, bool physical = true)
    {
        auto scene = crate.scene = Scene::gen();
        scene->translate(crate.x, crate.y);
        parent->add(scene);
        rect(scene, 0, 0, crate.width, crate.height, {126, 157, 171}, 3, 2);
        auto pattern = Scene::gen();
        auto clip = Shape::gen();
        clip->appendRect(0, 0, crate.width, crate.height, 2, 2);
        clip->fill(255, 255, 255);
        pattern->clip(clip);
        scene->add(pattern);
        const float cx = crate.width * 0.51f, cy = crate.height * 0.5f;
        // Coral rays radiate from a cream star, like the painted reference prop.
        for (int i = 0; i < 5; ++i) {
            const float angle = -Pi * 0.65f + i * 2 * Pi / 5;
            const float c = cos(angle), t = sin(angle);
            auto ray = Shape::gen();
            ray->moveTo(cx + c * 14 - t * 6, cy + t * 14 + c * 6);
            ray->lineTo(cx + c * 110 - t * 17, cy + t * 110 + c * 17);
            ray->lineTo(cx + c * 110 + t * 17, cy + t * 110 - c * 17);
            ray->lineTo(cx + c * 14 + t * 6, cy + t * 14 - c * 6);
            ray->close();
            ray->fill(194, 111, 80);
            ray->strokeFill(115, 73, 45);
            ray->strokeWidth(3);
            ray->strokeJoin(StrokeJoin::Round);
            pattern->add(ray);
        }
        auto star = Shape::gen();
        for (int i = 0; i < 10; ++i) {
            const float angle = -Pi * 0.65f + i * Pi / 5;
            const float radius = i % 2 ? 12.5f : 25.0f;
            const Point p{cx + radius * cos(angle), cy + radius * sin(angle)};
            if (i == 0) star->moveTo(p.x, p.y);
            else star->lineTo(p.x, p.y);
        }
        star->close();
        star->fill(242, 211, 155);
        star->strokeWidth(4);
        star->strokeFill(117, 75, 44);
        star->strokeJoin(StrokeJoin::Round);
        pattern->add(star);
        auto border = stroke(scene, 3, {103, 72, 40});
        border->appendRect(0, 0, crate.width, crate.height, 2, 2);
        if (physical) addCrateBody(crate, false);
    }

    Shape* makeShadow(uint8_t alpha = 150)
    {
        auto shadow = Shape::gen();
        shadow->appendCircle(0, 0, 1, 1);
        auto fill = RadialGradient::gen();
        fill->radial(0, 0, 1, 0, 0, 0);
        const Fill::ColorStop stops[] = {
            {0, 105, 73, 39, alpha},
            {0.4f, 105, 73, 39, uint8_t(alpha * 0.85f)},
            {0.75f, 105, 73, 39, uint8_t(alpha * 0.35f)},
            {1, 105, 73, 39, 0}};
        fill->colorStops(stops, 4);
        shadow->fill(fill);
        shadowLayer->add(shadow);
        return shadow;
    }

    void addCrateBody(const Crate& crate, bool wooden)
    {
        explosion::Body body;
        body.p = {crate.x + crate.width * ObjectScale / 2, crate.y + crate.height * ObjectScale / 2};
        body.half = {crate.width * ObjectScale / 2, crate.height * ObjectScale / 2};
        body.mass(0.7f);
        body.bounce = 0.16f;
        body.friction = 0.65f;
        body.id = nextBodyId++;
        auto shadow = makeShadow();
        props.push_back({body, crate.scene, shadow, wooden});
    }

    Scene* makeWheel(Scene* parent, float x, float radius, Color dark, Color light, Color hub, float phase, float bounce, bool physical = true)
    {
        Shape* shadow = nullptr;
        if (physical) {
            shadow = makeShadow();
            shadow->transform(Matrix{radius * 0.38f, 0, x, 0, 5, FloorY + 3, 0, 0, 1});
        }
        auto scene = Scene::gen();
        const float c = cos(phase), s = sin(phase);
        scene->transform(Matrix{radius * c, -radius * s, x,
                                radius * s, radius * c, FloorY - radius, 0, 0, 1});
        parent->add(scene);
        auto disk = Shape::gen();
        disk->appendCircle(0, 0, 1, 1);
        disk->fill(dark.r, dark.g, dark.b);
        scene->add(disk);
        for (int i = 0; i < 3; ++i) {
            auto blade = Shape::gen();
            // Twisted radial sectors leave equally broad dark and light swirls.
            for (int step = 0; step <= 32; ++step) {
                const float r = 0.1f + 0.9f * step / 32;
                const float angle = 1.8f * (1 - r);
                if (step == 0) blade->moveTo(r * cos(angle), r * sin(angle));
                else blade->lineTo(r * cos(angle), r * sin(angle));
            }
            for (int step = 1; step <= 16; ++step) {
                const float angle = Pi / 3 * step / 16;
                blade->lineTo(cos(angle), sin(angle));
            }
            for (int step = 32; step >= 0; --step) {
                const float r = 0.1f + 0.9f * step / 32;
                const float angle = Pi / 3 + 1.8f * (1 - r);
                blade->lineTo(r * cos(angle), r * sin(angle));
            }
            blade->close();
            blade->fill(light.r, light.g, light.b);
            blade->rotate(i * 120.0f);
            scene->add(blade);
        }
        auto rim = stroke(scene, 3.0f / radius, {105, 77, 44});
        rim->appendCircle(0, 0, 1, 1);
        auto center = Shape::gen();
        center->appendCircle(0, 0, 0.24f, 0.24f);
        center->fill(hub.r, hub.g, hub.b);
        center->strokeWidth(2.0f / radius);
        center->strokeFill(115, 87, 51);
        scene->add(center);
        if (!physical) return scene;
        explosion::Body body;
        body.p = {x, FloorY - radius};
        body.radius = radius;
        body.angle = phase;
        body.mass(2.0f);
        body.bounce = bounce * explosion::BallBounceScale;
        body.ball = true;
        body.friction = 0.48f;
        body.id = nextBodyId++;
        props.push_back({body, scene, shadow});
        return scene;
    }

    void buildRoom(Canvas* canvas, const App::Size& size)
    {
        // Thick static boundaries keep all intact bodies inside the cardboard stage.
        walls[0].p = {800, FloorY + 500};
        walls[0].half = {2000, 500};
        walls[1].p = {-335, 512};
        walls[1].half = {500, 2000};
        walls[2].p = {1935, 512};
        walls[2].half = {500, 2000};
        walls[3].p = {800, -355};
        walls[3].half = {2000, 500};
        for (auto& wall : walls) {
            wall.id = nextBodyId++;
            wall.bounce = 0;
            wall.friction = 0.6f;
        }
        auto scene = world = Scene::gen();
        scaleX = size.w / 1600.0f;
        scaleY = size.h / 1024.0f;
        scene->transform(Matrix{scaleX, 0, 0, 0, scaleY, 0, 0, 0, 1});
        canvas->add(scene);
        rect(scene, -24, -24, 1648, 1072, {193, 157, 117});
        // An open cardboard box: a recessed back, four folded faces and the front rim.
        auto panel = [&](initializer_list<Point> points, Color color) {
            auto face = Shape::gen();
            auto it = points.begin();
            face->moveTo(it->x, it->y);
            for (++it; it != points.end(); ++it)
                face->lineTo(it->x, it->y);
            face->close();
            face->fill(color.r, color.g, color.b);
            face->strokeFill(132, 96, 57);
            face->strokeWidth(3.5f);
            face->strokeJoin(StrokeJoin::Round);
            scene->add(face);
        };
        panel({{30, 26}, {1570, 26}, {1435, 153}, {165, 145}}, {190, 153, 113});
        panel({{30, 26}, {165, 145}, {165, 805}, {30, 948}}, {166, 126, 82});
        panel({{1570, 26}, {1435, 153}, {1435, 805}, {1570, 948}}, {162, 122, 79});
        panel({{165, 145}, {1435, 153}, {1435, 805}, {165, 805}}, {178, 139, 98});
        panel({{30, 948}, {165, 805}, {1435, 805}, {1570, 948}}, {188, 150, 111});
        auto folds = stroke(scene, 3, {147, 109, 69});
        folds->moveTo(610, 148);
        folds->cubicTo(608, 245, 615, 381, 612, 477);
        folds->moveTo(165, 481);
        folds->cubicTo(530, 478, 994, 473, 1435, 480);
        folds->moveTo(1010, 477);
        folds->cubicTo(1007, 590, 1015, 695, 1011, 805);
        auto rim = stroke(scene, 8, {137, 99, 59});
        rim->moveTo(30, 26);
        rim->lineTo(1570, 26);
        rim->lineTo(1570, 948);
        rim->lineTo(30, 948);
        rim->close();

        shadowLayer = Scene::gen();
        scene->add(shadowLayer);

        propLayer = Scene::gen();
        scene->add(propLayer);

        // A three-crate column on the left and a six-crate stack on the right.
        constexpr float crateSize = 128 * ObjectScale, pitch = 132 * ObjectScale, stackLeft = 1010;
        size_t index = 0;
        for (int column = 0; column < 3; ++column) {
            auto& crate = crates[index++];
            crate.x = 245;
            crate.y = FloorY - (column + 1) * crateSize;
            crate.width = crate.height = 128;
            makeCrate(propLayer, crate);
        }
        for (int row = 0; row < 3; ++row) {
            const float left = stackLeft + row * pitch * 0.5f;
            for (int column = 0; column < 3 - row; ++column) {
                auto& crate = crates[index++];
                crate.x = left + column * pitch;
                crate.y = FloorY - (row + 1) * crateSize;
                crate.width = crate.height = 128;
                if (row == 1) makeStarCrate(propLayer, crate);
                else makeCrate(propLayer, crate);
            }
        }
        makeBall(propLayer, {710, FloorY - ballRadius(1)}, 1);
        drawProps();
        bombLayer = Scene::gen();
        scene->add(bombLayer);
        smokeLayer = Scene::gen();
        scene->add(smokeLayer);
    }

    Shape* circle(Scene* parent, float x, float y, float radius, Color color)
    {
        auto shape = Shape::gen();
        shape->appendCircle(x, y, radius, radius);
        shape->fill(color.r, color.g, color.b);
        parent->add(shape);
        return shape;
    }

    Bomb makeBombArt(Scene* parent)
    {
        auto scene = Scene::gen();
        parent->add(scene);
        auto fuse = stroke(scene, 4, {79, 62, 48});
        rect(scene, -10, -38, 15, 12, {78, 62, 76}, 0, 2);
        auto shell = circle(scene, 0, 0, 32, {104, 81, 111});
        shell->strokeWidth(1.5f);
        shell->strokeFill(83, 62, 67);
        auto shade = Shape::gen();
        shade->moveTo(24, -21);
        shade->cubicTo(30, -4, 19, 21, -15, 28);
        shade->cubicTo(8, 41, 42, 14, 24, -21);
        shade->close();
        shade->fill(76, 60, 82);
        scene->add(shade);
        auto highlight = stroke(scene, 3, {141, 113, 143});
        highlight->moveTo(-24, -8);
        highlight->cubicTo(-22, -18, -13, -25, -4, -25);
        // ThorVG's swept lightning silhouette, centered on the bomb shell.
        auto emblem = Shape::gen();
        emblem->moveTo(19, 17);
        emblem->lineTo(65, 17);
        emblem->cubicTo(56, 28, 44, 35, 31, 35);
        emblem->lineTo(61, 35);
        emblem->lineTo(48, 52);
        emblem->lineTo(57, 52);
        emblem->lineTo(30, 79);
        emblem->lineTo(30, 62);
        emblem->cubicTo(30, 56, 38, 52, 47, 52);
        emblem->lineTo(21, 52);
        emblem->lineTo(32, 35);
        emblem->lineTo(7, 35);
        emblem->close();
        emblem->fill(255, 255, 255);
        emblem->transform(Matrix{0.58f, 0, -20.88f, 0, 0.58f, -26.68f, 0, 0, 1});
        scene->add(emblem);
        auto spark = circle(scene, 0, 0, 5, {255, 196, 56});
        auto sparkCore = circle(scene, 0, 0, 2.5f, {255, 246, 177});
        return {scene, nullptr, fuse, spark, sparkCore, {}, previous};
    }

    void placeBomb(Point position)
    {
        if (bombs.size() >= MaxBombs) return;
        auto bomb = makeBombArt(bombLayer);
        bomb.shadow = makeShadow(255);
        explosion::Body body;
        body.p = {position.x, position.y};
        body.v = {range(-22, 22), 0};
        body.radius = BombRadius;
        body.mass(3);
        body.bounce = 0.3f;
        body.id = nextBodyId++;
        bomb.body = body;
        bomb.embers = Scene::gen();
        bombLayer->add(bomb.embers);
        bomb.particleTime = previous;
        for (size_t i = 0; i < bomb.particles.size(); ++i) {
            auto& ember = bomb.particles[i];
            ember.shape = circle(bomb.embers, 0, 0, 1, i % 3 ? Color{255, 193, 63} : Color{255, 244, 185});
            ember.shape->opacity(0);
            ember.age = -float(i) * 0.045f;
        }
        bombs.push_back(bomb);
        drawBomb(bombs.back(), previous);
    }

    void drawBomb(Bomb& bomb, size_t elapsed)
    {
        const float age = float(elapsed - bomb.born) * 0.001f;
        const float c = cos(bomb.body.angle), s = sin(bomb.body.angle);
        const float scale = BombRadius / 32;
        // The original 32-pixel artwork is scaled uniformly, including the fuse and emblem.
        bomb.scene->transform(Matrix{scale * c, -scale * s, bomb.body.p.x,
                                     scale * s, scale * c, bomb.body.p.y, 0, 0, 1});
        // Keep the unburned prefix of the curve; the ember follows its shrinking tip.
        const float t = clamp(1 - age / 3, 0.0f, 1.0f);
        auto mix = [t](Point a, Point b) {
            return Point{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
        };
        const Point root{-7, -37};
        const auto a = mix(root, {-13, -66});
        const auto b = mix({-13, -66}, {-25, -33});
        const auto d = mix(a, b);
        const auto tip = mix(d, mix(b, mix({-25, -33}, {-31, -61})));
        bomb.fuse->reset();
        bomb.fuse->moveTo(root.x, root.y);
        bomb.fuse->cubicTo(a.x, a.y, d.x, d.y, tip.x, tip.y);
        bomb.fuse->fill(0, 0, 0, 0);
        bomb.fuse->strokeWidth(4);
        bomb.fuse->strokeFill(79, 62, 48);
        bomb.fuse->strokeCap(StrokeCap::Round);
        const float flicker = 0.85f + 0.15f * pow(sin(age * 30), 2);
        bomb.spark->transform(Matrix{flicker, 0, tip.x, 0, flicker, tip.y, 0, 0, 1});
        bomb.spark->opacity(uint8_t(230 * flicker));
        bomb.sparkCore->transform(Matrix{1, 0, tip.x, 0, 1, tip.y, 0, 0, 1});
        if (!bomb.shadow) return;
        const float dt = min(float(elapsed - bomb.particleTime) * 0.001f, 0.1f);
        bomb.particleTime = elapsed;
        const Point emitter{bomb.body.p.x + scale * (c * tip.x - s * tip.y),
                            bomb.body.p.y + scale * (s * tip.x + c * tip.y)};
        for (auto& ember : bomb.particles) {
            ember.age += dt;
            if (ember.age < 0) continue;
            if (ember.age >= ember.lifetime) {
                ember.age = 0;
                ember.lifetime = range(0.18f, 0.42f);
                ember.radius = range(1.0f, 2.0f) * ObjectScale;
                ember.p = emitter;
                ember.velocity = {range(-65, 65), range(-100, -30)};
            } else {
                // Detached sparks retain their own trajectory as the bomb falls or rolls.
                ember.p.x += ember.velocity.x * dt;
                ember.p.y += ember.velocity.y * dt + 60 * dt * dt;
                ember.velocity.y += 120 * dt;
            }
            const float fade = 1 - ember.age / ember.lifetime;
            const float angle = atan2(ember.velocity.y, ember.velocity.x);
            const float ec = cos(angle), es = sin(angle);
            const float width = ember.radius * (0.4f + fade * 0.6f), length = width * 2.2f;
            ember.shape->transform(Matrix{length * ec, -width * es, ember.p.x,
                                          length * es, width * ec, ember.p.y, 0, 0, 1});
            ember.shape->opacity(uint8_t(255 * fade * fade));
        }
        const float height = max(0.0f, FloorY - bomb.body.p.y - BombRadius);
        const float radius = BombRadius * 0.46875f + min(height, 450.0f) * 0.025f;
        bomb.shadow->transform(Matrix{radius, 0, bomb.body.p.x, 0, 4, FloorY + 3, 0, 0, 1});
        bomb.shadow->opacity(uint8_t(115 / (1 + height / 160)));
    }

    void explode(Point position, size_t elapsed)
    {
        if (blasts.size() == 24) {
            smokeLayer->remove(blasts.front().scene);
            blasts.erase(blasts.begin());
        }
        Blast blast{};
        blast.scene = Scene::gen();
        smokeLayer->add(blast.scene);
        blast.p = position;
        blast.born = elapsed;
        blast.flash = Shape::gen();
        const float orientation = range(0, 2 * Pi);
        const int spikes = uniform_int_distribution<int>(8, 12)(random);
        for (int i = 0; i < spikes * 2; ++i) {
            const float a = orientation + i * Pi / spikes;
            const float r = i % 2 ? range(11, 18) : range(25, 36);
            if (i == 0) blast.flash->moveTo(r * cos(a), r * sin(a));
            else blast.flash->lineTo(r * cos(a), r * sin(a));
        }
        blast.flash->close();
        blast.flash->fill(255, 224, 130);
        blast.scene->add(blast.flash);
        blast.puffs.resize(uniform_int_distribution<int>(12, 19)(random));
        const float spread = 2 * Pi / blast.puffs.size();
        for (size_t i = 0; i < blast.puffs.size(); ++i) {
            const float a = orientation + (float(i) + range(-0.4f, 0.4f)) * spread;
            const int lobes = uniform_int_distribution<int>(3, 7)(random);
            const float phase = range(0, 2 * Pi), detailPhase = range(0, 2 * Pi);
            const float roughness = range(0.08f, 0.15f);
            auto shape = Shape::gen();
            // A scalloped closed silhouette avoids internal outlines between smoke lobes.
            for (int step = 0; step <= 48; ++step) {
                const float t = step * 2 * Pi / 48;
                const float r = 32 * (1 + roughness * sin(t * lobes + phase) + 0.03f * sin(t * (lobes + 2) + detailPhase));
                if (step == 0) shape->moveTo(r * cos(t), r * sin(t));
                else shape->lineTo(r * cos(t), r * sin(t));
            }
            shape->close();
            const uint8_t shade = uint8_t(range(110, 155));
            shape->fill(shade, shade - 7, shade - 9);
            blast.scene->add(shape);
            blast.puffs[i] = {shape, {cos(a), sin(a)}, range(24, 43), range(80, 175), range(0, 0.06f), range(0.9f, 1.24f), range(-3.2f, 3.2f), range(0, 2 * Pi)};
        }
        blasts.push_back(blast);
        shakeStart = elapsed;
        shaking = true;
    }

    void drawProps()
    {
        for (auto& prop : props) {
            auto& b = prop.body;
            const float c = cos(b.angle), s = sin(b.angle);
            if (b.radius > 0) {
                prop.scene->transform(Matrix{b.radius * c, -b.radius * s, b.p.x,
                                             b.radius * s, b.radius * c, b.p.y, 0, 0, 1});
                const float height = max(0.0f, FloorY - b.p.y - b.radius);
                prop.shadow->transform(Matrix{b.radius * 0.38f + height * 0.02f, 0, b.p.x, 0, 5, FloorY + 3, 0, 0, 1});
                prop.shadow->opacity(uint8_t(255 / (1 + height / 110)));
            } else {
                prop.scene->transform(Matrix{ObjectScale * c, -ObjectScale * s, b.p.x - c * b.half.x + s * b.half.y,
                                             ObjectScale * s, ObjectScale * c, b.p.y - s * b.half.x - c * b.half.y, 0, 0, 1});
                const float height = max(0.0f, FloorY - b.p.y - explosion::extent(b, {0, 1}));
                const float width = explosion::extent(b, {1, 0}) * 0.92f + height * 0.025f;
                prop.shadow->transform(Matrix{width, 0, b.p.x, 0, 7, FloorY + 3, 0, 0, 1});
                prop.shadow->opacity(uint8_t(255 / (1 + height / 110)));
            }
        }
    }

    void smokeImpulse(Blast& blast, explosion::Vec center, float radius)
    {
        auto hit = [&](explosion::Body& body) -> float {
            if (find(blast.touched.begin(), blast.touched.end(), body.id) != blast.touched.end()) return 0;
            auto contact = body.closest(center);
            if (hypot(contact.x - center.x, contact.y - center.y) > radius) return 0;
            blast.touched.push_back(body.id);
            explosion::Vec origin{blast.p.x, blast.p.y};
            auto edge = body.closest(origin);
            const float distance = hypot(edge.x - origin.x, edge.y - origin.y);
            // One local pressure impulse per body, only when visible smoke reaches it.
            explosion::Vec direction = body.p - origin;
            direction.y = min(direction.y, -55.0f);
            direction = direction * (1 / max(1.0f, hypot(direction.x, direction.y)));
            const float impulse = 950 * (0.35f + 0.65f * max(0.0f, 1 - distance / 220));
            body.impulse(direction * impulse, contact);
            return impulse;
        };
        for (auto& prop : props)
            prop.blastImpulse = max(prop.blastImpulse, hit(prop.body));
        for (auto& bomb : bombs)
            hit(bomb.body);
    }

    void breakCrate(const Prop& prop, size_t elapsed)
    {
        const auto& source = prop.body;
        const float h = source.half.x, rail = 12 * ObjectScale;
        struct FracturePreset
        {
            array<int, 4> rails;
            array<int, 3> boards;
        };
        static constexpr array<FracturePreset, 3> presets{{
            {{{1, 1, 1, 1}}, {{1, 1, 1}}},  // Long rails and broad planks.
            {{{2, 2, 2, 2}}, {{3, 4, 3}}},  // Many short broken pieces.
            {{{1, 2, 1, 2}}, {{1, 3, 2}}}   // Large boards mixed with splinters.
        }};
        const auto& preset = presets[uniform_int_distribution<int>(0, 2)(random)];
        auto piece = [&](explosion::Vec local, explosion::Vec half, bool frame) {
            Fragment fragment{};
            auto& body = fragment.body;
            body.p = source.world(local);
            body.half = half;
            body.angle = source.angle;
            // Draw and splinter along the plank's long axis, including side rails.
            if (half.y > half.x) {
                body.half = {half.y, half.x};
                body.angle += Pi / 2;
            }
            body.mass(0.7f * (half.x * half.y) / (h * h));
            body.bounce = 0.28f;
            body.friction = 0.62f;
            body.debris = true;
            body.id = nextBodyId++;
            auto outward = explosion::rotate(local, source.angle);
            const float length = max(1.0f, hypot(outward.x, outward.y));
            body.v = source.v + explosion::spin(source.omega, outward) + outward * (range(65, 155) / length);
            body.v.y -= range(35, 95);
            body.omega = source.omega + range(-7, 7);
            // Keep the small pieces within a substep's collision resolution.
            const float speed = hypot(body.v.x, body.v.y);
            if (speed > 1100) body.v = body.v * (1100 / speed);
            body.omega = clamp(body.omega, -14.0f, 14.0f);
            fragment.scene = Scene::gen();
            propLayer->add(fragment.scene);
            const float w = body.half.x, t = body.half.y;
            auto face = Shape::gen();
            const int cut = uniform_int_distribution<int>(0, 2)(random);
            const float tip = range(0.78f, 0.98f), notch = range(0.48f, 0.76f);
            const float mirror = uniform_int_distribution<int>(0, 1)(random) ? 1.0f : -1.0f;
            auto vertex = [&](float x, float y, bool first = false) {
                if (first) face->moveTo(x * w * mirror, y * t);
                else face->lineTo(x * w * mirror, y * t);
            };
            vertex(-1, -1, true);
            if (cut == 0) {  // A jagged snapped end.
                vertex(tip, -1);
                vertex(notch, -0.25f);
                vertex(1, 0.05f);
                vertex(notch + 0.1f, 0.45f);
                vertex(tip, 1);
            } else if (cut == 1) {  // A long diagonal split.
                vertex(1, -1);
                vertex(notch, 0.1f);
                vertex(tip, 0.35f);
                vertex(notch - 0.15f, 1);
            } else {  // Two uneven wooden prongs.
                vertex(tip, -1);
                vertex(1, -0.35f);
                vertex(notch, -0.05f);
                vertex(0.95f, 0.65f);
                vertex(0.7f, 1);
            }
            vertex(-1, 1);
            vertex(-range(0.65f, 0.9f), 0.2f);
            vertex(-0.95f, -0.4f);
            face->close();
            const int shade = uniform_int_distribution<int>(-8, 8)(random);
            if (frame) face->fill(191 + shade, 144 + shade, 86 + shade);
            else face->fill(175 + shade, 124 + shade, 70 + shade);
            face->strokeFill(110, 76, 42);
            face->strokeWidth(1.4f);
            face->strokeJoin(StrokeJoin::Round);
            fragment.scene->add(face);
            auto edge = stroke(fragment.scene, 1.2f, {222, 173, 106});
            edge->moveTo(-w * 0.8f, -t * 0.7f);
            edge->lineTo(w * 0.6f, -t * 0.7f);
            if (frame && range(0, 1) < 0.7f) circle(fragment.scene, -w * 0.55f, 0, 1.3f, {111, 79, 45});
            fragment.shadow = makeShadow(105);
            fragment.born = elapsed;
            if (fragments.size() >= MaxFragments) {
                // Creation order is chronological; discard the oldest piece and its shadow.
                propLayer->remove(fragments.front().scene);
                shadowLayer->remove(fragments.front().shadow);
                fragments.erase(fragments.begin());
            }
            fragments.push_back(fragment);
        };
        // Partition each original board, varying cut positions without overlapping pieces.
        auto partition = [&](explosion::Vec center, explosion::Vec half, int count, bool vertical, bool frame) {
            array<float, 4> weights{};
            float total = 0;
            for (int i = 0; i < count; ++i) {
                weights[i] = range(0.75f, 1.25f);
                total += weights[i];
            }
            const float length = vertical ? half.y : half.x;
            float start = -length;
            for (int i = 0; i < count; ++i) {
                const float end = start + 2 * length * weights[i] / total;
                auto local = center, size = half;
                if (vertical) {
                    local.y += (start + end) / 2;
                    size.y = (end - start) / 2 - 0.7f;
                } else {
                    local.x += (start + end) / 2;
                    size.x = (end - start) / 2 - 0.7f;
                }
                piece(local, size, frame);
                start = end;
            }
        };
        partition({0, -h + rail / 2}, {h - 1, rail / 2}, preset.rails[0], false, true);
        partition({0, h - rail / 2}, {h - 1, rail / 2}, preset.rails[1], false, true);
        partition({-h + rail / 2, 0}, {rail / 2, h - rail}, preset.rails[2], true, true);
        partition({h - rail / 2, 0}, {rail / 2, h - rail}, preset.rails[3], true, true);
        const float inner = h - rail;
        for (int row = 0; row < 3; ++row) {
            const float y = -inner + (row + 0.5f) * inner * 2 / 3;
            partition({0, y}, {inner, inner / 3 - 1}, preset.boards[row], false, false);
        }
    }

    void updateFragments(size_t elapsed)
    {
        for (auto it = fragments.begin(); it != fragments.end();) {
            const size_t age = elapsed - it->born;
            if (FadeFragments && age >= FragmentLifetime) {
                propLayer->remove(it->scene);
                shadowLayer->remove(it->shadow);
                it = fragments.erase(it);
                continue;
            }
            auto& b = it->body;
            const float c = cos(b.angle), s = sin(b.angle);
            it->scene->transform(Matrix{c, -s, b.p.x, s, c, b.p.y, 0, 0, 1});
            const float fade = FadeFragments ? clamp((float(FragmentLifetime) - float(age)) / 700, 0.0f, 1.0f) : 1.0f;
            it->scene->opacity(uint8_t(255 * fade));
            const float height = max(0.0f, FloorY - b.p.y - explosion::extent(b, {0, 1}));
            it->shadow->transform(Matrix{explosion::extent(b, {1, 0}), 0, b.p.x, 0, 3, FloorY + 2, 0, 0, 1});
            it->shadow->opacity(uint8_t(255 * fade / (1 + height / 90)));
            ++it;
        }
    }

    static float ballRadius(int variant)
    {
        return array<float, 3>{62, 72, 57}[variant] * ObjectScale;
    }

    Scene* makeBall(Scene* parent, Point position, int variant, bool physical = true)
    {
        static constexpr array<Color, 3> dark{{{111, 106, 49}, {32, 80, 96}, {172, 68, 43}}};
        static constexpr array<Color, 3> light{{{151, 144, 82}, {75, 119, 132}, {202, 103, 69}}};
        static constexpr array<Color, 3> hub{{{207, 200, 125}, {137, 184, 194}, {224, 199, 126}}};
        auto scene = makeWheel(parent, position.x, ballRadius(variant), dark[variant], light[variant], hub[variant],
                               array<float, 3>{0.4f, -0.3f, 0.7f}[variant], array<float, 3>{0.76f, 0.81f, 0.85f}[variant], physical);
        if (physical) props.back().body.p = {position.x, position.y};
        return scene;
    }

    void buildSelector(Canvas* canvas)
    {
        auto ui = Scene::gen();
        ui->transform(Matrix{scaleX, 0, 0, 0, scaleY, 0, 0, 0, 1});
        canvas->add(ui);
        for (int i = 0; i < 4; ++i) {
            const float x = MenuX + i * MenuPitch;
            buttons[i] = rect(ui, x, MenuY, MenuSize, MenuSize, {161, 123, 85}, 2, 10);
            if (i < 2) {
                Crate icon{nullptr, 0, 0, 128, 128};
                if (i == 0) makeCrate(ui, icon, false);
                else makeStarCrate(ui, icon, false);
                icon.scene->transform(Matrix{0.35f, 0, x + 13.6f, 0, 0.35f, MenuY + 13.6f, 0, 0, 1});
            } else if (i == 2) {
                auto icon = makeBall(ui, {0, 0}, 1, false);
                icon->transform(Matrix{24, 0, x + 36, 0, 24, MenuY + 36, 0, 0, 1});
            } else {
                auto icon = makeBombArt(ui);
                drawBomb(icon, previous);
                icon.scene->transform(Matrix{0.55f, 0, x + 39, 0, 0.55f, MenuY + 44, 0, 0, 1});
            }
        }
        updateSelection();
    }

    void updateSelection()
    {
        for (int i = 0; i < 4; ++i) {
            bool active = i == int(selected);
            buttons[i]->fill(active ? 215 : 161, active ? 176 : 123, active ? 113 : 85);
            buttons[i]->strokeFill(active ? 255 : 121, active ? 222 : 88, active ? 148 : 55);
            buttons[i]->strokeWidth(active ? 3 : 1.5f);
        }
        selectionDirty = false;
    }

    explosion::Body spawnBody(const Spawn& spawn)
    {
        explosion::Body body;
        body.p = {spawn.p.x, spawn.p.y};
        if (spawn.item == Item::Ball) body.radius = ballRadius(spawn.variant);
        else if (spawn.item == Item::Bomb) body.radius = BombRadius;
        else body.half = {64 * ObjectScale, 64 * ObjectScale};
        return body;
    }

    bool canSpawn(const Spawn& spawn)
    {
        auto body = spawnBody(spawn);
        const float w = explosion::extent(body, {1, 0}), h = explosion::extent(body, {0, 1});
        if (body.p.x < 165 + w || body.p.x > 1435 - w || body.p.y < max(215.0f, 145 + h) || body.p.y > FloorY - h) return false;
        auto overlaps = [&](explosion::Body other) {
            explosion::Contact c{};
            return explosion::collide(body, other, c);
        };
        for (const auto& prop : props)
            if (overlaps(prop.body)) return false;
        for (const auto& bomb : bombs)
            if (overlaps(bomb.body)) return false;
        return true;
    }

    bool clickdown(Canvas*, float x, float y, uint8_t) override
    {
        Point p{float(x) / scaleX, float(y) / scaleY};
        // UI clicks are consumed without modifying paints between render updates.
        if (p.x >= MenuX && p.x <= MenuX + 3 * MenuPitch + MenuSize && p.y >= MenuY && p.y <= MenuY + MenuSize) {
            const int index = int((p.x - MenuX) / MenuPitch);
            if (p.x - MenuX - index * MenuPitch <= MenuSize) {
                selected = Item(index);
                selectionDirty = true;
            }
            return false;
        }
        if (props.size() + bombs.size() + pendingItems.size() >= 96) return false;
        if (selected == Item::Bomb) {
            size_t count = bombs.size();
            for (const auto& item : pendingItems)
                if (item.item == Item::Bomb) ++count;
            if (count >= MaxBombs) return false;
        }
        p.x -= shakeOffset.x;
        p.y -= shakeOffset.y;
        Spawn spawn{p, selected, selected == Item::Ball ? uniform_int_distribution<int>(0, 2)(random) : 0};
        if (!canSpawn(spawn)) return false;
        auto body = spawnBody(spawn);
        for (const auto& item : pendingItems) {
            auto other = spawnBody(item);
            explosion::Contact c{};
            if (explosion::collide(body, other, c)) return false;
        }
        pendingItems.push_back(spawn);
        return false;
    }

    void placeItem(const Spawn& spawn)
    {
        if (spawn.item == Item::Bomb) placeBomb(spawn.p);
        else if (spawn.item == Item::Ball) makeBall(propLayer, spawn.p, spawn.variant);
        else {
            Crate crate{nullptr, spawn.p.x - 64 * ObjectScale, spawn.p.y - 64 * ObjectScale, 128, 128};
            if (spawn.item == Item::Wood) makeCrate(propLayer, crate);
            else makeStarCrate(propLayer, crate);
        }
    }

    bool update(Canvas* canvas, size_t elapsed) override
    {
        if (elapsed - previous < 16) return false;
        float remaining = min(float(elapsed - previous) * 0.001f, 0.1f);
        previous = elapsed;
        vector<explosion::Body*> bodies;
        for (auto& prop : props) {
            prop.blastImpulse = 0;
            bodies.push_back(&prop.body);
        }
        for (auto& fragment : fragments)
            bodies.push_back(&fragment.body);
        for (auto& bomb : bombs)
            bodies.push_back(&bomb.body);
        while (remaining > 0) {
            const float dt = min(remaining, 1.0f / 240);
            physics.step(bodies, walls, dt);
            remaining -= dt;
        }
        for (const auto& item : pendingItems)
            if (canSpawn(item)) placeItem(item);
        pendingItems.clear();
        if (selectionDirty) updateSelection();
        for (auto it = bombs.begin(); it != bombs.end();) {
            if (elapsed - it->born >= 3000) {
                explode({it->body.p.x, it->body.p.y}, elapsed);
                bombLayer->remove(it->scene);
                shadowLayer->remove(it->shadow);
                bombLayer->remove(it->embers);
                it = bombs.erase(it);
            } else {
                drawBomb(*it, elapsed);
                ++it;
            }
        }
        for (auto it = blasts.begin(); it != blasts.end();) {
            const float age = float(elapsed - it->born) * 0.001f;
            if (age >= 1.3f) {
                smokeLayer->remove(it->scene);
                it = blasts.erase(it);
                continue;
            }
            const float flashSize = 35 + 105 * min(age / 0.14f, 1.0f);
            it->flash->transform(Matrix{flashSize / 32, 0, it->p.x, 0, flashSize / 32, it->p.y, 0, 0, 1});
            it->flash->opacity(uint8_t(255 * max(0.0f, 1 - age / 0.18f)));
            for (auto& puff : it->puffs) {
                const float t = max(0.0f, age - puff.delay);
                const float life = clamp(t / puff.lifetime, 0.0f, 1.0f);
                // A sharp pressure burst gives way to slower rolling, rising smoke.
                const float burst = 1 - exp(-t * 14);
                const float roll = 1 - exp(-t * 5);
                const float swell = 0.26f * exp(-pow((t - 0.12f) / 0.085f, 2));
                const float size = puff.radius * (0.18f + burst * 0.88f + swell + t * 0.3f);
                const float curl = 24 * roll * (sin(t * 5 + puff.phase) - sin(puff.phase));
                const float x = it->p.x + puff.direction.x * puff.speed * burst - puff.direction.y * curl;
                const float angle = atan2(puff.direction.y, puff.direction.x) + puff.spin * t;
                const float c = cos(angle), s = sin(angle);
                const float stretch = 0.65f * exp(-t * 9);
                const float rx = size * (1 + stretch), ry = size * (1 - stretch * 0.4f);
                const float bottom = sqrt(rx * rx * s * s + ry * ry * c * c);
                const float y = min(FloorY - bottom, it->p.y + puff.direction.y * puff.speed * burst * 0.65f + puff.direction.x * curl * 0.4f - 42 * t - 85 * t * t);
                puff.shape->transform(Matrix{rx / 32 * c, -ry / 32 * s, x, rx / 32 * s, ry / 32 * c, y, 0, 0, 1});
                const float opacity = min(t / 0.025f, 1.0f) * pow(1 - life, 1.35f);
                puff.shape->opacity(uint8_t(235 * opacity));
                if (age < 0.55f && opacity > 0.05f) smokeImpulse(*it, {x, y}, min(rx, ry) * 0.82f);
            }
            ++it;
        }
        for (auto it = props.begin(); it != props.end();) {
            if (it->wooden && it->blastImpulse >= WoodBreakImpulse) {
                breakCrate(*it, elapsed);
                propLayer->remove(it->scene);
                shadowLayer->remove(it->shadow);
                it = props.erase(it);
            } else ++it;
        }
        updateFragments(elapsed);
        drawProps();
        float dx = 0, dy = 0;
        if (shaking) {
            const float age = float(elapsed - shakeStart) * 0.001f;
            if (age >= 0.45f) shaking = false;
            else {
                const float strength = 6 * pow(1 - age / 0.45f, 2);
                dx = strength * sin(age * 93);
                dy = strength * cos(age * 117) * 0.65f;
            }
        }
        shakeOffset = {dx, dy};
        world->transform(Matrix{scaleX, 0, dx * scaleX, 0, scaleY, dy * scaleY, 0, 0, 1});
        canvas->update();
        return true;
    }

    MyApp() :
        App("ThorVG VFX Demo", {1600, 1024}, true) {}

    bool content(Canvas* canvas, const App::Size& size) override
    {
        buildRoom(canvas, size);
        buildSelector(canvas);
        canvas->add(title("ThorVG VFX Demo - Explosion", 20, float(size.h) - 20, 100, 73, 45));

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