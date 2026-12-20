#version 460 core
// Attribute-less fullscreen triangle: draw 3 vertices with any VAO bound.
out vec2 vUV;

void main() {
    // Counter-clockwise, so the triangle survives back-face culling.
    vec2 p = vec2((gl_VertexID == 1) ? 3.0 : -1.0, (gl_VertexID == 2) ? 3.0 : -1.0);
    vUV = p * 0.5 + 0.5;
    gl_Position = vec4(p, 0.0, 1.0);
}
