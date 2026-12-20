#version 460 core
// Attribute-less screen-space quad placed by uRect/uSize, in 0..1 screen
// coordinates with the origin at the bottom left.
//
// uVScale stretches the texture coordinate past 1 so the quad can extend below
// the glyph bitmap. Those rows land in the bitmap's transparent padding, which
// gives shed snow somewhere to fall without disturbing the letters.
uniform vec2  uRect;
uniform vec2  uSize;
uniform float uVScale;

out vec2 vUV;

const vec2 kCorners[6] = vec2[6](vec2(0, 0), vec2(1, 0), vec2(1, 1),
                                 vec2(0, 0), vec2(1, 1), vec2(0, 1));

void main() {
    vec2 corner = kCorners[gl_VertexID];
    vec2 pos = uRect + corner * uSize;
    // Texture rows run top-down, so the top of the quad is v = 0.
    vUV = vec2(corner.x, (1.0 - corner.y) * uVScale);
    gl_Position = vec4(pos * 2.0 - 1.0, 0.0, 1.0);
}
