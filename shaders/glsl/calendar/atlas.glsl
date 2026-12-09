/*
 * Copyright (C) 2018 by Sascha Willems - www.saschawillems.de
 *
 * Copyright (C) 2026 by luzehui
 *
 * This code is licensed under the MIT license (MIT) (http://opensource.org/licenses/MIT)
 */
// Glyph rectangles (x, y, width, height) in atlas pixels.
const int DIGIT_0 = 0;
const int MONTH_0 = 10;
const int WEEKDAY_0 = 22;
const vec4 atlasRects[29] = vec4[](
    vec4(2, 2, 96, 150),
    vec4(101, 2, 55, 147),
    vec4(159, 2, 88, 158),
    vec4(250, 2, 87, 150),
    vec4(340, 2, 102, 147),
    vec4(445, 2, 90, 147),
    vec4(538, 2, 95, 150),
    vec4(636, 2, 83, 150),
    vec4(722, 2, 94, 150),
    vec4(819, 2, 95, 150),
    vec4(2, 163, 136, 27),
    vec4(141, 163, 154, 27),
    vec4(298, 163, 106, 27),
    vec4(407, 163, 87, 26),
    vec4(497, 163, 64, 26),
    vec4(564, 163, 78, 27),
    vec4(645, 163, 73, 27),
    vec4(721, 163, 122, 27),
    vec4(846, 163, 176, 27),
    vec4(2, 193, 141, 27),
    vec4(146, 193, 162, 27),
    vec4(311, 193, 161, 27),
    vec4(475, 193, 221, 29),
    vec4(699, 193, 228, 29),
    vec4(2, 225, 234, 29),
    vec4(239, 225, 274, 29),
    vec4(516, 225, 252, 29),
    vec4(771, 225, 207, 29),
    vec4(2, 257, 251, 29)
);
