#pragma once

#include <string>
#include <vector>

namespace huxerui { class WindowHandle; struct Point; }

namespace plumora {
#ifndef PLUMORA_MOBILE
bool ReduceMotion();
#endif
#if defined(__linux__) && !defined(__ANDROID__)
bool IsWayland();
#endif
void SetWindowIcon(const huxerui::WindowHandle& window);
std::vector<std::string> FontFamilies();
#if defined(_WIN32) || (defined(__APPLE__) && !defined(PLUMORA_MOBILE))
bool DragPointer(const huxerui::WindowHandle& window, huxerui::Point& point);
#endif
}
