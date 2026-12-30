#include "ui/browser_window.h"

#include <algorithm>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "browser/navigation.h"
#include "browser/tabs.h"
#include "include/base/cef_callback.h"
#include "include/cef_app.h"
#include "include/views/cef_label_button.h"
#include "include/views/cef_scroll_view.h"
#include "include/views/cef_textfield.h"
#include "include/views/cef_window.h"
#include "include/wrapper/cef_closure_task.h"
#include "include/wrapper/cef_helpers.h"

namespace meowlink {
namespace {
constexpr char kStartUrl[] = "https://example.com/";
constexpr char kNewTabUrl[] = "about:blank";
constexpr int kTabButtonBase = 100;
constexpr int kTabWidth = 160;
constexpr int kCloseWidth = 28;
constexpr int kTabHeight = 32;
constexpr int kTabBarHeight = 52;
constexpr int kTabSpacing = 4;
// CEF keyboard events use Windows virtual-key values on every platform.
constexpr int kTabKey = 0x09;
constexpr int kEnterKey = 0x0D;
constexpr int kEscapeKey = 0x1B;
constexpr int kLeftKey = 0x25;
constexpr int kRightKey = 0x27;
constexpr int kF5Key = 0x74;

enum ControlId { kBack = 1, kForward, kReload, kAddress, kGo, kNewTab };
enum CommandId { kCommandNewTab = 1, kCommandCloseTab, kCommandNextTab, kCommandPreviousTab,
                 kCommandAddress, kCommandBack, kCommandForward, kCommandReload, kCommandF5, kCommandStop };

struct TabControls {
  TabId id;
  CefRefPtr<CefLabelButton> select;
  CefRefPtr<CefLabelButton> close;
};

class BrowserWindowDelegate final : public CefWindowDelegate,
                                    public CefButtonDelegate,
                                    public CefTextfieldDelegate {
 public:
  void OnWindowCreated(CefRefPtr<CefWindow> window) override {
    window_ = window;
    window->SetTitle("Meowlink");
    CefBoxLayoutSettings column;
    auto layout = window->SetToBoxLayout(column);

    BuildTabBar(window);
    BuildToolbar(window);
    auto content = CefPanel::CreatePanel(nullptr);
    window->AddChildView(content);
    layout->SetFlexForView(content, 1);
    tabs_ = std::make_shared<TabManager>(content, [this] { RefreshUi(); });

    window->SetAccelerator(kCommandNewTab, 'T', false, true, false, true);
    window->SetAccelerator(kCommandCloseTab, 'W', false, true, false, true);
    window->SetAccelerator(kCommandNextTab, kTabKey, false, true, false, true);
    window->SetAccelerator(kCommandPreviousTab, kTabKey, true, true, false, true);
    window->SetAccelerator(kCommandAddress, 'L', false, true, false, true);
    window->SetAccelerator(kCommandBack, kLeftKey, false, false, true, true);
    window->SetAccelerator(kCommandForward, kRightKey, false, false, true, true);
    window->SetAccelerator(kCommandReload, 'R', false, true, false, true);
    window->SetAccelerator(kCommandF5, kF5Key, false, false, false, true);
    window->SetAccelerator(kCommandStop, kEscapeKey, false, false, false, true);
    tabs_->CreateTab(kStartUrl);
    window->Show();
  }

  CefSize GetPreferredSize(CefRefPtr<CefView> view) override {
    if (view->AsScrollView()) return CefSize(1, kTabBarHeight);
    if (view->AsButton() && view->GetID() >= kTabButtonBase) {
      return CefSize((view->GetID() - kTabButtonBase) % 2 == 0 ? kTabWidth : kCloseWidth, kTabHeight);
    }
    auto panel = view->AsPanel();
    if (panel && panel->AsWindow()) return CefSize(1120, 760);
    return CefSize();
  }

  cef_runtime_style_t GetWindowRuntimeStyle() override {
    return CEF_RUNTIME_STYLE_ALLOY;
  }

  bool CanClose(CefRefPtr<CefWindow>) override {
    if (!tabs_ || tabs_->empty()) return true;
    tabs_->CloseAll();
    return false;
  }

  void OnWindowDestroyed(CefRefPtr<CefWindow>) override {
    tabs_.reset();
    tab_controls_.clear();
    tab_strip_ = nullptr;
    tab_scroll_ = nullptr;
    address_ = nullptr;
    back_ = nullptr;
    forward_ = nullptr;
    reload_ = nullptr;
    go_ = nullptr;
    window_ = nullptr;
    CefQuitMessageLoop();
  }

  void OnButtonPressed(CefRefPtr<CefButton> button) override {
    const int id = button->GetID();
    if (id == kNewTab) {
      NewTab();
      return;
    }
    if (id >= kTabButtonBase) {
      const TabId tab_id = (id - kTabButtonBase) / 2;
      if ((id - kTabButtonBase) % 2 == 0) {
        tabs_->Activate(tab_id);
        FocusActivePage();
      } else {
        tabs_->CloseTab(tab_id);
      }
      return;
    }
    auto browser = tabs_->ActiveBrowser();
    if (!browser) return;
    switch (id) {
      case kBack: browser->GoBack(); break;
      case kForward: browser->GoForward(); break;
      case kReload:
        if (tabs_->active()->loading) browser->StopLoad();
        else browser->Reload();
        break;
      case kGo: Navigate(); break;
    }
  }

  bool OnKeyEvent(CefRefPtr<CefTextfield>, const CefKeyEvent& event) override {
    if (event.type != KEYEVENT_RAWKEYDOWN || event.windows_key_code != kEnterKey) return false;
    Navigate();
    return true;
  }

  bool OnAccelerator(CefRefPtr<CefWindow>, int command_id) override {
    switch (command_id) {
      case kCommandNewTab:
        NewTab();
        return true;
      case kCommandCloseTab:
        if (const auto* tab = tabs_->active()) tabs_->CloseTab(tab->id);
        return true;
      case kCommandNextTab:
      case kCommandPreviousTab:
        tabs_->Cycle(command_id == kCommandPreviousTab);
        FocusActivePage();
        return true;
      case kCommandAddress:
        address_->RequestFocus();
        address_->SelectAll(false);
        return true;
      case kCommandBack:
      case kCommandForward:
      case kCommandReload:
      case kCommandF5:
      case kCommandStop:
        if (auto browser = tabs_->ActiveBrowser()) {
          if (command_id == kCommandBack) browser->GoBack();
          else if (command_id == kCommandForward) browser->GoForward();
          else if (command_id == kCommandStop) {
            if (!tabs_->active()->loading) return false;
            browser->StopLoad();
          } else browser->Reload();
          return true;
        }
        return false;
    }
    return false;
  }

 private:
  CefRefPtr<CefLabelButton> AddButton(CefRefPtr<CefPanel> panel,
                                      int id, const CefString& text) {
    auto button = CefLabelButton::CreateLabelButton(this, text);
    button->SetID(id);
    panel->AddChildView(button);
    return button;
  }

  void BuildTabBar(CefRefPtr<CefWindow> window) {
    auto bar = CefPanel::CreatePanel(nullptr);
    CefBoxLayoutSettings row;
    row.horizontal = true;
    row.between_child_spacing = kTabSpacing;
    auto layout = bar->SetToBoxLayout(row);

    tab_scroll_ = CefScrollView::CreateScrollView(static_cast<CefWindowDelegate*>(this));
    tab_strip_ = CefPanel::CreatePanel(nullptr);
    CefBoxLayoutSettings tabs_row;
    tabs_row.horizontal = true;
    tabs_row.between_child_spacing = kTabSpacing;
    tab_strip_->SetToBoxLayout(tabs_row);
    tab_strip_->SetSize(CefSize(1, kTabHeight));
    tab_scroll_->SetContentView(tab_strip_);
    bar->AddChildView(tab_scroll_);
    layout->SetFlexForView(tab_scroll_, 1);
    auto add = AddButton(bar, kNewTab, "+");
    add->SetAccessibleName("New tab");
    add->SetTooltipText("New tab (Ctrl+T)");
    window->AddChildView(bar);
  }

  void BuildToolbar(CefRefPtr<CefWindow> window) {
    auto toolbar = CefPanel::CreatePanel(nullptr);
    CefBoxLayoutSettings row;
    row.horizontal = true;
    row.inside_border_horizontal_spacing = 8;
    row.inside_border_vertical_spacing = 6;
    row.between_child_spacing = 6;
    auto layout = toolbar->SetToBoxLayout(row);
    back_ = AddButton(toolbar, kBack, "Back");
    back_->SetEnabled(false);
    forward_ = AddButton(toolbar, kForward, "Forward");
    forward_->SetEnabled(false);
    reload_ = AddButton(toolbar, kReload, "Reload");
    address_ = CefTextfield::CreateTextfield(this);
    address_->SetID(kAddress);
    address_->SetAccessibleName("Address");
    address_->SetPlaceholderText("Search or enter URL");
    toolbar->AddChildView(address_);
    layout->SetFlexForView(address_, 1);
    go_ = AddButton(toolbar, kGo, "Go");
    window->AddChildView(toolbar);
  }

  void RefreshUi() {
    RefreshTabBar();
    const auto* active = tabs_->active();
    auto browser = tabs_->ActiveBrowser();
    back_->SetEnabled(active && browser && active->can_go_back);
    forward_->SetEnabled(active && browser && active->can_go_forward);
    reload_->SetEnabled(browser != nullptr);
    const CefString reload_label = active && active->loading ? CefString("Stop") : CefString("Reload");
    if (reload_->GetText() != reload_label) {
      reload_->SetText(reload_label);
      reload_->SetAccessibleName(reload_label);
    }
    go_->SetEnabled(browser != nullptr);
    address_->SetEnabled(browser != nullptr);

    const TabId id = active ? active->id : 0;
    const CefString url = active ? active->url : CefString();
    const bool loading = active && active->loading;
    if (id != displayed_tab_ || url != displayed_url_ ||
        (displayed_loading_ && !loading && !address_->HasFocus())) {
      // CEF's generated SetText binding rejects empty strings.
      if (url.empty() || url == kNewTabUrl) {
        address_->SelectAll(false);
        address_->ExecuteCommand(CEF_TFC_DELETE);
      } else {
        address_->SetText(url);
      }
      address_->ClearEditHistory();
      displayed_tab_ = id;
      displayed_url_ = url;
    }
    displayed_loading_ = loading;
    window_->SetTitle(active ? active->title.ToString() + " - Meowlink" : "Meowlink");

    if (tabs_->empty() && !close_posted_) {
      close_posted_ = true;
      // All OnBeforeClose callbacks completed; close the empty window next.
      CefPostTask(TID_UI, base::BindOnce([](CefRefPtr<CefWindow> window) {
        if (!window->IsClosed()) window->Close();
      }, window_));
    }
  }

  void RefreshTabBar() {
    const auto& tabs = tabs_->tabs();
    const auto* active = tabs_->active();
    bool layout_changed = false;
    for (auto it = tab_controls_.begin(); it != tab_controls_.end();) {
      if (std::none_of(tabs.begin(), tabs.end(), [id = it->id](const Tab& tab) { return tab.id == id; })) {
        tab_strip_->RemoveChildView(it->select);
        tab_strip_->RemoveChildView(it->close);
        it = tab_controls_.erase(it);
        layout_changed = true;
      } else {
        ++it;
      }
    }
    for (const auto& tab : tabs) {
      auto controls = std::find_if(tab_controls_.begin(), tab_controls_.end(),
          [id = tab.id](const TabControls& entry) { return entry.id == id; });
      if (controls == tab_controls_.end()) {
        const int select_id = kTabButtonBase + 2 * tab.id;
        auto select = AddButton(tab_strip_, select_id, tab.title);
        auto close = AddButton(tab_strip_, select_id + 1, "x");
        select->SetMaximumSize(CefSize(kTabWidth, kTabHeight));
        close->SetMaximumSize(CefSize(kCloseWidth, kTabHeight));
        tab_controls_.push_back({tab.id, select, close});
        controls = std::prev(tab_controls_.end());
        layout_changed = true;
      }
      const bool selected = active && active->id == tab.id;
      const std::string title = tab.title.ToString();
      const CefString label = selected ? CefString("[" + title + "]") : tab.title;
      if (controls->select->GetText() != label) controls->select->SetText(label);
      controls->select->SetAccessibleName((selected ? "Active tab: " : "Tab: ") + title);
      controls->select->SetTooltipText(tab.title);
      controls->close->SetAccessibleName("Close tab: " + title);
      controls->close->SetTooltipText("Close tab: " + title);
      controls->select->SetEnabled(!tab.closing);
      controls->close->SetEnabled(!tab.closing);
    }
    if (layout_changed) {
      const int count = static_cast<int>(tabs.size());
      const int width = count * (kTabWidth + kCloseWidth + 2 * kTabSpacing);
      tab_strip_->SetSize(CefSize(std::max(1, width), kTabHeight));
      tab_strip_->Layout();
      tab_scroll_->InvalidateLayout();
      window_->Layout();
    }
    if (active && active->id != displayed_tab_ && tab_scroll_->HasHorizontalScrollbar()) {
      const auto controls = std::find_if(tab_controls_.begin(), tab_controls_.end(),
          [id = active->id](const TabControls& entry) { return entry.id == id; });
      if (controls != tab_controls_.end()) {
        const auto bounds = controls->select->GetBounds();
        const auto close_bounds = controls->close->GetBounds();
        const auto visible = tab_scroll_->GetVisibleContentRect();
        if (bounds.x < visible.x) {
          // Focusing a child of a native Views ScrollView reveals it.
          controls->select->RequestFocus();
        } else if (close_bounds.x + close_bounds.width > visible.x + visible.width) {
          controls->close->RequestFocus();
          controls->select->RequestFocus();
        }
      }
    }
  }

  void NewTab() {
    if (close_posted_) return;
    tabs_->CreateTab(kNewTabUrl);
    address_->RequestFocus();
  }

  void FocusActivePage() {
    const auto* tab = tabs_->active();
    if (tab && tab->view) tab->view->RequestFocus();
  }

  void Navigate() {
    auto browser = tabs_->ActiveBrowser();
    if (!browser) return;
    const auto url = ResolveAddress(address_->GetText());
    if (url.empty()) return;
    browser->GetMainFrame()->LoadURL(url);
    FocusActivePage();
  }

  CefRefPtr<CefWindow> window_;
  CefRefPtr<CefPanel> tab_strip_;
  CefRefPtr<CefScrollView> tab_scroll_;
  CefRefPtr<CefTextfield> address_;
  CefRefPtr<CefLabelButton> back_, forward_, reload_, go_;
  std::shared_ptr<TabManager> tabs_;
  std::vector<TabControls> tab_controls_;
  TabId displayed_tab_ = 0;
  CefString displayed_url_;
  bool displayed_loading_ = false;
  bool close_posted_ = false;
  IMPLEMENT_REFCOUNTING(BrowserWindowDelegate);
};
}  // namespace

void CreateBrowserWindow() {
  CEF_REQUIRE_UI_THREAD();
  CefWindow::CreateTopLevelWindow(new BrowserWindowDelegate);
}
}  // namespace meowlink
