#version 450

layout(location = 0) flat in vec3 star;

layout(location = 0) out vec4 colour;

void main() {
    colour = vec4(star, 1.0);
}
