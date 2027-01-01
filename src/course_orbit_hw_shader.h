#ifndef KDC_COURSE_ORBIT_HW_SHADER_H
#define KDC_COURSE_ORBIT_HW_SHADER_H

/* Shaders of course_orbit_hw.c, in the common part of GLSL 3.30 and GLSL ES 3.00. */

#define KDC_GLSL(...) #__VA_ARGS__

static const char kHwVersionGl[] = "#version 330 core\n";
static const char kHwVersionEs[] = "#version 300 es\nprecision highp float;\nprecision highp int;\n"
    "precision highp sampler2D;\nprecision highp usampler2D;\n";

/* Depth / w is linear on the screen, so the rasterizer interpolates it exactly. 0 is nothing. A
 * larger depth is nearer, and the near plane is where w is KDC_CAMERA_NEAR. */
static const char kHwDepth[] = KDC_GLSL(
    uniform float perspective, depthScale;
    float mapDepth(float d) {
        return clamp(0.5 + 0.5 * depthScale * d / max(1.0 - perspective * d, 0.2), 0.0, 1.0);
    }
    float courseDepth(float mapped) {
        float q = (2.0 * mapped - 1.0) / depthScale;
        return q / (1.0 + perspective * q);
    }
);

/* A course position on the screen: `p` is from the pivot in parallel projection. */
static const char kHwProject[] = KDC_GLSL(
    uniform vec3 origin;
    uniform mat3 axes;
    uniform vec2 pivot, outputSize;
    uniform float perspective, depthScale;
    vec4 project(vec3 at) {
        vec3 p = origin + axes * at;
        float w = 1.0 - perspective * p.z;
        return vec4((pivot * 2.0 / outputSize - 1.0) * w + p.xy * 2.0 / outputSize, p.z * depthScale, w);
    }
);

/* Both passes of the course share this one, so their depths are equal. */
static const char kHwCourseVertex[] = KDC_GLSL(
    layout(location = 0) in vec3 position;
    layout(location = 1) in vec4 atlas;          /* u, v, source depth, lower edge */
    layout(location = 2) in float tolerance;
    layout(location = 3) in vec3 normal;
    layout(location = 4) in uvec2 kind;          /* colour cell; texture mode, wall side << 8 */
    uniform sampler2D cellColors;
    uniform vec2 textureOrigin;
    uniform float textureScale;
    invariant gl_Position;
    out vec4 spot;
    centroid out vec4 spotInside;                /* never past the triangle's edge */
    out vec3 world;
    flat out vec3 plain;
    flat out vec3 facing;
    flat out float slack;
    flat out ivec3 surfaceKind;                  /* texture mode, wall side, material */
    void main() {
        gl_Position = project(position);
        spot = vec4((atlas.xy - textureOrigin) * textureScale, atlas.z, (atlas.w - textureOrigin.y) * textureScale);
        spotInside = spot;
        world = position;
        vec4 cell = texelFetch(cellColors, ivec2(kind.x & 63u, kind.x >> 6), 0);
        plain = cell.rgb;
        facing = normal;
        slack = tolerance;
        surfaceKind = ivec3(int(kind.y & 255u), int(kind.y >> 8), int(cell.a * 255.0 + 0.5));
    }
);

static const char kHwSurfaceFragment[] = KDC_GLSL(
    in vec4 spot;
    centroid in vec4 spotInside;
    in vec3 world;
    flat in vec3 plain;
    flat in vec3 facing;
    flat in float slack;
    flat in ivec3 surfaceKind;
    layout(location = 0) out vec4 surface;
    void main() { surface = vec4(normalize(facing) * 0.5 + 0.5, float(surfaceKind.z) / 255.0); }
);

