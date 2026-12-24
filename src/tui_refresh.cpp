#include "tui_refresh.hpp"

#include <exception>

namespace foldaway::tui {

RefreshResult refresh(const std::filesystem::path& home, const std::string& launchctl) {
  try {
    return {Reports{looking::status(home, launchctl), looking::log(home)}, ""};
  } catch (const std::exception& e) {
    return {std::nullopt, e.what()};
  }
}

}  // namespace foldaway::tui
