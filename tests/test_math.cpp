#include "test.h"
#include "core/math.h"
using namespace sg;
TEST(math_inverse) { Mat4 a = trs({1, 2, 3}, quatYaw(.7f), {2, 2, 2}), b = a * inverse(a); for (int i = 0; i < 16; i++) CHECK(std::fabs(b.m[i] - (i % 5 == 0)) < 1e-4f); }
TEST(math_yaw) { Vec3 f = rotate(quatYaw(1.1f), {1, 0, 0}), g = dirFromYawPitch(1.1f, 0); CHECK(distance(f, g) < 1e-4f); }
