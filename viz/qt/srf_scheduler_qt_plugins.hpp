#pragma once

#include <memory>
#include <string>
#include <vector>

#include "scheduler_plugin.hpp"
#include "srf_viz/qt/viz_plugin.hpp"

namespace srf_scheduler::viz {

// Adds the Qt viewer panels named in ids — like srf_viz::qt::register_qt_plugins:
//   "scheduler" — jobs, running runs and run history of the scheduler node (add · run now · cancel · enable/disable · remove)
inline void register_qt_plugins(srf_viz::qt::VizPluginRegistry& registry, const std::vector<std::string>& ids) {
  for (const auto& id : ids) {
    if (id == "scheduler") registry.add(id, [] { return std::make_unique<SchedulerPlugin>(); });
  }
}

}  // namespace srf_scheduler::viz
