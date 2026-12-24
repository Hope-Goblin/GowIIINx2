#version 450
#extension GL_KHR_shader_subgroup_ballot : require
#extension GL_ARB_derivative_control : require
layout(location=0) in vec4 c; layout(location=1) flat in uint id; layout(location=2) noperspective in vec2 uv;
layout(location=0) out vec4 o0; layout(location=1) out uvec2 o1;
layout(set=0,binding=0) uniform texture2D t; layout(set=0,binding=1) uniform sampler s;
layout(set=0,binding=2) uniform texture2DArray ta; layout(set=0,binding=3) uniform textureCube tc; layout(set=0,binding=4) uniform texture3D t3;
layout(set=0,binding=9) uniform samplerShadow ss; layout(set=0,binding=6) uniform utexture2D tu;
layout(set=0,binding=7,std430) buffer L { uint n; vec4 l[]; } L_;
layout(set=0,binding=5,rgba8) uniform writeonly image2D img;
layout(push_constant) uniform P { uvec4 a; uvec4 of; } p;
void main(){
  vec4 a=texture(sampler2D(t,s),uv)+textureLod(sampler2DArray(ta,s),vec3(uv,1),0.0)+texture(samplerCube(tc,s),c.xyz)+textureGrad(sampler3D(t3,s),c.xyz,dFdxFine(c.xyz),dFdyCoarse(c.xyz));
  a.x+=texture(sampler2DShadow(t,ss),vec3(uv,0.5)); a+=textureGather(sampler2D(t,s),uv,1);
  uvec4 u=texelFetch(usampler2D(tu,s),ivec2(gl_FragCoord.xy),0);
  for(uint i=0;i<min(L_.n,8u);i++){ if(L_.l[i].w<0.0) break; a+=L_.l[i]*fwidth(a.x); }
  uvec4 m=subgroupBallot(a.w>0.5); if(subgroupInverseBallot(m)) a*=2.0;
  if(a.w<0.1) discard;
  imageStore(img,ivec2(uv*4.),a); a.x+=float(textureSize(sampler2D(t,s),0).x)+uintBitsToFloat(p.a.x+p.of[id&3u])+unpackHalf2x16(p.a.y).x;
  o0=gl_FrontFacing?a:-a; o1=u.xy^uvec2(bitfieldExtract(id,3,5),findMSB(id)); gl_FragDepth=clamp(c.z,0.,1.);
}
