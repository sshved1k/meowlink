#pragma once

#include <functional>
#include <memory>
#include <vector>

#include "include/views/cef_box_layout.h"
#include "include/views/cef_browser_view.h"
#include "include/views/cef_panel.h"

namespace meowlink {
using TabId = int;

struct Tab {
  TabId id;
  CefRefPtr<CefBrowserView> view;
  CefString url;
  CefString title;
  bool can_go_back = false;
  bool can_go_forward = false;
  bool closing = false;
};

// Owns the BrowserViews and tab state on the CEF UI thread.
class TabManager final : public std::enable_shared_from_this<TabManager> {
 public:
  TabManager(CefRefPtr<CefPanel> content, std::function<void()> changed);

  void CreateTab(const CefString& url);
  void Activate(TabId id);
  void Cycle(bool backwards);
  void CloseTab(TabId id);
  void CloseAll();

  const std::vector<Tab>& tabs() const { return tabs_; }
  const Tab* active() const;
  CefRefPtr<CefBrowser> ActiveBrowser() const;

  void OnBrowserReady(TabId id);
  void OnAddressChange(TabId id, const CefString& url);
  void OnTitleChange(TabId id, const CefString& title);
  void OnNavigationChange(TabId id, bool can_go_back, bool can_go_forward);
  void OnCloseReady(TabId id);
  void OnBrowserClosed(TabId id);

 private:
  Tab* Find(TabId id);
  void RemoveReadyView(TabId id);
  void SelectReplacement(size_t index);
  void Notify();

  CefRefPtr<CefPanel> content_;
  CefRefPtr<CefBoxLayout> layout_;
  std::function<void()> changed_;
  std::vector<Tab> tabs_;
  TabId active_id_ = 0;
  TabId next_id_ = 1;
};
}  // namespace meowlink
