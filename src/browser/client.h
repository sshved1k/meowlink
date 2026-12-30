#pragma once

#include <memory>

#include "browser/tabs.h"
#include "include/cef_client.h"

namespace meowlink {
CefRefPtr<CefClient> CreateBrowserClient(std::weak_ptr<TabManager> tabs, TabId id);
}
