// Original Kirby's Dream Course Recomp shader preset. Public domain / CC0-1.0.
// Clearer colours and a small glow around highlights. The interface stays as it is.
#ifdef VERTEX
in vec2 VertexCoord;
in vec2 TexCoord;
out vec2 vTexCoord;

void main() {
    vTexCoord = TexCoord;
    gl_Position = vec4(VertexCoord * 2.0 - 1.0, 0.0, 1.0);
}
#endif

#ifdef FRAGMENT
uniform sampler2D Texture;
uniform vec2 TextureSize;
in vec2 vTexCoord;
out vec4 FragColor;
uniform sampler2D DepthTexture;
uniform int HasDepth;
uniform vec2 OutputSize;
uniform vec2 OrigTextureSize;
uniform sampler2D OrigTexture;

/* The picture's pixels with straight edges at any window size. */
vec4 picture() {
    vec2 pixel = vTexCoord * OrigTextureSize;
    vec2 scale = max(OutputSize / OrigTextureSize, vec2(1.0));
    vec2 inside = fract(pixel) - 0.5;
    vec2 flat_ = 0.5 - 0.5 / scale;
    vec2 at = floor(pixel) + 0.5 + (inside - clamp(inside, -flat_, flat_)) * scale;
    return texture(OrigTexture, at / OrigTextureSize);
}

/* A film curve that keeps black, middle grey and white where they are. */
vec3 film(vec3 x) {
    return clamp(x * (2.51 * x + 0.03) / (x * (2.43 * x + 0.59) + 0.14) * 1.2453, 0.0, 1.0);
}

void main() {
    vec4 source = picture();
    vec3 c = source.rgb;
    if (HasDepth == 0 || texture(DepthTexture, vTexCoord).r <= 1.0e30) {
        float luma = dot(c, vec3(0.299, 0.587, 0.114));
        float body = smoothstep(0.08, 0.35, luma);
        float vivid = max(c.r, max(c.g, c.b)) - min(c.r, min(c.g, c.b));
        /* Pale colours gain the most, so nothing turns garish. */
        vec3 graded = mix(vec3(luma), c, 1.0 + 0.22 * (1.0 - vivid));
        vec3 curved = film(graded * 0.72);
        c = mix(c, mix(graded, curved, 0.22), body);
        vec3 glow = texture(Texture, vTexCoord).rgb;
        c += (1.0 - clamp(c, 0.0, 1.0)) * glow * 0.42;
    }
    FragColor = vec4(clamp(c, 0.0, 1.0), source.a);
}
#endif
