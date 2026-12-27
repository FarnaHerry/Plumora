#include "updater_internal.h"

namespace huxerui::desktopupdater::detail {

// Plumora only accepts the Windows installer, never a self-extracting update.
UpdateResult<void> ExtractArchiveSafely(const File&, const File&, std::uint64_t) {
  return Fail<void>(UpdateErrorCode::Unsupported, "Plumora requires a Windows Setup executable");
}

} // namespace huxerui::desktopupdater::detail
