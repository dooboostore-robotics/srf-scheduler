import { SchedulerPlugin, type SchedulerHost } from './SchedulerPlugin.ts';

export default { scheduler: (host: SchedulerHost) => new SchedulerPlugin(host) };
