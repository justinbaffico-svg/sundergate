// STAND-IN data (gameplay lane fills this in from docs/DESIGN.md).
#include "sim/sim.h"
namespace sg {
#define AB {{"Basic","",.6f,20,.3f,1},{"One","",7,16,2,1},{"Two","",9,16,2,1},{"Three","",12,10,2,1},{"Ultimate","",70,20,6,1}}
static const HeroDef H[NUM_HERO_KITS] = {
  {"brakka","Brakka","the Siegebreaker","Vanguard","",900,90,30,6.2f,60,5,.8f,2.6f,false,1,AB,"","",0x3a3634,0xff7a1e}, {"nyx","Nyx Varrow","the Unlit","Assassin","",560,55,12,7.f,60,5,.45f,1.8f,false,3,AB,"","",0x1b1726,0x9b5cff},
  {"cinder9","Cinder-9","the Walking Furnace","Bruiser","",800,80,25,6.2f,60,5,.7f,2.4f,true,1,AB,"","",0x8a5a22,0xffd23c}, {"odessa","Odessa Quill","the Long Verdict","Marksman","",540,50,10,6.5f,60,5,.45f,1.75f,true,2,AB,"","",0x1d2a55,0x5fe3ff},
  {"thorne","Thorne","the Verdant Oath","Support","",680,70,18,6.4f,60,5,.6f,2.2f,true,2,AB,"","",0x4b3a22,0xb6f05a}, {"volta","Volta Reyes","the Stormheart","Mage","",540,50,10,6.6f,60,5,.45f,1.7f,true,2,AB,"","",0x0f7f86,0xa8ecff},
  {"grimshaw","Grimshaw","Admiral of the Drowned","Vanguard","",840,85,26,6.2f,60,5,.65f,2.3f,false,2,AB,"","",0x1d3340,0x5affb4}, {"kitsura","Kitsura","Nine-Tail Ronin","Duelist","",620,60,15,6.9f,60,5,.45f,1.75f,false,3,AB,"","",0xb3202c,0x6fb7ff},
  {"pip","Pip Sprocket","Demolitions Laureate","Artillery","",520,50,8,6.5f,60,5,.4f,1.3f,true,1,AB,"","",0xf2c21a,0x7fe0b0}, {"seraph","Seraph Null","the Fallen Constant","Controller","",560,52,10,6.4f,60,5,.5f,2.f,true,3,AB,"","",0xeee6da,0xff4fd8}};
const HeroDef& heroDef(int k) { return H[clamp(k, 0, NUM_HERO_KITS - 1)]; }
static const AugmentDef A[] = {{"placeholder","Placeholder","Gameplay lane fills this in.",0}};
int augmentCount() { return 1; } const AugmentDef& augmentDef(int) { return A[0]; }
}  // namespace sg
