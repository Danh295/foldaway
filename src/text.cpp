#include "text.hpp"

#include <CoreFoundation/CoreFoundation.h>

#include <algorithm>
#include <cctype>

namespace foldaway {

std::string lowercase(std::string text) {
  std::transform(text.begin(), text.end(), text.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return text;
}

std::string fold_name(const std::string& text) {
  CFStringRef original =
      CFStringCreateWithBytes(nullptr, reinterpret_cast<const UInt8*>(text.data()),
                              static_cast<CFIndex>(text.size()), kCFStringEncodingUTF8, false);
  if (!original) return lowercase(text);
  CFMutableStringRef folded = CFStringCreateMutableCopy(nullptr, 0, original);
  CFRelease(original);
  if (!folded) return lowercase(text);
  CFStringNormalize(folded, kCFStringNormalizationFormD);
  CFStringFold(folded, kCFCompareCaseInsensitive, nullptr);
  const CFIndex length = CFStringGetLength(folded);
  CFIndex bytes = 0;
  CFStringGetBytes(folded, CFRangeMake(0, length), kCFStringEncodingUTF8, 0, false, nullptr, 0, &bytes);
  std::string out(static_cast<std::size_t>(bytes), '\0');
  CFStringGetBytes(folded, CFRangeMake(0, length), kCFStringEncodingUTF8, 0, false,
                   reinterpret_cast<UInt8*>(out.data()), bytes, nullptr);
  CFRelease(folded);
  return out;
}

std::pair<std::string, std::string> name_order_key(const std::string& name) { return {fold_name(name), name}; }

}  // namespace foldaway