static const char kHwCourseFragment[] = KDC_GLSL(
    uniform usampler2D terrain, palette, wallArt;
    uniform sampler2D terrainOwner, minified;
    uniform vec2 textureOrigin, wallOrigin;
    uniform float textureScale, minifiedScale;
    uniform int samples, hasOwner, smoothTexture, textured, hasWallArt, hasMinified, lit;
    uniform float perspective;
    in vec4 spot;
    centroid in vec4 spotInside;
    in vec3 world;
    flat in vec3 plain;
    flat in vec3 facing;
    flat in float slack;
    flat in ivec3 surfaceKind;
    layout(location = 0) out vec4 color;

    vec3 paletteColor(uint index) {
        uint c = texelFetch(palette, ivec2(int(index), 0), 0).r;
        return vec3((uvec3(c) >> uvec3(16, 8, 0)) & 255u) / 255.0;
    }
    /* A texel of the flattened picture belongs to the nearest surface that it showed. */
    bool owned(ivec2 at, float sourceDepth) {
        if (hasOwner == 0) return true;
        ivec2 native = at / int(textureScale);
        if (any(greaterThanEqual(native, textureSize(terrainOwner, 0)))) return true;
        float owner = texelFetch(terrainOwner, native, 0).r;
        return owner < -3.0e38 || sourceDepth + slack >= owner;
    }
    bool within(ivec2 at) {
        return all(greaterThanEqual(at, ivec2(0))) && all(lessThan(at, textureSize(terrain, 0)));
    }
    vec3 texel(ivec2 at, float sourceDepth, vec3 other) {
        if (!within(at)) return other;
        uint index = texelFetch(terrain, at, 0).r;
        if (index != 0u && owned(at, sourceDepth)) return paletteColor(index);
        /* Perspective magnifies the rounding at a surface's border: a texel just past it takes
         * the colour of the nearest one that still shows this surface. */
        if (perspective > 0.0)
            for (int reach = 1; reach <= 2; ++reach)
                for (int k = 0; k < 4; ++k) {
                    ivec2 q = at + reach * ivec2(k == 0 ? -1 : k == 1 ? 1 : 0, k == 2 ? -1 : k == 3 ? 1 : 0);
                    if (!within(q)) continue;
                    uint near = texelFetch(terrain, q, 0).r;
                    if (near != 0u && owned(q, sourceDepth)) return paletteColor(near);
                }
        return other;
    }
    /* Pixel art keeps its hard edges, but they fall between pixels: a blend one pixel wide. */
    vec2 sharpen(vec2 part, vec2 sharp) { return clamp((part - 0.5) * sharp + 0.5, 0.0, 1.0); }

    vec3 courseTexel(vec2 at, float sourceDepth, vec2 sharp, vec3 other) {
        if (smoothTexture == 0) return texel(ivec2(floor(at)), sourceDepth, other);
        vec2 corner = floor(at - 0.5);
        ivec2 c = ivec2(corner);
        if (!within(c) || !within(c + 1)) return texel(ivec2(floor(at)), sourceDepth, other);
        vec2 part = sharpen(at - 0.5 - corner, sharp);
        return mix(mix(texel(c, sourceDepth, other), texel(c + ivec2(1, 0), sourceDepth, other), part.x),
                   mix(texel(c + ivec2(0, 1), sourceDepth, other), texel(c + ivec2(1, 1), sourceDepth, other), part.x),
                   part.y);
    }

    /* WallStripCoords in course_orbit.c. */
    vec2 wallSpot(vec2 at, float lower) {
        float side = float(surfaceKind.y);
        vec2 a = at / textureScale + textureOrigin - wallOrigin;
        float slant = mod(a.x, 32.0) / 2.0;
        float foot = a.y - (lower / textureScale + textureOrigin.y - wallOrigin.y -
                            (surfaceKind.y != 0 ? 16.0 - slant : slant));
        return vec2(64.0 * side + 16.0 + mod(a.x - 16.0, 32.0),
                    foot >= 0.0 ? 32.0 + min(foot, 15.0) : 8.0 + mod(a.y - 8.0, 16.0)) *
               (float(textureSize(wallArt, 0).x) / 128.0);
    }
    vec3 wallTexel(ivec2 at) {
        if (any(lessThan(at, ivec2(0))) || any(greaterThanEqual(at, textureSize(wallArt, 0)))) return plain;
        uint index = texelFetch(wallArt, at, 0).r;
        return index == 0u ? plain : paletteColor(index);
    }
    vec3 wallColor(vec2 spot_, float lower, vec2 sharp) {
        vec2 at = wallSpot(spot_, lower);
        vec2 corner = floor(at - 0.5);
        ivec2 c = ivec2(corner);
        if (smoothTexture == 0 || any(lessThan(c, ivec2(0))) || any(greaterThanEqual(c + 1, textureSize(wallArt, 0))))
            return wallTexel(ivec2(floor(at)));
        vec2 part = sharpen(at - 0.5 - corner, sharp);
        return mix(mix(wallTexel(c), wallTexel(c + ivec2(1, 0)), part.x),
                   mix(wallTexel(c + ivec2(0, 1)), wallTexel(c + ivec2(1, 1)), part.x), part.y);
    }
    vec3 paint(vec2 at, float sourceDepth, vec2 sharp) {
        vec3 under = plain;
        if (surfaceKind.x != 0 && hasWallArt != 0) under = wallColor(at, spotInside.w, sharp);
        return surfaceKind.x == 2 ? under : courseTexel(at, sourceDepth, sharp, under);
    }
    /* Whether nothing nearer owns a texel within the footprint of this pixel. */
    bool alone(vec2 at, float reach, float sourceDepth, float gain) {
        if (hasOwner == 0) return true;
        int level = int(ceil(log2(max(reach / textureScale, 1.0))));
        level = min(level, int(log2(float(max(textureSize(terrainOwner, 0).x, textureSize(terrainOwner, 0).y)))));
        ivec2 size = textureSize(terrainOwner, level);
        ivec2 c = ivec2(floor(at / textureScale / float(1 << level) - 0.5));
        float nearest = -3.4e38;
        for (int i = 0; i < 4; ++i)
            nearest = max(nearest, texelFetch(terrainOwner, clamp(c + ivec2(i & 1, i >> 1), ivec2(0), size - 1), level).r);
        return sourceDepth + min(slack + gain, 20.0) >= nearest;
    }
    void main() {
        /* The steps to the next pixel, from positions that go on past the edge. */
        vec4 across = dFdx(spot);
        vec4 down = dFdy(spot);
        vec3 base = plain;
        if (textured != 0 && (surfaceKind.x != 2 || hasWallArt != 0)) {
            vec2 span = vec2(length(vec2(across.x, down.x)), length(vec2(across.y, down.y)));
            vec2 sharp = clamp(1.0 / max(span, vec2(1.0e-6)), 1.0, 64.0);
            float wide = max(span.x, span.y);
            int count = perspective > 0.0 ? int(clamp(floor(wide + 0.5), 1.0, 4.0)) : samples;
            /* A sample inside the triangle, off the pixel's centre, would show where triangles meet
             * once it stands for a whole footprint. */
            if (count <= 1) {
                base = paint(spotInside.xy, spotInside.z, sharp);
            } else if (surfaceKind.x == 0 && hasMinified != 0 && within(ivec2(floor(spot.xy))) &&
                       alone(spot.xy, 2.0 * wide, spot.z, wide * (abs(across.z) + abs(down.z)))) {
                vec2 size = vec2(textureSize(minified, 0)) / minifiedScale;
                vec4 ink = textureGrad(minified, spot.xy / size, across.xy / size, down.xy / size);
                base = ink.rgb + (1.0 - ink.a) * plain;
            } else {
                base = vec3(0.0);
                for (int j = 0; j < count; ++j)
                    for (int i = 0; i < count; ++i) {
                        vec2 d = (vec2(float(i), float(j)) + 0.5) / float(count) - 0.5;
                        base += paint(spot.xy + d.x * across.xy + d.y * down.xy,
                                      spot.z + d.x * across.z + d.y * down.z, sharp);
                    }
                base /= float(count * count);
            }
        }
        if (lit != 0) base = shade(base, world * metric, normalize(facing), surfaceKind.z);
        color = vec4(base, 1.0);
    }
);

