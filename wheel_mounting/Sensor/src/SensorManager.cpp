#include "Sensor/SensorManager.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <set>

#include "Sensor/SensorFactory.h"

namespace wm {

namespace {
std::string trim(const std::string& s) {
  const auto b = s.find_first_not_of(" \t\r\n");
  if (b == std::string::npos) return {};
  const auto e = s.find_last_not_of(" \t\r\n");
  return s.substr(b, e - b + 1);
}
std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
  return s;
}

/// Reads an ID typed by the user: whole number, 1 ... 999999. Returns the reason if it is not one.
std::string parseId(const std::string& text, int& out) {
  const std::string t = trim(text);
  if (t.empty()) return "Please enter an ID.";
  for (char c : t)
    if (c < '0' || c > '9') return "The ID must be a whole number of 1 or more (no zero, no negative number).";
  if (t.size() > 6) return "The ID is too large (maximum 999999).";
  const int v = std::stoi(t);
  if (v < 1) return "The ID must be 1 or more (zero is not allowed).";
  out = static_cast<int>(v);
  return {};
}
}  // namespace

std::string SensorManager::validateName(const std::string& name, const ISensor* ignore) const {
  const std::string n = trim(name);
  if (n.empty()) return "Please enter a name.";
  if (n.size() > kMaxNameLength) return "Name is too long (max 40 characters).";
  if (auto other = find(n); other && other.get() != ignore)
    return "A sensor named '" + n + "' already exists.";
  return {};
}

bool SensorManager::remove(const std::string& name) {
  const auto target = find(name);
  if (!target) return false;
  target->disconnect();
  sensors_.erase(std::remove(sensors_.begin(), sensors_.end(), target), sensors_.end());
  return true;
}

std::string SensorManager::rename(const std::shared_ptr<ISensor>& sensor, const std::string& newName) {
  if (!sensor) return "No sensor selected.";
  if (std::string err = validateName(newName, sensor.get()); !err.empty()) return err;
  sensor->setName(trim(newName));
  return {};
}

std::vector<std::shared_ptr<ISensor>> SensorManager::connectedSensors() const {
  std::vector<std::shared_ptr<ISensor>> out;
  for (const auto& s : sensors_)
    if (s->isConnected()) out.push_back(s);
  return out;
}

std::shared_ptr<ISensor> SensorManager::find(const std::string& name) const {
  const std::string key = lower(trim(name));
  for (const auto& s : sensors_)
    if (lower(s->name()) == key) return s;
  return nullptr;
}

std::string SensorManager::suggestName(const std::string& typeId) const {
  std::string prefix = "Sensor";
  for (const auto& e : SensorFactory::instance().available())
    if (e.id == typeId) prefix = e.namePrefix;
  for (int i = 1;; ++i) {
    std::string candidate = prefix + "_" + std::to_string(i);
    if (!find(candidate)) return candidate;
  }
}

SensorManager::AddResult SensorManager::add(const std::string& typeId, const std::string& name) {
  return restore(typeId, name, "");
}

std::string SensorManager::validateId(const std::string& text, const ISensor* sensor) const {
  int id = 0;
  if (std::string err = parseId(text, id); !err.empty()) return err;
  if (auto other = findById(id); other && other.get() != sensor)
    return "Sensor ID " + std::to_string(id) + " is already used by '" + other->name() + "'.";
  return {};
}

std::string SensorManager::changeId(const std::shared_ptr<ISensor>& sensor, const std::string& text) {
  if (!sensor) return "No sensor selected.";
  if (std::string err = validateId(text, sensor.get()); !err.empty()) return err;
  int id = 0;
  parseId(text, id);
  sensor->setSensorId(id);
  idCounter_ = std::max(idCounter_, id);
  return {};
}

std::shared_ptr<ISensor> SensorManager::findById(int sensorId) const {
  if (sensorId < 1) return nullptr;
  for (const auto& s : sensors_)
    if (s->sensorId() == sensorId) return s;
  return nullptr;
}

SensorManager::AddResult SensorManager::restore(const std::string& typeId, const std::string& name,
                                                const std::string& serial, int sensorId) {
  if (std::string err = validateName(name); !err.empty()) return {nullptr, err};
  std::unique_ptr<ISensor> s = SensorFactory::instance().create(typeId);
  if (!s) return {nullptr, "Unknown sensor type '" + typeId + "'."};

  const std::string prefix = s->serialPrefix();
  std::string finalSerial = serial;
  if (finalSerial.empty()) {  // new sensor: next free number
    char buf[32];
    std::snprintf(buf, sizeof buf, "%s-%06d", prefix.c_str(), serialCounters_[prefix] + 1);
    finalSerial = buf;
  }
  // Keep the counter at or above every serial in use (parse the number after the last '-').
  if (const auto dash = finalSerial.rfind('-'); dash != std::string::npos) {
    try {
      serialCounters_[prefix] = std::max(serialCounters_[prefix], std::stoi(finalSerial.substr(dash + 1)));
    } catch (...) {}
  }
  s->setName(trim(name));
  s->setSerialNumber(finalSerial);
  // Sensor ID: keep a valid, unused stored one; otherwise hand out the next number.
  if (sensorId < 1 || findById(sensorId)) sensorId = idCounter_ + 1;
  idCounter_ = std::max(idCounter_, sensorId);
  s->setSensorId(sensorId);

  std::shared_ptr<ISensor> shared = std::move(s);
  sensors_.push_back(shared);
  return {shared, {}};
}

void SensorManager::setSerialCounters(const std::map<std::string, int>& counters) {
  std::set<std::string> known;  // serial prefixes of the sensor types that exist
  for (const auto& e : SensorFactory::instance().available()) known.insert(e.serialPrefix);
  for (const auto& [prefix, value] : counters)
    if (known.count(prefix)) serialCounters_[prefix] = std::max(serialCounters_[prefix], value);
}

}  // namespace wm
