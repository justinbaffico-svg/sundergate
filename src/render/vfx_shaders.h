// GLSL for the vfx pass. Colours arrive sqrt-encoded in 8 bits and are squared here.
#pragma once
namespace sg::glsl {
inline const char* kHead = R"(#version 300 es
precision highp float; precision highp int; precision highp sampler2D;
uniform mat4 uVP; uniform vec3 uCam,uRight,uUp,uFwd; uniform float uTime; uniform vec2 uNF; uniform vec2 uRes;
uniform sampler2D uDepth,uNoise,uColor; uniform vec3 uSun,uSunCol,uAmb; uniform sampler2D uClear; uniform ivec2 uFlags; // x: 1 = depth available, y: quality
float linZ(float d){float z=d*2.-1.;return 2.*uNF.x*uNF.y/(uNF.y+uNF.x-z*(uNF.y-uNF.x));}
#ifdef FRAG
float sceneZ(){ivec2 s=textureSize(uDepth,0);return linZ(texelFetch(uDepth,ivec2(gl_FragCoord.xy/uRes*vec2(s)),0).r);}
// Share of an effect at view depth z that may stay: matter in front of a hero and round the crosshair gives way.
float clearing(float z){vec3 m=texture(uClear,gl_FragCoord.xy/uRes).rgb;float h=m.g*64.;return (1.-m.r*smoothstep(h+.9,h-.9,z))*(1.-m.b);}
float ign(vec2 p){return fract(52.9829189*fract(dot(p,vec2(.06711056,.00583715))));}
#endif
#define TAU 6.2831853
)";

