#ifndef KDC_COURSE_ORBIT_FX_SHADER_H
#define KDC_COURSE_ORBIT_FX_SHADER_H

/* Shaders of docs/diorama.md: light on the finished course, the sky around it, and particles. */

#define KDC_GLSL(...) #__VA_ARGS__

/* Light is worked out in "metric" space, where a cell and an elevation step have the lengths
 * they have in the original view, so angles are true. */
static const char kOrbitShade[] = KDC_GLSL(
    uniform sampler2D gridTex;
    uniform vec3 sun, sunColor, skyColor, groundColor, view;
    uniform ivec2 gridSize;
    uniform float gridTop, contrast, contact, time;
    uniform vec4 casters[32];
    uniform float casterHeights[32];
    uniform int casterCount;

    const vec3 metric = vec3(45.254834, 45.254834, 18.475209);
    const int GRASS = 0, SAND = 1, ICE = 2, WATER = 3, HAZARD = 4, BUMPER = 5, CUP = 6, CLIFF = 7;

    /* KdcCourseCellHeight: four triangles that meet at the centre. */
    float groundAt(vec2 p) {
        ivec2 cell = ivec2(floor(p));
        if (any(lessThan(cell, ivec2(0))) || any(greaterThanEqual(cell, gridSize))) return -1000.0;
        int index = cell.y * gridSize.x + cell.x;
        vec4 corner = texelFetch(gridTex, ivec2(index, 0), 0);
        float middle = texelFetch(gridTex, ivec2(index, 1), 0).r;
        vec2 d = p - vec2(cell) - 0.5;
        float a, b, out_, along;
        if (abs(d.y) >= abs(d.x)) {
            a = d.y < 0.0 ? corner.x : corner.w; b = d.y < 0.0 ? corner.y : corner.z;
            out_ = abs(d.y); along = d.x;
        } else {
            a = d.x < 0.0 ? corner.x : corner.y; b = d.x < 0.0 ? corner.w : corner.z;
            out_ = abs(d.x); along = d.y;
        }
        return middle + 2.0 * out_ * (0.5 * (a + b) - middle) + along * (b - a);
    }
    /* How much of the sun a point sees past the hills and the actors. */
    float sunAt(vec3 at, vec3 normal) {
        vec3 from = at + normal * 1.5;
        vec3 step_ = sun / metric;
        vec3 p = from / metric;
        float lit = 1.0;
        float far = min((gridTop + 0.2 - p.z) / step_.z, 600.0);
        if (far > 0.0) {
            for (int i = 0; i < 32; ++i) {
                float t = far * (float(i) + 0.6) / 32.0;
                vec3 q = p + step_ * t;
                float gap = (q.z - groundAt(q.xy)) * metric.z;
                lit = min(lit, 0.5 + gap / (5.0 + 0.16 * t));
                if (lit <= 0.0) return 0.0;
            }
            lit = smoothstep(0.0, 1.0, lit);
        }
        for (int i = 0; i < casterCount; ++i) {
            /* The nearest that the ray comes to an upright capsule. */
            vec3 u = from - casters[i].xyz * metric;
            float along = dot(sun, u);
            float h = clamp((u.z - sun.z * along) / max(1.0 - sun.z * sun.z, 1e-4), 0.0, casterHeights[i]);
            float t = sun.z * h - along;
            if (t <= 0.0) continue;
            float away = length(u + sun * t - vec3(0.0, 0.0, h));
            float r = casters[i].w;
            lit *= 1.0 - 0.8 * (1.0 - smoothstep(r * 0.7, r * 1.1 + 0.02 * t, away));
        }
        return lit;
    }
    /* Eight looks at the course close by: what rises above the surface there keeps light out. */
    float openness(vec3 at, vec3 normal) {
        float closed = 0.0;
        vec2 middle = at.xy + normal.xy * 7.0;
        for (int i = 0; i < 8; ++i) {
            float turn = float(i) * 0.7853982 + 0.3;
            float reach = (i & 1) != 0 ? 9.0 : 21.0;
            vec2 q = middle + reach * vec2(cos(turn), sin(turn));
            float z = groundAt(q / metric.xy) * metric.z;
            vec3 v = vec3(q - at.xy, clamp(z - at.z, -40.0, 18.0));
            float d = max(length(v), 0.001);
            closed += max(0.0, dot(normal, v) / d - 0.10) * clamp(1.25 - d / 34.0, 0.0, 1.0);
        }
        return 1.0 - 0.55 * min(1.0, closed * 0.36);
    }
    vec2 ripples(vec2 p, float t) {
        vec2 slope = vec2(0.0);
        /* Bent waves never line up into stripes. */
        p += 13.0 * vec2(sin(p.y * 0.047 + t * 0.31), sin(p.x * 0.039 - t * 0.27));
        p += 5.0 * vec2(sin(p.y * 0.131 - t * 0.43), sin(p.x * 0.113 + t * 0.37));
        slope += vec2(0.80, 0.60) * cos(dot(p, vec2(0.80, 0.60)) * 0.21 + t * 1.9);
        slope += vec2(-0.45, 0.89) * cos(dot(p, vec2(-0.45, 0.89)) * 0.33 - t * 2.4);
        slope += vec2(0.98, -0.20) * cos(dot(p, vec2(0.98, -0.20)) * 0.47 + t * 3.1) * 0.7;
        slope += vec2(0.17, 0.98) * cos(dot(p, vec2(0.17, 0.98)) * 0.71 + t * 3.7) * 0.5;
        return slope;
    }
    /* The colour `base` in this light. */
    vec3 shade(vec3 base, vec3 at, vec3 normal, int material) {
        vec3 light = vec3(1.0);
        float seen = 1.0;
        if (contrast > 0.0) {
            seen = sunAt(at, normal);
            /* The artwork already shades its slopes; this adds about half as much again. */
            float facing = max(0.0, dot(normal, sun)) / sun.z;
            facing = mix(1.0, facing, material == CLIFF ? 0.45 : material == SAND ? 0.35 : 0.55);
            light = sunColor * facing * seen + mix(groundColor, skyColor, 0.5 + 0.5 * normal.z);
            light = mix(vec3(1.0), light, contrast * (material == CLIFF ? 0.62 : 1.0));
        }
        if (contact > 0.0) light *= mix(1.0, openness(at, normal), contact);
        float glow = 0.0;
        if (material == HAZARD) glow = 0.20 + 0.10 * sin(time * 4.2 + at.x * 0.06 + at.y * 0.06);
        if (material == CUP) glow = 0.16 + 0.10 * sin(time * 3.0);
        light = mix(light, max(light, vec3(1.0)), glow > 0.0 ? 0.7 : 0.0) + glow * contrast;
        /* Above 1 it nears white and never clips. */
        vec3 lit = base * min(light, vec3(1.0));
        lit += (1.0 - lit) * lit * max(light - 1.0, vec3(0.0)) * 1.7;

        if (contrast > 0.0 && (material == WATER || material == ICE || material == BUMPER)) {
            vec3 bent = normal;
            /* A bumper's cell is ordinary ground with a rail across it: only that is glossy. */
            float vivid = max(base.r, max(base.g, base.b)) - min(base.r, min(base.g, base.b));
            float tight = 60.0, strength = 0.30 * smoothstep(0.55, 0.75, vivid);
            float glint = 0.0, sheen = strength;
            if (material == WATER) {
                vec2 slope = ripples(at.xy * 1.35, time);
                bent = normalize(mix(normal, vec3(0.0, 0.0, 1.0), 0.9) + vec3(slope * 0.055, 0.0));
                /* Light that the surface gathers moves over the ground below. */
                float net = 1.0 - abs(slope.x + slope.y) * 0.5;
                lit += lit * 0.16 * smoothstep(0.72, 1.0, net) * contrast * seen;
                tight = 240.0; strength = 0.75; glint = 0.30; sheen = 0.6;
            } else if (material == ICE) {
                bent = normalize(normal + vec3(ripples(at.xy * 0.45, 0.0) * 0.022, 0.0));
                tight = 34.0; strength = 0.34; sheen = 1.0;
            }
            /* The sun is given a height at which the original view looks into its reflection. */
            vec3 lamp = normalize(vec3(-view.xy, view.z) + (material == WATER ? 0.42 : 0.12) * sun);
            float shine = pow(clamp(dot(bent, normalize(lamp + view)), 1e-4, 1.0), tight);
            shine = smoothstep(glint, 1.0, shine) * strength;
            float rim = pow(clamp(1.0 - dot(bent, view), 0.0, 1.0), 3.0) * 0.30 * sheen;
            lit += (1.0 - lit) * (shine * (0.35 + 0.65 * seen) + rim * skyColor / max(skyColor.b, 0.01)) * contrast;
        }
        return clamp(lit, 0.0, 1.0);
    }
);

