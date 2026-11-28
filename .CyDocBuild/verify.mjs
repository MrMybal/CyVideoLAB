import assert from 'node:assert/strict';
import { readFile, writeFile, mkdir, access, mkdtemp } from 'node:fs/promises';
import { dirname, resolve, join } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { spawn } from 'node:child_process';

const workspace = dirname(fileURLToPath(import.meta.url));
const root = dirname(workspace);
const output = resolve(process.argv[2] || join(root, 'Documentation'));
const artifacts = join(workspace, 'internal', 'verification');
await mkdir(artifacts, {recursive: true});
const json = async path => JSON.parse(await readFile(path, 'utf8'));
const manifest = await json(join(output, 'DocData/manifest.json'));
const contract = await json(join(workspace, 'public-links.json'));
const report = await json(join(output, 'DocData/translation-report.json'));
const page = (id, locale) => manifest.pages.find(p => p.id === id && p.locale === locale);
const anchors = p => [...p.headings.map(h => h.id), ...(p.anchors || [])];
const mediaIds = p => [...p.html.matchAll(/data-cydoc-id="([^"]+)"/g)].map(m => m[1]);
assert.equal(manifest.defaultLocale, 'en');
assert.deepEqual(manifest.locales.map(l => l.code), ['en', 'fr']);
assert.deepEqual(report.missing, []);
assert.deepEqual(report.outdated, []);
assert.deepEqual(report.untracked, []);
const originals = manifest.pages.filter(p => p.locale === 'en');
assert.equal(manifest.pages.length, originals.length * 2);
for (const en of originals) {
  const fr = page(en.id, 'fr');
  assert.ok(fr, `Missing French: ${en.id}`);
  for (const key of ['parent', 'previous', 'next', 'kind', 'order']) assert.equal(fr[key], en[key], `${en.id}: ${key}`);
  assert.equal(fr.sourceRevision, en.revision, `${en.id}: translation revision`);
  assert.deepEqual(anchors(fr), anchors(en), `${en.id}: anchors differ`);
  assert.deepEqual(mediaIds(fr), mediaIds(en), `${en.id}: media differ`);
  assert.ok(en.text.trim() && fr.text.trim());
  assert.notEqual(en.text, fr.text, `${en.id}: copied translation`);
  assert.ok(!/DocAI|migration inventor|verification history|npm ci|cydoc\.config/i.test(en.text + fr.text), 'Internal content in manual');
}
for (const locale of ['en', 'fr']) {
  for (const [id, expected] of Object.entries(contract.pages)) {
    const target = page(id, locale);
    assert.ok(target, `Lost page ${locale}/${id}`);
    for (const anchor of expected) assert.ok(anchors(target).includes(anchor), `Lost anchor ${locale}/${id}/${anchor}`);
  }
  for (const [id, expected] of Object.entries(contract.media)) {
    for (const media of expected) assert.ok(mediaIds(page(id, locale)).includes(media), `Lost media ${id}/${media}`);
  }
}
const native = await readFile(join(root, 'desktop/app.cpp'), 'utf8');
const help = native.slice(native.indexOf('void App::open_help('), native.indexOf('void App::set_language('));
const helpRoutes = [...help.matchAll(/"((?:overview|reports|detectors|assistant|examination)(?:\/\w+)?)"/g)].map(m => m[1]);
assert.ok(helpRoutes.length >= 10);
const linkRoutes = [...helpRoutes];
for (const name of ['README.md', 'README.fr.md']) {
  const text = await readFile(join(root, name), 'utf8');
  for (const match of text.matchAll(/Documentation\/Documentation\.html#\/(en|fr)\/([\w-]+)(?:\/([\w-]+))?/g)) {
    const target = page(match[2], match[1]);
    assert.ok(target, `Broken README route ${match[0]}`);
    if (match[3]) assert.ok(anchors(target).includes(match[3]));
  }
}
for (const route of helpRoutes) for (const locale of ['en', 'fr']) {
  const [id, anchor] = route.split('/');
  assert.ok(page(id, locale), `Broken help page ${route}`);
  if (anchor) assert.ok(anchors(page(id, locale)).includes(anchor), `Broken help anchor ${route}`);
}
const html = await readFile(join(output, 'Documentation.html'), 'utf8');
for (const m of html.matchAll(/(?:src|href)="(DocData\/[^"#]+)"/g)) await access(join(output, m[1]));
assert.ok(!/type="module"|https?:\/\//.test(html), 'Nonlocal bootstrap');
await access(join(output, 'DocAI.md'));
for (const name of ['image', 'graph']) await access(join(output, `DocData/media-${name}.js`));

const candidates = [process.env.CYDOC_BROWSER,
  'C:/Program Files/Google/Chrome/Application/chrome.exe',
  'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe'];
let browserPath;
for (const candidate of candidates.filter(Boolean)) { try { await access(candidate); browserPath = candidate; break; } catch {} }
assert.ok(browserPath, 'Set CYDOC_BROWSER to a Chromium executable for file:// verification');
const profile = await mkdtemp(join(artifacts, 'browser-'));
const browser = spawn(browserPath, ['--headless=new', '--no-first-run', '--no-default-browser-check',
  '--disable-background-networking', '--remote-debugging-port=0', `--user-data-dir=${profile}`, 'about:blank'],
  {windowsHide: true, stdio: ['ignore', 'ignore', 'pipe']});
let socket;
try {
  const endpoint = await new Promise((accept, reject) => {
    let stderr = '';
    const timer = setTimeout(() => reject(new Error(`Browser startup timed out: ${stderr.slice(-1000)}`)), 15000);
    browser.once('error', reject);
    browser.once('exit', code => reject(new Error(`Browser exited: ${code}`)));
    browser.stderr.on('data', chunk => {
      stderr += chunk;
      const match = stderr.match(/DevTools listening on (ws:\/\/[^\s]+)/);
      if (match) { clearTimeout(timer); accept(match[1]); }
    });
  });
  socket = new WebSocket(endpoint);
  await new Promise((accept, reject) => { socket.addEventListener('open', accept, {once:true}); socket.addEventListener('error', reject, {once:true}); });
  let serial = 0;
  const pending = new Map();
  const errors = [], requests = [], failures = [];
  socket.addEventListener('message', event => {
    const msg = JSON.parse(event.data);
    if (msg.id) {
      const item = pending.get(msg.id);
      if (!item) return;
      pending.delete(msg.id); clearTimeout(item.timer);
      if (msg.error) item.reject(new Error(JSON.stringify(msg.error))); else item.accept(msg.result);
    }
    if (msg.method === 'Runtime.exceptionThrown') errors.push(msg.params.exceptionDetails.text + ': ' + (msg.params.exceptionDetails.exception?.description || ''));
    if (msg.method === 'Network.requestWillBeSent') requests.push(msg.params.request.url);
    if (msg.method === 'Network.loadingFailed') failures.push(msg.params.errorText);
  });
  const send = (method, params = {}, sessionId) => new Promise((accept, reject) => {
    const id = ++serial;
    const timer = setTimeout(() => { pending.delete(id); reject(new Error(`CDP timeout: ${method}`)); }, 15000);
    pending.set(id, {accept, reject, timer});
    socket.send(JSON.stringify({id, method, params, ...(sessionId ? {sessionId} : {})}));
  });
  const {targetId} = await send('Target.createTarget', {url: 'about:blank'});
  const {sessionId} = await send('Target.attachToTarget', {targetId, flatten: true});
  const cdp = (method, params) => send(method, params, sessionId);
  await cdp('Page.enable'); await cdp('Runtime.enable'); await cdp('Network.enable');
  await cdp('Network.emulateNetworkConditions', {offline:true, latency:0, downloadThroughput:0, uploadThroughput:0});
  const evaluate = async expression => {
    const response = await cdp('Runtime.evaluate', {expression, returnByValue:true, awaitPromise:true, userGesture:true});
    if (response.exceptionDetails) throw new Error(response.exceptionDetails.exception?.description || response.exceptionDetails.text);
    return response.result.value;
  };
  const waitFor = async (expression, label = expression) => {
    for (let i = 0; i < 100; i++) {
      if (await evaluate(expression)) return;
      await new Promise(r => setTimeout(r, 50));
    }
    await writeFile(join(artifacts,'failure.html'), await evaluate('document.documentElement.outerHTML'));
    const capture = await cdp('Page.captureScreenshot', {format:'png'});
    await writeFile(join(artifacts,'failure.png'),Buffer.from(capture.data,'base64'));
    throw new Error(`Reader timeout: ${label}; errors=${JSON.stringify(errors)}; failures=${JSON.stringify(failures)}`);
  };
  const url = pathToFileURL(join(output, 'Documentation.html')).href;
  const navigate = async (locale, id, anchor = '') => {
    await cdp('Page.navigate', {url: `${url}#/${locale}/${id}${anchor ? '/' + anchor : ''}`});
    await waitFor(`document.querySelector('#main-content h1')?.textContent === ${JSON.stringify(page(id,locale).title)}`, `${locale}/${id}`);
    if (anchor) await waitFor(`!!document.getElementById(${JSON.stringify(anchor)})`);
  };
  await cdp('Emulation.setDeviceMetricsOverride', {width:1440,height:1000,deviceScaleFactor:1,mobile:false});
  let opened = 0;
  for (const p of manifest.pages) {
    await navigate(p.locale, p.id);
    assert.ok(await evaluate(`document.querySelector('#main-content').innerText.length > 100`));
    for (const heading of p.headings) assert.ok(await evaluate(`!!document.getElementById(${JSON.stringify(heading.id)})`), `${p.id}/${heading.id}`);
    opened++;
  }
  for (const locale of ['en','fr']) for (const route of linkRoutes) {
    const [id, anchor] = route.split('/'); await navigate(locale,id,anchor);
  }
  const screenshot = async name => {
    const {data} = await cdp('Page.captureScreenshot', {format:'png', captureBeyondViewport:false});
    await writeFile(join(artifacts,name), Buffer.from(data,'base64'));
  };
  const screenshotElement = async (name, selector) => {
    const clip = await evaluate(`(() => {const b=document.querySelector(${JSON.stringify(selector)}).getBoundingClientRect();return {x:b.x+scrollX,y:b.y+scrollY,width:b.width,height:b.height,scale:1}})()`);
    const {data} = await cdp('Page.captureScreenshot', {format:'png',captureBeyondViewport:true,clip});
    await writeFile(join(artifacts,name),Buffer.from(data,'base64'));
  };
  const escapeKey = async () => {
    await cdp('Input.dispatchKeyEvent',{type:'keyDown',key:'Escape',code:'Escape',windowsVirtualKeyCode:27});
    await cdp('Input.dispatchKeyEvent',{type:'keyUp',key:'Escape',code:'Escape',windowsVirtualKeyCode:27});
  };
  for (const locale of ['en','fr']) {
    await navigate(locale,'overview');
    await waitFor(`!!document.querySelector('.cy-image img')?.naturalWidth`, 'image module');
    await evaluate(`document.querySelector('.cy-image [data-action="expand"]').click()`);
    assert.ok(await evaluate(`!!document.querySelector('.media-expanded')`));
    await cdp('Input.dispatchKeyEvent',{type:'keyDown',key:'Escape',code:'Escape',windowsVirtualKeyCode:27});
    await cdp('Input.dispatchKeyEvent',{type:'keyUp',key:'Escape',code:'Escape',windowsVirtualKeyCode:27});
    await waitFor(`!document.querySelector('.media-expanded')`);
    await navigate(locale,'overview','workflow');
    await evaluate(`document.querySelector('.diagram-expand').click()`);
    await waitFor(`document.querySelector('.diagram-dialog')?.open`,'diagram enlargement');
    assert.equal(await evaluate(`document.querySelectorAll('.diagram-dialog svg a').length`),4);
    assert.ok(await evaluate(`document.querySelector('.diagram-dialog .diagram-description')?.textContent.length>50`));
    await screenshot(`diagram-${locale}.png`);
    await escapeKey();
    await waitFor(`!document.querySelector('.diagram-dialog').open && document.activeElement.classList.contains('diagram-expand')`,'diagram dismissal and focus');
    await evaluate(`document.querySelector('[data-header-search]').value='SHA-256'; document.querySelector('[data-header-search]').dispatchEvent(new Event('input',{bubbles:true}))`);
    await waitFor(`document.querySelectorAll('.search-result').length > 0`,'search results');
    assert.ok(await evaluate(`[...document.querySelectorAll('.search-result')].some(a => a.hash.includes('/${locale}/'))`));
    await evaluate(`document.querySelector('.search-dialog').close()`);
    await navigate(locale,'quickstart');
    assert.equal(await evaluate(`document.querySelectorAll('.content-steps>li').length`), 4);
    await screenshot(`quickstart-${locale}.png`);
    await navigate(locale,'integration','integration-map');
    await waitFor(`document.querySelectorAll('.graph-node').length===4`,'graph module');
    await evaluate(`document.querySelector('.cy-graph').scrollIntoView({block:'start'})`);
    await evaluate(`document.querySelector('.graph-text-view').open=true`);
    await waitFor(`document.querySelectorAll('.graph-node-list>li').length===4`,'graph text view');
    await evaluate(`document.querySelector('[data-graph="explore"]').click()`);
    assert.ok(await evaluate(`!!document.querySelector('.cy-graph.is-exploring')`));
    await cdp('Input.dispatchKeyEvent',{type:'keyDown',key:'Escape',code:'Escape',windowsVirtualKeyCode:27});
    await cdp('Input.dispatchKeyEvent',{type:'keyUp',key:'Escape',code:'Escape',windowsVirtualKeyCode:27});
    await waitFor(`!document.querySelector('.cy-graph.is-exploring')`);
    await evaluate(`document.querySelector('.cy-graph').scrollIntoView({block:'start'})`);
    await screenshotElement(`graph-${locale}.png`,'.cy-graph');
  }
  await navigate('en','reports','timeline');
  await evaluate(`document.querySelector('.locale-control select').value='fr'; document.querySelector('.locale-control select').dispatchEvent(new Event('change',{bubbles:true}))`);
  await waitFor(`location.hash.startsWith('#/fr/reports') && document.querySelector('#main-content h1')?.textContent===${JSON.stringify(page('reports','fr').title)}`,'language switch');
  for (const width of [1440,768,390]) {
    await cdp('Emulation.setDeviceMetricsOverride',{width,height:900,deviceScaleFactor:1,mobile:width<500});
    for (const id of ['overview','quickstart','integration','troubleshooting']) {
      await navigate('fr',id);
      assert.ok(await evaluate(`document.documentElement.scrollWidth<=innerWidth+1`),`Horizontal overflow at ${width}: ${id}`);
    }
    if(width<500) {
      await evaluate(`document.querySelector('[data-menu]').click()`);
      assert.equal(await evaluate(`document.querySelector('[data-menu]').getAttribute('aria-expanded')`),'true');
      await evaluate(`document.querySelector('[data-dismiss-menu]').click()`);
    }
    await screenshot(`compact-${width}.png`);
  }
  const remote = requests.filter(value => /^https?:/i.test(value));
  assert.deepEqual(remote, [], 'Reader attempted remote requests');
  assert.deepEqual(errors, [], 'Reader JavaScript errors');
  assert.deepEqual(failures, [], 'Failed local resources');
  const summary = {reader:'CyDoc 0.2.0', pages:opened, locales:['en','fr'], legacyRoutesPreserved:true,
    helpRoutesValidated:helpRoutes.length, fileUrl:url, offline:true, remoteRequests:remote,
    errors, failures, widths:[1440,768,390], browser:browserPath,
    limits:'Headless Windows reader checks; native SDL F1 event and other operating systems were not exercised.'};
  await writeFile(join(artifacts,'report.json'),JSON.stringify(summary,null,2)+'\n');
  console.log(JSON.stringify(summary,null,2));
  await send('Browser.close');
} finally {
  socket?.close();
  if (browser.exitCode === null) browser.kill();
}