// ---------------------------------------------------------------- particles
inline const char* kParticleVS = R"(
layout(location=0) in vec4 aPB; layout(location=1) in vec4 aVL; layout(location=2) in vec4 aS; layout(location=3) in vec4 aR;
layout(location=4) in vec4 aC0; layout(location=5) in vec4 aC1; layout(location=6) in uvec4 aK; layout(location=7) in vec4 aX;
out vec2 vUv,vN; out vec4 vC0,vC1; out float vAge,vZ,vFade,vT; flat out int vKind; flat out vec4 vP; // inten, seed, param, softInv
void main(){
  float t=uTime-aPB.w,life=aVL.w; gl_Position=vec4(3.,3.,3.,1.);
  if(t<0.||t>=life) return;
  float a=t/life,seed=float(aK.w)/255.; int fl=int(aK.z); vKind=int(aK.x);
  vec3 p,v;
  if((fl&1)!=0){ // converge on the target stored in velocity, spiralling by turb radians
    vec3 rel=aPB.xyz-aVL.xyz; float e=a*a*(.4+.6*a),an=aR.z*e; float c=cos(an),s=sin(an);
    vec3 q=vec3(rel.x*c-rel.z*s,rel.y,rel.x*s+rel.z*c)*(1.-e); p=aVL.xyz+q;
    vec3 tang=normalize(vec3(-q.z,0.,q.x)+1e-4); v=(-normalize(q+1e-4)+tang*aR.z*.35)*length(rel)*(.4+2.*a)/life;
  } else {
    float k=max(aS.z,.02),ek=exp(-k*t),f=(1.-ek)/k,gk=aS.w/k;
    p=aPB.xyz+aVL.xyz*f; p.y-=gk*(t-f); v=aVL.xyz*ek; v.y-=gk*(1.-ek);
    float tb=aR.z*min(t,2.); p+=tb*vec3(sin(t*2.3+seed*40.),.45*sin(t*1.7+seed*71.),cos(t*1.9+seed*23.));
    float fy=aR.w;
    if(p.y<fy){float d=fy-p.y; if((fl&2)!=0){p.y=fy+abs(sin(d*1.7))*exp(-d*.8)*.5;v*=exp(-d*.7);v.y*=.2;} else {p.y=fy;v.y=0.;}}
  }
  float e=(fl&8)!=0?1.-(1.-a)*(1.-a)*(1.-a):a, size=mix(aS.x,aS.y,e);
  vec2 c=vec2(float(gl_VertexID&1)*2.-1.,float(gl_VertexID>>1)*2.-1.);
  vec3 rel=p-uCam; float z=dot(rel,uFwd),dist=length(rel);
  float nearF=smoothstep(1.+size*.45,2.6+size*1.35,dist); // never slap a big puff onto the lens
  if(z<.1||nearF<=0.) return;
  float ang=aR.x+aR.y*t; vec2 cs=vec2(cos(ang),sin(ang)); vec3 w; vUv=c;
  if((fl&4)!=0){ vec2 r=mat2(cs.x,cs.y,-cs.y,cs.x)*c; w=p+vec3(r.x,0.,r.y)*size; vN=c; }
  else if(aX.x>0.){ // velocity stretched
    float sp=length(v); vec3 ax=v-uFwd*dot(v,uFwd); float al=length(ax); ax=al>1e-3?ax/al:uUp; vec3 sd=normalize(cross(ax,rel/dist)+1e-5);
    float len=size+al*aX.x*.25; w=p+ax*c.y*len+sd*c.x*size; vN=c; }
  else { vec2 r=mat2(cs.x,cs.y,-cs.y,cs.x)*c; if((fl&16)!=0) r.x*=cos(t*5.+seed*31.),r.y*=.55+.45*sin(t*3.7+seed*17.);
    vN=(fl&16)!=0?c:r; w=p+(uRight*r.x+uUp*r.y)*size; }
  vC0=vec4(aC0.rgb*aC0.rgb,aC0.a); vC1=vec4(aC1.rgb*aC1.rgb,aC1.a); vAge=a; vT=t;
  float fi=aX.z; vFade=nearF*(fi>0.?smoothstep(0.,fi,a):1.); vP=vec4(float(aK.y)/8.,seed,aX.w,1./clamp(size*.55,.06,1.4));
  gl_Position=uVP*vec4(w,1.); vZ=dot(w-uCam,uFwd);
})";
inline const char* kFragIn = R"(
in vec2 vUv,vN; in vec4 vC0,vC1; in float vAge,vZ,vFade,vT; flat in int vKind; flat in vec4 vP; out vec4 o;
float soft(){return clearing(vZ)*(uFlags.x==0?1.:clamp((sceneZ()-vZ)*vP.w,0.,1.));}
)";
inline const char* kLitFS = R"(
void main(){
  float d=length(vUv); float seed=vP.y; vec3 L=vec3(dot(uSun,uRight),dot(uSun,uUp),-dot(uSun,uFwd));
  if(vKind==0){ // smoke, dust, ink
    if(d>1.){o=vec4(0.);return;}
    vec2 q=vUv*(.2+.05*vAge)+vec2(seed*7.3,seed*3.1); vec4 n=texture(uNoise,q+vec2(.02,-.035)*vT);
    float b=1.-d+(n.r-.5)*1.25-vAge*.38+(n.a-.5)*.25; float dens=smoothstep(.0,mix(.95,.5,smoothstep(0.,.25,vP.z)),b);
    dens*=smoothstep(1.,.62,d); float al=dens*vC0.a*vFade*(1.-smoothstep(.45,1.,vAge)); if(al<.004){o=vec4(0.);return;} al*=soft();
    vec3 N=normalize(vec3(vN*1.1+(n.rg-.5)*1.9,sqrt(max(0.,1.-d*d))+.25));
    float l=dot(N,L)*.55+.45; l=max(l,0.); l*=l; vec3 col=vC0.rgb*(uAmb*(.75+.35*N.y)+uSunCol*l*(.75+.25*dens));
    float h=vP.z*pow(max(0.,1.-vAge*1.5),2.); // heat glowing through the crevices, cooling with age
    if(h>.003){float g=smoothstep(.75-h*.75,1.02-h*.35,n.r*.75+(1.-d)*.45); col+=mix(vC1.rgb,vec3(1.,.95,.85)*max(vC1.r,max(vC1.g,vC1.b)),g*g*h*.35)*g*h*vP.x*.8;}
    o=vec4(col*al,al); return;
  }
  float al=0.; vec3 col=vC0.rgb,N=vec3(0.,0.,1.);
  if(vKind==1){ // leaf or petal: pointed oval with a fold
    float w=.52*(1.-vUv.y*vUv.y)*(1.-.25*vUv.y); float e=w-abs(vUv.x); al=smoothstep(0.,.1,e); col=mix(vC0.rgb,vC1.rgb,smoothstep(-.8,.9,vUv.y)); col*=.72+.4*step(0.,vUv.x)-.35*smoothstep(.07,.0,abs(vUv.x)); N=normalize(vec3(sign(vUv.x)*.5,.5,.8));
  } else if(vKind==2){ // angular chip, facets picked by the seed, may still glow
    float an=atan(vUv.y,vUv.x),k=5.+floor(seed*3.); float s=cos(floor(.5+an*k/TAU)*TAU/k-an)*d; al=smoothstep(.86,.78,s*(1.+.25*sin(an*2.+seed*30.)));
    float f=floor(.5+an*3./TAU+seed); N=normalize(vec3(cos(f*2.1),sin(f*2.1)+.3,.9)); col+=0.; float h=vP.z*max(0.,1.-vAge*1.3); col=mix(col,col*.3,h); 
    float l=max(0.,dot(N,L)); col=col*(uAmb+uSunCol*l)+vC1.rgb*vP.x*h*h*(1.-.55*d); al*=vFade*(1.-smoothstep(.85,1.,vAge))*clearing(vZ); o=vec4(col*al,al); return;
  } else { // droplet
    al=smoothstep(1.,.7,d); vec3 q=vec3(vUv,sqrt(max(0.,1.-d*d))); N=q; col+=vC1.rgb*pow(max(0.,dot(q,normalize(L+vec3(0.,0.,1.)))),30.)*3.; }
  float l=max(0.,dot(N,L)*.6+.4); al*=vC0.a*vFade*(1.-smoothstep(.75,1.,vAge))*clearing(vZ); o=vec4((col*(uAmb+uSunCol*l)+vC1.rgb*vP.z*vP.x)*al,al);
})";
inline const char* kGlowFS = R"(
void main(){
  float d=length(vUv),seed=vP.y,I=vP.x; float end=1.-smoothstep(.55,1.,vAge); vec3 c=vC0.rgb; float m=0.,al=0.;
  if(vKind==16){ // fire: noise erosion, white core -> hot -> body colour
    if(d>1.){o=vec4(0.);return;}
    vec2 q=vUv*.15+vec2(seed*5.7,seed*9.1); vec4 n=texture(uNoise,q+vec2(.03,-.12)*vT); float n2=texture(uNoise,q*1.7+vec2(-.04,-.22)*vT).g;
    float b=1.-d+(n.r-.5)*1.25+(n2-.5)*.55; float er=mix(.12,1.05,vAge*sqrt(vAge)); m=smoothstep(er,er+.46,b)*smoothstep(1.,.68,d);
    float heat=clamp((b-er)*1.15,0.,1.)*(1.-vAge*.75); c=mix(vC1.rgb*.8,vC0.rgb,smoothstep(.10,.75,heat)); c=mix(c,vec3(1.,.94,.82)*max(c.r,max(c.g,c.b)),smoothstep(.55,1.1,heat)*.8*(1.-smoothstep(.05,.42,vAge)));
    c*=.10+.95*heat*heat+.25*heat; al=m*(.5+.45*vP.z); 
  } else if(vKind==17){ // spark
    float x=abs(vUv.x),y=vUv.y*.5+.5; float w=.75*sqrt(clamp(y,0.,1.))*smoothstep(1.,.82,y); m=smoothstep(w,w*.2,x)*smoothstep(0.,.35,y); c=mix(vC1.rgb,vC0.rgb,y)+m*m*.35*y; m*=1.-vAge*vAge; al=m*.35;
  } else if(vKind==18){ // ember
    float fl=.65+.35*sin(vT*(9.+seed*14.)+seed*60.); m=(smoothstep(1.,.0,d)*.25+smoothstep(.5,.25,d))*fl; c=mix(vC0.rgb,vC1.rgb,vAge); m*=end; al=m*.2;
  } else if(vKind==19){ // soft glow
    float g=max(0.,1.-d); m=g*g*g*(1.-vAge)*(1.-vAge)+0.; m+=pow(g,9.)*(1.-vAge); c=mix(vC1.rgb,vC0.rgb,g); al=m*vP.z;
  } else if(vKind==20){ // star flare
    vec2 u=abs(vUv); float s=max(0.,1.-u.x)*max(0.,1.-u.y); float ray=max(0.,1.-u.y*22.*(u.x+.06))*max(0.,1.-u.x)+max(0.,1.-u.x*22.*(u.y+.06))*max(0.,1.-u.y); m=(ray*ray*.8+pow(max(0.,1.-d),5.)*1.6)*s*(1.-vAge); c=mix(c,vec3(1.),.45*pow(max(0.,1.-d),3.)); al=m*.2;
  } else if(vKind==21){ // ring
    float w=mix(.16,.03,vAge); m=smoothstep(w,0.,abs(d-1.+w))+smoothstep(.5,0.,1.-d)*.16*step(d,1.); m*=(1.-vAge); c=mix(vC1.rgb,vC0.rgb,m); al=m*.2;
  } else if(vKind==22){ // crackling arc
    float k=floor(vT*24.); float n=texture(uNoise,vec2(vUv.y*.22+seed*3.+k*.37,seed+k*.13)).r-.5; float x=abs(vUv.x-n*1.7*(1.-vUv.y*vUv.y)); m=(smoothstep(.09,.0,x)*1.3+smoothstep(.4,0.,x)*.22)*smoothstep(1.,.6,abs(vUv.y))*end*(.6+.4*fract(k*.618+seed)); al=m*.3;
  } else if(vKind==23){ // glyph: one of four engraved seals
    int g=int(seed*4.); float an=atan(vUv.y,vUv.x); float w=.045; m=smoothstep(w,0.,abs(d-.93))*.8; float k=g==0?3.:g==1?4.:g==2?6.:5.; float poly=cos(floor(.5+an*k/TAU)*TAU/k-an)*d; m+=smoothstep(w*1.5,0.,abs(poly-(k<4.?.40:k<5.?.56:.68))); float an2=an+3.14159/k; float poly2=cos(floor(.5+an2*k/TAU)*TAU/k-an2)*d; m+=smoothstep(w*1.5,0.,abs(poly2-(k<4.?.40:.56)))*(g==1||g==0?1.:0.); m*=end; al=m*.4;
  } else if(vKind==24){ // energy shard
    float e=.95-abs(vUv.x)*1.9-abs(vUv.y); m=smoothstep(0.,.05,e); float f=vUv.x>0.?1.:.45; f*=vUv.y>.0?1.:.75; c=mix(vC1.rgb,vC0.rgb,f)*(.35+.65*f)+smoothstep(.12,.0,e)*vC0.rgb*.8; m*=end; al=m*.75;
  } else if(vKind==25){ // bubble
    m=smoothstep(.25,0.,abs(d-.82))*.7+smoothstep(.22,.0,length(vUv-vec2(-.32,.38)))*1.4; m*=end; al=m*.15;
  } else { // wisp: tapering tongue of spirit fire
    vec2 u=vUv; float y=u.y*.5+.5; float n=texture(uNoise,vec2(u.x*.18+seed*4.,u.y*.16-vT*.45+seed*7.)).r-.5; u.x+=n*1.5*y; float w=(1.-y)*.75*smoothstep(0.,.22,y)+.02; m=smoothstep(w,w*.25,abs(u.x))*smoothstep(1.,.6,y)*end; c=mix(vC1.rgb,vC0.rgb,m*m)*.7; al=m*.45; }
  m*=vFade*vC0.a; if(m<.002){o=vec4(0.);return;} float s=soft(); o=vec4(c*I*m*s,clamp(al*vFade*vC0.a*s,0.,1.));
})";

