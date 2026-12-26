// Minimal test harness: TEST(name) { CHECK(x); }
#pragma once
#include <cstdio>
struct TestCase { const char* name; void (*fn)(); TestCase* next; static TestCase*& head() { static TestCase* h = nullptr; return h; } TestCase(const char* n, void (*f)()) : name(n), fn(f), next(head()) { head() = this; } };
extern int gFails;
#define TEST(n) static void n(); static TestCase reg_##n(#n, n); static void n()
#define CHECK(c) do { if (!(c)) { printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); gFails++; } } while (0)
