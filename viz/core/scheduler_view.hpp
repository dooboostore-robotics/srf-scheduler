#pragma once

// 스케줄 패널 (Qt · 터미널) 이 같이 쓰는 것: scheduler/status JSON 읽기 + scheduler/<method> 서비스 부르기. web 의 Schedule.ts 와 같은 일.
#include <cstdint>
#include <exception>
#include <optional>
#include <string>
#include <vector>

#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/util/json.hpp"

namespace srf_scheduler::viz {

struct JobView {
  std::string name, cron, action, goal, next_run, last_run, last_state;
  bool enabled = true, running = false;
};

struct RunView {
  std::int64_t id = 0, seconds = 0;
  std::string job, trigger, started, state, detail;  // detail = 돌고 있으면 feedback, 끝났으면 result (80자까지)
};

struct StatusView {
  std::string now;
  std::vector<JobView> jobs;
  std::vector<RunView> running, history;
};

inline std::string brief(const srf_engine::Json& value) {
  if (value.is_null()) return {};
  std::string text = value.is_string() ? srf_engine::i18n::received(value.as_string()) : value.dump();
  if (text.size() > 80) text = text.substr(0, 80) + "…";  // shortcut: 바이트 단위라 한글이 잘릴 수 있다, 줄 길이만 막는 용도
  return text;
}

inline std::optional<StatusView> parse_status(const std::string& text) {
  const auto json = srf_engine::Json::parse(text);
  if (!json || !json->is_object()) return std::nullopt;
  StatusView out;
  out.now = (*json)["now"].as_string();
  if ((*json)["jobs"].is_array()) {
    for (const auto& j : (*json)["jobs"].as_array()) {
      out.jobs.push_back({j["name"].as_string(), j["cron"].as_string(), j["action"].as_string(), j["goal"].as_string(),
                          j["next_run"].as_string(), j["last_run"].as_string(), j["last_state"].as_string(),
                          j["enabled"].as_bool(true), j["running"].as_bool()});
    }
  }
  const auto runs = [](const srf_engine::Json& list, const char* field) {
    std::vector<RunView> result;
    if (!list.is_array()) return result;
    for (const auto& r : list.as_array()) {
      result.push_back({r["run_id"].as_int(), r["seconds"].as_int(), r["job"].as_string(), r["trigger"].as_string(),
                        r["started"].as_string(), r["state"].as_string(), brief(r[field])});
    }
    return result;
  };
  out.running = runs((*json)["running"], "feedback");
  out.history = runs((*json)["history"], "result");
  return out;
}

inline std::string run_line(const RunView& run) {
  return "#" + std::to_string(run.id) + " " + run.started + " " + run.job + " [" + run.trigger + "] " + run.state + " " +
         std::to_string(run.seconds) + "s " + run.detail;
}

// scheduler/<method> 서비스 (add · update · remove · list · history · run · cancel). 돌려주는 글: 성공이면 "<method> ok", 아니면 오류.
inline std::string call(srf_engine::Context& context, const std::string& method, srf_engine::Json params, bool* ok = nullptr) {
  bool success = false;
  std::string message;
  try {
    const auto response = context.services().call<srf_engine::msgs::String, srf_engine::msgs::String>(
        "scheduler/" + method, srf_engine::msgs::String{params.dump()});
    const auto json = srf_engine::Json::parse(response.data).value_or(srf_engine::Json::object());
    success = json["ok"].as_bool();
    message = success ? method + " ok" : method + ": " + (json["error"].is_string() ? srf_engine::i18n::received(json["error"].as_string()) : srf_engine::i18n::tr("srf-scheduler.common.failed"));
  } catch (const std::exception& error) {
    message = srf_engine::i18n::text("srf-scheduler.common.no_scheduler_node", srf_engine::i18n::local_message(error).c_str());
  }
  if (ok != nullptr) *ok = success;
  return message;
}

// web 의 15 초 새로 고침과 같다: list + history 로 scheduler/status 와 같은 모양을 만든다 (토픽은 바뀔 때만 와서 다음 실행 · 경과 초가 멈춰 보인다).
// 막히니 작업 스레드에서 부른다. 노드가 없으면 던진다.
inline std::optional<StatusView> fetch_status(srf_engine::Context& context) {
  const auto ask = [&context](const std::string& method, const srf_engine::Json& params) {
    const auto response = context.services().call<srf_engine::msgs::String, srf_engine::msgs::String>(
        "scheduler/" + method, srf_engine::msgs::String{params.dump()});
    return srf_engine::Json::parse(response.data).value_or(srf_engine::Json::object());
  };
  auto status = ask("list", srf_engine::Json::object());
  if (!status["ok"].as_bool()) return std::nullopt;
  srf_engine::Json params = srf_engine::Json::object();
  params["limit"] = 20;
  auto history = ask("history", params);
  status["history"] = history["ok"].as_bool() ? history["runs"] : srf_engine::Json::array();
  return parse_status(status.dump());
}

}  // namespace srf_scheduler::viz