// ---------------------------------------------------------------- meshes
inline const char* kMeshVS = R"(
layout(location=0) in vec3 aP; layout(location=1) in vec3 aN; layout(location=2) in vec4 aC;
layout(location=3) in vec4 iX; layout(location=4) in vec4 iY; layout(location=5) in vec4 iZ; layout(location=6) in vec4 iC; layout(location=7) in vec4 iE; layout(location=8) in vec4 iP;
out vec3 vW,vN,vL; out vec4 vC; flat out vec4 vI,vE,vQ; out float vZ;
void main(){ vec4 h=vec4(aP,1.); vW=vec3(dot(iX,h),dot(iY,h),dot(iZ,h));
  // normals through the inverse-transpose: divide by squared axis length
  vec3 sx=vec3(iX.x,iY.x,iZ.x),sy=vec3(iX.y,iY.y,iZ.y),sz=vec3(iX.z,iY.z,iZ.z); vec3 n=aN/max(vec3(dot(sx,sx),dot(sy,sy),dot(sz,sz)),1e-6); vN=normalize(sx*n.x+sy*n.y+sz*n.z);
  vL=aP; vC=vec4(aC.rgb*aC.rgb,aC.a); vI=iC; vE=iE; vQ=iP; gl_Position=uVP*vec4(vW,1.); vZ=dot(vW-uCam,uFwd); })";
inline const char* kMeshFS = R"(
in vec3 vW,vN,vL; in vec4 vC; flat in vec4 vI,vE,vQ; in float vZ; out vec4 o;
void main(){ float open=max(clearing(vZ),.30)*smoothstep(1.4,3.8,length(uCam-vW)); if(open<.99&&ign(gl_FragCoord.xy)>=open) discard; vec3 N=normalize(vN),V=normalize(uCam-vW); if(dot(N,V)<0.) N=-N; vec3 alb=vC.rgb*vI.rgb; float nl=max(0.,dot(N,uSun)); float rim=pow(1.-max(0.,dot(N,V)),vQ.w);
  if(vQ.x>.5){ o=vec4(vE.rgb*vE.w*pow(rim,1.5),1.); return; } // event horizon: true black with a burning limb
  vec3 H=normalize(uSun+V); float sp=pow(max(0.,dot(N,H)),36.)*.5; float n=texture(uNoise,vL.xz*.9+vL.y*.4+vQ.z).r;
  vec3 c=alb*(.75+.5*n)*(uAmb*(.7+.3*N.y)+uSunCol*nl)+uSunCol*sp*nl*.4; c+=vE.rgb*vE.w*(vC.a*(.7+.6*n)+rim*.28); o=vec4(c,1.); })";
