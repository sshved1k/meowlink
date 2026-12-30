#include "browser/tabs.h"

#include <algorithm>
#include <utility>

#include "browser/client.h"
#include "include/base/cef_callback.h"
#include "include/wrapper/cef_closure_task.h"
#include "include/wrapper/cef_helpers.h"

namespace meowlink {
namespace {
class BrowserViewDelegate final : public CefBrowserViewDelegate {
 public:
  BrowserViewDelegate(std::weak_ptr<TabManager> tabs, TabId id)
      : tabs_(std::move(tabs)), id_(id) {}

  cef_runtime_style_t GetBrowserRuntimeStyle() override {
    return CEF_RUNTIME_STYLE_ALLOY;
  }
  void OnBrowserCreated(CefRefPtr<CefBrowserView>, CefRefPtr<CefBrowser>) override {
    if (auto tabs = tabs_.lock()) tabs->OnBrowserReady(id_);
  }
  CefRefPtr<CefBrowserViewDelegate> GetDelegateForPopupBrowserView(
      CefRefPtr<CefBrowserView>, const CefBrowserSettings&, CefRefPtr<CefClient> client,
      bool) override {
    if (auto tabs = tabs_.lock()) {
      return new BrowserViewDelegate(tabs_, tabs->PopupTabId(client));
    }
    return nullptr;
  }
  bool OnPopupBrowserViewCreated(CefRefPtr<CefBrowserView>,
                                 CefRefPtr<CefBrowserView> popup, bool) override {
    if (auto tabs = tabs_.lock(); tabs && tabs->AdoptPopup(popup)) return true;
    if (auto browser = popup->GetBrowser()) browser->GetHost()->CloseBrowser(true);
    return true;
  }

