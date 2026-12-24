#version 450
#extension GL_KHR_shader_subgroup_ballot : require
layout(location=0) in vec4 pos; layout(location=1) in uvec4 bone;
layout(location=0) out vec4 c; layout(location=1) flat out uint id;
layout(set=0,binding=0,std430) readonly buffer B { float data[]; } b;
layout(set=0,binding=1,std430) readonly buffer M { uint data[]; } m;
out gl_PerVertex { vec4 gl_Position; float gl_PointSize; float gl_ClipDistance[2]; };
void main(){
  uint i=(gl_InstanceIndex*4u); precise vec4 p; p=vec4(0);
  for(int k=0;k<4;k++) p+=vec4(b.data[i+k]*pos[k]+b.data[(i+k)^16u]);
  uvec4 mask=subgroupBallot(pos.x>0.0);
  if(subgroupInverseBallot(mask)) p.x+=float(gl_VertexIndex)*0.001;
  gl_Position=p; gl_ClipDistance[0]=p.x; gl_ClipDistance[1]=p.y; gl_PointSize=1.0; c=p; id=m.data[bone.x&7u];
}
