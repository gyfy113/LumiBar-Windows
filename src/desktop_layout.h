#pragma once
#include <windows.h>
#include "dashboard.h"

namespace desktop {
constexpr UINT_PTR Timer=0x4c42;
int command(const wchar_t* args);
void trigger(HWND window);
void tick(HWND window);
std::vector<dashboard::Setting> settings(HWND owner,int index,const dashboard::Setting* expected);
}