/* The same on a finished picture with its depth, normals and materials. */
static const char kOrbitLightFragment[] = KDC_GLSL(
    uniform sampler2D colorTex, depthTex, surfaceTex;
    uniform mat3 toWorld;
    uniform vec3 worldOrigin;
    uniform vec2 pivot;
    uniform float perspective;
    layout(location = 0) out vec4 color;
    void main() {
        ivec2 pixel = ivec2(gl_FragCoord.xy);
        vec3 base = texelFetch(colorTex, pixel, 0).rgb;
        float depth = texelFetch(depthTex, pixel, 0).r;
        color = vec4(base, 1.0);
        if (depth < -3.0e38) return;
        vec4 surface = texelFetch(surfaceTex, pixel, 0);
        vec2 screen = pivot + (gl_FragCoord.xy - pivot) * (1.0 - perspective * depth);
        color.rgb = shade(base, (toWorld * vec3(screen, depth) + worldOrigin) * metric,
                          normalize(surface.xyz * 2.0 - 1.0), int(surface.a * 255.0 + 0.5));
    }
);

/* The course floats over a sea of clouds, or among stars. Every direction is worked out from the
 * camera's, so there is no seam and no picture that turns with the view. */
static const char kOrbitSkyFragment[] = KDC_GLSL(
    uniform vec2 outputSize, travel;
    uniform float yaw, pitch, time;
    uniform int stars;
    uniform vec3 nearColor, farColor, patchColor, cloudColor, hazeColor;
    layout(location = 0) out vec4 color;

    float hash(vec2 p) {
        uvec2 q = uvec2(ivec2(p)) * uvec2(1597334673u, 3812015801u);
        uint n = (q.x ^ q.y) * 1597334673u;
        return float(n >> 8) / 16777216.0;
    }
    float noise(vec2 p) {
        vec2 i = floor(p), f = fract(p);
        f = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
        return mix(mix(hash(i), hash(i + vec2(1.0, 0.0)), f.x),
                   mix(hash(i + vec2(0.0, 1.0)), hash(i + vec2(1.0, 1.0)), f.x), f.y);
    }
    float cloud(vec2 p) {
        float sum = 0.0, weight = 0.5;
        for (int i = 0; i < 3; ++i) {
            sum += weight * noise(p);
            p = mat2(1.6, 1.2, -1.2, 1.6) * p + 17.3;
            weight *= 0.5;
        }
        return sum / 0.875;
    }
    /* One star in some cells of a cube around the viewer. */
    float starField(vec3 dir, float cells, float share) {
        vec3 p = dir * cells;
        vec3 i = floor(p);
        float key = hash(i.xy + 57.0 * i.z);
        if (key > share) return 0.0;
        vec3 spot = 0.25 + 0.5 * vec3(hash(i.yz + 11.0 * i.x), hash(i.zx + 23.0 * i.y), hash(i.xy + 31.0 * i.z + 7.0));
        float size = 0.05 + 0.10 * hash(i.zy + 5.0 * i.x);
        float away = length(p - i - spot) / size;
        float twinkle = 0.75 + 0.25 * sin(time * (1.0 + 3.0 * key / share) + key * 900.0);
        return exp(-away * away) * twinkle;
    }
    void main() {
        vec2 at = gl_FragCoord.xy / outputSize - 0.5;
        float aspect = outputSize.x / outputSize.y;
        float turn = yaw + atan(at.x * aspect * 0.75);
        float rise = -at.y * 0.75 - pitch;           /* above the horizon */
        vec2 way = vec2(sin(turn), cos(turn));
        vec3 dir = vec3(way * cos(rise), sin(rise));
        float down = clamp(-rise / 1.35, 0.0, 1.0);
        vec3 paint = mix(farColor, nearColor, smoothstep(0.05, 0.85, down));
        paint = mix(hazeColor, paint, smoothstep(-0.05, 0.22, down));
        if (stars != 0) {
            float dust = cloud(dir.xy * 2.2 + vec2(dir.z * 1.7, 3.0));
            paint = mix(paint, patchColor, 0.45 * smoothstep(0.45, 0.85, dust));
            float bright = starField(dir, 26.0, 0.10) + 0.7 * starField(dir.zxy, 47.0, 0.12);
            paint += (1.0 - paint) * cloudColor * min(bright, 1.0);
        } else if (rise < -0.02) {
            /* Two layers of cloud on planes below the course. */
            float reach = cos(rise) / -sin(rise);
            float clear = smoothstep(0.06, 0.30, -rise);
            vec2 low = way * reach * 3.4 + travel * 0.05 + vec2(time * 0.012, time * 0.004);
            float patch_ = smoothstep(0.52, 0.72, cloud(low * 0.55 + 40.0));
            paint = mix(paint, patchColor, 0.30 * patch_ * clear);
            vec2 high = way * reach * 2.0 + travel * 0.09 + vec2(time * 0.024, time * -0.006);
            /* Far away they run together. */
            float puff = mix(cloud(high * 0.95), 0.50, smoothstep(2.5, 9.0, reach));
            float body = smoothstep(0.49, 0.58, puff);
            float crown = smoothstep(0.54, 0.70, puff);
            vec3 tone = mix(mix(paint, cloudColor, 0.62), cloudColor, crown);
            paint = mix(paint, tone, body * 0.92 * clear);
        }
        /* Less than one level of noise hides the steps of a slow gradient. */
        paint += (hash(gl_FragCoord.xy) - 0.5) / 255.0;
        color = vec4(clamp(paint, 0.0, 1.0), 1.0);
    }
);