/* The course's picture with its colours, for the levels of detail: premultiplied, and half the
 * size of an enlarged one. */
static const char kHwMinifyFragment[] = KDC_GLSL(
    uniform usampler2D terrain, palette;
    uniform int step_;
    layout(location = 0) out vec4 color;
    void main() {
        vec4 sum = vec4(0.0);
        for (int y = 0; y < step_; ++y)
            for (int x = 0; x < step_; ++x) {
                uint index = texelFetch(terrain, ivec2(gl_FragCoord.xy) * step_ + ivec2(x, y), 0).r;
                if (index == 0u) continue;
                uint c = texelFetch(palette, ivec2(int(index), 0), 0).r;
                sum += vec4(vec3((uvec3(c) >> uvec3(16, 8, 0)) & 255u) / 255.0, 1.0);
            }
        color = sum / float(step_ * step_);
    }
);

/* Sprite pieces: PackPiece in course_orbit_hw.c. */
static const char kHwPieceVertex[] = KDC_GLSL(
    uniform usampler2D pieceData;
    uniform vec2 outputSize;
    uniform int firstPiece;
    flat out uvec4 info;
    flat out vec4 a;
    flat out vec4 b;
    flat out vec4 c;
    flat out vec4 d;
    flat out vec4 e;
    flat out vec4 f;
    uint word(int i) { return texelFetch(pieceData, ivec2(i & 1023, i >> 10), 0).r; }
    vec4 real(int i) { return uintBitsToFloat(uvec4(word(i), word(i + 1), word(i + 2), word(i + 3))); }
    void main() {
        int at = (firstPiece + gl_InstanceID) * 32;
        vec4 bounds = real(at);
        info = uvec4(word(at + 4), word(at + 5), word(at + 6), word(at + 7));
        a = real(at + 8); b = real(at + 12); c = real(at + 16); d = real(at + 20); e = real(at + 24); f = real(at + 28);
        vec2 corner = vec2((gl_VertexID & 1) != 0 ? bounds.y : bounds.x, (gl_VertexID & 2) != 0 ? bounds.w : bounds.z);
        gl_Position = vec4(corner / outputSize * 2.0 - 1.0, 0.0, 1.0);
    }
);

