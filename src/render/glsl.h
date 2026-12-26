// Shared GLSL chunks. Every program gets kFrame; lit programs add kLighting (fragment only).
#pragma once
namespace sg::glsl {
extern const char* kFrame;      ///< precision, UBO, small helpers. Both stages.
extern const char* kLighting;   ///< shadows, GGX, ambient, point lights, fog. Needs kFrame.
extern const char* kMaterials;  ///< texture-array fetch helpers. Needs kFrame.
extern const char* kFullscreenVs;
extern const char* kNoiseLib;   ///< tileable procedural noise for baking
}
