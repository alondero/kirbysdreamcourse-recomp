// Original Kirby's Dream Course Recomp shader preset. Public domain / CC0-1.0.
// One direction of a wide, soft blur. Its width is a share of the picture.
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
    vec2 reach = vec2(0.0, 1.0) * max(TextureSize.y / 224.0, 1.0) / TextureSize;
    vec3 sum = vec3(0.0);
    float weight = 0.0;
    for (int i = -8; i <= 8; ++i) {
        float w = exp(-float(i * i) / 24.0);
        sum += texture(Texture, vTexCoord + reach * float(i)).rgb * w;
        weight += w;
    }
    FragColor = vec4(sum / weight, 1.0);
}
#endif
