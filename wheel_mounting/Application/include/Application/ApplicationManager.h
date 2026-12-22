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

  std::string validateName(const std::string& name, const AppItem* ignore = nullptr) const;
  std::string suggestName() const;  ///< "App_1", "App_2", ... (first free)

  AddResult add(const std::string& name);
  AddResult restore(const AppItem& saved);  ///< configuration load (same name rules)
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
  std::vector<std::shared_ptr<AppItem>> apps() const { return apps_; }

 private:
  static std::string& field(AppItem& a, AppRef kind);
  static bool same(AppRef kind, const std::string& a, const std::string& b);

  std::vector<std::shared_ptr<AppItem>> apps_;
};

}  // namespace wm
