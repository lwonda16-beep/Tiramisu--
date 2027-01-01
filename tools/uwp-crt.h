#pragma once
// The xwin UCRT hides these declarations in the app partition, but
// MSVC's <cstdlib> exports both names unconditionally. Use the static
// CRT declarations only. The host does not launch a command shell.
#include <stdlib.h>
#ifdef __cplusplus
extern "C" {
#endif
char* __cdecl getenv(const char*);
int __cdecl system(const char*);
#ifdef __cplusplus
}
#endif
