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
    struct Letter
    {
        Text *tube, *halo, *bloom, *reflection, *reflectionHalo, *reflectionBloom;
        Shape *spill, *floorSpill;
        float phase, speed;
    };
    static constexpr size_t MaxLetters = 22;  // 65px per character, with room for the glow.
    static constexpr float signBaseline = 1024 * 0.5f;
    static constexpr float signClearance = 36;
    static constexpr float floorHeight = (1024 - signBaseline - signClearance) * 0.8f;
    static constexpr float floorY = 1024 - floorHeight;
    struct LetterStyle
    {
        int color;
        float phase, speed;
    };
    string phrase = "Type Yourself";
    vector<LetterStyle> styles;
    Scene* signScene = nullptr;
    Scene* wallSpills = nullptr;
    bool leftShift = false, rightShift = false;
    vector<Letter> letters;
    mt19937 random{std::random_device{}()};
    size_t previous = 0;

    float range(float low, float high)
    {
        return uniform_real_distribution<float>(low, high)(random);
    }

    Text* glyph(Scene* scene, char letter, float x, float y, Color color, float outline = 0)
    {
        auto text = Text::gen();
        const char value[] = {letter, 0};
        text->font("PublicSans-Regular");
        text->size(88);
        text->text(value);
        text->layout(65, 160);
        text->align(0.5f, 0);
        TextMetrics fontMetrics{};
        text->metrics(fontMetrics);
        // Place the font baseline at y, preserving each glyph's descender.
        text->translate(x, y - fontMetrics.ascent);
        text->fill(color.r, color.g, color.b);
        if (outline > 0) text->outline(outline, color.r, color.g, color.b);
        scene->add(text);
        return text;
    }

    void buildSign(Canvas* canvas, const App::Size& size)
    {
        auto scene = Scene::gen();
        const Matrix fit{size.w / 1600.0f, 0, 0, 0, size.h / 1024.0f, 0, 0, 0, 1};
        scene->transform(fit);
        canvas->add(scene);
        auto wall = Shape::gen();
        wall->appendRect(0, 0, 1600, 1024);
        wall->fill(5, 12, 19);
        scene->add(wall);
        auto wallLightMask = Scene::gen();
        auto mortarMask = Shape::gen();
        mortarMask->appendRect(0, 0, 1600, floorY);
        mortarMask->fill(255, 255, 255, 155);
        wallLightMask->add(mortarMask);
        auto brickMask = Shape::gen();
        brickMask->fill(255, 255, 255);
        wallLightMask->add(brickMask);
        // Staggered dark masonry, with recessed mortar and a faint top bevel.
        for (int row = 0; row < 31; ++row) {
            float x = row % 2 ? -85 : -10;
            const float y = row * 35.0f;
            while (x < 1600) {
                const float width = range(100, 205);
                const float centerX = x + width * 0.5f;
                const float proximity = exp(-pow((centerX - 800) / 640, 4)
                                            - pow((y + 17 - (signBaseline - 44)) / 165, 2));
                const float shade = range(0.75f, 1.20f) * (1 + 0.15f * proximity);
                auto brick = Shape::gen();
                brick->appendRect(x + 3, y + 3, width - 6, 29, 2, 2);
                if (y + 32 < floorY) brickMask->appendRect(x + 3, y + 3, width - 6, 29, 2, 2);
                auto fill = LinearGradient::gen();
                fill->linear(0, y, 0, y + 33);
                const Fill::ColorStop stops[] = {
                    {0, uint8_t(24 * shade), uint8_t(44 * shade), uint8_t(56 * shade), 255},
                    {0.18f, uint8_t(16 * shade), uint8_t(30 * shade), uint8_t(40 * shade), 255},
                    {1, uint8_t(9 * shade), uint8_t(19 * shade), uint8_t(29 * shade), 255}};
                fill->colorStops(stops, 3);
                brick->fill(fill);
                scene->add(brick);
                auto seam = Shape::gen();
                seam->moveTo(x + 7, y + 5);
                seam->lineTo(x + width - 9, y + 5 + range(-1, 1));
                seam->strokeWidth(1);
                seam->strokeFill(53, 74, 88, uint8_t(range(25, 65)));
                scene->add(seam);
                x += width;
            }
        }
        auto vignette = Shape::gen();
        vignette->appendRect(0, 0, 1600, 1024);
        auto shade = RadialGradient::gen();
        shade->radial(800, 512, 950, 800, 512, 0);
        const Fill::ColorStop dim[] = {
            {0, 0, 0, 0, 128}, {0.45f, 0, 0, 0, 165}, {0.78f, 0, 0, 0, 225}, {1, 0, 0, 0, 250}};
        shade->colorStops(dim, 4);
        vignette->fill(shade);
        scene->add(vignette);

        auto floor = Shape::gen();
        floor->appendRect(0, floorY - 16, 1600, 1024 - floorY + 16);
        auto floorFill = LinearGradient::gen();
        floorFill->linear(0, floorY, 0, 1024);
        const Fill::ColorStop floorStops[] = {
            {0, 9, 17, 24, 255}, {0.12f, 17, 26, 34, 255}, {0.48f, 10, 17, 24, 255}, {1, 4, 8, 13, 255}};
        floorFill->colorStops(floorStops, 4);
        floor->fill(floorFill);
        auto floorEdge = Shape::gen();
        floorEdge->appendRect(0, floorY - 16, 1600, 1024 - floorY + 16);
        auto edgeFade = LinearGradient::gen();
        edgeFade->linear(0, floorY - 16, 0, floorY + 20);
        const Fill::ColorStop edgeStops[] = {{0, 255, 255, 255, 0}, {1, 255, 255, 255, 255}};
        edgeFade->colorStops(edgeStops, 2);
        floorEdge->fill(edgeFade);
        floor->mask(floorEdge, MaskMethod::Alpha);
        scene->add(floor);
        auto joints = Shape::gen();
        joints->fill(0, 0, 0, 0);
        joints->strokeFill(67, 79, 94, 22);
        joints->strokeWidth(1);
        for (int x = -1000; x <= 2600; x += 400) {
            joints->moveTo(800 + (x - 800) * 0.32f, floorY);
            joints->lineTo(float(x), 1024);
        }
        for (float depth : {0.174f, 0.449f, 0.893f}) {
            const float y = floorY + (1024 - floorY) * depth;
            joints->moveTo(0, y);
            joints->lineTo(1600, y);
        }
        scene->add(joints);
        wallSpills = Scene::gen();
        wallSpills->mask(wallLightMask, MaskMethod::Alpha);
        scene->add(wallSpills);
        signScene = Scene::gen();
        scene->add(signScene);
        rebuildLetters();
    }

    void rebuildLetters()
    {
        letters.clear();
        signScene->remove();
        wallSpills->remove();
        auto scene = signScene;
        auto floorSpills = Scene::gen();
        scene->add(floorSpills);
        auto reflectedLight = Scene::gen();
        scene->add(reflectedLight);
        auto reflections = Scene::gen();
        reflectedLight->add(reflections);
        // Mirror beneath the wall/floor junction and compress the reflected height.
        const Matrix mirror{1, 0, 0, 0, -0.8f, floorY * 1.8f, 0, 0, 1};
        reflections->transform(mirror);
        // Reflect the luminous tube and its two scales of colored glow together.
        auto reflectionHalos = Scene::gen();
        reflections->add(reflectionHalos);
        reflectionHalos->add(SceneEffect::GaussianBlur, 16.0, 0, 0, 70);
        auto reflectionBlooms = Scene::gen();
        reflections->add(reflectionBlooms);
        reflectionBlooms->add(SceneEffect::GaussianBlur, 4.5, 0, 0, 70);
        auto reflectionTubes = Scene::gen();
        reflections->add(reflectionTubes);
        reflectionTubes->add(SceneEffect::GaussianBlur, 1.5, 0, 0, 70);

        auto spills = wallSpills;
        auto shadows = Scene::gen();
        scene->add(shadows);
        shadows->add(SceneEffect::GaussianBlur, 3.0, 0, 0, 70);
        auto halos = Scene::gen();
        scene->add(halos);
        halos->add(SceneEffect::GaussianBlur, 22.0, 0, 0, 70);
        auto blooms = Scene::gen();
        scene->add(blooms);
        blooms->add(SceneEffect::GaussianBlur, 4.0, 0, 0, 70);
        auto tubes = Scene::gen();
        scene->add(tubes);
        constexpr float pitch = 65;
        const float left = (1600 - phrase.size() * pitch) * 0.5f;
        constexpr array<Color, 8> colors = {{{255, 47, 156}, {42, 193, 255}, {255, 171, 30}, {88, 255, 134}, {185, 97, 255}, {255, 83, 49}, {37, 243, 217}, {255, 224, 51}}};
        float reflectionNear = 1024, reflectionFar = floorY;
        const float reflectedBaseline = floorY + 0.8f * (floorY - signBaseline);
        styles.resize(min(styles.size(), phrase.size()));
        while (styles.size() < phrase.size()) {
            int index = int(range(0, float(colors.size())));
            if (!styles.empty() && index == styles.back().color) index = (index + 1) % colors.size();
            styles.push_back({index, range(0, 2 * Pi), range(0.45f, 0.9f)});
        }
        for (size_t i = 0; i < phrase.size(); ++i) {
            if (phrase[i] == ' ') continue;
            const auto& style = styles[i];
            const auto color = colors[style.color];
            const float x = left + i * pitch, y = signBaseline;
            auto spill = Shape::gen();
            spill->appendCircle(0, 0, 1, 1);
            auto fill = RadialGradient::gen();
            fill->radial(0, 0, 1, 0, 0, 0);
            const Fill::ColorStop stops[] = {
                {0, color.r, color.g, color.b, 80}, {0.3f, color.r, color.g, color.b, 46}, {0.7f, color.r, color.g, color.b, 12}, {1, color.r, color.g, color.b, 0}};
            fill->colorStops(stops, 4);
            spill->fill(fill);
            const Matrix placement{110, 0, x + pitch * 0.5f, 0, 150, y - 44, 0, 0, 1};
            spill->transform(placement);
            spills->add(spill);
            auto floorSpill = Shape::gen();
            floorSpill->appendCircle(0, 0, 1, 1);
            floorSpill->fill(fill->duplicate());
            const Matrix floorPlacement{95, 0, x + pitch * 0.5f, 0, 55, floorY + 55, 0, 0, 1};
            floorSpill->transform(floorPlacement);
            floorSpills->add(floorSpill);
            const Color tubeColor{uint8_t(195 + color.r * 0.23f), uint8_t(195 + color.g * 0.23f), uint8_t(195 + color.b * 0.23f)};
            auto reflectionHalo = glyph(reflectionHalos, phrase[i], x, y, color, 5);
            auto reflectionBloom = glyph(reflectionBlooms, phrase[i], x, y, color, 2.5f);
            auto reflection = glyph(reflectionTubes, phrase[i], x, y, tubeColor);
            reflection->outline(0.8f, color.r, color.g, color.b);
            GlyphMetrics metrics{};
            const char character[] = {phrase[i], 0};
            reflection->metrics(character, metrics);
            reflectionNear = min(reflectionNear, reflectedBaseline + 0.8f * metrics.min.y);
            reflectionFar = max(reflectionFar, reflectedBaseline + 0.8f * metrics.max.y);
            // Offset silhouettes make the letters stand away from the wall.
            glyph(shadows, phrase[i], x + 10, y + 15, {0, 2, 5}, 3)->opacity(220);
            auto halo = glyph(halos, phrase[i], x, y, color, 4);
            auto bloom = glyph(blooms, phrase[i], x, y, color, 2);
            auto tube = glyph(tubes, phrase[i], x, y, tubeColor);
            tube->outline(1.1f, color.r, color.g, color.b);
            letters.push_back({tube, halo, bloom, reflection, reflectionHalo, reflectionBloom, spill, floorSpill, style.phase, style.speed});
        }
        if (letters.empty()) return;
        // One linear fade across the visible reflection, including its glow.
        auto fade = Shape::gen();
        fade->appendRect(0, floorY, 1600, 1024 - floorY);
        auto fadeFill = LinearGradient::gen();
        fadeFill->linear(0, reflectionNear, 0, reflectionFar);
        const Fill::ColorStop fades[] = {
            {0, 255, 255, 255, 180}, {1, 255, 255, 255, 0}};
        fadeFill->colorStops(fades, 2);
        fade->fill(fadeFill);
        reflectedLight->mask(fade, MaskMethod::Alpha);
        animate(previous * 0.001f);
    }

    void animate(float time)
    {
        for (const auto& letter : letters) {
            const float phase = time * letter.speed + letter.phase;
            const float cycle = fmod(phase, 2 * Pi);
            const float flicker = 1 - 0.65f * exp(-pow((cycle - 5.8f) / 0.035f, 2))
                - 0.35f * exp(-pow((cycle - 5.94f) / 0.025f, 2));
            const float intensity = (0.94f + 0.06f * sin(phase * 2.3f)) * flicker;
            letter.tube->opacity(uint8_t(230 + intensity * 25));
            letter.halo->opacity(uint8_t(180 * intensity));
            letter.bloom->opacity(uint8_t(220 * intensity));
            letter.spill->opacity(uint8_t(210 * intensity));
            letter.reflection->opacity(uint8_t(220 * intensity));
            letter.reflectionHalo->opacity(uint8_t(200 * intensity));
            letter.reflectionBloom->opacity(uint8_t(235 * intensity));
            letter.floorSpill->opacity(uint8_t(115 * intensity));
        }
    }

    MyApp() :
        App("ThorVG VFX Demo", {1600, 1024}, true) {}

    bool content(Canvas* canvas, const App::Size& size) override
    {
        auto text = title("ThorVG VFX Demo - Neonsign", 20, float(size.h) - 20);
        buildSign(canvas, size);
        canvas->add(text);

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

    bool keydown(Canvas* canvas, toolkit::Key key) override
    {
        if (key == Key::Escape) {
            quit();
            return false;
        }
        if (key == Key::LeftShift) {
            leftShift = true;
            return false;
        }
        if (key == Key::RightShift) {
            rightShift = true;
            return false;
        }
        if (key == Key::Backspace) {
            if (phrase.empty()) return false;
            phrase.pop_back();
        } else {
            int ch = static_cast<int>(key);
            if (ch == '1' && (leftShift || rightShift)) ch = '!';
            const bool lowercase = ch >= 'a' && ch <= 'z';
            const bool uppercase = ch >= 'A' && ch <= 'Z';
            const bool quote = ch == '\'' || ch == '"';
            if (ch != ' ' && ch != '.' && ch != '!' && !lowercase && !uppercase && !quote) return false;
            if (phrase.size() >= MaxLetters) return false;
            if (leftShift || rightShift) {
                if (lowercase) ch -= 'a' - 'A';
                else if (ch == '\'') ch = '"';
            }
            phrase += char(ch);
        }
        canvas->sync();
        rebuildLetters();
        canvas->update();
        return true;
    }

    bool keyup(Canvas*, toolkit::Key key) override
    {
        if (key == Key::LeftShift) leftShift = false;
        if (key == Key::RightShift) rightShift = false;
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