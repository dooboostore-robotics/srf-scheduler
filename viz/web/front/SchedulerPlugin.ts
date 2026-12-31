import { t } from 'srf-viz/i18n';
import defineSchedule, { type Answer, type Run, type Schedule, type Status } from './Schedule.ts';

export type SchedulerHost = {
  subscribe(name: 'scheduler/status', callback: (message: { data: string }) => void, options: SrfViz.TopicOptions): () => void;
  callService(name: 'scheduler/call' | 'scheduler/cancel', request: object): Promise<Answer & Status & { runs?: Run[] }>;
} & SrfViz.Host;

/**
 * 스케줄 (srf scheduler 노드): crontab 처럼 정해진 시각에 action 에 goal 을 보낸다. 화면은 Schedule.ts
 * 데이터: scheduler/status 토픽 (래치, 바뀔 때마다), 동작: RPC scheduler/call → scheduler/<method> 서비스. 취소는 scheduler/cancel: 멈춤이라 앞의 것을 기다리지 않는다
 */
export class SchedulerPlugin implements SrfViz.PluginDefinition {
  private status: Status | null = null;
  private schedule: Schedule | null = null;  // 보이는 동안만
  private timer = 0;

  readonly menu: SrfViz.PluginMenu<Schedule> = {
    title: t('srf-scheduler.common.schedule'),
    factory: ({ window }) => Object.assign(window.document.createElement(defineSchedule(window)) as Schedule, { call: (method: string, params: object) => this.call(method, params) }),
    connected: ({ window }, schedule) => {
      this.schedule = schedule;
      if (this.status) schedule.show(this.status);
      this.timer = window.setInterval(() => this.refresh(), 15000);  // 다음 실행 시각 · 경과 초를 새로 (토픽은 바뀔 때만 오므로)
      this.refresh();
    },
    disconnected: ({ window }) => {
      window.clearInterval(this.timer);
      this.schedule = null;
    },
  };

  constructor(private readonly host: SchedulerHost) {
    host.subscribe('scheduler/status', ({ data }) => {
      try { this.show(JSON.parse(data)); } catch { /* 깨진 메시지는 건너뛴다 */ }
    }, { kind: 2, qos: 'latched' });
  }

  private call(method: string, params: object = {}) { return method === 'cancel' ? this.host.callService('scheduler/cancel', params) : this.host.callService('scheduler/call', { method, params }); }

  private async refresh() {
    const list = await this.call('list').catch(() => null);
    if (!list?.ok) return;
    const history = await this.call('history', { limit: 20 }).catch(() => null);
    this.show({ ...list, history: history?.ok ? history.runs : [] });
  }

  private show(status: Status) {
    this.status = status;
    this.schedule?.show(status);
  }
}
