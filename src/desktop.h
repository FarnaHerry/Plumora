#pragma once

namespace huxerui { class WindowHandle; struct Point; }

namespace plumora {
void SetWindowIcon(const huxerui::WindowHandle& window);
#if defined(_WIN32) || (defined(__APPLE__) && !defined(PLUMORA_MOBILE))
bool DragPointer(const huxerui::WindowHandle& window, huxerui::Point& point);
#endif
}