 private:
  std::weak_ptr<TabManager> tabs_;
  const TabId id_;
  IMPLEMENT_REFCOUNTING(BrowserViewDelegate);
};
}  // namespace

TabManager::TabManager(CefRefPtr<CefPanel> content, std::function<void()> changed)
    : content_(content), changed_(std::move(changed)) {
  CefBoxLayoutSettings settings;
  layout_ = content_->SetToBoxLayout(settings);
}

void TabManager::CreateTab(const CefString& url, bool foreground) {
  CEF_REQUIRE_UI_THREAD();
  const TabId id = next_id_++;
  CefBrowserSettings settings;
  auto view = CefBrowserView::CreateBrowserView(CreateBrowserClient(weak_from_this(), id),
      url, settings, nullptr, nullptr, new BrowserViewDelegate(weak_from_this(), id));
  if (!view) return;
  AddTab(id, view, url, foreground);
}

void TabManager::AddTab(TabId id, CefRefPtr<CefBrowserView> view, const CefString& url, bool foreground) {
  view->SetVisible(false);
  tabs_.push_back(Tab{id, view, url, "New tab"});
  content_->AddChildView(view);
  layout_->SetFlexForView(view, 1);
  if (foreground || !active()) {
    Activate(id);
  } else {
    Notify();
  }
}

void TabManager::OpenLink(TabId source, const CefString& url, bool foreground) {
  CefPostTask(TID_UI, base::BindOnce([](std::weak_ptr<TabManager> weak, TabId source,
                                       CefString url, bool foreground) {
    if (auto tabs = weak.lock()) {
      const auto* opener = tabs->Find(source);
      if (opener && !opener->closing) tabs->CreateTab(url, foreground);
    }
  }, weak_from_this(), source, url, foreground));
}

CefRefPtr<CefClient> TabManager::PreparePopup(TabId opener, int popup_id,
                                               const CefString& url, bool foreground) {
  const auto* source = Find(opener);
  if (!source || source->closing) return nullptr;
  const TabId id = next_id_++;
  auto client = CreateBrowserClient(weak_from_this(), id);
  popups_.push_back({opener, popup_id, id, url, client, foreground});
  return client;
}

TabId TabManager::PopupTabId(CefRefPtr<CefClient> client) const {
  const auto pending = std::find_if(popups_.begin(), popups_.end(), [&client](const PendingPopup& popup) {
    return popup.client.get() == client.get();
  });
  return pending == popups_.end() ? 0 : pending->id;
}

bool TabManager::AdoptPopup(CefRefPtr<CefBrowserView> view) {
  auto browser = view->GetBrowser();
  if (!browser) return false;
  const TabId id = PopupTabId(browser->GetHost()->GetClient());
  const auto pending = std::find_if(popups_.begin(), popups_.end(), [id](const PendingPopup& popup) {
    return popup.id == id;
  });
  if (pending == popups_.end()) return false;
  auto popup = *pending;
  popups_.erase(pending);
  auto frame = browser->GetMainFrame();
  auto url = frame ? frame->GetURL() : CefString();
  if (url.empty()) url = popup.url;
  AddTab(id, view, url, popup.foreground && !popup.close_requested);
  OnNavigationChange(id, browser->IsLoading(), browser->CanGoBack(), browser->CanGoForward());
  if (popup.close_requested) CloseTab(id);
  else if (popup.foreground) view->RequestFocus();
  return true;
}

void TabManager::AbortPopup(TabId opener, int popup_id) {
  std::erase_if(popups_, [opener, popup_id](const PendingPopup& popup) {
    return popup.opener == opener && popup.popup_id == popup_id;
  });
  Notify();
}

void TabManager::Activate(TabId id) {
  CEF_REQUIRE_UI_THREAD();
  auto* tab = Find(id);
  if (!tab || tab->closing || !tab->view || active_id_ == id) return;
  if (auto* previous = Find(active_id_); previous && previous->view) {
    previous->view->SetVisible(false);
  }
  active_id_ = id;
  tab->view->SetVisible(true);
  content_->Layout();
  Notify();
}

void TabManager::Cycle(bool backwards) {
  std::vector<TabId> available;
  for (const auto& tab : tabs_) {
    if (!tab.closing) available.push_back(tab.id);
  }
  if (available.size() < 2) return;
  const auto current = std::find(available.begin(), available.end(), active_id_);
  if (current == available.end()) return;
  const size_t index = static_cast<size_t>(current - available.begin());
  const size_t next = backwards ? (index + available.size() - 1) % available.size()
                                : (index + 1) % available.size();
  Activate(available[next]);
}

void TabManager::CloseTab(TabId id) {
  CEF_REQUIRE_UI_THREAD();
  auto* tab = Find(id);
  if (!tab || tab->closing || !tab->view) return;
  auto browser = tab->view->GetBrowser();
  if (browser) browser->GetHost()->CloseBrowser(false);
}

void TabManager::CloseAll() {
  for (auto& popup : popups_) popup.close_requested = true;
  std::vector<TabId> ids;
  for (const auto& tab : tabs_) ids.push_back(tab.id);
  for (TabId id : ids) CloseTab(id);
}

const Tab* TabManager::active() const {
  const auto it = std::find_if(tabs_.begin(), tabs_.end(), [this](const Tab& tab) {
    return tab.id == active_id_ && !tab.closing;
  });
  return it == tabs_.end() ? nullptr : &*it;
}

CefRefPtr<CefBrowser> TabManager::ActiveBrowser() const {
  const auto* tab = active();
  return tab && tab->view ? tab->view->GetBrowser() : nullptr;
}

Tab* TabManager::Find(TabId id) {
  const auto it = std::find_if(tabs_.begin(), tabs_.end(), [id](const Tab& tab) {
    return tab.id == id;
  });
  return it == tabs_.end() ? nullptr : &*it;
}

void TabManager::OnBrowserReady(TabId id) {
  if (Find(id)) Notify();
}

void TabManager::OnAddressChange(TabId id, const CefString& url) {
  auto* tab = Find(id);
  if (!tab || tab->closing || tab->url == url) return;
  tab->url = url;
  Notify();
}

void TabManager::OnTitleChange(TabId id, const CefString& title) {
  auto* tab = Find(id);
  if (!tab || tab->closing) return;
  const CefString label = title.empty() || title == "about:blank" ? CefString("New tab") : title;
  if (tab->title == label) return;
  tab->title = label;
  Notify();
}

void TabManager::OnNavigationChange(TabId id, bool loading, bool can_go_back, bool can_go_forward) {
  auto* tab = Find(id);
  if (!tab || tab->closing) return;
  if (tab->loading == loading && tab->can_go_back == can_go_back && tab->can_go_forward == can_go_forward) return;
  tab->loading = loading;
  tab->can_go_back = can_go_back;
  tab->can_go_forward = can_go_forward;
  Notify();
}

bool TabManager::OnCloseReady(TabId id) {
  auto* tab = Find(id);
  if (!tab) return false;
  if (tab->closing) return true;
  tab->closing = true;
  // Tear down the child view after DoClose returns, not the top-level window.
  CefPostTask(TID_UI, base::BindOnce([](std::weak_ptr<TabManager> weak, TabId id) {
    if (auto tabs = weak.lock()) tabs->RemoveReadyView(id);
  }, weak_from_this(), id));
  return true;
}

void TabManager::RemoveReadyView(TabId id) {
  auto* tab = Find(id);
  if (!tab || !tab->view) return;
  auto view = tab->view;
  tab->view = nullptr;
  if (active_id_ == id) {
    active_id_ = 0;
    view->SetVisible(false);
    SelectReplacement(static_cast<size_t>(tab - tabs_.data()));
  }
  // Releasing the removed view completes CEF's close sequence. OnBeforeClose
  // can run during removal, so no Tab references may be used afterwards.
  content_->RemoveChildView(view);
  view = nullptr;
  Notify();
}

void TabManager::OnBrowserClosed(TabId id) {
  std::erase_if(popups_, [id](const PendingPopup& popup) { return popup.opener == id || popup.id == id; });
  auto* tab = Find(id);
  if (!tab) {
    Notify();
    return;
  }
  const size_t index = static_cast<size_t>(tab - tabs_.data());
  const bool was_active = active_id_ == id;
  tabs_.erase(tabs_.begin() + index);
  if (was_active) {
    active_id_ = 0;
    SelectReplacement(index);
  }
  Notify();
}

void TabManager::SelectReplacement(size_t index) {
  for (size_t i = index; i < tabs_.size(); ++i) {
    if (!tabs_[i].closing) {
      Activate(tabs_[i].id);
      return;
    }
  }
  while (index > 0) {
    --index;
    if (!tabs_[index].closing) {
      Activate(tabs_[index].id);
      return;
    }
  }
}

void TabManager::Notify() {
  if (changed_) changed_();
}
}  // namespace meowlink
