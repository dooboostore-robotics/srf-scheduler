# Changelog

All notable changes to this project are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and this project adheres to
[Semantic Versioning](https://semver.org/spec/v2.0.0.html). No version has been released yet.

## [Unreleased]

### Changed

- The texts of the viewer plugins are in `configs/lang/` (were in `artifacts/lang/`). A plugin gives the folder to the viewer (`add_lang` of srf-viz), so they are read at start and not built in.
- **Breaking** for a program that reads the texts: the errors of the `scheduler/*` services and the results of a run that did not end are in English (were Korean), as the log is. They are keys in `artifacts/lang/` now, and the viewers show them in the language of the reader (needs the srf-engine with `i18n::received`).
- Terminal: `SchedulerModel` takes the services of the viewer (needs the srf-viz with `core/services/`). Cancelling a run does not wait for a call before it, and a "Run now" that was not sent yet is dropped, as in the web.
- Web: cancelling a run has its own RPC, `scheduler/cancel`, a stop: it does not wait for what the page sent before it, and what of that is not done yet is refused (needs the srf-viz with `add_stop_service`).
- The web panel is written in TypeScript with SWC (`viz/web/front/*.ts`) and built into one file, `artifacts/viz/web/srf_scheduler.js`, served as `/srf_scheduler.js` (was `/plugins/scheduler.js`). It looks and works as before, and needs a srf-viz that serves `/swc.js`.
