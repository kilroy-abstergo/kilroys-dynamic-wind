#pragma once
#ifdef _WIN32
#error Stand-ins only for non-Windows schedule checks
#endif
using HWND=void*;using HINSTANCE=void*;using HDC=void*;using HBITMAP=void*;using HGDIOBJ=void*;
using BYTE=unsigned char;using DWORD=unsigned;using LRESULT=long;using UINT=unsigned;
using WPARAM=uintptr_t;using LPARAM=intptr_t;using ULONG_PTR=uintptr_t;
using DPI_AWARENESS_CONTEXT=void*;
#define CALLBACK
namespace Gdiplus {
class Graphics;
struct GdiplusStartupInput{};
constexpr int Ok=0;
inline int GdiplusStartup(ULONG_PTR*,GdiplusStartupInput*,void*){return Ok;}
inline void GdiplusShutdown(ULONG_PTR){}
}
