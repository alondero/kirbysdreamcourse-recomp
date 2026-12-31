// Original Kirby's Dream Course Recomp shader preset. Public domain / CC0-1.0.
// The course as a toy on a table: in focus around the ball, soft before and behind it.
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
uniform sampler2D Pass3Texture;

void main() {
    vec4 source = picture();
    vec3 c = source.rgb;
    if (HasDepth == 0 || texture(DepthTexture, vTexCoord).r <= 1.0e30) {
        vec4 soft = texture(Texture, vTexCoord);
        c = mix(c, soft.rgb, smoothstep(0.02, 0.22, soft.a));
        float luma = dot(c, vec3(0.299, 0.587, 0.114));
        c = mix(vec3(luma), c, 1.0 + 0.12 * smoothstep(0.05, 0.3, luma));
        c += (1.0 - clamp(c, 0.0, 1.0)) * texture(Pass3Texture, vTexCoord).rgb * 0.30;
        vec2 out_ = (vTexCoord - 0.5) * vec2(1.10, 1.0);
        c *= 1.0 - 0.30 * smoothstep(0.40, 0.85, length(out_));
    }
    FragColor = vec4(clamp(c, 0.0, 1.0), source.a);
}
#endif
