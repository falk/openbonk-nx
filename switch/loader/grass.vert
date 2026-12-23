#version 460
// Cull whole blades at a finite clip position to avoid stretched triangles.

layout(binding=0, std430) readonly buffer Blades { mat4 transform[]; };
layout(binding=0, std140) uniform View {
  vec4 clockTime, projection;
  mat4 vp;
  vec4 fog;
  float strength, speed, frequency, radius;
  vec4 player;
};
layout(location=0) in vec4 position;
layout(location=1) in vec2 uv;
layout(location=0) out vec2 vs_TEXCOORD0;
layout(location=1) out float vs_TEXCOORD1;
layout(location=2) out float vs_TEXCOORD2;
void main() {
  mat4 model = transform[gl_InstanceID];
  vec4 world = model * position;
  vec2 phase = world.xz * frequency + clockTime.y * speed;
  world.xz += vec2(sin(phase.x) * cos(phase.y) * strength * smoothstep(0.3,1.0,position.y));
  vec4 clip = vp * world;
  clip.y = -clip.y;
  vec2 delta = model[3].xz - player.xz;
  gl_Position = dot(delta,delta) > radius*radius ? vec4(2,2,2,1) : clip;
  vs_TEXCOORD0 = uv;
  vs_TEXCOORD1 = position.y;
  float dist = max((1.0 - clip.z/projection.y)*projection.z, 0.0)*fog.x;
  vs_TEXCOORD2 = exp2(-dist*dist);
}
