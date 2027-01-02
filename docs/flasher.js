// One entry per tile. `builds` names the release files (TouchDeck-<version><suffix>-boot/app.bin);
// where a chip has several, `rev` picks one on the connected chip (major * 100 + minor).
const BOARDS = {
  jc3248w535: {
    chipFamily: 'ESP32-S3',
    brand: 'Guition',
    model: 'JC3248W535',
    size: '3.5"',
    resolution: '480x320',
    photo: 'images/case-front.jpg',
    chip: 'ESP32-S3 N16R8',
    display: '3.5" IPS AXS15231B, 480x320, QSPI',
    bootOffset: 0,
    builds: [{ suffix: '' }],
    desc: 'The small deck: 16 MB flash, 8 MB PSRAM, capacitive touch and a speaker output.',
    links: [['printed case', 'https://makerworld.com/models/3463113']],
  },
  viewe_s31_43: {
    chipFamily: 'ESP32-S31',
    brand: 'VIEWE',
    model: 'S31 4.3"',
    size: '4.3"',
    resolution: '800x480',
    badge: 'new',
    photo: 'images/board-viewe-s31-43.jpg',
    chip: 'ESP32-S31',
    display: '4.3" IPS ST7262, 800x480, RGB',
    bootOffset: 0x2000,
    builds: [{ suffix: '-viewe-s31-43' }],
    desc: 'Model UES31S043H800V480C-U. WiFi 6 on the chip itself. For sounds, plug a small speaker into the board.',
    links: [
      ['product page', 'https://viewedisplay.com/product/4-3-inch-800x480-esp32-s31-wifi6-touch-smart-hmi-uart-display/'],
      ['vendor files', 'https://github.com/VIEWESMART/PLCM-UES31S043H800V480C-U'],
    ],
  },
  ws_p4_7b: {
    chipFamily: 'ESP32-P4',
    brand: 'Waveshare',
    model: 'P4 Touch-LCD-7B',
    size: '7"',
    resolution: '1024x600',
    photo: 'images/deck-7b.jpg',
    chip: 'ESP32-P4 revision 3.1 or newer + ESP32-C6',
    display: '7" IPS EK79007, 1024x600, MIPI-DSI',
    bootOffset: 0x2000,
    builds: [{ suffix: '-p4-7b', rev: [301, 399] }],
    needs: 'chip revision 3.1 or newer',
    desc: 'Model ESP32-P4-WIFI6-Touch-LCD-7B. Plug the cable into the USB-C port marked USB TO UART.',
    links: [
      ['board wiki', 'https://docs.waveshare.com/ESP32-P4-WIFI6-Touch-LCD-7B'],
      ['printed case', 'https://makerworld.com/en/models/3622177'],
    ],
  },
  viewe_p4_7: {
    chipFamily: 'ESP32-P4',
    brand: 'VIEWE',
    model: 'P4 7"',
    size: '7"',
    resolution: '1024x600',
    badge: 'new',
    photo: 'images/board-viewe-p4-7.jpg',
    chip: 'ESP32-P4 + ESP32-C6',
    display: '7" IPS JD9165, 1024x600, MIPI-DSI',
    bootOffset: 0x2000,
    builds: [
      { suffix: '-viewe-p4-7-rev1', rev: [1, 199] },
      { suffix: '-viewe-p4-7', rev: [301, 399] },
    ],
    needs: 'chip revision 1.x, or 3.1 and newer',
    desc: 'Model UEP4S070H1024V600C-WBA. On a new board the WiFi chip has old firmware and cannot join your network: ' +
          'tap Update when the screen offers it, then set up WiFi. For sounds, plug a small speaker into the board.',
    note: 'Tested on chip revision 1.3. The installer also has an image for boards with revision 3.1 and newer, ' +
          'but nobody has run it on real hardware yet. If you have such a board, please report how it went.',
    links: [
      ['product page', 'https://viewedisplay.com/product/7-inch-1024x600-esp32-p4-wifi6-touch-smart-hmi-uart-display/'],
      ['vendor files', 'https://github.com/VIEWESMART/7-1024X600-ESP32-P4-C6-TOUCH-DISPLAY'],
    ],
  },
};
const NVS_END = 0xe000;  // settings end here, the app part starts

