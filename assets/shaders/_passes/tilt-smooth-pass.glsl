// Original Kirby's Dream Course Recomp shader preset. Public domain / CC0-1.0.
// Takes the grain out of the circles.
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
void main() {
    vec2 texel = 1.0 / TextureSize;
    vec4 sum = texture(Texture, vTexCoord) * 4.0;
    for (int i = 0; i < 4; ++i) {
        vec2 step_ = i < 2 ? vec2(float(i) * 2.0 - 1.0, 0.0) : vec2(0.0, float(i) * 2.0 - 5.0);
        sum += texture(Texture, vTexCoord + step_ * texel) * 2.0;
        vec2 corner = vec2(float(i & 1) * 2.0 - 1.0, float(i >> 1) * 2.0 - 1.0);
        sum += texture(Texture, vTexCoord + corner * texel);
    }
    FragColor = sum / 16.0;
}
#endif