static const char kHwPieceCommon[] = KDC_GLSL(
    uniform usampler2D pieceCells, spriteAtlas, terrainMask;
    flat in uvec4 info;       /* size | samples << 8, attributes | masked << 16, first cell, mask x and y */
    flat in vec4 a;
    flat in vec4 b;
    flat in vec4 c;
    flat in vec4 d;
    flat in vec4 e;
    flat in vec4 f;

    uint pieceColor(vec2 source) {
        int size = int(info.x & 255u);
        if (!(source.x >= 0.0 && source.x < float(size) && source.y >= 0.0 && source.y < float(size))) return 0u;
        ivec2 s = ivec2(source);
        uint attributes = info.y;
        uint priority = (attributes >> 12) & 3u;
        if ((attributes >> 16) != 0u && priority < 3u) {
            ivec2 at = ivec2(int(info.w << 16) >> 16, int(info.w) >> 16) + s;
            if (all(greaterThanEqual(at, ivec2(0))) && all(lessThan(at, textureSize(terrainMask, 0))) &&
                (texelFetch(terrainMask, at, 0).r & (priority < 2u ? 1u : 2u)) != 0u) return 0u;
        }
        bool across = (attributes & 0x4000u) != 0u;
        bool over = (attributes & 0x8000u) != 0u;
        if (across) s.x = size - 1 - s.x;
        if (over) s.y = size - 1 - s.y;
        int index = int(info.z) + (s.y >> 3) * (size >> 3) + (s.x >> 3);
        uint cell = texelFetch(pieceCells, ivec2(index & 1023, index >> 10), 0).r;
        if (cell == 0u) return 0u;
        int slot = int(cell >> 1) - 1;
        ivec2 tile = ivec2(slot & 63, slot >> 6) * 32;
        if ((cell & 1u) != 0u) return texelFetch(spriteAtlas, tile + (s & 7), 0).r;
        ivec2 fine = ivec2(source * 4.0) & 31;
        if (across) fine.x = 31 - fine.x;
        if (over) fine.y = 31 - fine.y;
        return texelFetch(spriteAtlas, tile + fine, 0).r;
    }
    vec4 unpack(uint value) {
        return vec4(vec3((uvec3(value) >> uvec3(16, 8, 0)) & 255u), float(value >> 24)) / 255.0;
    }
    /* The mean of the footprint, or nothing where less than half of it is ink. */
    vec4 filtered(vec2 source, float apart) {
        int side = int((info.x >> 8) & 255u);
        vec4 sum = vec4(0.0);
        for (int j = 0; j < side; ++j)
            for (int i = 0; i < side; ++i) {
                uint ink = pieceColor(source + (vec2(float(i), float(j)) + 0.5 - 0.5 * float(side)) * apart);
                if (ink != 0u) sum += vec4(unpack(ink).rgb, 1.0);
            }
        return sum.a * 2.0 < float(side * side) || sum.a == 0.0 ? vec4(0.0) : vec4(sum.rgb / sum.a, 1.0);
    }
);

