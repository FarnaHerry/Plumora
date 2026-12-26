#pragma once

namespace huxerui { class WindowHandle; struct Point; }

namespace plumora {
void SetWindowIcon(const huxerui::WindowHandle& window);
#ifdef _WIN32
bool DragPointer(const huxerui::WindowHandle& window, huxerui::Point& point);
#endif
}