inline const char* kGhostFS = R"(
in vec3 vW,vN,vL; in vec4 vC; flat in vec4 vI,vE,vQ; in float vZ; out vec4 o;
void main(){ vec3 N=normalize(vN),V=normalize(uCam-vW); float nv=abs(dot(N,V)),rim=pow(1.-nv,vQ.w)*(vQ.w>1.?smoothstep(.0,.30,nv):1.); int st=int(vQ.x+.5); float age=vQ.y,seed=vQ.z; vec3 c=vE.rgb*vE.w; vec3 col=vec3(0.); float a=0.;
  float hit=0.,sf=1.; if(uFlags.x!=0){float dz=sceneZ()-vZ; hit=smoothstep(.55,0.,dz)*step(0.,dz+.05); sf=clamp(dz*3.,0.,1.);}
  if(st==0){ col=c*(rim+.05)*.38; a=vI.a*(rim*.25+.03); col+=vI.rgb*a*.3; col*=sf; a*=sf; }
  else if(st==1){ // hex shield
    vec2 q=vec2(atan(vL.z,vL.x)*1.9,vL.y*2.6)*1.7; vec2 r=vec2(1.,1.732),h=r*.5; vec2 g1=mod(q,r)-h,g2=mod(q-h,r)-h; vec2 g=dot(g1,g1)<dot(g2,g2)?g1:g2; g=abs(g); float hx=.5-max(dot(g,normalize(r)),g.x);
    float ln=smoothstep(.06,.0,hx); float sweep=smoothstep(.25,0.,abs(fract(vL.y*.35-uTime*.45+seed)-.5)); col=c*(rim*1.2+ln*(.08+.5*sweep)*(.35+rim)+hit*1.4); a=clamp(rim*.32+ln*.1*sweep+hit*.3,0.,1.); }
  else if(st==2){ // electric dome
    vec2 q=vec2(atan(vL.z,vL.x)/TAU*2.+seed,vL.y*.55); float n=textureLod(uNoise,q+vec2(uTime*.021,-uTime*.05),0.).r,n2=textureLod(uNoise,q*2.-vec2(uTime*.06,uTime*.03),0.).g; float l=smoothstep(.055,.0,abs(n-.5))+.6*smoothstep(.04,.0,abs(n2-.5)); float fl=.6+.4*sin(uTime*31.+n*20.);
    col=c*(rim*.6+l*fl*(.35+rim)*.8+hit*1.7+.02); a=clamp(rim*.22+l*.22+hit*.35+.03,0.,1.); }
  else if(st==3){ // spectral matter: solid enough to read as planks and canvas, dissolving at the edges
    float n=texture(uNoise,vL.xy*.11+vec2(-uTime*.05,uTime*.02)+seed).r,n2=texture(uNoise,vL.zy*.45).a; float dis=smoothstep(age-.12,age+.2,n*.8+.25); float nl=max(0.,dot(N,uSun))*.5+.5;
    col=vC.rgb*vI.rgb*nl*(uAmb+uSunCol*.35)*(.7+.6*n2)+c*(rim*1.25+.03+.30*pow(n,3.)+vC.a*.9)+c*1.6*smoothstep(.18,.0,abs(n*.8+.25-age)); a=vI.a*(.50+.40*rim+.2*vC.a)*dis; col*=a*1.25; col*=sf;a*=sf; }
  else if(st==4){ // accretion disk, vL.xz in 0.35..1
    float r=length(vL.xz),an=atan(vL.z,vL.x); float s=an/TAU*3.+3.2*log(r)*1.3; float n=textureLod(uNoise,vec2(s*(1./3.)-uTime*.55/r*.3,r*.9+seed),0.).r; float n2=textureLod(uNoise,vec2(an/TAU*2.-uTime*.35/r,r*2.6),0.).a; float b=smoothstep(.36,.44,r)*smoothstep(1.,.55,r); float dop=1.+.65*dot(normalize(vec3(-vL.z,0.,vL.x)),uRight);
    float k=b*pow(n*.65+n2*.6,2.4)*2.6*dop; col=mix(vI.rgb*.9,vec3(1.,.93,.86),smoothstep(.75,.38,r)*.75)*vE.w*k*(1.3-r)*1.6; a=clamp(k*.55,0.,.85); col*=sf;a*=sf; }
  else if(st==5){ // travelling shock shell
    float n=texture(uNoise,vL.xy*.42+vL.z*.37+seed+age*.12).r; float f=(1.-age); float br=smoothstep(.30+age*.35,.62+age*.35,n*.75+rim*.45); col=c*rim*f*br*1.25; a=rim*f*br*.2; col*=sf;a*=sf; }
  else if(st==6){ // pillar of light, hot in the middle
    float n=textureLod(uNoise,vec2(atan(vL.z,vL.x)/TAU*2.,vW.y*.045-uTime*1.4+seed),0.).r; float core=pow(nv,1.6); float f=1.-age; float ends=smoothstep(1.,.55,vL.y); col=mix(c,vec3(vE.w)*max(vE.r,max(vE.g,vE.b)),pow(nv,5.)*.8)*core*(.45+n*.9)*f*ends; a=core*f*.35*ends; }
  else if(st==7){ // ink dome
    float n=textureLod(uNoise,vec2(atan(vL.z,vL.x)/TAU*3.,vL.y*.5)+vec2(uTime*.05,-uTime*.09)+seed,0.).r; float pole=smoothstep(.96,.72,vL.y); float w=smoothstep(.40,.75,n+.30*rim-.15*vL.y)*pole; a=clamp(w*(.06+.80*rim),0.,.75)*vI.a*sf; col=c*(smoothstep(.028,.0,abs(n+.25*rim-.44))*.35*rim*pole+hit*.6)*vI.a; }
  else { // body of flame (foxes, soul fire)
    float n=texture(uNoise,vL.xy*.55+vec2(uTime*.7,-uTime*.25)+seed).r; float k=smoothstep(.2,.75,n+nv*.45); col=mix(c,vec3(vE.w)*max(vE.r,max(vE.g,vE.b)),vC.a*.75+pow(nv,4.)*.10)*(k*.75+.10+vC.a*1.2); a=clamp(k*.7+vC.a,0.,1.)*vI.a; col*=vI.a; }
  float nf=smoothstep(1.,3.4,vZ)*clearing(vZ); o=vec4(col,a)*nf; })";

// ---------------------------------------------------------------- decals
inline const char* kDecalVS = R"(
layout(location=0) in vec4 iP; layout(location=1) in vec4 iH; layout(location=2) in vec4 iC0; layout(location=3) in vec4 iC1; layout(location=4) in vec4 iQ; layout(location=5) in vec4 iE;
flat out vec4 vP,vH,vC0,vC1,vQ,vE; out vec3 vRay;
void main(){ const vec3 k[8]=vec3[8](vec3(-1,-1,-1),vec3(1,-1,-1),vec3(-1,1,-1),vec3(1,1,-1),vec3(-1,-1,1),vec3(1,-1,1),vec3(-1,1,1),vec3(1,1,1));
  const int ix[36]=int[36](0,2,1,1,2,3, 4,5,6,5,7,6, 0,1,4,1,5,4, 2,6,3,3,6,7, 0,4,2,2,4,6, 1,3,5,3,7,5);
  vec3 c=k[ix[gl_VertexID]]; float cs=cos(iP.w),sn=sin(iP.w); vec2 h=iH.xy; int s=int(iQ.x+.5); if(!(s==2||s==12||s==16||s==18)) h=vec2(iH.x);
  float y=c.y>0.?iH.z:-iH.w; vec2 l=c.xz*h*1.12+sign(c.xz)*.3; vec3 w=iP.xyz+vec3(l.x*cs-l.y*sn,y,l.x*sn+l.y*cs); vP=iP;vH=iH;vC0=iC0;vC1=iC1;vQ=iQ;vE=iE;
  vec3 r=w-uCam; vRay=r; gl_Position=uVP*vec4(w,1.); })";
