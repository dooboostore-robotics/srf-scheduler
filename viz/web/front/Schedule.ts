// <srf-scheduler-schedule>: the jobs, what runs now and the history, as SchedulerPlugin hands them over. Add, run now, cancel, switch and delete go out through call
import { elementDefine, eventClickDelegateLight, innerText, onConnectedAfter, onConnectedBody, query, replaceChildren } from '@dooboostore/simple-web-component';
import { say, t, tr } from 'srf-viz/i18n';
import { button, buttonRow, elementOf, setLevel } from 'srf-viz/util';

export interface Job { name: string; cron: string; action: string; goal: string; enabled: boolean; running: boolean; next_run?: string; last_run?: string; last_state?: string }
export interface Run { run_id: number; job: string; trigger: string; state: string; started: string; seconds: number; feedback?: unknown; result?: unknown }
export interface Status { now?: string; jobs?: Job[]; running?: Run[]; history?: Run[] }
export interface Answer { ok: boolean; error?: string }

export interface Schedule extends HTMLElement {
  /** a service of the scheduler node */
  call(method: string, params: object): Promise<Answer>;
  show(status: Status): void;
}

const STATE_COLOR: Record<string, string> = { done: 'var(--accent)', running: 'var(--warn)', failed: 'var(--bad)', timeout: 'var(--bad)', cancelled: 'var(--warn)' };

