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
#include <thorvg_toolkit.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <random>
#include <vector>
#include <utility>
#include <cstring>
#include <cstdio>

using namespace std;
using namespace tvg;
using namespace tvg::toolkit;

struct Color { uint8_t r, g, b; };

constexpr float Pi = 3.14159265359f;

static inline tvg::toolkit::RenderEngine engine(int argc, char **argv)
{
    for (int i = 1; i + 1 < argc; ++i) {
        if (strcmp(argv[i], "-e") == 0) {
            if (strcmp(argv[i + 1], "sw") == 0) {
                return tvg::toolkit::RenderEngine::CPU;
            }
            if (strcmp(argv[i + 1], "gl") == 0) {
                return tvg::toolkit::RenderEngine::GL;
            }
            if (strcmp(argv[i + 1], "wg") == 0) {
                return tvg::toolkit::RenderEngine::WEBGPU;
            }
            break;
        }
    }
    return tvg::toolkit::RenderEngine::GL;
}

static inline Text* title(const char* value, float x, float y, int r = 180, int g = 185, int b = 195)
{
    Text::load("PublicSans-Regular.ttf");

    auto text = Text::gen();
    text->font("PublicSans-Regular");
    text->size(18);
    text->text(value);
    text->fill(r, g, b);
    text->translate(x, y);
    text->align(0, 1);
    return text;
}
