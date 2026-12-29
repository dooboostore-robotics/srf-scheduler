// The web viewer with the schedule panel and a scheduler node in one program, for test_web.mjs. The robot's work is played: a goal with "long" in it goes on until it is cancelled
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <utility>

#include "srf_engine/action/action_server.hpp"
#include "srf_engine/app.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/node.hpp"
#include "srf_scheduler/nodes/scheduler_node.hpp"
#include "srf_scheduler_web_plugins.hpp"
#include "srf_viz/web/viz_web.hpp"
#include "srf_viz/web/viz_web_cli.hpp"

int main(int argc, char** argv) {
  using srf_engine::msgs::String;
  srf_viz::web::VizWebOptions options;
  bool help = false;
  std::string error;
  if (!srf_viz::web::parse_viz_web_options(argc, argv, options, help, error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
  srf_viz::web::VizWebPluginRegistry registry;
  srf_scheduler::viz::register_web_plugins(registry, {"scheduler"});

  srf_engine::App app(nullptr);
  srf_engine::ActionServer<String, String, String> task(app.context(), "coordinator/task", [](auto& handle) {
    const std::string goal = handle.goal().data;
    handle.publish_feedback(String{"doing " + goal});
    while (goal.find("long") != std::string::npos && !handle.is_cancel_requested()) std::this_thread::sleep_for(std::chrono::milliseconds(20));
    return String{"did " + goal};
  });
  srf_scheduler::SchedulerNode scheduler(app.context());
  srf_viz::web::VizWeb web(std::move(options), std::move(registry), app.context());
  if (!web.initialize(error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
  return web.run();
}
