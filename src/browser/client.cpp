#include "browser/client.h"

#include <utility>

namespace meowlink {
namespace {
class BrowserClient final : public CefClient,
                            public CefLifeSpanHandler,
                            public CefDisplayHandler,
                            public CefLoadHandler {
 public:
  BrowserClient(std::weak_ptr<TabManager> tabs, TabId id)
      : tabs_(std::move(tabs)), id_(id) {}

  CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return this; }
  CefRefPtr<CefDisplayHandler> GetDisplayHandler() override { return this; }
  CefRefPtr<CefLoadHandler> GetLoadHandler() override { return this; }

  void OnAddressChange(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame> frame,
                       const CefString& url) override {
    if (frame->IsMain()) {
      if (auto tabs = tabs_.lock()) tabs->OnAddressChange(id_, url);
    }
  }

  void OnTitleChange(CefRefPtr<CefBrowser>, const CefString& title) override {
    if (auto tabs = tabs_.lock()) tabs->OnTitleChange(id_, title);
  }

  void OnLoadingStateChange(CefRefPtr<CefBrowser>, bool,
                            bool can_go_back, bool can_go_forward) override {
    if (auto tabs = tabs_.lock()) tabs->OnNavigationChange(id_, can_go_back, can_go_forward);
  }

  bool OnBeforePopup(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, int,
                     const CefString&, const CefString&, WindowOpenDisposition,
                     bool, const CefPopupFeatures&, CefWindowInfo&,
                     CefRefPtr<CefClient>&, CefBrowserSettings&,
                     CefRefPtr<CefDictionaryValue>&, bool*) override {
    return true;
  }

  bool DoClose(CefRefPtr<CefBrowser>) override {
    if (auto tabs = tabs_.lock()) {
      tabs->OnCloseReady(id_);
      return true;
    }
    return false;
  }

  void OnBeforeClose(CefRefPtr<CefBrowser>) override {
    if (auto tabs = tabs_.lock()) tabs->OnBrowserClosed(id_);
  }

 private:
  std::weak_ptr<TabManager> tabs_;
  const TabId id_;
  IMPLEMENT_REFCOUNTING(BrowserClient);
};
}  // namespace

CefRefPtr<CefClient> CreateBrowserClient(std::weak_ptr<TabManager> tabs, TabId id) {
  return new BrowserClient(std::move(tabs), id);
}
}  // namespace meowlink