let _version = null;
let _selected = null;  // board id, null while the picker is open
let _currentManifestUrl = null;
let _monitorPort = null;
let _monitorReader = null;
let _monitorTask = null;
let _monitorBusy = false;

async function loadVersion() {
  const response = await fetch('firmware/latest/VERSION', { cache: 'no-cache' });
  if (!response.ok) throw new Error(`VERSION returned HTTP ${response.status}`);
  const version = (await response.text()).trim();
  if (!/^v?\d+\.\d+\.\d+(?:-[0-9A-Za-z.-]+)?(?:\+[0-9A-Za-z.-]+)?$/.test(version)) {
    throw new Error('VERSION is empty or invalid');
  }
  return version;
}

const _parts = new Map();  // part url -> { boardId, part }
const _revisions = new WeakMap();  // esploader -> Promise, one per connection
const _fetch = window.fetch.bind(window);

// NVS (0x9000..0xe000) is not written, so settings survive unless Erase device is picked.
function buildManifest(boardId, version) {
  const board = BOARDS[boardId];
  const part = (name, offset) => {
    const path = new URL(`firmware/latest/${boardId}-${version}-${name}`, document.baseURI).href;
    _parts.set(path, { boardId, version, name });
    return { path, offset };
  };
  return {
    name: 'TouchDeck',
    version,
    new_install_prompt_erase: true,
    // Allow first boot to expose Improv Serial for WiFi setup.
    new_install_improv_wait_time: 15,
    builds: [{ chipFamily: board.chipFamily, parts: [part('boot', board.bootOffset), part('app', NVS_END)] }],
  };
}

// The build for the connected chip. Throws when the board cannot run any.
async function pickBuild(boardId) {
  const board = BOARDS[boardId];
  if (!board.builds[0].rev) return board.builds[0];
  const loader = window.esploader;
  if (!loader?.chip?.getChipRevision) throw new Error('Could not read the chip revision. Nothing was written.');
  // Both parts ask at the same time, the serial port takes one question.
  if (!_revisions.has(loader)) _revisions.set(loader, loader.chip.getChipRevision(loader));
  const rev = await _revisions.get(loader);
  const build = board.builds.find(b => rev >= b.rev[0] && rev <= b.rev[1]);
  if (!build) {
    throw new Error(`This board has an ${board.chipFamily} revision ${Math.floor(rev / 100)}.${rev % 100}, ` +
      `${board.brand} ${board.model} needs ${board.needs}. Nothing was written. Check which board you picked.`);
  }
  return build;
}

// ESP Web Tools has no hook between "chip found" and "erase", but it downloads the
// parts exactly there and shows the text of a failed download. Tested with the
// version index.html names.
window.fetch = async (input, init) => {
  const want = typeof input === 'string' ? _parts.get(input) : undefined;
  if (!want) return _fetch(input, init);
  const build = await pickBuild(want.boardId);
  const file = `firmware/latest/TouchDeck-${want.version}${build.suffix}-${want.name}.bin`;
  const response = await _fetch(new URL(file, document.baseURI).href);
  if (!response.ok) throw new Error(`Downloading the firmware failed (HTTP ${response.status}). Nothing was written.`);
  const image = await response.arrayBuffer();
  // Only the bootloader starts with the image mark, the app part starts with blank otadata.
  const mark = new Uint8Array(image)[want.name === 'boot' ? 0 : 0x10000 - NVS_END];
  if (mark !== 0xe9) throw new Error('The firmware file is damaged. Nothing was written, try again later.');
  return new Response(image);
};

function renderInstallButton() {
  const slot = document.getElementById('install-slot');
  slot.replaceChildren();
  if (_currentManifestUrl) URL.revokeObjectURL(_currentManifestUrl);
  _currentManifestUrl = null;
  if (!_version || !_selected) return;
  const blob = new Blob([JSON.stringify(buildManifest(_selected, _version))], { type: 'application/json' });
  _currentManifestUrl = URL.createObjectURL(blob);
  const button = document.createElement('esp-web-install-button');
  button.setAttribute('manifest', _currentManifestUrl);
  const activate = document.createElement('button');
  activate.type = 'button';
  activate.className = 'btn-monitor';
  activate.slot = 'activate';
  activate.textContent = 'Install TouchDeck';
  activate.disabled = _monitorBusy || !!_monitorPort;
  button.appendChild(activate);
  for (const [name, message] of [
    ['unsupported', 'Your browser does not support Web Serial. Use Chrome or Edge on desktop.'],
    ['not-allowed', 'Web Serial requires a secure context (HTTPS). Open https://touchdeck.stolaris.dev/.'],
  ]) {
    const fallback = make('span', 'unsupported', message);
    fallback.slot = name;
    button.appendChild(fallback);
  }
  slot.appendChild(button);
}

