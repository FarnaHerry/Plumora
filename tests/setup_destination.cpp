#include "destination.h"

int main() {
  namespace fs = std::filesystem;
  using namespace plumora::setup;

  if (ParseInstallPath("") || ParseInstallPath("relative") || ParseInstallPath("C:relative")) return 1;
  if (ParseInstallPath("C:/应用/../编辑器") != fs::path(LR"(C:\编辑器)")) return 2;
  if (BrowsedDestination(L"C:\\") != fs::path(L"C:\\Plumora")) return 3;
  if (BrowsedDestination(LR"(\\server\share\)") != fs::path(LR"(\\server\share\Plumora)")) return 4;
  if (BrowsedDestination(LR"(C:\Apps\PLUMORA\)") != fs::path(LR"(C:\Apps\PLUMORA)")) return 5;

  const auto parent = fs::current_path() / (L"安装目录-" + std::to_wstring(GetCurrentProcessId()));
  const auto empty = parent / L"空文件夹";
  if (!fs::create_directory(parent) || !fs::create_directory(empty)) return 6;
  const auto selected = BrowsedDestination(empty);
  const auto suggested = BrowsedDestination(parent);
  fs::remove(empty);
  fs::remove(parent);
  if (selected != empty) return 7;
  if (suggested != parent / "Plumora") return 8;
  if (ParseInstallPath(InstallPathText(parent)) != parent) return 9;
}
