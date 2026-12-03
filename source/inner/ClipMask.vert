#version 450
layout(push_constant) uniform Quad { vec4 corners[4]; } quad;
void main() {
   gl_Position = quad.corners[gl_VertexIndex];
}
