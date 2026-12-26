#include "test.h"
#include <cstring>
int gFails = 0;
int main(int argc, char** argv) { int n = 0; for (TestCase* t = TestCase::head(); t; t = t->next) { if (argc > 1 && !strstr(t->name, argv[1])) continue; int before = gFails; t->fn(); n++; printf("%s %s\n", gFails == before ? "ok  " : "FAIL", t->name); } printf("%d tests, %d failures\n", n, gFails); return gFails != 0; }
