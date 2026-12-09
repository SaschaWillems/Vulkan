/*
 * Copyright (C) 2018 by Sascha Willems - www.saschawillems.de
 *
 * Copyright (C) 2026 by luzehui
 *
 * This code is licensed under the MIT license (MIT) (http://opensource.org/licenses/MIT)
 */
#version 450
#extension GL_GOOGLE_include_directive : require
layout(binding = 0) uniform sampler2D lettering;
layout(push_constant) uniform Parameters {
    vec4 viewport;       // width, height, curl progress, radius (paper-width units)
    ivec4 frontDate;     // year, month, day, weekday (Sunday = 0)
    ivec4 nextDate;
    vec4 style;          // shadow strength, curl angle in radians, reserved, reserved
} pc;
layout(location = 0) out vec4 outColor;
#include "atlas.glsl"

const vec3 paper = vec3(0.981, 0.974, 0.939);
const vec3 ink = vec3(0.64, 0.215, 0.185);
const vec3 graphite = vec3(0.32, 0.34, 0.30);
const vec2 pageSize = vec2(0.46, 0.59);
const vec2 pageOrigin = vec2(-0.23, -0.295);
const float PI = 3.14159265359;
float aa;

float boxDistance(vec2 p, vec2 size) {
    vec2 d = abs(p - size * 0.5) - size * 0.5;
    return length(max(d, 0.0)) + min(max(d.x, d.y), 0.0);
}
float mask(float d) { return 1.0 - smoothstep(-aa, aa, d); }
float glyph(vec2 p, vec2 origin, float h, int id) {
    vec4 r = atlasRects[id];
    vec2 uv = (p - origin) / vec2(h * r.z / r.w, h);
    if (any(lessThan(uv, vec2(0))) || any(greaterThan(uv, vec2(1)))) return 0.0;
    return texture(lettering, (r.xy + uv * r.zw) / vec2(textureSize(lettering, 0))).r;
}
float centered(vec2 p, vec2 center, float h, int id) {
    vec4 r = atlasRects[id];
    return glyph(p, center - vec2(h * r.z / r.w, h) * 0.5, h, id);
}
float number(vec2 p, vec2 center, float h, int value, int count) {
    float advance = h * 0.64;
    float result = 0;
    for (int i = 0; i < count; ++i) {
        int divisor = 1;
        for (int j = 1; j < count - i; ++j) divisor *= 10;
        result = max(result, centered(p, center + vec2((float(i) - float(count - 1) * 0.5) * advance, 0), h, DIGIT_0 + (value / divisor) % 10));
    }
    return result;
}
float grain(vec2 p) {
    return fract(sin(dot(floor(p * 1700.0), vec2(127.1, 311.7))) * 43758.5453) - 0.5;
}
vec3 pageColor(vec2 uv, ivec4 date) {
    vec3 c = paper + grain(uv) * 0.009;
    c *= 1.0 - 0.012 * uv.y;
    float header = 1.0 - smoothstep(0.139, 0.141, uv.y);
    c = mix(c, ink, header);
    if (uv.y >= 0.050 && uv.y <= 0.089) {
        float month = glyph(uv, vec2(0.068, 0.050), 0.039, MONTH_0 + date.y - 1);
        float year = number(uv, vec2(0.875, 0.070), 0.030, date.x, 4);
        c = mix(c, paper, max(month, year));
    }
    if (uv.y >= 0.31 && uv.y <= 0.67) {
        c = mix(c, ink, number(uv, vec2(0.50, 0.49), 0.36, date.z, 2));
    }
    if (uv.y >= 0.766 && uv.y <= 0.794) {
        c = mix(c, graphite, centered(uv, vec2(0.50, 0.78), 0.028, WEEKDAY_0 + date.w));
    }
    float border = 1.0 - smoothstep(0.002, 0.004, min(min(uv.x, 1.0 - uv.x), 1.0 - uv.y));
    return mix(c, vec3(0.77, 0.77, 0.71), border * 0.5);
}

