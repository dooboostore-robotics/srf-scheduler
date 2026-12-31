[English](README.md) · 한국어

# srf-scheduler — 정해진 시각에 로봇에게 일 시키기 (cron)

**매일 아홉 시, 로봇이 일을 시작한다.** 로봇용 cron이다. 정한 시각에 액션으로 goal을 보낸다. [소개 페이지](https://dooboostore-robotics.github.io/package/srf-scheduler).

```mermaid
flowchart LR
    UI["LLM · 웹 · 다른 노드"] -- "scheduler/add · update · remove<br/>list · history · run · cancel<br/>(String JSON)" --> S[scheduler]
    S -- "goal (String)<br/>action = 작업의 액션<br/>(기본 coordinator/task)" --> A[task 액션 서버]
    A -- "feedback · result" --> S
    S -- "scheduler/status<br/>(String JSON, latched)" --> UI
    S <--> F[("directory/<br/>schedule.yaml<br/>job_name.log")]
```

| 아는 문법 그대로 | 기억한다 | 한 번에 하나 |
|---|---|---|
| crontab 문법을 쓰거나, 날짜와 시각 하나를 적는다. | 할 일과 지난 기록을 파일에 두어, 다시 켜도 남아 있다. | 지난번 일이 아직 안 끝났으면 이번은 건너뛰고, 기록에 그렇게 적는다. |

## 해 보기: 평일 아홉 시

지금은 금요일 낮이다. 다음은 언제인가?

```text
next run: 2026-12-28 09:00
next run: 2026-12-29 09:00
next run: 2026-12-30 09:00
```

```cpp
#include <cstdio>
#include "srf_scheduler/cron.hpp"

int main() {
  std::string error;
  const auto cron = srf_scheduler::Cron::parse("0 9 * * 1-5", error);  // weekdays at nine
  if (!cron) return std::puts(error.c_str()), 1;
  std::tm friday{};  // 25 December 2026, noon
  friday.tm_year = 126, friday.tm_mon = 11, friday.tm_mday = 25, friday.tm_hour = 12;
  std::time_t time = std::mktime(&friday);
  for (int i = 0; i < 3; ++i) {
    time = *cron->next_after(time);
    std::printf("next run: %s\n", srf_scheduler::local_minute(time).c_str());
  }
}
```

그 시각에 일을 시키려면 [예제](#예제)처럼 노드를 만든다. [빌드](#빌드)대로 빌드한다.

## 무엇이 들어 있나

> **요약**: crontab 처럼 "매일 9시", "평일 30분마다", "2026-12-01 14:00 에 한 번" 같은 시각에 **String 액션으로 goal 을 보낸다**(예: "sort the recycling"). 액션을 쓰기 때문에 진행 상황, 결과, 취소를 직접 받아 회차 기록으로 남긴다. 작업 목록(`schedule.yaml`)과 회차 로그(`<name>.log`)를 파일로 저장하므로 재시작해도 모두 이어진다.


[srf family](https://github.com/dooboostore-robotics/srf/blob/main/README_KO.md#srf-패밀리) 의 일부: static library 하나, `srf_scheduler`(CMake target `srf_scheduler::srf_scheduler`)이며 [srf-engine](https://github.com/dooboostore-robotics/srf-engine) 위에 만들어졌다. srf-engine 에서 떼어 나왔다(예전에는 `srf_engine/nodes/scheduler/`, `srf_engine::nodes::Scheduler`).

## 흐름

짜임 · 스레드 · 회차 하나가 가는 차례: [architecture](docs/architecture_KO.md).

## 빌드

srf-engine 을 이 repo 옆에 둔다(또는 `-DSRF_ENGINE_DIR=` 을 넘긴다. 둘 다 없으면 GitHub 에서 한 번 받아 온다):

```bash
git clone https://github.com/dooboostore-robotics/srf-engine.git
git clone https://github.com/dooboostore-robotics/srf-scheduler.git && cd srf-scheduler
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 4
ctest --test-dir build --output-on-failure      # srf_scheduler_tests
```

내 프로젝트에서는 srf-engine 다음에:

```cmake
add_subdirectory(../srf-scheduler srf_scheduler)
target_link_libraries(my_robot PRIVATE srf_scheduler::srf_scheduler)
```

`SRF_SCHEDULER_BUILD_TESTS`(기본: 최상위 프로젝트면 켬, 아니면 부모의 `SRF_BUILD_TESTS`)로 테스트를 켜고 끈다.

## 언제 쓰나

- 로봇이 반복 작업(순찰, 청소, 분리수거, 충전)을 **사람 없이 정해진 시각에** 하게 하고 싶을 때.
- LLM 이나 웹 UI 에서 "매일 9시에 X 해" 를 등록, 수정, 삭제, 조회하고 싶을 때 — 모든 서비스가 JSON 문자열을 받으므로 연결하기 쉽다.
- "지난주에 몇 번 실패했지?" 같은 **실행 이력**이 필요할 때.

## 동작 방식

회차 하나의 상태:

```mermaid
stateDiagram-v2
    [*] --> running: 시각 도래 (schedule) / run 서비스 (manual)
    [*] --> skipped: 시각이 됐지만 이 작업의 이전 회차가 아직 실행 중
    [*] --> failed: goal 거부 / 액션 서버 없음
    running --> done: Succeeded (result JSON 이 실패를 가리키지 않으면)
    running --> failed: Aborted·Rejected, 또는 result stage error·hold, ok=false
    running --> cancelled: Canceled, result stage=cancelled, cancel·remove 서비스
    running --> timeout: timeout 초 초과 (goal 취소)
    done --> [*]
    failed --> [*]
    cancelled --> [*]
    timeout --> [*]
    skipped --> [*]
```

1초 tick 한 번:

```mermaid
flowchart TD
    T["tick(현재 wall clock)"] --> R["실행 중인<br/>회차마다"]
    R --> R1{액션이 끝났나?}
    R1 -- 예 --> R2["결과로<br/>done/failed/cancelled<br/>를 정해 기록"]
    R1 -- 아니오 --> R3{"timeout 초를<br/>넘겼나?"}
    R3 -- 예 --> R4["goal 취소 ·<br/>timeout 기록"]
    R --> J["켜져 있는<br/>작업마다"]
    J --> J1{"cron 이 이번<br/>분에 맞고<br/>이번 분에 아직<br/>안 돌았나?"}
    J1 -- 예 --> J2{이전 회차가 아직 실행 중?}
    J2 -- 예 --> SK[skipped 기록]
    J2 -- 아니오 --> ST["goal 전송 ·<br/>start 로그<br/>@at 이면<br/>작업 끄기"]
    R2 & R4 & SK & ST --> C["바뀐 게 있으면 status publish + schedule.yaml 저장"]
```

### 1. cron 문법

로컬 시각, **분 단위**.

```
┌ minute       (0-59)
│ ┌ hour       (0-23)
│ │ ┌ day      (1-31)
│ │ │ ┌ month  (1-12)
│ │ │ │ ┌ weekday (0-7, 0 and 7 = Sunday)
* * * * *
```

| 필드 문법 | 뜻 | 예 |
|---|---|---|
| `*` | 전부 | `* * * * *` 매분 |
| `5` | 그 값 | `0 9 * * *` 매일 09:00 |
| `1-5` | 범위 | `0 9 * * 1-5` 평일 09:00 |
| `*/15` | 간격 | `*/15 * * * *` 15분마다 |
| `1-30/5` | 범위 안의 간격 | `1-30/5 * * * *` 1, 6, 11, … 26분 |
| `5/15` | 그 값부터 끝까지 간격 | `5/15 * * * *` 5, 20, 35, 50분 |
| `1,15,30` | 목록 | `0 12 1,15 * *` 1일과 15일 정오 |

- **day 와 weekday 가 둘 다 `*` 가 아니면**, crontab 처럼 "둘 중 하나라도 맞을 때" 실행한다. 한쪽이 `*` 이면 다른 쪽만 본다.
- 별칭: `@hourly` (`0 * * * *`), `@daily`·`@midnight` (`0 0 * * *`), `@weekly` (`0 0 * * 0`), `@monthly` (`0 0 1 * *`), `@yearly`·`@annually` (`0 0 1 1 *`).
- **한 번만**: `@at YYYY-MM-DD HH:MM` — 그 분에 한 번 실행한 뒤 작업을 `enabled=false` 로 바꾼다.
- 필드가 정확히 5개가 아니거나 값이 범위를 벗어나면 `add`/`update` 가 `"cron: …"` 오류로 거부한다. `@at` 은 형식만 본다: 2026-02-30 처럼 없는 날짜는 넘어간 날로 바뀌고, 이미 지난 시각은 실행되지 않는다.
- `next_run` 은 다음 분부터 1년 뒤까지 찾는다(없으면 빈 문자열).

### 2. 작업(job)과 회차(run)

- **Job** = `{name, cron, action, goal, enabled, timeout}`.
  - `name`: 로그 파일 이름이 되므로 **영문자, 숫자, `_`, `-` 만** 쓴다(`[A-Za-z0-9_-]`).
  - `action`: goal 을 보낼 액션(기본값: `default_action` 파라미터 = `coordinator/task`). 액션 타입은 **Goal, Feedback, Result 모두 `std_msgs/String`** 이어야 한다.
  - `goal`: 보낼 문자열(비어 있으면 거부). 보통 자연어 명령이나 JSON.
  - `timeout`: 초, 기본 3600.
- **Run** = 한 번의 실행: `run_id`(계속 증가하는 번호), `job`, `trigger`(`schedule`|`manual`), `state`, `started`, `finished`, `seconds`, `feedback`(최신 진행 상황), `result`.
- 한 작업은 **한 번에 하나만** 실행된다. 이전 회차가 아직 도는 중에 시각이 되면 새 회차는 바로 `skipped` 로 기록된다. 실행 중일 때 `run` 서비스로 강제 실행하면 오류다.
- 결과 판정: 액션 상태가 `Succeeded` 여도 result 가 JSON 객체이고 `stage` 가 `error` 나 `hold` 이거나 `ok` 가 `false` 이면 `failed`, `stage` = `cancelled` 이면 `cancelled` 로 친다(coordinator 가 `stage` 로 결과를 알리는 방식에 맞춤).

### 3. 저장 — `directory` 파라미터

비어 있으면 아무것도 저장하지 않는다. 설정하면:

```
<directory>/
├── schedule.yaml      ← job list (written immediately on every change: add, update, delete, @at disable, …)
├── morning_patrol.log ← per-job run log (appended)
└── recycle.log
```

`schedule.yaml` (임시 파일 → rename, [`srf_engine::yaml::save`](https://github.com/dooboostore-robotics/srf-engine/blob/main/docs/README_KO.md#srfutil-도우미) 사용):

```yaml
# srf scheduler 작업 목록 — 추가·수정·삭제하면 바로 저장된다. 회차 기록은 같은 폴더의 <이름>.log
next_run_id: 13
jobs:
  - name: "recycle"
    cron: "0 9 * * *"
    action: "coordinator/task"
    goal: "sort the recycling"
    enabled: true
    timeout: 3600
    created: "2026-11-29 10:00"
    created_epoch: 1795928400
```

첫 줄은 노드가 써 넣는 헤더 주석이다.

`<name>.log` — 한 줄 = `"YYYY-MM-DD HH:MM:SS <event> <json>"`:

| 이벤트 | 언제 | 내용 |
|---|---|---|
| `start` | 액션 서버 가 goal 을 받았을 때(시작하지 못한 회차는 `end` 줄만 있다) | `run_id`, `trigger`, `action`, `goal` |
| `progress` | feedback JSON 의 `stage` 가 **바뀔 때만** (feedback 은 수십 Hz 일 수 있다) | `run_id`, `stage`, `feedback` |
| `end` | 회차가 끝날 때(`skipped`, `failed`, `timeout` 포함) | 회차 전체 + `started_epoch`, `finished_epoch` |

```
2026-11-29 09:00:00 start {"run_id":12,"trigger":"schedule","action":"coordinator/task","goal":"sort the recycling"}
2026-11-29 09:00:04 progress {"run_id":12,"stage":"navigating","feedback":{"stage":"navigating"}}
2026-11-29 09:07:31 end {"run_id":12,"job":"recycle","trigger":"schedule","state":"done",...}
```

**재시작할 때**: `schedule.yaml` 에서 작업을 읽고(cron 이 잘못된 작업은 경고를 내고 건너뜀), 폴더 안 모든 `.log` 의 `end` 줄을 읽어 **이력을 복원한다** — 삭제된 작업의 로그도 남아 있으면 포함된다. `run_id` 가 큰 것(최근)이 앞에 오고, `history_limit` 개만 남긴다.

### 4. Status 토픽

무언가 바뀔 때마다 `list` 결과 + `history`(최근 20개)를 JSON 으로 `<node_name>/status`(latched)에 낸다.

## 인터페이스

### 서비스 (모두 `std_msgs/String` JSON → `std_msgs/String` JSON)

성공하면 `{"ok": true, …}`, 실패하면 `{"ok": false, "error": "…"}`.

| 서비스 | 요청 | 응답(성공 시) |
|---|---|---|
| `<node_name>/add` | `{"name","cron","goal","action"?,"enabled"?,"timeout"?}` | `{"job": {...}}` |
| `<node_name>/update` | `{"name", 바꿀 필드: "cron"·"goal"·"action"·"enabled"·"timeout"}` | `{"job": {...}}` |
| `<node_name>/remove` | `{"name"}` (실행 중이면 먼저 취소하고 삭제. 로그는 남는다) | `{}` |
| `<node_name>/list` | `{}` | `{"now", "jobs": [...], "running": [runs...]}` |
| `<node_name>/history` | `{"name"?, "limit"? (기본 20)}` | `{"runs": [...]}` (실행 중인 것 먼저, 그다음 최근 순) |
| `<node_name>/run` | `{"name"}` 지금 강제 실행 | `{"run_id"}` |
| `<node_name>/cancel` | `{"name"}` 실행 중인 회차 취소 | `{}` |

Job JSON: `name, cron, action, goal, enabled, timeout, created, next_run, running, last_state?, last_run?`.

### 토픽

| 방향 | 이름 | 타입 | QoS |
|---|---|---|---|
| 출력 | `<node_name>/status` | `std_msgs/String` (JSON) | `QOS_LATCHED` |

### 호출하는 액션

각 작업의 `action` 이름으로 만든 `ActionClient<String, String, String>`.

### 파라미터

| 이름 | 타입 | 기본값 | 검증 | 설명 |
|---|---|---|---|---|
| `directory` | string | `""` | | 저장 폴더(`""` = 저장 안 함, 생성할 때 읽음) (읽기 전용) |
| `default_action` | string | `"coordinator/task"` | | `action` 을 안 줬을 때 쓰는 액션 |
| `history_limit` | int | `200` | > 0 | 메모리에 남기는 회차 수 |
| `tick_period` | double | `1.0` | ≥ 0 | tick 주기(s). `set_parameters` 로 바꾸면 timer 를 다시 만든다. `0` 이면 timer 없음 — 테스트가 `tick(t)` 를 직접 호출 |
| `enable_status` | bool | `true` | | `<name>/status` 를 낸다. 실행 중에 바꿀 수 있다 |

## 예제

```cpp
#include "srf_scheduler/nodes/scheduler_node.hpp"

nodes.push_back(std::make_unique<srf_scheduler::SchedulerNode>(
    context, "scheduler",
    std::map<std::string, srf_engine::ParamValue>{{"directory", std::string("artifacts/schedule")}}));
```

다른 노드에서 등록하기:

```cpp
#include "srf_engine/util/json.hpp"

const auto reply = call_service<srf_engine::msgs::String, srf_engine::msgs::String>(
    "scheduler/add",
    srf_engine::msgs::String{R"({"name":"recycle","cron":"0 9 * * 1-5","goal":"sort the recycling","timeout":1800})"});
auto json = srf_engine::Json::parse(reply.data).value_or(srf_engine::Json());
if (!json["ok"].as_bool()) logger().warn("add failed: %s", json["error"].as_string().c_str());
```

같은 프로세스에서 직접: `scheduler.call("list", srf_engine::Json::object())`.

받는 쪽(task 액션 서버) 예:

```cpp
#include "srf_engine/action/action_client.hpp"
#include "srf_engine/action/action_server.hpp"

srf_engine::ActionServer<srf_engine::msgs::String, srf_engine::msgs::String, srf_engine::msgs::String> task(
    context, "coordinator/task", [](auto& handle) {
      handle.publish_feedback(srf_engine::msgs::String{R"({"stage":"navigating"})"});
      // ... 작업을 하면서 handle.is_cancel_requested() 를 확인 ...
      return srf_engine::msgs::String{R"({"stage":"done"})"};
    });
```

## 뷰어 플러그인

이 노드용 패널은 여기 `viz/`에 있고(srf-nav와 같은 방식), srf-viz의 target이 있는 곳에서만 빌드된다. 셋 다 작업 · 돌고 있는 회차 · 이력을 보여 주고, 작업을 추가 · 실행 · 취소 · 켜고 끄기 · 삭제할 수 있다:

| 뷰어 | Target | 등록 |
|---|---|---|
| Qt | `srf_scheduler::viz_qt` | `srf_scheduler::viz::register_qt_plugins(registry, {"scheduler"})` (`srf_scheduler_qt_plugins.hpp`) |
| 웹 | `srf_scheduler::viz_web` | `srf_scheduler::viz::register_web_plugins(registry, {"scheduler"})` (`srf_scheduler_web_plugins.hpp`) — 스케줄 패널(`viz/web/front/*.ts` 를 `artifacts/viz/web/srf_scheduler.js` 하나로 지은 것), `scheduler/call` · `scheduler/cancel` RPC, `scheduler/status` 토픽 |
| 터미널 | `srf_scheduler::viz_tui` (`viz/tui/scheduler_plugin.hpp`) | `registry.add("scheduler", [] { return std::make_unique<srf_scheduler::viz::SchedulerTuiPlugin>(); })` |

앱 뷰어 CMake에서 (srf-viz 다음에): `add_subdirectory(<libs>/srf-scheduler/viz ...)` 하고 target을 링크한다. 패널은 노드의 토픽과 서비스만 쓰므로 뷰어에 라이브러리 자체는 필요 없다. 이름이 `scheduler` 인 노드를 찾는다. 토픽은 바뀔 때만 오므로, 다음 실행 시각과 경과 초는 15초마다 `list` 와 `history` 를 불러 새로 고친다.

## ROS 2 와 다른 점

- ROS 2 에는 표준 scheduler 노드가 없다(보통 OS `cron` 에서 `ros2 action send_goal` 을 호출한다). SRF 는 액션 결과, 진행 상황, 취소, 시간 제한, skip, 이력을 노드 안에서 관리한다.

## 주의 사항과 한계

- 시각은 **로컬 wall clock**(`std::time`)이다. 시뮬레이션 시간(`Context::now()`)과 무관하고, 컴퓨터의 시간대와 시계를 따른다.
- tick 은 1초마다 돌기 때문에 작업은 그 분의 첫 tick 에 실행된다(최대 1초쯤 늦을 수 있다). 프로그램이 꺼져 있는 동안 놓친 시각은 나중에 실행하지 않는다.
- "이번 분에 이미 실행함"(`last_fired`)은 파일에 저장하지 않으므로, 같은 분 안에 재시작하면 한 번 더 실행될 수 있다.
- `cancel` 과 `remove` 는 액션 서버 의 응답을 기다리지 않고 바로 `cancelled` 로 기록한다. 서버가 실제로 멈췄는지는 서버에 달렸다.
- `goal` 은 파일에 그대로 저장되므로 비밀 정보를 넣지 않는다.

## 관련 문서

- [Architecture](docs/architecture_KO.md) — 짜임, 스레드, 회차 하나가 가는 차례 (영어)
- [엔진 가이드: 액션](https://github.com/dooboostore-robotics/srf-engine/blob/main/docs/README_KO.md#액션) — Goal/Feedback/Result, 취소, result timeout
- [map_catalog](https://github.com/dooboostore-robotics/srf-map/blob/main/docs/map_catalog_KO.md) — 같은 방식으로 파일에 저장하는 또 다른 노드

## 소스 위치

- [`include/srf_scheduler/nodes/scheduler_node.hpp`](include/srf_scheduler/nodes/scheduler_node.hpp)
- [`src/nodes/scheduler_node.cpp`](src/nodes/scheduler_node.cpp)
- [`include/srf_scheduler/cron.hpp`](include/srf_scheduler/cron.hpp) · [`cron.cpp`](src/cron.cpp)
- 테스트: [`tests/test_scheduler.cpp`](tests/test_scheduler.cpp)
