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
    struct V
    {
        float x, y, z;
    };
    struct Block
    {
        float x, y, w, d, z, h;
        Color color;
        bool frontWall = false;
        bool round = false;
        int caster = -1;
        bool wall = false;
    };
    struct FrontWall
    {
        Scene* layer;
        float depth;
        array<Point, 6> outline;
    };
    vector<FrontWall> frontWalls;
    struct Face
    {
        Shape* shape;
        V center, normal;
        Color color;
        Shape* shadow;
        vector<V> vertices;
        int owner;
        bool smooth = false;
        array<Shape*, 2> movingShadows{};
    };
    Scene *world = nullptr, *lamp = nullptr, *movingShadows = nullptr;
    vector<Block> blocks;
    vector<Face> faces;
    vector<Scene*> masonry;
    Point light{3, 3};
    float scaleX = 1, scaleY = 1;
    bool active = false, dirty = true;
    static constexpr float LightHeight = 62;
    float lightHeight = LightHeight;
    static constexpr float DungeonScale = 1.25f;
    static constexpr Point DungeonOffset{80, 35};
    float zoom = DungeonScale;
    Point viewOffset{800 * (1 - DungeonScale) + DungeonOffset.x, 512 * (1 - DungeonScale) + DungeonOffset.y};
    Point cursor{800, 512};
    bool cursorKnown = false;
    bool dragging = false;
    static constexpr float MinZoom = 0.65f, MaxZoom = 3.5f;

    int selectedLight = 0;
    bool selectionDirty = false, menuPressed = false;
    array<Shape*, 3> lightButtons{};
    Shape *lightHalo = nullptr, *lightDot = nullptr;
    static constexpr float MenuX = 1320, MenuY = 32, MenuSize = 72, MenuPitch = 80;
    static constexpr array<Color, 3> LightColors{{{135, 95, 45}, {115, 115, 115}, {45, 135, 55}}};

    void colorLamp(Shape* halo, Shape* core, int index)
    {
        auto fill = RadialGradient::gen();
        fill->radial(0, 0, 34, 0, 0, 0);
        array<Fill::ColorStop, 3> stops{{{0, 255, 228, 158, 220}, {.2f, 255, 201, 105, 85}, {1, 255, 181, 80, 0}}};
        Color center{255, 244, 207};
        if (index == 1) {
            stops = {{{0, 255, 255, 255, 220}, {.2f, 235, 245, 255, 85}, {1, 235, 245, 255, 0}}};
            center = {255, 255, 255};
        } else if (index == 2) {
            stops = {{{0, 185, 255, 165, 220}, {.2f, 95, 255, 105, 85}, {1, 55, 230, 85, 0}}};
            center = {215, 255, 205};
        }
        fill->colorStops(stops.data(), stops.size());
        halo->fill(fill);
        core->fill(center.r, center.g, center.b);
    }

    void updateSelection()
    {
        for (int i = 0; i < 3; ++i) {
            const bool selected = i == selectedLight;
            lightButtons[i]->fill(selected ? 53 : 28, selected ? 60 : 32, selected ? 65 : 36);
            lightButtons[i]->strokeFill(selected ? 225 : 75, selected ? 231 : 82, selected ? 235 : 88);
            lightButtons[i]->strokeWidth(selected ? 3 : 1.5f);
        }
        colorLamp(lightHalo, lightDot, selectedLight);
        selectionDirty = false;
    }

    void createLightMenu(Canvas* canvas)
    {
        auto ui = Scene::gen();
        ui->transform(Matrix{scaleX, 0, 0, 0, scaleY, 0, 0, 0, 1});
        canvas->add(ui);
        for (int i = 0; i < 3; ++i) {
            const float x = MenuX + i * MenuPitch;
            auto button = lightButtons[i] = Shape::gen();
            button->appendRect(x, MenuY, MenuSize, MenuSize, 10, 10);
            ui->add(button);
            auto icon = Scene::gen();
            icon->translate(x + MenuSize / 2, MenuY + MenuSize / 2);
            auto halo = Shape::gen();
            halo->appendCircle(0, 0, 34, 34);
            icon->add(halo);
            auto core = Shape::gen();
            core->appendCircle(0, 0, 7, 7);
            icon->add(core);
            colorLamp(halo, core, i);
            ui->add(icon);
        }
        updateSelection();
    }

    bool overLightMenu(Point p) const
    {
        return p.x >= MenuX && p.x <= MenuX + 2 * MenuPitch + MenuSize && p.y >= MenuY && p.y <= MenuY + MenuSize;
    }

    void updateView()
    {
        world->transform(Matrix{scaleX * zoom, 0, scaleX * viewOffset.x, 0, scaleY * zoom, scaleY * viewOffset.y, 0, 0, 1});
    }

    void trackLight()
    {
        const float sceneX = (cursor.x - viewOffset.x) / zoom;
        const float sceneY = (cursor.y - viewOffset.y) / zoom;
        lightHeight = LightHeight;
        light = unproject(sceneX, sceneY + lightHeight);
        active = cursorKnown && !overLightMenu(cursor) && inside(light);
        if (active || !cursorKnown || overLightMenu(cursor)) return;

        // A wall panel can cover valid floor behind it.
        // Search along the same screen ray so the source never leaves the cursor.
        const Point screen{sceneX, sceneY};
        for (auto it = frontWalls.rbegin(); it != frontWalls.rend(); ++it) {
            if (distanceToWall(*it, screen) > 0.001f) continue;
            for (float height = LightHeight - 0.5f; height >= 0.5f; height -= 0.5f) {
                const auto candidate = unproject(sceneX, sceneY + height);
                if (!inside(candidate)) continue;
                light = candidate;
                lightHeight = height;
                active = true;
                return;
            }
            return;
        }
    }

    static constexpr int MapWidth = 24, MapHeight = 23;
    static constexpr float TileX = 32, TileY = 17, OriginX = 720, OriginY = 140;
    struct Area
    {
        int x, y, w, h;
    };
    // Four chambers linked by two-tile-wide doglegs and a southern loop.
    static constexpr array<Area, 4> Rooms{{{1, 1, 5, 5}, {12, 1, 7, 6}, {2, 12, 7, 7}, {15, 13, 7, 7}}};
    static constexpr array<Area, 21> Passages{{{6, 3, 4, 2}, {7, 3, 3, 6}, {8, 7, 6, 2}, {12, 5, 2, 4}, {3, 6, 2, 4}, {3, 7, 6, 3}, {7, 8, 2, 4}, {17, 7, 2, 4}, {13, 9, 6, 2}, {13, 9, 2, 7}, {13, 14, 4, 2}, {9, 15, 3, 2}, {10, 15, 2, 7}, {10, 20, 8, 2}, {14, 7, 3, 2},
                                               // Reduce the central void to a compact 2-by-4 opening.
                                               {9, 9, 4, 1},
                                               {9, 10, 1, 5},
                                               {12, 10, 1, 5},
                                               {10, 14, 2, 1},
                                               {12, 15, 1, 5},
                                               {13, 16, 2, 4}}};
    Point project(float x, float y, float z = 0) const { return {OriginX + (x - y) * TileX, OriginY + (x + y) * TileY - z}; }
    Point unproject(float x, float y) const
    {
        return {((x - OriginX) / TileX + (y - OriginY) / TileY) / 2, ((y - OriginY) / TileY - (x - OriginX) / TileX) / 2};
    }
    bool floorAt(int x, int y) const
    {
        auto contains = [=](Area a) {
            return x >= a.x && x < a.x + a.w && y >= a.y && y < a.y + a.h;
        };
        for (auto a : Rooms)
            if (contains(a))
                return true;
        for (auto a : Passages)
            if (contains(a))
                return true;
        return false;
    }
    bool inside(Point p) const
    {
        if (!floorAt(int(floor(p.x)), int(floor(p.y))))
            return false;
        // Solid columns also exclude the cursor light.
        for (const auto& b : blocks) {
            if (b.round) {
                if (hypot(p.x - b.x - b.w / 2, p.y - b.y - b.d / 2) < b.w / 2)
                    return false;
            } else if (b.z + b.h > 20 && p.x > b.x && p.x < b.x + b.w && p.y > b.y && p.y < b.y + b.d)
                return false;
        }
        return true;
    }
    struct Plane
    {
        V n;
        float d;
    };
    struct Solid
    {
        vector<V> vertices;
        vector<pair<int, int>> edges;
        vector<Plane> surfaces;
    };
    struct ShadowVolume
    {
        int owner;
        vector<Plane> planes;
    };
    vector<Solid> solids;
    vector<ShadowVolume> shadowVolumes;
    static V sub(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
    static V mul(V a, float s) { return {a.x * s, a.y * s, a.z * s}; }
    static float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    static V cross3(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

    int addSolid(const Block& b)
    {
        Solid solid;
        if (b.round) {
            constexpr int Count = 32;
            const float cx = b.x + b.w / 2, cy = b.y + b.d / 2, r = b.w / 2;
            for (int level = 0; level < 2; ++level)
                for (int i = 0; i < Count; ++i) {
                    float a = i * 2 * Pi / Count;
                    solid.vertices.push_back({cx + r * cos(a), cy + r * sin(a), b.z + level * b.h});
                }
            for (int i = 0; i < Count; ++i) {
                int next = (i + 1) % Count;
                solid.edges.push_back({i, next});
                solid.edges.push_back({i + Count, next + Count});
                solid.edges.push_back({i, i + Count});
                float a = (i + .5f) * 2 * Pi / Count;
                V n{cos(a), sin(a), 0};
                solid.surfaces.push_back({n, dot(n, solid.vertices[i])});
            }
        } else {
            for (int z = 0; z < 2; ++z)
                for (int y = 0; y < 2; ++y)
                    for (int x = 0; x < 2; ++x)
                        solid.vertices.push_back({b.x + x * b.w, b.y + y * b.d, b.z + z * b.h});
            for (int i = 0; i < 8; ++i)
                for (int bit : {1, 2, 4})
                    if (!(i & bit))
                        solid.edges.push_back({i, i | bit});
            solid.surfaces = {{{-1, 0, 0}, -b.x}, {{1, 0, 0}, b.x + b.w}, {{0, -1, 0}, -b.y}, {{0, 1, 0}, b.y + b.d}};
        }
        solid.surfaces.push_back({{0, 0, -1}, -b.z});
        solid.surfaces.push_back({{0, 0, 1}, b.z + b.h});
        solids.push_back(std::move(solid));
        return int(solids.size() - 1);
    }

    ShadowVolume shadowVolume(const Solid& solid, int owner)
    {
        const V source{light.x, light.y, lightHeight};
        ShadowVolume volume{owner, {}};
        // Front-facing planes stop shadows from extending between the light and caster.
        for (auto plane : solid.surfaces)
            if (dot(plane.n, source) > plane.d + .0001f)
                volume.planes.push_back(plane);
        if (volume.planes.empty())
            return volume;
        // Supporting planes through the source and silhouette edges bound the shadow cone.
        for (auto edge : solid.edges) {
            V n = cross3(sub(solid.vertices[edge.first], source), sub(solid.vertices[edge.second], source));
            float length = sqrt(dot(n, n));
            if (length < .00001f)
                continue;
            n = mul(n, 1 / length);
            float d = dot(n, source), lo = 1e9f, hi = -1e9f;
            for (auto vertex : solid.vertices) {
                float distance = dot(n, vertex) - d;
                lo = min(lo, distance);
                hi = max(hi, distance);
            }
            if (hi > .0001f && lo < -.0001f)
                continue;
            if (lo >= -.0001f) {
                n = mul(n, -1);
                d = -d;
            }
            bool duplicate = false;
            for (auto p : volume.planes)
                if (dot(p.n, n) > .99999f && abs(p.d - d) < .0001f) {
                    duplicate = true;
                    break;
                }
            if (!duplicate)
                volume.planes.push_back({n, d});
        }
        return volume;
    }

    void buildShadowVolumes()
    {
        shadowVolumes.clear();
        for (size_t i = 0; i < solids.size(); ++i) {
            auto volume = shadowVolume(solids[i], int(i));
            if (!volume.planes.empty()) shadowVolumes.push_back(std::move(volume));
        }
    }

    static vector<V> clipShadow(vector<V> polygon, const vector<Plane>& planes)
    {
        for (auto plane : planes) {
            vector<V> clipped;
            for (size_t i = 0; i < polygon.size(); ++i) {
                auto a = polygon[i], b = polygon[(i + 1) % polygon.size()];
                float da = dot(plane.n, a) - plane.d, db = dot(plane.n, b) - plane.d;
                if (da <= 0)
                    clipped.push_back(a);
                if ((da < 0 && db > 0) || (da > 0 && db < 0)) {
                    float t = da / (da - db);
                    clipped.push_back({a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t});
                }
            }
            polygon = std::move(clipped);
            if (polygon.size() < 3)
                break;
        }
        return polygon;
    }

    void addReceiver(Scene* parent, Shape* shape, vector<V> vertices, V center, V normal, Color color, int owner, bool smooth = false)
    {
        constexpr float ambientBrightness = 1.0f / 1.5f;
        color = {uint8_t(color.r * ambientBrightness), uint8_t(color.g * ambientBrightness),
                 uint8_t(color.b * ambientBrightness)};
        array<Shape*, 2> moving{};
        if (smooth && normal.z == 0) {
            for (auto& shape : moving) {
                shape = Shape::gen();
                parent->add(shape);
            }
        }
        auto shadow = Shape::gen();
        shadow->fill(color.r, color.g, color.b);
        parent->add(shadow);
        faces.push_back({shape, center, normal, color, shadow, std::move(vertices), owner, smooth, moving});
    }

    void shadeReceiver(Face& face)
    {
        const auto tint = LightColors[selectedLight];
        const float dx = (light.x - face.center.x) * TileX, dy = (light.y - face.center.y) * TileX, dz = lightHeight - face.center.z;
        const float length = max(1.0f, sqrt(dx * dx + dy * dy + dz * dz));
        const float facing = max(0.0f, (dx * face.normal.x + dy * face.normal.y + dz * face.normal.z) / length);
        const float attenuation = exp(-(dx * dx + dy * dy) / 26000);
        const float strength = active ? facing * attenuation : 0;
        if (face.smooth && active) {
            // Use one light field in world-space coordinates for every coplanar
            // surface, so short end caps and long walls meet at identical colors.
            const bool vertical = face.normal.z == 0;
            const bool alongX = face.normal.y != 0;
            const float perpendicular = dx * face.normal.x + dy * face.normal.y + dz * face.normal.z;
            const float u = vertical ? (alongX ? light.x : light.y) * TileX : light.x * TileX;
            const float v = vertical ? lightHeight : light.y * TileX;
            constexpr float radius = 512;
            auto fill = RadialGradient::gen();
            fill->radial(u, v, radius, u, v, 0);
            if (vertical) {
                const float fixed = alongX ? face.center.y : face.center.x;
                fill->transform(Matrix{alongX ? 1.0f : -1.0f, 0, OriginX + (alongX ? -fixed : fixed) * TileX,
                                       TileY / TileX, -1, OriginY + fixed * TileY, 0, 0, 1});
            } else {
                fill->transform(Matrix{1, -1, OriginX, TileY / TileX, TileY / TileX, OriginY - face.center.z, 0, 0, 1});
            }
            array<Fill::ColorStop, 33> stops;
            for (size_t i = 0; i < stops.size(); ++i) {
                float t = float(i) / (stops.size() - 1);
                t *= t;
                const float distanceSquared = perpendicular * perpendicular + t * t * radius * radius;
                const float amount = max(0.0f, perpendicular) / max(1.0f, sqrt(distanceSquared))
                    * exp(-distanceSquared / 26000);
                stops[i] = {t, uint8_t(min(255.0f, face.color.r + amount * tint.r)),
                            uint8_t(min(255.0f, face.color.g + amount * tint.g)), uint8_t(min(255.0f, face.color.b + amount * tint.b)), 255};
            }
            fill->colorStops(stops.data(), stops.size());
            face.shape->fill(fill);
        } else {
            face.shape->fill(uint8_t(min(255.0f, face.color.r + strength * tint.r)), uint8_t(min(255.0f, face.color.g + strength * tint.g)),
                             uint8_t(min(255.0f, face.color.b + strength * tint.b)));
        }
        face.shadow->reset();
        face.shadow->fill(face.color.r, face.color.g, face.color.b);
        if (!active || (!face.smooth && strength < .005f))
            return;
        for (const auto& volume : shadowVolumes) {
            if (volume.owner == face.owner)
                continue;
            auto polygon = clipShadow(face.vertices, volume.planes);
            if (polygon.size() < 3)
                continue;
            float area = 0;
            for (size_t i = 0; i < polygon.size(); ++i) {
                auto a = project(polygon[i].x, polygon[i].y, polygon[i].z),
                     b = project(
                         polygon[(i + 1) % polygon.size()].x, polygon[(i + 1) % polygon.size()].y, polygon[(i + 1) % polygon.size()].z);
                area += a.x * b.y - a.y * b.x;
            }
            if (abs(area) < .01f)
                continue;
            // A consistent winding unions overlapping caster shadows without double-darkening.
            if (area < 0)
                reverse(polygon.begin(), polygon.end());
            appendPolygon(face.shadow, polygon);
        }
    }

    template<typename Vertices>
    void appendPolygon(Shape* shape, const Vertices& vertices)
    {
        bool first = true;
        for (auto v : vertices) {
            auto p = project(v.x, v.y, v.z);
            if (first) shape->moveTo(p.x, p.y);
            else shape->lineTo(p.x, p.y);
            first = false;
        }
        shape->close();
    }

    Shape* polygon(Scene* parent, initializer_list<V> vertices, Color color, float outline = 0)
    {
        auto shape = Shape::gen();
        appendPolygon(shape, vertices);
        shape->fill(color.r, color.g, color.b);
        if (outline) {
            shape->strokeWidth(outline);
            shape->strokeFill(13, 17, 20);
            shape->strokeJoin(StrokeJoin::Round);
        }
        parent->add(shape);
        return shape;
    }
    void cylinder(Scene* layer, const Block& b)
    {
        const float cx = b.x + b.w / 2, cy = b.y + b.d / 2, radius = b.w / 2;
        constexpr int Sides = 64;
        for (int i = 0; i < Sides; ++i) {
            const float a = i * 2 * Pi / Sides, next = (i + 1) * 2 * Pi / Sides, mid = (a + next) / 2;
            const float nx = cos(mid), ny = sin(mid);
            if (nx + ny < 0)
                continue;
            const float x1 = cx + radius * cos(a), y1 = cy + radius * sin(a);
            const float x2 = cx + radius * cos(next), y2 = cy + radius * sin(next);
            const float shade = .6f + .2f * nx;
            Color color{uint8_t(b.color.r * shade), uint8_t(b.color.g * shade), uint8_t(b.color.b * shade)};
            auto side = polygon(layer, {{x1, y1, 0}, {x2, y2, 0}, {x2, y2, b.h}, {x1, y1, b.h}}, color);
            addReceiver(layer, side, {{x1, y1, 0}, {x2, y2, 0}, {x2, y2, b.h}, {x1, y1, b.h}},
                        {(x1 + x2) / 2, (y1 + y2) / 2, b.h / 2}, {nx, ny, 0}, color, b.caster);
        }
        auto top = Shape::gen();
        const auto center = project(cx, cy, b.h);
        top->appendCircle(center.x, center.y, radius * sqrt(2.0f) * TileX, radius * sqrt(2.0f) * TileY);
        top->fill(b.color.r, b.color.g, b.color.b);
        layer->add(top);
        vector<V> topVertices;
        for (int i = 0; i < 64; ++i) {
            float a = i * 2 * Pi / 64;
            topVertices.push_back({cx + radius * cos(a), cy + radius * sin(a), b.h});
        }
        addReceiver(layer, top, std::move(topVertices), {cx, cy, b.h}, {0, 0, 1}, b.color, b.caster);
    }

    void box(const Block& b)
    {
        auto layer = Scene::gen();
        world->add(layer);
        masonry.push_back(layer);
        if (b.round) {
            cylinder(layer, b);
            return;
        }
        const float x = b.x, y = b.y, X = x + b.w, Y = y + b.d, z = b.z, Z = z + b.h;
        if (b.frontWall) {
            frontWalls.push_back({layer, X + Y, {project(x, y, Z), project(X, y, Z), project(X, y, z), project(X, Y, z), project(x, Y, z), project(x, Y, Z)}});
        }
        auto face = [&](initializer_list<V> points, V center, V normal, float shade) {
            Color color{uint8_t(b.color.r * shade), uint8_t(b.color.g * shade), uint8_t(b.color.b * shade)};
            auto p = polygon(layer, points, color);
            addReceiver(layer, p, vector<V>(points), center, normal, color, b.caster, b.wall);
        };
        auto internalSide = [&](bool alongX) {
            if (!b.wall) return false;
            constexpr float epsilon = .0001f;
            vector<pair<float, float>> spans;
            for (const auto& neighbor : blocks) {
                if (!neighbor.wall || neighbor.z > z + epsilon || neighbor.z + neighbor.h < Z - epsilon) continue;
                if (abs((alongX ? neighbor.x : neighbor.y) - (alongX ? X : Y)) > epsilon) continue;
                spans.push_back(alongX ? pair<float, float>{neighbor.y, neighbor.y + neighbor.d}
                                       : pair<float, float>{neighbor.x, neighbor.x + neighbor.w});
            }
            sort(spans.begin(), spans.end());
            float covered = alongX ? y : x;
            const float end = alongX ? Y : X;
            for (auto span : spans) {
                if (span.first > covered + epsilon) break;
                covered = max(covered, span.second);
                if (covered >= end - epsilon) return true;
            }
            return false;
        };
        // Shared end caps are hidden inside a continuous wall, even when it fades.
        if (!internalSide(true))
            face({{X, y, z}, {X, Y, z}, {X, Y, Z}, {X, y, Z}}, {X, (y + Y) / 2, (z + Z) / 2}, {1, 0, 0}, .73f);
        if (!internalSide(false))
            face({{x, Y, z}, {X, Y, z}, {X, Y, Z}, {x, Y, Z}}, {(x + X) / 2, Y, (z + Z) / 2}, {0, 1, 0}, .55f);
        face({{x, y, Z}, {X, y, Z}, {X, Y, Z}, {x, Y, Z}}, {(x + X) / 2, (y + Y) / 2, Z}, {0, 0, 1}, 1);
    }
    float distanceToWall(const FrontWall& wall, Point p) const
    {
        float distance = 1e9f;
        bool inside = false;
        for (size_t i = 0; i < wall.outline.size(); ++i) {
            const auto a = wall.outline[i], b = wall.outline[(i + 1) % wall.outline.size()];
            const float dx = b.x - a.x, dy = b.y - a.y;
            const float t = clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / max(0.0001f, dx * dx + dy * dy), 0.0f, 1.0f);
            distance = min(distance, hypot(p.x - a.x - t * dx, p.y - a.y - t * dy));
            if ((a.y > p.y) != (b.y > p.y) && p.x < a.x + dx * (p.y - a.y) / dy)
                inside = !inside;
        }
        return inside ? 0 : distance;
    }

    void illuminate()
    {
        lamp->opacity(active ? 255 : 0);
        const auto lightPosition = project(light.x, light.y, lightHeight);
        for (auto& wall : frontWalls) {
            if (active && wall.depth > light.x + light.y && distanceToWall(wall, lightPosition) < 44) {
                auto mask = Shape::gen();
                float left = wall.outline[0].x, right = left, top = wall.outline[0].y, bottom = top;
                for (auto p : wall.outline) {
                    left = min(left, p.x);
                    right = max(right, p.x);
                    top = min(top, p.y);
                    bottom = max(bottom, p.y);
                }
                mask->appendRect(left - 1, top - 1, right - left + 2, bottom - top + 2);
                auto gradient = RadialGradient::gen();
                gradient->radial(lightPosition.x, lightPosition.y, 44, lightPosition.x, lightPosition.y, 0);
                const Fill::ColorStop stops[] = {{0, 255, 255, 255, 65}, {.23f, 255, 255, 255, 65}, {1, 255, 255, 255, 255}};
                gradient->colorStops(stops, 3);
                mask->fill(gradient);
                wall.layer->mask(mask, MaskMethod::Alpha);
            } else wall.layer->mask(nullptr, MaskMethod::None);
        }

        if (active)
            buildShadowVolumes();
        else
            shadowVolumes.clear();
        for (auto& face : faces)
            shadeReceiver(face);
        if (active) {
            lamp->ref();
            world->remove(lamp);
            Paint* next = nullptr;
            for (size_t i = 0; i < blocks.size(); ++i) {
                const auto& b = blocks[i];
                if ((b.x >= light.x && b.y + b.d > light.y) || (b.y >= light.y && b.x + b.w > light.x)) {
                    next = masonry[i];
                    break;
                }
            }
            world->add(lamp, next);
            lamp->unref();
            lamp->transform(Matrix{1, 0, lightPosition.x, 0, 1, lightPosition.y, 0, 0, 1});
        }
        dirty = false;
    }

    MyApp() :
        App("ThorVG VFX Demo", {1600, 1024}, true)
    {
    }
    struct Wanderer
    {
        Scene* scene = nullptr;
        array<Shape*, 3> faces{};
        Shape* shadow = nullptr;
        Shape* contactShadow = nullptr;
        Point position;
        vector<Point> path;
        size_t step = 0;
        int room = 0;
        float rest = 0;
        Paint* next = nullptr;
        bool round = false;
    };
    array<Wanderer, 2> wanderers;
    size_t lastFrame = 0;
    static constexpr int NavWidth = MapWidth * 2, NavHeight = MapHeight * 2;
    array<array<bool, NavWidth * NavHeight>, 2> walkable{};
    mt19937 wanderRandom{2026};

    bool wandererFits(Point p, bool round = false) const
    {
        // Include the footprint, not only the center, at walls and round columns.
        const float clearance = round ? .36f : .28f;
        for (float x : {-clearance, 0.0f, clearance})
            for (float y : {-clearance, 0.0f, clearance})
                if (!inside({p.x + x, p.y + y})) return false;
        return true;
    }

    Point navPoint(int id) const { return {(id % NavWidth + .5f) * .5f, (id / NavWidth + .5f) * .5f}; }

    void planPath(Wanderer& w)
    {
        const int start = int(w.position.y * 2) * NavWidth + int(w.position.x * 2);
        array<int, NavWidth * NavHeight> previous;
        previous.fill(-1);
        vector<int> queue{start};
        previous[start] = start;
        for (size_t i = 0; i < queue.size(); ++i) {
            const int id = queue[i], x = id % NavWidth, y = id / NavWidth;
            for (auto offset : {pair<int, int>{1, 0}, {0, 1}, {-1, 0}, {0, -1}}) {
                const int X = x + offset.first, Y = y + offset.second, next = Y * NavWidth + X;
                if (X < 0 || Y < 0 || X >= NavWidth || Y >= NavHeight) continue;
                if (!walkable[w.round][next] || previous[next] != -1) continue;
                auto a = navPoint(id), b = navPoint(next);
                if (!wandererFits({(a.x + b.x) / 2, (a.y + b.y) / 2}, w.round)) continue;
                previous[next] = id;
                queue.push_back(next);
            }
        }
        w.room = (w.room + 1) % Rooms.size();
        const auto room = Rooms[w.room];
        vector<int> goals;
        for (int id : queue) {
            auto p = navPoint(id);
            if (id != start && p.x > room.x + .5f && p.x < room.x + room.w - .5f
                && p.y > room.y + .5f && p.y < room.y + room.h - .5f) goals.push_back(id);
        }
        w.path.clear();
        w.step = 0;
        if (goals.empty()) return;
        for (int id = goals[wanderRandom() % goals.size()]; id != start; id = previous[id])
            w.path.push_back(navPoint(id));
        reverse(w.path.begin(), w.path.end());
    }

    ShadowVolume movingVolume(const Wanderer& w)
    {
        if (!w.round) {
            // Reuse the same box silhouette calculation as the dungeon masonry.
            addSolid({w.position.x - .25f, w.position.y - .25f, .5f, .5f, 0, .5f * TileX * 1.41421356f, {0, 0, 0}});
            auto volume = shadowVolume(solids.back(), -1);
            solids.pop_back();
            return volume;
        }
        constexpr float units = TileX * 1.41421356f, radius = 15;
        const V source{light.x * units, light.y * units, lightHeight};
        const V center{w.position.x * units, w.position.y * units, 17};
        auto axis = sub(center, source);
        const float distance = sqrt(dot(axis, axis));
        ShadowVolume volume{-1, {}};
        if (distance <= radius) return volume;
        axis = mul(axis, 1 / distance);
        auto u = cross3(axis, abs(axis.z) < .9f ? V{0, 0, 1} : V{1, 0, 0});
        u = mul(u, 1 / sqrt(dot(u, u)));
        const auto v = cross3(axis, u);
        const float sine = radius / distance, cosine = sqrt(1 - sine * sine);
        auto plane = [&](V n, V point) {
            volume.planes.push_back({{n.x * units, n.y * units, n.z}, dot(n, point)});
        };
        // Tangent planes form a circular cone, including rays above the floor horizon.
        for (int i = 0; i < 48; ++i) {
            const float angle = 2 * Pi * i / 48;
            const V radial{u.x * cos(angle) + v.x * sin(angle), u.y * cos(angle) + v.y * sin(angle), u.z * cos(angle) + v.z * sin(angle)};
            plane(sub(mul(radial, cosine), mul(axis, sine)), source);
        }
        const auto offset = mul(axis, distance - radius * radius / distance);
        plane(mul(axis, -1), {source.x + offset.x, source.y + offset.y, source.z + offset.z});
        return volume;
    }

    void castShadow(Wanderer& w, float strength)
    {
        const size_t index = w.round ? 1 : 0;
        w.shadow->reset();
        for (auto& face : faces)
            if (face.movingShadows[index]) face.movingShadows[index]->reset();
        if (strength < .01f) return;
        const auto volume = movingVolume(w);
        if (volume.planes.empty()) return;
        const float x = w.position.x, y = w.position.y;
        auto floor = clipShadow({{x - 8, y - 8, 0}, {x + 8, y - 8, 0}, {x + 8, y + 8, 0}, {x - 8, y + 8, 0}}, volume.planes);
        float radius = .65f;
        for (auto p : floor)
            radius = max(radius, hypot(p.x - x, p.y - y));
        radius = min(radius, 3.0f);
        auto alpha = [&](float distance) {
            const float t = clamp(distance / radius, 0.0f, 1.0f);
            return uint8_t(strength * (t < .35f ? 143.75f - 50 * t / .35f : 93.75f * (1 - t) / .65f));
        };
        if (floor.size() >= 3) {
            appendPolygon(w.shadow, floor);
            auto fill = RadialGradient::gen();
            fill->radial(x, y, radius, x, y, 0);
            const Fill::ColorStop stops[] = {{0, 0, 0, 0, alpha(0)}, {.35f, 0, 0, 0, alpha(radius * .35f)}, {1, 0, 0, 0, 0}};
            fill->colorStops(stops, 3);
            fill->transform(Matrix{TileX, -TileX, OriginX, TileY, TileY, OriginY, 0, 0, 1});
            w.shadow->fill(fill);
        }
        for (auto& face : faces) {
            auto shadow = face.movingShadows[index];
            if (!shadow) continue;
            const bool alongX = face.normal.y != 0;
            const float fixed = alongX ? face.center.y : face.center.x;
            const float perpendicular = fixed - (alongX ? y : x);
            if (abs(perpendicular) >= radius) continue;
            if ((light.x - face.center.x) * face.normal.x + (light.y - face.center.y) * face.normal.y <= 0) continue;
            auto polygon = clipShadow(face.vertices, volume.planes);
            if (polygon.size() < 3) continue;
            appendPolygon(shadow, polygon);
            // Match floor-space attenuation at the wall foot, then fade with wall height.
            const float u = alongX ? x : y;
            auto fill = RadialGradient::gen();
            fill->radial(u, 0, radius, u, 0, 0);
            array<Fill::ColorStop, 17> stops;
            for (size_t i = 0; i < stops.size(); ++i) {
                const float t = float(i) / (stops.size() - 1);
                stops[i] = {t, 0, 0, 0, alpha(hypot(perpendicular, t * radius))};
            }
            fill->colorStops(stops.data(), stops.size());
            fill->transform(Matrix{alongX ? TileX : -TileX, 0, OriginX + (alongX ? -fixed : fixed) * TileX,
                                   TileY, -TileX * 1.41421356f, OriginY + fixed * TileY, 0, 0, 1});
            shadow->fill(fill);
        }
    }

    void createWanderer(Wanderer& w, Point position, int room, bool round)
    {
        w.position = position;
        w.room = room;
        w.round = round;
        w.shadow = Shape::gen();
        movingShadows->add(w.shadow);
        w.scene = Scene::gen();
        world->add(w.scene);
        if (round) {
            auto shadow = w.contactShadow = Shape::gen();
            constexpr float shadowScale = .46875f;
            shadow->appendCircle(OriginX, OriginY + 2, 19 * shadowScale, 8 * shadowScale);
            auto fill = RadialGradient::gen();
            fill->radial(OriginX, OriginY + 2, 19 * shadowScale, OriginX, OriginY + 2, 0);
            const Fill::ColorStop stops[] = {{0, 0, 0, 0, 110}, {1, 0, 0, 0, 0}};
            fill->colorStops(stops, 2);
            shadow->fill(fill);
            w.scene->add(shadow);
            w.faces[0] = Shape::gen();
            w.faces[0]->appendCircle(OriginX, OriginY - 17, 15, 15);
            w.scene->add(w.faces[0]);
        } else {
            constexpr float r = .25f, base = 0, top = .5f * TileX * 1.41421356f;
            w.faces[0] = polygon(w.scene, {{r, -r, base}, {r, r, base}, {r, r, top}, {r, -r, top}}, {23, 37, 72});
            w.faces[1] = polygon(w.scene, {{-r, r, base}, {r, r, base}, {r, r, top}, {-r, r, top}}, {15, 26, 55});
            w.faces[2] = polygon(w.scene, {{-r, -r, top}, {r, -r, top}, {r, r, top}, {-r, r, top}}, {45, 65, 110});
        }
        planPath(w);
        moveWanderer(w, 0);
    }

    void moveWanderer(Wanderer& w, float dt)
    {
        if (w.rest > 0) w.rest = max(0.0f, w.rest - dt);
        else {
            float travel = dt * .7f;
            while (travel > 0 && w.step < w.path.size()) {
                auto target = w.path[w.step];
                const float dx = target.x - w.position.x, dy = target.y - w.position.y, distance = hypot(dx, dy);
                if (distance <= travel) {
                    w.position = target;
                    travel -= distance;
                    ++w.step;
                } else {
                    w.position.x += dx * travel / distance;
                    w.position.y += dy * travel / distance;
                    travel = 0;
                }
            }
            if (w.step == w.path.size()) {
                planPath(w);
                w.rest = 1 + float(wanderRandom() % 100) * .01f;
            }
        }
        auto p = project(w.position.x, w.position.y);
        w.scene->transform(Matrix{1, 0, p.x - OriginX, 0, 1, p.y - OriginY, 0, 0, 1});
        Paint* next = nullptr;
        for (size_t i = 0; i < blocks.size(); ++i) {
            const auto& b = blocks[i];
            if ((b.x >= w.position.x && b.y + b.d > w.position.y) || (b.y >= w.position.y && b.x + b.w > w.position.x)) {
                next = masonry[i];
                break;
            }
        }
        if (next != w.next) {
            w.scene->ref();
            world->remove(w.scene);
            world->add(w.scene, next);
            w.scene->unref();
            w.next = next;
        }
        const auto tint = LightColors[selectedLight];
        auto lit = [&](Color base, Color response, float amount) {
            return Color{uint8_t(min(255.0f, base.r + amount * response.r * tint.r / 135)),
                         uint8_t(min(255.0f, base.g + amount * response.g * tint.g / 95)),
                         uint8_t(min(255.0f, base.b + amount * response.b * tint.b / 45))};
        };
        const array<Color, 3> colors = {{{23, 37, 72}, {15, 26, 55}, {45, 65, 110}}};
        const V center{w.position.x, w.position.y, w.round ? 17.0f : .25f * TileX * 1.41421356f};
        const V direction{(light.x - center.x) * TileX, (light.y - center.y) * TileX, lightHeight - center.z};
        float illumination = active ? exp(-dot(direction, direction) / 26000) / max(1.0f, sqrt(dot(direction, direction))) : 0;
        for (const auto& volume : shadowVolumes) {
            bool shadowed = true;
            for (auto plane : volume.planes)
                if (dot(plane.n, center) > plane.d) {
                    shadowed = false;
                    break;
                }
            if (shadowed) {
                illumination = 0;
                break;
            }
        }
        castShadow(w, clamp(illumination * sqrt(dot(direction, direction)), 0.0f, 1.0f));
        if (w.round) {
            // Use visible proximity to the cursor light, independent of its world height.
            const auto source = project(light.x, light.y, lightHeight);
            const auto sphere = project(w.position.x, w.position.y, 17);
            float distance = clamp((hypot(source.x - sphere.x, source.y - sphere.y) - 20) / 120, 0.0f, 1.0f);
            const float opacity = active ? distance * distance * (3 - 2 * distance) : 1;
            w.contactShadow->opacity(uint8_t(255 * opacity));
            auto fill = RadialGradient::gen();
            const float amount = clamp(illumination * sqrt(dot(direction, direction)), 0.0f, 1.0f);
            const float sx = direction.x - direction.y;
            const float sy = (direction.x + direction.y) * TileY / TileX - direction.z;
            const float length = max(1.0f, hypot(sx, sy));
            const float hx = OriginX + (active ? sx / length * 6 : -4);
            const float hy = OriginY - 17 + (active ? sy / length * 6 : -5);
            fill->radial(hx, hy, 25.5f, hx, hy, 0);
            // Dark burgundy in shade, with a warm glossy highlight toward the light.
            auto stop = [&](float offset, Color base, Color response) {
                const auto c = lit(base, response, amount);
                return Fill::ColorStop{offset, c.r, c.g, c.b, 255};
            };
            const Fill::ColorStop stops[] = {
                stop(0, {75, 25, 34}, {170, 170, 125}),
                stop(.18f, {67, 15, 25}, {135, 52, 35}),
                stop(.55f, {43, 9, 18}, {70, 20, 16}),
                stop(1, {18, 4, 9}, {15, 0, 0})};
            fill->colorStops(stops, 4);
            w.faces[0]->fill(fill);
            return;
        }
        const float facing[] = {direction.x, direction.y, direction.z};
        for (size_t i = 0; i < w.faces.size(); ++i) {
            float amount = max(0.0f, facing[i]) * illumination;
            const auto c = lit(colors[i], {65, 55, 25}, amount);
            w.faces[i]->fill(c.r, c.g, c.b);
        }
    }

    bool content(Canvas* canvas, const App::Size& size) override
    {
        scaleX = size.w / 1600.0f;
        scaleY = size.h / 1024.0f;
        // The backdrop stays fixed while the dungeon camera zooms.
        auto bg = Shape::gen();
        bg->appendRect(0, 0, float(size.w), float(size.h));
        bg->fill(0, 0, 0);
        canvas->add(bg);
        world = Scene::gen();
        updateView();
        canvas->add(world);
        // Floor tiles, then depth-sorted masonry.
        for (int x = 0; x < MapWidth; ++x)
            for (int y = 0; y < MapHeight; ++y)
                if (floorAt(x, y)) {
                    float X = x, Y = y;
                    int variation = (x * 17 + y * 29) % 11;
                    Color color{uint8_t(49 + variation), uint8_t(56 + variation), uint8_t(61 + variation)};
                    auto tile = polygon(world,
                                        {{X + .01f, Y + .01f, 0}, {X + .99f, Y + .01f, 0}, {X + .99f, Y + .99f, 0}, {X + .01f, Y + .99f, 0}},
                                        color, .5f);
                    addReceiver(world, tile,
                                {{X + .01f, Y + .01f, 0}, {X + .99f, Y + .01f, 0}, {X + .99f, Y + .99f, 0}, {X + .01f, Y + .99f, 0}},
                                {X + .5f, Y + .5f, 0}, {0, 0, 1}, color, -1);
                    auto boundary = [&](Point a, Point b, bool tall) {
                        const bool alongX = a.y == b.y;
                        float bx = min(a.x, b.x), by = min(a.y, b.y);
                        // Walls occupy the outside of the playable floor, leaving the doorway clear.
                        if (tall) {
                            if (alongX)
                                by -= .23f;
                            else
                                bx -= .23f;
                        }
                        float w = alongX ? 1 : .23f;
                        const float d = alongX ? .23f : 1;
                        if (alongX) {
                            // Horizontal walls own convex corner caps; vertical walls own
                            // concave intersections. This avoids both holes and overlapping bricks.
                            const int outsideY = tall ? y - 1 : y + 1;
                            const float left = !floorAt(x - 1, y) ? -.23f
                                : floorAt(x - 1, outsideY)        ? .23f
                                                                  : 0;
                            const float right = !floorAt(x + 1, y) ? .23f
                                : floorAt(x + 1, outsideY)         ? -.23f
                                                                   : 0;
                            bx += left;
                            w += right - left;
                        }
                        blocks.push_back({bx, by, w, d, 0, 74.5f, {78, 85, 90}, !tall, false, -1, true});
                    };
                    if (!floorAt(x, y - 1))
                        boundary({X, Y}, {X + 1, Y}, true);
                    if (!floorAt(x - 1, y))
                        boundary({X, Y}, {X, Y + 1}, true);
                    if (!floorAt(x, y + 1))
                        boundary({X, Y + 1}, {X + 1, Y + 1}, false);
                    if (!floorAt(x + 1, y))
                        boundary({X + 1, Y}, {X + 1, Y + 1}, false);
                }
        movingShadows = Scene::gen();
        auto floorClip = Shape::gen();
        auto clipArea = [&](Area a) {
            const float x = a.x, y = a.y, w = a.w, h = a.h;
            appendPolygon(floorClip, array<V, 4>{{{x, y, 0}, {x + w, y, 0}, {x + w, y + h, 0}, {x, y + h, 0}}});
        };
        for (auto area : Rooms)
            clipArea(area);
        for (auto area : Passages)
            clipArea(area);
        floorClip->fill(255, 255, 255);
        movingShadows->clip(floorClip);
        world->add(movingShadows);
        // Join collinear wall runs before creating geometry or shadow volumes.
        for (size_t i = 0; i < blocks.size(); ++i) {
            auto& a = blocks[i];
            for (size_t j = i + 1; j < blocks.size();) {
                const auto b = blocks[j];
                constexpr float epsilon = .0001f;
                const bool horizontal = abs(a.d - .23f) < epsilon && abs(b.d - a.d) < epsilon
                    && abs(a.y - b.y) < epsilon && (abs(a.x + a.w - b.x) < epsilon || abs(b.x + b.w - a.x) < epsilon);
                const bool vertical = abs(a.w - .23f) < epsilon && abs(b.w - a.w) < epsilon
                    && abs(a.x - b.x) < epsilon && (abs(a.y + a.d - b.y) < epsilon || abs(b.y + b.d - a.y) < epsilon);
                if (a.frontWall != b.frontWall || (!horizontal && !vertical)) {
                    ++j;
                    continue;
                }
                const float X = max(a.x + a.w, b.x + b.w), Y = max(a.y + a.d, b.y + b.d);
                a.x = min(a.x, b.x);
                a.y = min(a.y, b.y);
                a.w = X - a.x;
                a.d = Y - a.y;
                blocks.erase(blocks.begin() + j);
                j = i + 1;
            }
            auto caster = a;
            caster.h = 75;
            a.caster = addSolid(caster);
        }
        constexpr float pillarThickness = 0.6f;
        auto pillar = [&](float x, float y) {
            const float width = .65f * pillarThickness, capWidth = .85f * pillarThickness;
            const float overhang = .1f * pillarThickness;
            // Shrink around the existing center, retaining all vertical dimensions.
            x += (.65f - width) / 2;
            y += (.65f - width) / 2;
            const int bodyCaster = addSolid({x, y, width, width, 0, 84, {0, 0, 0}});
            const int capCaster = addSolid({x - overhang, y - overhang, capWidth, capWidth, 84, 10, {0, 0, 0}});
            // Keep the existing three lighting samples along the pillar height.
            constexpr float levels[] = {0, 34, 59, 84};
            for (int k = 0; k < 3; ++k)
                blocks.push_back(
                    {x, y, width, width, levels[k], levels[k + 1] - levels[k], {77, 85, 90}, false, false, bodyCaster});
            blocks.push_back({x - overhang, y - overhang, capWidth, capWidth, 84, 10, {101, 106, 107}, false, false, capCaster});
        };
        const auto& firstRoom = Rooms[0];
        pillar(firstRoom.x + firstRoom.w * .5f - .325f, firstRoom.y + firstRoom.h * .5f - .325f);
        pillar(3.0f, 13.0f);
        pillar(7.0f, 17.0f);
        auto roundPillar = [&](float x, float y, float radius, float height) {
            radius *= pillarThickness;
            Block block{x - radius, y - radius, radius * 2, radius * 2, 0, height, {98, 106, 109}, false, true};
            block.caster = addSolid(block);
            blocks.push_back(block);
        };
        roundPillar(13.5f, 2.5f, .45f, 86);
        roundPillar(17.5f, 2.5f, .45f, 86);
        roundPillar(13.5f, 5.5f, .45f, 86);
        roundPillar(17.5f, 5.5f, .45f, 86);
        roundPillar(12.5f, 18.0f, .6f, 94);
        roundPillar(18.5f, 16.5f, .6f, 94);
        stable_sort(blocks.begin(), blocks.end(), [](const Block& a, const Block& b) {
            float da = a.x + a.y + a.w + a.d, db = b.x + b.y + b.w + b.d;
            return abs(da - db) > .001f ? da < db : a.z < b.z;
        });
        // Long walls cannot be ordered by their farthest corner alone: a rear
        // wall could otherwise cover a column halfway along it.
        const size_t count = blocks.size();
        vector<vector<size_t>> after(count);
        vector<int> dependencies(count, 0);
        auto behind = [](const Block& a, const Block& b) {
            constexpr float epsilon = .0001f;
            return a.x + a.w <= b.x + epsilon || a.y + a.d <= b.y + epsilon
                || a.z + a.h <= b.z + epsilon;
        };
        for (size_t i = 0; i < count; ++i)
            for (size_t j = i + 1; j < count; ++j) {
                bool ij = behind(blocks[i], blocks[j]), ji = behind(blocks[j], blocks[i]);
                if (ij == ji) continue;
                size_t first = ij ? i : j, last = ij ? j : i;
                after[first].push_back(last);
                ++dependencies[last];
            }
        vector<Block> ordered;
        vector<bool> emitted(count, false);
        for (size_t n = 0; n < count; ++n) {
            size_t next = count;
            for (size_t i = 0; i < count; ++i)
                if (!emitted[i] && dependencies[i] == 0) {
                    next = i;
                    break;
                }
            if (next == count)  // Keep deterministic ordering for ambiguous overlapping solids.
                for (size_t i = 0; i < count; ++i)
                    if (!emitted[i]) {
                        next = i;
                        break;
                    }
            emitted[next] = true;
            ordered.push_back(blocks[next]);
            for (auto i : after[next])
                --dependencies[i];
        }
        blocks = std::move(ordered);
        for (const auto& b : blocks)
            box(b);
        lamp = Scene::gen();
        world->add(lamp);
        lightHalo = Shape::gen();
        lightHalo->appendCircle(0, 0, 34, 34);
        lamp->add(lightHalo);
        lightDot = Shape::gen();
        lightDot->appendCircle(0, 0, 3.5f, 3.5f);
        lamp->add(lightDot);
        colorLamp(lightHalo, lightDot, selectedLight);
        canvas->add(title("ThorVG VFX Demo - Light", 20, float(size.h) - 20, 150, 160, 169));
        illuminate();
        for (int id = 0; id < NavWidth * NavHeight; ++id) {
            walkable[0][id] = wandererFits(navPoint(id), false);
            walkable[1][id] = wandererFits(navPoint(id), true);
        }
        createWanderer(wanderers[0], {15.75f, 3.75f}, 1, false);
        createWanderer(wanderers[1], {5.25f, 15.25f}, 2, true);
        createLightMenu(canvas);
        return true;
    }
    bool clickdown(Canvas* canvas, float x, float y, uint8_t) override
    {
        dragging = false;
        const Point p{float(x) / scaleX, float(y) / scaleY};
        menuPressed = overLightMenu(p);
        if (menuPressed) {
            const int index = int((p.x - MenuX) / MenuPitch);
            if (p.x - MenuX - index * MenuPitch <= MenuSize) {
                selectedLight = index;
                selectionDirty = true;
                dirty = true;
            }
            return false;
        }
        motion(canvas, x, y);
        dragging = true;
        return false;
    }

    bool clickup(Canvas* canvas, float x, float y, uint8_t) override
    {
        if (menuPressed) {
            menuPressed = false;
            return false;
        }
        motion(canvas, x, y);
        dragging = false;
        return false;
    }

    bool motion(Canvas*, float x, float y) override
    {
        const Point next{float(x) / scaleX, float(y) / scaleY};
        if (menuPressed) return false;
        if (dragging) {
            viewOffset.x += next.x - cursor.x;
            viewOffset.y += next.y - cursor.y;
        }
        cursor = next;
        cursorKnown = true;
        trackLight();
        dirty = true;
        return false;
    }

    bool wheel(Canvas*, float, float steps) override
    {
        if (steps == 0 || overLightMenu(cursor))
            return false;
        const float next = clamp(zoom * pow(1.12f, float(clamp(steps, -40.0f, 40.0f))), MinZoom, MaxZoom);
        if (next == zoom)
            return false;
        // Preserve the map point under the cursor, including several wheel events per frame.
        const Point anchor{(cursor.x - viewOffset.x) / zoom, (cursor.y - viewOffset.y) / zoom};
        viewOffset = {cursor.x - anchor.x * next, cursor.y - anchor.y * next};
        zoom = next;
        trackLight();
        dirty = true;
        return false;
    }
    bool update(Canvas* canvas, size_t elapsed) override
    {
        const size_t delta = elapsed >= lastFrame ? elapsed - lastFrame : 0;
        if (!dirty && delta < 16) return false;
        if (selectionDirty) updateSelection();
        if (dirty) {
            updateView();
            illuminate();
        }
        // Both objects share navigation; static dungeon lighting stays cached.
        for (auto& w : wanderers)
            moveWanderer(w, min(float(delta) * .001f, .08f));
        lastFrame = elapsed;
        canvas->update();
        return true;
    }
    bool keydown(Canvas*, toolkit::Key key) override
    {
        if (key == toolkit::Key::Escape)
            quit();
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
