#pragma once

#include "include/cef_client.h"

namespace meowlink {
CefRefPtr<CefClient> CreateBrowserClient();
}