const brief = (value: unknown) => {
  if (value === undefined || value === null || value === '') return '';
  const text = typeof value === 'string' ? value.replace(/^[^:]+/, (words) => tr(words)) : JSON.stringify(value);
  return text.length > 80 ? `${text.slice(0, 80)}…` : text;
};
export default (w: Window) => {
  const tagName = 'srf-scheduler-schedule';
  if (w.customElements.get(tagName)) return tagName;
  const element = elementOf(w.document);
  const colored = (text: string, color = '') => {
    const line = element('div', '', text);
    line.style.color = color;
    return line;
  };
  const orNone = (lines: HTMLElement[]) => (lines.length ? lines : [element('div', 'muted', t('srf-scheduler.scheduler.none'))]);

  @elementDefine(tagName, { window: w })
  class ScheduleImpl extends w.HTMLElement implements Schedule {
    call!: Schedule['call'];
    private status?: Status;
    @query('.reply') private reply!: HTMLElement;
    @query('.name') private name!: HTMLInputElement;
    @query('.cron') private cron!: HTMLInputElement;
    @query('.goal') private goal!: HTMLInputElement;

    @onConnectedBody
    render() {
      return `
        <style>
          srf-scheduler-schedule { display: contents; }
          srf-scheduler-schedule .form { display: grid; grid-template-columns: 1fr 1fr; gap: 4px; margin: 4px 0; }
          srf-scheduler-schedule .form input { min-width: 0; }
          srf-scheduler-schedule .goal { grid-column: span 2; }
          srf-scheduler-schedule .hint { font-size: 11px; }
          srf-scheduler-schedule .title { margin: 8px 0 2px; }
          srf-scheduler-schedule .jobs, srf-scheduler-schedule .runs { font-size: 12px; }
          srf-scheduler-schedule .jobs > :not(.muted) { border-top: 1px solid var(--line); padding: 3px 0; }
          srf-scheduler-schedule .history { font-family: Menlo, monospace; font-size: 11px; }
        </style>
        <div class="field"><label>${t('srf-scheduler.scheduler.now_4')}</label><div class="value now">-</div></div>
        <div class="field"><label>${t('srf-scheduler.scheduler.reply_4')}</label><div class="value reply">-</div></div>
        <div class="form"><input class="name"><input class="cron"><input class="goal"></div>
        <div class="btn-row"><button type="button" class="add primary">${t('srf-scheduler.scheduler.add')}</button></div>
        <div class="muted hint">${t('srf-scheduler.scheduler.cron_minute_hour_day_month')}</div>
        <div class="muted title">${t('srf-scheduler.scheduler.jobs')}</div>
        <div class="jobs"></div>
        <div class="muted title">${t('srf-scheduler.scheduler.running_now')}</div>
        <div class="runs"></div>
        <div class="muted title">${t('srf-scheduler.scheduler.history_latest_first')}</div>
        <div class="history"></div>
      `;
    }

    @onConnectedAfter
    hints() {
      say(this.name, t('srf-scheduler.scheduler.name_e_g_morning_sort'), 'placeholder');
      say(this.cron, t('srf-scheduler.scheduler.cron_e_g_0_9'), 'placeholder');
      say(this.goal, t('srf-scheduler.scheduler.task_a_sentence_for_the'), 'placeholder');
    }

    show(status: Status) {
      this.status = status;
      this.draw();
    }

    /** also when it was shown before there was a body */
    @onConnectedAfter
    @innerText('.now', { valueKey: 'now' })
    @replaceChildren('.jobs', { valueKey: 'jobs' })
    @replaceChildren('.runs', { valueKey: 'running' })
    @replaceChildren('.history', { valueKey: 'history' })
    draw() {
      if (!this.status) return undefined;
      const { now, jobs = [], running = [], history = [] } = this.status;
      return {
        now: now || '-',
        jobs: orNone(jobs.map((job) => this.job(job))),
        running: orNone(running.map((run) => colored(`#${run.run_id} ${run.job} (${run.trigger}) ${run.seconds}s · ${brief(run.feedback)}`, 'var(--warn)'))),
        history: orNone(history.slice(0, 20).map((run) => colored(`#${run.run_id} ${run.started} ${run.job} [${run.trigger}] ${run.state} ${run.seconds}s ${brief(run.result)}`, STATE_COLOR[run.state]))),
      };
    }

    private job({ name, cron, action, goal, enabled, running, next_run, last_run, last_state }: Job) {
      const box = element('div'), head = element('div');
      const state = element('span', '', t((tr) => ` ${running ? tr('srf-scheduler.scheduler.running') : enabled ? '' : tr('srf-scheduler.scheduler.off')}`));
      state.style.color = running ? 'var(--warn)' : 'var(--muted)';
      head.append(element('b', '', name), state);
      box.append(head,
        element('div', 'muted', t((tr) => `${cron} · ${tr('srf-scheduler.scheduler.next_last', next_run || '-', last_run || '-', last_state || '')}`)),
        element('div', '', `→ ${action}: ${goal}`));
      const buttons = buttonRow(box);
      button(buttons, t('srf-scheduler.scheduler.run_now'), () => this.ask('run', { name }), 'primary');
      button(buttons, t('srf-scheduler.scheduler.cancel'), () => this.ask('cancel', { name }));
      button(buttons, enabled ? t('srf-scheduler.scheduler.turn_off') : t('srf-scheduler.scheduler.turn_on'), () => this.ask('update', { name, enabled: !enabled }));
      button(buttons, t('srf-scheduler.scheduler.delete'), () => { if (w.confirm(tr('srf-scheduler.scheduler.delete_3', name))) this.ask('remove', { name }); }, 'danger');
      return box;
    }

    @eventClickDelegateLight('.add')
    async onAdd() {
      const { name, cron, goal } = this;
      if (await this.ask('add', { name: name.value.trim(), cron: cron.value.trim(), goal: goal.value.trim() })) name.value = goal.value = '';
    }

    private async ask(method: string, params: object) {
      try {
        const { ok, error } = await this.call(method, params);
        setLevel(this.reply, ok ? `${method} ok` : t((tr) => `${method}: ${error || tr('srf-scheduler.common.failed')}`), ok ? 'ok' : 'bad');
        return ok;
      } catch (error) {
        setLevel(this.reply, t('srf-scheduler.scheduler.rpc_failed', (error as Error).message), 'bad');
        return false;
      }
    }
  }

  return tagName;
};
