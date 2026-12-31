// Original Kirby's Dream Course Recomp shader preset. Public domain / CC0-1.0.
// A round lens: each place spreads over its own circle, and sharp places keep out of it.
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
    vec4 here = texture(Texture, vTexCoord);
    float own = here.a < 0.05 ? 0.0 : abs((here.a - 0.1) / 0.9 * 2.0 - 1.0);
    float widest = TextureSize.y * 0.017;
    vec3 sum = here.rgb * step(0.05, here.a) * 0.25;
    float weight = 0.25 * step(0.05, here.a), spill = 0.0;
    for (int i = 0; i < 40; ++i) {
        float r = sqrt((float(i) + 0.5) / 40.0) * widest;
        float turn = float(i) * 2.39996323;
        vec4 s = texture(Texture, vTexCoord + r * vec2(cos(turn), sin(turn)) / TextureSize);
        if (s.a < 0.05) continue;
        float signed_ = (s.a - 0.1) / 0.9 * 2.0 - 1.0;
        float circle = abs(signed_);
        /* Behind this place it cannot spread over it. */
        if (s.a < here.a) circle = min(circle, own);
        float w = smoothstep(-1.0, 1.0, circle * widest - r + 0.5);
        sum += s.rgb * w;
        weight += w;
        spill += w * step(0.0, signed_) * circle;
    }
    /* Something near and blurred covers what is sharp behind it. */
    float amount = max(own, clamp(spill / 20.0, 0.0, 1.0));
    FragColor = vec4(weight > 0.0 ? sum / weight : here.rgb, amount);
}
#endif
