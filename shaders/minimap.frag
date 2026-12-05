#version 330 core
in vec2 vUV;
out vec4 FragColor;

uniform sampler2D uMap;

void main() {
    FragColor = texture(uMap, vUV);
}