inline const char* kDecalFlatVS = R"(
layout(location=6) in vec4 aW; layout(location=0) in vec4 iP; layout(location=1) in vec4 iH; layout(location=2) in vec4 iC0; layout(location=3) in vec4 iC1; layout(location=4) in vec4 iQ; layout(location=5) in vec4 iE;
flat out vec4 vP,vH,vC0,vC1,vQ,vE; out vec3 vRay;
void main(){ vP=iP;vH=iH;vC0=iC0;vC1=iC1;vQ=iQ;vE=iE; vRay=aW.xyz; gl_Position=uVP*vec4(aW.xyz,1.); gl_Position.z-=.0006*gl_Position.w; })";
inline const char* kDecalFS = R"(
flat in vec4 vP,vH,vC0,vC1,vQ,vE; in vec3 vRay; out vec4 o;
vec4 N(vec2 p){return texture(uNoise,p);}
vec4 NP(vec2 p){return textureLod(uNoise,p,0.);} // polar lookups: atan jumps at the seam, so no derivatives
float ln(float d,float w){return smoothstep(w,w*.35,abs(d));}
void over(inout vec4 b,vec4 t){b=b*(1.-t.a)+t;}
void main(){
#ifdef FLAT
  vec3 w=vRay; float vm=1.;
#else
  vec3 ray=vRay/dot(vRay,uFwd); vec3 w=uCam+ray*sceneZ(); float h=w.y-vP.y; float vm=smoothstep(vH.z,vH.z*.35,h)*smoothstep(-vH.w,-vH.w*.75,h);
  if(vm<=0.) discard;
#endif
  float cs=cos(vP.w),sn=sin(vP.w); vec2 dx=w.xz-vP.xz; vec2 p=vec2(dx.x*cs+dx.y*sn,-dx.x*sn+dx.y*cs); int s=int(vQ.x+.5); float age=vQ.y,prog=vQ.z,seed=vQ.w,t=vE.y,I=vC0.w,al=vC1.w; vec3 c0=vC0.rgb,c1=vC1.rgb;
  float R=vH.x,r=length(p),rr=r/R,an=atan(p.y,p.x); bool isLine=s==2||s==12||s==16||s==18; float sd=r-R; 
  if(isLine){vec2 q=abs(p)-vH.xy; sd=min(max(q.x,q.y),0.)+length(max(q,0.));}
  if(s==13) sd=max(r-R,(abs(an)-vH.y)*max(r,.3));
  if(sd>.3) discard;
  vec4 c=vec4(0.); float in_=smoothstep(.0,-.12,sd); vec4 n=N(w.xz*.11+seed);
  if(s==0){ float k=1.-pow(1.-age,3.); float rn=mix(.12,.95,k); float wd=mix(.16,.05,age); float a2=NP(vec2(an/TAU*3.,seed+age*.2)).r; float e=rr-rn-(a2-.5)*.07; float b=exp(-e*e/(wd*wd)*(e>0.?5.:.7)); float f=(1.-age); c.rgb=mix(c1,c0,b)*I*b*f*(.55+a2); c.a=b*f*.35*al; }
  else if(s==1){ float pulse=.75+.25*sin(t*9.); float fill=step(rr,prog)*.16+smoothstep(.05*R+.06,0.,abs(r-R*prog))*.5*step(.01,prog); float hatch=smoothstep(.42,.5,abs(fract((p.x+p.y)*.42-t*.25)-.5)); vec3 e=c0; c.rgb=e*I*(fill+hatch*.10+.05)*in_; c.a=(fill*.55+.18)*in_*al; c.rgb+=c1*ln(rr-.5,.02)*.8*pulse; }
  else if(s==2){ float ch=fract((p.x-abs(p.y)*.9)/1.9-t*1.3); float k=smoothstep(.62,.7,ch)*smoothstep(1.,.92,ch); float fill=step((p.x+R)/(2.*R),prog)*.14; c.rgb=c0*I*(k*.42+fill+.05)*in_; c.a=(k*.35+.16+fill)*in_*al; }
  else if(s==3){ vec2 cq=w.xz+(N(w.xz*.09+seed).rg-.5)*2.6; float e=min(N(cq*.10+seed).b,N(cq.yx*.27+seed).b*1.5); float grow=smoothstep(1.,.72,rr/clamp(prog>0.?prog:1.,.05,1.)); float k=smoothstep(.17*(1.25-rr),.0,e)*grow; float hot=pow(1.-age,1.6); c.rgb=mix(c1,c0,k*hot)*I*k*hot*(1.35-rr); c.a=clamp(k*.9+smoothstep(1.,.2,rr+(n.r-.5)*.5)*.45,0.,.85)*al*(1.-smoothstep(.7,1.,age)); }
  else if(s==4){ float k=smoothstep(1.,.35,rr+(n.r-.5)*.8); c.a=k*al*(1.-smoothstep(.6,1.,age)); c.rgb=c1*c.a*.4+c0*I*.45*pow(k,2.)*pow(1.-age,6.)*smoothstep(.13,.0,N(w.xz*.21+seed).b); }
  else if(s==5){ float e=rr+(n.r-.5)*.34; float k=smoothstep(1.,.86,e); float a1=N(w.xz*.09+vec2(t*.05,t*.03)).r,a2=N(w.xz*.21-vec2(t*.07,-t*.04)+a1*.35).r; float vein=N(w.xz*.17+a1*.2+t*.012).b; float heat=smoothstep(.44,.82,a2)*.6+smoothstep(.15,.0,vein)*.75; heat*=1.15-.5*rr; c.rgb=(c1*.10+mix(c1,c0,min(heat,1.))*heat*1.05+vec3(1.,.85,.6)*pow(heat,5.)*.22)*I*k; c.a=k*.92*al; c.rgb+=c0*I*.55*smoothstep(.07,.0,abs(e-.93)); c*=al; }
  else if(s==6){ float g=0.; for(int i=0;i<3;i++){ float fi=float(i); float k=5.+fi*2.; float ph=an*k*.5+t*(.25-.2*fi)+fi; float pr=(.42+.27*fi)*(.62+.38*abs(cos(ph)))*min(1.,prog*1.6); float d=rr-pr; g+=smoothstep(.022,.004,abs(d))*(.9-.2*fi)+smoothstep(.0,-.22,d)*.10*(1.+.8*abs(cos(ph))); } float br=.8+.2*sin(t*3.5-rr*7.); c.rgb=mix(c1,c0,clamp(g,0.,1.))*I*g*br*in_; c.a=clamp(g*.4+.08,0.,.6)*in_*al; }
  else if(s==7){ float g=ln(rr-.93,.016)+ln(rr-.70,.012)+ln(rr-.34,.012); float a1=fract((an+t*.35)/TAU*36.),a2=fract((an-t*.6)/TAU*12.); g+=smoothstep(.1,.05,abs(a1-.5))*step(.86,rr)*step(rr,.93)*.8+smoothstep(.06,.03,abs(a2-.5))*step(.60,rr)*step(rr,.70); float k=6.; float a3=an+t*.35; float tri=cos(floor(.5+a3*3./TAU)*TAU/3.-a3)*rr,a4=a3+3.14159; float tri2=cos(floor(.5+a4*3./TAU)*TAU/3.-a4)*rr; g+=(ln(tri-.35,.012)+ln(tri2-.35,.012))*.8*step(rr,.72); float close=mix(1.,.05,prog); vec3 hot=c1*1.8*(ln(rr-close,.03)+smoothstep(.10,.0,rr-close)*step(close,rr)*.25); g*=step(rr,1.); c.rgb=c0*I*g+hot*I*step(rr,1.); c.a=clamp(g*.6+.22*smoothstep(1.,.2,rr),0.,.8)*al; }
  else if(s==8){ float band=smoothstep(.84,.85,rr)*smoothstep(1.,.99,rr); float st=smoothstep(.46,.54,abs(fract(an/TAU*20.+t*.12+rr*1.5)-.5)*2.); float wedge=step(fract(an/TAU+.75),prog); float blink=.55+.45*step(.5,fract(t*(1.5+prog*prog*9.))); 
    float a3=an*1.5; float fan=step(.0,cos(an*3.+t*.6))*smoothstep(.20,.21,rr)*smoothstep(.56,.55,rr)+smoothstep(.13,.12,rr); c.rgb=c0*I*(band*st*1.2+fan*blink*.9+ln(rr-.62,.012)+wedge*.18*step(rr,.84)); c.a=clamp(band*.9+fan*.6+.28*step(rr,.84),0.,.92)*al; c.rgb+=c1*I*wedge*ln(rr-.72,.05)*1.6; }
  else if(s==9){ float g=ln(rr-.95,.018)+ln(rr-.80,.010); float a1=an+t*.5,a2=an-t*.8; float hx=cos(floor(.5+a1*6./TAU)*TAU/6.-a1)*rr,sq=cos(floor(.5+a2*4./TAU)*TAU/4.-a2)*rr; g+=ln(hx-.68,.014)+ln(sq-.42,.013)+ln(rr-.2,.02); g+=smoothstep(.12,.06,abs(fract(a1/TAU*6.+.5)-.5))*ln(rr-.875,.05)*.9; c.rgb=mix(c1,c0,clamp(g,0.,1.))*I*g*step(rr,1.)*smoothstep(0.,.15,prog*1.2-rr+.1); c.a=clamp(g*.6+.2*smoothstep(1.,.3,rr),0.,.8)*al; }
  else if(s==10){ float sw=NP(vec2(an/TAU*2.+rr*.8-t*.10,rr*.7+t*.05)).r; float k=smoothstep(1.,.75,rr+(sw-.5)*.45); c.a=k*(.42+.36*smoothstep(.2,.95,rr)+.18*(sw-.5))*al; c.rgb=c0*I*(smoothstep(.035,.0,abs(sw-.5))*.30*k*smoothstep(.15,.7,rr)+smoothstep(.05,.0,abs(rr+(sw-.5)*.3-.90))*.6)*al; }
  else if(s==11){ float k=floor(t*14.); float n1=NP(vec2(an/TAU*4.+k*.31,rr*.35+k*.17+seed)).r,n2=N(p*.16+k*.23).g; float arc=smoothstep(.035,.0,abs(n2-.5))*smoothstep(1.,.6,rr)+smoothstep(.06,.0,abs(rr-.92-(n1-.5)*.22)); float ringy=smoothstep(.22,.0,abs(rr-.92))*.25; c.rgb=mix(c1,c0,clamp(arc,0.,1.))*I*(arc*.8+ringy*.7); c.a=clamp(arc*.4+.1*step(rr,1.),0.,.7)*al; }
  else if(s==12){ float x=p.x+R; float grow=smoothstep(prog*2.*R,prog*2.*R-.8,x); float v=0.,lit=0.; for(int i=0;i<3;i++){ float fi=float(i); float y=sin(x*(1.1+.35*fi)+fi*2.1+seed*9.)*vH.y*.55+sin(x*3.1+fi)*.08; float wd=(.17-.03*fi)*(.6+.4*smoothstep(0.,2.,prog*2.*R-x)); float d=(p.y-y); float th=smoothstep(.8,1.,abs(fract(x*1.2+fi*.33)-.5)*2.); float k=smoothstep(wd+th*.16,wd*.6,abs(d)); v=max(v,k); lit=max(lit,k*(.5+.5*d/wd)); } v*=grow; c.a=clamp(v*.96+smoothstep(vH.y*1.2,0.,abs(p.y))*.4*grow,0.,1.)*al; c.rgb=(c1*(.25+lit)*v*(uAmb+uSunCol*.7)+c0*I*(pow(lit,5.)*.5+smoothstep(.2,.0,abs(x-prog*2.*R+.5))*.9*in_)*grow)*al; }
  else if(s==13){ float ch=smoothstep(.35,.5,abs(fract(r*.4-t*1.1)-.5)); c.rgb=c0*I*(ch*.25+.08)*in_; c.a=(.15+ch*.15)*in_*al; }
  else if(s==14){ float a1=an*3.+log(max(rr,.03))*7.+t*7.; float k=pow(.5+.5*sin(a1),4.)*smoothstep(1.,.7,rr)*smoothstep(.0,.2,rr); c.rgb=mix(c1,c0,k)*I*k*(1.4-rr); c.a=clamp(k*.45+smoothstep(1.,.0,rr)*.6,0.,.85)*al; }
  else if(s==15){ float k=max(0.,1.-rr); k*=k; c.rgb=c0*I*k; c.a=k*.2*al; c*=al; }
  else if(s==16){ float x=p.x/R; float wd=vH.y*(1.-x*x)*(.6+.8*n.a); float d=abs(p.y)/max(wd,.01); float k=smoothstep(1.,.3,d); float hot=pow(1.-age,1.4); float rev=step(x,mix(-1.,1.2,min(1.,age*9.))); c.rgb=(mix(c1,c0,smoothstep(.7,.1,d))*I*smoothstep(.9,.1,d)*hot)*rev; c.a=k*.85*al*(1.-smoothstep(.6,1.,age))*rev; }
  else if(s==17){ float e=rr+(n.r-.5)*.2; float k=smoothstep(1.,.85,e); float rp=sin(rr*R*3.6-t*5.+n.g*4.); float f=smoothstep(.55,1.,rp)*.5+smoothstep(.05,.0,abs(n.g-.5))*.4; c.rgb=(c1*.4+c0*f)*I*k; c.a=k*.6*al; c.rgb+=c0*I*smoothstep(.09,.0,abs(e-.92))*.8; }
  else { float x=(p.x/R)*.5+.5; float d=abs(p.y)/vH.y+(n.r-.5)*.7; float k=smoothstep(1.,.55,d)*step(x,prog); float cool=pow(1.-age,.8); float v=N(w.xz*.28+vec2(t*.04)).r; c.rgb=mix(c1,c0,smoothstep(.45,.0,d)*cool+v*.3)*I*k*cool*(.4+v); c.a=k*.92*al*(1.-smoothstep(.8,1.,age)); }
  if(vE.x>.5){ // team edge: dark keyline under a bright line so it reads on snow and on basalt alike
    vec3 ec=vE.x<1.5?vec3(.0,.50,1.):vec3(1.,.012,.010); float px=clamp(length(uCam-w)*.0050,.035,.14); float k=smoothstep(.13+px*2.6,.09+px*1.3,abs(sd+.1)); over(c,vec4(0.,0.,0.,k*.8*al)); float b=smoothstep(.07+px,.04+px*.5,abs(sd+.1)); over(c,vec4(ec*(vE.x<1.5?1.3:2.6)*b,b)*(vE.x<1.5?al*.75:al)); c.rgb+=ec*exp(min(sd,0.)*2.2)*.42*step(sd,0.)*al; c.a=max(c.a,exp(min(sd,0.)*1.8)*.30*step(sd,0.)*al); }
  o=c*vm;
})";

