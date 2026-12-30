#include "browser/navigation.h"

#include <algorithm>
#include <string>
#include <string_view>

namespace meowlink {
namespace {
constexpr std::string_view kWhitespace = " \t\r\n\f\v";
constexpr char kSearchUrl[] = "https://duckduckgo.com/?q=";

std::string LowerAscii(std::string text) {
  for (auto& ch : text) {
    if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
  }
  return text;
}

CefString CanonicalWebUrl(const CefString& url) {
  if (url.empty()) return {};
  CefURLParts parts;
  if (!CefParseURL(url, parts)) return {};
  const auto scheme = CefString(&parts.scheme).ToString();
  if ((scheme != "http" && scheme != "https") || CefString(&parts.host).empty()) return {};
  return CefString(&parts.spec).ToString();
}

bool IsLocalHost(const std::string& host) {
  return host == "localhost" || host == "localhost." || host == "[::1]" ||
         (host.starts_with("127.") && std::all_of(host.begin(), host.end(), [](char ch) {
           return (ch >= '0' && ch <= '9') || ch == '.';
         }));
}

bool IsSchemeName(std::string_view value) {
  if (value.empty() || !((value[0] >= 'a' && value[0] <= 'z') ||
                         (value[0] >= 'A' && value[0] <= 'Z'))) return false;
  return std::all_of(value.begin() + 1, value.end(), [](char ch) {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
           (ch >= '0' && ch <= '9') || ch == '+' || ch == '-' || ch == '.';
  });
}
}  // namespace

bool IsWebUrl(const CefString& url) {
  return !CanonicalWebUrl(url).empty();
}

CefString ResolveAddress(const CefString& input) {
  const auto raw = input.ToString();
  const auto first = raw.find_first_not_of(kWhitespace);
  if (first == std::string::npos) return {};
  const std::string text = raw.substr(first, raw.find_last_not_of(kWhitespace) - first + 1);
  const auto lower = LowerAscii(text);
  if (lower == "about:blank") return "about:blank";
  if (lower == "chrome://sandbox" || lower == "chrome://sandbox/") return "chrome://sandbox/";
  if (lower.starts_with("https://") || lower.starts_with("http://")) return CanonicalWebUrl(text);
  if (text.starts_with("//")) return CanonicalWebUrl("https:" + text);
  if (lower.starts_with("javascript:") || lower.starts_with("data:") || lower.starts_with("file:") ||
      lower.starts_with("chrome:") || lower.starts_with("about:") || lower.starts_with("view-source:")) return {};

  const auto authority = text.substr(0, text.find_first_of("/?#"));
  if (!authority.empty() && authority.find_first_of(kWhitespace) == std::string::npos &&
      authority.find('@') == std::string::npos) {
    CefURLParts parts;
    if (CefParseURL("https://" + text, parts)) {
      const auto host = CefString(&parts.host).ToString();
      const bool local = IsLocalHost(host);
      if (local || host.find('.') != std::string::npos || host.starts_with('[') ||
          !CefString(&parts.port).empty()) {
        return CanonicalWebUrl((local ? "http://" : "https://") + text);
      }
    }
  }

  // Do not execute or send unsupported explicit schemes to a search provider.
  const auto colon = text.find(':');
  if (colon != std::string::npos && IsSchemeName(std::string_view(text).substr(0, colon)) &&
      (text.find_first_of(kWhitespace) == std::string::npos || text.find("://") != std::string::npos)) {
    return {};
  }
  return std::string(kSearchUrl) + CefURIEncode(text, true).ToString();
}
}  // namespace meowlink
