#pragma once
#include <memory>
#include <string>
#include <vector>

namespace wm {

/// One "App": a named setup of a wheel-mounting job. It only refers to other things by text
/// (so this module needs no other module); an empty text means "not set".
struct AppItem {
  std::string name;                   ///< unique (case-insensitive)
  std::string zeroMeasurementModelId; ///< id of the 3D wheel Model used as ZeroMeasurement (reference)
  std::string sensorName;             ///< sensor used by this App
  std::string interfaceName;          ///< communication interface (robot / PLC) used by this App
  int id = 0;                         ///< App ID: whole number >= 1, unique, never reused (0 = not assigned yet)
};

/// What an App can refer to.
enum class AppRef { ZeroMeasurement, Sensor, Interface };

class ApplicationManager {
 public:
  struct AddResult {
    std::shared_ptr<AppItem> app;  ///< null on failure
    std::string error;
    bool ok() const { return app != nullptr; }
  };
  static constexpr std::size_t kMaxNameLength = 40;
  static constexpr int kMaxId = 65535;  ///< an ID has 2 bytes in the PLC telegram

  std::string validateName(const std::string& name, const AppItem* ignore = nullptr) const;
  std::string suggestName() const;  ///< "App_1", "App_2", ... (first free)

  AddResult add(const std::string& name);
  AddResult restore(const AppItem& saved);  ///< configuration load (same name rules; an App ID below 1 or already used is replaced by a new one)
  std::string rename(const std::shared_ptr<AppItem>& app, const std::string& newName);
  bool remove(const std::string& name);

  void setZeroMeasurement(const std::shared_ptr<AppItem>& a, const std::string& modelId) { if (a) a->zeroMeasurementModelId = modelId; }
  void setSensor(const std::shared_ptr<AppItem>& a, const std::string& sensorName) { if (a) a->sensorName = sensorName; }
  void setInterface(const std::shared_ptr<AppItem>& a, const std::string& interfaceName) { if (a) a->interfaceName = interfaceName; }

  /// Apps that refer to `value` (sensor / interface names compare case-insensitively, model ids exactly).
  std::vector<std::shared_ptr<AppItem>> usersOf(AppRef kind, const std::string& value) const;
  /// The thing was deleted: Apps forget it. Returns how many Apps changed.
  int clearReference(AppRef kind, const std::string& value);
  /// The thing was renamed: Apps follow it. Returns how many Apps changed.
  int renameReference(AppRef kind, const std::string& oldValue, const std::string& newValue);

  std::shared_ptr<AppItem> find(const std::string& name) const;
  std::shared_ptr<AppItem> findById(int appId) const;

  /// Empty string if `text` is an acceptable App ID for `app` (a whole number >= 1 that no other App has; at most kMaxId),
  /// otherwise a user-readable reason. `app` may keep its own ID.
  std::string validateId(const std::string& text, const AppItem* app = nullptr) const;
  /// Gives `app` the ID typed in `text`. Returns an empty string on success, otherwise the reason it was refused.
  /// The ID counter moves up when needed, so automatic IDs never collide with a chosen one.
  std::string changeId(const std::shared_ptr<AppItem>& app, const std::string& text);

  /// App IDs are 1, 2, 3, ... and never reused, even after the App was deleted.
  /// `idCounter` is the last one handed out (saved with the configuration).
  int idCounter() const { return idCounter_; }
  void setIdCounter(int value) { if (value > idCounter_ && value <= kMaxId) idCounter_ = value; }  ///< keeps the larger value
  std::vector<std::shared_ptr<AppItem>> apps() const { return apps_; }

 private:
  static std::string& field(AppItem& a, AppRef kind);
  static bool same(AppRef kind, const std::string& a, const std::string& b);

  std::vector<std::shared_ptr<AppItem>> apps_;
  int nextId() const;  ///< ID for a new entry: counter + 1 (once 65535 is reached: the smallest free number)
  int idCounter_ = 0;
};

}  // namespace wm