function make(tag, className, text) {
  const node = document.createElement(tag);
  if (className) node.className = className;
  if (text !== undefined) node.textContent = text;
  return node;
}

function makeTile(boardId) {
  const board = BOARDS[boardId];
  const tile = make('button', 'tile');
  tile.type = 'button';
  const photo = make('span', 'tile-photo');
  const img = make('img');
  img.src = board.photo;
  img.alt = '';
  photo.appendChild(img);
  if (board.badge) photo.appendChild(make('span', 'badge', board.badge));
  tile.append(photo, make('span', 'tile-brand', board.brand), make('span', 'tile-model', board.model),
    make('span', 'tile-spec', `${board.size}, ${board.resolution}`));
  tile.addEventListener('click', () => selectBoard(boardId, true));
  return tile;
}

// `byUser` is false when the board comes from the address (?board=<id>, back button).
function selectBoard(boardId, byUser) {
  const board = BOARDS[boardId];
  _selected = boardId;
  const img = document.getElementById('board-img');
  img.src = board.photo;
  img.alt = `${board.brand} ${board.model}`;
  document.getElementById('board-name').textContent = `${board.brand} ${board.model}`;
  document.getElementById('board-desc').textContent = board.desc;
  document.getElementById('board-note').hidden = !board.note;
  document.getElementById('board-note-text').textContent = board.note || '';
  document.getElementById('spec-chip').textContent = board.chip;
  document.getElementById('spec-display').textContent = board.display;
  document.getElementById('board-links').replaceChildren(...board.links.map(([text, url]) => {
    const link = make('a', '', text);
    link.href = url;
    link.target = '_blank';
    link.rel = 'noopener';
    return link;
  }));
  renderInstallButton();
  document.getElementById('board-ask').hidden = true;
  document.getElementById('board-picker').hidden = true;
  document.getElementById('board-chosen').hidden = false;
  if (!byUser) return;
  history.pushState(null, '', `?board=${boardId}`);
  document.getElementById('flash-head').scrollIntoView({ block: 'start' });
  document.getElementById('change-board').focus({ preventScroll: true });
}

function openPicker(byUser) {
  _selected = null;
  renderInstallButton();
  document.getElementById('board-chosen').hidden = true;
  document.getElementById('board-ask').hidden = false;
  document.getElementById('board-picker').hidden = false;
  if (!byUser) return;
  history.pushState(null, '', location.pathname);
  document.querySelector('#board-picker .tile').focus();
}

function applyAddress() {
  const id = new URLSearchParams(location.search).get('board');
  if (id && id === _selected) return;  // a #section link, the board did not change
  if (id && Object.hasOwn(BOARDS, id)) selectBoard(id, false);
  else openPicker(false);
}

function wirePicker() {
  document.getElementById('board-picker').replaceChildren(...Object.keys(BOARDS).map(makeTile));
  document.getElementById('change-board').addEventListener('click', () => openPicker(true));
  window.addEventListener('popstate', applyAddress);
  applyAddress();
}

function showStatus(message, kind = '') {
  const line = document.getElementById('status-line');
  line.textContent = message;
  line.className = `status-line ${kind}`.trim();
}

function showVersion(version) {
  document.getElementById('spec-version').textContent = version;
  document.getElementById('rail-version').textContent = version;
  document.querySelectorAll('[data-version]').forEach(span => { span.textContent = version; });
}

