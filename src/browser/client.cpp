#include "browser/client.h"

#include <utility>

#include "browser/navigation.h"

namespace meowlink {
namespace {
constexpr int kOpenLinkInTab = MENU_ID_USER_FIRST;

bool OpensNewTab(cef_window_open_disposition_t disposition) {
  return disposition == CEF_WOD_NEW_FOREGROUND_TAB || disposition == CEF_WOD_NEW_BACKGROUND_TAB ||
         disposition == CEF_WOD_NEW_WINDOW || disposition == CEF_WOD_NEW_POPUP;
}

class BrowserClient final : public CefClient,
                            public CefLifeSpanHandler,
                            public CefDisplayHandler,
                            public CefLoadHandler,
                            public CefRequestHandler,
                            public CefContextMenuHandler {
 public:
  BrowserClient(std::weak_ptr<TabManager> tabs, TabId id)
      : tabs_(std::move(tabs)), id_(id) {}

  CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return this; }
  CefRefPtr<CefDisplayHandler> GetDisplayHandler() override { return this; }
  CefRefPtr<CefLoadHandler> GetLoadHandler() override { return this; }
  CefRefPtr<CefRequestHandler> GetRequestHandler() override { return this; }
  CefRefPtr<CefContextMenuHandler> GetContextMenuHandler() override { return this; }

  void OnAddressChange(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame> frame,
                       const CefString& url) override {
    if (frame->IsMain()) {
      if (auto tabs = tabs_.lock()) tabs->OnAddressChange(id_, url);
    }
  }

  void OnTitleChange(CefRefPtr<CefBrowser>, const CefString& title) override {
    if (auto tabs = tabs_.lock()) tabs->OnTitleChange(id_, title);
  }

  void OnLoadingStateChange(CefRefPtr<CefBrowser>, bool loading,
                            bool can_go_back, bool can_go_forward) override {
    if (auto tabs = tabs_.lock()) tabs->OnNavigationChange(id_, loading, can_go_back, can_go_forward);
  }

  bool OnOpenURLFromTab(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, const CefString& url,
                        cef_window_open_disposition_t disposition, bool user_gesture) override {
    if (!OpensNewTab(disposition)) return false;
    if (user_gesture && IsWebUrl(url)) {
      if (auto tabs = tabs_.lock()) tabs->OpenLink(id_, url, disposition != CEF_WOD_NEW_BACKGROUND_TAB);
    }
    return true;
  }

  bool OnBeforePopup(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>, int popup_id,
                     const CefString& url, const CefString&, cef_window_open_disposition_t disposition,
                     bool user_gesture, const CefPopupFeatures&, CefWindowInfo&,
                     CefRefPtr<CefClient>& client, CefBrowserSettings&,
                     CefRefPtr<CefDictionaryValue>&, bool*) override {
    if (!user_gesture || !OpensNewTab(disposition)) return true;
    if (!url.empty() && url != "about:blank" && !IsWebUrl(url)) return true;
    if (auto tabs = tabs_.lock()) {
      auto popup_client = tabs->PreparePopup(id_, popup_id, url, disposition != CEF_WOD_NEW_BACKGROUND_TAB);
      if (popup_client) {
        client = popup_client;
        return false;
      }
    }
    return true;
  }

  void OnBeforePopupAborted(CefRefPtr<CefBrowser>, int popup_id) override {
    if (auto tabs = tabs_.lock()) tabs->AbortPopup(id_, popup_id);
  }

  void OnBeforeContextMenu(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>,
                           CefRefPtr<CefContextMenuParams> params, CefRefPtr<CefMenuModel> model) override {
    if (IsWebUrl(params->GetLinkUrl())) model->InsertItemAt(0, kOpenLinkInTab, "Open link in new tab");
  }

  bool OnContextMenuCommand(CefRefPtr<CefBrowser>, CefRefPtr<CefFrame>,
                            CefRefPtr<CefContextMenuParams> params, int command_id, EventFlags) override {
    if (command_id != kOpenLinkInTab) return false;
    const auto url = params->GetLinkUrl();
    if (IsWebUrl(url)) {
      if (auto tabs = tabs_.lock()) tabs->OpenLink(id_, url, false);
    }
    return true;
  }

  bool DoClose(CefRefPtr<CefBrowser>) override {
    if (auto tabs = tabs_.lock()) return tabs->OnCloseReady(id_);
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
