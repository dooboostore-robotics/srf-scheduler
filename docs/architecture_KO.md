[English](architecture.md) · 한국어

# 구조

> **요약**: 노드 하나, `scheduler`. 1초마다 시계를 각 job의 cron 시각과 견주고, 때가 된 job의 goal을 그 job의 String 액션으로 보내며, 모든 run을 기록해 둔다. 서비스, 토픽, 파라미터는 [README](../README_KO.md#인터페이스)에 있다.

## 부품

```mermaid
flowchart LR
    C["서비스<br/>add · update · remove<br/>list · history · run · cancel"] --> J
    subgraph N["scheduler"]
        J["job들"] --> T["tick, 1초마다<br/>때가 된 job은?"]
        T --> R["돌고 있는 run"]
        R --> H["기록"]
    end
    R -- "goal" --> A["그 job의<br/>액션 서버"]
    A -- "feedback · result" --> R
    N --> F[("schedule.yaml<br/>JOB.log")]
    N --> S["scheduler/status"]
```

| 부품 | 코드 | 하는 일 |
|---|---|---|
| cron | `Cron` (`cron.hpp`) | 다섯 칸, 별명, `@at`을 읽는다. 어떤 분이 맞는지, 다음은 언제인지 말해 준다 |
| 서비스 | `call` | 서비스 일곱 개 뒤에 있는 함수 하나. 같은 프로세스에서 바로 부를 때도 쓴다 |
| tick | `tick` | 먼저 끝났거나 너무 오래 걸린 run을 끝내고, 그다음 때가 된 job을 시작한다 |
| run | `start`, `finish` | goal을 보내고 로그에 `start`, `progress`, `end` 줄을 쓴다 |
| 저장 | `changed`, `load` | 바뀌면 상태를 내고 `schedule.yaml`을 쓴다. `load`는 시작할 때 job과 로그를 읽는다 |

## 스레드

노드가 띄우는 스레드는 없다. 일은 세 쪽에서 들어온다:

- **tick 타이머**: 노드의 줄에서, srf-engine의 executor 위에서 돈다;
- **서비스**: 모든 srf 서비스처럼 부른 쪽의 스레드에서 돈다;
- **액션의 feedback**: executor에서, 노드의 줄 밖에서 돈다.

셋이 job과 run을 함께 쓰므로 mutex 하나가 지키고, 또 하나는 `schedule.yaml`을 한 번에 하나만 쓰게 한다. 첫 번째 mutex는 goal을 보내는 동안 잡혀 있다. 그래서 액션 서버가 답할 때까지 서비스들은 기다린다.

## 흐름

job의 run 하나:

```mermaid
sequenceDiagram
    participant S as scheduler
    participant A as 액션 서버
    participant F as JOB.log
    Note over S: tick: job의 때가 되었다
    S->>A: goal (String)
    alt server가 없거나 goal을 거절한다
        S->>F: end, failed
    else 받아들임
        S->>F: start
        loop 일하는 동안
            A->>S: feedback
            S->>F: progress, stage가 바뀔 때
        end
        alt server가 끝낸다
            A->>S: result
            Note over S: 다음 tick이 알아챈다
            S->>F: end, done · failed · cancelled
        else job의 timeout보다 오래 걸린다
            S->>A: cancel
            S->>F: end, timeout
        else cancel 또는 remove 서비스
            S->>A: cancel
            S->>F: end, cancelled
        end
    end
```

액션 서버와 연결이 끊기면 결과를 알 수 없으므로 run은 `failed`로 끝난다. tick 하나가 하는 일은 [README](../README_KO.md#동작-방식)에 단계별 그림이 있다.

## 상태

run의 상태다(`done`과 `failed`를 가르는 기준은 [job과 run](../README_KO.md#2-작업job과-회차run)에 있다):

```mermaid
stateDiagram-v2
    [*] --> running: goal을 받아들임
    [*] --> skipped: 앞의 run이 아직 돌고 있다
    [*] --> failed: server가 없거나 goal을 거절함
    running --> done
    running --> failed
    running --> cancelled
    running --> timeout
```

끝난 run은 다시 바뀌지 않는다. 다시 시작하면 끝난 run만 읽어 들인다. 프로그램이 죽을 때 돌고 있던 run은 `start` 줄만 있고 `end` 줄이 없어서 기록에 나오지 않는다.

## 메시지

이 저장소는 메시지 타입을 새로 정의하지 않는다. 모든 서비스, 상태 토픽, 액션이 [srf-engine](https://github.com/dooboostore-robotics/srf-engine)(`srf_engine/msgs.hpp`)의 `std_msgs/String`을 쓴다. 안에 든 JSON은 [README](../README_KO.md#인터페이스)에 있다.