// Cylinder projection: d = radius * sin(theta), arc length = radius * theta.
// At theta = PI, the sheet continues as a flat tail.
bool curledSurface(vec2 p, float axis, vec2 n, float radius, out vec2 source, out float theta, out float z) {
    float s = dot(p - vec2(1, 0), n);
    float d = axis - s;
    if (d < 0.0) {
        theta = PI;
        source = p + n * ((2.0 * axis - s - PI * radius) - s);
        z = 2.0 * radius;
        return boxDistance(source, vec2(1, pageSize.y / pageSize.x)) < 0.0;
    }
    if (d > radius) return false;
    float angle = asin(clamp(d / radius, 0.0, 1.0));
    theta = PI - angle;
    source = p + n * ((axis - radius * theta) - s);
    if (boxDistance(source, vec2(1, pageSize.y / pageSize.x)) > 0.0) {
        theta = angle;
        source = p + n * ((axis - radius * theta) - s);
    }
    z = radius * (1.0 - cos(theta));
    return boxDistance(source, vec2(1, pageSize.y / pageSize.x)) < 0.0;
}

void main() {
    float scale = min(pc.viewport.y, pc.viewport.x / 0.72);
    vec2 p = (gl_FragCoord.xy - pc.viewport.xy * 0.5) / scale;
    aa = 0.75 / scale;
    vec3 color = vec3(0.926, 0.929, 0.889);
    color += 0.023 * exp(-dot(p, p) * 3.0) + grain(p) * 0.005;

    vec2 q = p - pageOrigin;
    float pageDistance = boxDistance(q, pageSize);
    float contact = exp(-max(0.0, boxDistance(q - vec2(0.004, 0.012), pageSize)) * 110.0);
    color *= 1.0 - contact * 0.14 * pc.style.x;
    for (int i = 3; i >= 1; --i) {
        vec2 offset = vec2(0.0015, 0.004) * float(i);
        float layer = mask(boxDistance(q - offset, pageSize));
        color = mix(color, paper * (0.92 + 0.019 * float(i)), layer);
    }

    float coverage = mask(pageDistance);
    vec2 uv = q / pageSize;
    float progress = clamp(pc.viewport.z, 0.0, 1.0);
    if (coverage > 0.0) {
        ivec4 date = progress < 0.0001 ? pc.frontDate : pc.nextDate;
        color = mix(color, pageColor(uv, date), coverage);
    }
    if (progress >= 0.0001 && progress < 0.9999) {
        vec2 n = vec2(-cos(pc.style.y), sin(pc.style.y));
        vec2 pos = q / pageSize.x;
        float radius = pc.viewport.w;
        float extent = dot(vec2(-1.0, pageSize.y / pageSize.x), n);
        float axis = mix(-radius, extent + PI * radius + 0.02, progress);
        float s = dot(pos - vec2(1, 0), n);
        float flatCoverage = smoothstep(axis - aa / pageSize.x, axis + aa / pageSize.x, s);
        float frontCoverage = coverage * flatCoverage;
        if (frontCoverage > 0.0) {
            color = mix(color, pageColor(uv, pc.frontDate), frontCoverage);
        }

        vec2 shadowSource; float shadowTheta, shadowHeight;
        vec2 shadowPos = pos - vec2(0.026, 0.045);
        bool shadowHit = curledSurface(shadowPos, axis, n, radius, shadowSource, shadowTheta, shadowHeight);
        if (shadowHit) {
            float edge = -boxDistance(shadowSource, vec2(1, pageSize.y / pageSize.x));
            float softness = 0.012 + shadowHeight * 0.18;
            color *= 1.0 - pc.style.x * 0.21 * smoothstep(0.0, softness, edge);
        }
        // Contact occlusion.
        color *= 1.0 - coverage * pc.style.x * 0.16 * exp(-abs(s - axis + radius) * 75.0);

        vec2 source; float theta, z;
        if (curledSurface(pos, axis, n, radius, source, theta, z)) {
            vec2 sourceUV = source / vec2(1, pageSize.y / pageSize.x);
            vec3 front = pageColor(sourceUV, pc.frontDate);
            vec3 surface;
            if (theta > PI * 0.5) {
                // Ink bleed-through.
                surface = mix(paper, front, 0.045);
                surface *= 0.86 + 0.14 * abs(cos(theta));
            } else {
                surface = front * (0.80 + 0.20 * cos(theta));
            }
            surface += 0.075 * pow(max(sin(theta), 0.0), 14.0);
            float edge = boxDistance(source, vec2(1, pageSize.y / pageSize.x));
            float paperEdge = 1.0 - smoothstep(-0.004, -0.001, edge);
            surface = mix(paper * 0.83, surface, paperEdge);
            float silhouette = 1.0 - smoothstep(radius - aa / pageSize.x, radius + aa / pageSize.x, axis - s);
            color = mix(color, surface, silhouette);
        }
    }

    outColor = vec4(color, 1.0);
}
