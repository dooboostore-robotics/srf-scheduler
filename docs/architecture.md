English · [한국어](architecture_KO.md)

# Architecture

> **Summary**: One node, `scheduler`. Every second it compares the clock with the cron time of each job, sends the goal of a due job to its String action, and keeps every run. Services, topics and parameters are in the [README](../README.md#interface).

## Parts

```mermaid
flowchart LR
    C["services<br/>add · update · remove<br/>list · history · run · cancel"] --> J
    subgraph N["scheduler"]
        J["jobs"] --> T["tick, every second<br/>which job is due?"]
        T --> R["running runs"]
        R --> H["history"]
    end
    R -- "goal" --> A["action server<br/>of the job"]
    A -- "feedback · result" --> R
    N --> F[("schedule.yaml<br/>JOB.log")]
    N --> S["scheduler/status"]
```

| Part | Code | What it does |
|---|---|---|
| cron | `Cron` (`cron.hpp`) | Reads the five fields, the aliases and `@at`; says whether a minute matches and when the next one is |
| services | `call` | One function behind all seven services, also for direct calls in the same process |
| tick | `tick` | First ends the runs that finished or took too long, then starts the jobs that are due |
| run | `start`, `finish` | Sends the goal and writes the `start`, `progress` and `end` lines of the log |
| save | `changed`, `load` | Publishes the status and writes `schedule.yaml` after a change; `load` reads the jobs and the logs at start |

## Threads

The node starts no thread. Its work comes from three sides:

- **the tick timer**: on the node's queue, on the executor of srf-engine;
- **the services**: on the thread of the caller, as every srf service;
- **feedback of an action**: on the executor, outside the node's queue.

They share the jobs and runs, so one mutex guards them, and a second one lets only one of them write `schedule.yaml` at a time. The first mutex is held while a goal is sent: until the action server has answered, the services wait.

## Flow

One run of a job:

```mermaid
sequenceDiagram
    participant S as scheduler
    participant A as action server
    participant F as JOB.log
    Note over S: tick: the job is due
    S->>A: goal (String)
    alt no server, or it refuses the goal
        S->>F: end, failed
    else accepted
        S->>F: start
        loop while it works
            A->>S: feedback
            S->>F: progress, when stage changes
        end
        alt the server finishes
            A->>S: result
            Note over S: the next tick sees it
            S->>F: end, done · failed · cancelled
        else longer than the timeout of the job
            S->>A: cancel
            S->>F: end, timeout
        else cancel or remove service
            S->>A: cancel
            S->>F: end, cancelled
        end
    end
```

If the connection to the action server is lost, the result is unknown and the run ends as `failed`. What one tick does, step by step, is drawn in the [README](../README.md#how-it-works).

## States

The states of a run (what decides between `done` and `failed` is in [Jobs and runs](../README.md#2-jobs-and-runs)):

```mermaid
stateDiagram-v2
    [*] --> running: goal accepted
    [*] --> skipped: the previous run is still going
    [*] --> failed: no server, or goal refused
    running --> done
    running --> failed
    running --> cancelled
    running --> timeout
```

An ended run never changes again. Only ended runs are read back after a restart: one that was going when the program was killed has a `start` line and no `end` line, and does not appear in the history.

## Messages

This repository defines no message type. Every service, the status topic and the actions use `std_msgs/String` of [srf-engine](https://github.com/dooboostore-robotics/srf-engine) (`srf_engine/msgs.hpp`); the JSON inside is listed in the [README](../README.md#interface).
