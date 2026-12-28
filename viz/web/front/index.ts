import { t } from 'srf-viz/i18n';
import defineSchedule, { type Answer, type Run, type Schedule, type Status } from './Schedule.ts';

// 스케줄 (srf scheduler 노드): crontab 처럼 정해진 시각에 action 에 goal 을 보낸다. 화면은 Schedule.ts
//   데이터: scheduler/status 토픽(래치, 바뀔 때마다), 동작: RPC scheduler/call → scheduler/<method> 서비스
type SchedulerHost = {
  onTopic(name: 'scheduler/status', callback: (message: { data: string }) => void, options: SrfViz.TopicOptions): () => void;
  rpc(method: 'scheduler/call', params: { method: string; params: object }): Promise<Answer & Status & { runs?: Run[] }>;
} & SrfViz.Host;

export const plugins = {
  scheduler(host: SchedulerHost) {
    const call = (method: string, params: object = {}) => host.rpc('scheduler/call', { method, params });
    const schedule = document.createElement(defineSchedule(window)) as Schedule;
    schedule.call = call;
    host.addPanel(t('srf-scheduler.common.schedule')).append(schedule);

    host.onTopic('scheduler/status', (message) => {
      try { schedule.show(JSON.parse(message.data)); } catch { /* 깨진 메시지는 건너뛴다 */ }
    }, { kind: 2, qos: 'latched' });
    // 다음 실행 시각·경과 초를 새로 (토픽은 바뀔 때만 오므로)
    setInterval(async () => {
      const list = await call('list').catch(() => null);
      if (!list?.ok) return;
      const history = await call('history', { limit: 20 }).catch(() => null);
      schedule.show({ ...list, history: history?.ok ? history.runs : [] });
    }, 15000);
  },
};
