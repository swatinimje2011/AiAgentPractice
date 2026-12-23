#include "Application/ApplicationManager.h"

#include <algorithm>
#include <cctype>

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

/// Reads an ID typed by the user: whole number, 1 ... 65535 (2 bytes in the PLC telegram). Returns the reason if it is not one.
std::string parseId(const std::string& text, int& out) {
  const std::string t = trim(text);
  if (t.empty()) return "Please enter an ID.";
  for (char c : t)
    if (c < '0' || c > '9') return "The ID must be a whole number of 1 or more (no zero, no negative number).";
  const int v = t.size() > 6 ? 999999 : std::stoi(t);
  if (v > ApplicationManager::kMaxId) return "The ID is too large (maximum 65535).";
  if (v < 1) return "The ID must be 1 or more (zero is not allowed).";
  out = static_cast<int>(v);
  return {};
}
}  // namespace

std::string& ApplicationManager::field(AppItem& a, AppRef kind) {
  switch (kind) {
    case AppRef::ZeroMeasurement: return a.zeroMeasurementModelId;
    case AppRef::Sensor: return a.sensorName;
    default: return a.interfaceName;
  }
}

bool ApplicationManager::same(AppRef kind, const std::string& a, const std::string& b) {
  if (a.empty() || b.empty()) return false;
  return kind == AppRef::ZeroMeasurement ? a == b : lower(trim(a)) == lower(trim(b));
}

std::string ApplicationManager::validateName(const std::string& name, const AppItem* ignore) const {
  const std::string n = trim(name);
  if (n.empty()) return "Please enter a name.";
  if (n.size() > kMaxNameLength) return "Name is too long (max 40 characters).";
  if (auto other = find(n); other && other.get() != ignore) return "An App named '" + n + "' already exists.";
  return {};
}

std::string ApplicationManager::suggestName() const {
  for (int i = 1;; ++i) {
    const std::string c = "App_" + std::to_string(i);
    if (!find(c)) return c;
  }
}

ApplicationManager::AddResult ApplicationManager::add(const std::string& name) {
  AppItem a;
  a.name = name;
  return restore(a);
}

ApplicationManager::AddResult ApplicationManager::restore(const AppItem& saved) {
  if (std::string err = validateName(saved.name); !err.empty()) return {nullptr, err};
  auto a = std::make_shared<AppItem>(saved);
  a->name = trim(saved.name);
  if (a->id < 1 || a->id > kMaxId || findById(a->id)) a->id = nextId();
  idCounter_ = std::max(idCounter_, a->id);
  apps_.push_back(a);
  return {a, {}};
}

std::string ApplicationManager::rename(const std::shared_ptr<AppItem>& app, const std::string& newName) {
  if (!app) return "No App selected.";
  if (std::string err = validateName(newName, app.get()); !err.empty()) return err;
  app->name = trim(newName);
  return {};
}

bool ApplicationManager::remove(const std::string& name) {
  const auto a = find(name);
  if (!a) return false;
  apps_.erase(std::remove(apps_.begin(), apps_.end(), a), apps_.end());
  return true;
}

std::shared_ptr<AppItem> ApplicationManager::find(const std::string& name) const {
  const std::string key = lower(trim(name));
  for (const auto& a : apps_) if (lower(a->name) == key) return a;
  return nullptr;
}

int ApplicationManager::nextId() const {
  if (idCounter_ < kMaxId) return idCounter_ + 1;
  for (int id = 1; id <= kMaxId; ++id)   // the range is used up: take the smallest free number
    if (!findById(id)) return id;
  return 0;
}

std::string ApplicationManager::validateId(const std::string& text, const AppItem* app) const {
  int id = 0;
  if (std::string err = parseId(text, id); !err.empty()) return err;
  if (auto other = findById(id); other && other.get() != app)
    return "App ID " + std::to_string(id) + " is already used by '" + other->name + "'.";
  return {};
}

std::string ApplicationManager::changeId(const std::shared_ptr<AppItem>& app, const std::string& text) {
  if (!app) return "No App selected.";
  if (std::string err = validateId(text, app.get()); !err.empty()) return err;
  int id = 0;
  parseId(text, id);
  app->id = id;
  idCounter_ = std::max(idCounter_, id);
  return {};
}

std::shared_ptr<AppItem> ApplicationManager::findById(int appId) const {
  if (appId < 1) return nullptr;
  for (const auto& a : apps_) if (a->id == appId) return a;
  return nullptr;
}

std::vector<std::shared_ptr<AppItem>> ApplicationManager::usersOf(AppRef kind, const std::string& value) const {
  std::vector<std::shared_ptr<AppItem>> out;
  for (const auto& a : apps_) if (same(kind, field(*a, kind), value)) out.push_back(a);
  return out;
}

int ApplicationManager::clearReference(AppRef kind, const std::string& value) {
  int n = 0;
  for (const auto& a : apps_) if (same(kind, field(*a, kind), value)) { field(*a, kind).clear(); ++n; }
  return n;
}

int ApplicationManager::renameReference(AppRef kind, const std::string& oldValue, const std::string& newValue) {
  int n = 0;
  for (const auto& a : apps_) if (same(kind, field(*a, kind), oldValue)) { field(*a, kind) = newValue; ++n; }
  return n;
}

}  // namespace wm
