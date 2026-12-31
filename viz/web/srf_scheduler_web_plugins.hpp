#pragma once

#include <string>
#include <vector>

#include "srf_viz/web/viz_web_plugins.hpp"

namespace srf_scheduler::viz {

// Web viewer panel "scheduler" (스케줄): /srf_scheduler.js, made from the .ts files here. configure() adds this repo's artifacts/viz/web, relays the
// scheduler/status topic and attaches the gateway RPC scheduler/call ({"method":"add|update|remove|list|history|run",
// "params":{...}} → the scheduler node's service scheduler/<method>) and scheduler/cancel, a stop.
class SchedulerWebPlugin final : public srf_viz::web::VizWebPlugin {
 public:
  SchedulerWebPlugin();
  void configure(srf_viz::web::VizWebHost& host) override;
};

// Adds the plugins named in ids ("scheduler") — like srf_viz::web::register_web_plugins.
void register_web_plugins(srf_viz::web::VizWebPluginRegistry& registry, const std::vector<std::string>& ids);

}  // namespace srf_scheduler::viz
