// Original Kirby's Dream Course Recomp shader preset. Public domain / CC0-1.0.
// Half the size, with how far out of focus each place is: alpha 0 is the interface, and 0.1 to 1
// goes from the farthest over sharp (0.55) to the nearest.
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
uniform sampler2D OrigTexture;
uniform sampler2D DepthTexture;
uniform int HasDepth;
uniform float FocusDepth;
uniform float DepthScale;

void main() {
    float blur;
    vec3 c = texture(OrigTexture, vTexCoord).rgb;
    if (HasDepth != 0) {
        float depth = texture(DepthTexture, vTexCoord).r;
        if (depth > 1.0e30) { FragColor = vec4(c, 0.0); return; }
        float away = depth < -1.0e30 ? -4.0 : (depth - FocusDepth) * DepthScale;
        blur = sign(away) * smoothstep(0.26, 1.30, abs(away));
    } else {
        /* Without depth: a sharp band across the middle, as a tilted lens makes. */
        float away = vTexCoord.y * 2.0 - 1.0;
        blur = sign(away) * smoothstep(0.42, 1.05, abs(away));
    }
    FragColor = vec4(c, 0.1 + 0.9 * (0.5 + 0.5 * blur));
}
#endif