/* What lies on the ground, looked up from the course position under each pixel. */
static const char kHwDecalFragment[] = KDC_GLSL(
    uniform sampler2D depthTex, surfaceTex;
    uniform vec2 pivot;
    uniform mat3 toWorld;
    uniform vec3 worldOrigin;
    uniform int lit;
    layout(location = 0) out vec4 color;
    void main() {
        ivec2 pixel = ivec2(gl_FragCoord.xy);
        float mapped = texelFetch(depthTex, pixel, 0).r;
        vec2 at = gl_FragCoord.xy - pivot;
        vec2 source;
        float depth = 0.0;
        if (mapped == 0.0) {                     /* over the void: on the plane of its anchor */
            at *= c.w;
            source = e.xy + e.zw * at.x + f.xy * at.y;
        } else {
            depth = courseDepth(mapped);
            at *= 1.0 - perspective * depth;
            vec3 there = a.xyz + b.xyz * at.x + c.xyz * at.y + d.xyz * depth;
            if (abs(there.z - b.w) > 1.5) discard;
            source = there.xy;
        }
        color = filtered(source, a.w);
        if (color.a == 0.0) discard;
        if (lit != 0 && mapped != 0.0) {
            vec4 surface = texelFetch(surfaceTex, pixel, 0);
            color.rgb = shade(color.rgb, (toWorld * vec3(pivot + at, depth) + worldOrigin) * metric,
                              normalize(surface.xyz * 2.0 - 1.0), int(surface.a * 255.0 + 0.5));
        }
    }
);

/* Upright pictures: a is left, top, source pixels per output pixel and between samples; b the
 * anchor's row, its depth, and the gain in depth below and above it; c the light. */
static const char kHwBodyFragment[] = KDC_GLSL(
    uniform int cue, lit;
    uniform vec2 rimStep;                        /* towards the sun, in source pixels */
    layout(location = 0) out vec4 color;
    void main() {
        vec2 source = (gl_FragCoord.xy - a.xy) * a.z;
        color = filtered(source, a.w);
        if (color.a == 0.0) discard;
        float below = (gl_FragCoord.y - b.x) * a.z;
        gl_FragDepth = mapDepth(b.y + (below >= 0.0 ? b.z : -b.w) * below + 4.25);
        if (cue != 0) {                          /* hidden: a bright checker */
            ivec2 pixel = ivec2(gl_FragCoord.xy);
            if (((pixel.x + pixel.y) & 1) == 0) discard;
            color.rgb = floor((color.rgb * 255.0 + 255.0) * 0.5) / 255.0;
        } else if (lit != 0) {
            float edge = 0.0;
            if (c.w > 0.0) {
                /* Light catches the edge that faces the sun. Past the square is another piece. */
                vec2 beside = source + rimStep;
                float size = float(info.x & 255u);
                if (beside.x >= 0.0 && beside.y >= 0.0 && beside.x < size && beside.y < size &&
                    pieceColor(beside) == 0u) edge = c.w;
            }
            color.rgb = color.rgb * c.rgb + (1.0 - color.rgb) * vec3(1.0, 0.93, 0.78) * edge;
        }
        color.a = 1.0;
    }
);

/* Solid shapes: course_3d_props.h. */
static const char kHwPropVertex[] = KDC_GLSL(
    layout(location = 0) in vec3 position;
    layout(location = 1) in vec3 normal;
    layout(location = 2) in vec4 paint;          /* a brightness and a place in `colors`, or a colour */
    uniform mat4 place;
    uniform mat3 turn;
    uniform int ahead;
    out vec3 own;                                /* on the shape itself */
    out vec3 facing;
    out vec3 world;
    out vec3 bright;
    flat out int slot;
    void main() {
        vec4 at = place * vec4(position, 1.0);
        gl_Position = project(at.xyz);
        /* In front of the whole course, and still in order among themselves. */
        if (ahead != 0) gl_Position.z = mix(gl_Position.z, gl_Position.w, 0.98);
        own = position;
        facing = turn * normal;
        world = at.xyz * vec3(45.254834, 45.254834, 18.475209);
        bright = paint.rgb;
        slot = paint.a > 0.9 ? 8 : min(int(paint.a * 255.0 + 0.5), 7);
    }
);

