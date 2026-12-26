#include "sim/world_internal.h"
#include <utility>
namespace sg {
using namespace land;
namespace {
struct Writer {
  std::vector<u8>& data;
  void byte(u8 x){data.push_back(x);}
  void word(u32 x){byte(x);byte(x>>8);}
  void full(u32 x){word(x);word(x>>16);}
  void var(u32 n){while(n>=128){byte(n|128);n>>=7;}byte(n);}
};
struct Reader {
  const u8* data;size_t size;bool valid=true;
  u8 byte(){if(!size){valid=false;return 0;}size--;return *data++;}
  u32 word(){u32 a=byte();return a|(u32(byte())<<8);}
  u32 full(){u32 a=word();return a|(word()<<16);}
  u32 var(){
    u32 v=0;
    for(int i=0;i<35;i+=7){u32 b=byte();v|=(b&127)<<i;if(!(b&128))return v;}
    valid=false;return 0;
  }
};
u32 digest(const u8* data,size_t n){
  u32 h=2166136261u;
  for(size_t i=0;i<n;i++)h=(h^data[i])*16777619u;
  return h;
}
bool same(Edit a,Edit b){
  return a.start==b.start && a.until==b.until && a.hot==b.hot && a.from==b.from && a.fill==b.fill && a.mat==b.mat;
}
}
u32 World::hash()const{
  u32 h=hash32(d->seed+u32(d->ep))^d->checksum;
  if(d->next>=0)h^=hash32((d->next+1)*1024u+d->tick-d->begin);
  for(int i=0;i<int(d->blocks.size());i++){
    const auto& b=d->blocks[i];
    if(b.state!=BS_INTACT || b.hp!=b.maxHp)
      h^=hash32(i*7919u+std::bit_cast<u32>(b.hp)+b.state*57u+b.changedTick*1327u);
  }
  return h;
}
void World::serialize(std::vector<u8>& out)const{
  const auto& w=*d;
  out.clear();Writer p{out};
  p.full(0x31574753);p.full(w.seed);p.var(w.tick);p.byte(w.ep);p.byte(w.next+1);p.var(w.begin);
  // Encode repeated brush headers once. The quantized centres/radii are also exactly
  // what apply() uses, so reconstruction has no additional rounding.
  size_t start=out.size();
  p.byte(0);p.var(u32(w.journal.size()));
  u32 prev=0;
  for(size_t i=0;i<w.journal.size();){
    auto& b=w.journal[i];
    size_t j=i+1;
    while(j<w.journal.size()){
      auto& a=w.journal[j];
      if(a.tick!=b.tick || a.until!=b.until || a.kind!=b.kind || a.mat!=b.mat || a.radius!=b.radius)break;
      j++;
    }
    p.var(b.tick-prev);prev=b.tick;
    p.byte(b.kind|(b.mat<<2)|(j>i+1?128:0));
    if(j>i+1)p.var(u32(j-i));
    p.var(b.radius);if(b.kind==OP_FILL)p.var(b.until-b.tick);
    for(;i<j;i++){
      auto& a=w.journal[i];p.word(a.x);p.word(a.y);p.word(a.z);
    }
  }
  // Alternative sparse grid delta. Stop trying it once it exceeds the brush stream.
  size_t end=out.size();
  p.byte(1);
  int last=-1;
  for(int i=0;i<N;){
    if(!w.overflow && out.size()-end>=end-start)break;
    if(!w.active[i/32]){i=(i/32+1)*32;continue;}
    if(!(w.active[i/32]&(1u<<(i%32)))){i++;continue;}
    Edit e=w.edit[i];
    int j=i+1;
    while(j<N && same(e,w.edit[j]) && w.den[j]==w.den[i] && w.mat[j]==w.mat[i] && w.heat[j]==w.heat[i])j++;
    p.var(i-last);p.var(j-i);
    p.var(e.start);p.var(e.until);p.var(e.hot);p.byte(e.from);p.byte(e.fill);p.byte(e.mat);
    p.byte(w.den[i]);p.byte(w.mat[i]);p.byte(w.heat[i]);last=j-1;i=j;
  }
  p.var(0);
  if(w.overflow || out.size()-end<end-start)out.erase(out.begin()+start,out.begin()+end);
  else out.resize(end);
  last=-1;
  for(int i=0;i<int(w.blocks.size());){
    auto& b=w.blocks[i];
    if(b.state==BS_INTACT && b.hp==b.maxHp && !b.changedTick){i++;continue;}
    int j=i+1;
    while(j<int(w.blocks.size())){
      auto& a=w.blocks[j];
      if(a.state!=b.state || a.changedTick!=b.changedTick || (a.hp==a.maxHp? -1.f:a.hp)!=(b.hp==b.maxHp?-1.f:b.hp))break;
      j++;
    }
    p.var(i-last);p.var(j-i);p.var(w.tick-b.changedTick);
    p.byte(b.state|(b.hp==b.maxHp?4:b.hp==0?8:0));
    if(b.hp!=0 && b.hp!=b.maxHp)p.full(std::bit_cast<u32>(b.hp));
    i=j;last=i-1;
  }
  p.var(0);
  // A snapshot may occur between apply and step, before invalidated columns refresh.
  last=-1;
  for(int i=0;i<Nodes;i++)if(w.stale[i]){
    p.var(i-last);last=i;p.full(std::bit_cast<u32>(w.height[i]));
  }
  p.var(0);p.full(hash());p.full(digest(out.data(),out.size()));
}
bool World::deserialize(const u8* data,size_t len){
  if(!data || len<20)return false;
  Reader tail{data+len-4,4};
  if(tail.full()!=digest(data,len-4))return false;
  Reader r{data,len-4};
  if(r.full()!=0x31574753)return false;
  u32 seed=r.full(),tick=r.var();int ep=r.byte(),next=int(r.byte())-1;u32 begin=r.var();
  if(ep>3 || next>3 || (next>=0 && tick>=begin+End))return false;
  World tmp;tmp.init(seed);auto& w=*tmp.d;
  if(ep)w.load(ep);
  w.tick=tick;w.begin=begin;w.next=next;
  bool wave=next>=0 && tick>=begin+Blast;
  u32 cutoff=wave?begin+Blast-1:tick;
  u8 format=r.byte();
  if(format==0){
    u32 count=r.var(),time=0;
    if(count>MaxOps)return false;
    std::vector<u32> updated(N);
    while(count && r.valid){
      time+=r.var();u8 code=r.byte();u32 run=code&128?r.var():1;
      Brush b{};b.tick=time;b.kind=code&3;b.mat=(code>>2)&31;b.radius=u16(r.var());
      if(b.kind==OP_FILL)b.until=time+r.var();
      if(!run || run>count || time>cutoff || b.mat>=MT_COUNT || b.radius>8192)return false;
      count-=run;
      while(run-- && r.valid){
        b.x=i16(r.word());b.y=i16(r.word());b.z=i16(r.word());
        w.journal.push_back(b);w.paint(b,updated.data());
      }
    }
    w.checksum=0;
    for(int j=0;j<int(w.active.size());j++)for(u32 bits=w.active[j];bits;bits&=bits-1){
      int i=j*32+std::countr_zero(bits);
      u32 t=cutoff-((cutoff-j)&7);
      w.advance(i,std::max(t<=cutoff?t:0u,updated[i]));
    }
  }else if(format==1){
    int last=-1;
    while(u32 delta=r.var()){
      if(delta>N)return false;
      int i=last+int(delta);u32 run=r.var();
      if(i>=N || !run || run>u32(N-i))return false;
      Edit e{r.var(),r.var(),r.var(),r.byte(),r.byte(),r.byte()};
      u8 v=r.byte(),m=r.byte(),h=r.byte();
      if(m>=MT_COUNT || e.mat>=MT_COUNT)return false;
      for(last=i+int(run)-1;i<=last;i++){
        w.active[i/32]|=1u<<(i%32);
        w.edit[i]=e;w.den[i]=v;w.mat[i]=m;w.heat[i]=h;
        w.checksum^=hash32(i ^ (e.start*733u) ^ (e.until*1039u) ^ (e.hot*3593u) ^
          (e.from*65537u) ^ (e.fill*7951u) ^ (e.mat*100003u) ^ (v*256u+m+h*65536u));
      }
    }
    w.overflow=last>=0;
  }else return false;
  if(wave)w.transition(0,tick-begin);
  w.blocks=w.home().blocks;
  int last=-1;
  while(u32 delta=r.var()){
    if(delta>MAX_BLOCKS)return false;
    int i=last+int(delta);u32 run=r.var(),age=r.var();u8 flags=r.byte();
    if(!run || run>MAX_BLOCKS || i+run>w.blocks.size() || (flags&3)>BS_RETURNING || age>tick)return false;
    float hp=flags&12?0:std::bit_cast<float>(r.full());
    if(!std::isfinite(hp))return false;
    for(last=i+int(run)-1;i<=last;i++){
      auto& b=w.blocks[i];b.state=flags&3;b.changedTick=tick-age;b.hp=flags&4?b.maxHp:hp;
    }
  }
  w.refresh(true);last=-1;
  while(u32 delta=r.var()){
    if(delta>Nodes || (last+=int(delta))>=Nodes)return false;
    w.height[last]=std::bit_cast<float>(r.full());w.stale[last]=true;w.reroute=true;
  }
  if(w.reroute)w.flood();
  if(r.full()!=tmp.hash() || r.size || !r.valid)return false;
  w.ev.clear();std::swap(d,tmp.d);return true;
}
}
