#version 430
layout(triangles) in;
layout(triangle_strip, max_vertices = 4) out;
in gl_PerVertex { vec4 gl_Position; } gl_in[];
out gl_PerVertex { vec4 gl_Position; };
layout(location = 0) in vec4 vin0[];
layout(location = 0) out vec4 vout0;
layout(location = 1) in vec4 vin1[];
layout(location = 1) out vec4 vout1;
layout(location = 3) in vec4 vin3[];
layout(location = 3) out vec4 vout3;
void put(int i) {
    gl_Position = gl_in[i].gl_Position;
    vout0 = vin0[i];
    vout1 = vin1[i];
    vout3 = vin3[i];
    EmitVertex();
}
bool corner(int i) {
    vec2 p = gl_in[i].gl_Position.xy, a = gl_in[(i + 1) % 3].gl_Position.xy, b = gl_in[(i + 2) % 3].gl_Position.xy;
    return (p.x == a.x && p.y == b.y) || (p.y == a.y && p.x == b.x);
}
void main() {
    int c = corner(1) ? 1 : (corner(2) ? 2 : 0);
    int a = (c + 1) % 3, b = (c + 2) % 3;
    put(c); put(a); put(b);
    gl_Position = gl_in[a].gl_Position + gl_in[b].gl_Position - gl_in[c].gl_Position;
    vout0 = vin0[a] + vin0[b] - vin0[c];
    vout1 = vin1[a] + vin1[b] - vin1[c];
    vout3 = vin3[a] + vin3[b] - vin3[c];
    EmitVertex();
}
