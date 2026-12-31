// The schedule panel in a real Chrome with a real scheduler node: node test_web.mjs <srf_scheduler_viz_web_viewer> [another page than the one it was built with]
import assert from 'node:assert/strict';
import { hasChrome, open, sleep } from '../../../srf-viz/tests/web/browser.mjs';
import { gateway } from '../../../srf-viz/tests/web/gateway.mjs';

if (!hasChrome()) { console.log('skipped: no Chrome'); process.exit(77); }
const HOSTILE = '<img src=x onerror=globalThis.ran=1>';
const server = await gateway(process.argv[2], { www: process.argv[3] });
const page = await open(server.url + '?lang=en', { before: 'globalThis.asked = []; globalThis.answer = false; globalThis.confirm = (text) => { asked.push(text); return answer; };' });
const { evaluate } = page;
/** waits until the expression is true */
const until = async (expression) => {
  for (let i = 0; i < 100; ++i) { if (await evaluate(expression).catch(() => false)) return; await sleep(100); }
  assert.fail(`never: ${expression}\n${await evaluate("document.querySelector('srf-scheduler-schedule')?.innerText")}`);
};
try {
  await until("Boolean(document.querySelector('srf-scheduler-schedule .add'))");
  await evaluate(`(() => {
    globalThis.panel = document.querySelector('srf-scheduler-schedule');
    globalThis.at = (part) => panel.querySelector('.' + part);
    globalThis.press = (text, within = at('jobs')) => [...within.querySelectorAll('button')].find((button) => button.innerText === text).click();
    globalThis.add = (name, cron, goal) => { at('name').value = name; at('cron').value = cron; at('goal').value = goal; press('Add', panel); };
  })()`);

  await evaluate("add('sort', 'every day', 'x')");  // refused by the node: said, and what was typed stays
  await until("at('reply').classList.contains('bad') && at('reply').innerText.startsWith('add: cron')");
  assert.equal(await evaluate("at('name').value"), 'sort');
  await evaluate(`add('sort', '0 0 1 1 *', ${JSON.stringify('long ' + HOSTILE)})`);
  await until("at('jobs').children.length === 1 && at('jobs').innerText.includes('0 0 1 1 * · next 20')");
  assert.deepEqual(await evaluate("[at('reply').innerText, at('reply').className, at('name').value, at('cron').value, at('goal').value]"), ['add ok', 'value reply ok', '', '0 0 1 1 *', '']);
  assert.ok((await evaluate("at('jobs').innerText")).includes(`→ coordinator/task: long ${HOSTILE}`));

  await evaluate("press('Run now')");
  await until("at('jobs').innerText.includes('● running') && at('runs').innerText.startsWith('#1 sort (manual)')");
  // how far it is comes every 15 s, the topic says nothing about it
  await sleep(15500);
  assert.ok((await evaluate("at('runs').innerText")).endsWith(`s · doing long ${HOSTILE}`));
  await evaluate("press('Cancel')");
  await until("at('runs').innerText === '(none)' && at('history').innerText.includes('sort [manual] cancelled')");
  await evaluate("press('Turn off')");
  await until("at('jobs').innerText.includes('sort (off)')");

  // another language at once, what the panel holds stays
  await evaluate("document.querySelector('#app').changeLang('ko')");
  assert.deepEqual(await evaluate("[at('name').placeholder.startsWith('이름'), [...at('jobs').querySelectorAll('button')].map((button) => button.innerText)[0], at('cron').value]"), [true, '지금 실행', '0 0 1 1 *']);
  await evaluate("document.querySelector('#app').changeLang('en')");
  await evaluate("press('Turn on')");
  await until("!at('jobs').innerText.includes('(off)')");

  // on a phone nothing sticks out
  await page.send('Emulation.setDeviceMetricsOverride', { width: 390, height: 800, deviceScaleFactor: 1, mobile: true });
  await sleep(300);
  assert.deepEqual(await evaluate("[document.documentElement.scrollWidth, [...panel.querySelectorAll('*')].filter((node) => node.getBoundingClientRect().right > 390 || node.scrollWidth > node.clientWidth + 1 && node.clientWidth).map((node) => node.className || node.localName)]"), [390, []]);

  await evaluate("press('Delete')");
  await sleep(300);
  assert.deepEqual(await evaluate("[asked, at('jobs').querySelectorAll('button').length]"), [['Delete sort?'], 4]);
  await evaluate("answer = true; press('Delete')");
  await until("at('jobs').innerText === '(none)'");

  assert.equal(await evaluate('globalThis.ran ?? 0'), 0, 'text from outside ran');
  assert.deepEqual(page.troubles, [], 'errors in the console');
} finally {
  await page.close();
  await server.stop();
}
console.log('ok');
process.exit();
