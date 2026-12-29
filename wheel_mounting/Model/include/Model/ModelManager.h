#pragma once
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <pcl/point_cloud.h>
#include <pcl/point_types.h>

#include "Model/WheelData.h"

namespace wm {

using ModelCloud = pcl::PointCloud<pcl::PointXYZ>;      // same type as the Sensor module's Cloud
using ModelCloudPtr = ModelCloud::Ptr;

/// A saved wheel model: its Wheel Data plus (once captured) a 3D point cloud and where it came from.
struct WheelModel {
  std::string id;    ///< "MDL-0001"; never reused; names the cloud file
  std::string name;  ///< unique (case-insensitive)
  WheelData wheel;
  std::string sensorName, sensorSerial;  ///< sensor chosen for this model / that captured it
  std::string capturedAt;                ///< "YYYY-MM-DD HH:MM:SS", empty until captured
  std::size_t pointCount = 0;
  bool hasCapture() const { return pointCount > 0; }
};

/// Holds the wheel models. Clouds are stored as binary PCD files <storageDir>/<id>.pcd
/// (when a storage directory is set) and loaded on first use.
class ModelManager {
 public:
  struct AddResult {
    std::shared_ptr<WheelModel> model;  ///< null on failure
    std::string error;
    bool ok() const { return model != nullptr; }
  };
  static constexpr std::size_t kMaxNameLength = 40;

  /// Folder for the cloud files (created on first save). Empty = keep clouds in memory only.
  void setStorageDir(std::filesystem::path dir) { dir_ = std::move(dir); }

  std::string validateName(const std::string& name, const WheelModel* ignore = nullptr) const;
  std::string suggestName() const;  ///< "Wheel_1", "Wheel_2", ... (first free)

  AddResult add(const std::string& name, const WheelData& wheel);
  /// Re-creates a saved model (configuration load). The cloud is read lazily from the storage dir.
  AddResult restore(const WheelModel& saved);

  std::string rename(const std::shared_ptr<WheelModel>& m, const std::string& newName);
  /// Refused (error text) when invalid or when the model already has a capture (discard it first).
  std::string setWheelData(const std::shared_ptr<WheelModel>& m, const WheelData& d);
  void setSensor(const std::shared_ptr<WheelModel>& m, const std::string& sensorName, const std::string& sensorSerial);

  /// Saves the captured cloud (PCD) and marks the model as captured. Returns "" or an error text.
  std::string storeCapture(const std::shared_ptr<WheelModel>& m, const ModelCloudPtr& cloud,
                           const std::string& sensorName, const std::string& sensorSerial);
  /// Deletes the cloud file; the model keeps its name and Wheel Data.
  void discardCapture(const std::shared_ptr<WheelModel>& m);
  /// The saved cloud, or null when not captured / unreadable.
  ModelCloudPtr cloud(const std::shared_ptr<WheelModel>& m);

  bool remove(const std::string& name);  ///< also deletes its cloud file
  std::shared_ptr<WheelModel> find(const std::string& name) const;
  std::shared_ptr<WheelModel> findById(const std::string& id) const;
  std::vector<std::shared_ptr<WheelModel>> models() const { return models_; }

  /// Last id number handed out: saved so ids are never reused after a delete.
  int idCounter() const { return idCounter_; }
  void setIdCounter(int v) { if (v > idCounter_) idCounter_ = v; }

 private:
  std::filesystem::path cloudPath(const WheelModel& m) const { return dir_ / (m.id + ".pcd"); }

  std::vector<std::shared_ptr<WheelModel>> models_;
  std::map<std::string, ModelCloudPtr> clouds_;  // by id
  std::filesystem::path dir_;
  int idCounter_ = 0;
};

}  // namespace wm
