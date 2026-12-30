#include <windows.h>
#include <shlobj.h>
#include <string>

#include "include/cef_app.h"
#include "include/cef_sandbox_win.h"
#include "ui/browser_window.h"

namespace {
class App final : public CefApp, public CefBrowserProcessHandler {
 public:
  CefRefPtr<CefBrowserProcessHandler> GetBrowserProcessHandler() override { return this; }
  void OnContextInitialized() override {
    meowlink::CreateBrowserWindow();
  }
 private:
  IMPLEMENT_REFCOUNTING(App);
};
}  // namespace

// Entry point called by the official CEF Windows sandbox bootstrap.
CEF_BOOTSTRAP_EXPORT int RunWinMain(HINSTANCE instance, LPTSTR, int,
                                    void* sandbox_info, cef_version_info_t*) {
  if (!sandbox_info) return 1;
  CefMainArgs args(instance);
  const int child_exit = CefExecuteProcess(args, nullptr, sandbox_info);
  if (child_exit >= 0) return child_exit;
  CefSettings settings;
  settings.no_sandbox = false;
  PWSTR local_app_data = nullptr;
  if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local_app_data))) {
    return 1;
  }
  const std::wstring data_path = std::wstring(local_app_data) + L"\\Meowlink\\User Data";
  CoTaskMemFree(local_app_data);
  CefString(&settings.root_cache_path) = data_path;
  // All tabs use the global request context and its persistent default profile.
  CefString(&settings.cache_path) = data_path;
  settings.persist_session_cookies = true;
  if (!CefInitialize(args, settings, new App, sandbox_info)) return CefGetExitCode();
  CefRunMessageLoop();
  CefShutdown();
  return 0;
}
