#include "browser/client.h"

#include "include/cef_app.h"
#include "include/views/cef_browser_view.h"
#include "include/views/cef_textfield.h"
#include "include/views/cef_window.h"
#include "ui/browser_window.h"

namespace meowlink {
namespace {
CefRefPtr<CefWindow> BrowserWindow(CefRefPtr<CefBrowser> browser) {
  auto view = CefBrowserView::GetForBrowser(browser);
  return view ? view->GetWindow() : nullptr;
}

class BrowserClient final : public CefClient,
                            public CefLifeSpanHandler,
                            public CefDisplayHandler,
                            public CefLoadHandler {
 public:
  CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return this; }
  CefRefPtr<CefDisplayHandler> GetDisplayHandler() override { return this; }
  CefRefPtr<CefLoadHandler> GetLoadHandler() override { return this; }

  void OnAddressChange(CefRefPtr<CefBrowser> browser,
                       CefRefPtr<CefFrame> frame,
                       const CefString& url) override {
    if (!frame->IsMain()) return;
    auto window = BrowserWindow(browser);
    if (!window) return;
    auto field = window->GetViewForID(kAddress);
    if (field) field->AsTextfield()->SetText(url);
  }

  void OnTitleChange(CefRefPtr<CefBrowser> browser,
                     const CefString& title) override {
    auto window = BrowserWindow(browser);
    if (window) window->SetTitle(title.ToString() + " - Meowlink");
  }

  void OnLoadingStateChange(CefRefPtr<CefBrowser> browser, bool,
                            bool can_go_back, bool can_go_forward) override {
    auto window = BrowserWindow(browser);
    if (!window) return;
    auto back = window->GetViewForID(kBack);
    auto forward = window->GetViewForID(kForward);
    if (back) back->SetEnabled(can_go_back);
    if (forward) forward->SetEnabled(can_go_forward);
  }

  bool OnBeforePopup(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, int,
                     const CefString&, const CefString&, WindowOpenDisposition,
                     bool, const CefPopupFeatures&, CefWindowInfo&,
                     CefRefPtr<CefClient>&, CefBrowserSettings&,
                     CefRefPtr<CefDictionaryValue>&, bool*) override {
    return true;
  }

  void OnBeforeClose(CefRefPtr<CefBrowser>) override { CefQuitMessageLoop(); }

 private:
  IMPLEMENT_REFCOUNTING(BrowserClient);
};
}  // namespace

CefRefPtr<CefClient> CreateBrowserClient() {
  return new BrowserClient;
}
}  // namespace meowlink
