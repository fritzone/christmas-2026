#version 460 core
// Shadow-map pass: position only, but still instanced so the needles cast.
layout(location = 0) in vec3 aPosition;
layout(location = 3) in vec4 iRow0;
layout(location = 4) in vec4 iRow1;
layout(location = 5) in vec4 iRow2;

uniform mat4 uLightViewProj;

void main() {
    mat4 model = mat4(vec4(iRow0.x, iRow1.x, iRow2.x, 0.0),
                      vec4(iRow0.y, iRow1.y, iRow2.y, 0.0),
                      vec4(iRow0.z, iRow1.z, iRow2.z, 0.0),
                      vec4(iRow0.w, iRow1.w, iRow2.w, 1.0));
    gl_Position = uLightViewProj * model * vec4(aPosition, 1.0);
}
