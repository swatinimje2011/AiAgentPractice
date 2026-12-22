#include "Communication/CommInterfaceManager.h"

#include <algorithm>
#include <cctype>

#include "Communication/CommInterfaceFactory.h"

namespace wm {

namespace {
std::string trim(const std::string& s) {
  const auto b = s.find_first_not_of(" \t\r\n");
  if (b == std::string::npos) return {};
  return s.substr(b, s.find_last_not_of(" \t\r\n") - b + 1);
}
std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
  return s;
}
}  // namespace

std::string CommInterfaceManager::validateName(const std::string& name, const ICommInterface* ignore) const {
  const std::string n = trim(name);
  if (n.empty()) return "Please enter a name.";
  if (n.size() > kMaxNameLength) return "Name is too long (max 40 characters).";
  if (auto other = find(n); other && other.get() != ignore)
    return "An interface named '" + n + "' already exists.";
  return {};
}

std::string CommInterfaceManager::suggestName(const std::string& typeId) const {
  std::string prefix = "Interface";
  for (const auto& e : CommInterfaceFactory::instance().available())
    if (e.id == typeId) prefix = e.namePrefix;
  for (int i = 1;; ++i) {
    std::string candidate = prefix + "_" + std::to_string(i);
    if (!find(candidate)) return candidate;
  }
}

std::shared_ptr<ICommInterface> CommInterfaceManager::find(const std::string& name) const {
  const std::string key = lower(trim(name));
  for (const auto& i : items_)
    if (lower(i->name()) == key) return i;
  return nullptr;
}

CommInterfaceManager::AddResult CommInterfaceManager::add(const std::string& typeId, const std::string& name) {
  if (std::string err = validateName(name); !err.empty()) return {nullptr, err};
  std::unique_ptr<ICommInterface> i = CommInterfaceFactory::instance().create(typeId);
  if (!i) return {nullptr, "Unknown interface type '" + typeId + "'."};
  i->setName(trim(name));
  i->setPort(i->defaultPort());
  std::shared_ptr<ICommInterface> shared = std::move(i);
  items_.push_back(shared);
  return {shared, {}};
}

std::string CommInterfaceManager::rename(const std::shared_ptr<ICommInterface>& item, const std::string& newName) {
  if (!item) return "No interface selected.";
  if (std::string err = validateName(newName, item.get()); !err.empty()) return err;
  item->setName(trim(newName));
  return {};
}

bool CommInterfaceManager::remove(const std::string& name) {
  const auto target = find(name);
  if (!target) return false;
  target->disconnect();
  items_.erase(std::remove(items_.begin(), items_.end(), target), items_.end());
  return true;
}

}  // namespace wm
