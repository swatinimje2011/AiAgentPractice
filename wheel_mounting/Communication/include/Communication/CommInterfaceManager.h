#pragma once
#include <memory>
#include <string>
#include <vector>

#include "Communication/ICommInterface.h"

namespace wm {

/// Holds the interfaces the user has added. Names are unique (case-insensitive) and non-empty.
class CommInterfaceManager {
 public:
  struct AddResult {
    std::shared_ptr<ICommInterface> item;  ///< null on failure
    std::string error;
    bool ok() const { return item != nullptr; }
  };

  static constexpr std::size_t kMaxNameLength = 40;

  /// Empty string if acceptable, otherwise a user-readable reason.
  /// `ignore`: an existing interface whose own name may be kept (used when renaming it).
  std::string validateName(const std::string& name, const ICommInterface* ignore = nullptr) const;
  /// Next free default name for a type: "KUKA_1", "KUKA_2", ... (skips taken names).
  std::string suggestName(const std::string& typeId) const;

  AddResult add(const std::string& typeId, const std::string& name);
  /// Renames `item`. Returns an empty string on success, otherwise the reason it was refused.
  std::string rename(const std::shared_ptr<ICommInterface>& item, const std::string& newName);
  bool remove(const std::string& name);

  std::vector<std::shared_ptr<ICommInterface>> interfaces() const { return items_; }
  std::shared_ptr<ICommInterface> find(const std::string& name) const;

 private:
  std::vector<std::shared_ptr<ICommInterface>> items_;
};

}  // namespace wm