static const char kHwPropFragment[] = KDC_GLSL(
    in vec3 own;
    in vec3 facing;
    in vec3 world;
    in vec3 bright;
    flat in int slot;
    uniform mat3 turn;
    uniform vec3 colors[8];
    uniform vec4 eye;                            /* its place, or with w = 0 the way to it */
    uniform vec3 lamp, lampColor, above, below;
    uniform float opacity, glow, gloss, reaches;
    uniform float smile;
    uniform int kind, round_, ramp, face, cue, joy;
    uniform sampler2D faceTex;
    layout(location = 0) out vec4 color;
    /* Above 1 it nears white and never clips. */
    vec3 lift(vec3 base, vec3 light) {
        vec3 lit = base * min(light, vec3(1.0));
        return lit + (1.0 - lit) * lit * max(light - 1.0, vec3(0.0)) * 1.4;
    }
    /* A wide mouth and laughing eyes, as LaughAt of src/ball_figure.c: how much of the lips, of
     * the inside, of the tongue and of the eyes' lines. */
    vec4 laughAt(vec2 at) {
        float a = abs(at.x);
        float eyes = a > 0.06 && a < 0.36 ? 1.0 - smoothstep(0.022, 0.050, abs(at.y - 0.27 + 5.0 * (a - 0.21) * (a - 0.21))) : 0.0;
        float wide = 0.11 + 0.09 * smile;
        float deep = 0.06 + 0.20 * smile;
        float k = at.x / wide;
        float top = -0.165 + 0.055 * k * k;
        float curve = sqrt(max(0.0, 1.0 - k * k));
        float low = top - deep * curve;
        float within = min((wide - a) * 1.2, min(top - at.y, (at.y - low) * (0.45 + 0.55 * curve)));
        float inside = smoothstep(0.0, 0.020, within);
        vec2 tongue = vec2(at.x / (wide * 0.66), (at.y + 0.165 + deep * 0.92) / (deep * 0.50));
        return vec4(smoothstep(-0.030, -0.008, within), inside, (1.0 - smoothstep(0.82, 1.10, length(tongue))) * inside, eyes);
    }
    void main() {
        vec3 own_color = colors[min(slot, 7)];
        vec3 base = slot == 8 ? bright : own_color * bright;
        if (kind == 1) {                         /* a glow, or with glow = 0 a shade */
            float strength = bright.r * opacity;
            color = vec4(own_color * strength, strength * (1.0 - glow));
            return;
        }
        vec3 n = normalize(round_ != 0 ? turn * own : facing);
        vec3 view = normalize(eye.xyz - world * eye.w);
        float toward = dot(n, view);
        if (kind == 2) {                         /* inside the cup, only what faces the viewer */
            if (toward < 0.0) discard;
            float catches = max(0.0, dot(n, lamp)) * 0.5 * reaches;
            color = vec4(lift(base, vec3(0.75) + lampColor * catches), 1.0);
            return;
        }
        toward = max(toward, 0.0);
        if (opacity < 1.0 && cue == 0 && dot(n, view) < 0.0) discard;

        /* Light that wraps around, with the picture's own darker shades where it fades. */
        float sunny = dot(n, lamp);
        float wrapped = smoothstep(-0.55, 0.95, sunny) * mix(0.45, 1.0, reaches);
        vec3 shaded = slot == 0 && ramp != 0 ? colors[1] : base * vec3(0.66, 0.60, 0.74);
        vec3 deep = slot == 0 && ramp != 0 ? colors[2] : base * vec3(0.40, 0.34, 0.50);
        vec3 body = mix(shaded, base, smoothstep(0.18, 0.72, wrapped));
        body = mix(mix(shaded, deep, 0.55), body, smoothstep(0.0, 0.34, wrapped));
        vec3 sky = mix(below, above, 0.5 + 0.5 * n.z);
        vec3 light = mix(vec3(0.80), vec3(1.0), sky) + lampColor * max(0.0, sunny) * 0.55 * reaches;
        /* Close to the ground less light arrives, and some of its colour comes back. */
        light *= mix(0.80, 1.0, smoothstep(-0.95, 0.1, n.z));

        float ink = 0.0;
        float shine = 0.0;
        vec4 laugh = vec4(0.0);
        if (face != 0 && own.y > 0.0) {
            /* Around the front of the ball, not straight through it. */
            float out_ = length(own.xz);
            float bend = out_ > 0.001 ? asin(min(out_, 1.0)) / out_ : 1.0;
            vec4 drawn = texture(faceTex, vec2(0.5, 0.5) + vec2(0.5, -0.5) * own.xz * bend);
            float near_ = smoothstep(0.0, 0.25, own.y);
            ink = (face == 2 ? drawn.a : drawn.r) * near_;
            shine = face == 2 ? 0.0 : drawn.b * near_;
            if (smile > 0.02 || joy != 0) {
                vec2 at = own.xz * bend;
                laugh = laughAt(at) * near_;
                /* In place of the small mouth, and of the open eyes. */
                float upper = smoothstep(-0.10, -0.04, at.y);
                float own_mouth = smile > 0.02 ? 1.0 - upper : 0.0;
                float own_eyes = joy != 0 ? upper : 0.0;
                ink *= 1.0 - max(own_mouth, own_eyes);
                shine *= 1.0 - own_eyes;
                if (joy != 0) ink = max(ink, laugh.a);
                if (smile <= 0.02) laugh = vec4(0.0);
            }
            body = mix(body, mix(colors[2], colors[1], 0.35), drawn.g * near_ * 0.62);
        }
        vec3 lit = lift(body, light);
        vec3 glint = normalize(lamp + view);
        float spot = pow(max(1e-6, dot(n, glint)), 46.0) * 0.55 + pow(max(1e-6, dot(n, glint)), 9.0) * 0.16;
        lit += (1.0 - lit) * spot * gloss * mix(0.25, 1.0, reaches);
        float edge = pow(max(1.0 - toward, 1e-6), 3.2);
        lit += (1.0 - lit) * edge * mix(0.22, 0.62, smoothstep(-0.4, 0.8, n.z)) * mix(vec3(1.0), above, 0.35) *
               (0.45 + 0.55 * gloss);
        lit = mix(lit, colors[5] + edge * 0.18, ink);
        lit = mix(lit, vec3(0.98), shine);
        lit = mix(lit, vec3(0.30, 0.03, 0.10), laugh.r);
        lit = mix(lit, vec3(0.62, 0.07, 0.18), laugh.g);
        lit = mix(lit, vec3(1.00, 0.46, 0.54), laugh.b);
        lit += base * glow;
        color = vec4(clamp(lit, 0.0, 1.0), opacity);
        if (cue != 0) {
            /* Behind something: a clear shape with a bright edge. */
            if (dot(n, view) < 0.0) discard;
            float line = smoothstep(0.35, 0.95, 1.0 - toward);
            color = vec4(mix(base, vec3(1.0), 0.35 + 0.5 * line) * (1.0 - 0.9 * ink), (0.30 + 0.60 * line) * opacity);
        }
    }
);

static const char kHwScreenFragment[] = KDC_GLSL(
    layout(location = 0) out vec4 color;
    layout(location = 1) out float outDepth;
    void main() {
        color = unpack(pieceColor((gl_FragCoord.xy - a.xy) * a.z));
        if (color.a == 0.0) discard;
        outDepth = 3.0e38;
    }
);

/* The depth as a display shader reads it. */
static const char kHwDepthFragment[] = KDC_GLSL(
    uniform sampler2D depthTex;
    layout(location = 1) out float outDepth;
    void main() {
        float mapped = texelFetch(depthTex, ivec2(gl_FragCoord.xy), 0).r;
        outDepth = mapped == 0.0 ? -3.4028234e38 : courseDepth(mapped);
    }
);

#undef KDC_GLSL

#endif
