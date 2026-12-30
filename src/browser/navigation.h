#pragma once

#include "include/cef_parser.h"

namespace meowlink {
// Resolves user input to a navigable URL or returns an empty string on invalid input.
CefString ResolveAddress(const CefString& input);
bool IsWebUrl(const CefString& url);
}  // namespace meowlink
