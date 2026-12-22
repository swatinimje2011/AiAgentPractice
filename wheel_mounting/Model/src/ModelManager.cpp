#include "Model/ModelManager.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <system_error>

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
std::string now() {
  const std::time_t t = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
  char buf[32];
  std::strftime(buf, sizeof buf, "%Y-%m-%d %H:%M:%S", std::localtime(&t));
  return buf;
}
// Minimal binary PCD (v0.7, fields x y z as float32): readable by PCL, CloudCompare, ...
// Written here so this module needs no PCL io / VTK.
bool writePcd(const std::string& path, const ModelCloud& c) {
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  if (!f) return false;
  f << "# .PCD v0.7 - Point Cloud Data file format\nVERSION 0.7\nFIELDS x y z\nSIZE 4 4 4\nTYPE F F F\nCOUNT 1 1 1\n"
    << "WIDTH " << c.size() << "\nHEIGHT 1\nVIEWPOINT 0 0 0 1 0 0 0\nPOINTS " << c.size() << "\nDATA binary\n";
  for (const auto& p : c) {
    const float xyz[3] = {p.x, p.y, p.z};
    f.write(reinterpret_cast<const char*>(xyz), sizeof xyz);
  }
  f.flush();
  return static_cast<bool>(f);
}

bool readPcd(const std::string& path, ModelCloud& out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  std::string line;
  std::size_t points = 0;
  bool layoutOk = false, binary = false;
  while (std::getline(f, line)) {
    if (line.rfind("FIELDS", 0) == 0) layoutOk = line == "FIELDS x y z";
    else if (line.rfind("POINTS", 0) == 0) { try { points = std::stoul(line.substr(7)); } catch (...) { return false; } }
    else if (line.rfind("DATA", 0) == 0) { binary = line == "DATA binary"; break; }
  }
  if (!layoutOk || !binary || points == 0 || points > 100000000) return false;
  out.clear();
  out.resize(points);
  for (auto& p : out) {
    float xyz[3];
    if (!f.read(reinterpret_cast<char*>(xyz), sizeof xyz)) return false;   // truncated file
    p.x = xyz[0]; p.y = xyz[1]; p.z = xyz[2];
  }
  out.width = static_cast<uint32_t>(points);
  out.height = 1;
  out.is_dense = true;
  return true;
}

int idNumber(const std::string& id) {
  const auto dash = id.rfind('-');
  if (dash == std::string::npos) return 0;
  try { return std::stoi(id.substr(dash + 1)); } catch (...) { return 0; }
}
}  // namespace

std::string ModelManager::validateName(const std::string& name, const WheelModel* ignore) const {
  const std::string n = trim(name);
  if (n.empty()) return "Please enter a name.";
  if (n.size() > kMaxNameLength) return "Name is too long (max 40 characters).";
  if (auto other = find(n); other && other.get() != ignore) return "A model named '" + n + "' already exists.";
  return {};
}

std::string ModelManager::suggestName() const {
  for (int i = 1;; ++i) {
    const std::string c = "Wheel_" + std::to_string(i);
    if (!find(c)) return c;
  }
}

ModelManager::AddResult ModelManager::add(const std::string& name, const WheelData& wheel) {
  if (std::string err = validateName(name); !err.empty()) return {nullptr, err};
  if (std::string err = validate(wheel); !err.empty()) return {nullptr, err};
  WheelModel m;
  char buf[32];
  std::snprintf(buf, sizeof buf, "MDL-%04d", idCounter_ + 1);
  m.id = buf;
  m.name = trim(name);
  m.wheel = wheel;
  return restore(m);
}

ModelManager::AddResult ModelManager::restore(const WheelModel& saved) {
  if (std::string err = validateName(saved.name); !err.empty()) return {nullptr, err};
  if (saved.id.empty() || findById(saved.id)) return {nullptr, "Model id '" + saved.id + "' is missing or used twice."};
  if (std::string err = validate(saved.wheel); !err.empty()) return {nullptr, err};
  auto m = std::make_shared<WheelModel>(saved);
  m->name = trim(saved.name);
  idCounter_ = std::max(idCounter_, idNumber(m->id));
  models_.push_back(m);
  return {m, {}};
}

std::string ModelManager::rename(const std::shared_ptr<WheelModel>& m, const std::string& newName) {
  if (!m) return "No model selected.";
  if (std::string err = validateName(newName, m.get()); !err.empty()) return err;
  m->name = trim(newName);
  return {};
}

std::string ModelManager::setWheelData(const std::shared_ptr<WheelModel>& m, const WheelData& d) {
  if (!m) return "No model selected.";
  if (m->hasCapture()) return "The model is already captured: discard the capture before changing the wheel data.";
  if (std::string err = validate(d); !err.empty()) return err;
  m->wheel = d;
  return {};
}

void ModelManager::setSensor(const std::shared_ptr<WheelModel>& m, const std::string& sensorName,
                             const std::string& sensorSerial) {
  if (!m) return;
  m->sensorName = sensorName;
  m->sensorSerial = sensorSerial;
}

std::string ModelManager::storeCapture(const std::shared_ptr<WheelModel>& m, const ModelCloudPtr& cloud,
                                       const std::string& sensorName, const std::string& sensorSerial) {
  if (!m) return "No model selected.";
  if (!cloud || cloud->empty()) return "The capture contains no points.";
  if (!dir_.empty()) {
    std::error_code ec;
    std::filesystem::create_directories(dir_, ec);
    const auto tmp = cloudPath(*m).string() + ".tmp";
    if (ec || !writePcd(tmp, *cloud)) {
      std::filesystem::remove(tmp, ec);
      return "Could not write " + cloudPath(*m).string();
    }
    std::filesystem::rename(tmp, cloudPath(*m), ec);   // atomic: a crash never leaves a half-written model
    if (ec) return "Could not write " + cloudPath(*m).string() + ": " + ec.message();
  }
  clouds_[m->id] = cloud;
  m->sensorName = sensorName;
  m->sensorSerial = sensorSerial;
  m->capturedAt = now();
  m->pointCount = cloud->size();
  return {};
}

void ModelManager::discardCapture(const std::shared_ptr<WheelModel>& m) {
  if (!m) return;
  clouds_.erase(m->id);
  if (!dir_.empty()) { std::error_code ec; std::filesystem::remove(cloudPath(*m), ec); }
  m->capturedAt.clear();
  m->pointCount = 0;
}

ModelCloudPtr ModelManager::cloud(const std::shared_ptr<WheelModel>& m) {
  if (!m || !m->hasCapture()) return nullptr;
  if (auto it = clouds_.find(m->id); it != clouds_.end()) return it->second;
  if (dir_.empty()) return nullptr;
  auto c = std::make_shared<ModelCloud>();
  if (!readPcd(cloudPath(*m).string(), *c)) return nullptr;
  clouds_[m->id] = c;
  return c;
}

bool ModelManager::remove(const std::string& name) {
  const auto m = find(name);
  if (!m) return false;
  discardCapture(m);
  models_.erase(std::remove(models_.begin(), models_.end(), m), models_.end());
  return true;
}

std::shared_ptr<WheelModel> ModelManager::find(const std::string& name) const {
  const std::string key = lower(trim(name));
  for (const auto& m : models_) if (lower(m->name) == key) return m;
  return nullptr;
}

std::shared_ptr<WheelModel> ModelManager::findById(const std::string& id) const {
  for (const auto& m : models_) if (m->id == id) return m;
  return nullptr;
}

}  // namespace wm
