#include "srf_scheduler_web_plugins.hpp"

#include <exception>
#include <memory>
#include <string>
#include <vector>

#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/net/net_protocol.hpp"
#include "srf_engine/qos.hpp"
#include "srf_engine/util/json.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/web/web_rpc.hpp"

namespace srf_scheduler::viz {

SchedulerWebPlugin::SchedulerWebPlugin() : VizWebPlugin({"scheduler", "srf-scheduler.common.schedule", "/srf_scheduler.js"}) {}

void SchedulerWebPlugin::configure(srf_viz::web::VizWebHost& host) {
  host.add_www(SRF_SCHEDULER_VIZ_WEB_WWW);
  host.add_lang(SRF_SCHEDULER_LANG);
  host.add_topic({"scheduler/status", srf_engine::net::Kind::String, srf_engine::QOS_LATCHED});  // 작업 · 돌고 있는 회차 · 기록
  srf_engine::Context& context = host.context();
  const auto call = [&context](const std::string& method, const srf_engine::Json& params) {
    try {
      const auto response = context.services().call<srf_engine::msgs::String, srf_engine::msgs::String>(
          "scheduler/" + method, srf_engine::msgs::String{params.is_object() ? params.dump() : "{}"});
      auto result = srf_engine::Json::parse(response.data).value_or(srf_engine::Json(response.data));
      if (result.is_object() && result["error"].is_string()) result["error"] = srf_viz::i18n::received(result["error"].as_string());
      return result;
    } catch (const std::exception& error) {
      srf_engine::Json result = srf_engine::Json::object();
      result["ok"] = false;
      result["error"] = srf_viz::i18n::text("srf-scheduler.common.no_scheduler_node", error.what());
      return result;
    }
  };
  // 스케줄 (scheduler 노드): {"method":"add|update|remove|list|history|run","params":{...}} → 그 서비스의 JSON
  host.rpc().add_service("scheduler/call", [call](const srf_engine::Json& params) { return call(params["method"].as_string(), params["params"]); });
  host.rpc().add_stop_service("scheduler/cancel", [call](const srf_engine::Json& params) { return call("cancel", params); });
}

void register_web_plugins(srf_viz::web::VizWebPluginRegistry& registry, const std::vector<std::string>& ids) {
  for (const auto& id : ids) {
    if (id == "scheduler") registry.add(id, [] { return std::make_unique<SchedulerWebPlugin>(); });
  }
}

}  // namespace srf_scheduler::viz