async function init() {
  if (!('serial' in navigator)) document.getElementById('browser-callout').classList.add('show');
  wireMonitor();
  wirePage();
  wirePicker();
  try {
    _version = await loadVersion();
    showVersion(_version);
    renderInstallButton();
    showStatus('Ready to install. Connect your deck over USB.', 'ok');
  } catch (err) {
    document.getElementById('spec-version').textContent = 'unavailable';
    document.getElementById('rail-version').textContent = 'unavailable';
    showStatus(`Could not load firmware version (${err.message}). The site may be mid-deploy - try again in a minute.`, 'error');
  }
  if ('customElements' in window) {
    setTimeout(() => {
      if (!customElements.get('esp-web-install-button') && _currentManifestUrl) {
        showStatus('The installer could not load. Check your connection and reload this page.', 'error');
      }
    }, 20000);
  }
}

async function monitorConnect() {
  if (_monitorPort || _monitorBusy) return;
  _monitorBusy = true;
  toggleMonitorButtons();
  let port;
  try {
    try {
      port = await navigator.serial.requestPort();
    } catch (err) {
      if (err.name !== 'NotFoundError') setMonitorStatus(`Could not pick a port: ${err.message}`, 'error');
      return;
    }
    try {
      await port.open({ baudRate: 115200 });
    } catch (err) {
      setMonitorStatus(`Could not open the port: ${err.message}. Close the companion and other monitors, then try again.`, 'error');
      return;
    }
    _monitorPort = port;
    setMonitorStatus('Connected. Reading from device...', 'ok');
    _monitorTask = monitorReadLoop(port);
  } finally {
    _monitorBusy = false;
    toggleMonitorButtons();
  }
}

async function monitorDisconnect() {
  if (!_monitorPort || _monitorBusy) return;
  _monitorBusy = true;
  toggleMonitorButtons();
  setMonitorStatus('Disconnecting...');
  try {
    if (_monitorReader) await _monitorReader.cancel();
    if (_monitorTask) await _monitorTask;
    setMonitorStatus('Disconnected.');
  } catch (err) {
    setMonitorStatus(`Could not disconnect: ${err.message}`, 'error');
  } finally {
    _monitorBusy = false;
    toggleMonitorButtons();
  }
}

async function monitorReadLoop(port) {
  const decoder = new TextDecoder();
  let reader;
  try {
    if (!port.readable) throw new Error('No readable serial stream');
    reader = port.readable.getReader();
    _monitorReader = reader;
    while (true) {
      const { value, done } = await reader.read();
      if (done) break;
      if (value && value.byteLength) appendMonitorOutput(decoder.decode(value, { stream: true }));
    }
    const tail = decoder.decode();
    if (tail) appendMonitorOutput(tail);
    if (!_monitorBusy) setMonitorStatus('Device disconnected.');
  } catch (err) {
    setMonitorStatus(`Read error: ${err.message}`, 'error');
  } finally {
    if (reader) reader.releaseLock();
    _monitorReader = null;
    try { await port.close(); } catch (_) {}
    if (_monitorPort === port) _monitorPort = null;
    toggleMonitorButtons();
  }
}

function appendMonitorOutput(text) {
  const out = document.getElementById('monitor-output');
  const atBottom = out.scrollHeight - out.clientHeight - out.scrollTop < 4;
  out.appendChild(document.createTextNode(text));
  // Bound the log buffer during long monitor sessions.
  if (out.textContent.length > 200000) out.textContent = out.textContent.slice(-150000);
  if (atBottom) out.scrollTop = out.scrollHeight;
  setMonitorBufferButtons(true);
}

function monitorExport() {
  const text = document.getElementById('monitor-output').textContent;
  if (!text) return;
  const ts = new Date().toISOString().replace(/[:.]/g, '-').replace('Z', '');
  const url = URL.createObjectURL(new Blob([text], { type: 'text/plain;charset=utf-8' }));
  const link = document.createElement('a');
  link.href = url;
  link.download = `touchdeck-serial-${ts}.txt`;
  document.body.appendChild(link);
  link.click();
  link.remove();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
}

function monitorClear() {
  document.getElementById('monitor-output').textContent = '';
  setMonitorBufferButtons(false);
}

function setMonitorBufferButtons(hasContent) {
  document.getElementById('monitor-export').disabled = !hasContent;
  document.getElementById('monitor-clear').disabled = !hasContent;
}

function setMonitorStatus(message, kind = '') {
  const line = document.getElementById('monitor-status');
  line.textContent = message;
  line.className = `status-line ${kind}`.trim();
}

