#pragma once

#include <windows.h>
#include <dwmapi.h>

namespace plumora {

// HuxerUI schedules the first paint when the HWND is shown. Let that and
// activation proceed normally, but keep the unpainted surface out of DWM.
class FirstFrame {
 public:
  void Prepare(HWND window) noexcept {
    if (!SetTimer(window, TimerId(), 2000, nullptr)) return;
    const BOOL cloak = TRUE;
    pending_ = SUCCEEDED(DwmSetWindowAttribute(window, DWMWA_CLOAK, &cloak, sizeof(cloak)));
    if (!pending_) KillTimer(window, TimerId());
  }

  void Reveal(HWND window) noexcept {
    if (!pending_) return;
    const BOOL cloak = FALSE;
    // Leave the timer armed on a transient failure so the next tick retries.
    if (SUCCEEDED(DwmSetWindowAttribute(window, DWMWA_CLOAK, &cloak, sizeof(cloak)))) {
      pending_ = false;
      KillTimer(window, TimerId());
    }
  }

  bool OnTimer(HWND window, WPARAM id) noexcept {
    if (id != TimerId()) return false;
    Reveal(window);
    return true;
  }

 private:
  UINT_PTR TimerId() const noexcept { return reinterpret_cast<UINT_PTR>(this); }
  bool pending_ = false;
};

} // namespace plumora
