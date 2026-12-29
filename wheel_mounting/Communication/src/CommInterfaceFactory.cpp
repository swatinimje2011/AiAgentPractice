#include "Communication/CommInterfaceFactory.h"

#include "Communication/AbbInterface.h"
#include "Communication/KukaInterface.h"
#include "Communication/Plc64Interface.h"

namespace wm {

namespace {
template <class T>
CommInterfaceFactory::Entry entryOf() {
  T t;
  return {t.id(), t.displayName(), t.description(), t.namePrefix()};
}
}  // namespace

CommInterfaceFactory::CommInterfaceFactory() {
  // Register new interface types here.
  regs_.push_back({entryOf<KukaInterface>(), [] { return std::make_unique<KukaInterface>(); }});
  regs_.push_back({entryOf<AbbInterface>(), [] { return std::make_unique<AbbInterface>(); }});
  regs_.push_back({entryOf<Plc64Interface>(), [] { return std::make_unique<Plc64Interface>(); }});
}

CommInterfaceFactory& CommInterfaceFactory::instance() {
  static CommInterfaceFactory f;
  return f;
}

std::vector<CommInterfaceFactory::Entry> CommInterfaceFactory::available() const {
  std::vector<Entry> out;
  for (const auto& r : regs_) out.push_back(r.entry);
  return out;
}

std::unique_ptr<ICommInterface> CommInterfaceFactory::create(const std::string& id) const {
  for (const auto& r : regs_)
    if (r.entry.id == id) return r.make();
  return nullptr;
}

}  // namespace wm