function toggleMonitorButtons() {
  document.getElementById('monitor-connect').disabled = _monitorBusy || !!_monitorPort || !('serial' in navigator);
  document.getElementById('monitor-disconnect').disabled = _monitorBusy || !_monitorPort;
  const install = document.querySelector('#install-slot [slot="activate"]');
  if (install) install.disabled = _monitorBusy || !!_monitorPort;
}

function wireMonitor() {
  if (!('serial' in navigator)) {
    document.getElementById('monitor-connect').disabled = true;
    setMonitorStatus('Web Serial is unavailable in this browser - use desktop Chrome or Edge.', 'warn');
  } else {
    document.getElementById('monitor-connect').addEventListener('click', monitorConnect);
  }
  document.getElementById('monitor-disconnect').addEventListener('click', monitorDisconnect);
  document.getElementById('monitor-export').addEventListener('click', monitorExport);
  document.getElementById('monitor-clear').addEventListener('click', monitorClear);
}

function wirePage() {
  const items = [...document.querySelectorAll('.toc-item')];
  const headings = [...document.querySelectorAll('.panel-head h2')];
  const setActive = id => items.forEach(item => {
    const active = item.dataset.target === id;
    item.classList.toggle('is-active', active);
    if (active) item.setAttribute('aria-current', 'step');
    else item.removeAttribute('aria-current');
  });
  if (headings.length) setActive(headings[0].id);
  if ('IntersectionObserver' in window) {
    const observer = new IntersectionObserver(entries => {
      const visible = entries.filter(entry => entry.isIntersecting).sort((a, b) => a.boundingClientRect.top - b.boundingClientRect.top);
      if (visible.length) setActive(visible[0].target.id);
    }, { rootMargin: '-40px 0px -65% 0px', threshold: 0 });
    headings.forEach(heading => observer.observe(heading));
  }
  const tabs = [...document.querySelectorAll('.os-tab')];
  const selectTab = tab => {
    tabs.forEach(item => {
      const active = item === tab;
      item.classList.toggle('is-active', active);
      item.setAttribute('aria-selected', String(active));
      item.tabIndex = active ? 0 : -1;
    });
    document.querySelectorAll('[data-os-panel]').forEach(panel => {
      const active = panel.dataset.osPanel === tab.dataset.os;
      panel.classList.toggle('is-active', active);
      panel.hidden = !active;
    });
  };
  tabs.forEach((tab, index) => {
    tab.addEventListener('click', () => selectTab(tab));
    tab.addEventListener('keydown', event => {
      let next;
      if (event.key === 'ArrowRight') next = tabs[(index + 1) % tabs.length];
      if (event.key === 'ArrowLeft') next = tabs[(index + tabs.length - 1) % tabs.length];
      if (event.key === 'Home') next = tabs[0];
      if (event.key === 'End') next = tabs[tabs.length - 1];
      if (!next) return;
      event.preventDefault();
      selectTab(next);
      next.focus();
    });
  });
  document.querySelectorAll('[data-cmd]').forEach(block => {
    const button = block.querySelector('.cmd-copy');
    button.addEventListener('click', async () => {
      const text = [...block.querySelector('pre').childNodes]
        .filter(node => !node.classList?.contains('pr')).map(node => node.textContent).join('').trim();
      try {
        await navigator.clipboard.writeText(text);
        button.textContent = 'copied';
        button.classList.add('copied');
      } catch (_) {
        button.textContent = 'retry';
      }
      setTimeout(() => { button.textContent = 'copy'; button.classList.remove('copied'); }, 1400);
    });
  });
  document.querySelectorAll('.showcase img[data-fallback]').forEach(img => {
    const fallback = () => {
      if (!img.dataset.fallback) return;
      img.src = img.dataset.fallback;
      delete img.dataset.fallback;
      img.alt = 'TouchDeck screen preview';
      const note = document.createElement('span');
      note.className = 'preview-note';
      note.textContent = 'Still preview. Animation recording is not available yet.';
      img.parentElement.querySelector('figcaption').appendChild(note);
    };
    img.addEventListener('error', fallback, { once: true });
    if (img.complete && img.naturalWidth === 0) fallback();
  });
}

init();