// ---------------------------------------------------------------- ribbons
inline const char* kRibbonVS = R"(
layout(location=0) in vec3 aP; layout(location=1) in vec2 aU; layout(location=2) in vec4 aC0; layout(location=3) in vec4 aC1; layout(location=4) in vec4 aQ;
out vec2 vU; out vec4 vC0,vC1,vQ; out float vZ; void main(){ vU=aU; vC0=vec4(aC0.rgb*aC0.rgb,aC0.a); vC1=vec4(aC1.rgb*aC1.rgb,aC1.a); vQ=aQ; gl_Position=uVP*vec4(aP,1.); vZ=dot(aP-uCam,uFwd); })";
inline const char* kRibbonFS = R"(
in vec2 vU; in vec4 vC0,vC1,vQ; in float vZ; out vec4 o; // vU.x along (metres or 0..1), vU.y across -1..1
void main(){ float age=vQ.x,seed=vQ.z,I=vQ.w,A=vC0.a; int s=int(vQ.y+.5); float y=vU.y,ay=abs(y); vec3 c=vec3(0.); float a=0.; float sf=uFlags.x==0?1.:clamp((sceneZ()-vZ)*4.,0.,1.); float f=1.-age;
  if(s==0){ float n=texture(uNoise,vec2(vU.x*.10-uTime*.9+seed,y*.22+seed)).r; float e=max(0.,1.-ay); float k=smoothstep(age*.9,age*.9+.45,e*(.55+n*.9)); c=mix(vC1.rgb,vC0.rgb,e)+vec3(1.)*pow(e,8.)*.22; c*=k*(.25+e); a=k*e*.35; }
  else if(s==1){ float e=1.-ay; float core=smoothstep(.72,.93,e); c=mix(vC1.rgb,vec3(1.),core*.85)*(core*1.7+pow(e,3.)*.45)*f; a=core*.6*f; }
  else if(s==2){ // slash: y=1 is the sharp leading edge, u runs tail to head
    float n=texture(uNoise,vec2(vU.x*.16+seed,y*.55+seed*3.)).a; float body=smoothstep(-1.,.92,y); float e=pow(body,2.2)*smoothstep(1.,.9,y); float t=smoothstep(0.,.65,vU.x)*smoothstep(1.,.985,vU.x); float k=e*t*smoothstep(age*1.1-.1,age*1.1+.25,n*.6+vU.x*.6); float edge=smoothstep(.62,.93,y)*smoothstep(1.,.94,y)*t; c=mix(vC1.rgb,vC0.rgb,body*vU.x)*k*1.1+mix(vC0.rgb,vec3(1.),.55)*edge*k*1.6; a=clamp(k*.55+edge*k*.4,0.,.9)*(1.-age*.6); }
  else if(s==3){ float n=texture(uNoise,vec2(vU.x*.16+seed,y*.2+seed-uTime*.05)).r; float k=smoothstep(.1,.6,(1.-ay)*(.6+n)-age*.55); a=k*.6*f; c=vC0.rgb*(uAmb+uSunCol*.6)*a+vC1.rgb*I*.0; c/=max(I,.001); c+=vC1.rgb*k*pow(f,6.)*.8; }
  else if(s==4){ float n=texture(uNoise,vec2(vU.x*.05-uTime*1.7+seed,y*.12)).r; float w=.32+.5*n; float core=smoothstep(w*.75,w*.15,ay); float g=pow(max(0.,1.-ay),2.2); c=mix(vC1.rgb,vC0.rgb,g)*g*1.15+mix(vC0.rgb,vec3(1.,.98,.94),.6)*core*1.1; a=clamp(core*.7+g*.25,0.,1.); float fd=1.-smoothstep(.35,1.,age); c*=fd;a*=fd; }
  else if(s==5){ // chain links seen flat then edge-on
    float x=vU.x*2.2; float i=floor(x),u=fract(x)*2.-1.; bool odd=mod(i,2.)>.5; float d; if(odd){d=abs(length(vec2(u*.9,y*1.15))-.62);d=smoothstep(.24,.14,d);} else d=smoothstep(.26,.16,ay)*smoothstep(1.,.85,abs(u)); float l=.5+.5*y; c=(vC1.rgb*(uAmb+uSunCol*l))/max(I,.001)+vC0.rgb*(.12+.25*(1.-l)); c*=d; a=d; float g=max(0.,1.-ay); c+=vC0.rgb*g*g*.16; }
  else if(s==6){ float n=texture(uNoise,vec2(vU.x*.5+seed,y*.25)).r; float w=.62+.3*n; float k=smoothstep(w,w-.15,ay); float l=.35+.65*(y*.5+.5); float vein=smoothstep(.1,.0,abs(y-.25*sin(vU.x*4.+seed*9.))); c=(vC1.rgb*l*(.6+.7*n)*(uAmb+uSunCol*.8))/max(I,.001)+vC0.rgb*vein*.5; c*=k;a=k; }
  else if(s==7){ float n=texture(uNoise,vec2(vU.x*.18+seed,y*.5+seed*3.)).r; float body=smoothstep(-1.,.8,y)*smoothstep(1.,.9,y); float t=smoothstep(0.,.6,vU.x)*smoothstep(1.,.985,vU.x); float k=body*t*smoothstep(age*1.1-.1,age*1.1+.2,n*.6+vU.x*.55); float edge=smoothstep(.55,.9,y)*smoothstep(1.,.92,y)*t; a=clamp(k*1.5,0.,.96); edge=smoothstep(.72,.95,y)*smoothstep(1.,.95,y)*t; c=vC0.rgb*edge*k*1.3+vC1.rgb*k*.07+vC0.rgb*.06*k*smoothstep(-1.,-.6,y); }
  else if(s==8){ // curtain: y -1 ground .. 1 top
    float h=y*.5+.5; float n=texture(uNoise,vec2(vU.x*.035+seed,h*.5-uTime*.35)).r,n2=texture(uNoise,vec2(vU.x*.09-seed,h*.9-uTime*.8)).a; float k=smoothstep(h*1.05,h*1.05+.35,n*.9+n2*.35)*smoothstep(0.,.30,h); // the foot fades out: the ground under it is being destroyed
    c=mix(vC1.rgb,vC0.rgb,k)*k*(1.5-h)+vec3(1.,.95,.9)*pow(k*(1.-h),4.)*1.2; a=k*.7*(1.-h*.6); c*=f;a*=f; }
  else if(s==10){ float core=smoothstep(.42,.12,ay),g=max(0.,1.-ay); float fd=(1.-age)*(1.-age); c=(mix(vC1.rgb,vC0.rgb,g)*g*g*.75+mix(vC0.rgb,vec3(1.),.75)*core*.8)*fd; a=(core*.6+g*g*.35)*fd; }
  else { float n=texture(uNoise,vec2(vU.x*.22-uTime*1.3+seed,y*.25+seed)).r; float e=1.-ay; float k=smoothstep(age*.95,age*.95+.4,e*.55+(n-.3)*.9); float heat=k*(1.-age); c=mix(vC1.rgb,vC0.rgb,heat)*k*(.4+heat)+vec3(1.)*pow(heat*e,4.); a=k*.35; }
  sf=(s==8||s==5||s==6)?1.:sf; sf*=smoothstep(1.8,5.4,vZ)*clearing(vZ); o=vec4(c*I*A*sf,clamp(a*A*sf,0.,1.)); })";

