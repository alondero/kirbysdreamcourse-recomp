// Original Kirby's Dream Course Recomp shader preset. Public domain / CC0-1.0.
// What glows: bright and vivid places of the course, never the interface.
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

void main() {
    vec2 texel = 0.5 / TextureSize;
    vec3 sum = vec3(0.0);
    for (int i = 0; i < 4; ++i) {
        vec2 at = vTexCoord + texel * vec2(float(i & 1) * 2.0 - 1.0, float(i >> 1) * 2.0 - 1.0);
        if (HasDepth != 0 && texture(DepthTexture, at).r > 1.0e30) continue;
        vec3 c = texture(Texture, at).rgb;
        float top = max(c.r, max(c.g, c.b));
        sum += c * smoothstep(0.80, 1.0, 0.65 * top + 0.35 * dot(c, vec3(0.299, 0.587, 0.114)));
    }
    FragColor = vec4(sum * 0.25, 1.0);
}
#endif