static const char kOrbitParticleVertex[] = KDC_GLSL(
    uniform usampler2D particleData;
    uniform vec2 outputSize;
    flat out vec3 tint;
    flat out uint kind;
    flat out float age;
    flat out float depth;
    out vec2 at;
    uint word(uint i) { return texelFetch(particleData, ivec2(i & 1023u, i >> 10), 0).r; }
    float real(uint i) { return uintBitsToFloat(word(i)); }
    void main() {
        uint base = uint(gl_InstanceID) * 9u;
        at = vec2((gl_VertexID & 1) != 0 ? 1.0 : -1.0, (gl_VertexID & 2) != 0 ? 1.0 : -1.0);
        float turn = real(base + 4u);
        kind = word(base + 8u);
        if (kind == 0u || kind == 2u) turn = 0.0;
        vec2 offset = mat2(cos(turn), sin(turn), -sin(turn), cos(turn)) * at;
        offset.y *= real(base + 5u);
        if (kind == 4u) offset.x *= 0.35 + 0.65 * abs(cos(turn * 3.0));   /* it flips over */
        vec2 p = vec2(real(base), real(base + 1u)) + offset * real(base + 2u);
        depth = real(base + 3u);
        age = real(base + 6u);
        uint c = word(base + 7u);
        tint = vec3((uvec3(c) >> uvec3(16, 8, 0)) & 255u) / 255.0;
        gl_Position = vec4(p / outputSize * 2.0 - 1.0, 0.0, 1.0);
    }
);

