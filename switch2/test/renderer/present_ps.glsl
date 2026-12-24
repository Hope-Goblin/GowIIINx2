#version 430
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
layout(binding = 0) uniform sampler2D game;
layout(std140, binding = 0) uniform Present { vec4 p; };
void main() { color = vec4(pow(max(texture(game, uv * p.zw).rgb, vec3(0.0)), vec3(p.x)), 1.0); }
