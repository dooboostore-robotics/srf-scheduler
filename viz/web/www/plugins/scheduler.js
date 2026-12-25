import { tr } from '../i18n.js';
import { button, buttonRow, element, row, setLevel } from './util.js';

// 스케줄 (srf scheduler 노드): crontab 처럼 정해진 시각에 action 에 goal 을 보낸다.
//   보는 것: 작업 목록(cron·다음 실행·마지막 결과·돌고 있나) · 돌고 있는 회차(진행) · 회차 기록(성공/실패/취소/건너뜀)
//   하는 것: 추가 · 켜기/끄기 · 지금 실행(강제) · 취소(강제) · 삭제
//   데이터: scheduler/status 토픽(래치, 바뀔 때마다), 동작: RPC scheduler/call → scheduler/<method> 서비스

const STATE_LEVEL = { done: 'ok', running: 'warn', failed: 'bad', timeout: 'bad', cancelled: 'warn', skipped: '' };

export function init(host) {
  const body = host.addPanel(tr('Schedule'));
  const nowRow = row(body, tr('now'));
  const reply = row(body, tr('reply'));
  const call = async (method, params = {}) => {
    try {
      const result = await host.rpc('scheduler/call', { method, params });
      setLevel(reply, result.ok ? `${method} ok` : `${method}: ${result.error || tr('failed')}`, result.ok ? 'ok' : 'bad');
      return result;
    } catch (error) {
      setLevel(reply, tr('RPC failed: %s', error.message), 'bad');
      return { ok: false };
    }
  };

  // ---- 추가 ----
  const form = element('div');
  form.style.display = 'grid';
  form.style.gridTemplateColumns = '1fr 1fr';
  form.style.gap = '4px';
  form.style.margin = '4px 0';
  const field = (placeholder, span = 1) => {
    const input = element('input');
    input.placeholder = placeholder;
    input.style.gridColumn = `span ${span}`;
    input.style.minWidth = '0';
    form.append(input);
    return input;
  };
  const nameInput = field(tr('name (e.g. morning_sort)'));
  const cronInput = field(tr('cron (e.g. 0 9 * * 1-5, @daily, @at 2026-12-01 09:00)'));
  const goalInput = field(tr('task (a sentence for the coordinator, e.g. sort everything)'), 2);
  body.append(form);
  const addRow = buttonRow(body);
  button(addRow, tr('Add'), async () => {
    const result = await call('add', { name: nameInput.value.trim(), cron: cronInput.value.trim(), goal: goalInput.value.trim() });
    if (result.ok) { nameInput.value = ''; goalInput.value = ''; }
  }, 'primary');
  const hint = element('div', 'muted', tr('cron = minute hour day month weekday (0 and 7 = Sunday). You can also say it in the AI panel: "Sort the bins every morning at 9"'));
  hint.style.fontSize = '11px';
  body.append(hint);

  // ---- 작업 ----
  const title = (text) => {
    const node = element('div', 'muted', text);
    node.style.margin = '8px 0 2px';
    body.append(node);
  };
  title(tr('Jobs'));
  const jobList = element('div');
  jobList.style.fontSize = '12px';
  body.append(jobList);
  title(tr('Running now'));
  const runningList = element('div');
  runningList.style.fontSize = '12px';
  body.append(runningList);
  title(tr('History (latest first)'));
  const historyList = element('div');
  Object.assign(historyList.style, { fontFamily: 'Menlo, monospace', fontSize: '11px' });
  body.append(historyList);

  const brief = (value) => {
    if (value === undefined || value === null || value === '') return '';
    const text = typeof value === 'string' ? value : JSON.stringify(value);
    return text.length > 80 ? `${text.slice(0, 80)}…` : text;
  };

  const render = (status) => {
    setLevel(nowRow, status.now || '-');
    jobList.replaceChildren();
    if (!status.jobs || status.jobs.length === 0) jobList.append(element('div', 'muted', tr('(none)')));
    for (const job of status.jobs || []) {
      const box = element('div');
      box.style.borderTop = '1px solid var(--line)';
      box.style.padding = '3px 0';
      const head = element('div');
      const name = element('b', '', job.name);
      const state = element('span', '', ` ${job.running ? tr('● running') : job.enabled ? '' : tr('(off)')}`);
      state.style.color = job.running ? 'var(--warn)' : 'var(--muted)';
      head.append(name, state);
      const info = element('div', 'muted',
        `${job.cron} · ${tr('next %s · last %s %s', job.next_run || '-', job.last_run || '-', job.last_state || '')}`);
      const goal = element('div', '', `→ ${job.action}: ${job.goal}`);
      const buttons = buttonRow(box);
      box.prepend(head, info, goal);
      button(buttons, tr('Run now'), () => call('run', { name: job.name }), 'primary');
      button(buttons, tr('Cancel'), () => call('cancel', { name: job.name }));
      button(buttons, job.enabled ? tr('Turn off') : tr('Turn on'), () => call('update', { name: job.name, enabled: !job.enabled }));
      button(buttons, tr('Delete'), () => { if (confirm(tr('Delete %s?', job.name))) call('remove', { name: job.name }); }, 'danger');
      jobList.append(box);
    }
    runningList.replaceChildren();
    if (!status.running || status.running.length === 0) runningList.append(element('div', 'muted', tr('(none)')));
    for (const run of status.running || []) {
      const line = element('div', '', `#${run.run_id} ${run.job} (${run.trigger}) ${run.seconds}s · ${brief(run.feedback)}`);
      line.style.color = 'var(--warn)';
      runningList.append(line);
    }
    historyList.replaceChildren();
    if (!status.history || status.history.length === 0) historyList.append(element('div', 'muted', tr('(none)')));
    for (const run of (status.history || []).slice(0, 20)) {
      const line = element('div', '', `#${run.run_id} ${run.started} ${run.job} [${run.trigger}] ${run.state} ${run.seconds}s ${brief(run.result)}`);
      const level = STATE_LEVEL[run.state];
      if (level) line.style.color = `var(--${level === 'ok' ? 'accent' : level})`;
      historyList.append(line);
    }
  };

  host.onTopic('scheduler/status', (message) => {
    try { render(JSON.parse(message.data)); } catch { /* 깨진 메시지는 건너뛴다 */ }
  }, { kind: 2, qos: 'latched' });
  // 다음 실행 시각·경과 초를 새로 (토픽은 바뀔 때만 오므로)
  setInterval(async () => {
    const result = await host.rpc('scheduler/call', { method: 'list', params: {} }).catch(() => null);
    if (result && result.ok) {
      const history = await host.rpc('scheduler/call', { method: 'history', params: { limit: 20 } }).catch(() => null);
      render({ ...result, history: history && history.ok ? history.runs : [] });
    }
  }, 15000);
}