/* Particles: KdcParticleKind in course_effects.h. */
static const char kOrbitParticleFragment[] = KDC_GLSL(
    flat in vec3 tint;
    flat in uint kind;
    flat in float age;
    flat in float depth;
    in vec2 at;
    layout(location = 0) out vec4 color;
    float starShape(vec2 p) {
        float turn = atan(p.x, -p.y);
        float part = 6.2831853 / 5.0;
        turn = abs(mod(turn + 0.5 * part, part) - 0.5 * part);
        float r = length(p);
        vec2 q = r * vec2(cos(turn), sin(turn));
        /* The edge from a point at 0.95 to the notch at 0.46. */
        vec2 a = vec2(0.95, 0.0), b = 0.46 * vec2(cos(0.5 * part), sin(0.5 * part));
        vec2 e = b - a;
        return (e.x * (q.y - a.y) - e.y * (q.x - a.x)) / length(e);
    }
    void main() {
        float soft = max(fwidth(at.x), fwidth(at.y)) + 0.001;
        float r = length(at), alpha = 0.0;
        vec3 paint = tint;
        float fade = 1.0 - smoothstep(0.55, 1.0, age);
        if (kind == 0u) {
            float glint = max(0.0, 1.0 - (abs(at.x) + abs(at.y)) * 1.0);
            float cross_ = max(0.0, 1.0 - abs(at.x) * 9.0) * (1.0 - abs(at.y)) + max(0.0, 1.0 - abs(at.y) * 9.0) * (1.0 - abs(at.x));
            alpha = clamp(glint * 1.4 + cross_ * 0.8, 0.0, 1.0) * fade;
            paint = mix(tint, vec3(1.0), clamp(glint * 1.5 + cross_ * 0.6 - 0.35, 0.0, 1.0));
        } else if (kind == 1u) {
            float lobes = 0.80 + 0.12 * cos(atan(at.y, at.x) * 5.0 + depth);
            alpha = smoothstep(lobes, lobes - 0.30, r) * 0.62 * (1.0 - age);
            paint = mix(tint * 0.82, mix(tint, vec3(1.0), 0.5), clamp(0.5 - 0.6 * (at.x + at.y) , 0.0, 1.0));
        } else if (kind == 2u) {
            float width = mix(0.22, 0.05, age);
            alpha = smoothstep(width + soft, width, abs(r - 0.76)) * (1.0 - age) * 0.85;
        } else if (kind == 3u) {
            float inside = starShape(at);
            alpha = smoothstep(-soft, soft, inside) * fade;
            paint = mix(tint * 0.62, tint, smoothstep(0.05, 0.05 + 2.0 * soft, inside));
            paint = mix(paint, vec3(1.0), 0.65 * smoothstep(0.34, 0.0, length(at + vec2(0.16, 0.18))));
        } else if (kind == 4u) {
            alpha = (abs(at.x) < 0.8 && abs(at.y) < 0.5 ? 1.0 : 0.0) * fade;
            paint = tint * (0.86 + 0.14 * at.y);
        } else {
            alpha = smoothstep(0.92 + soft, 0.92, r) * fade * 0.9;
            paint = mix(tint, vec3(1.0), smoothstep(0.55, 0.15, length(at + vec2(0.28, 0.30))));
        }
        if (alpha <= 0.004) discard;
        gl_FragDepth = mapDepth(depth);
        color = vec4(paint, alpha);
    }
);

#undef KDC_GLSL

#endif