// ---------------------------------------------------------------- refraction
inline const char* kDistortVS = R"(
layout(location=0) in vec4 iP; layout(location=1) in vec4 iQ; out vec2 vU; flat out vec4 vQ; out vec2 vS; out float vZ; flat out vec2 vC; flat out float vR;
void main(){ vec2 c=vec2(float(gl_VertexID&1)*2.-1.,float(gl_VertexID>>1)*2.-1.); vec3 w=iP.xyz+(uRight*c.x+uUp*c.y)*iP.w; gl_Position=uVP*vec4(w,1.); vec4 ce=uVP*vec4(iP.xyz,1.); vC=ce.xy/ce.w*.5+.5; vU=c; vQ=iQ; vZ=dot(w-uCam,uFwd); vR=iP.w/max(1.,vZ); if(dot(iP.xyz-uCam,uFwd)<1.) gl_Position=vec4(3.); })";
inline const char* kDistortFS = R"(
in vec2 vU; flat in vec4 vQ; in float vZ; flat in vec2 vC; flat in float vR; out vec4 o;
void main(){ float d=length(vU); if(d>1.) discard; vec2 uv=gl_FragCoord.xy/uRes; vec2 dir=uv-vC; float m,k; 
  if(vQ.z>.5){ k=-vQ.y*.16/(d*d*6.+.18)*(1.-d)*(1.-d); m=smoothstep(1.,.8,d); dir=normalize(dir+1e-5)*vR; float s=vQ.y*2.2*(1.-d)*(1.-d); dir=mat2(cos(s),-sin(s),sin(s),cos(s))*dir; }
  else { float r=1.-pow(1.-vQ.x,2.5); float e=(d-r*.9)/.13; k=-exp(-e*e)*vQ.y*(1.-vQ.x)*.085; m=exp(-e*e*.6)*(1.-vQ.x); dir=normalize(dir+1e-5)*vR; }
  if(uFlags.x!=0) m*=clamp((sceneZ()-vZ)*.7+.6,0.,1.);
  vec2 off=dir*k; float ol=length(off); off*=min(1.,.045/max(ol,1e-5)); if(vQ.z>.5) off=dir*k; vec2 q=uv+off; vec3 c; if(uFlags.y>=2){ c.r=texture(uColor,uv+off*1.03).r; c.g=texture(uColor,q).g; c.b=texture(uColor,uv+off*.97).b; } else c=texture(uColor,q).rgb; m=clamp(m*1.6,0.,1.)*smoothstep(0.,.05,min(min(uv.x,1.-uv.x),min(uv.y,1.-uv.y)))*clearing(vZ); o=vec4(c*m,m); })";
}  // namespace sg::glsl
