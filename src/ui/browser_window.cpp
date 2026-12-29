#include "ui/browser_window.h"

#include <windows.h>
#include <string>

#include "browser/client.h"
#include "include/cef_parser.h"
#include "include/views/cef_box_layout.h"
#include "include/views/cef_browser_view.h"
#include "include/views/cef_label_button.h"
#include "include/views/cef_textfield.h"
#include "include/views/cef_window.h"
#include "include/wrapper/cef_helpers.h"

namespace meowlink {
namespace {
constexpr char kStartUrl[] = "https://example.com/";

class BrowserViewDelegate final : public CefBrowserViewDelegate {
 public:
  cef_runtime_style_t GetBrowserRuntimeStyle() override {
    return CEF_RUNTIME_STYLE_ALLOY;
  }
 private:
  IMPLEMENT_REFCOUNTING(BrowserViewDelegate);
};

class BrowserWindowDelegate final : public CefWindowDelegate,
                                    public CefButtonDelegate,
                                    public CefTextfieldDelegate {
 public:
  explicit BrowserWindowDelegate(CefRefPtr<CefBrowserView> view)
      : browser_view_(view) {}

  void OnWindowCreated(CefRefPtr<CefWindow> window) override {
    window->SetTitle("Meowlink");
    CefBoxLayoutSettings column;
    auto layout = window->SetToBoxLayout(column);

    auto toolbar = CefPanel::CreatePanel(nullptr);
    CefBoxLayoutSettings row;
    row.horizontal = true;
    row.inside_border_horizontal_spacing = 8;
    row.inside_border_vertical_spacing = 6;
    row.between_child_spacing = 6;
    auto toolbar_layout = toolbar->SetToBoxLayout(row);
    AddButton(toolbar, kBack, "Back")->SetEnabled(false);
    AddButton(toolbar, kForward, "Forward")->SetEnabled(false);
    AddButton(toolbar, kReload, "Reload");
    auto address = CefTextfield::CreateTextfield(this);
    address->SetID(kAddress);
    address->SetText(kStartUrl);
    address->SetPlaceholderText("Enter URL");
    toolbar->AddChildView(address);
    toolbar_layout->SetFlexForView(address, 1);
    AddButton(toolbar, kGo, "Go");

    window->AddChildView(toolbar);
    window->AddChildView(browser_view_);
    layout->SetFlexForView(browser_view_, 1);
    window->Show();
  }

  CefSize GetPreferredSize(CefRefPtr<CefView> view) override {
    auto panel = view->AsPanel();
    if (panel && panel->AsWindow()) {
      return CefSize(1120, 760);
    }
    return CefSize();
  }
  cef_runtime_style_t GetWindowRuntimeStyle() override {
    return CEF_RUNTIME_STYLE_ALLOY;
  }
  bool CanClose(CefRefPtr<CefWindow>) override {
    auto browser = browser_view_->GetBrowser();
    return !browser || browser->GetHost()->TryCloseBrowser();
  }
  void OnWindowDestroyed(CefRefPtr<CefWindow>) override {
    browser_view_ = nullptr;
  }

  void OnButtonPressed(CefRefPtr<CefButton> button) override {
    auto browser = browser_view_->GetBrowser();
    if (!browser) return;
    switch (button->GetID()) {
      case kBack: browser->GoBack(); break;
      case kForward: browser->GoForward(); break;
      case kReload: browser->Reload(); break;
      case kGo: Navigate(button->GetWindow()->GetViewForID(kAddress)->AsTextfield()); break;
    }
  }
  bool OnKeyEvent(CefRefPtr<CefTextfield> field,
                  const CefKeyEvent& event) override {
    if (event.type != KEYEVENT_RAWKEYDOWN || event.windows_key_code != VK_RETURN) {
      return false;
    }
    Navigate(field);
    return true;
  }

 private:
  CefRefPtr<CefLabelButton> AddButton(CefRefPtr<CefPanel> panel,
                                      int id, const char* text) {
    auto button = CefLabelButton::CreateLabelButton(this, text);
    button->SetID(id);
    panel->AddChildView(button);
    return button;
  }

  void Navigate(CefRefPtr<CefTextfield> field) {
    auto browser = browser_view_->GetBrowser();
    if (!browser) return;
    auto url = field->GetText().ToString();
    if (url.empty()) return;
    if (url == "chrome://sandbox" || url == "chrome://sandbox/") {
      browser->GetMainFrame()->LoadURL(url);
      return;
    }
    if (url.find("://") == std::string::npos) url = "https://" + url;
    CefURLParts parts;
    if (!CefParseURL(url, parts)) return;
    const auto scheme = CefString(&parts.scheme).ToString();
    if (scheme != "http" && scheme != "https") return;
    browser->GetMainFrame()->LoadURL(url);
    browser_view_->RequestFocus();
  }

  CefRefPtr<CefBrowserView> browser_view_;
  IMPLEMENT_REFCOUNTING(BrowserWindowDelegate);
};
}  // namespace

void CreateBrowserWindow() {
  CEF_REQUIRE_UI_THREAD();
  CefBrowserSettings settings;
  auto view = CefBrowserView::CreateBrowserView(CreateBrowserClient(), kStartUrl,
      settings, nullptr, nullptr, new BrowserViewDelegate);
  CefWindow::CreateTopLevelWindow(new BrowserWindowDelegate(view));
}
}  // namespace meowlink
