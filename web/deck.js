// Guition deck: the Deck section of the portal, served as /deck.js. The shared
// portal page carries an empty "deck" section and a hidden nav item; when
// /api/config says "deck": true, portal.js loads this script, which fills it.
// IDs and classes are prefixed (dk) so nothing collides with the portal.
(function () {
  "use strict";
  const CSS = `
.dk-row{display:flex;gap:10px;align-items:center;flex-wrap:wrap}
.dk-status{display:flex;align-items:center;gap:8px;font:13px var(--mono);color:var(--mute);margin-top:12px}
.dk-dot{width:9px;height:9px;border-radius:50%;background:var(--faint)}.dk-dot.ok{background:var(--ok)}.dk-dot.err{background:var(--err)}.dk-dot.busy{background:var(--warn)}
.dk-pvg{display:inline-flex;gap:6px;align-items:center}.dk-pvg.off{opacity:.4}
.dk-tabs{display:flex;gap:7px;flex-wrap:wrap;margin-bottom:14px}
.dk-tiles{display:flex;flex-direction:column;gap:8px}
.dk-tile{display:grid;grid-template-columns:36px minmax(0,1fr) auto;gap:12px;align-items:center;padding:10px 12px;border:1px solid var(--line);border-radius:var(--r-md);background:var(--card-2)}
.dk-ic{width:36px;height:36px;border-radius:50%;display:grid;place-items:center;font:600 12px var(--mono);color:#111}
.dk-tmain{min-width:0}.dk-tmain input{max-width:none;padding:7px 10px;font-size:14px}
.dk-tsub{font:11px var(--mono);color:var(--dim);margin-top:4px;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.dk-tact{display:flex;gap:5px;align-items:center;flex-wrap:wrap;justify-content:flex-end}.dk-tact select{width:auto;padding:6px 8px;font-size:12px}.dk-tact .btn{padding:6px 9px}
.dk-bar{display:flex;gap:8px;align-items:center;flex-wrap:wrap;margin-bottom:12px}.dk-psum{font:12px var(--mono);color:var(--dim);min-width:0;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;flex:1 1 200px}.dk-tact .btn.on,#dkPsetT.on{border-color:var(--accent);background:var(--accent-soft)}#dkPset{margin-bottom:12px;padding-bottom:4px;border-bottom:1px solid var(--line)}
.dk-phead .btn{padding:6px 9px}.dk-phead .dk-row{gap:6px}@media (min-width:561px){.dk-phead{grid-template-columns:minmax(160px,1fr) auto}}
.dk-cap{font:12px var(--mono);color:var(--dim);margin:10px 0 0}.dk-cap.over{color:var(--err)}
.dk-tile.sel{border-color:var(--accent)}.dk-tile{scroll-margin:calc(var(--topbar-h) + 34px) 0 80px}
.dk-picked{display:flex;flex-direction:column;gap:8px;margin-bottom:16px;padding-bottom:16px;border-bottom:1px solid var(--line)}.dk-picked>.dk-tile.sel{box-shadow:0 0 0 1px var(--accent)}
.dk-more{grid-column:1/-1;display:grid;grid-template-columns:repeat(auto-fill,minmax(190px,1fr));gap:16px 12px;padding-top:10px;border-top:1px solid var(--line)}
.dk-more .field{margin:0}.dk-sec,.dk-grp.flat>.field::before{font:600 11px var(--sans);letter-spacing:.08em;text-transform:uppercase;color:var(--accent)}.dk-sec{grid-column:1/-1}.dk-grp.flat{display:contents}.dk-grp.flat>.field::before{content:"\\a0";display:block;margin-bottom:8px}.dk-grp.flat>.field:first-child::before{content:var(--t)}.dk-grp.wide{grid-column:1/-1;display:grid;grid-template-columns:repeat(auto-fill,minmax(190px,1fr));gap:10px 12px;min-width:0}.dk-more .field-label{display:flex;align-items:center;min-height:17px;margin-bottom:6px}.dk-more .field-label .tip-btn{width:15px;height:15px;margin-left:6px;font-size:10px}.dk-warn{margin-left:8px;color:var(--warn);font-weight:600;text-transform:none;letter-spacing:0}.dk-more .field-hint.tip{margin:0 0 6px}.dk-oib i{font:18px dkmdi, dkcbi;font-style:normal;line-height:1;margin-right:6px;vertical-align:-3px}.dk-more .wide{grid-column:1/-1}.dk-more select,.dk-more input,.dk-more textarea{max-width:none;padding:7px 10px;font-size:13px}
.dk-sw{gap:6px;flex-wrap:wrap}.dk-sw input[type=color]{width:40px;height:30px;padding:2px;border:1px solid var(--line-2);border-radius:8px;background:var(--card);cursor:pointer}
.dk-swb{width:24px;height:24px;padding:0;border:2px solid transparent;border-radius:50%;cursor:pointer}.dk-swb.on{border-color:var(--ink)}
.dk-more textarea{width:100%;min-height:58px;font:12px var(--mono);background:var(--card);color:var(--ink);border:1px solid var(--line-2);border-radius:var(--r-md);resize:vertical}
.dk-grid{display:grid;gap:6px;padding:6px;width:100%;max-width:560px;margin:12px 0 6px;background:var(--card-2);border:1px solid var(--line);border-radius:var(--r-md);user-select:none}.dk-grid.pt{max-width:300px}
.dk-cell{border:1px dashed var(--line);border-radius:8px}
.dk-gt{position:relative;display:flex;flex-direction:column;justify-content:space-between;gap:4px;min-width:0;min-height:0;overflow:hidden;padding:7px 8px;border:1px solid var(--line);border-radius:8px;background:var(--card);color:var(--ink);cursor:grab;touch-action:none}
.dk-gt.sel{outline:2px solid var(--accent);outline-offset:1px}.dk-gt.row{flex-direction:row;align-items:center;justify-content:flex-start;gap:6px;padding:2px 8px}.dk-gt.ic b{display:none}.dk-gt.drag{z-index:5;opacity:.85;cursor:grabbing;box-shadow:0 8px 20px rgba(0,0,0,.35)}
.dk-gt i{font:20px dkmdi, dkcbi;font-style:normal;line-height:1}.dk-chip{display:grid;place-items:center;flex:none;width:26px;height:26px;border-radius:50%}.dk-chip i{font-size:17px}.dk-chip.pl i{font-size:23px}.dk-gt.row .dk-chip{width:20px;height:20px}.dk-gt.row .dk-chip i{font-size:14px}.dk-gt i.tx{font:600 11px var(--mono)}
.dk-gt b{font-size:12px;font-weight:600;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.dk-rs{position:absolute;right:0;bottom:0;width:18px;height:18px;cursor:nwse-resize;touch-action:none;background:linear-gradient(135deg,transparent 55%,var(--mute) 55%);opacity:.7}
.dk-gt.msel{outline:2px dashed var(--accent);outline-offset:1px;background:var(--accent-soft)}
.dk-frame{border-radius:10px;outline:2px solid var(--accent);outline-offset:3px;pointer-events:none}
.dk-div{z-index:3;pointer-events:none}
.dk-band{z-index:4;border:1px dashed var(--accent);border-radius:8px;background:var(--accent-soft);pointer-events:none}
.dk-gbar{grid-template-columns:minmax(0,1fr) auto;margin-bottom:8px}
.dk-ghost{z-index:4;border:2px solid var(--ok);border-radius:8px;background:rgba(92,201,167,.15);pointer-events:none}.dk-ghost.bad{border-color:var(--err);background:rgba(229,83,75,.15)}
.dk-tray{display:flex;gap:6px;flex-wrap:wrap;margin:6px 0}.dk-tray .dk-gt{width:120px;height:60px}
.dk-save{position:sticky;bottom:0;display:flex;align-items:center;gap:12px;margin:18px -24px -22px;padding:12px 24px;background:var(--card);border-top:1px solid var(--line);border-radius:0 0 var(--r-lg) var(--r-lg)}
.dk-save .dk-msg{margin-right:auto;font:12px var(--mono);color:var(--dim)}
.dk-modal{position:fixed;inset:0;background:rgba(0,0,0,.55);display:none;align-items:flex-start;justify-content:center;z-index:90;padding:5vh 12px}
.dk-modal.show{display:flex}
.dk-sheet{background:var(--card);border:1px solid var(--line);border-radius:var(--r-lg);width:min(640px,100%);max-height:88vh;display:flex;flex-direction:column;box-shadow:0 20px 50px rgba(0,0,0,.4)}
.dk-head{padding:16px 18px;border-bottom:1px solid var(--line)}.dk-head input{max-width:none}
.dk-chips{display:flex;gap:6px;flex-wrap:wrap;margin-top:10px}.dk-chips .chip{cursor:pointer}.dk-chips .chip.on{border-color:var(--accent);background:var(--accent-soft);color:var(--ink)}
.dk-list{overflow-y:auto;padding:6px}
.dk-ent{display:grid;grid-template-columns:minmax(0,1fr) auto;gap:8px;padding:9px 12px;border-radius:var(--r-md);cursor:pointer}.dk-ent:hover{background:var(--card-2)}
.dk-ent b{display:block;font-weight:600;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}.dk-ent small{font:11px var(--mono);color:var(--dim)}.dk-ent .st{font:12px var(--mono);color:var(--mute);align-self:center}
.dk-empty{padding:22px;text-align:center;color:var(--dim);font-size:13px}
.dk-ic{cursor:pointer;border:0;padding:0}.dk-ic.mdi{font:22px dkmdi, dkcbi;line-height:1}
.dk-igrid{display:grid;grid-template-columns:repeat(auto-fill,minmax(86px,1fr));gap:6px;overflow-y:auto;padding:10px}
.dk-ibtn{display:flex;flex-direction:column;align-items:center;gap:6px;padding:10px 4px;border:1px solid transparent;border-radius:var(--r-md);background:none;color:var(--ink);cursor:pointer;min-width:0}
.dk-ibtn:hover{background:var(--card-2)}.dk-ibtn.on{border-color:var(--accent);background:var(--accent-soft)}
.dk-ibtn i{font:28px dkmdi, dkcbi;font-style:normal;line-height:1}.dk-ibtn small{font:10px var(--mono);color:var(--dim);max-width:100%;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.dk-tile.sel{cursor:default}.dk-tiles>.dk-tile:not(.sel){cursor:pointer}
@media(min-width:1600px){.content-inner:has(>#deckSection.active){max-width:1560px}
#deckSection.page.active{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));column-gap:18px}#deckSection>*{grid-column:1/-1}#dkPage>:not(.dk-split):not(.dk-pset){max-width:872px}
.dk-pset{display:grid;grid-template-columns:minmax(0,760px) minmax(0,1fr);gap:0 24px;align-items:start}
.dk-split{display:grid;grid-template-columns:minmax(0,760px) minmax(0,1fr);gap:24px;align-items:start;margin-top:12px}
.dk-left{position:sticky;top:calc(var(--topbar-h) + 12px)}.dk-left .dk-grid{margin-top:0;max-width:760px}}
@media(max-width:560px){.dk-tile{grid-template-columns:36px minmax(0,1fr)}.dk-tact{grid-column:1/-1}.dk-gbar{grid-template-columns:minmax(0,1fr)}.dk-gbar .dk-tact{justify-content:flex-start}.dk-save{margin:18px -16px -18px;padding:12px 16px}}
`;
  const st = document.createElement("style");
  st.textContent = CSS;
  document.head.appendChild(st);
  const sec = document.getElementById("deckSection");
  if (!sec) return;
  sec.innerHTML = `<div class="page-header"><h1 class="page-h1">Pages &amp; tiles</h1><p class="page-lede">What the deck shows. Changes apply on Save without a restart.</p></div>
<div class="note hidden" id="dkHaNote"><span class="note-k">Setup</span><span>Home Assistant is not connected. <a href="#" data-page="ha">Set it up</a> to add its lights, switches and sensors.</span></div>
<div class="card" id="dkPrnCard"><div class="card-head"><h2 class="card-title">Printers</h2><span class="tag" id="dkPrnTag">Bambu Lab</span></div>
<p class="field-hint">Source Printer LAN talks to the printer directly (no LAN mode needed): give its IP, serial and access code, stored only on the device. Source Home Assistant reads a printer already added to the Bambu Lab integration (ha-bambulab) - nothing else to enter. With a plug (an HA switch), the deck connects to the printer only while the plug is on. The save bar at the bottom stores the printers, their serial and code and the settings below.</p>
<div id="dkPrnBody">
<div id="dkPrn"></div><div class="dk-row"><button type="button" class="btn" id="dkPrnAdd">+ Add printer</button></div></div></div>
<div class="card" id="dkPagesCard"><div class="card-head"><h2 class="card-title">Editor</h2></div>
<div class="dk-tabs" id="dkTabs"></div><div id="dkPage"><p class="dk-empty">Loading, please wait...</p></div>
<div class="dk-save"><span class="dk-msg" id="dkMsg">No changes</span><button type="button" class="btn btn-accent" id="dkSave">Save to device</button></div></div>
<div class="card"><div class="card-head"><h2 class="card-title">Icons</h2><span class="tag" id="dkIcTag">-</span></div>
<p class="field-hint">Material Design Icons, the set Home Assistant uses (mdi:...). The font file (about 1.3 MB) is stored on the device; "Install" downloads it in this browser and sends it to the device. Without it the deck shows a few built-in symbols.</p>
<div class="dk-row" style="margin-top:10px"><button type="button" class="btn btn-accent" id="dkIcNet">Install MDI 7.4.47</button><button type="button" class="btn" id="dkIcFile">Upload .ttf file</button><input type="file" id="dkIcInput" accept=".ttf" hidden></div>
<div class="dk-status"><span class="dk-dot" id="dkIcDot"></span><span id="dkIcState">checking...</span></div>
<h3 class="card-title" style="margin-top:18px">Brand icons</h3>
<p class="field-hint">Custom Brand Icons (phu:) by elax46, installed from <a href="https://github.com/elax46/custom-brand-icons" target="_blank" rel="noopener">their GitHub</a>, not bundled. Needs a mounted microSD card. Enable it in <a href="#" data-page="maintenance">Maintenance &gt; microSD card</a>. You can also upload a .js subset from the upstream Icon Finder.</p>
<div class="dk-row" style="margin-top:10px"><button type="button" class="btn btn-accent" id="dkBrNet" disabled>Install latest from GitHub</button><button type="button" class="btn" id="dkBrFile" disabled>Upload .js files</button><button type="button" class="btn" id="dkBrRemove" disabled>Remove</button><input type="file" id="dkBrInput" accept=".js" multiple hidden></div>
<div class="dk-status"><span class="dk-dot" id="dkBrDot"></span><span id="dkBrState">checking...</span></div></div>`;
  const haSec = document.getElementById("haSection");
  if (haSec)
    haSec.innerHTML = `<div class="page-header"><h1 class="page-h1">Home Assistant</h1><p class="page-lede">The connection the entity tiles, scenes and printers use.</p></div>
<div class="card"><div class="card-head"><h2 class="card-title">Connection</h2><span class="tag" id="dkHaVer">-</span></div>
<div class="grid-2"><div class="field"><label class="field-label" for="dkHaUrl">Address</label><input type="text" id="dkHaUrl" placeholder="http://192.168.0.7:8123" autocomplete="off"></div>
<div class="field"><label class="field-label" for="dkHaToken">Long-lived access token</label><input type="password" id="dkHaToken" autocomplete="off" placeholder="paste the token"><p class="field-hint">HA profile, Security tab, Long-lived access tokens. Stored only on the device, never shown again.</p></div></div>
<div class="dk-row"><button type="button" class="btn btn-accent" id="dkHaSave">Save and connect</button><button type="button" class="btn" id="dkHaForget">Forget</button></div>
<div class="dk-status"><span class="dk-dot" id="dkHaDot"></span><span id="dkHaState">checking...</span></div><p class="maintenance-copy" style="margin:14px 0 0">The time can come from Home Assistant too: <a href="#" data-page="clock">Time</a>. Entities that wake the screen: <a href="#" data-page="light">Brightness &amp; sleep</a>.</p></div>`;
  document.body.insertAdjacentHTML(
    "beforeend",
    `<div class="dk-modal" id="dkPicker"><div class="dk-sheet"><div class="dk-head">
<div class="dk-row"><input type="text" id="dkQ" placeholder="Search, or type a full entity id" autocomplete="off" style="flex:1"><button type="button" class="btn" id="dkPickClose">Close</button></div>
<div class="dk-chips" id="dkDomains"></div>
<div class="dk-status"><span id="dkListInfo">-</span><button type="button" class="btn" id="dkListUpdate" style="margin-left:auto;padding:5px 10px">Update from HA</button></div></div>
<div class="dk-list" id="dkEnts"></div></div></div>
<div class="dk-modal" id="dkIcPick"><div class="dk-sheet"><div class="dk-head">
<div class="dk-row"><input type="text" id="dkIcQ" placeholder="Search icons, e.g. lamp, fan, thermometer" autocomplete="off" style="flex:1"><button type="button" class="btn" id="dkIcAuto">Automatic</button><button type="button" class="btn" id="dkIcNone">None</button><button type="button" class="btn" id="dkIcClose">Close</button></div>
<div class="dk-status"><span id="dkIcInfo">-</span></div></div>
<div class="dk-igrid" id="dkIcGrid"></div></div></div>`,
  );

  const $ = (id) => document.getElementById(id);
  const TOGGLE = [
    "light",
    "switch",
    "fan",
    "input_boolean",
    "lock",
    "cover",
    "media_player",
    "climate",
    "automation",
    "siren",
    "humidifier",
    "valve",
  ];
  const SENSOR = ["sensor", "binary_sensor", "weather", "sun", "person", "device_tracker", "zone"];
  /* Domains a slider tile can drive (brightness, position, speed, volume, value). */
  const SLIDER = ["light", "cover", "fan", "media_player", "input_number", "number"];
  const autoType = (d) =>
    d === "cover" ? "cover" : TOGGLE.includes(d) ? "toggle" : SENSOR.includes(d) ? "sensor" : "action";
  const DOMS = [
    ["", "All"],
    ["light", "Lights"],
    ["switch", "Switches"],
    ["fan", "Fans"],
    ["scene", "Scenes"],
    ["script", "Scripts"],
    ["lock", "Locks"],
    ["cover", "Covers"],
    ["media_player", "Media"],
    ["climate", "Climate"],
    ["button", "Buttons"],
    ["input_boolean", "Helpers"],
    ["automation", "Automations"],
    ["sensor", "Sensors"],
    ["binary_sensor", "Binary sensors"],
    ["camera", "Cameras"],
  ];
  const COL = {
    light: "#F6C56B",
    switch: "#5CC9A7",
    fan: "#5CC9A7",
    input_boolean: "#5CC9A7",
    scene: "#B3A6FF",
    script: "#B3A6FF",
    lock: "#9DB8FF",
    cover: "#9DB8FF",
  };
  /* Serial and code typed per printer object, until the Printers save bar stores them. */
  const prnSec = new WeakMap();
  let deck = null,
    headerOn = true /* the top bar, set on the General page */,
    cur = 0,
    ents = null,
    entMap = {},
    entsErr = "",
    domBefore = null,
    entsBusy = false,
    dirty = false,
    pickFor = -1,
    pickAuto = false,
    pickKeep = false,
    dom = "",
    pcm = [],
    ori = null,
    sel = -1,
    more = -1,
    /* The frame a tap selected while "More options" was open: the next tap on one of its tiles opens it again (#32). */
    moreFrame = null,
    selPage = null;
  /* Tiles selected together on the current page (the group bar), kept as objects so a reorder keeps them. */
  const msel = new Set();
  /* The tile picked in the preview: while it is the selected one, its row stands first, apart from the list
   (a view only, the order stays). */
  let picked = null,
    showPicked = false;
  const scrollToRow = (s) => {
    const row = document.querySelector(s);
    if (row) row.scrollIntoView({ block: "nearest", behavior: "smooth" });
  };
  /* The deck rejects a page past screen.maxTiles on save, hidden tiles included: say so now. */
  function tileRoom(q, n) {
    const m = scr.maxTiles || 24;
    if (q.tiles.length + n <= m) return true;
    alert("A page holds at most " + m + " tiles and " + (q.name || q.id) + " has " + q.tiles.length + ".");
    return false;
  }
  function addTile(p, t) {
    if (!tileRoom(p, 1)) return false;
    p.tiles.push(t);
    picked = t;
    showPicked = true;
    sel = p.tiles.length - 1;
    msel.clear();
  }
  const PAL = ["#3987E5", "#00A35C", "#D55181", "#C98500", "#199E70", "#D95926", "#9085E9", "#E66767"];
  /* The device's landscape screen and grid limits (older firmware: the 3.5" deck). */
  let scr = { w: 480, h: 320, gridMax: 6, grid: { landscape: [4, 3], portrait: [3, 4] } };
  async function loadPc() {
    try {
      const c = await api("/api/config");
      if (c.screen) scr = c.screen;
      pcm = (c.metrics || []).slice().sort((a, b) => a.id - b.id);
      pcs = c.pcs || [];
      DECK.metrics = c.deckMetrics || [];
      if (!ori && c.display) ori = c.display.rotation % 2 ? "landscape" : "portrait";
    } catch (e) {
      pcm = [];
      pcs = [];
    }
  }
  /* Known PCs (first = default); a metric tile's PC and its metric list. */
  let pcs = [];
  /* The deck's own readings: a metric tile with pc "@deck". */
  const DECK = { id: "@deck", name: "This deck", online: true, metrics: [] };
  const pcOf = (t) =>
    t.pc === DECK.id ? DECK : pcs.find((x) => x.id === (t.pc || "")) || (!t.pc && pcs[0]) || null;
  const mlist = (t) => {
    const p = pcOf(t);
    return p ? (p.metrics || []).slice().sort((a, b) => a.id - b.id) : pcm;
  };
  function pcSel(t, i) {
    const all = DECK.metrics.length ? pcs.concat(DECK) : pcs;
    if (all.length < 2 && !t.pc) return "";
    const cur = pcOf(t);
    return (
      '<select data-pc="' +
      i +
      '">' +
      all
        .map(
          (x) =>
            '<option value="' +
            esc(x.id) +
            '"' +
            (cur === x ? " selected" : "") +
            ">" +
            esc(x.name) +
            (x.online ? "" : " (offline)") +
            "</option>",
        )
        .join("") +
      (cur ? "" : "<option selected>Unknown PC</option>") +
      "</select>"
    );
  }
  function pcList() {
    if (!pcs.length || !window.snPc) return "";
    return (
      '<p class="field-hint">PCs: ' +
      pcs
        .map(
          (x, j) =>
            esc(x.name) +
            (j ? "" : " (default)") +
            " - " +
            (x.online ? "online" : "offline") +
            ' <a href="#" data-fpc="' +
            esc(x.id) +
            '">forget</a>',
        )
        .join(", ") +
      "</p>"
    );
  }
  function metricRow(t, i) {
    const ml = mlist(t),
      m = ml.find((x) => x.id === t.metric);
    const col = t.color || PAL[((t.metric || 1) - 1) % 8],
      cp = iconCp(t.icon);
    const opts =
      ml
        .map(
          (x) =>
            '<option value="' +
            x.id +
            '"' +
            (x.id === t.metric ? " selected" : "") +
            ">" +
            esc(x.name) +
            " (" +
            esc(x.value == null ? "--" : Math.round(x.value * 10) / 10) +
            " " +
            esc(x.unit) +
            ")</option>",
        )
        .join("") +
      (m
        ? ""
        : '<option value="' + t.metric + '" selected>#' + t.metric + " (not in the last packet)</option>");
    return (
      '<div class="dk-tile' +
      (i === sel ? " sel" : "") +
      '"><button type="button" class="dk-ic' +
      (cp ? " mdi" : "") +
      '" data-ic="' +
      i +
      '" title="' +
      esc(cp ? t.icon : "Choose an icon") +
      '" style="background:' +
      col +
      '">' +
      (cp ? String.fromCodePoint(cp) : "PC") +
      '</button><div class="dk-tmain"><input type="text" data-l="' +
      i +
      '" value="' +
      esc(t.label || "") +
      '" placeholder="' +
      esc(m ? m.name : "Metric") +
      '"><div class="dk-tsub">' +
      (pcOf(t) === DECK ? "Deck " : pcs.length > 1 && pcOf(t) ? esc(pcOf(t).name) + " " : "PC ") +
      "metric #" +
      t.metric +
      (m ? " - " + esc(m.value == null ? "--" : Math.round(m.value * 10) / 10) + " " + esc(m.unit) : "") +
      "</div></div>" +
      '<div class="dk-tact">' +
      pcSel(t, i) +
      '<select data-m="' +
      i +
      '">' +
      opts +
      '</select><select data-st="' +
      i +
      '">' +
      [
        ["number", "Number"],
        ["chart", "Chart"],
        ["bar", "Bar"],
        ["rows", "Rows"],
      ]
        .map(
          (o) =>
            '<option value="' +
            o[0] +
            '"' +
            ((t.style || "number") === o[0] ? " selected" : "") +
            ">" +
            o[1] +
            "</option>",
        )
        .join("") +
      "</select>" +
      sizeSel(t, i) +
      '<button type="button" class="btn' +
      (i === more ? " on" : "") +
      '" data-mo="' +
      i +
      '" title="More options">Edit</button><button type="button" class="btn" data-u="' +
      i +
      '" title="Move up">&#8593;</button><button type="button" class="btn" data-x="' +
      i +
      '" title="Remove">&#215;</button></div>' +
      (t.style === "rows" ? rowsField(t, i, ml) : "") +
      (i === more ? '<div class="dk-more">' + colorField(t, i) + whenField(t, i) + "</div>" : "") +
      "</div>"
    );
  }
  /* Rows style: up to four metrics with bars, up to three more in the line under them. */
  function rowsField(t, i, ml) {
    const sel = (kind, k, cur) =>
      '<select data-' +
      kind +
      '="' +
      i +
      ":" +
      k +
      '"><option value="">-</option>' +
      ml.map((x) => '<option value="' + x.id + '"' + (x.id === cur ? " selected" : "") + ">" + esc(x.name) + "</option>").join("") +
      "</select>";
    const rows = t.rows || [],
      det = t.detail || [];
    return (
      '<div class="dk-more"><div class="dk-row">Rows ' +
      [0, 1, 2, 3].map((k) => sel("mr", k, rows[k])).join("") +
      '</div><div class="dk-row">Line under them ' +
      [0, 1, 2].map((k) => sel("md", k, det[k])).join("") +
      "</div></div>"
    );
  }
  /* Rows a new rows tile starts with: the deck's default set, else a PC's first metrics. */
  function defaultRows(t) {
    const ml = mlist(t);
    if (pcOf(t) === DECK) return { rows: [2, 3, 4, 5], detail: [6, 7] };
    return { rows: ml.slice(0, 4).map((x) => x.id), detail: [] };
  }
  /* PC volume slider: the companion sets the master volume; a tap mutes. */
  const isPcVol = (t) => t.type === "slider" && t.control === "pc-volume";
  function pcVolRow(t, i) {
    const cp = tileCp(t);
    return (
      '<div class="dk-tile' +
      (i === sel ? " sel" : "") +
      '"><button type="button" class="dk-ic' +
      (cp ? " mdi" : "") +
      '" data-ic="' +
      i +
      '" title="' +
      esc(t.icon || "Choose an icon") +
      '" style="background:' +
      (t.color || "#7DB5FF") +
      '">' +
      (cp ? String.fromCodePoint(cp) : "PC") +
      '</button><div class="dk-tmain"><input type="text" data-l="' +
      i +
      '" value="' +
      esc(t.label || "") +
      '" placeholder="PC volume"><div class="dk-tsub">' +
      (pcs.length > 1 && pcOf(t) ? esc(pcOf(t).name) + " v" : "V") +
      "olume: drag sideways to set it, tap mutes</div></div>" +
      '<div class="dk-tact">' +
      (pcs.length > 1
        ? '<select data-vpc="' +
          i +
          '">' +
          pcs.map((x) => opt(x.id, x.name, pcOf(t) === x)).join("") +
          "</select>"
        : "") +
      sizeSel(t, i) +
      '<button type="button" class="btn' +
      (i === more ? " on" : "") +
      '" data-mo="' +
      i +
      '" title="More options">Edit</button><button type="button" class="btn" data-u="' +
      i +
      '" title="Move up">&#8593;</button><button type="button" class="btn" data-x="' +
      i +
      '" title="Remove">&#215;</button></div>' +
      (i === more ? '<div class="dk-more">' + colorField(t, i) + whenField(t, i) + "</div>" : "") +
      "</div>"
    );
  }
  /* "when" on a printer: key = tile index, "p" for the page or "g" for the selected tiles. */
  const whenKind = (w) => (!w ? "" : typeof w === "string" ? w : w.printer !== undefined ? "printer" : "entity");
  const prnWhenHtml = (w, key) =>
    '<div class="field">' +
    lbl("Printer") +
    '<select data-wpr="' +
    key +
    '">' +
    (deck.printers || []).map((x) => opt(x.id, x.name || x.id, x.id === w.printer)).join("") +
    ((deck.printers || []).length > 1 || w.printer === "*" ? opt("*", "Any printer", w.printer === "*") : "") +
    "</select></div>" +
    '<div class="field">' +
    lbl("While it") +
    '<div class="dk-row"><select data-wpst="' +
    key +
    '" style="width:auto">' +
    opt("on", "is on", w.state !== "printing") +
    opt("printing", "prints", w.state === "printing") +
    "</select>" +
    (w.state === "printing"
      ? '<span class="dk-tsub" style="margin:0 6px">+</span><input type="number" min="0" max="1440" data-wpi="' +
        key +
        '" value="' +
        (w.idle | 0) +
        '" style="width:80px"><span class="dk-tsub" style="margin:0 0 0 6px">min after</span>'
      : "") +
    "</div></div>";
  /* "when" on an entity: key = tile index or "g" for the selected tiles. */
  const entWhenHtml = (w, key) => {
    const s = String(w.state || ""),
      n = s[0] === "!";
    return (
      '<div class="field">' +
      lbl("Entity") +
      '<input type="text" data-we="' +
      key +
      '" value="' +
      esc(w.entity || "") +
      '" placeholder="switch.pc_power" spellcheck="false"></div>' +
      '<div class="field">' +
      lbl("State") +
      '<div class="dk-row"><select data-wn="' +
      key +
      '" style="width:auto">' +
      opt("", "is", !n) +
      opt("!", "is not", n) +
      '</select><input type="text" data-ws="' +
      key +
      '" value="' +
      esc(n ? s.slice(1) : s) +
      '" placeholder="on" spellcheck="false"></div></div>'
    );
  };
  /* Equal for equal conditions, whatever the order of their keys. */
  const whenKey = (w) => (w && typeof w === "object" ? JSON.stringify(w, Object.keys(w).sort()) : w || "");
  const onPrn = (x, id) => !!x.when && typeof x.when === "object" && x.when.printer === id;
  /* Every "when" choice, for pages, tiles and the group bar. PC_WHEN ones need a PC or its
   audio: printer tiles leave them out unless already set. "button" is for pages only. */
  const WHEN_OPTS = [
    ["", "Always"],
    ["pc-on", "Only while the PC is on"],
    ["pc-off", "Only while the PC is off"],
    ["sound-on", "Only while the PC plays sound"],
    ["sound-off", "Only while the PC is silent"],
    ["music-on", "Only while music plays"],
    ["music-off", "Only while no music plays"],
    ["entity", "Only while an entity is in a state"],
    ["printer", "Only while a printer is on or printing"],
    ["button", "Only when a Go to page tile opens it"],
  ];
  const PC_WHEN = /^(pc|sound|music)-/;
  const whenOpts = (cur, { page = false, noPc = false, printer = true } = {}) =>
    WHEN_OPTS.filter(
      ([v]) =>
        v === cur ||
        (v === "button" ? page : v === "printer" ? printer : !(noPc && PC_WHEN.test(v))),
    );
  /* A new condition of kind v: entity / printer pick the given ones. Undefined = Always. */
  const newWhen = (v, ent, prn) =>
    !v ? undefined : v === "entity" ? { entity: ent || "", state: "on" } : v === "printer" ? prnWhenNew(prn) : v;
  const prnWhenNew = (id) => ({ printer: id || ((deck.printers || [])[0] || {}).id || "", state: "printing", idle: 30 });
  /* A page can follow a condition too; "auto" slides to it when it appears. */
  function pageWhenField(p) {
    const w = p.when,
      k = whenKind(w);
    let h =
      '<div class="grid-2"><div class="field"><label class="field-label">Page shown</label><select id="dkPWh">' +
      whenOpts(k, { page: true })
        .map((o) => opt(o[0], o[1], k === o[0]))
        .join("") +
      "</select></div>";
    if (k === "printer") h += prnWhenHtml(w, "p");
    if (k === "entity") h += entWhenHtml(w, "p");
    h += "</div>";
    if (k === "button")
      h +=
        '<p class="field-hint">Left out of the swipes and the page dots. A Go to page tile slides to it, and it goes again once you leave it.</p>';
    else if (k)
      h +=
        '<label class="check-row standalone"><input type="checkbox" id="dkPAuto"' +
        (p.auto ? " checked" : "") +
        '><span class="check-box"></span><span class="check-text"><strong>Switch to it when it appears</strong><span class="ct-hint">The deck slides to this page when the condition starts to hold (the PC counts as on with its first packet), and back to the page shown before when it stops. A page that goes away while shown always hands over to another page first.</span></span></label>';
    return h;
  }
  /* Tile colours: a picker, presets, Auto = the key left out of deck.json. */
  const SW = [
    "#F6C56B",
    "#FFB35C",
    "#FF8A7A",
    "#E66767",
    "#D55181",
    "#B3A6FF",
    "#9085E9",
    "#7DB5FF",
    "#3987E5",
    "#5CC9A7",
    "#00A35C",
    "#C98500",
  ];
  const TXT = ["#FFFFFF", "#E6E8EC", "#1D2129"];
  const autoCol = (t) =>
    t.type === "metric" ? PAL[((t.metric || 1) - 1) % 8] : COL[domainOf(t.entity)] || "#7DB5FF";
  /* WCAG contrast against a dark tile (Midnight, Glass) and a light one (Daylight). */
  const lum = (h) => {
    const v = [1, 3, 5]
      .map((i) => parseInt(h.substr(i, 2), 16) / 255)
      .map((c) => (c <= 0.03928 ? c / 12.92 : Math.pow((c + 0.055) / 1.055, 2.4)));
    return 0.2126 * v[0] + 0.7152 * v[1] + 0.0722 * v[2];
  };
  const contrast = (a, b) => {
    const x = lum(a),
      y = lum(b);
    return (Math.max(x, y) + 0.05) / (Math.min(x, y) + 0.05);
  };
  function readHint(c) {
    if (!c) return "";
    const w = [];
    if (contrast(c, "#1A1D23") < 3) w.push("Midnight and Glass");
    if (contrast(c, "#FFFFFF") < 3) w.push("Daylight");
    return w.length ? "Hard to read on " + w.join(" and ") : "";
  }
  /* A field label with its hint behind "?": hover shows it, a click unfolds it. */
  function lbl(label, hint, warn) {
    return (
      '<label class="field-label">' +
      label +
      (hint ? '<button type="button" class="tip-btn" data-tg title="' + esc(hint) + '">?</button>' : "") +
      (warn ? '<span class="dk-warn">' + esc(warn) + "</span>" : "") +
      "</label>" +
      (hint ? '<p class="field-hint tip">' + esc(hint) + "</p>" : "")
    );
  }
  const secH = (name) => '<div class="dk-sec">' + name + "</div>";
  /* o: sw (swatches, default SW), warn (beside the label), extra (buttons before Auto). */
  /* "opacity" also offers No glass ("clear": true), which greys Background and Opacity. */
  const GREY = "opacity:.4;pointer-events:none",
    clearOn = (t) => !!t.clear && (document.getElementById("theme") || {}).value === "2";
  function colRow(t, i, k, label, auto, hint, o = {}) {
    const c = (t[k] || auto).toLowerCase(),
      on = (t[k] || "").toLowerCase();
    return (
      '<div class="field wide">' +
      lbl(label, hint, o.warn) +
      '<div class="dk-row dk-sw"' +
      (o.off ? ' style="' + GREY + '"' : "") +
      '><input type="color" data-co="' +
      i +
      '" data-ck="' +
      k +
      '" value="' +
      c +
      '" title="Any colour">' +
      (o.sw || SW)
        .map(
          (s) =>
            '<button type="button" class="dk-swb' +
            (on === s.toLowerCase() ? " on" : "") +
            '" data-cs="' +
            i +
            '" data-ck="' +
            k +
            '" data-v="' +
            s +
            '" style="background:' +
            s +
            '" title="' +
            s +
            '"></button>',
        )
        .join("") +
      (o.extra || "") +
      '<button type="button" class="btn' +
      (t[k] ? "" : " on") +
      '" data-ca="' +
      i +
      '" data-ck="' +
      k +
      '">Auto</button></div></div>'
    );
  }
  /* A titled group of fields. A wide one takes whole rows and lays its fields
   out in columns; a narrow one flows into the panel's grid field by field,
   its title (--t, drawn by CSS) over the first field, a blank line over the rest. */
  function grp(title, inner, wide) {
    if (wide) return '<div class="dk-grp wide">' + secH(title) + inner + "</div>";
    return '<div class="dk-grp flat" style="--t:&quot;' + title + '&quot;">' + inner + "</div>";
  }
  const canOn = (t) => !["metric", "sensor", "clock", "media", "viz", "cover", "weather", "printer"].includes(t.type);
  /* Colours, then the on state; icon colours sit with them, the icon's style in iconFields. */
  function colorField(t, i) {
    const tx = TXT.concat(SW),
      theme = "Auto uses the theme text colour.";
    if (t.type === "clock")
      return grp(
        "Colours",
        colRow(t, i, "color", "Time colour", "#E6E8EC", theme, { sw: tx, warn: readHint(t.color) }) +
          colRow(t, i, "textColor", "Date colour", "#E6E8EC", theme, { sw: tx, warn: readHint(t.textColor) }) +
          (t.style === "orbit" ? colRow(t, i, "chartColor", "Ring colour", "#5CC9A7", "Auto uses the theme accent.") : "") +
          lookOff(t, i),
        true,
      );
    if (t.type === "weather")
      return grp(
        "Colours",
        colRow(t, i, "color", "Rain chance", "#4FA3FF", "Colour of the rain chance in the forecast.", { sw: tx }) +
          colRow(t, i, "textColor", "Text colour", "#E6E8EC", theme, { sw: tx, warn: readHint(t.textColor) }) +
          lookOff(t, i),
        true,
      );
    if (t.type === "viz")
      return grp(
        "Colours",
        colRow(t, i, "color", "Colour", "#7DB5FF", "Bars or trace colour.", { sw: tx, warn: readHint(t.color) }) +
          lookOff(t, i),
        true,
      );
    const m = t.type === "metric",
      tg = t.type === "toggle";
    const what = m
      ? "the name, and the chart or bar line unless Chart colour is set"
      : tg
        ? "the icon, and the whole tile while it is on, unless they have their own colours"
        : t.type === "slider"
          ? "the icon and the level fill"
          : t.type === "cover"
            ? "the icon, the shade and a pressed button"
            : "the icon";
    let h = colRow(
      t,
      i,
      "color",
      m ? "Colour" : "Accent colour",
      autoCol(t),
      "Colours " + what + ". Auto picks it from the " + (m ? "metric" : "entity type") + ".",
    );
    if (m)
      h += colRow(
        t,
        i,
        "chartColor",
        "Chart colour",
        t.color || autoCol(t),
        "The chart or bar line. Auto follows Colour.",
      );
    if (iconTile(t))
      h += colRow(
        t,
        i,
        "iconColor",
        tg ? "Off icon colour" : "Icon colour",
        t.color || autoCol(t),
        "The icon" + (tg ? " while the tile is off" : "") + ". Auto follows Accent colour." + (tg ? "" : LIGHT_HINT(t)),
        { extra: tg ? "" : lightBtn(t, i) },
      );
    h +=
      colRow(
        t,
        i,
        "textColor",
        tg ? "Off text colour" : "Text colour",
        "#E6E8EC",
        (m ? "The value. " : "") + theme,
        { sw: tx, warn: readHint(t.textColor) },
      ) + lookOff(t, i);
    if (t.type === "cover")
      h += opRow(
        t,
        i,
        "fillOpacity",
        "Position fill",
        "",
        themeBg() === "#FFFFFF" ? 40 : 50,
        "How strongly the shade (the closed part of the cover, in Accent colour) shows. 0% hides it, so open and closed look the same. Auto = 50%, 40% in Daylight.",
      );
    return grp("Colours", h, true) + (canOn(t) ? grp("When on", lookOn(t, i), true) : "");
  }
  /* Tile look: background, on state and Glass opacity; Auto = the theme and Glass look settings. */
  const glassPct = (id, def) => {
    const e = document.getElementById(id);
    return e && e.value !== "" ? +e.value : def;
  };
  const CLEAR_HINT =
    " No glass: the picture shows sharp under it; a tint comes back only where auto text would not read.";
  function opRow(t, i, k, label, gid, def, hint) {
    const set = t[k] != null,
      v = set ? t[k] : glassPct(gid, def),
      cl = k === "opacity",
      off = cl && clearOn(t);
    return (
      '<div class="field wide">' +
      lbl(label, hint + (cl ? CLEAR_HINT : "")) +
      '<div class="dk-row"><div class="range-row" style="flex:1' +
      (off ? ";" + GREY : "") +
      '"><input type="range" min="0" max="100" step="5" data-op="' +
      i +
      '" data-ok="' +
      k +
      '" value="' +
      v +
      '"' +
      (off ? " disabled" : "") +
      '><span class="range-val">' +
      v +
      "%</span></div>" +
      '<button type="button" class="btn' +
      (set ? "" : " on") +
      '"' +
      (off ? ' style="' + GREY + '"' : "") +
      ' data-oa="' +
      i +
      '" data-ok="' +
      k +
      '">Auto</button>' +
      (cl ? '<button type="button" class="btn' + (off ? " on" : "") + '" data-oc="' + i + '">No glass</button>' : "") +
      "</div></div>"
    );
  }
  const themeBg = () => {
    const th = (document.getElementById("theme") || {}).value;
    return th === "1" ? "#FFFFFF" : th === "2" ? "#0B0E13" : "#1A1D23";
  };
  const themeText = () => ((document.getElementById("theme") || {}).value === "1" ? "#1D2129" : "#E6E8EC");
  function lookOff(t, i) {
    return (
      colRow(
        t,
        i,
        "bgColor",
        canOn(t) ? "Off background" : "Background",
        themeBg(),
        "The tile background" +
          (canOn(t) ? " while it is off" : "") +
          "; in Glass the tint of its glass, not used with No glass. Auto uses the theme.",
        { sw: ["#1A1D23", "#0B0E13", "#FFFFFF"].concat(SW), off: clearOn(t) },
      ) +
      opRow(
        t,
        i,
        "opacity",
        canOn(t) ? "Off opacity" : "Opacity",
        "glassTint",
        10,
        "Glass only: how much of the background colour covers the picture. Auto text may still darken it. Auto = Glass look.",
      )
    );
  }
  function lookOn(t, i) {
    let h = colRow(
      t,
      i,
      "onColor",
      "On background",
      t.color || autoCol(t),
      "The whole tile while it is on. Auto follows Accent colour.",
    );
    if (t.type === "toggle")
      h += colRow(
        t,
        i,
        "onIconColor",
        "On icon colour",
        t.iconStyle === "plain" || t.iconStyle === "large" ? t.onTextColor || "#221602" : t.iconColor || t.color || autoCol(t),
        "The icon while the tile is on. Auto keeps Off icon colour in a circle; without a circle the icon takes On text colour." +
          LIGHT_HINT(t),
        { extra: lightBtn(t, i) },
      );
    return (
      h +
      colRow(
        t,
        i,
        "onTextColor",
        "On text colour",
        "#221602",
        "Text while the tile is on. Auto picks dark text, or light text in Glass when the fill is faint or dark.",
        { sw: TXT.concat(["#221602"], SW), warn: readHint(t.onTextColor) },
      ) +
      opRow(
        t,
        i,
        "onOpacity",
        "On opacity",
        "glassOn",
        80,
        "Glass only: the On background fill. Below 50% the tile also gets an outline. Auto = Glass look.",
      )
    );
  }
  /* "Light": a light's icon takes its own colour from Home Assistant while on. */
  const LIGHT_HINT = (t) =>
    domainOf(t.entity) === "light"
      ? " Light: while the light is on, the icon shows its colour from Home Assistant, dimmer at low brightness; a light without a colour only dims."
      : "";
  const lightBtn = (t, i) =>
    domainOf(t.entity) === "light"
      ? '<button type="button" class="btn' + (t.lightIcon ? " on" : "") + '" data-li="' + i + '">Light</button>'
      : "";
  /* Icon: style and the on icon (buttons, switches, sliders, sensors). */
  function iconFields(t, i) {
    const textOk =
      ["action", "toggle", "slider"].includes(t.type) &&
      t.temps !== "stacked" &&
      !(t.presets && t.presets.length) &&
      !(t.climate && t.climate.big && domainOf(t.entity) === "climate");
    const large =
      (t.type === "sensor" && t.style !== "chart" && !t.rows && !(isHttpSensor(t) && t.detail)) ||
      (["action", "toggle", "slider"].includes(t.type) && !(t.presets && t.presets.length) && t.temps !== "stacked");
    let h =
      '<div class="field">' +
      lbl(
        "Icon style",
        "Without a circle the icon fills its place. No icon leaves its corner empty." +
          (textOk ? " Name only, centred puts the name in the middle of the tile, as large as it fits, with the state under it." : "") +
          (large
            ? " Large puts a big icon left of the name and the reading or state where the tile has room; on a smaller tile a button, switch or slider keeps the big icon in its corner, a sensor the normal layout."
            : ""),
      ) +
      '<select data-is="' +
      i +
      '">' +
      opt("", "In a circle", t.icon !== "none" && t.iconStyle !== "plain" && t.iconStyle !== "large") +
      opt("plain", "No circle", t.icon !== "none" && t.iconStyle === "plain") +
      (large || t.iconStyle === "large" ? opt("large", "Large", t.icon !== "none" && t.iconStyle === "large") : "") +
      opt("noicon", "No icon", t.icon === "none" && t.iconStyle !== "text") +
      (textOk || t.iconStyle === "text" ? opt("text", "Name only, centred", t.iconStyle === "text") : "") +
      "</select></div>";
    if (t.type === "toggle") {
      const cp = iconCp(t.onIcon);
      h +=
        '<div class="field">' +
        lbl("On icon", "The icon while the tile is on. Same = the tile's own icon.") +
        '<div class="dk-row"><button type="button" class="btn dk-oib" data-oi="' +
        i +
        '">' +
        (cp ? "<i>" + String.fromCodePoint(cp) + "</i>" + esc(t.onIcon) : t.onIcon ? esc(t.onIcon) : "Same") +
        "</button>" +
        (t.onIcon ? '<button type="button" class="btn" data-oia="' + i + '">Same</button>' : "") +
        "</div></div>";
    }
    return grp("Icon", h);
  }
  /* Tiles with an icon chip: icon style and icon colours apply. */
  const iconTile = (t) =>
    ["action", "toggle", "slider", "sensor", "cover", "agent"].includes(t.type) && !isPcVol(t);
  /* The clock tile: no entity or actions, just its size and colours. */
  /* Bambu printers: deck.printers is saved with the deck; serial and code go
   straight to the device and are never read back. */
  /* "temp" is a portal group: the tile stores nozzle / bed / chamber (PTEMP). */
  const PSHOW = [
    ["hero", "Progress"],
    ["temp", "Temperature"],
    ["fan", "Fan"],
    ["filament", "Filament"],
    ["layer", "Layer"],
    ["light", "Light"],
    ["ams", "AMS unit"],
    ["ams_climate", "AMS climate"],
    ["slots", "All slots"],
    ["summary", "Summary"],
  ];
  const PTEMP = [
    ["nozzle", "Nozzle (right / only)"],
    ["nozzle_left", "Left nozzle"],
    ["nozzle_auto", "Active nozzle"],
    ["bed", "Bed"],
    ["chamber", "Chamber"],
  ];
  const isTempShow = (s) => s === "nozzle" || s === "bed" || s === "chamber";
  const prnTemp = (t) =>
    t.show === "nozzle" && (t.nozzle === "left" || t.nozzle === "auto") ? "nozzle_" + t.nozzle : t.show;
  const PFAN = [
    ["part", "Part"],
    ["aux", "Aux (left)"],
    ["chamber", "Chamber"],
    ["heatbreak", "Heatbreak"],
    ["exhaust", "Exhaust (LAN)"],
    ["aux_right", "Right aux (LAN)"],
  ];
  const PVIEW = [
    ["humidity", "Humidity"],
    ["temp", "Temperature"],
    ["drying", "Drying"],
  ];
  let prnStat = {};
  let haPrn = null; /* printers in HA's Bambu Lab integration, null = not asked yet */
  let haPrnErr = "";
  /* Default device names are "<model>_<serial>": show the model, plus the serial's end when two match. */
  function haPrnLabel(p, list) {
    if (!p.model || p.name !== p.model + "_" + p.serial) return p.name;
    return list.filter((q) => q.model === p.model).length > 1 ? p.model + " " + p.serial.slice(-4) : p.model;
  }
  async function loadHaPrinters() {
    haPrn = [];
    haPrnErr = "Looking in Home Assistant...";
    renderPrinters();
    try {
      haPrn = (await api("/api/printers/ha")).printers || [];
      haPrnErr = haPrn.length ? "" : "No Bambu Lab printers in Home Assistant";
    } catch (e) {
      haPrnErr = e.message;
    }
    renderPrinters();
  }
  const prnName = (id) => {
    const d = (deck.printers || []).find((x) => x.id === id);
    return d ? d.name || d.id : id;
  };
  function prnTileName(t) {
    const s = isTempShow(t.show)
      ? PTEMP.find((x) => x[0] === prnTemp(t))
      : PSHOW.find((x) => x[0] === (t.show || "hero"));
    const fan = t.show === "fan" ? PFAN.find((x) => x[0] === (t.fan || "part")) : null;
    const view = t.show === "ams_climate" ? PVIEW.find((x) => x[0] === (t.view || "humidity")) : null;
    return (
      prnName(t.printer) +
      " " +
      (s ? s[1] : "") +
      (fan ? " " + fan[1] : "") +
      (view ? " " + (t.unit === 0 ? "Auto" : t.unit || 1) + " " + view[1] : "")
    );
  }
  function printerRow(t, i) {
    const ps = deck.printers || [];
    return (
      '<div class="dk-tile' +
      (i === sel ? " sel" : "") +
      '"><div class="dk-ic" style="background:#F5B83D">3D</div><div class="dk-tmain"><b>Printer</b><div class="dk-row" style="margin-top:4px"><select data-pt="' +
      i +
      '">' +
      ps.map((d) => opt(d.id, d.name || d.id, d.id === t.printer)).join("") +
      '</select><select data-psh="' +
      i +
      '">' +
      PSHOW.map(([v, l]) => opt(v, l, (isTempShow(t.show) ? "temp" : t.show || "hero") === v)).join("") +
      "</select>" +
      (isTempShow(t.show)
        ? '<select data-ptemp="' +
          i +
          '">' +
          PTEMP.map(([v, l]) => opt(v, l, prnTemp(t) === v)).join("") +
          "</select>"
        : "") +
      (t.show === "ams" || t.show === "ams_climate"
        ? '<select data-pau="' +
          i +
          '"' +
          (t.show === "ams_climate"
            ? ' title="Auto shows the unit that is drying (several take turns every minute), else the most humid one."'
            : "") +
          ">" +
          (t.show === "ams_climate" ? opt(0, "Auto", t.unit === 0) : "") +
          [1, 2, 3, 4, 5, 6].map((n) => opt(n, "Unit " + n, (t.unit ?? 1) === n)).join("") +
          "</select>"
        : "") +
      (t.show === "ams_climate"
        ? '<select data-pav="' +
          i +
          '">' +
          PVIEW.map(([v, l]) => opt(v, l, (t.view || "humidity") === v)).join("") +
          "</select>"
        : "") +
      (t.show === "fan"
        ? '<select data-pfan="' +
          i +
          '" title="Exhaust and right aux come from printers over LAN only (H2C, X2D, H3C); Home Assistant does not report them.">' +
          PFAN.map(([v, l]) => opt(v, l, (t.fan || "part") === v)).join("") +
          "</select>"
        : "") +
      "</div></div>" +
      '<div class="dk-tact">' +
      sizeSel(t, i) +
      '<button type="button" class="btn' +
      (i === more ? " on" : "") +
      '" data-mo="' +
      i +
      '" title="More options">Edit</button><button type="button" class="btn" data-u="' +
      i +
      '" title="Move up">&#8593;</button><button type="button" class="btn" data-x="' +
      i +
      '" title="Remove">&#215;</button></div>' +
      (i === more
        ? '<div class="dk-more">' +
          (t.show === "ams_climate" && t.view !== "drying"
            ? '<label class="check-row standalone" title="While the unit dries, the tile shows the drying time left and its progress instead."><input type="checkbox" data-pdry="' +
              i +
              '"' +
              (t.drying !== false ? " checked" : "") +
              '><span class="check-box"></span><span class="check-text"><strong>Show drying while it dries</strong></span></label>'
            : "") +
          grp("Colours", lookOff(t, i), true) +
          whenField(t, i) +
          "</div>"
        : "") +
      "</div>"
    );
  }
  function prnLine(d, s) {
    if (d.source === "ha" && !d.serial) return "Pick the printer in Home Assistant";
    if (!s.secret) return "Serial and access code not saved";
    if (!s.powered) return d.plug ? "Off (plug off)" : "Off";
    return (
      (s.link || "") +
      (s.err ? " - " + s.err : "") +
      (s.state ? " - " + s.state.toLowerCase() : "") +
      (s.state === "RUNNING" ? " " + s.progress + "%" : "")
    );
  }
  /* Setup guide for a printer with no page or tile yet: details, connection, then its page. */
  const prnUsed = (id) =>
    deck.pages.some((p) => p.printerPage === id || p.tiles.some((t) => t.type === "printer" && t.printer === id));
  /* How each printer connects as the device has it; its status is about that, not unsaved edits. */
  let prnSaved = {};
  const prnKey = (d) => [d.source || "lan", d.ip || "", d.serial || ""].join("|");
  function notePrnSaved(ps) {
    prnSaved = {};
    (ps || []).forEach((d) => (prnSaved[d.id] = prnKey(d)));
  }
  function prnGuide(d, s) {
    if (prnUsed(d.id)) return 0;
    const ha = d.source === "ha",
      sec = prnSec.get(d) || {};
    let n, t;
    if (!prnStat[d.id] || !s.secret || prnSaved[d.id] !== prnKey(d)) {
      n = 1;
      t = (ha ? d.serial : d.ip && (s.secret || (sec.s && sec.c)))
        ? 'Press "Save printer settings" at the bottom of the page to connect it.'
        : ha
          ? "Pick the printer in Home Assistant."
          : "Enter its IP address, serial and access code.";
    } else if (s.link !== "online" || !s.state) {
      n = 2;
      t = !s.powered
        ? "The printer is off: it connects once " + (d.plug ? "its plug is on." : "it is powered.")
        : s.link === "failed"
          ? "No connection" +
            (s.err ? " (" + s.err + ")" : "") +
            (ha ? ". Check the printer in Home Assistant." : ". Check the IP address, serial and access code.")
          : "Waiting for the printer to report...";
    } else {
      n = 3;
      t = "Online. Create its page to show it on the deck.";
    }
    return { n: n, html: '<div class="note wide" style="margin:0"><span class="note-k">Step ' + n + " of 3</span><span>" + esc(t) + "</span></div>" };
  }
  async function printersStatus() {
    if (!prnOn()) return;
    try {
      const r = await api("/api/printers");
      prnStat = {};
      (r.printers || []).forEach((s) => (prnStat[s.id] = s));
      renderPrinters();
    } catch (e) {}
  }
  /* The card's tag: printer count and how many are online. */
  function prnTag() {
    const ps = deck.printers || [];
    const on = ps.filter((d) => (prnStat[d.id] || {}).link === "online").length;
    $("dkPrnTag").textContent = ps.length
      ? ps.length + " printer" + (ps.length > 1 ? "s" : "") + ", " + on + " online"
      : "Bambu Lab";
  }
  function renderPrinters() {
    const el = $("dkPrn");
    if (!el) return;
    $("dkPrnCard").classList.toggle("hidden", !prnOn());
    const ps = deck.printers || [];
    prnTag();
    /* MAX_PRINTERS in deck_config.h: the device refuses a deck with more. */
    $("dkPrnAdd").disabled = ps.length >= 2;
    $("dkPrnAdd").title = ps.length >= 2 ? "Two printers at most" : "";
    if (
      ps.some(
        (d, i) =>
          document.activeElement &&
          document.activeElement.closest &&
          document.activeElement.closest('[data-prb="' + i + '"]'),
      )
    )
      return;
    el.innerHTML =
      ps
        .map((d, i) => {
          const s = prnStat[d.id] || {};
          const ha = d.source === "ha",
            g = prnGuide(d, s);
          if (ha && haPrn === null) setTimeout(loadHaPrinters);
          const haList = (haPrn || []).slice();
          if (d.serial && !haList.some((p) => p.serial === d.serial))
            haList.unshift({ serial: d.serial, name: d.serial, model: "" });
          return (
            '<div class="dk-more" data-prb="' +
            i +
            '" style="margin-bottom:10px">' +
            (g ? g.html : "") +
            '<div class="field"><label class="field-label">Source</label><select data-prsrc="' +
            i +
            '">' +
            opt("lan", "Printer LAN", !ha) +
            opt("ha", "Home Assistant", ha) +
            "</select></div>" +
            (ha
              ? '<div class="field"><label class="field-label">Printer in Home Assistant</label><div class="dk-row" style="flex-wrap:nowrap"><select style="flex:1;min-width:0" data-prha="' +
                i +
                '"><option value="">' +
                (haList.length ? "Pick a printer" : "None found") +
                "</option>" +
                haList.map((p) => opt(p.serial, haPrnLabel(p, haList), p.serial === d.serial)).join("") +
                '</select><button type="button" class="btn" data-prhf="1">Refresh</button></div>' +
                (haPrnErr ? '<p class="field-hint">' + esc(haPrnErr) + "</p>" : "") +
                "</div>"
              : "") +
            [
              ["id", "Id (letters, digits, _)", "h2c"],
              ["name", "Name", "H2C"],
              ...(ha ? [] : [["ip", "IP address", "192.168.0.54"]]),
              ["plug", "Plug (HA switch, optional)", "switch.printer_plug"],
              ["energy", "Energy meter (HA sensor, kWh, optional)", "sensor.printer_energy_total"],
            ]
              .map(
                ([k, l, ph]) =>
                  '<div class="field"><label class="field-label">' +
                  l +
                  '</label><input type="text" data-pr="' +
                  i +
                  '" data-prk="' +
                  k +
                  '" value="' +
                  esc(d[k] || "") +
                  '" placeholder="' +
                  ph +
                  '" spellcheck="false"></div>',
              )
              .join("") +
            (ha
              ? ""
              : '<div class="field"><label class="field-label">Serial</label><input type="text" data-prsec="' +
                i +
                '" data-prsk="s" placeholder="' +
                (s.secret ? "saved - leave empty to keep" : "printer serial number") +
                '" autocomplete="off" spellcheck="false"></div>' +
                '<div class="field"><label class="field-label">Access code</label><input type="password" data-prsec="' +
                i +
                '" data-prsk="c" placeholder="' +
                (s.secret ? "saved - leave empty to keep" : "LAN access code") +
                '" autocomplete="off"></div>') +
            '<div class="field wide"><div class="dk-row">' +
            '<button type="button" class="btn' +
            (g && g.n === 3 ? " btn-accent" : "") +
            '" data-prp="' +
            i +
            '">Create printer page</button><button type="button" class="btn btn-danger" data-prx="' +
            i +
            '">Remove</button></div><div class="dk-status"><span class="dk-dot ' +
            (s.link === "online" ? "ok" : s.link === "failed" ? "err" : s.powered ? "busy" : "") +
            '"></span><span>' +
            esc(prnLine(d, s)) +
            "</span></div></div></div>"
          );
        })
        .join("") || '<p class="dk-empty">No printers yet.</p>';
    el.querySelectorAll("[data-pr]").forEach(
      (x) =>
        (x.onchange = () => {
          const d = ps[+x.dataset.pr],
            k = x.dataset.prk,
            v = x.value.trim();
          if (k === "id" && v !== d.id) {
            deck.pages.forEach((p) => {
              if (p.printerPage === d.id) p.printerPage = v;
              if (onPrn(p, d.id)) p.when.printer = v;
              p.tiles.forEach((t) => {
                if (onPrn(t, d.id)) t.when.printer = v;
                if (t.type === "printer" && t.printer === d.id) t.printer = v;
              });
            });
          }
          if (v || k === "id") d[k] = v;
          else delete d[k];
          setDirty(true);
          renderPage();
        }),
    );
    el.querySelectorAll("[data-prsrc]").forEach(
      (x) =>
        (x.onchange = () => {
          const d = ps[+x.dataset.prsrc];
          if (x.value === "ha") d.source = "ha";
          else {
            delete d.source;
            delete d.serial;
          }
          setDirty(true);
          x.blur(); /* renderPrinters skips a block that has the focus */
          renderPrinters();
        }),
    );
    el.querySelectorAll("[data-prha]").forEach(
      (x) =>
        (x.onchange = () => {
          const d = ps[+x.dataset.prha],
            p = (haPrn || []).find((q) => q.serial === x.value);
          if (x.value) d.serial = x.value;
          else delete d.serial;
          if (p && p.model && (!d.name || /^Printer \d+$/.test(d.name))) d.name = p.model;
          setDirty(true);
          x.blur();
          renderPrinters();
          renderPage();
        }),
    );
    el.querySelectorAll("[data-prhf]").forEach(
      (b) =>
        (b.onclick = () => {
          b.blur();
          loadHaPrinters();
        }),
    );
    /* Typed serial and code live in prnSec: the status poll rebuilds this list every 3 s. */
    el.querySelectorAll("[data-prsec]").forEach((x) => {
      const d = ps[+x.dataset.prsec],
        k = x.dataset.prsk;
      x.value = (prnSec.get(d) || {})[k] || "";
      x.oninput = () => {
        const v = prnSec.get(d) || {};
        v[k] = x.value.trim();
        prnSec.set(d, v);
        if (window.snSaveBarUpdate) window.snSaveBarUpdate();
      };
    });
    el.querySelectorAll("[data-prp]").forEach(
      (b) =>
        (b.onclick = () => {
          const d = ps[+b.dataset.prp],
            s = prnStat[d.id] || {};
          // The page is built from the printer's report: nozzles, chamber and AMS units.
          if (s.link !== "online" || !s.state) {
            alert(
              (d.name || d.id) +
                " has not reported yet, so the page cannot know its nozzles, chamber and AMS units. Wait until it shows online with a state, then try again.",
            );
            return;
          }
          const add = printerPage(d, s);
          if (deck.pages.length + add.length > MAX_PAGES)
            return alert(
              "The deck holds at most " + MAX_PAGES + " pages and " + (d.name || d.id) + " needs " + add.length +
                (add.length > 1 ? " (with its AMS page)" : "") + ". Delete a page first.",
            );
          deck.pages.push(...add);
          cur = pages().length - add.length;
          setDirty(true);
          render();
        }),
    );
    el.querySelectorAll("[data-prx]").forEach(
      (b) =>
        (b.onclick = () => {
          const d = ps[+b.dataset.prx];
          if (!confirm("Remove " + (d.name || d.id) + " and its printer tiles?")) return;
          deck.printers = ps.filter((x) => x !== d);
          if (!deck.printers.length) delete deck.printers;
          deck.pages.forEach((p) => {
            if (p.printerPage === d.id) delete p.printerPage;
            if (onPrn(p, d.id)) {
              delete p.when;
              delete p.auto;
            }
            /* "Any printer" goes with the last printer. */
            if (!deck.printers && onPrn(p, "*")) {
              delete p.when;
              delete p.auto;
            }
            p.tiles = p.tiles.filter((t) => !(t.type === "printer" && t.printer === d.id));
            p.tiles.forEach((t) => {
              if (onPrn(t, d.id) || (!deck.printers && onPrn(t, "*"))) delete t.when;
            });
          });
          setDirty(true);
          render();
        }),
    );
  }
  /* Progress and temperatures, with an AMS page stacked below. Tiles are placed in
     order on a 4-column landscape and a 2-column portrait grid. */
  function printerPage(d, s) {
    const id = d.id,
      u = Date.now().toString(36).slice(-4);
    const t = (show, w, ex, h) =>
      Object.assign(
        { id: show + ((ex && (ex.nozzle || ex.unit)) || "") + u, type: "printer", printer: id, show: show, pos: {}, w: w, h: h || 1 },
        ex || {},
      );
    /* First free spot, row by row; returns the rows used. flat: every tile one row high. */
    const place = (tiles, ori, cols, flat) => {
      const used = [];
      const free = (x, y, w, h) => {
        for (let j = y; j < y + h; j++) for (let i = x; i < x + w; i++) if (used[j] && used[j][i]) return false;
        return true;
      };
      let rows = 0;
      tiles.forEach((tl) => {
        const w = Math.min(tl.w, cols),
          h = flat ? 1 : tl.h;
        let x = 0,
          y = 0;
        for (; ; y++) {
          for (x = 0; x + w <= cols && !free(x, y, w, h); x++);
          if (x + w <= cols) break;
        }
        for (let j = y; j < y + h; j++) for (let i = x; i < x + w; i++) (used[j] = used[j] || [])[i] = true;
        tl.pos[ori] = { x: x, y: y, w: w, h: h };
        rows = Math.max(rows, y + h);
      });
      return rows;
    };
    /* Past the board's grid the last tiles would be hidden: tall tiles go one row high. */
    const fit = (tiles, ori, cols) => {
      const rows = place(tiles, ori, cols);
      return rows > scr.gridMax ? place(tiles, ori, cols, true) : rows;
    };
    const page = (tiles) => {
      const rows = { landscape: fit(tiles, "landscape", 4), portrait: fit(tiles, "portrait", 2) };
      tiles.forEach((tl) => {
        delete tl.w;
        delete tl.h;
      });
      return { landscape: { cols: 4, rows: rows.landscape }, portrait: { cols: 2, rows: rows.portrait } };
    };
    const tiles = [t("hero", 4)];
    if (s.dual)
      tiles.push(
        t("nozzle", 1, { nozzle: "left" }),
        t("nozzle", 1),
        t("bed", 1),
        t("chamber", 1),
        t("filament", 2),
        t("layer", 1),
        t("light", 1),
      );
    else if (s.chamber) tiles.push(t("nozzle", 1), t("bed", 1), t("chamber", 1), t("layer", 1), t("filament", 3), t("light", 1));
    else tiles.push(t("nozzle", 1), t("bed", 1), t("layer", 1), t("light", 1), t("filament", 4));
    let pid = "prn_" + id,
      n = 2;
    while (deck.pages.some((p) => p.id === pid || p.id === pid + "_ams")) pid = "prn_" + id + "_" + n++;
    /* AMS HT 1x1, a four-slot AMS 2x1, the nine-slot AMS 3H 2x2. */
    const ams = [],
      count = Math.max(0, Math.min(6, Math.floor(+s.ams) || 0));
    for (let i = 0; i < count; i++) {
      const slots = (s.slots || [])[i] || 4;
      ams.push(t("ams", slots === 1 ? 1 : 2, { unit: i + 1 }, slots > 4 ? 2 : 1));
    }
    const own = () => ({ group: pid, printerPage: id, when: { printer: id, state: "on" } });
    return [{ id: pid, name: d.name || id, ...own(), layouts: page(tiles), tiles: tiles }].concat(
      count
        ? [{ id: pid + "_ams", name: (d.name || id) + " AMS", ...own(), layouts: page(ams), tiles: ams }]
        : [],
    );
  }
  function clockRow(t, i) {
    return (
      '<div class="dk-tile' +
      (i === sel ? " sel" : "") +
      '"><div class="dk-ic" style="background:' +
      (t.color || "#E6E8EC") +
      '">12</div><div class="dk-tmain"><b>Clock</b><div class="dk-tsub">Time and date (24h and time zone from Time settings)</div></div>' +
      '<div class="dk-tact"><select data-cd="' +
      i +
      '" style="width:auto" title="Small tiles leave the date out unless Always">' +
      opt("", "Date if it fits", t.date !== "always") +
      opt("always", "Date always", t.date === "always") +
      "</select>" +
      '<select data-cl="' +
      i +
      '" style="width:auto" title="Roll: digits roll in. Orbit: a comet runs round the tile once a minute. Falling blocks: block digits over a self-playing block game. Breakout: a ball knocks the changing digit apart. Rocks: a little ship shoots it. These three need 2x1 or bigger.">' +
      opt("", "Classic", !t.style) +
      opt("roll", "Roll", t.style === "roll") +
      opt("orbit", "Orbit", t.style === "orbit" && t.ring !== "tick") +
      opt("orbit-tick", "Orbit, ticking", t.style === "orbit" && t.ring === "tick") +
      opt("blocks", "Falling blocks", t.style === "blocks") +
      opt("breakout", "Breakout", t.style === "breakout") +
      opt("rocks", "Rocks", t.style === "rocks") +
      "</select>" +
      sizeSel(t, i) +
      '<button type="button" class="btn' +
      (i === more ? " on" : "") +
      '" data-mo="' +
      i +
      '" title="More options">Edit</button><button type="button" class="btn" data-u="' +
      i +
      '" title="Move up">&#8593;</button><button type="button" class="btn" data-x="' +
      i +
      '" title="Remove">&#215;</button></div>' +
      (i === more
        ? '<div class="dk-more">' + grp("Show", skyChecks(t, i), true) + colorField(t, i) + whenField(t, i) + "</div>"
        : "") +
      "</div>"
    );
  }
  /* Sunrise and sunset, and the moon's phase, on clock and weather tiles where there is room. */
  function skyChecks(t, i) {
    const box = (k, label, hint) =>
      '<label class="check-row standalone" title="' +
      hint +
      '"><input type="checkbox" data-sky="' +
      i +
      '" data-sk="' +
      k +
      '"' +
      (t[k] ? " checked" : "") +
      '><span class="check-box"></span><span class="check-text"><strong>' +
      label +
      "</strong></span></label>";
    return (
      box(
        "sun",
        "Sunrise and sunset",
        "Sunrise and sunset of the day at the weather place (set on a weather tile). Small tiles leave them out.",
      ) +
      box(
        "moon",
        "Moon phase",
        t.type === "clock"
          ? "The moon as it is tonight, after the date. Left out when the date is."
          : "The moon as it is tonight and how much of it is lit. Small tiles leave it out.",
      )
    );
  }
  /* Weather from Open-Meteo or an HA weather entity: one place and source for the deck
     (deck.weather), the rest per tile. */
  function wxPlace() {
    const w = deck.weather;
    if (w && w.entity) return "Home Assistant: " + ((entMap[w.entity] || {}).name || w.entity);
    if (!w || (!w.lat && !w.lon)) return "No place set yet: open More options";
    return (w.name ? w.name + " " : "") + "(" + (+w.lat).toFixed(2) + ", " + (+w.lon).toFixed(2) + ")";
  }
  function wxSources(w) {
    const ids = (ents || []).filter((e) => e.id.startsWith("weather.")).map((e) => e.id);
    if (w.entity && !ids.includes(w.entity)) ids.unshift(w.entity);
    return (
      opt("", "Open-Meteo", !w.entity) +
      ids.map((id) => opt(id, "Home Assistant: " + ((entMap[id] || {}).name || id), w.entity === id)).join("")
    );
  }
  function wxField(t, i) {
    const w = deck.weather || {};
    return grp(
      "Place and look",
      '<div class="field">' +
        lbl(
          "Source",
          "Where every weather tile gets its weather. Open-Meteo needs only the place. A Home Assistant weather entity shows the same forecast as your dashboard, refreshed every 10 minutes; the place then only sets sunrise, sunset, the moon and the sky. Values the entity does not give are left out. The button updates the list of entities.",
        ) +
        '<div class="dk-row" style="flex-wrap:nowrap"><select id="dkWxSrc" style="flex:1;min-width:0">' +
        wxSources(w) +
        '</select><button type="button" class="btn" id="dkWxEnts" title="Update the entity list from Home Assistant">&#8635;</button></div></div>' +
        /* Every field its own grid cell: Units follows Longitude and wraps only when there is no room. */
        '<div class="field"><label class="field-label" for="dkWxCity">Place</label><div class="dk-row" style="flex-wrap:nowrap"><input type="text" id="dkWxCity" placeholder="City name" value="' +
        esc(w.name || "") +
        '" style="flex:1;min-width:0"><button type="button" class="btn" id="dkWxFind">Find</button>' +
        (w.entity
          ? '<button type="button" class="btn" id="dkWxHome" title="Take the place from Home Assistant\'s home zone">Home</button>'
          : "") +
        "</div></div>" +
        '<div class="field"><label class="field-label" for="dkWxLat">Latitude</label><input type="number" id="dkWxLat" step="0.0001" min="-90" max="90" value="' +
        (w.lat || "") +
        '"></div><div class="field"><label class="field-label" for="dkWxLon">Longitude</label><input type="number" id="dkWxLon" step="0.0001" min="-180" max="180" value="' +
        (w.lon || "") +
        '"></div><div class="field"><label class="field-label" for="dkWxUnits">Units</label><select id="dkWxUnits">' +
        opt("metric", "\u00B0C, km/h", w.units !== "imperial") +
        opt("imperial", "\u00B0F, mph", w.units === "imperial") +
        "</select></div>" +
        '<p class="field-hint wide" id="dkWxMsg">' +
        (w.entity
          ? "Forecast from Home Assistant. The place sets sunrise, sunset, the moon and the sky."
          : "One place for every weather tile. Forecast by Open-Meteo, no account needed.") +
        "</p>" +
        '<label class="check-row standalone" title="The icons move: sun rays, drifting clouds, falling rain and snow."><input type="checkbox" id="dkWxAnim"' +
        (t.animate === false ? "" : " checked") +
        '><span class="check-box"></span><span class="check-text"><strong>Animated icons</strong></span></label>' +
        skyChecks(t, i) +
        [
          ["feels", "Feels like"],
          ["humidity", "Humidity"],
          ["wind", "Wind"],
        ]
          .map(
            ([k, label]) =>
              '<label class="check-row standalone" title="Shown beside the temperature where there is room. When not every line fits, sunrise and sunset, the moon, feels like and wind are kept first."><input type="checkbox" data-wxe="' +
              k +
              '"' +
              (t[k] === false ? "" : " checked") +
              '><span class="check-box"></span><span class="check-text"><strong>' +
              label +
              "</strong></span></label>",
          )
          .join("") +
        '<div class="field">' +
        lbl("Forecast days", "How many of the next days the forecast shows. Fewer days get larger text and icons.") +
        '<select id="dkWxDays">' +
        opt("", "As many as fit", !t.days) +
        [2, 3, 4, 5, 6].map((n) => opt(String(n), n + " days", t.days === n)).join("") +
        '</select></div><div class="field">' +
        lbl("Days and hours", "A tap on the tile flips between the next days and the next hours. It can flip back to this tile's view after a while, or keep turning by itself.") +
        '<select id="dkWxFlip">' +
        opt("", "Flip on a tap", !t.flipBack && !t.flipEvery) +
        /* A hand-set time joins the list, so the select shows what the tile does. */
        [...new Set([10, 30, 60, t.flipEvery ? 0 : t.flipBack || 0])]
          .filter(Boolean)
          .map((s) => opt("b" + s, "Back after " + s + " s", !t.flipEvery && t.flipBack === s))
          .join("") +
        [...new Set([10, 30, 60, t.flipEvery || 0])]
          .filter(Boolean)
          .map((s) => opt("e" + s, "Turn every " + s + " s", t.flipEvery === s))
          .join("") +
        '</select></div><div class="field">' +
        lbl("Forecast layout", "Rows put each day on its own line, with a bar from its low to its high where there is room. Columns put the days side by side. Auto picks rows on narrow or very tall tiles and columns on the rest.") +
        '<select id="dkWxLayout">' +
        opt("", "Auto", !t.layout) +
        opt("rows", "Rows", t.layout === "rows") +
        opt("columns", "Columns", t.layout === "columns") +
        "</select></div>" +
        '<label class="check-row standalone" title="The day\'s high and low on one line (5\u00B0/0\u00B0) under each day, so the icons get the freed line. Columns too narrow for it keep them one under the other."><input type="checkbox" id="dkWxHiLo"' +
        (t.hiLo === "inline" ? " checked" : "") +
        '><span class="check-box"></span><span class="check-text"><strong>High / low on one line</strong></span></label>',
      true,
    );
  }
  function weatherRow(t, i) {
    const fc = t.forecast || "days";
    return (
      '<div class="dk-tile' +
      (i === sel ? " sel" : "") +
      '"><div class="dk-ic" style="background:' +
      (t.color || "#4FA3FF") +
      '">\u00B0</div><div class="dk-tmain"><b>Weather</b><div class="dk-tsub">' +
      esc(wxPlace()) +
      "</div></div>" +
      '<div class="dk-tact"><select data-wf="' +
      i +
      '" style="width:auto" title="Shown when the tile has room; a tap on the tile flips days and hours">' +
      opt("days", "Next days", fc === "days") +
      opt("hours", "Next hours", fc === "hours") +
      opt("none", "No forecast", fc === "none") +
      "</select>" +
      sizeSel(t, i) +
      '<button type="button" class="btn' +
      (i === more ? " on" : "") +
      '" data-mo="' +
      i +
      '" title="More options">Edit</button><button type="button" class="btn" data-u="' +
      i +
      '" title="Move up">&#8593;</button><button type="button" class="btn" data-x="' +
      i +
      '" title="Remove">&#215;</button></div>' +
      (i === more ? '<div class="dk-more">' + wxField(t, i) + colorField(t, i) + whenField(t, i) + "</div>" : "") +
      "</div>"
    );
  }
  /* Audio visualizer: spectrum bars or a scope, fed by the companion's audio stream. */
  /* AI Agent tile: a tap starts or ends a conversation (AI Agent page). */
  function agentRow(t, i) {
    const cp = iconCp(t.icon) || iconCp("mdi:robot-outline");
    return (
      '<div class="dk-tile' +
      (i === sel ? " sel" : "") +
      '"><button type="button" class="dk-ic' +
      (cp ? " mdi" : "") +
      '" data-ic="' +
      i +
      '" title="' +
      esc(t.icon || "automatic: follows the conversation") +
      '" style="background:' +
      (t.color || "#B388FF") +
      '">' +
      (cp ? String.fromCodePoint(cp) : "AI") +
      '</button><div class="dk-tmain"><input type="text" data-l="' +
      i +
      '" value="' +
      esc(t.label === "" ? " " : t.label || "") +
      '" placeholder="AI Agent"><div class="dk-tsub">Tap to talk, tap again to end the conversation</div></div>' +
      '<div class="dk-tact">' +
      sizeSel(t, i) +
      '<button type="button" class="btn' +
      (i === more ? " on" : "") +
      '" data-mo="' +
      i +
      '" title="More options">Edit</button><button type="button" class="btn" data-u="' +
      i +
      '" title="Move up">&#8593;</button><button type="button" class="btn" data-x="' +
      i +
      '" title="Remove">&#215;</button></div>' +
      (i === more ? '<div class="dk-more">' + colorField(t, i) + whenField(t, i) + "</div>" : "") +
      "</div>"
    );
  }
  function vizRow(t, i) {
    const scope = t.style === "scope";
    return (
      '<div class="dk-tile' +
      (i === sel ? " sel" : "") +
      '"><div class="dk-ic" style="background:' +
      (t.color || "#7DB5FF") +
      '">' +
      (scope ? "~" : "EQ") +
      '</div><div class="dk-tmain"><b>' +
      (scope ? "Oscilloscope" : "Visualizer") +
      '</b><div class="dk-tsub">What the PC plays (needs audio streaming in the companion)</div></div>' +
      '<div class="dk-tact"><select data-vs="' +
      i +
      '" style="width:auto">' +
      opt("bars", "Bars", !scope) +
      opt("scope", "Scope", scope) +
      "</select>" +
      sizeSel(t, i) +
      '<button type="button" class="btn' +
      (i === more ? " on" : "") +
      '" data-mo="' +
      i +
      '" title="More options">Edit</button><button type="button" class="btn" data-u="' +
      i +
      '" title="Move up">&#8593;</button><button type="button" class="btn" data-x="' +
      i +
      '" title="Remove">&#215;</button></div>' +
      (i === more ? '<div class="dk-more">' + colorField(t, i) + whenField(t, i) + "</div>" : "") +
      "</div>"
    );
  }
  /* Now playing source: a PC (companion), a Home Assistant media player (#6),
     or auto: whichever of the two plays. */
  function mediaSrcSel(t, i) {
    const cur = pcOf(t),
      auto = !!(t.entity && t.auto);
    let o = pcs.length
      ? pcs
          .map((x) => opt("pc:" + x.id, "PC: " + x.name + (x.online ? "" : " (offline)"), !t.entity && cur === x))
          .join("")
      : opt("pc:", "PC (companion)", !t.entity);
    if (!t.entity && t.pc && !cur) o += opt("pc:" + t.pc, "Unknown PC", true);
    o += opt("ha", "Home Assistant player", !!t.entity && !auto);
    o += pcs.length
      ? pcs.map((x) => opt("auto:" + x.id, "Auto: PC " + x.name + " or HA player", auto && cur === x)).join("")
      : opt("auto:", "Auto: PC or HA player", auto);
    if (auto && t.pc && !cur) o += opt("auto:" + t.pc, "Auto: unknown PC or HA player", true);
    return (
      '<select data-ms="' +
      i +
      '">' +
      o +
      "</select>" +
      (t.entity
        ? '<button type="button" class="btn" data-e="' +
          i +
          '">' +
          esc((entMap[t.entity] || {}).name || t.entity) +
          "</button>"
        : "")
    );
  }
  /* A BluOS player (Bluesound, NAD) behind the HA player: its queue, shuffle,
     repeat and love/ban come straight from it. */
  function bluosField(t, i) {
    if (!t.entity) return "";
    let h =
      '<div class="field">' +
      lbl(
        "BluOS player",
        "Address of a Bluesound or other BluOS player, for example 192.168.0.64. The cover opens the player card; with this address it also shows the play queue, shuffle, repeat and love/ban.",
      ) +
      '<input type="text" data-bl="' +
      i +
      '" value="' +
      esc(t.bluos || "") +
      '" placeholder="192.168.0.64" spellcheck="false"></div>';
    if (t.bluos)
      h +=
        '<div class="field">' +
        lbl(
          "Knob on this tile",
          "Browse the queue: turning a knob that follows this tile opens the player card and moves through the queue, a press plays the track. While the card is open the first knob browses and the second sets the volume.",
        ) +
        '<select data-bk="' +
        i +
        '">' +
        opt("", "Volume", t.knob !== "tracks") +
        opt("tracks", "Browse the queue", t.knob === "tracks") +
        "</select></div>";
    return grp("BluOS", h);
  }
  function mediaRow(t, i) {
    return (
      '<div class="dk-tile' +
      (i === sel ? " sel" : "") +
      '"><div class="dk-ic" style="background:' +
      (t.color || "#E6E8EC") +
      '">' +
      (t.entity ? (t.auto ? "A" : "HA") : "PC") +
      '</div><div class="dk-tmain"><b>Now playing</b><div class="dk-tsub">' +
      (t.entity
        ? t.auto
          ? "The PC or " + esc(t.entity) + ", whichever plays (the PC when both do)"
          : "Track and playback controls from " + esc(t.entity)
        : "Cover, track and playback controls") +
      "</div></div>" +
      '<div class="dk-tact">' +
      mediaSrcSel(t, i) +
      sizeSel(t, i) +
      '<button type="button" class="btn' +
      (i === more ? " on" : "") +
      '" data-mo="' +
      i +
      '" title="More options">Edit</button><button type="button" class="btn" data-u="' +
      i +
      '" title="Move up">&#8593;</button><button type="button" class="btn" data-x="' +
      i +
      '" title="Remove">&#215;</button></div>' +
      (i === more ? '<div class="dk-more">' + colorField(t, i) + bluosField(t, i) + whenField(t, i) + "</div>" : "") +
      "</div>"
    );
  }
  const opt = (v, l, on) =>
    '<option value="' + esc(v) + '"' + (on ? " selected" : "") + ">" + esc(l) + "</option>";
  const isHttpSensor = (t) => t.type === "sensor" && !!t.http;
  const isHttp = (t) => !!(t.tap && t.tap.action === "http");
  const isPcCmd = (t) => !!(t.tap && t.tap.action === "pc");
  /* PC commands: [cmd, label, icon]; the last three ask on the device by default. */
  const PCCMD = [
    ["media_play_pause", "Play / pause", "play-pause"],
    ["media_next", "Next track", "skip-next"],
    ["media_prev", "Previous track", "skip-previous"],
    ["media_stop", "Stop", "stop"],
    ["volume_up", "Volume up", "volume-plus"],
    ["volume_down", "Volume down", "volume-minus"],
    ["volume_mute", "Mute", "volume-mute"],
    ["lock", "Lock", "lock"],
    ["sleep", "Sleep", "power-sleep"],
    ["restart", "Restart", "restart"],
    ["shutdown", "Shut down", "power"],
    ["hotkey", "Hotkey", "keyboard"],
  ];
  const RISKY = ["sleep", "restart", "shutdown"];
  function pcCmdSet(t, cmd) {
    const c = PCCMD.find((x) => x[0] === cmd) || PCCMD[0];
    const old = PCCMD.find((x) => x[0] === (t.tap && t.tap.cmd));
    t.tap = Object.assign(
      { action: "pc", cmd: c[0] },
      t.tap && t.tap.pc ? { pc: t.tap.pc } : {},
      c[0] === "hotkey" ? { keys: (t.tap && t.tap.keys) || "ctrl+shift+m" } : {},
    );
    if (!t.label || (old && t.label === old[1])) t.label = c[1];
    if (!t.icon || (old && t.icon === "mdi:" + old[2])) t.icon = "mdi:" + c[2];
    if (RISKY.includes(c[0])) t.confirm = "always";
    else if (old && RISKY.includes(old[0]) && t.confirm === "always") delete t.confirm;
  }
  const pageName = (id) => {
    const q = pages().find((x) => x.id === id);
    return q ? q.name || q.id : id;
  };
  /* What a tap or hold does, for the tile row. */
  function actText(a) {
    if (a.action === "page") return "open page " + pageName(a.page);
    if (a.action === "more-info") return "open its card";
    if (a.action === "http") return "HTTP " + (a.method || "GET") + " " + (a.url || "");
    if (a.action === "pc") return "PC " + (PCCMD.find((c) => c[0] === a.cmd) || [0, a.cmd])[1];
    if (a.action === "call-service") return "service " + a.domain + "." + a.service;
    return a.action === "none" ? "nothing" : a.action || "";
  }
  /* Labels and icons the editor set itself; a user's own stay when the action changes. */
  const PAGE_ICON = "mdi:chevron-right";
  const autoLabel = (t) =>
    !t.label || t.label === "HTTP" || t.label === "Button" || t.label === "Screensaver" || PCCMD.some((c) => c[1] === t.label) || pages().some((q) => (q.name || q.id) === t.label);
  const autoIcon = (t) =>
    !t.icon || t.icon === "mdi:web" || t.icon === PAGE_ICON || PCCMD.some((c) => "mdi:" + c[2] === t.icon);
  function pageAuto(t) {
    if (t.entity || !t.tap || t.tap.action !== "page") return;
    if (autoLabel(t)) t.label = pageName(t.tap.page);
    if (autoIcon(t)) t.icon = PAGE_ICON;
  }
  const tapName = (a) =>
    a.action === "page"
      ? "Open page " + a.page
      : a.action === "call-service"
        ? "Service " + a.domain + "." + a.service
        : a.action;
  const hdrText = (h) =>
    Object.keys(h || {})
      .map((k) => k + ": " + h[k])
      .join("\n");
  /* Tap and hold choices for Home Assistant tiles (#8); none set = the type's default. */
  const HA_ACTS = [
    ["toggle", "Toggle"],
    ["more-info", "Open its card"],
    ["page", "Go to page"],
    ["none", "Nothing"],
  ];
  function tapDefault(t) {
    const d = domainOf(t.entity);
    if (t.type === "sensor" || d === "input_number" || d === "number") return "Open its card";
    if (t.type === "toggle" && d === "climate") return "Open its card";
    if (d === "camera") return "Open its card";
    if (t.type === "cover") return "Open or close, stop while moving";
    return "Toggle";
  }
  function setAct(t, key, v) {
    if (!v) delete t[key];
    else if (v === "page") {
      const ps = pages(),
        to = ps.find((q, j) => j !== cur) || ps[cur];
      t[key] = { action: "page", page: to.id };
    } else t[key] = { action: v };
  }
  function pageField(t, i, key) {
    return (
      '<div class="field">' +
      lbl("Page") +
      '<select data-apg="' +
      i +
      '" data-akey="' +
      key +
      '">' +
      pages()
        .map((q) => opt(q.id, q.name || q.id, q.id === t[key].page))
        .join("") +
      "</select></div>"
    );
  }
  function actField(t, i, key, def) {
    const a = t[key] || {},
      v = t[key] ? a.action || "" : "",
      list = HA_ACTS.filter(
        (x) => !(x[0] === "toggle" && t.type === "sensor") && (t.entity || (x[0] !== "toggle" && x[0] !== "more-info")),
      ),
      known = !t[key] || list.some((x) => x[0] === v);
    return (
      '<div class="field">' +
      lbl(key === "tap" ? "On tap" : "On hold") +
      '<select data-act="' +
      i +
      '" data-akey="' +
      key +
      '">' +
      opt("", "Default: " + def, !t[key]) +
      list.map((x) => opt(x[0], x[1], known && v === x[0])).join("") +
      (known ? "" : opt("keep", tapName(a), true)) +
      "</select></div>" +
      (v === "page" ? pageField(t, i, key) : "")
    );
  }
  /* A tile's "more options": sensor, action, icon, colours, on state, visibility. */
  function moreRow(t, i) {
    let h = "";
    if (t.type === "sensor") {
      h +=
        '<div class="field">' +
        lbl("Style") +
        '<select data-st="' +
        i +
        '">' +
        opt("number", "Number", t.style !== "chart") +
        opt("chart", "Chart", t.style === "chart") +
        "</select></div>" +
        '<div class="field">' +
        lbl("Show as", "Duration turns a number in s, min, h or d into 1h 49m.") +
        '<select data-fm="' +
        i +
        '">' +
        opt("", "Value", t.format !== "duration") +
        opt("duration", "Duration (s, min, h, d)", t.format === "duration") +
        "</select></div>" +
        '<div class="field">' +
        lbl("Decimals", "Auto shows one decimal, two below 1.") +
        '<select data-dp="' +
        i +
        '">' +
        opt("", "Auto", t.decimals == null) +
        [0, 1, 2, 3].map((n) => opt(String(n), String(n), t.decimals === n)).join("") +
        "</select></div>";
      if (t.style === "chart" && !isHttpSensor(t))
        h +=
          '<div class="field">' +
          lbl(
            "History hours",
            "Defaults to 24 h; longer periods take longer to load from Home Assistant (a chatty sensor over a week can take many seconds).",
          ) +
          '<input type="number" min="1" max="168" step="1" data-sh="' +
          i +
          '" value="' +
          esc(t.hours == null ? 24 : t.hours) +
          '"></div>';
      [
        ["warn", "Warn at"],
        ["crit", "Critical at"],
      ].forEach(([k, label]) => {
        h +=
          '<div class="field">' +
          lbl(
            label,
            isHttpSensor(t) ? "" : "Thresholds use the sensor unit; Critical lower than Warn = low is bad.",
          ) +
          '<input type="number" step="any" data-th="' +
          i +
          '" data-tk="' +
          k +
          '" value="' +
          esc(t[k] == null ? "" : t[k]) +
          '" placeholder="Unset"></div>';
      });
      if (!(t.rows && t.rows.length))
      h +=
        '<div class="field">' +
        lbl(
          "Icon colour",
          "Follows thresholds: the icon turns amber or red with the reading. From Home Assistant: the entity's icon_color attribute (#RRGGBB), set by a template sensor.",
        ) +
        '<select data-il="' +
        i +
        '">' +
        opt("", "Own colour", !t.iconLevel && !t.iconFromHa) +
        opt("level", "Follows thresholds", !!t.iconLevel) +
        opt("ha", "From Home Assistant", !t.iconLevel && !!t.iconFromHa) +
        "</select></div>" +
        colRow(
          t,
          i,
          "okColor",
          "OK colour",
          "#5cc9a7",
          "With Warn or Critical set: the reading, and an icon that follows thresholds, while neither is reached. Auto keeps the normal colours.",
        );
    }
    const sensorPart = h;
    let wideAct = false;
    h = "";
    if (t.type === "action" || isHttpSensor(t)) {
      const tp = t.tap || {},
        k = isHttp(t)
          ? "http"
          : !t.tap
            ? ""
            : HA_ACTS.some((a) => a[0] === tp.action) || tp.action === "screensaver"
              ? tp.action
              : "keep";
      const kk = isPcCmd(t) ? "pc" : k;
      h +=
        '<div class="field">' +
        lbl("On tap") +
        '<select data-ak="' +
        i +
        '">' +
        opt("", isHttpSensor(t) ? "None" : "Home Assistant entity", kk === "") +
        (isHttpSensor(t) ? "" : HA_ACTS.map((a) => opt(a[0], a[1], kk === a[0])).join("")) +
        opt("http", "HTTP request", kk === "http") +
        opt("pc", "PC command", kk === "pc") +
        (isHttpSensor(t) ? "" : opt("screensaver", "Start screensaver", kk === "screensaver")) +
        (kk === "keep" ? opt("keep", tapName(tp), true) : "") +
        "</select></div>";
      if (kk === "page") h += pageField(t, i, "tap");
      if (t.type === "action") {
        const en = t.entity && entMap[t.entity];
        const ha = kk === "" || kk === "toggle" || kk === "more-info";
        h +=
          '<div class="field">' +
          lbl("Entity", ha ? "" : "Optional with this action.") +
          '<div class="dk-row" style="margin:0;flex-wrap:nowrap"><span class="dk-tsub" style="margin:0;flex:1">' +
          esc(t.entity ? (en && en.name ? en.name + " (" + t.entity + ")" : t.entity) : "None") +
          '</span><button type="button" class="btn" data-ep="' +
          i +
          '">Choose</button>' +
          (t.entity ? '<button type="button" class="btn" data-ex="' + i + '" title="Remove">&#215;</button>' : "") +
          "</div></div>";
      }
      if (kk === "pc") {
        wideAct = true;
        const tg = pcs.find((x) => x.id === (tp.pc || "")) || (!tp.pc && pcs[0]);
        h +=
          '<div class="field">' +
          lbl("Command", "Sleep, Restart and Shut down ask on the device before they run.") +
          '<select data-pcc="' +
          i +
          '">' +
          PCCMD.map((c) => opt(c[0], c[1], tp.cmd === c[0])).join("") +
          "</select></div>";
        if (tp.cmd === "hotkey")
          h +=
            '<div class="field">' +
            lbl(
              "Keys",
              "Joined with +, up to 5: ctrl, shift, alt, win, a-z, 0-9, f1-f24, space, enter, tab, esc, backspace, delete, insert, home, end, pageup, pagedown, up, down, left, right, printscreen. The PC gets them in its focused window.",
            ) +
            '<input type="text" data-pck="' +
            i +
            '" value="' +
            esc(tp.keys || "") +
            '" placeholder="ctrl+shift+m" spellcheck="false"></div>';
        h +=
          '<div class="field">' +
          lbl(
            "PC",
            tg && tg.paired
              ? "Paired with " + tg.name + "."
              : 'Pair the PC first: TouchDeck Companion, Device page, "Pair for control".',
            tg && tg.paired ? "" : "Not paired",
          ) +
          '<select data-pcp="' +
          i +
          '">' +
          opt("", "Default PC" + (pcs[0] ? " (" + pcs[0].name + ")" : ""), !tp.pc) +
          pcs.map((x) => opt(x.id, x.name + (x.paired ? "" : " - not paired"), tp.pc === x.id)).join("") +
          "</select></div>";
      }
      if (k === "http") {
        wideAct = true;
        const body =
          typeof tp.body === "object" && tp.body !== null ? JSON.stringify(tp.body) : tp.body || "";
        h +=
          '<div class="field">' +
          lbl("Method") +
          '<select data-hm="' +
          i +
          '">' +
          ["GET", "POST", "PUT", "PATCH", "DELETE"]
            .map((m) => opt(m, m, (tp.method || "GET") === m))
            .join("") +
          "</select></div>" +
          '<div class="field wide">' +
          lbl("URL") +
          '<input type="text" data-hu="' +
          i +
          '" value="' +
          esc(tp.url || "") +
          '" placeholder="http://192.168.0.50/cm?cmnd=Power%20Toggle" spellcheck="false">' +
          '<p class="field-hint" style="margin:4px 0 0">Plain http on the local network. The request is stored in the deck configuration, which anyone on your network can read through this portal: avoid putting important passwords in it.</p></div>' +
          '<div class="field">' +
          lbl("Body (optional)", "A body that starts with { or [ goes out as application/json, other text as text/plain.") +
          '<textarea data-hb="' +
          i +
          '" spellcheck="false">' +
          esc(body) +
          "</textarea></div>" +
          '<div class="field">' +
          lbl("Headers", "One per line, as Name: value.") +
          '<textarea data-hh="' +
          i +
          '" spellcheck="false" placeholder="Authorization: Bearer ...">' +
          esc(hdrText(tp.headers)) +
          "</textarea></div>" +
          '<div class="field">' +
          lbl("Content type", "Automatic: application/json for a JSON body, else text/plain.") +
          '<input type="text" data-hc="' +
          i +
          '" value="' +
          esc(tp.contentType || "") +
          '" placeholder="automatic" spellcheck="false"></div>' +
          '<div class="field wide"><div class="dk-row"><button type="button" class="btn" data-ht="' +
          i +
          '">Test</button><span class="dk-tsub" id="dkHt' +
          i +
          '" style="margin:0;white-space:normal;flex:1">Sends the request from the device and shows the answer.</span></div></div>';
      }
    } else if (!isHttpSensor(t)) {
      h += actField(t, i, "tap", tapDefault(t));
    }
    if ((t.entity || t.type === "action") && !isHttpSensor(t))
      h += actField(t, i, "hold", t.entity ? "Open its card" : "Nothing");
    const cf = t.confirm || "";
    h +=
      '<div class="field">' +
      lbl(
        "Confirm on the device",
        "With the PIN (Security page) nothing on the tile works without it, its card and slider included; once entered the tile stays open for 30 s after its last use. While no PIN is set it asks before every action. Another tile with the same entity is not locked.",
      ) +
      '<select data-cf="' +
      i +
      '">' +
      [
        ["", "No"],
        ["off", "Before turning off"],
        ["always", "Before every action"],
        ["pin", "With the PIN"],
      ]
        .map((o) => opt(o[0], o[1], cf === o[0]))
        .join("") +
      "</select></div>";
    return (
      '<div class="dk-more">' +
      (sensorPart ? grp("Sensor", sensorPart, true) : "") +
      grp(t.type === "sensor" ? "Tap" : "Action", h, wideAct) +
      (presetTile(t) ? presetField(t, i) : "") +
      (climateTile(t) ? climateField(t, i) : "") +
      (climTile(t) ? climField(t, i) : "") +
      (cameraTile(t) ? cameraField(t, i) : "") +
      whenField(t, i) +
      iconFields(t, i) +
      colorField(t, i) +
      "</div>"
    );
  }
  /* Light presets: up to 4 round keys on the tile and its card, each a colour or a white shade. */
  const presetTile = (t) => (t.type === "toggle" || t.type === "slider") && domainOf(t.entity) === "light";
  /* Approximate colour of a white shade, the same fit the deck uses for the key. */
  function kelvinHex(k) {
    const t = k / 100,
      c = (v) => Math.max(0, Math.min(255, Math.round(v)));
    const r = t <= 66 ? 255 : 329.698727446 * Math.pow(t - 60, -0.1332047592),
      g = t <= 66 ? 99.4708025861 * Math.log(t) - 161.1195681661 : 288.1221695283 * Math.pow(t - 60, -0.0755148492),
      b = t >= 66 ? 255 : t <= 19 ? 0 : 138.5177312231 * Math.log(t - 10) - 305.0447927307;
    return "#" + [r, g, b].map((v) => c(v).toString(16).padStart(2, "0")).join("").toUpperCase();
  }
  const WHITES = [
    [2200, "Candle 2200 K"],
    [2700, "Warm 2700 K"],
    [3000, "Soft 3000 K"],
    [4000, "Neutral 4000 K"],
    [5000, "Daylight 5000 K"],
    [6500, "Cool 6500 K"],
  ];
  function presetField(t, i) {
    const ps = t.presets || [];
    let h = "";
    ps.forEach((p, j) => {
      const white = p.kelvin != null,
        k = p.kelvin || 2700,
        ks = WHITES.some((w) => w[0] === k) ? WHITES : WHITES.concat([[k, k + " K"]]);
      h +=
        '<div class="dk-row dk-sw" style="margin-bottom:6px;flex-wrap:nowrap"><span class="dk-swb" style="background:' +
        (white ? kelvinHex(k) : p.color || "#FF8800") +
        ';cursor:default;flex:none"></span><select data-lpk="' +
        i +
        '" data-lpj="' +
        j +
        '" style="width:auto">' +
        opt("color", "Colour", !white) +
        opt("kelvin", "White", white) +
        "</select>" +
        (white
          ? '<select data-lpkv="' +
            i +
            '" data-lpj="' +
            j +
            '" style="width:auto">' +
            ks.map((w) => opt(w[0], w[1], w[0] === k)).join("") +
            "</select>"
          : '<input type="color" data-lpc="' +
            i +
            '" data-lpj="' +
            j +
            '" value="' +
            (p.color || "#FF8800").toLowerCase() +
            '" title="Colour">') +
        '<button type="button" class="btn" data-lpx="' +
        i +
        '" data-lpj="' +
        j +
        '" title="Remove">&#215;</button></div>';
    });
    if (ps.length < 4)
      h +=
        '<button type="button" class="btn" data-lpa="' +
        i +
        '">+ Add preset</button>';
    return grp(
      "Presets",
      '<div class="field wide">' +
        lbl(
          "Light presets",
          "Round keys on the tile and on its card: a tap turns the light on in that colour or white shade, a ring marks the one it shows now. Small tiles have no room for them; a slider tile also sets brightness by dragging.",
        ) +
        h +
        "</div>",
      true,
    );
  }
  /* Climate tiles (#18): the temperatures after the mode, and which mode chips the card offers. */
  const climateTile = (t) => ["toggle", "action", "sensor"].includes(t.type) && domainOf(t.entity) === "climate";
  function climateField(t, i) {
    const tp = t.temps || "target";
    /* A chart tile draws its own value: only the card's modes apply there. */
    const temps =
      t.type === "sensor" && t.style === "chart"
        ? ""
        : '<div class="field">' +
          lbl("Temperatures on the tile", "After the mode, for example Heat 21\u00B0 \u2022 19.5\u00B0: the set one, then the room's.") +
          '<select data-ctp="' +
          i +
          '">' +
          [
            ["target", "Set temperature"],
            ["current", "Room temperature"],
            ["both", "Both"],
            ...(t.type === "sensor" ? [] : [["stacked", "Both, the room's on a second line"]]),
            ["none", "None, the mode only"],
          ]
            .map((o) => opt(o[0], o[1], tp === o[0]))
            .join("") +
          "</select></div>";
    return grp(
      "Thermostat",
      temps +
        '<div class="field">' +
        lbl(
          "Modes on the card",
          "HVAC modes as Home Assistant names them, separated by commas, in the order the card shows them: heat, off. Empty shows every mode the thermostat reports. A mode it does not report is left out.",
        ) +
        '<input type="text" data-cmo="' +
        i +
        '" value="' +
        esc((t.modes || []).join(", ")) +
        '" placeholder="all" spellcheck="false"></div>',
      true,
    );
  }
  /* Climate tile big look (#27): all off by default; the rest needs "big". */
  const climTile = (t) => t.type === "toggle" && domainOf(t.entity) === "climate";
  function climField(t, i) {
    const c = t.climate || {};
    const ck = (k, label, hint) =>
      '<label class="check-row standalone" title="' +
      hint +
      '"><input type="checkbox" data-clo="' +
      i +
      '" data-clok="' +
      k +
      '"' +
      (c[k] ? " checked" : "") +
      '><span class="check-box"></span><span class="check-text"><strong>' +
      label +
      "</strong></span></label>";
    return grp(
      "Climate",
      ck("big", "Big setpoint", "On a tile of about 2x2 or more: the setpoint big, with the mode, room temperature and humidity under it. A smaller tile shows the setpoint alone, large, with the mode under it where it fits.") +
        ck("tint", "Tint by mode", "With Big setpoint, on any tile size: warm for heat, blue for cool and dry, green for auto, fan and heat/cool.") +
        ck("keys", "- / + keys", "With Big setpoint: keys beside the number; taps in a row are sent as one change.") +
        ck("modes", "Mode chips", "With Big setpoint: a row of modes along the bottom of tiles of about 3x2 or more.") +
        ck("modeIcons", "Chips as icons", "Mode chips as icons (power, fire, snowflake, fan) instead of words."),
      true,
    );
  }
  const cameraTile = (t) => domainOf(t.entity) === "camera";
  function cameraField(t, i) {
    const c = t.camera || {};
    const num = (k, lo, hi, dflt) =>
      '<input type="number" min="' +
      lo +
      '" max="' +
      hi +
      '" step="1" data-cam="' +
      i +
      '" data-ck="' +
      k +
      '" value="' +
      esc(c[k] == null ? "" : String(c[k])) +
      '" placeholder="' +
      dflt +
      '"></div>';
    return grp(
      "Camera",
      '<div class="field">' +
        lbl("Frames per second", "1 to 15, for the live card, which streams through Home Assistant. Frames over that are dropped.") +
        num("fps", 1, 15, 5) +
        '<div class="field">' +
        lbl("Tile picture every (s)", "A still on the tile, every 1 to 600 seconds. 0 shows no picture.") +
        num("snapSecs", 0, 600, 10),
      true,
    );
  }
  function parseHdrs(s) {
    const o = {};
    s.split("\n").forEach((l) => {
      const c = l.indexOf(":");
      if (c > 0) {
        const k = l.slice(0, c).trim(),
          v = l.slice(c + 1).trim();
        if (k) o[k] = v;
      }
    });
    return o;
  }
  function httpSensorFields(t, i) {
    const h = t.http;
    return (
      '<div class="dk-more">' +
      [
        ["url", "URL", "http://192.168.0.10:8080/status"],
        ["path", "JSON path", "ups.load"],
        ["poll", "Poll (s)", "30"],
        ["unit", "Unit", "%"],
        ["detail", "Detail line", "runtime {ups.runtime_min|min}"],
      ]
        .map(
          ([k, label, ph]) =>
            '<div class="field' +
            (k === "url" || k === "detail" ? " wide" : "") +
            '"><label class="field-label">' +
            label +
            "</label><input " +
            (k === "poll" ? 'type="number" min="5" max="3600" step="1"' : 'type="text"') +
            ' data-hs="' +
            i +
            '" data-hsk="' +
            k +
            '" value="' +
            esc(k === "unit" || k === "detail" ? t[k] || "" : h[k] == null ? "" : h[k]) +
            '" placeholder="' +
            ph +
            '" spellcheck="false"></div>',
        )
        .join("") +
      '<p class="field-hint wide" style="margin:0">Detail line: a small line under the name. {path} inserts a value from the same reply, {path|min} shows a number of minutes as 1h 49m (also s, h, d). Test, then + Detail next to a value adds it.</p>' +
      '<div class="field wide"><label class="field-label">Headers (Name: value)</label><textarea data-hsh="' +
      i +
      '" spellcheck="false">' +
      esc(hdrText(h.headers)) +
      "</textarea></div>" +
      '<div class="field wide"><button type="button" class="btn" data-hst="' +
      i +
      '">Test</button><div id="dkHs' +
      i +
      '" style="max-height:260px;overflow:auto;overflow-wrap:anywhere">Fetch JSON from the device, then click a value to select its path.</div></div></div>'
    );
  }
  function sensorTree(out, data, t, i) {
    const tree = document.createElement("div");
    const add = (parent, value, path, label, usable) => {
      if (value !== null && typeof value === "object") {
        const d = document.createElement("details"),
          s = document.createElement("summary");
        d.open = path.length < 2;
        s.textContent = label + (Array.isArray(value) ? " []" : " {}");
        d.appendChild(s);
        const inner = document.createElement("div");
        inner.style.paddingLeft = "14px";
        d.appendChild(inner);
        parent.appendChild(d);
        Object.entries(value).forEach(([k, v]) =>
          add(
            inner,
            v,
            path.concat(k),
            k,
            usable && k !== "" && !k.includes(".") && (Array.isArray(value) || !/^\d+$/.test(k)),
          ),
        );
      } else {
        const row = document.createElement("div"),
          b = document.createElement("button");
        b.type = "button";
        b.className = "btn";
        b.style.whiteSpace = "normal";
        b.textContent = label + ": " + JSON.stringify(value);
        b.disabled = !usable;
        b.onclick = () => {
          t.http.path = path.join(".");
          const input = document.querySelector('[data-hs="' + i + '"][data-hsk="path"]');
          if (input) input.value = t.http.path;
          selected.textContent = (t.http.path || "(whole body)") + " = " + JSON.stringify(value);
          setDirty(true);
        };
        row.appendChild(b);
        if (usable && path.length) {
          const a = document.createElement("button");
          a.type = "button";
          a.className = "btn";
          a.textContent = "+ Detail";
          a.style.marginLeft = "6px";
          a.onclick = () => {
            t.detail = (t.detail ? t.detail + " " : "") + "{" + path.join(".") + "}";
            const input = document.querySelector('[data-hs="' + i + '"][data-hsk="detail"]');
            if (input) input.value = t.detail;
            setDirty(true);
          };
          row.appendChild(a);
        }
        parent.appendChild(row);
      }
    };
    const selected = document.createElement("div");
    out.appendChild(selected);
    add(tree, data, [], "JSON", true);
    out.appendChild(tree);
  }
  async function testHttpSensor(t, i) {
    const out = $("dkHs" + i),
      button = document.querySelector('[data-hst="' + i + '"]');
    out.textContent = "Fetching...";
    button.disabled = true;
    try {
      const r = await api("/api/deck/http-test?sensor=1", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ action: "http", method: "GET", url: t.http.url, headers: t.http.headers }),
      });
      for (let n = 0; n < 90; n++) {
        await new Promise((z) => setTimeout(z, 400));
        if (!out.isConnected) return;
        const s = await api("/api/deck/http-test?ticket=" + r.ticket);
        if (!s.done) continue;
        out.textContent = (s.code ? "HTTP " + s.code : "No answer") + (s.err ? " - " + s.err : "");
        if (s.body) {
          try {
            sensorTree(out, JSON.parse(s.body), t, i);
          } catch (e) {
            const raw = document.createElement("pre");
            raw.style.whiteSpace = "pre-wrap";
            raw.textContent = s.body.slice(0, 8192);
            out.appendChild(raw);
            const hint = document.createElement("div");
            hint.textContent =
              s.body.length >= 8192
                ? "Preview truncated to 8 KB. Enter the path manually."
                : "The reply is not valid JSON.";
            out.appendChild(hint);
          }
        }
        return;
      }
      out.textContent = "No result yet - try again";
    } catch (e) {
      out.textContent = e.message;
    } finally {
      button.disabled = false;
    }
  }
  async function testHttp(t, i) {
    const out = $("dkHt" + i);
    out.textContent = "Sending...";
    try {
      const r = await api("/api/deck/http-test", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify(t.tap),
      });
      for (let n = 0; n < 30; n++) {
        await new Promise((z) => setTimeout(z, 400));
        const s = await api("/api/deck/http-test?ticket=" + r.ticket);
        if (s.done) {
          out.textContent = s.code
            ? "HTTP " + s.code + (s.body ? " - " + s.body.slice(0, 300) : "")
            : s.err || "No answer";
          return;
        }
      }
      out.textContent = "No result yet - check the URL";
    } catch (e) {
      out.textContent = e.message;
    }
  }
  async function api(p, o) {
    const r = await fetch(p, o);
    const t = await r.text();
    let j = null;
    try {
      j = JSON.parse(t);
    } catch (e) {}
    if (!r.ok) throw new Error((j && (j.message || j.error)) || t || "HTTP " + r.status);
    return j;
  }
  const esc = (s) =>
    String(s == null ? "" : s).replace(
      /[&<>"]/g,
      (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" })[c],
    );
  const domainOf = (e) => {
    const i = (e || "").indexOf(".");
    return i > 0 ? e.slice(0, i) : "";
  };
  /* deckRev counts edits: a save clears dirty only if nothing changed while it was sent. */
  let deckRev = 0;
  function setDirty(v) {
    if (v) deckRev++;
    dirty = v;
    $("dkMsg").textContent = v ? "Unsaved changes" : "Saved";
    if (window.snSaveBarUpdate) window.snSaveBarUpdate();
  }
  /* Printers off (General page, window.snPrn from portal.js): printer pages and
   tiles stay in deck.json but are left out here, as the firmware does. */
  const prnOn = () => !!window.snPrn,
    offT = (t) => t.type === "printer" && !prnOn();
  /* "when" tiles: k names the condition (a PC, or an entity and state), neg = shown while it is not met.
   pv holds the preview's answer per condition (default met); a tile it hides is laid out like an off one. */
  let pv = {};
  const whenOf = (t) => {
    const w = t.when;
    if (w === "pc-on" || w === "pc-off")
      return { k: "pc:" + ((isPcCmd(t) ? t.tap.pc : t.pc) || (pcs[0] || {}).id || ""), neg: w === "pc-off" };
    if (w === "sound-on" || w === "sound-off") return { k: "sound", neg: w === "sound-off" };
    if (w === "music-on" || w === "music-off") return { k: "music", neg: w === "music-off" };
    if (w && typeof w === "object" && w.printer !== undefined)
      return { k: "p:" + w.printer + (w.state === "printing" ? ":printing" : ""), neg: false };
    if (w && typeof w === "object") {
      const s = String(w.state || ""),
        n = s[0] === "!";
      return { k: "e:" + (w.entity || "") + "=" + (n ? s.slice(1) : s), neg: n };
    }
    return null;
  };
  const hidT = (t) => {
    if (offT(t)) return true;
    const c = whenOf(t);
    return !!c && (pv[c.k] !== false) === c.neg;
  };
  function whenBar(p) {
    const ks = [],
      here = new Set();
    pages().forEach((q) =>
      q.tiles.forEach((t) => {
        const c = whenOf(t);
        if (!c || offT(t)) return;
        if (!ks.includes(c.k)) ks.push(c.k);
        if (q === p) here.add(c.k);
      }),
    );
    if (!ks.length) return "";
    return (
      '<div class="dk-row" style="margin-bottom:12px"><span class="field-label" style="margin:0">Preview as if</span>' +
      ks
        .map((k) => {
          let nm;
          if (k.startsWith("pc:")) {
            const pc = pcs.find((x) => x.id === k.slice(3)) || (k === "pc:" && pcs[0]);
            nm = pc ? pc.name : "PC";
          } else if (k === "sound") nm = "PC sound";
          else if (k === "music") nm = "Music";
          else if (k.startsWith("p:")) {
            const [id, st] = k.slice(2).split(":"),
              pr = (deck.printers || []).find((x) => x.id === id);
            nm = (pr ? pr.name || pr.id : id) + (st ? " printing" : " on");
          } else nm = k.slice(2).replace("=", " is ");
          const on = pv[k] !== false,
            yes = k.startsWith("pc:") ? ["On", "Off"] : ["Yes", "No"];
          const off = here.has(k) ? "" : ' disabled title="No tile on this page depends on it"';
          return (
            '<span class="dk-pvg' +
            (off ? " off" : "") +
            '"><span class="dk-tsub" style="margin:0">' +
            esc(nm) +
            "</span>" +
            [
              [1, yes[0]],
              [0, yes[1]],
            ]
              .map(
                (o) =>
                  '<button type="button" class="chip page-tab' +
                  (on === !!o[0] ? " on" : "") +
                  '"' +
                  off +
                  ' data-pv="' +
                  esc(k) +
                  '" data-pvv="' +
                  o[0] +
                  '">' +
                  o[1] +
                  "</button>",
              )
              .join("") +
            "</span>"
          );
        })
        .join("") +
      "</div>"
    );
  }
  function whenField(t, i) {
    const w = t.when,
      k = whenKind(w);
    const hint = !k
      ? ""
      : (k === "entity"
          ? "The state as Home Assistant reports it (on, off, home, playing...). Hidden until it is known."
          : k === "printer"
            ? "On = the printer is powered and reports. Prints = a job runs, and for the minutes after it ends (0 = only during the job)."
            : k.startsWith("sound")
            ? "Needs the companion's Audio visualizer switch. Sound counts after 2 s, silence after 30 s."
            : k.startsWith("music")
            ? "Music = the PC plays sound (companion Audio visualizer switch) or a Home Assistant player of a Now playing tile plays a stream (not one of its inputs). Silence counts after 30 s."
            : "The PC counts as off about a minute after its companion goes quiet.") +
        " Its cell is free otherwise: another tile with the opposite condition can take it. Switch the Preview above the grid to place it.";
    let h =
      '<div class="field">' +
      lbl("Show", hint) +
      '<select data-wh="' +
      i +
      '">' +
      whenOpts(k, { noPc: t.type === "printer" })
        .map((o) => opt(o[0], o[1], k === o[0]))
        .join("") +
      "</select></div>";
    if (k === "printer") h += prnWhenHtml(w, i);
    if (k === "entity") h += entWhenHtml(w, i);
    return grp("Visibility", h);
  }
  /* With printers off the deck builds no page shown with a printer, nor a printer's own page
   (at least half printer tiles): the editor leaves them out too. */
  const ownPrnPage = (p) => {
    const n = p.tiles.filter((t) => t.type === "printer").length;
    return whenKind(p.when) === "printer" || (!!p.printerPage && n > 0 && 2 * n >= p.tiles.length);
  };
  const pages = () => deck.pages.filter((p) => p.type !== "metrics" && (prnOn() || !ownPrnPage(p)));
  const MAX_PAGES = 8; // firmware MAX_DECK_PAGES, counts every page in deck.json
  window.dkPrnSync = () => {
    if (deck) render();
  };
  /* The editor shows the layout of the deck's rotation (portal.js calls this when it loads the settings). */
  window.dkOriSync = (rotation) => {
    const o = rotation % 2 ? "landscape" : "portrait";
    if (o === ori) return;
    ori = o;
    sel = -1;
    if (deck) render();
  };
  const visible = () => ["deck", "printers", "ha"].includes(document.querySelector(".page.active")?.dataset.page);

  /* Home Assistant. The status poll fills the address only until the user types in it. */
  let haUrlTyped = false;
  $("dkHaUrl").addEventListener("input", () => (haUrlTyped = true));
  async function haStatus() {
    try {
      const s = await api("/api/ha/status");
      if (!haUrlTyped) $("dkHaUrl").value = s.url || "";
      $("dkHaToken").placeholder = s.has_token ? "saved - leave empty to keep" : "paste the token";
      const l = s.link;
      $("dkHaDot").className =
        "dk-dot " +
        (l === "connected"
          ? "ok"
          : l === "token rejected" || l === "unreachable"
            ? "err"
            : l === "not set up"
              ? ""
              : "busy");
      $("dkHaState").textContent = l + (s.error ? " - " + s.error : "");
      $("dkHaVer").textContent = s.version ? "HA " + s.version : "-";
      $("dkHaNote").classList.toggle("hidden", l === "connected" || !window.snHa);
    } catch (e) {
      $("dkHaState").textContent = "status unavailable";
    }
  }
  $("dkHaSave").onclick = async () => {
    const b = new URLSearchParams();
    b.set("url", $("dkHaUrl").value.trim());
    b.set("token", $("dkHaToken").value.trim());
    try {
      await api("/api/ha/config", { method: "POST", body: b });
      haUrlTyped = false;
      $("dkHaToken").value = "";
      haStatus();
    } catch (e) {
      alert(e.message);
    }
  };
  $("dkHaForget").onclick = async () => {
    if (!confirm("Remove the Home Assistant address and token from the device?")) return;
    try {
      await api("/api/ha/forget", { method: "POST" });
      haUrlTyped = false;
      haStatus();
    } catch (e) {
      alert(e.message);
    }
  };

  /* pages and tiles */
  /* Grid and positions are per orientation (ori: the deck's rotation, the one edited).
   The editor counts positions and spans in half cells (deck.json: 1.5). */
  const grid = (p) => {
    const l = (p.layouts && p.layouts[ori]) || {};
    return [gi(l.cols, scr.grid[ori][0]), gi(l.rows, scr.grid[ori][1])];
  };
  const tpos = (t) => (t.pos && t.pos[ori]) || {};
  const cl = (v, a, b) => Math.min(b, Math.max(a, v == null ? a : Math.round(v)));
  /* Like the firmware's parser: a non-integer takes the default, an integer is clamped to 1..gridMax. */
  const gi = (v, d) => (Number.isInteger(v) ? Math.min(scr.gridMax, Math.max(1, v)) : d);
  /* Like the firmware: a number rounds to the nearest half cell and is clamped, anything else takes the default. */
  const hv = (v, d, a, b) =>
    typeof v === "number" && isFinite(v) ? Math.min(b, Math.max(a, Math.round(v * 2))) : d;
  const tdim = (t) => {
    const q = tpos(t);
    return [hv(q.w, 2, 1, 2 * scr.gridMax), hv(q.h, 2, 1, 2 * scr.gridMax)];
  };
  const tileSize = (t) =>
    tdim(t)
      .map((v) => String(v / 2))
      .join("x");
  const cell = (x, y, w, h) => {
    const q = { x: x / 2, y: y / 2 };
    if (w !== 2) q.w = w / 2;
    if (h !== 2) q.h = h / 2;
    return q;
  };
  function setPos(t, q) {
    t.pos = t.pos || {};
    if (Object.keys(q).length) t.pos[ori] = q;
    else delete t.pos[ori];
    if (!Object.keys(t.pos).length) delete t.pos;
  }
  function setSize(t, v) {
    const [w, h] = v.split("x").map(Number);
    const q = Object.assign({}, tpos(t));
    delete q.w;
    delete q.h;
    if (w !== 1) q.w = w;
    if (h !== 1) q.h = h;
    setPos(t, q);
  }
  /* Small half-cell sizes, then every whole size up to the page grid. */
  const sizeSel = (t, i) => {
    const s = tileSize(t),
      p = pages()[cur],
      [gc, gr] = p ? grid(p) : [scr.gridMax, scr.gridMax];
    let o = ["0.5x0.5", "1x0.5", "2x0.5", "0.5x1", "1x1", "1.5x1", "2x1", "3x1", "1x1.5", "1.5x1.5", "1x2", "2x2"];
    for (let h = 1; h <= gr; h++) for (let w = 1; w <= gc; w++) o.push(w + "x" + h);
    o = [...new Set(o)].filter((v) => {
      const [w, h] = v.split("x").map(Number);
      return v === s || (w <= gc && h <= gr);
    });
    if (!o.includes(s)) o.push(s);
    const dim = (v) => v.split("x").map(Number);
    o.sort((a, b) => dim(a)[1] - dim(b)[1] || dim(a)[0] - dim(b)[0]);
    return (
      '<select data-s="' +
      i +
      '">' +
      o.map((v) => "<option" + (v === s ? " selected" : "") + ">" + v + "</option>").join("") +
      "</select>"
    );
  };
  /* Where each tile lands, by the firmware's rule: explicit cells first, then
   the rest flow into the first free place that fits. null = not shown. */
  function layout(p) {
    const [gc, gr] = grid(p),
      c = gc * 2,
      r = gr * 2;
    const used = [...Array(r)].map(() => Array(c).fill(false));
    const at = p.tiles.map(() => null);
    const fits = (x, y, w, h) => {
      if (x + w > c || y + h > r) return false;
      for (let j = y; j < y + h; j++) for (let i = x; i < x + w; i++) if (used[j][i]) return false;
      return true;
    };
    const put = (k, x, y, w, h) => {
      for (let j = y; j < y + h; j++) for (let i = x; i < x + w; i++) used[j][i] = true;
      at[k] = { x: x, y: y, w: w, h: h };
    };
    p.tiles.forEach((t, k) => {
      if (hidT(t)) return;
      const q = tpos(t),
        [w, h] = tdim(t);
      if (typeof q.x === "number" && typeof q.y === "number") {
        const x = hv(q.x, 0, 0, 30),
          y = hv(q.y, 0, 0, 30);
        if (fits(x, y, w, h)) put(k, x, y, w, h);
      }
    });
    p.tiles.forEach((t, k) => {
      if (at[k] || hidT(t)) return;
      const [w, h] = tdim(t);
      for (let y = 0; y < r && !at[k]; y++)
        for (let x = 0; x < c && !at[k]; x++) if (fits(x, y, w, h)) put(k, x, y, w, h);
    });
    return at;
  }
  /* Pin every placed tile where it shows, so a drag changes only what moved.
   A hidden tile loses its old cell, or it could claim space before a pinned one. */
  function pinAll(p, at) {
    p.tiles.forEach((t, k) => {
      if (hidT(t)) return;
      const a = at[k];
      if (a) {
        setPos(t, cell(a.x, a.y, a.w, a.h));
        return;
      }
      const q = Object.assign({}, tpos(t));
      delete q.x;
      delete q.y;
      setPos(t, q);
    });
  }
  const free = (at, k, q, c, r) =>
    q.x >= 0 &&
    q.y >= 0 &&
    q.x + q.w <= c &&
    q.y + q.h <= r &&
    at.every(
      (o, j) => j === k || !o || o.x >= q.x + q.w || o.x + o.w <= q.x || o.y >= q.y + q.h || o.y + o.h <= q.y,
    );
  const ovl = (a, b) => {
    const w = Math.min(a.x + a.w, b.x + b.w) - Math.max(a.x, b.x),
      h = Math.min(a.y + a.h, b.y + b.h) - Math.max(a.y, b.y);
    return w > 0 && h > 0 ? w * h : 0;
  };
  const garea = (a) => a.y + 1 + "/" + (a.x + 1) + "/span " + a.h + "/span " + a.w;
  /* Tile k dropped at q onto other tiles: the one it covers takes k's old place
   (anchored at a corner of it, so a bigger tile can grow into free cells). A
   same-size tile covered at least half snaps q onto it. Mirrors edCheck() in deck_ui.cpp. */
  function swapPlan(at, k, q, c, r) {
    const me = at[k];
    let j = -1,
      best = 0,
      hits = 0;
    at.forEach((o, i) => {
      if (i === k || !o) return;
      const v = ovl(o, q);
      if (!v) return;
      hits++;
      if (v > best) {
        best = v;
        j = i;
      }
    });
    if (j < 0) return null;
    const o = at[j];
    if (o.w === me.w && o.h === me.h && best * 2 >= me.w * me.h)
      return { x: o.x, y: o.y, j: j, to: { x: me.x, y: me.y, w: o.w, h: o.h } };
    if (hits > 1) return null;
    const rest = at.map((v, i) => (i === j ? null : v));
    for (const y of [me.y, me.y + me.h - o.h])
      for (const x of [me.x, me.x + me.w - o.w]) {
        const to = { x: x, y: y, w: o.w, h: o.h };
        if (!ovl(to, q) && free(rest, k, to, c, r)) return { x: q.x, y: q.y, j: j, to: to };
      }
    return null;
  }
  const rgba = (h, a) =>
    "rgba(" + [1, 3, 5].map((n) => parseInt(h.substr(n, 2), 16)).join(",") + "," + a + ")";
  /* A button or sensor's icon in the grid: in a circle or plain, in its icon colour. */
  function gchip(t, col, cp) {
    if (t.icon === "none") return "";
    const plain = t.iconStyle === "plain" || t.iconStyle === "large",
      ic = t.iconColor || col;
    return (
      '<span class="dk-chip' +
      (plain ? " pl" : "") +
      '" style="color:' +
      ic +
      (plain ? "" : ";background:" + rgba(ic, 0.18)) +
      '"><i' +
      (cp ? "" : ' class="tx"') +
      ">" +
      (cp ? String.fromCodePoint(cp) : esc((domainOf(t.entity) || "?").slice(0, 2).toUpperCase())) +
      "</i></span>"
    );
  }
  function gtile(t, k, a) {
    const m = t.type === "metric",
      mm = m && mlist(t).find((x) => x.id === t.metric),
      en = entMap[t.entity],
      d = domainOf(t.entity);
    const np = t.type === "media",
      ck = t.type === "clock",
      pr = t.type === "printer",
      vz = t.type === "viz",
      wx = t.type === "weather",
      col =
        t.color ||
        (m ? PAL[((t.metric || 1) - 1) % 8] : ck ? "#E6E8EC" : pr ? "#F5B83D" : wx ? "#4FA3FF" : COL[d] || "#7DB5FF"),
      cp = m || ck || pr || np || vz || wx ? 0 : tileCp(t);
    const nm = np
      ? "Now playing"
      : wx
        ? "Weather"
      : vz
        ? t.style === "scope"
          ? "Oscilloscope"
          : "Visualizer"
        : ck
        ? "Clock"
        : pr
          ? prnTileName(t)
          : t.type === "agent"
            ? t.label || "AI Agent"
            : t.label || (m ? (mm ? mm.name : "Metric #" + t.metric) : (en && en.name) || t.entity || "Tile");
    const chip = iconTile(t) ? gchip(t, col, cp) : null;
    return (
      '<div class="dk-gt' +
      (k === sel ? " sel" : "") +
      (msel.has(t) ? " msel" : "") +
      (a && a.h < 2 ? " row" : "") +
      (a && a.h < 2 && a.w < 2 && t.iconStyle !== "text" ? " ic" : "") +
      '" data-g="' +
      k +
      '"' +
      (a ? ' style="grid-area:' + (a.y + 1) + "/" + (a.x + 1) + "/span " + a.h + "/span " + a.w + '"' : "") +
      ">" +
      (chip !== null
        ? chip
        : '<i style="color:' +
          col +
          '"' +
          (cp ? "" : ' class="tx"') +
          ">" +
          (cp
            ? String.fromCodePoint(cp)
            : m || np
              ? "PC"
              : ck
                ? "12"
                : pr
                  ? "3D"
                  : esc((d || "?").slice(0, 2).toUpperCase())) +
          "</i>") +
      "<b>" +
      esc(nm) +
      "</b>" +
      (a ? '<span class="dk-rs" data-rs="' + k + '"></span>' : "") +
      "</div>"
    );
  }
  /* Drag a tile to a free place or onto another tile, which moves to the dragged
   tile's old place (swapPlan, shown live); the corner handle resizes. A press without movement selects the tile. */
  /* Frames: one card behind tiles that touch. Mirrors placeFrames() in deck_ui_tile.cpp. */
  const touch = (a, b) => {
    const rows = a.y < b.y + b.h && b.y < a.y + a.h,
      cols = a.x < b.x + b.w && b.x < a.x + a.w;
    return (rows && (a.x + a.w === b.x || b.x + b.w === a.x)) || (cols && (a.y + a.h === b.y || b.y + b.h === a.y));
  };
  /* The box of tiles ks when they can share a frame (two or more placed, connected
   edge to edge, no other placed tile inside), else null. */
  function frameBox(at, ks) {
    const rs = ks.map((k) => at[k]);
    if (rs.length < 2 || rs.some((a) => !a)) return null;
    const x = Math.min(...rs.map((a) => a.x)),
      y = Math.min(...rs.map((a) => a.y)),
      box = { x: x, y: y, w: Math.max(...rs.map((a) => a.x + a.w)) - x, h: Math.max(...rs.map((a) => a.y + a.h)) - y };
    if (at.some((a, i) => a && !ks.includes(i) && ovl(a, box))) return null;
    const got = [0];
    for (let grew = true; grew; ) {
      grew = false;
      rs.forEach((a, i) => {
        if (got.includes(i) || !got.some((j) => touch(a, rs[j]))) return;
        got.push(i);
        grew = true;
      });
    }
    return got.length === rs.length ? box : null;
  }
  /* Preview of a frame's dividers in box b: a hairline in the gap where two of rs touch. Mirrors dividerRects() in deck_ui_tile.cpp. */
  function divLines(f, b, rs) {
    if (!f.dividers) return "";
    const full = f.dividers === "full",
      bg = f.dividerColor ? rgba(f.dividerColor, (f.dividerOpacity != null ? f.dividerOpacity : 100) / 100) : "var(--mute)",
      w = f.dividerWidth || 1,
      mg = "-" + (3 + w / 2) + "px";
    let h = "";
    rs.forEach((a) =>
      rs.forEach((c) => {
        const side = a.x + a.w === c.x && a.y < c.y + c.h && c.y < a.y + a.h,
          below = a.y + a.h === c.y && a.x < c.x + c.w && c.x < a.x + a.w;
        if ((!side && !below) || f.dividerAxis === (side ? "rows" : "cols")) return;
        const s1 = side ? Math.max(a.y, c.y) : Math.max(a.x, c.x),
          s2 = side ? Math.min(a.y + a.h, c.y + c.h) : Math.min(a.x + a.w, c.x + c.w),
          lo = side ? b.y : b.x,
          hi = side ? b.y + b.h : b.x + b.w,
          /* -3px: half the preview grid's 6px gap */
          e1 = full && s1 > lo ? "-3px" : "0",
          e2 = full && s2 < hi ? "-3px" : "0",
          area = side ? s1 + 1 + "/" + (c.x + 1) + "/" + (s2 + 1) + "/" + (c.x + 2) : c.y + 1 + "/" + (s1 + 1) + "/" + (c.y + 2) + "/" + (s2 + 1),
          st = side
            ? "justify-self:start;width:" + w + "px;margin-left:" + mg + ";" + (full ? "margin-top:" + e1 + ";margin-bottom:" + e2 : "align-self:center;height:60%")
            : "align-self:start;height:" + w + "px;margin-top:" + mg + ";" + (full ? "margin-left:" + e1 + ";margin-right:" + e2 : "justify-self:center;width:60%");
        h += '<div class="dk-div" style="grid-area:' + area + ";background:" + bg + ";" + st + '"></div>';
      }),
    );
    return h;
  }
  const frameMates = (p, t) => (t.frame ? p.tiles.filter((x) => x.frame === t.frame && !hidT(x)) : []);
  const isSel = (ts) => ts.length === msel.size && ts.every((x) => msel.has(x));
  /* Frames with fewer than two tiles go, and so do links to frames that are gone. */
  function pruneFrames(p) {
    const fs = (p.frames || []).filter((f) => p.tiles.filter((t) => t.frame === f.id).length >= 2);
    p.tiles.forEach((t) => {
      if (t.frame && !fs.some((f) => f.id === t.frame)) delete t.frame;
    });
    if (fs.length) p.frames = fs;
    else delete p.frames;
  }
  /* A tap on a tile: Ctrl/Shift, a long press, or any tap on touch while some are
   selected toggles it in the multi-selection; a plain tap selects it alone. */
  function tapTile(p, k, ev, long) {
    const t = p.tiles[k];
    if (long || ev.ctrlKey || ev.metaKey || ev.shiftKey || (msel.size && ev.pointerType !== "mouse")) {
      if (!msel.size && sel >= 0 && sel !== k && p.tiles[sel]) msel.add(p.tiles[sel]);
      if (msel.has(t)) msel.delete(t);
      else msel.add(t);
      sel = -1;
      more = -1;
      moreFrame = null;
      renderPage();
      return;
    }
    /* A framed tile selects its frame first, a second tap the tile alone. */
    const fm = frameMates(p, t),
      grab = fm.length > 1 && !isSel(fm),
      keep = more >= 0 || (moreFrame && isSel(moreFrame));
    moreFrame = null;
    msel.clear();
    if (grab) {
      fm.forEach((x) => msel.add(x));
      if (keep) moreFrame = fm;
      sel = -1;
      more = -1;
      renderPage();
      return;
    }
    sel = k;
    picked = t;
    if (keep) more = k;
    renderPage();
    scrollToRow(".dk-tile.sel");
  }
  /* Touch and pen: holding a tile still this long selects it. */
  const LONG_MS = 450;
  const longPress = (e, n, f) =>
    e.pointerType === "mouse"
      ? 0
      : setTimeout(() => {
          n.onpointermove = n.onpointerup = n.onpointercancel = null;
          f();
        }, LONG_MS);
  /* Grid geometry: half-cell pitch in px from the grid's box, padding and gap. */
  function gmetrics(p) {
    const g = $("dkGrid"),
      [gc, gr] = grid(p),
      c = gc * 2,
      r = gr * 2,
      b = g.getBoundingClientRect(),
      cs = getComputedStyle(g),
      pad = parseFloat(cs.paddingLeft) || 0,
      gap = parseFloat(cs.columnGap) || 0;
    return { g: g, c: c, r: r, b: b, pad: pad, sx: (b.width - 2 * pad + gap) / c, sy: (b.height - 2 * pad + gap) / r };
  }
  /* Selected tiles dragged together, by whole half cells, onto free cells only (no swaps). */
  function gdragGroup(e, p, at, k, fresh) {
    const n = e.currentTarget,
      m = gmetrics(p),
      ks = p.tiles.map((t, i) => i).filter((i) => at[i] && msel.has(p.tiles[i])),
      rest = at.map((a, i) => (ks.includes(i) ? null : a)),
      nodes = ks.map((i) => m.g.querySelector('[data-g="' + i + '"]')),
      ghosts = ks.map(() => {
        const d = document.createElement("div");
        d.className = "dk-ghost";
        d.hidden = true;
        m.g.appendChild(d);
        return d;
      });
    let moved = false,
      dx = 0,
      dy = 0,
      ok = false;
    const lp = longPress(e, n, () => tapTile(p, k, e, true));
    n.setPointerCapture(e.pointerId);
    n.onpointermove = (ev) => {
      const mx = ev.clientX - e.clientX,
        my = ev.clientY - e.clientY;
      if (!moved && Math.abs(mx) + Math.abs(my) < 6) return;
      moved = true;
      clearTimeout(lp);
      nodes.forEach((x) => {
        x.classList.add("drag");
        x.style.transform = "translate(" + mx + "px," + my + "px)";
      });
      dx = Math.round(mx / m.sx);
      dy = Math.round(my / m.sy);
      const to = ks.map((i) => ({ x: at[i].x + dx, y: at[i].y + dy, w: at[i].w, h: at[i].h }));
      ok = to.every((q) => free(rest, -1, q, m.c, m.r));
      to.forEach((q, j) => {
        const d = ghosts[j];
        d.hidden = q.x < 0 || q.y < 0 || q.x + q.w > m.c || q.y + q.h > m.r;
        d.className = "dk-ghost" + (ok ? "" : " bad");
        if (!d.hidden) d.style.gridArea = garea(q);
      });
    };
    n.onpointerup = n.onpointercancel = (ev) => {
      n.onpointermove = n.onpointerup = n.onpointercancel = null;
      clearTimeout(lp);
      if (!moved) return fresh ? renderPage() : tapTile(p, k, ev, false);
      if (ev.type === "pointerup" && ok && (dx || dy)) {
        pinAll(p, at);
        ks.forEach((i) => setPos(p.tiles[i], cell(at[i].x + dx, at[i].y + dy, at[i].w, at[i].h)));
        setDirty(true);
      }
      renderPage();
    };
  }
  /* A drag across the grid from an empty cell selects every tile the box touches
   (Ctrl/Shift adds to the selection); a plain click there clears it. */
  function gband(e, p, at) {
    if (e.button > 0) return;
    const m = gmetrics(p),
      bd = $("dkBand"),
      add = e.ctrlKey || e.metaKey || e.shiftKey,
      hx = (v) => Math.min(m.c - 1, Math.max(0, Math.floor((v - m.b.left - m.pad) / m.sx))),
      hy = (v) => Math.min(m.r - 1, Math.max(0, Math.floor((v - m.b.top - m.pad) / m.sy))),
      x0 = hx(e.clientX),
      y0 = hy(e.clientY);
    let box = null;
    m.g.setPointerCapture(e.pointerId);
    m.g.onpointermove = (ev) => {
      if (!box && Math.abs(ev.clientX - e.clientX) + Math.abs(ev.clientY - e.clientY) < 6) return;
      const x1 = hx(ev.clientX),
        y1 = hy(ev.clientY);
      box = { x: Math.min(x0, x1), y: Math.min(y0, y1), w: Math.abs(x1 - x0) + 1, h: Math.abs(y1 - y0) + 1 };
      bd.hidden = false;
      bd.style.gridArea = garea(box);
    };
    m.g.onpointerup = m.g.onpointercancel = (ev) => {
      m.g.onpointermove = m.g.onpointerup = m.g.onpointercancel = null;
      bd.hidden = true;
      if (ev.type !== "pointerup") return;
      if (!box) {
        if (!add && (msel.size || sel >= 0 || picked)) {
          msel.clear();
          sel = -1;
          picked = null;
          renderPage();
        }
        return;
      }
      if (!add) msel.clear();
      at.forEach((a, i) => {
        if (a && ovl(a, box)) msel.add(p.tiles[i]);
      });
      sel = -1;
      more = -1;
      renderPage();
    };
  }
  function gdrag(e, p, at, k, size) {
    if (e.button > 0) return;
    e.preventDefault();
    e.stopPropagation();
    /* A press on a framed tile that is not picked yet takes its whole frame along. */
    let fresh = false;
    if (!size && at[k] && sel !== k && !msel.has(p.tiles[k]) && !(e.ctrlKey || e.metaKey || e.shiftKey)) {
      const fm = frameMates(p, p.tiles[k]);
      if (fm.length > 1) {
        msel.clear();
        fm.forEach((x) => msel.add(x));
        sel = -1;
        if (more >= 0) moreFrame = fm;
        more = -1;
        fresh = true;
      }
    }
    if (!size && at[k] && msel.size > 1 && msel.has(p.tiles[k])) return gdragGroup(e, p, at, k, fresh);
    const n = e.currentTarget,
      tile = size ? n.parentElement : n,
      g = $("dkGrid"),
      gh = $("dkGhost"),
      [gc, gr] = grid(p),
      c = gc * 2,
      r = gr * 2;
    const b = g.getBoundingClientRect(),
      cs = getComputedStyle(g),
      pad = parseFloat(cs.paddingLeft) || 0,
      gap = parseFloat(cs.columnGap) || 0;
    const sx = (b.width - 2 * pad + gap) / c,
      sy = (b.height - 2 * pad + gap) / r;
    const a = at[k],
      [tw, th] = tdim(p.tiles[k]),
      tb = tile.getBoundingClientRect();
    const ox = a ? e.clientX - tb.left : sx / 2,
      oy = a ? e.clientY - tb.top : sy / 2;
    let moved = false,
      tgt = null,
      shown = -1;
    const lp = size ? 0 : longPress(e, n, () => tapTile(p, k, e, true));
    n.setPointerCapture(e.pointerId);
    n.onpointermove = (ev) => {
      const dx = ev.clientX - e.clientX,
        dy = ev.clientY - e.clientY;
      if (!moved && Math.abs(dx) + Math.abs(dy) < 6) return;
      moved = true;
      clearTimeout(lp);
      tile.classList.add("drag");
      if (size)
        tgt = {
          x: a.x,
          y: a.y,
          w: cl(Math.round((ev.clientX - b.left - pad) / sx) - a.x, 1, c - a.x),
          h: cl(Math.round((ev.clientY - b.top - pad) / sy) - a.y, 1, r - a.y),
        };
      else {
        tile.style.transform = "translate(" + dx + "px," + dy + "px)";
        if (tw > c || th > r) {
          tgt = null;
          gh.hidden = true;
          return;
        }
        tgt = {
          x: cl((ev.clientX - ox - b.left - pad) / sx, 0, c - tw),
          y: cl((ev.clientY - oy - b.top - pad) / sy, 0, r - th),
          w: tw,
          h: th,
        };
      }
      tgt.j = -1;
      tgt.ok = free(at, k, tgt, c, r);
      if (!tgt.ok && !size && a) {
        const s = swapPlan(at, k, tgt, c, r);
        if (s) {
          tgt.x = s.x;
          tgt.y = s.y;
          tgt.j = s.j;
          tgt.to = s.to;
          tgt.ok = true;
        }
      }
      if (shown !== tgt.j) {
        const q = shown >= 0 && g.querySelector('[data-g="' + shown + '"]');
        if (q) q.style.gridArea = garea(at[shown]);
        shown = tgt.j;
        const s = shown >= 0 && g.querySelector('[data-g="' + shown + '"]');
        if (s) s.style.gridArea = garea(tgt.to);
      }
      gh.hidden = false;
      gh.className = "dk-ghost" + (tgt.ok ? "" : " bad");
      gh.style.gridArea = tgt.y + 1 + "/" + (tgt.x + 1) + "/span " + tgt.h + "/span " + tgt.w;
    };
    n.onpointerup = n.onpointercancel = (ev) => {
      n.onpointermove = n.onpointerup = n.onpointercancel = null;
      clearTimeout(lp);
      if (!moved) return tapTile(p, k, ev, false);
      if (ev.type === "pointerup" && tgt && tgt.ok) {
        pinAll(p, at);
        if (tgt.j >= 0) setPos(p.tiles[tgt.j], cell(tgt.to.x, tgt.to.y, tgt.to.w, tgt.to.h));
        setPos(p.tiles[k], cell(tgt.x, tgt.y, tgt.w, tgt.h));
        sel = k;
        picked = p.tiles[k];
        if (more >= 0) more = k;
        setDirty(true);
      }
      renderPage();
    };
  }
  function renderTabs() {
    const ps = pages();
    if (cur >= ps.length) cur = Math.max(0, ps.length - 1);
    $("dkTabs").innerHTML =
      ps
        .map(
          (p, i) =>
            '<button type="button" class="chip page-tab' +
            (i === cur ? " on" : "") +
            '" data-i="' +
            i +
            '">' +
            (stackedAt(ps, i) ? "&#8595; " : "") +
            (p.home ? "&#8962; " : "") +
            esc(p.name || p.id) +
            "</button>",
        )
        .join("") + '<button type="button" class="chip page-tab" id="dkAddPage">+ Page</button>';
    $("dkTabs")
      .querySelectorAll("[data-i]")
      .forEach(
        (b) =>
          (b.onclick = () => {
            cur = +b.dataset.i;
            sel = -1;
            more = -1;
            render();
          }),
      );
    const full = deck.pages.length >= MAX_PAGES;
    $("dkAddPage").disabled = full;
    $("dkAddPage").title = full ? "The deck holds at most " + MAX_PAGES + " pages" : "";
    $("dkAddPage").onclick = () => {
      if (deck.pages.length >= MAX_PAGES) return;
      deck.pages.push({
        id: "p" + Date.now().toString(36),
        name: "New page",
        tiles: [],
      });
      cur = pages().length - 1;
      psetOpen = true;
      setDirty(true);
      render();
      if ($("dkPName")) $("dkPName").select();
    };
  }
  /* A page stacked below the one before it (same group) is in its column. */
  const stackedAt = (ps, i) => i > 0 && !!ps[i].group && ps[i].group === ps[i - 1].group;
  const columnRange = (ps, i) => {
    let start = i,
      end = i + 1;
    while (stackedAt(ps, start)) start--;
    while (end < ps.length && stackedAt(ps, end)) end++;
    return [start, end];
  };
  const canMovePage = (ps, i, dir) => {
    const [start, end] = columnRange(ps, i);
    return i > start ? dir < 0 || i + 1 < end : dir < 0 ? start > 0 : end < ps.length;
  };
  function movePage(dir) {
    const ps = pages(),
      p = ps[cur];
    if (!p || !canMovePage(ps, cur, dir)) return;
    let ordered = ps.slice();
    if (stackedAt(ps, cur)) {
      const j = cur + dir;
      [ordered[cur], ordered[j]] = [ordered[j], ordered[cur]];
    } else {
      const runs = [];
      ps.forEach((x, i) => {
        if (!stackedAt(ps, i)) runs.push([]);
        runs[runs.length - 1].push(x);
      });
      const i = runs.findIndex((run) => run[0] === p),
        j = i + dir;
      [runs[i], runs[j]] = [runs[j], runs[i]];
      /* Preserve every column boundary, including the gap left by the moved column. */
      runs.forEach((run, k) => {
        if (!k || !run[0].group || run[0].group !== runs[k - 1][0].group) return;
        if (run.length === 1) {
          delete run[0].group;
          return;
        }
        let g = run[0].id,
          n = 0;
        while (!g || ps.some((x) => x.group === g)) g = (run[0].id || "p") + "_" + ++n;
        run.forEach((x) => (x.group = g));
      });
      ordered = runs.flat();
    }
    const slots = ps.map((x) => deck.pages.indexOf(x));
    ordered.forEach((x, i) => (deck.pages[slots[i]] = x));
    cur = ordered.indexOf(p);
    setDirty(true);
    renderTabs();
    renderPage();
  }
  /* 2..max, plus the current value when a hand-edited deck went past max. */
  function gridOpts(max, v) {
    const ns = [];
    for (let n = Math.min(2, v); n <= Math.max(max, v); n++) if ((n >= 2 && n <= max) || n === v) ns.push(n);
    return ns.map((n) => "<option" + (n === v ? " selected" : "") + ">" + n + "</option>").join("");
  }
  /* The group bar: fields that set every selected tile at once. A value the tiles
   do not share shows as Auto with "Mixed" beside it. */
  /* The frame the selected tiles make up exactly (the group bar edits its look), else null. */
  let gframe = null;
  /* Orientations where tiles ts (those shown) cannot share a frame: the deck hides it there. */
  function frameMiss(p, ts) {
    const ks = ts.filter((t) => !hidT(t)).map((t) => p.tiles.indexOf(t)),
      keep = ori,
      miss = [];
    if (ks.length < 2) return miss;
    for (const o of ["landscape", "portrait"]) {
      ori = o;
      if (!frameBox(layout(p), ks)) miss.push(o);
    }
    ori = keep;
    return miss;
  }
  function groupBar(p, ps, at) {
    const ts = [...msel],
      mixed = (k) => !ts.every((t) => t[k] === ts[0][k]),
      onlyPrn = ts.every((t) => t.type === "printer"),
      f = {},
      fid = ts[0].frame;
    gframe = (fid && isSel(frameMates(p, ts[0])) && (p.frames || []).find((x) => x.id === fid)) || null;
    const can = !!gframe || !!frameBox(at, ts.map((t) => p.tiles.indexOf(t))),
      full = !gframe && (p.frames || []).length >= 8,
      miss = ts.length > 1 && can && !full ? frameMiss(p, gframe ? p.tiles.filter((t) => t.frame === fid) : ts) : [],
      missNote = miss.length
        ? '<br><span class="dk-warn" style="margin:0">Not shown in ' +
          miss.join(" or ") +
          ": there these tiles do not touch or another tile sits between them.</span>"
        : "";
    ["bgColor", "opacity", "clear", "color", "textColor"].forEach((k) => {
      if (!mixed(k) && ts[0][k] !== undefined) f[k] = ts[0][k];
    });
    const mx = (k) => (mixed(k) ? "Mixed" : ""),
      w0 = ts[0].when,
      k0 = whenKind(w0),
      wsame = ts.every((t) => whenKey(t.when) === whenKey(w0)),
      whens = whenOpts(wsame ? k0 : null, {
        noPc: ts.every((t) => t.type === "printer"),
        printer: prnOn() && (deck.printers || []).length > 0,
      });
    let h =
      '<div class="dk-tile sel dk-gbar"><div class="dk-tmain"><b>' +
      ts.length +
      (ts.length === 1 ? " tile" : " tiles") +
      ' selected</b><div class="dk-tsub">' +
      (gnote ? '<span class="dk-warn" style="margin:0">' + esc(gnote) + "</span>" : "Changes here apply to all of them.") +
      '</div></div><div class="dk-tact">';
    /* One section open at a time; gtab stays across renders. */
    const tabs = [["style", "Style"]];
    if (ts.length > 1 || gframe) tabs.push(["frame", "Frame"]);
    tabs.push(["show", "Show"]);
    if (ps.length > 1) tabs.push(["page", "Move / copy"]);
    if (!tabs.some((x) => x[0] === gtab)) gtab = "";
    h +=
      tabs
        .map(
          (x) =>
            '<button type="button" class="btn' +
            (gtab === x[0] ? " on" : "") +
            '" data-gt="' +
            x[0] +
            '" aria-expanded="' +
            (gtab === x[0]) +
            '">' +
            x[1] +
            "</button>",
        )
        .join("") +
      '<button type="button" class="btn btn-danger" id="dkGDel">Delete</button><button type="button" class="btn" id="dkGClr">Deselect</button></div>';
    if (!gtab) return h + "</div>";
    h += '<div class="dk-more">';
    if (gtab === "frame" && ts.length > 1)
      h +=
        '<div class="field wide"><label class="check-row standalone"><input type="checkbox" id="dkGFrame"' +
        (gframe ? " checked" : "") +
        (can && !full ? "" : " disabled") +
        '><span class="check-box"></span><span class="check-text"><strong>Frame</strong><span class="ct-hint">' +
        (full
          ? "A page holds at most 8 frames."
          : can
            ? "One card behind these tiles, which then lose their own background. A tap on one of them in the grid selects the frame, a second tap the tile."
            : "Only for tiles that touch each other with no other tile between them.") +
        missNote +
        "</span></span></label></div>";
    /* With a frame, Background and Opacity are the frame's: its tiles have none of their own. */
    const [bo, bk] = gframe ? [gframe, "f"] : [f, "m"];
    if (gtab === "style")
      h += grp(
      "Colours",
      colRow(
        bo,
        bk,
        "bgColor",
        gframe ? "Frame background" : "Background",
        themeBg(),
        "The " + (gframe ? "frame" : "tile") + " background; in Glass the tint of its glass, not used with No glass. Auto uses the theme.",
        {
          sw: ["#1A1D23", "#0B0E13", "#FFFFFF"].concat(SW),
          warn: gframe ? "" : mx("bgColor"),
          off: clearOn(bo),
        },
      ) +
        opRow(
          bo,
          bk,
          "opacity",
          gframe ? "Frame opacity" : "Opacity",
          "glassTint",
          10,
          "Glass only: how much of the background colour covers the picture. Auto = Glass look.",
        ) +
        (onlyPrn
          ? ""
          : colRow(f, "m", "color", "Accent colour", "#7DB5FF", "Each tile's accent (icon, metric name). Auto picks it per tile.", {
              warn: mx("color"),
            }) +
            colRow(f, "m", "textColor", "Text colour", "#E6E8EC", "Auto uses the theme text colour.", {
              sw: TXT.concat(SW),
              warn: mx("textColor") || readHint(f.textColor),
            })),
      true,
    );
    if (gtab === "frame" && gframe)
      h += grp(
        "Dividers",
        '<div class="field">' +
          lbl("Dividers", "A thin line between the tiles in the frame where they touch.") +
          '<select id="dkGDiv">' +
          [
            ["", "Off"],
            ["short", "Short"],
            ["full", "Full"],
          ]
            .map((o) => opt(o[0], o[1], (gframe.dividers || "") === o[0]))
            .join("") +
          "</select></div>" +
          (gframe.dividers
            ? '<div class="field">' +
              lbl("Direction") +
              '<select id="dkGDivA">' +
              [
                ["", "Both"],
                ["cols", "Between columns only"],
                ["rows", "Between rows only"],
              ]
                .map((o) => opt(o[0], o[1], (gframe.dividerAxis || "") === o[0]))
                .join("") +
              "</select></div>" +
              '<div class="field">' +
              lbl("Thickness") +
              '<select id="dkGDivW">' +
              [1, 2, 3].map((n) => opt(String(n), n + " px", (gframe.dividerWidth || 1) === n)).join("") +
              "</select></div>"
            : "") +
          (gframe.dividers
            ? colRow(gframe, "f", "dividerColor", "Divider colour", themeText(), "Auto: the theme text colour.", {
                sw: TXT.concat(SW),
              }) +
              opRow(
                gframe,
                "f",
                "dividerOpacity",
                "Divider opacity",
                "",
                gframe.dividerColor ? 100 : 15,
                "Auto: 15 % with the auto colour, else 100 %.",
              )
            : ""),
      );
    if (gtab === "frame" && gframe)
      h += grp(
        "Outline",
        '<div class="field">' +
          lbl("Outline", "A line round the whole frame.") +
          '<select id="dkGOut">' +
          [0, 1, 2].map((n) => opt(String(n), n ? n + " px" : "Off", (gframe.outline || 0) === n)).join("") +
          "</select></div>" +
          (gframe.outline
            ? colRow(gframe, "f", "outlineColor", "Outline colour", themeText(), "Auto: the theme text colour.", {
                sw: TXT.concat(SW),
              }) +
              opRow(
                gframe,
                "f",
                "outlineOpacity",
                "Outline opacity",
                "",
                gframe.outlineColor ? 100 : 25,
                "Auto: 25 % with the auto colour, else 100 %.",
              )
            : ""),
      );
    if (gtab === "show")
      h += grp(
      "Visibility",
      '<div class="field">' +
        lbl(
          "Show",
          "Sets the same condition on every selected tile (printer tiles skip the PC, sound and music ones).",
        ) +
        '<select id="dkGWhen">' +
        (wsame ? "" : '<option value="?" selected disabled>Mixed</option>') +
        whens.map((o) => opt(o[0], o[1], wsame && o[0] === k0)).join("") +
        "</select></div>" +
        (wsame && k0 === "printer" ? prnWhenHtml(w0, "g") : "") +
        (wsame && k0 === "entity" ? entWhenHtml(w0, "g") : ""),
    );
    if (gtab === "page")
      h += grp(
        "Page",
        '<div class="field wide">' +
          lbl(
            "Move or copy to",
            "The tiles keep their arrangement, at the same place when it is free there, otherwise at the first place where they all fit. If there is no such place they go wherever there is room.",
          ) +
          '<div class="dk-row"><select id="dkGPg" style="width:auto">' +
          ps.map((q, i) => (i === cur ? "" : opt(String(i), q.name || q.id, false))).join("") +
          '</select><button type="button" class="btn" id="dkGMv">Move</button><button type="button" class="btn" id="dkGCp">Copy</button></div></div>',
        true,
      );
    return h + "</div></div>";
  }
  /* Move or copy the selected tiles to page q, keeping their arrangement in each
   orientation where it fits there; where it does not they lose their cells and flow. */
  function groupTo(p, q, copy) {
    const ts = p.tiles.filter((t) => msel.has(t)),
      keep = ori,
      plan = {};
    for (const o of ["landscape", "portrait"]) {
      ori = o;
      plan[o] = null;
      const as = layout(p),
        aq = layout(q),
        [gc, gr] = grid(q),
        c = gc * 2,
        r = gr * 2,
        rs = ts.map((t) => as[p.tiles.indexOf(t)]);
      if (rs.some((a) => !a)) continue;
      const x0 = Math.min(...rs.map((a) => a.x)),
        y0 = Math.min(...rs.map((a) => a.y)),
        fitAt = (x, y) => rs.every((a) => free(aq, -1, { x: a.x - x0 + x, y: a.y - y0 + y, w: a.w, h: a.h }, c, r));
      let spot = fitAt(x0, y0) ? [x0, y0] : null;
      for (let y = 0; y < r && !spot; y++) for (let x = 0; x < c && !spot; x++) if (fitAt(x, y)) spot = [x, y];
      if (!spot) continue;
      pinAll(q, aq);
      plan[o] = rs.map((a) => cell(a.x - x0 + spot[0], a.y - y0 + spot[1], a.w, a.h));
    }
    ori = keep;
    /* Their frames go along under ids free on q. */
    const fmap = {};
    ts.forEach((t) => {
      const f = t.frame && !fmap[t.frame] && (p.frames || []).find((x) => x.id === t.frame);
      if (!f) return;
      let n = 1;
      while ((q.frames || []).some((x) => x.id === "f" + n)) n++;
      fmap[t.frame] = "f" + n;
      q.frames = (q.frames || []).concat([Object.assign({}, f, { id: "f" + n })]);
    });
    const out = ts.map((t0, j) => {
      const t = copy ? JSON.parse(JSON.stringify(t0)) : t0;
      if (t.frame) t.frame = fmap[t.frame];
      t.pos = t.pos || {};
      for (const o of ["landscape", "portrait"]) {
        if (plan[o]) t.pos[o] = plan[o][j];
        else if (t.pos[o]) {
          delete t.pos[o].x;
          delete t.pos[o].y;
          if (!Object.keys(t.pos[o]).length) delete t.pos[o];
        }
      }
      if (!Object.keys(t.pos).length) delete t.pos;
      if (t.id) {
        let id = t.id,
          n = 2;
        while (q.tiles.some((x) => x.id === id)) id = t.id + "_" + n++;
        t.id = id;
      }
      q.tiles.push(t);
      return t;
    });
    if (!copy) p.tiles = p.tiles.filter((t) => !msel.has(t));
    pruneFrames(p);
    pruneFrames(q);
    msel.clear();
    out.forEach((t) => msel.add(t));
    return !!plan[ori];
  }
  function tilePicker() {
    const entry = (id, label) => `<button type="button" class="btn" id="${id}">${label}</button>`;
    const group = (title, buttons) =>
      `<div class="field"><h3 class="field-label">${title}</h3><div class="dk-row">${buttons}</div></div>`;
    return (
      '<div class="card hidden" id="dkAddPanel" style="margin-bottom:12px">' +
      (window.snHa ? group("Home Assistant", entry("dkAddTile", "Tile from Home Assistant")) : "") +
      (window.snPc
        ? group(
            "PC",
            entry("dkAddPc", "PC metric") + entry("dkAddPcCmd", "PC control") + entry("dkAddPcVol", "PC volume"),
          )
        : "") +
      (prnOn() && (deck.printers || []).length ? group("Printers", entry("dkAddPrinter", "Printer tile")) : "") +
      (window.snPc || window.snHa
        ? group(
            "Media",
            entry("dkAddMedia", "Now playing") + (window.snPc ? entry("dkAddViz", "Visualizer") : ""),
          )
        : "") +
      group("Clock &amp; weather", entry("dkAddClock", "Clock") + entry("dkAddWeather", "Weather")) +
      group(
        "Other",
        entry("dkAddHttp", "Button") +
          entry("dkAddDev", "Deck metric") +
          entry("dkAddHttpSensor", "HTTP sensor") +
          (window.snAgent ? entry("dkAddAgent", "AI agent") : ""),
      ) +
      "</div>"
    );
  }
  const tilePickerOpen = () => !!document.querySelector('.page.active #dkAddToggle[aria-expanded="true"]');
  function setTilePickerOpen(open) {
    $("dkAddPanel").classList.toggle("hidden", !open);
    $("dkAddToggle").setAttribute("aria-expanded", String(open));
  }
  document.addEventListener("keydown", (e) => {
    if (e.key !== "Escape" || !tilePickerOpen()) return;
    setTilePickerOpen(false);
    $("dkAddToggle").focus();
  });
  /* Shown once in the group bar after a move or copy that could not keep the arrangement. */
  let gnote = "";
  /* The open section of the group bar: style, frame, show, page or "" (none). */
  let gtab = "";
  /* Page settings fold away; a new page opens them so it can be named. */
  let psetOpen = false;
  function pageSummary(p, c, r, land) {
    const ps = pages(),
      w = p.when,
      k = whenKind(w),
      o = WHEN_OPTS.find((x) => x[0] === k);
    let shown = k ? (o ? o[1] : k).replace(/^Only w/, "W") : "Always shown";
    if (k === "entity" && w.entity) {
      const st = String(w.state || "on");
      shown = "While " + w.entity + (st[0] === "!" ? " is not " + st.slice(1) : " is " + st);
    }
    if (k === "printer") {
      const pr = w.printer === "*" ? { name: "any printer" } : (deck.printers || []).find((x) => x.id === w.printer);
      shown = "While " + (pr ? pr.name || pr.id : w.printer || "a printer") + " is " + (w.state === "printing" ? "printing" : "on");
    }
    return [
      p.name || p.id,
      c + "x" + r,
      land ? "Landscape" : "Portrait",
      shown,
      p.home ? "Home" : "",
      stackedAt(ps, ps.indexOf(p)) ? "Below the previous page" : "",
    ]
      .filter(Boolean)
      .join(" · ");
  }
  function renderPage() {
    const ps = pages();
    const el = $("dkPage");
    if (!ps.length) {
      el.innerHTML = '<p class="dk-empty">No deck pages. Add one with "+ Page".</p>';
      return;
    }
    const p = ps[cur];
    /* sel and more are indexes into one page: drop them when another page shows. */
    if (p !== selPage) {
      selPage = p;
      sel = more = -1;
      moreFrame = null;
    }
    for (const t of msel) if (!p.tiles.includes(t) || hidT(t)) msel.delete(t);
    const top = msel.size ? -1 : p.tiles.indexOf(picked);
    if (top < 0 || top !== sel || hidT(picked)) picked = null;
    const [c, r] = grid(p),
      land = ori === "landscape",
      pick = (scr.pick || { landscape: [6, 4], portrait: [4, 6] })[ori],
      at = layout(p),
      lost = p.tiles.map((t, k) => k).filter((k) => !at[k] && !hidT(p.tiles[k]));
    let cells = 0;
    at.forEach((a) => {
      if (a) cells += (a.w * a.h) / 4;
    });
    /* Wide windows: page settings in two columns, the right one lined up with the tile list. */
    const oriHint =
      "Every page keeps a landscape and a portrait layout; the editor shows the one of the deck's rotation. To edit the other, turn the deck in Appearance > Rotation.";
    let h =
      '<div class="dk-bar"><button type="button" class="btn btn-accent" id="dkAddToggle" aria-expanded="false" aria-controls="dkAddPanel">+ Add tile</button>' +
      '<button type="button" class="btn' +
      (psetOpen ? " on" : "") +
      '" id="dkPsetT" aria-expanded="' +
      psetOpen +
      '" aria-controls="dkPset">Page settings</button><span class="dk-psum">' +
      esc(pageSummary(p, c, r, land)) +
      "</span></div>" +
      tilePicker() +
      '<div class="dk-pset' +
      (psetOpen ? "" : " hidden") +
      '" id="dkPset"><div class="dk-pcol"><div class="field" style="margin-bottom:12px"><div class="dk-row"><span class="field-label" style="margin:0">Layout<button type="button" class="tip-btn" data-tg title="' +
      esc(oriHint) +
      '">?</button></span><span>' +
      (land ? "Landscape" : "Portrait") +
      ', as on the deck</span></div><p class="field-hint tip">' +
      esc(oriHint) +
      "</p></div>";
    h +=
      '<div class="grid-2 dk-phead"><div class="field"><label class="field-label">Page name</label><input type="text" id="dkPName" value="' +
      esc(p.name || "") +
      '"></div><div class="field"><label class="field-label">Grid (columns x rows)</label><div class="dk-row"><select id="dkPCols" style="width:auto">' +
      gridOpts(pick[0], c) +
      '</select><span>x</span><select id="dkPRows" style="width:auto">' +
      gridOpts(pick[1], r) +
      '</select><button type="button" class="btn" id="dkPLeft" style="margin-left:auto">Move left</button><button type="button" class="btn" id="dkPRight">Move right</button><button type="button" class="btn" id="dkPDup">Duplicate</button><button type="button" class="btn btn-danger" id="dkPDel">Delete page</button></div></div></div></div><div class="dk-pcol">';
    h += pageWhenField(p);
    h +=
      '<label class="check-row standalone"><input type="checkbox" id="dkPStack"' +
      (stackedAt(ps, cur) ? " checked" : "") +
      (cur === 0 ? " disabled" : "") +
      '><span class="check-box"></span><span class="check-text"><strong>Below the previous page</strong><span class="ct-hint">Stacked pages form one column: swipe up and down between them, left and right to the next column. Move left/right moves a column head with its column, or swaps a stacked page within its column.</span></span></label>' +
      '<label class="check-row standalone"><input type="checkbox" id="dkPHome"' +
      (p.home ? " checked" : "") +
      '><span class="check-box"></span><span class="check-text"><strong>Home page</strong><span class="ct-hint">The deck starts on this page after power-on or a restart, and falls back to it when a shown page goes away. Only one page is home; while it is hidden (a condition or a printer that is off) the first page takes its place.</span></span></label></div></div>' +
      whenBar(p);
    let g = "";
    for (let y = 0; y < r; y++)
      for (let x = 0; x < c; x++)
        g +=
          '<div class="dk-cell" style="grid-area:' +
          (2 * y + 1) +
          "/" +
          (2 * x + 1) +
          '/span 2/span 2"></div>';
    const hd = headerOn ? 30 : 0;
    /* Wide windows: grid preview (sticky) left, tile list right; narrow: stacked. */
    h +=
      '<div class="dk-split"><div class="dk-left"><div class="dk-grid' +
      (land ? "" : " pt") +
      '" id="dkGrid" style="grid-template-columns:repeat(' +
      2 * c +
      ",minmax(0,1fr));grid-template-rows:repeat(" +
      2 * r +
      ",minmax(0,1fr));aspect-ratio:" +
      (land ? scr.w : scr.h) +
      "/" +
      ((land ? scr.h : scr.w) - hd) +
      '">' +
      g +
      (p.frames || [])
        .map((f) => {
          const b = frameBox(
            at,
            p.tiles.map((t, k) => k).filter((k) => p.tiles[k].frame === f.id && at[k]),
          );
          return b
            ? '<div class="dk-frame" style="grid-area:' +
                garea(b) +
                (f.bgColor ? ";background:" + rgba(f.bgColor, 0.35) : "") +
                (f.outline
                  ? ";box-shadow:inset 0 0 0 " +
                    f.outline +
                    "px " +
                    (f.outlineColor
                      ? rgba(f.outlineColor, (f.outlineOpacity != null ? f.outlineOpacity : 100) / 100)
                      : "var(--mute)")
                  : "") +
                '"></div>' +
                divLines(f, b, p.tiles.map((t, k) => k).filter((k) => p.tiles[k].frame === f.id && at[k]).map((k) => at[k]))
            : "";
        })
        .join("") +
      p.tiles.map((t, k) => (at[k] ? gtile(t, k, at[k]) : "")).join("") +
      '<div class="dk-ghost" id="dkGhost" hidden></div><div class="dk-band" id="dkBand" hidden></div></div>';
    if (lost.length)
      h +=
        '<p class="dk-cap over">No room on the page for these: drag one to a free place, make it smaller or remove it.</p><div class="dk-tray">' +
        lost.map((k) => gtile(p.tiles[k], k, null)).join("") +
        "</div>";
    h +=
      '<p class="field-hint">Drag a tile to move it, or onto another tile, which then moves to where the dragged one was; the corner handle resizes. Both go in half-cell steps. Tap a tile to put its settings first in the list. To select several, Ctrl+click or long-press them, or drag across them from an empty cell: they then move together and share one set of settings.</p>';
    if (sel >= 0 && p.tiles[sel] && ps.length > 1)
      h +=
        '<div class="dk-row"><span class="dk-tsub" style="margin:0">Move the selected tile to</span><select id="dkMvPg" style="width:auto">' +
        ps.map((q, i) => (i === cur ? "" : opt(String(i), q.name || q.id, false))).join("") +
        '</select><button type="button" class="btn" id="dkMv">Move</button></div>';
    const rows = p.tiles
        .map((t, i) => {
          if (t.type === "metric") return metricRow(t, i);
          if (t.type === "clock") return clockRow(t, i);
          if (t.type === "media") return mediaRow(t, i);
          if (t.type === "viz") return vizRow(t, i);
          if (t.type === "weather") return weatherRow(t, i);
          if (t.type === "agent") return agentRow(t, i);
          if (isPcVol(t)) return pcVolRow(t, i);
          if (t.type === "printer") return offT(t) ? "" : printerRow(t, i);
          const d = domainOf(t.entity);
          const en = entMap[t.entity];
          const nm = en && en.name ? en.name : t.entity || (isHttpSensor(t) ? "HTTP sensor" : "No entity");
          const cp = iconOptional(t) ? iconCp(t.icon) : tileCp(t);
          const acts = isHttpSensor(t)
            ? ""
            : [t.tap && "Tap: " + actText(t.tap), t.hold && "Hold: " + actText(t.hold)].filter(Boolean).join(" \u00b7 ");
          return (
            '<div class="dk-tile' +
            (i === sel ? " sel" : "") +
            '"><button type="button" class="dk-ic' +
            (cp ? " mdi" : "") +
            '" data-ic="' +
            i +
            '" title="' +
            esc(t.icon === "none" ? "No icon" : cp ? t.icon || (en && en.icon) || "automatic" : "Choose an icon") +
            '" style="background:' +
            (t.color || COL[d] || "#7DB5FF") +
            '">' +
            (cp ? String.fromCodePoint(cp) : esc((d || "?").slice(0, 2).toUpperCase())) +
            '</button><div class="dk-tmain"><input type="text" data-l="' +
            i +
            '" value="' +
            esc(t.label === "" ? " " : t.label || "") +
            '" placeholder="' +
            esc(nm) +
            '"><div class="dk-tsub">' +
            esc(
              t.entity ||
                (isHttpSensor(t) ? "HTTP sensor" + (t.http.path ? ": " + t.http.path : "") : acts || "no entity"),
            ) +
            (en && en.state ? " - " + esc(en.state) + (en.unit ? " " + esc(en.unit) : "") : "") +
            "</div>" +
            (t.entity && acts ? '<div class="dk-tsub" style="margin-top:2px">' + esc(acts) + "</div>" : "") +
            "</div>" +
            '<div class="dk-tact">' +
            (isHttpSensor(t)
              ? "<span>HTTP sensor</span>"
              : '<select data-t="' +
                i +
                '"><option value="toggle"' +
                (t.type === "toggle" ? " selected" : "") +
                ">" +
                (d === "climate" ? "Thermostat" : "Switch") +
                '</option><option value="action"' +
                (t.type === "action" ? " selected" : "") +
                '>Button</option><option value="sensor"' +
                (t.type === "sensor" ? " selected" : "") +
                ">Sensor</option>" +
                (SLIDER.includes(d) || t.type === "slider"
                  ? '<option value="slider"' + (t.type === "slider" ? " selected" : "") + ">Slider</option>"
                  : "") +
                (d === "cover" || t.type === "cover"
                  ? '<option value="cover"' + (t.type === "cover" ? " selected" : "") + ">Cover</option>"
                  : "") +
                "</select>") +
            sizeSel(t, i) +
            (isHttpSensor(t) || t.type === "action"
              ? ""
              : '<button type="button" class="btn" data-e="' + i + '">Entity</button>') +
            '<button type="button" class="btn' +
            (i === more ? " on" : "") +
            '" data-mo="' +
            i +
            '" title="More options">Edit</button><button type="button" class="btn" data-u="' +
            i +
            '" title="Move up">&#8593;</button><button type="button" class="btn" data-x="' +
            i +
            '" title="Remove">&#215;</button></div>' +
            (isHttpSensor(t) && i === more ? httpSensorFields(t, i) : "") +
            (i === more ? moreRow(t, i) : "") +
            "</div>"
          );
        });
    h +=
      '</div><div class="dk-right">' +
      (msel.size ? groupBar(p, ps, at) : "") +
      (picked
        ? '<div class="dk-picked"><span class="dk-sec">Selected tile</span>' + rows.splice(top, 1)[0] + "</div>"
        : "") +
      '<div class="dk-tiles" id="dkTiles">' +
      rows.join("") +
      "</div>";
    h +=
      '<p class="dk-cap">' +
      +cells.toFixed(2) +
      " of " +
      c * r +
      " cells used</p>" +
      pcList() +
      '<p class="field-hint">Chart and Bar need a wide tile (2x1 on most grids, a 2x0.5 one fits them in a row between the name and the number, a narrower one shows the number), so picking one makes a 1x1 tile 2x1.</p></div></div>';
    el.innerHTML = h;
    /* Folded hints first: the rows must be in their place before anything scrolls to them. */
    if (window.snFoldTips) window.snFoldTips();
    if (showPicked) {
      showPicked = false;
      scrollToRow(".dk-picked .dk-tile");
    }
    /* A click on a row's free area selects its tile in the preview. */
    el.querySelectorAll("#dkTiles > .dk-tile").forEach((row) => {
      const x = row.querySelector("[data-x]");
      if (x)
        row.onclick = (e) => {
          const k = +x.dataset.x;
          if (k === sel || e.target.closest("input,select,button,textarea,a,label,.dk-more")) return;
          msel.clear();
          sel = k;
          picked = null;
          if (more >= 0) more = k;
          /* The block above goes away: scroll so the clicked row stays where it was. */
          const y = row.getBoundingClientRect().top;
          renderPage();
          const del = document.querySelector('#dkTiles [data-x="' + k + '"]');
          if (del) window.scrollBy({ top: del.closest(".dk-tile").getBoundingClientRect().top - y, behavior: "instant" });
        };
    });
    const psum = () => (el.querySelector(".dk-psum").textContent = pageSummary(p, c, r, land));
    $("dkPName").oninput = (e) => {
      p.name = e.target.value;
      setDirty(true);
      renderTabs();
      psum();
    };
    /* Another page: same size, first free place there (its cells are dropped). */
    if ($("dkMv"))
      $("dkMv").onclick = () => {
        const q = ps[+$("dkMvPg").value];
        if (!q || !tileRoom(q, 1)) return;
        const t = p.tiles.splice(sel, 1)[0];
        Object.keys(t.pos || {}).forEach((o) => {
          delete t.pos[o].x;
          delete t.pos[o].y;
          if (!Object.keys(t.pos[o]).length) delete t.pos[o];
        });
        if (t.pos && !Object.keys(t.pos).length) delete t.pos;
        let id = t.id,
          n = 2;
        while (q.tiles.some((x) => x.id === id)) id = t.id + "_" + n++;
        t.id = id;
        q.tiles.push(t);
        sel = -1;
        more = -1;
        setDirty(true);
        renderPage();
      };
    if ($("dkAddPrinter"))
      $("dkAddPrinter").onclick = () => {
        const t = {
          id: "pr" + Date.now().toString(36),
          type: "printer",
          printer: deck.printers[0].id,
          show: "hero",
        };
        setSize(t, "2x1");
        addTile(p, t);
        setDirty(true);
        renderPage();
      };
    el.querySelectorAll("[data-pt]").forEach(
      (x) =>
        (x.onchange = () => {
          const t = p.tiles[+x.dataset.pt],
            w = t.when;
          if (w && typeof w === "object" && w.printer === t.printer) w.printer = x.value;
          t.printer = x.value;
          setDirty(true);
          renderPage();
        }),
    );
    el.querySelectorAll("[data-psh]").forEach(
      (x) =>
        (x.onchange = () => {
          const t = p.tiles[+x.dataset.psh];
          if (x.value !== "temp") t.show = x.value;
          else if (!isTempShow(t.show)) t.show = "nozzle";
          if (t.show !== "nozzle") delete t.nozzle;
          if (x.value === "ams") t.unit = t.unit || 1;
          else if (x.value === "ams_climate") t.unit = t.unit ?? 1;
          else delete t.unit;
          if (x.value !== "fan") delete t.fan;
          if (x.value !== "ams_climate") {
            delete t.view;
            delete t.drying;
          }
          setDirty(true);
          renderPage();
        }),
    );
    el.querySelectorAll("[data-ptemp]").forEach(
      (x) =>
        (x.onchange = () => {
          const t = p.tiles[+x.dataset.ptemp];
          t.show = x.value.startsWith("nozzle") ? "nozzle" : x.value;
          if (x.value === "nozzle_left") t.nozzle = "left";
          else if (x.value === "nozzle_auto") t.nozzle = "auto";
          else delete t.nozzle;
          setDirty(true);
          renderPage();
        }),
    );
    el.querySelectorAll("[data-pau]").forEach(
      (x) =>
        (x.onchange = () => {
          p.tiles[+x.dataset.pau].unit = +x.value;
          setDirty(true);
          renderPage();
        }),
    );
    el.querySelectorAll("[data-pfan]").forEach(
      (x) =>
        (x.onchange = () => {
          const t = p.tiles[+x.dataset.pfan];
          if (x.value === "part") delete t.fan;
          else t.fan = x.value;
          setDirty(true);
          renderPage();
        }),
    );
    el.querySelectorAll("[data-pav]").forEach(
      (x) =>
        (x.onchange = () => {
          const t = p.tiles[+x.dataset.pav];
          if (x.value === "humidity") delete t.view;
          else t.view = x.value;
          if (x.value === "drying") delete t.drying;
          setDirty(true);
          renderPage();
        }),
    );
    el.querySelectorAll("[data-pdry]").forEach(
      (x) =>
        (x.onchange = () => {
          const t = p.tiles[+x.dataset.pdry];
          if (x.checked) delete t.drying;
          else t.drying = false;
          setDirty(true);
          renderPage();
        }),
    );
    const setGrid = (gc, gr) => {
      p.layouts = p.layouts || {};
      p.layouts[ori] = { cols: gc, rows: gr };
      setDirty(true);
      renderPage();
    };
    $("dkPCols").onchange = (e) => setGrid(+e.target.value, r);
    $("dkPRows").onchange = (e) => setGrid(c, +e.target.value);
    el.querySelectorAll("[data-g]").forEach(
      (n) => (n.onpointerdown = (e) => gdrag(e, p, at, +n.dataset.g, false)),
    );
    el.querySelectorAll("[data-rs]").forEach(
      (n) => (n.onpointerdown = (e) => gdrag(e, p, at, +n.dataset.rs, true)),
    );
    $("dkGrid").onpointerdown = (e) => {
      if (!e.target.closest(".dk-gt")) gband(e, p, at);
    };
    if (msel.size) {
      $("dkGClr").onclick = () => {
        msel.clear();
        renderPage();
      };
      el.querySelectorAll("[data-gt]").forEach(
        (b) =>
          (b.onclick = () => {
            gtab = gtab === b.dataset.gt ? "" : b.dataset.gt;
            renderPage();
          }),
      );
      if ($("dkGFrame"))
        $("dkGFrame").onchange = (e) => {
          if (e.target.checked) {
            let n = 1;
            while ((p.frames || []).some((f) => f.id === "f" + n)) n++;
            p.frames = (p.frames || []).concat([{ id: "f" + n }]);
            msel.forEach((t) => (t.frame = "f" + n));
          } else msel.forEach((t) => delete t.frame);
          pruneFrames(p);
          setDirty(true);
          renderPage();
        };
      if ($("dkGDivA"))
        $("dkGDivA").onchange = (e) => {
          if (e.target.value) gframe.dividerAxis = e.target.value;
          else delete gframe.dividerAxis;
          setDirty(true);
          renderPage();
        };
      if ($("dkGOut"))
        $("dkGOut").onchange = (e) => {
          if (+e.target.value) gframe.outline = +e.target.value;
          else {
            delete gframe.outline;
            delete gframe.outlineColor;
            delete gframe.outlineOpacity;
          }
          setDirty(true);
          renderPage();
        };
      if ($("dkGDivW"))
        $("dkGDivW").onchange = (e) => {
          if (+e.target.value > 1) gframe.dividerWidth = +e.target.value;
          else delete gframe.dividerWidth;
          setDirty(true);
          renderPage();
        };
      if ($("dkGDiv"))
        $("dkGDiv").onchange = (e) => {
          if (e.target.value) gframe.dividers = e.target.value;
          else {
            delete gframe.dividers;
            delete gframe.dividerColor;
            delete gframe.dividerWidth;
            delete gframe.dividerOpacity;
            delete gframe.dividerAxis;
          }
          setDirty(true);
          renderPage();
        };
      /* A newly hidden tile would drop out of the selection: the preview switches to show it. */
      if ($("dkGWhen"))
      $("dkGWhen").onchange = (e) => {
        const v = e.target.value,
          ids = new Set([...msel].filter((t) => t.type === "printer").map((t) => t.printer)),
          prn = ids.size === 1 ? [...ids][0] : "",
          ents = new Set([...msel].map((t) => t.entity)),
          ent = ents.size === 1 && domainOf([...ents][0]) ? [...ents][0] : "";
        msel.forEach((t) => {
          if (t.type === "printer" && PC_WHEN.test(v)) return;
          if (v) t.when = newWhen(v, ent, prn);
          else delete t.when;
          const w = whenOf(t);
          if (w) pv[w.k] = !w.neg;
        });
        setDirty(true);
        renderPage();
      };
      const toPage = (copy) => {
        const q = ps[+$("dkGPg").value];
        if (!q || !tileRoom(q, q === p && !copy ? 0 : msel.size)) return;
        gnote = groupTo(p, q, copy)
          ? ""
          : "They did not fit together on " + (q.name || q.id) + "; move them into place.";
        cur = ps.indexOf(q);
        sel = -1;
        more = -1;
        setDirty(true);
        render();
        gnote = "";
      };
      if ($("dkGMv")) {
        $("dkGMv").onclick = () => toPage(false);
        $("dkGCp").onclick = () => toPage(true);
      }
      $("dkGDel").onclick = () => {
        if (!confirm("Remove " + msel.size + (msel.size === 1 ? " tile?" : " tiles?"))) return;
        p.tiles = p.tiles.filter((t) => !msel.has(t));
        pruneFrames(p);
        msel.clear();
        sel = -1;
        more = -1;
        setDirty(true);
        renderPage();
      };
    }
    /* The page and the pages stacked under it move together. */
    $("dkPStack").onchange = (e) => {
      const prev = ps[cur - 1];
      if (!prev) return;
      let end = cur + 1;
      while (end < ps.length && stackedAt(ps, end)) end++;
      const run = ps.slice(cur, end);
      if (e.target.checked) {
        const g = prev.group || prev.id;
        prev.group = g;
        run.forEach((x) => (x.group = g));
      } else if (run.length > 1) run.forEach((x) => (x.group = p.id));
      else delete p.group;
      setDirty(true);
      renderTabs();
      renderPage();
    };
    $("dkPHome").onchange = (e) => {
      deck.pages.forEach((x) => delete x.home);
      if (e.target.checked) p.home = true;
      setDirty(true);
      renderTabs();
      psum();
    };
    $("dkPLeft").disabled = !canMovePage(ps, cur, -1);
    $("dkPRight").disabled = !canMovePage(ps, cur, 1);
    $("dkPLeft").onclick = () => movePage(-1);
    $("dkPRight").onclick = () => movePage(1);
    /* The copy is a plain page after this page's column: stacking, conditions and
     the printer link stay with the original. */
    $("dkPDup").disabled = deck.pages.length >= MAX_PAGES;
    $("dkPDup").title = $("dkPDup").disabled ? "The deck holds at most " + MAX_PAGES + " pages" : "";
    $("dkPDup").onclick = () => {
      const copy = JSON.parse(JSON.stringify(p));
      ["group", "when", "auto", "printerPage", "home"].forEach((k) => delete copy[k]);
      copy.id = "p" + Date.now().toString(36);
      copy.name = (p.name || p.id) + " copy";
      let end = cur + 1;
      while (end < ps.length && stackedAt(ps, end)) end++;
      deck.pages.splice(deck.pages.indexOf(ps[end - 1]) + 1, 0, copy);
      cur = pages().indexOf(copy);
      sel = -1;
      more = -1;
      setDirty(true);
      render();
    };
    /* The deck needs one page at least. */
    $("dkPDel").disabled = deck.pages.length <= 1;
    $("dkPDel").title = $("dkPDel").disabled ? "The deck needs at least one page" : "";
    $("dkPDel").onclick = () => {
      /* Go to page tiles that open it would keep a dead id: they do nothing instead. */
      const links = [];
      deck.pages.forEach((q) =>
        q.tiles.forEach((t) => ["tap", "hold"].forEach((k) => t[k] && t[k].action === "page" && t[k].page === p.id && links.push([t, k]))),
      );
      if (
        !confirm(
          'Delete the page "' + (p.name || p.id) + '"?' +
            (links.length ? "\n" + links.length + (links.length > 1 ? " tiles open" : " tile opens") + " it; they will do nothing." : ""),
        )
      )
        return;
      links.forEach(([t, k]) => (t[k] = { action: "none" }));
      deck.pages.splice(deck.pages.indexOf(p), 1);
      cur = 0;
      setDirty(true);
      render();
    };
    el.querySelectorAll("[data-l]").forEach(
      (x) =>
        (x.oninput = (e) => {
          const t = p.tiles[+x.dataset.l];
          const v = e.target.value.trim();
          /* Blank but not empty (a space): no name on the tile. */
          if (v || e.target.value) t.label = v;
          else delete t.label;
          setDirty(true);
        }),
    );
    el.querySelectorAll("[data-t]").forEach(
      (x) =>
        (x.onchange = (e) => {
          const t = p.tiles[+x.dataset.t];
          t.type = e.target.value;
          if (t.type !== "action") delete t.tap;
          setDirty(true);
          renderPage();
        }),
    );
    el.querySelectorAll("[data-s]").forEach(
      (x) =>
        (x.onchange = (e) => {
          setSize(p.tiles[+x.dataset.s], e.target.value);
          setDirty(true);
          renderPage();
        }),
    );
    el.querySelectorAll("[data-e]").forEach((x) => (x.onclick = () => openPicker(+x.dataset.e)));
    el.querySelectorAll("[data-ep]").forEach((x) => (x.onclick = () => openPicker(+x.dataset.ep, false, true)));
    el.querySelectorAll("[data-ex]").forEach(
      (x) =>
        (x.onclick = () => {
          delete p.tiles[+x.dataset.ex].entity;
          setDirty(true);
          renderPage();
        }),
    );
    el.querySelectorAll("[data-ic]").forEach((x) => (x.onclick = () => openIcons(+x.dataset.ic)));
    el.querySelectorAll("[data-u]").forEach(
      (x) =>
        (x.onclick = () => {
          const i = +x.dataset.u;
          if (i < 1) return;
          const t = p.tiles.splice(i, 1)[0];
          p.tiles.splice(i - 1, 0, t);
          sel = p.tiles.indexOf(picked);
          more = -1;
          setDirty(true);
          renderPage();
        }),
    );
    el.querySelectorAll("[data-x]").forEach(
      (x) =>
        (x.onclick = () => {
          const t = p.tiles[+x.dataset.x];
          if (!confirm('Remove the tile "' + (t.label || t.id) + '"?')) return;
          p.tiles.splice(+x.dataset.x, 1);
          pruneFrames(p);
          sel = p.tiles.indexOf(picked);
          more = -1;
          setDirty(true);
          renderPage();
        }),
    );
    el.querySelectorAll("[data-mo]").forEach(
      (x) =>
        (x.onclick = () => {
          const i = +x.dataset.mo;
          more = more === i ? -1 : i;
          renderPage();
        }),
    );
    el.querySelectorAll("[data-pv]").forEach(
      (b) =>
        (b.onclick = () => {
          pv[b.dataset.pv] = b.dataset.pvv === "1";
          sel = -1;
          renderPage();
        }),
    );
    el.querySelectorAll("[data-wh]").forEach(
      (x) =>
        (x.onchange = (e) => {
          const t = p.tiles[+x.dataset.wh],
            v = e.target.value;
          if (!v) delete t.when;
          else t.when = newWhen(v, domainOf(t.entity) ? t.entity : "", t.printer);
          setDirty(true);
          renderPage();
        }),
    );
    /* Change the condition behind key; a selection stays shown in the preview, as in dkGWhen. */
    const whenEdit = (key, fn) => {
      const ts = key === "g" ? [...msel] : [key === "p" ? p : p.tiles[+key]];
      ts.forEach((t) => {
        fn(t.when);
        const c = whenOf(t);
        if (key === "g") pv[c.k] = !c.neg;
      });
      setDirty(true);
    };
    el.querySelectorAll("[data-wpr]").forEach(
      (x) =>
        (x.onchange = (e) => {
          whenEdit(x.dataset.wpr, (w) => (w.printer = e.target.value));
          renderPage();
        }),
    );
    el.querySelectorAll("[data-wpst]").forEach(
      (x) =>
        (x.onchange = (e) => {
          whenEdit(x.dataset.wpst, (w) => {
            w.state = e.target.value;
            if (w.state === "printing") w.idle = w.idle === undefined ? 30 : w.idle;
            else delete w.idle;
          });
          renderPage();
        }),
    );
    el.querySelectorAll("[data-wpi]").forEach((x) => {
      x.oninput = (e) => {
        whenEdit(x.dataset.wpi, (w) => (w.idle = Math.max(0, Math.min(1440, parseInt(e.target.value, 10) || 0))));
      };
    });
    el.querySelectorAll("[data-we]").forEach((x) => {
      x.oninput = (e) => {
        whenEdit(x.dataset.we, (w) => (w.entity = e.target.value.trim()));
        psum();
      };
      x.onchange = () => renderPage();
    });
    const isNot = (w) => String(w.state || "")[0] === "!";
    el.querySelectorAll("[data-wn]").forEach(
      (x) =>
        (x.onchange = (e) => {
          whenEdit(x.dataset.wn, (w) => (w.state = e.target.value + String(w.state || "").slice(isNot(w) ? 1 : 0)));
          renderPage();
        }),
    );
    el.querySelectorAll("[data-ws]").forEach((x) => {
      x.oninput = (e) => {
        whenEdit(x.dataset.ws, (w) => (w.state = (isNot(w) ? "!" : "") + e.target.value.trim()));
        psum();
      };
      x.onchange = () => renderPage();
    });
    el.querySelectorAll("[data-cf]").forEach(
      (x) =>
        (x.onchange = (e) => {
          const t = p.tiles[+x.dataset.cf];
          if (e.target.value) t.confirm = e.target.value;
          else delete t.confirm;
          setDirty(true);
        }),
    );
    el.querySelectorAll("[data-act]").forEach(
      (x) =>
        (x.onchange = (e) => {
          if (e.target.value === "keep") return;
          setAct(p.tiles[+x.dataset.act], x.dataset.akey, e.target.value);
          setDirty(true);
          renderPage();
        }),
    );
    el.querySelectorAll("[data-apg]").forEach(
      (x) =>
        (x.onchange = (e) => {
          const t = p.tiles[+x.dataset.apg];
          t[x.dataset.akey].page = e.target.value;
          pageAuto(t);
          setDirty(true);
          renderPage();
        }),
    );
    el.querySelectorAll("[data-tg]").forEach(
      (b) =>
        (b.onclick = (e) => {
          e.preventDefault();
          const tip = b.closest(".field").querySelector(".tip");
          if (tip) tip.classList.toggle("tip-open");
        }),
    );
    el.querySelectorAll("[data-oi]").forEach((x) => (x.onclick = () => openIcons(+x.dataset.oi, "onIcon")));
    el.querySelectorAll("[data-oia]").forEach(
      (x) =>
        (x.onclick = () => {
          delete p.tiles[+x.dataset.oia].onIcon;
          setDirty(true);
          renderPage();
        }),
    );
    el.querySelectorAll("[data-li]").forEach(
      (x) =>
        (x.onclick = () => {
          const t = p.tiles[+x.dataset.li];
          if (t.lightIcon) delete t.lightIcon;
          else t.lightIcon = true;
          setDirty(true);
          renderPage();
        }),
    );
    const presetOf = (x, k) => (p.tiles[+x.dataset[k]].presets || [])[+x.dataset.lpj];
    el.querySelectorAll("[data-lpa]").forEach(
      (x) =>
        (x.onclick = () => {
          const t = p.tiles[+x.dataset.lpa];
          (t.presets = t.presets || []).push(t.presets.length % 2 ? { kelvin: 2700 } : { color: "#FF8800" });
          setDirty(true);
          renderPage();
        }),
    );
    el.querySelectorAll("[data-lpx]").forEach(
      (x) =>
        (x.onclick = () => {
          const t = p.tiles[+x.dataset.lpx];
          t.presets.splice(+x.dataset.lpj, 1);
          if (!t.presets.length) delete t.presets;
          setDirty(true);
          renderPage();
        }),
    );
    el.querySelectorAll("[data-lpk]").forEach(
      (x) =>
        (x.onchange = (e) => {
          const q = presetOf(x, "lpk");
          if (e.target.value === "kelvin") {
            delete q.color;
            q.kelvin = 2700;
          } else {
            delete q.kelvin;
            q.color = "#FF8800";
          }
          setDirty(true);
          renderPage();
        }),
    );
    el.querySelectorAll("[data-lpkv]").forEach(
      (x) =>
        (x.onchange = (e) => {
          presetOf(x, "lpkv").kelvin = +e.target.value;
          setDirty(true);
          renderPage();
        }),
    );
    el.querySelectorAll("[data-lpc]").forEach((x) => {
      x.oninput = (e) => {
        presetOf(x, "lpc").color = e.target.value.toUpperCase();
        x.previousElementSibling.previousElementSibling.style.background = e.target.value;
        setDirty(true);
      };
      x.onchange = () => renderPage();
    });
    el.querySelectorAll("[data-is]").forEach(
      (x) =>
        (x.onchange = (e) => {
          const t = p.tiles[+x.dataset.is],
            v = e.target.value;
          if (v === "noicon" || v === "text") t.icon = "none";
          else if (t.icon === "none") delete t.icon;
          if (v === "plain" || v === "large" || v === "text") t.iconStyle = v;
          else delete t.iconStyle;
          setDirty(true);
          renderPage();
        }),
    );
    el.querySelectorAll("[data-il]").forEach(
      (x) =>
        (x.onchange = (e) => {
          const t = p.tiles[+x.dataset.il];
          delete t.iconLevel;
          delete t.iconFromHa;
          if (e.target.value == "level") t.iconLevel = true;
          if (e.target.value == "ha") t.iconFromHa = true;
          setDirty(true);
        }),
    );
    el.querySelectorAll("[data-fm]").forEach(
      (x) =>
        (x.onchange = (e) => {
          const t = p.tiles[+x.dataset.fm];
          if (e.target.value) t.format = e.target.value;
          else delete t.format;
          setDirty(true);
        }),
    );
    el.querySelectorAll("[data-ctp]").forEach(
      (x) =>
        (x.onchange = (e) => {
          const t = p.tiles[+x.dataset.ctp];
          if (e.target.value !== "target") t.temps = e.target.value;
          else delete t.temps;
          setDirty(true);
        }),
    );
    el.querySelectorAll("[data-cmo]").forEach(
      (x) =>
        (x.oninput = (e) => {
          const t = p.tiles[+x.dataset.cmo];
          const ms = e.target.value
            .split(",")
            .map((s) => s.trim().toLowerCase())
            .filter((s) => s);
          if (ms.length) t.modes = ms.slice(0, 8);
          else delete t.modes;
          setDirty(true);
        }),
    );
    el.querySelectorAll("[data-cam]").forEach(
      (x) =>
        (x.onchange = (e) => {
          const t = p.tiles[+x.dataset.cam];
          const c = Object.assign({}, t.camera || {});
          const k = x.dataset.ck;
          const n = Math.max(+x.min, Math.min(+x.max, parseInt(e.target.value, 10)));
          if (!isNaN(n)) e.target.value = n;
          if (isNaN(n) || n === +x.placeholder) delete c[k];
          else c[k] = n;
          if (Object.keys(c).length) t.camera = c;
          else delete t.camera;
          setDirty(true);
        }),
    );
    el.querySelectorAll("[data-dp]").forEach(
      (x) =>
        (x.onchange = (e) => {
          const t = p.tiles[+x.dataset.dp];
          if (e.target.value) t.decimals = +e.target.value;
          else delete t.decimals;
          setDirty(true);
        }),
    );
    el.querySelectorAll("[data-clo]").forEach(
      (x) =>
        (x.onchange = () => {
          const t = p.tiles[+x.dataset.clo],
            c = (t.climate = t.climate || {});
          if (x.checked) c[x.dataset.clok] = true;
          else delete c[x.dataset.clok];
          if (!Object.keys(c).length) delete t.climate;
          setDirty(true);
        }),
    );
    el.querySelectorAll("[data-sh]").forEach(
      (x) =>
        (x.onchange = (e) => {
          const t = p.tiles[+x.dataset.sh],
            v = e.target.value.trim();
          if (v && Number.isFinite(+v)) {
            t.hours = Math.max(1, Math.min(168, Math.round(+v)));
            x.value = t.hours;
          } else delete t.hours;
          setDirty(true);
        }),
    );
    el.querySelectorAll("[data-th]").forEach(
      (x) =>
        (x.oninput = (e) => {
          const t = p.tiles[+x.dataset.th],
            k = x.dataset.tk,
            v = e.target.value.trim();
          if (v && Number.isFinite(+v)) t[k] = +v;
          else delete t[k];
          setDirty(true);
        }),
    );
    /* "m" = the group bar: every selected tile. */
    const tg = (key) => (key === "m" ? [...msel] : key === "f" ? [gframe] : [p.tiles[+key]]);
    el.querySelectorAll("[data-co]").forEach((x) => {
      x.oninput = (e) => {
        tg(x.dataset.co).forEach((t) => (t[x.dataset.ck] = e.target.value.toUpperCase()));
        setDirty(true);
      };
      x.onchange = () => renderPage();
    });
    el.querySelectorAll("[data-cs]").forEach(
      (x) =>
        (x.onclick = () => {
          tg(x.dataset.cs).forEach((t) => (t[x.dataset.ck] = x.dataset.v));
          setDirty(true);
          renderPage();
        }),
    );
    el.querySelectorAll("[data-ca]").forEach(
      (x) =>
        (x.onclick = () => {
          tg(x.dataset.ca).forEach((t) => delete t[x.dataset.ck]);
          setDirty(true);
          renderPage();
        }),
    );
    el.querySelectorAll("[data-op]").forEach((x) => {
      x.oninput = (e) => {
        tg(x.dataset.op).forEach((t) => (t[x.dataset.ok] = +e.target.value));
        x.nextElementSibling.textContent = e.target.value + "%";
        setDirty(true);
      };
      x.onchange = () => renderPage();
    });
    el.querySelectorAll("[data-oa]").forEach(
      (x) =>
        (x.onclick = () => {
          tg(x.dataset.oa).forEach((t) => {
            delete t[x.dataset.ok];
            if (x.dataset.ok === "opacity") delete t.clear;
          });
          setDirty(true);
          renderPage();
        }),
    );
    el.querySelectorAll("[data-oc]").forEach((x) => {
      const on = x.classList.contains("on");
      x.onclick = () => {
        tg(x.dataset.oc).forEach((t) => (on ? delete t.clear : (t.clear = true)));
        setDirty(true);
        renderPage();
      };
    });
    $("dkAddToggle").onclick = () => setTilePickerOpen(!tilePickerOpen());
    $("dkPsetT").onclick = () => {
      psetOpen = !psetOpen;
      $("dkPset").classList.toggle("hidden", !psetOpen);
      $("dkPsetT").classList.toggle("on", psetOpen);
      $("dkPsetT").setAttribute("aria-expanded", String(psetOpen));
    };
    $("dkAddPanel").addEventListener(
      "click",
      (e) => {
        if (e.target.closest("button")) setTilePickerOpen(false);
      },
      true,
    );
    if ($("dkAddTile")) $("dkAddTile").onclick = () => openPicker(-1);
    $("dkAddHttpSensor").onclick = () => {
      addTile(p, {
        id: "s" + Date.now().toString(36),
        type: "sensor",
        http: { url: "", path: "", poll: 30 },
      });
      more = p.tiles.length - 1;
      setDirty(true);
      renderPage();
    };
    el.querySelectorAll("[data-hs]").forEach((x) => {
      const update = () => {
        const t = p.tiles[+x.dataset.hs],
          k = x.dataset.hsk,
          v = x.value;
        if (k === "unit" || k === "detail") {
          if (v) t[k] = v;
          else delete t[k];
        } else if (k === "poll") {
          t.http.poll = Math.max(5, Math.min(3600, Math.round(+v) || 30));
          x.value = t.http.poll;
        } else t.http[k] = v.trim();
        setDirty(true);
      };
      if (x.dataset.hsk === "poll") x.onchange = update;
      else x.oninput = update;
    });
    el.querySelectorAll("[data-hsh]").forEach(
      (x) =>
        (x.oninput = () => {
          const h = p.tiles[+x.dataset.hsh].http,
            v = parseHdrs(x.value);
          if (Object.keys(v).length) h.headers = v;
          else delete h.headers;
          setDirty(true);
        }),
    );
    el.querySelectorAll("[data-hst]").forEach(
      (x) => (x.onclick = () => testHttpSensor(p.tiles[+x.dataset.hst], +x.dataset.hst)),
    );
    el.querySelectorAll("[data-ms]").forEach(
      (x) =>
        (x.onchange = () => {
          const i = +x.dataset.ms,
            t = p.tiles[i];
          if (x.value === "ha" && t.entity) {
            delete t.auto;
            delete t.pc;
            setDirty(true);
            renderPage();
            return;
          }
          if (x.value.startsWith("auto:")) {
            if (t.entity) t.auto = true; // else the picker sets it with the player
            if (x.value.length > 5) t.pc = x.value.slice(5);
            else delete t.pc;
            setDirty(true);
            renderPage();
            if (!t.entity) openPicker(i, true);
            return;
          }
          if (x.value === "ha") {
            delete t.auto;
            renderPage(); // the select shows the old source until a player is picked
            openPicker(i);
            return;
          }
          delete t.entity;
          delete t.auto;
          if (x.value.length > 3) t.pc = x.value.slice(3);
          else delete t.pc;
          setDirty(true);
          renderPage();
        }),
    );
    el.querySelectorAll("[data-bl]").forEach(
      (x) =>
        (x.onchange = () => {
          const t = p.tiles[+x.dataset.bl],
            v = x.value.trim();
          if (v) t.bluos = v;
          else {
            delete t.bluos;
            delete t.knob;
          }
          setDirty(true);
          renderPage();
        }),
    );
    el.querySelectorAll("[data-bk]").forEach(
      (x) =>
        (x.onchange = () => {
          const t = p.tiles[+x.dataset.bk];
          if (x.value) t.knob = x.value;
          else delete t.knob;
          setDirty(true);
        }),
    );
    if ($("dkAddMedia"))
      $("dkAddMedia").onclick = () => {
        const t = { id: "np" + Date.now().toString(36), type: "media" };
        setSize(t, "2x2");
        addTile(p, t);
        setDirty(true);
        renderPage();
        if (!window.snPc) openPicker(p.tiles.indexOf(t)); /* PC off: a Home Assistant player */
      };
    if ($("dkAddAgent"))
      $("dkAddAgent").onclick = () => {
        const t = { id: "ai" + Date.now().toString(36), type: "agent" };
        setSize(t, "1x1");
        addTile(p, t);
        setDirty(true);
        renderPage();
      };
    if ($("dkAddViz"))
      $("dkAddViz").onclick = () => {
        const t = { id: "z" + Date.now().toString(36), type: "viz" };
        setSize(t, "2x1");
        addTile(p, t);
        setDirty(true);
        renderPage();
      };
    el.querySelectorAll("[data-sky]").forEach(
      (x) =>
        (x.onchange = () => {
          const t = p.tiles[+x.dataset.sky];
          if (x.checked) t[x.dataset.sk] = true;
          else delete t[x.dataset.sk];
          setDirty(true);
        }),
    );
    el.querySelectorAll("[data-cd]").forEach(
      (x) =>
        (x.onchange = () => {
          const t = p.tiles[+x.dataset.cd];
          if (x.value === "always") t.date = "always";
          else delete t.date;
          setDirty(true);
          renderPage();
        }),
    );
    el.querySelectorAll("[data-cl]").forEach(
      (x) =>
        (x.onchange = () => {
          const t = p.tiles[+x.dataset.cl];
          delete t.style;
          delete t.ring;
          if (x.value) t.style = x.value === "orbit-tick" ? "orbit" : x.value;
          if (x.value === "orbit-tick") t.ring = "tick";
          if (t.style !== "orbit") delete t.chartColor;
          setDirty(true);
          renderPage();
        }),
    );
    el.querySelectorAll("[data-vs]").forEach(
      (x) =>
        (x.onchange = () => {
          const t = p.tiles[+x.dataset.vs];
          if (x.value === "scope") t.style = "scope";
          else delete t.style;
          setDirty(true);
          renderPage();
        }),
    );
    $("dkAddWeather").onclick = () => {
      const t = { id: "w" + Date.now().toString(36), type: "weather" };
      setSize(t, "2x2");
      addTile(p, t);
      /* A deck without a place: open the new tile's options on the place fields. */
      if (!deck.weather || (!deck.weather.lat && !deck.weather.lon)) more = p.tiles.length - 1;
      setDirty(true);
      renderPage();
    };
    el.querySelectorAll("[data-wf]").forEach(
      (x) =>
        (x.onchange = () => {
          const t = p.tiles[+x.dataset.wf];
          if (x.value === "days") delete t.forecast;
          else t.forecast = x.value;
          setDirty(true);
          renderPage();
        }),
    );
    if ($("dkWxFind")) {
      const t = p.tiles[more],
        msg = $("dkWxMsg");
      /* A typed city name alone never moves the place: it is stored with coordinates
         from Find, or with ones entered by hand. */
      const place = (name = (deck.weather || {}).name) => {
        const lat = parseFloat($("dkWxLat").value),
          lon = parseFloat($("dkWxLon").value);
        if (!(Math.abs(lat) <= 90) || !(Math.abs(lon) <= 180)) return;
        /* Keeps the units and the source. */
        const w = Object.assign({}, deck.weather, { lat: +lat.toFixed(4), lon: +lon.toFixed(4) });
        if (name) w.name = name;
        else delete w.name;
        deck.weather = w;
        setDirty(true);
      };
      ["dkWxLat", "dkWxLon"].forEach((id) => ($(id).onchange = () => place($("dkWxCity").value.trim())));
      $("dkWxUnits").onchange = () => {
        const w = Object.assign({}, deck.weather);
        if ($("dkWxUnits").value === "imperial") w.units = "imperial";
        else delete w.units;
        deck.weather = w;
        setDirty(true);
      };
      $("dkWxSrc").onchange = () => {
        const w = Object.assign({}, deck.weather),
          v = $("dkWxSrc").value;
        if (v) w.entity = v;
        else delete w.entity;
        deck.weather = w;
        setDirty(true);
        renderPage();
      };
      /* loadEnts re-renders the page itself once the list is in. */
      $("dkWxEnts").onclick = () =>
        loadEnts(true).catch((e) => {
          if ($("dkWxMsg")) $("dkWxMsg").textContent = e.message;
        });
      if (!ents && !entsBusy && !entsErr) loadEnts().catch(() => {});
      const src = (deck.weather || {}).entity;
      if ($("dkWxHome"))
        $("dkWxHome").onclick = async () => {
          const btn = $("dkWxHome");
          msg.textContent = "Asking Home Assistant...";
          try {
            const r = await api("/api/ha/home");
            /* The answer is late: the panel was rebuilt (source changed, closed or reopened). */
            if ($("dkWxHome") !== btn) return;
            $("dkWxLat").value = (+r.lat).toFixed(4);
            $("dkWxLon").value = (+r.lon).toFixed(4);
            /* The name only when there is none yet. */
            const name = (deck.weather || {}).name || r.name || "";
            $("dkWxCity").value = name;
            place(name);
            msg.textContent = "Home Assistant home" + (r.name ? " (" + r.name + ")" : "") + ". Save to apply.";
          } catch (e) {
            msg.textContent = e.message;
          }
        };
      /* How the deck's last fetch went, for the source it runs now. */
      if (src)
        api("/api/deck/weather").then(
          (s) => {
            if (!s || s.entity !== (deck.weather || {}).entity || !$("dkWxMsg")) return;
            if (s.error) $("dkWxMsg").textContent = s.error;
            else if (s.age >= 0)
              $("dkWxMsg").textContent = "Forecast from Home Assistant, updated " + Math.round(s.age / 60) + " min ago.";
          },
          () => {},
        );
      $("dkWxCity").oninput = () => {
        const q = $("dkWxCity").value.trim();
        if (q && q !== (deck.weather || {}).name) msg.textContent = "Press Find (or Enter) to look up " + q + ".";
      };
      $("dkWxCity").onkeydown = (e) => {
        if (e.key !== "Enter") return;
        e.preventDefault();
        $("dkWxFind").click();
      };
      $("dkWxAnim").onchange = () => {
        if ($("dkWxAnim").checked) delete t.animate;
        else t.animate = false;
        setDirty(true);
      };
      el.querySelectorAll("[data-wxe]").forEach(
        (x) =>
          (x.onchange = () => {
            if (x.checked) delete t[x.dataset.wxe];
            else t[x.dataset.wxe] = false;
            setDirty(true);
          }),
      );
      $("dkWxHiLo").onchange = () => {
        if ($("dkWxHiLo").checked) t.hiLo = "inline";
        else delete t.hiLo;
        setDirty(true);
      };
      $("dkWxLayout").onchange = () => {
        const v = $("dkWxLayout").value;
        if (v) t.layout = v;
        else delete t.layout;
        setDirty(true);
      };
      $("dkWxDays").onchange = () => {
        const n = +$("dkWxDays").value;
        if (n) t.days = n;
        else delete t.days;
        setDirty(true);
      };
      $("dkWxFlip").onchange = () => {
        const v = $("dkWxFlip").value;
        delete t.flipBack;
        delete t.flipEvery;
        if (v) t[v[0] === "b" ? "flipBack" : "flipEvery"] = +v.slice(1);
        setDirty(true);
      };
      /* The browser asks Open-Meteo's geocoder; the deck itself only needs the coordinates. */
      $("dkWxFind").onclick = () => {
        const q = $("dkWxCity").value.trim();
        if (!q) return;
        msg.textContent = "Searching...";
        fetch("https://geocoding-api.open-meteo.com/v1/search?count=1&name=" + encodeURIComponent(q))
          .then((r) => r.json())
          .then((r) => {
            const g = r.results && r.results[0];
            if (!g) {
              msg.textContent = "Nothing found for that name. Enter the coordinates by hand.";
              return;
            }
            $("dkWxLat").value = g.latitude.toFixed(4);
            $("dkWxLon").value = g.longitude.toFixed(4);
            $("dkWxCity").value = g.name;
            place(g.name);
            msg.textContent = "Found " + g.name + (g.country ? ", " + g.country : "") + ". Save to apply.";
          })
          .catch(() => {
            msg.textContent = "Search failed (no internet in this browser?). Enter the coordinates by hand.";
          });
      };
    }
    $("dkAddClock").onclick = () => {
      const t = { id: "k" + Date.now().toString(36), type: "clock" };
      setSize(t, "2x1");
      addTile(p, t);
      setDirty(true);
      renderPage();
    };
    if ($("dkAddPcCmd"))
      $("dkAddPcCmd").onclick = () => {
        const t = { id: "c" + Date.now().toString(36), type: "action" };
        pcCmdSet(t, "media_play_pause");
        addTile(p, t);
        more = p.tiles.length - 1;
        setDirty(true);
        renderPage();
      };
    if ($("dkAddPcVol"))
      $("dkAddPcVol").onclick = () => {
        const t = {
          id: "v" + Date.now().toString(36),
          type: "slider",
          control: "pc-volume",
          label: "PC volume",
          icon: "mdi:volume-high",
        };
        setSize(t, "2x1");
        addTile(p, t);
        setDirty(true);
        renderPage();
      };
    el.querySelectorAll("[data-vpc]").forEach(
      (x) =>
        (x.onchange = (e) => {
          const t = p.tiles[+x.dataset.vpc];
          if (e.target.value === (pcs[0] && pcs[0].id)) delete t.pc;
          else t.pc = e.target.value;
          setDirty(true);
          renderPage();
        }),
    );
    $("dkPWh").onchange = (e) => {
      const v = e.target.value;
      if (!v) {
        delete p.when;
        delete p.auto;
      } else p.when = newWhen(v, "", p.printerPage || (p.tiles.find((t) => t.type === "printer") || {}).printer);
      if (v === "button") delete p.auto;
      setDirty(true);
      renderPage();
    };
    if ($("dkPAuto"))
      $("dkPAuto").onchange = (e) => {
        if (e.target.checked) p.auto = true;
        else delete p.auto;
        setDirty(true);
      };
    $("dkAddHttp").onclick = () => {
      addTile(p, { id: "h" + Date.now().toString(36), type: "action", label: "Button", tap: { action: "none" } });
      more = p.tiles.length - 1;
      setDirty(true);
      renderPage();
    };
    const tapOf = (x) =>
      p.tiles[
        +(
          x.dataset.ak ||
          x.dataset.hm ||
          x.dataset.hu ||
          x.dataset.hb ||
          x.dataset.hh ||
          x.dataset.hc ||
          x.dataset.ht
        )
      ];
    el.querySelectorAll("[data-ak]").forEach(
      (x) =>
        (x.onchange = (e) => {
          const t = tapOf(x),
            v = e.target.value;
          if (v === "keep") return;
          if (!t.entity) {
            if (autoLabel(t)) delete t.label;
            if (autoIcon(t)) delete t.icon;
          }
          if (HA_ACTS.some((a) => a[0] === v)) setAct(t, "tap", v);
          else if (v === "http") {
            t.tap = { action: "http", method: "GET", url: "http://" };
            if (!t.entity && !t.label) t.label = "HTTP";
            if (!t.entity && !t.icon) t.icon = "mdi:web";
          } else if (v === "pc") {
            delete t.tap;
            pcCmdSet(t, "media_play_pause");
          } else if (v === "screensaver") {
            t.tap = { action: "screensaver" };
            if (!t.entity && autoLabel(t)) t.label = "Screensaver";
            if (!t.entity && autoIcon(t)) t.icon = "mdi:power-sleep";
          } else delete t.tap;
          pageAuto(t);
          setDirty(true);
          renderPage();
        }),
    );
    el.querySelectorAll("[data-pcc]").forEach(
      (x) =>
        (x.onchange = (e) => {
          pcCmdSet(p.tiles[+x.dataset.pcc], e.target.value);
          setDirty(true);
          renderPage();
        }),
    );
    el.querySelectorAll("[data-pck]").forEach(
      (x) =>
        (x.oninput = (e) => {
          p.tiles[+x.dataset.pck].tap.keys = e.target.value
            .trim()
            .toLowerCase()
            .replace(/\s*\+\s*/g, "+");
          setDirty(true);
        }),
    );
    el.querySelectorAll("[data-pcp]").forEach(
      (x) =>
        (x.onchange = (e) => {
          const a = p.tiles[+x.dataset.pcp].tap;
          if (e.target.value) a.pc = e.target.value;
          else delete a.pc;
          setDirty(true);
          renderPage();
        }),
    );
    el.querySelectorAll("[data-hm]").forEach(
      (x) =>
        (x.onchange = (e) => {
          tapOf(x).tap.method = e.target.value;
          setDirty(true);
          renderPage();
        }),
    );
    el.querySelectorAll("[data-hu]").forEach(
      (x) =>
        (x.oninput = (e) => {
          tapOf(x).tap.url = e.target.value.trim();
          setDirty(true);
        }),
    );
    el.querySelectorAll("[data-hb]").forEach(
      (x) =>
        (x.oninput = (e) => {
          const a = tapOf(x).tap;
          if (e.target.value) a.body = e.target.value;
          else delete a.body;
          setDirty(true);
        }),
    );
    el.querySelectorAll("[data-hh]").forEach(
      (x) =>
        (x.oninput = (e) => {
          const a = tapOf(x).tap,
            o = parseHdrs(e.target.value);
          if (Object.keys(o).length) a.headers = o;
          else delete a.headers;
          setDirty(true);
        }),
    );
    el.querySelectorAll("[data-hc]").forEach(
      (x) =>
        (x.oninput = (e) => {
          const a = tapOf(x).tap,
            v = e.target.value.trim();
          if (v) a.contentType = v;
          else delete a.contentType;
          setDirty(true);
        }),
    );
    el.querySelectorAll("[data-ht]").forEach((x) => (x.onclick = () => testHttp(tapOf(x), +x.dataset.ht)));
    $("dkAddDev").onclick = async () => {
      if (!DECK.metrics.length) await loadPc();
      if (!DECK.metrics.length) {
        alert("This firmware has no deck metrics.");
        return;
      }
      const used = p.tiles.filter((t) => t.type === "metric" && t.pc === DECK.id).map((t) => t.metric);
      const m = DECK.metrics.find((x) => !used.includes(x.id)) || DECK.metrics[0];
      addTile(p, { id: "m" + Date.now().toString(36), type: "metric", pc: DECK.id, metric: m.id, style: "number" });
      setDirty(true);
      renderPage();
    };
    if ($("dkAddPc"))
      $("dkAddPc").onclick = async () => {
        if (!pcs.some((pc) => (pc.metrics || []).length)) await loadPc();
        const pc = pcs.find((pc) => (pc.metrics || []).length);
        if (!pc) {
          alert("No PC metrics yet - start the companion app on the PC.");
          return;
        }
        const metrics = pc.metrics;
        const usedIds = p.tiles
          .filter((t) => t.type === "metric" && (t.pc || pcs[0].id) === pc.id)
          .map((t) => t.metric);
        const m = metrics.find((x) => !usedIds.includes(x.id)) || metrics[0];
        addTile(
          p,
          Object.assign(
            { id: "m" + Date.now().toString(36), type: "metric", metric: m.id, style: "number" },
            pcs.length > 1 ? { pc: pc.id } : {},
          ),
        );
        setDirty(true);
        renderPage();
      };
    el.querySelectorAll("[data-pc]").forEach(
      (x) =>
        (x.onchange = (e) => {
          const t = p.tiles[+x.dataset.pc];
          t.pc = e.target.value;
          const ml = mlist(t);
          if (t.type === "metric" && ml.length && !ml.find((y) => y.id === t.metric)) t.metric = ml[0].id;
          if (t.style === "rows") Object.assign(t, defaultRows(t), { metric: defaultRows(t).rows[0] || t.metric });
          if (t.style === "rows" && !(t.detail || []).length) delete t.detail;
          setDirty(true);
          renderPage();
        }),
    );
    el.querySelectorAll("[data-fpc]").forEach(
      (x) =>
        (x.onclick = async (e) => {
          e.preventDefault();
          const pc = pcs.find((y) => y.id === x.dataset.fpc);
          if (
            !pc ||
            !confirm('Forget the PC "' + pc.name + '"? Its tiles show it as unknown until it sends again.')
          )
            return;
          try {
            await api("/api/pc/forget?id=" + encodeURIComponent(pc.id), { method: "POST" });
            await loadPc();
            renderPage();
          } catch (err) {
            alert(err.message);
          }
        }),
    );
    el.querySelectorAll("[data-m]").forEach(
      (x) =>
        (x.onchange = (e) => {
          p.tiles[+x.dataset.m].metric = +e.target.value;
          setDirty(true);
          renderPage();
        }),
    );
    const pickRow = (x, key) => {
      const [i, k] = x.dataset[key === "rows" ? "mr" : "md"].split(":").map(Number);
      return (e) => {
        const t = p.tiles[i],
          list = (t[key] || []).slice();
        list[k] = +e.target.value || 0;
        const ids = list.filter((v) => v > 0);
        if (key === "rows" && !ids.length) return renderPage();
        if (ids.length) t[key] = ids;
        else delete t[key];
        if (key === "rows") t.metric = ids[0];
        setDirty(true);
        renderPage();
      };
    };
    el.querySelectorAll("[data-mr]").forEach((x) => (x.onchange = pickRow(x, "rows")));
    el.querySelectorAll("[data-md]").forEach((x) => (x.onchange = pickRow(x, "detail")));
    el.querySelectorAll("[data-st]").forEach(
      (x) =>
        (x.onchange = (e) => {
          const t = p.tiles[+x.dataset.st];
          if (e.target.value === "number") delete t.style;
          else t.style = e.target.value;
          if (t.style === "rows") {
            if (!(t.rows || []).length) Object.assign(t, defaultRows(t));
            if (!t.detail || !t.detail.length) delete t.detail;
          } else {
            delete t.rows;
            delete t.detail;
            if (t.style && tileSize(t) === "1x1") setSize(t, "2x1");
          }
          setDirty(true);
          renderPage();
        }),
    );
  }
  function render() {
    renderTabs();
    renderPage();
    ledSync();
    renderPrinters();
  }

  /* entity picker */
  function setList(r) {
    ents = (r.entities || []).slice().sort((a, b) => (a.id < b.id ? -1 : a.id > b.id ? 1 : 0));
    entMap = {};
    ents.forEach((e) => (entMap[e.id] = e));
    $("dkListInfo").textContent = r.updated
      ? ents.length + " entities, list from " + new Date(r.updated * 1000).toLocaleString()
      : 'No list yet - press "Update from HA"';
  }
  async function loadEnts(refresh) {
    if (ents && !refresh) return;
    $("dkEnts").innerHTML =
      '<p class="dk-empty">' +
      (refresh ? "Fetching the entity list from Home Assistant..." : "Loading...") +
      "</p>";
    $("dkListUpdate").disabled = true;
    entsBusy = true;
    try {
      setList(await api("/api/ha/entities" + (refresh ? "?refresh=1" : "")));
      entsErr = "";
      lateRender();
    } catch (e) {
      entsErr = e.message;
      $("dkEnts").innerHTML =
        typedRow() +
        '<p class="dk-empty">' + esc(e.message) + "<br>Check the Home Assistant settings above.</p>";
      bindEnts();
      throw e;
    } finally {
      entsBusy = false;
      $("dkListUpdate").disabled = false;
    }
  }
  /* A full entity id typed in the search can be used without the list (#5). */
  function typedRow() {
    const q = $("dkQ").value.trim().toLowerCase();
    if (!/^[a-z0-9_]+\.[a-z0-9_]+$/.test(q) || entMap[q]) return "";
    return (
      '<div class="dk-ent" data-id="' +
      esc(q) +
      '"><div><b>Use ' +
      esc(q) +
      "</b><small>not on the list from Home Assistant</small></div></div>"
    );
  }
  function bindEnts() {
    $("dkEnts")
      .querySelectorAll("[data-id]")
      .forEach((r) => (r.onclick = () => pick(r.dataset.id)));
  }
  $("dkListUpdate").onclick = async () => {
    try {
      await loadEnts(true);
      renderEnts();
    } catch (e) {}
  };
  function renderDomains() {
    $("dkDomains").innerHTML = DOMS.map(
      (d) =>
        '<span class="chip' + (d[0] === dom ? " on" : "") + '" data-d="' + d[0] + '">' + d[1] + "</span>",
    ).join("");
    $("dkDomains")
      .querySelectorAll("[data-d]")
      .forEach(
        (c) =>
          (c.onclick = () => {
            dom = c.dataset.d;
            renderDomains();
            renderEnts();
          }),
      );
  }
  function renderEnts() {
    if (entsBusy) return;
    if (!ents || !ents.length) {
      $("dkEnts").innerHTML =
        typedRow() +
        '<p class="dk-empty">' +
        (entsErr
          ? esc(entsErr) + "<br>Check the Home Assistant settings above."
          : 'No entity list on the device yet. Press "Update from HA".') +
        "<br>Or type a full entity id, for example light.kitchen.</p>";
      bindEnts();
      return;
    }
    const q = $("dkQ").value.trim().toLowerCase();
    let list = ents.filter(
      (e) =>
        (!dom || domainOf(e.id) === dom) &&
        (!q || e.id.toLowerCase().includes(q) || (e.name || "").toLowerCase().includes(q)),
    );
    if (!dom && !q) {
      const pri = (e) => {
        const d = domainOf(e.id);
        return TOGGLE.includes(d) || ["scene", "script", "button", "input_button"].includes(d)
          ? 0
          : d === "sensor"
            ? 1
            : 2;
      };
      list = list.slice().sort((a, b) => pri(a) - pri(b));
    }
    const shown = list.slice(0, 250);
    const typed = typedRow();
    const rows = shown.length
      ? shown
          .map(
            (e) =>
              '<div class="dk-ent" data-id="' +
              esc(e.id) +
              '"><div><b>' +
              esc(e.name || e.id) +
              "</b><small>" +
              esc(e.id) +
              '</small></div><span class="st">' +
              esc(e.state) +
              (e.unit ? " " + esc(e.unit) : "") +
              "</span></div>",
          )
          .join("") +
        (list.length > shown.length
          ? '<p class="dk-empty">' + (list.length - shown.length) + " more - refine the search</p>"
          : "")
      : typed
        ? ""
        : '<p class="dk-empty">Nothing matches.</p>';
    $("dkEnts").innerHTML = typed + rows;
    bindEnts();
  }
  async function openPicker(i, auto, keep) {
    pickFor = i;
    pickAuto = !!auto;
    pickKeep = !!keep;
    const pt = i >= 0 ? pages()[cur].tiles[i] : null;
    if (pt && pt.type === "media") {
      domBefore = dom; // only this picker is limited to players
      dom = "media_player";
    }
    $("dkQ").value = "";
    $("dkPicker").classList.add("show");
    renderDomains();
    try {
      await loadEnts();
      renderEnts();
      $("dkQ").focus();
    } catch (e) {}
  }
  function closePicker() {
    $("dkPicker").classList.remove("show");
    if (domBefore !== null) {
      dom = domBefore;
      domBefore = null;
    }
  }
  /* deck.json "led" is set on the Hardware page (portal.js sets window.snLedEntity); keep this copy in step
   so a save from here does not bring back the old entity. */
  function ledSync() {
    if (!deck || window.snLedEntity === undefined) return;
    if (window.snLedEntity) deck.led = { entity: window.snLedEntity };
    else delete deck.led;
  }
  window.dkLedSync = ledSync;
  function pick(id) {
    const p = pages()[cur];
    const type = autoType(domainOf(id));
    if (pickFor < 0) addTile(p, { id: "t" + Date.now().toString(36), type: type, entity: id });
    else if (p.tiles[pickFor].type === "media") {
      if (domainOf(id) !== "media_player") {
        alert("Now playing needs a media player (media_player.*).");
        return;
      }
      p.tiles[pickFor].entity = id;
      if (pickAuto) p.tiles[pickFor].auto = true;
      if (!p.tiles[pickFor].auto) delete p.tiles[pickFor].pc;
    } else if (pickKeep) {
      const t = p.tiles[pickFor];
      t.entity = id;
      if (autoLabel(t) && !(t.tap && t.tap.action === "page")) delete t.label;
      if (autoIcon(t) && !(t.tap && t.tap.action === "page")) delete t.icon;
    } else {
      const t = p.tiles[pickFor];
      t.entity = id;
      t.type = type;
      delete t.http;
      delete t.unit;
      delete t.detail;
      delete t.label;
      delete t.sub;
      delete t.icon;
      delete t.tap;
    }
    setDirty(true);
    closePicker();
    renderPage();
  }
  $("dkQ").oninput = renderEnts;
  $("dkPickClose").onclick = closePicker;
  $("dkPicker").onclick = (e) => {
    if (e.target === $("dkPicker")) closePicker();
  };

  /* icons */
  const MDI_URL = "https://cdn.jsdelivr.net/npm/@mdi/font@7.4.47/fonts/materialdesignicons-webfont.ttf";
  let mdi = null,
    mdiNames = [],
    icFor = -1,
    icKey = "icon";
  // name -> codepoint from the font's own glyph names (post v2 + cmap format 12).
  function parseMdi(buf) {
    const d = new DataView(buf),
      u = new Uint8Array(buf),
      T = {};
    const n = d.getUint16(4);
    for (let i = 0; i < n; i++) {
      const r = 12 + 16 * i;
      T[String.fromCharCode(u[r], u[r + 1], u[r + 2], u[r + 3])] = [d.getUint32(r + 8), d.getUint32(r + 12)];
    }
    const [po, pl] = T.post,
      co = T.cmap[0],
      g = d.getUint16(po + 32),
      cu = [];
    for (let p = po + 34 + 2 * g; p < po + pl; p += 1 + u[p])
      cu.push(String.fromCharCode.apply(null, u.subarray(p + 1, p + 1 + u[p])));
    const nm = (gi) => {
      if (gi >= g) return "";
      const k = d.getUint16(po + 34 + 2 * gi);
      return k >= 258 ? cu[k - 258] || "" : "";
    };
    const m = new Map();
    for (let i = 0, ns = d.getUint16(co + 2); i < ns; i++) {
      const so = co + d.getUint32(co + 8 + 8 * i);
      if (d.getUint16(so) !== 12) continue;
      for (let k = 0, ng = d.getUint32(so + 12); k < ng; k++) {
        const b = so + 16 + 12 * k,
          s0 = d.getUint32(b),
          e0 = d.getUint32(b + 4),
          g0 = d.getUint32(b + 8);
        for (let c = s0; c <= e0; c++) {
          const x = nm(g0 + c - s0);
          if (x && !m.has(x)) m.set(x, c);
        }
      }
      break;
    }
    return m;
  }
  const iconCp = (n) => {
    if (!n) return 0;
    if (n.startsWith("phu:")) return cbi ? cbi.get(n.slice(4)) || 0 : 0;
    if (n.startsWith("mdi:")) n = n.slice(4);
    else if (n.includes(":")) return 0;
    return mdi ? mdi.get(n) || 0 : 0;
  };
  const tileCp = (t) =>
    iconCp(t.icon) || iconCp((entMap[t.entity] || {}).icon) || (t.type === "agent" ? iconCp("mdi:robot-outline") : 0);
  // PC metrics and chart sensors show an icon only when one is picked, never the entity's.
  const iconOptional = (t) => t.type === "metric" || (t.type === "sensor" && t.style === "chart" && !(t.rows || []).length);
  /* Names or icons arrived: draw again, but not under somebody's typing or dragging. */
  function lateRender() {
    if (!deck) return;
    const a = document.activeElement,
      band = $("dkBand");
    if (
      ($("dkPage").contains(a) && a.matches("input:not([type=checkbox]),select,textarea")) ||
      tilePickerOpen() ||
      document.querySelector(".dk-gt.drag") ||
      (band && !band.hidden)
    ) {
      setTimeout(lateRender, 400);
      return;
    }
    renderPage();
  }
  async function loadMdi(size) {
    try {
      const r = await fetch("/mdi.ttf?v=" + size);
      if (!r.ok) throw new Error("HTTP " + r.status);
      const buf = await r.arrayBuffer();
      mdi = parseMdi(buf);
      mdiNames = [...mdi.keys()].sort();
      const f = new FontFace("dkmdi", buf);
      await f.load();
      document.fonts.add(f);
      lateRender();
    } catch (e) {
      mdi = null;
      $("dkIcState").textContent = "font on the device, but the portal could not read it: " + e.message;
    }
  }
  function icStatus(s) {
    $("dkIcDot").className = "dk-dot " + (s.loaded ? "ok" : "");
    $("dkIcState").textContent = s.loaded
      ? s.count + " icons, " + Math.round(s.size / 1024) + " KB"
      : "not installed";
    $("dkIcTag").textContent = s.loaded ? "installed" : "-";
  }
  async function icRefresh() {
    try {
      const s = await api("/api/deck/icons");
      icStatus(s);
      if (s.loaded && !mdi) loadMdi(s.size);
    } catch (e) {
      $("dkIcState").textContent = "status unavailable";
    }
  }
  async function icInstall(blob) {
    $("dkIcDot").className = "dk-dot busy";
    $("dkIcState").textContent = "Sending to the device and installing (about 20 s)...";
    $("dkIcNet").disabled = $("dkIcFile").disabled = true;
    try {
      const fd = new FormData();
      fd.append("font", blob, "mdi.ttf");
      const s = await api("/api/deck/icons", { method: "POST", body: fd });
      icStatus(s);
      mdi = null;
      if (s.loaded) await loadMdi(s.size);
    } catch (e) {
      $("dkIcDot").className = "dk-dot err";
      $("dkIcState").textContent = "Not installed: " + e.message;
    } finally {
      $("dkIcNet").disabled = $("dkIcFile").disabled = false;
    }
  }
  $("dkIcNet").onclick = async () => {
    $("dkIcState").textContent = "Downloading from jsDelivr...";
    try {
      const r = await fetch(MDI_URL);
      if (!r.ok) throw new Error("HTTP " + r.status);
      await icInstall(await r.blob());
    } catch (e) {
      $("dkIcDot").className = "dk-dot err";
      $("dkIcState").textContent =
        "Download failed (" + e.message + '). Get the file yourself and use "Upload .ttf file".';
    }
  };
  $("dkIcFile").onclick = () => $("dkIcInput").click();
  $("dkIcInput").onchange = (e) => {
    const f = e.target.files[0];
    e.target.value = "";
    if (f) icInstall(f);
  };
  let cbi = null, cbiNames = [], cbiFace = null, brState = null, brBusy = false, opentypeLoad = null;
  const brandEncoder = new TextEncoder();
  const validBrandName = (n) => /^[\p{L}\p{N}_.-]+$/u.test(n) && brandEncoder.encode(n).length <= 127;
  const brandOrder = (a, b) => {
    const x = brandEncoder.encode(a), y = brandEncoder.encode(b);
    for (let i = 0; i < Math.min(x.length, y.length); i++) if (x[i] !== y[i]) return x[i] - y[i];
    return x.length - y.length;
  };
  const brandVersion = /^[A-Za-z0-9_.+-]{1,63}$/;
  const brProgress = (text) => { $("dkBrState").textContent = text; };
  const brYield = () => new Promise((resolve) => setTimeout(resolve, 0));

  /* One file (var icons = {...}) or, since release 2026.11.2, a loader listing
     chunk files (export default {...}); icons collects across chunks. */
  function brandLoader(src) {
    const c = /\bvar\s+CHUNKS\s*=\s*(\[[^\]]*\])/.exec(src), m = /\bvar\s+MANIFEST\s*=\s*(\{[^}]*\})/.exec(src);
    if (!c || !m) return null;
    const chunks = JSON.parse(c[1]).map((n) => String(n).split("?")[0]);
    if (!chunks.length || chunks.length > 500 || chunks.some((n) => !/^cbi-\d+\.js$/.test(n)))
      throw new Error("Invalid chunk list");
    return { chunks, count: Object.keys(JSON.parse(m[1])).length };
  }
  function parseBrandSource(src, icons = new Map()) {
    if (src.length > 12 * 1024 * 1024) throw new Error("The .js file is too big");
    const start = /\b(?:(?:var|let|const)\s+icons\s*=|export\s+default)\s*\{/.exec(src);
    if (!start)
      throw new Error(brandLoader(src) ? "This is the loader only: pick its cbi-*.js chunk files too" : "No icons object in this file");
    const quoted = '"(?:[^"\\\\\\r\\n]|\\\\.)*"';
    const number = '-?(?:0|[1-9]\\d*)(?:\\.\\d+)?(?:[eE][+-]?\\d+)?';
    const entry = new RegExp('(' + quoted + ')\\s*:\\s*(\\[\\s*' +
      (number + '\\s*,\\s*').repeat(4) + quoted + '\\s*\\])', 'y');
    let at = start.index + start[0].length;
    const space = () => { while (/\s/.test(src[at] || "") && at < src.length) at++; };
    while (true) {
      space();
      if (src[at] === "}") break;
      entry.lastIndex = at;
      const m = entry.exec(src);
      if (!m) throw new Error("Invalid icon entry near character " + at);
      const name = JSON.parse(m[1]), value = JSON.parse(m[2]);
      if (!validBrandName(name) || icons.has(name)) throw new Error("Invalid or duplicate icon name: " + name);
      if (value[0] !== 0 || value[1] !== 0 || value[2] !== 24 || value[3] !== 24)
        throw new Error("Expected a 0 0 24 24 viewBox: " + name);
      icons.set(name, value[4]);
      if (icons.size > 20000) throw new Error("Too many icons");
      at = entry.lastIndex;
      space();
      if (src[at] === "}") break;
      if (src[at++] !== ",") throw new Error("Expected a comma after " + name);
    }
    if (!icons.size) throw new Error("No icons in this file");
    return icons;
  }
  async function fetchBrandText(url) {
    const r = await fetch(url);
    if (!r.ok) throw new Error("Download HTTP " + r.status);
    return r.text();
  }

  function parseBrandPath(d) {
    let i = 0, cmd = "", x = 0, y = 0, sx = 0, sy = 0, cx = 0, cy = 0, qx = 0, qy = 0, prev = "";
    const out = [], number = /[+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?/iy;
    const space = () => { while (i < d.length && /[\s,]/.test(d[i])) i++; };
    const num = () => {
      space();
      number.lastIndex = i;
      const m = number.exec(d);
      if (!m || !Number.isFinite(+m[0]) || Math.abs(+m[0]) > 1e7) throw new Error("Invalid path number at " + i);
      i = number.lastIndex;
      return +m[0];
    };
    const flag = () => {
      space();
      // Consume one character: SVG arc flags can touch each other and the next coordinate.
      if (d[i] !== "0" && d[i] !== "1") throw new Error("Invalid arc flag at " + i);
      return +d[i++];
    };
    while (true) {
      space();
      if (i === d.length) break;
      if (/[a-z]/i.test(d[i])) cmd = d[i++];
      const rel = cmd === cmd.toLowerCase(), C = cmd.toUpperCase();
      if (!prev && C !== "M") throw new Error("Path must start with M");
      const ox = rel ? x : 0, oy = rel ? y : 0;
      if (C === "M") { x = ox + num(); y = oy + num(); sx = x; sy = y; out.push(["M", x, y]); cmd = rel ? "l" : "L"; }
      else if (C === "L") { x = ox + num(); y = oy + num(); out.push(["L", x, y]); }
      else if (C === "H") { x = ox + num(); out.push(["L", x, y]); }
      else if (C === "V") { y = oy + num(); out.push(["L", x, y]); }
      else if (C === "C") {
        const a = [ox + num(), oy + num(), ox + num(), oy + num(), ox + num(), oy + num()];
        out.push(["C", ...a]); cx = a[2]; cy = a[3]; x = a[4]; y = a[5];
      } else if (C === "S") {
        const r1x = /[CS]/.test(prev) ? 2 * x - cx : x, r1y = /[CS]/.test(prev) ? 2 * y - cy : y;
        const a = [ox + num(), oy + num(), ox + num(), oy + num()];
        out.push(["C", r1x, r1y, ...a]); cx = a[0]; cy = a[1]; x = a[2]; y = a[3];
      } else if (C === "Q" || C === "T") {
        let px, py;
        if (C === "Q") { px = ox + num(); py = oy + num(); }
        else { px = /[QT]/.test(prev) ? 2 * x - qx : x; py = /[QT]/.test(prev) ? 2 * y - qy : y; }
        const ex = ox + num(), ey = oy + num();
        out.push(["C", x + 2 / 3 * (px - x), y + 2 / 3 * (py - y), ex + 2 / 3 * (px - ex), ey + 2 / 3 * (py - ey), ex, ey]);
        qx = px; qy = py; x = ex; y = ey;
      } else if (C === "A") {
        const rx = num(), ry = num(), rot = num(), la = flag(), sw = flag(), ex = ox + num(), ey = oy + num();
        for (const c of brandArc(x, y, rx, ry, rot, la, sw, ex, ey)) out.push(["C", ...c]);
        x = ex; y = ey;
      } else if (C === "Z") { out.push(["Z"]); x = sx; y = sy; cmd = ""; }
      else throw new Error("Unsupported path command: " + cmd);
      if (out.length > 100000) throw new Error("Path is too complex");
      prev = C;
    }
    if (!out.length) throw new Error("Empty icon path");
    return out;
  }

  function brandArc(x1, y1, rx, ry, phiDeg, fa, fs, x2, y2) {
    if (x1 === x2 && y1 === y2) return [];
    if (rx === 0 || ry === 0) return [[x1, y1, x2, y2, x2, y2]];
    const phi = (phiDeg % 360) * Math.PI / 180, cp = Math.cos(phi), sp = Math.sin(phi);
    const dx = (x1 - x2) / 2, dy = (y1 - y2) / 2;
    const x1p = cp * dx + sp * dy, y1p = -sp * dx + cp * dy;
    rx = Math.abs(rx); ry = Math.abs(ry);
    const lam = x1p * x1p / (rx * rx) + y1p * y1p / (ry * ry);
    if (lam > 1) { rx *= Math.sqrt(lam); ry *= Math.sqrt(lam); }
    const num = rx * rx * ry * ry - rx * rx * y1p * y1p - ry * ry * x1p * x1p;
    const den = rx * rx * y1p * y1p + ry * ry * x1p * x1p;
    let co = Math.sqrt(Math.max(0, num / den)); if (fa === fs) co = -co;
    const cxp = co * rx * y1p / ry, cyp = -co * ry * x1p / rx;
    const cx = cp * cxp - sp * cyp + (x1 + x2) / 2, cy = sp * cxp + cp * cyp + (y1 + y2) / 2;
    const ang = (ux, uy, vx, vy) => Math.atan2(ux * vy - uy * vx, ux * vx + uy * vy);
    const t1 = ang(1, 0, (x1p - cxp) / rx, (y1p - cyp) / ry);
    let dt = ang((x1p - cxp) / rx, (y1p - cyp) / ry, (-x1p - cxp) / rx, (-y1p - cyp) / ry);
    if (!fs && dt > 0) dt -= 2 * Math.PI; else if (fs && dt < 0) dt += 2 * Math.PI;
    const segs = Math.ceil(Math.abs(dt) / (Math.PI / 2)), step = dt / segs, k = 4 / 3 * Math.tan(step / 4), res = [];
    const pt = (t) => [cx + rx * Math.cos(t) * cp - ry * Math.sin(t) * sp, cy + rx * Math.cos(t) * sp + ry * Math.sin(t) * cp];
    const dv = (t) => [-rx * Math.sin(t) * cp - ry * Math.cos(t) * sp, -rx * Math.sin(t) * sp + ry * Math.cos(t) * cp];
    for (let s = 0; s < segs; s++) {
      const a = t1 + s * step, b = a + step, p0 = pt(a), p3 = pt(b), d0 = dv(a), d3 = dv(b);
      res.push([p0[0] + k * d0[0], p0[1] + k * d0[1], p3[0] - k * d3[0], p3[1] - k * d3[1], p3[0], p3[1]]);
    }
    return res;
  }

  async function loadOpentype() {
    if (window.opentype) return window.opentype;
    if (!opentypeLoad) opentypeLoad = new Promise((resolve, reject) => {
      const script = document.createElement("script");
      script.src = "https://cdn.jsdelivr.net/npm/opentype.js@1.3.4/dist/opentype.min.js";
      script.onload = () => window.opentype ? resolve(window.opentype) : reject(new Error("Font converter unavailable"));
      script.onerror = () => { script.remove(); reject(new Error("Could not download the font converter")); };
      document.head.appendChild(script);
    }).catch((e) => { opentypeLoad = null; throw e; });
    return opentypeLoad;
  }

  async function convertBrand(icons, version) {
    const names = [...icons.keys()].sort(brandOrder);
    if (!brandVersion.test(version)) throw new Error("Invalid release version");
    brProgress("Loading the font converter...");
    const ot = await loadOpentype();
    const notdef = () => new ot.Glyph({ name: ".notdef", unicode: 0, advanceWidth: 512, path: new ot.Path() });
    const cffLen = (glyphs) => {
      const d = new DataView(new ot.Font({ familyName: "t", styleName: "Regular", unitsPerEm: 512,
        ascender: 448, descender: -64, glyphs }).toArrayBuffer());
      for (let i = 0, n = d.getUint16(4); i < n; i++)
        if (d.getUint32(12 + 16 * i) === 0x43464620) return d.getUint32(12 + 16 * i + 12);
      return 0;
    };
    const emptyCff = cffLen([notdef()]);
    const glyphs = [notdef()], kept = [], skipped = [];
    const X = (v) => Math.round(v * 512 / 24), Y = (v) => Math.round(448 - v * 512 / 24);
    for (let i = 0; i < names.length; i++) {
      if (i % 24 === 0) {
        brProgress("Converting " + names.length + " icons... " + i + "/" + names.length);
        await brYield();
      }
      const path = new ot.Path();
      try {
        const cmds = parseBrandPath(icons.get(names[i]));
        for (const c of cmds) {
          if (c.slice(1).some((v) => !Number.isFinite(v) || Math.abs(v) > 1e7)) throw new Error("Invalid path coordinate");
          if (c[0] === "M") path.moveTo(X(c[1]), Y(c[2]));
          else if (c[0] === "L") path.lineTo(X(c[1]), Y(c[2]));
          else if (c[0] === "C") path.curveTo(X(c[1]), Y(c[2]), X(c[3]), Y(c[4]), X(c[5]), Y(c[6]));
          else path.close();
        }
        // Browsers reject a font with a charstring over 64 KB (Type 2 limit); only huge paths can reach it.
        if (cmds.length > 4000) {
          const g = new ot.Glyph({ name: names[i], unicode: 0x100000, advanceWidth: 512, path });
          if (cffLen([notdef(), g]) - emptyCff > 65535) { skipped.push(names[i]); continue; }
        }
      } catch (e) { throw new Error(names[i] + ": " + e.message); }
      glyphs.push(new ot.Glyph({ name: names[i], unicode: 0x100000 + kept.length, advanceWidth: 512, path }));
      kept.push(names[i]);
    }
    if (!kept.length) throw new Error("No usable icons in this file");
    brProgress("Building the font...");
    await brYield();
    const font = new ot.Font({ familyName: "Custom Brand Icons", styleName: "Regular", unitsPerEm: 512,
      ascender: 448, descender: -64, glyphs });
    const data = font.toArrayBuffer(), index = "#" + version + "\n" + kept.join("\n") + "\n";
    if (data.byteLength > 3 * 1024 * 1024 || brandEncoder.encode(index).length > 512 * 1024)
      throw new Error("Converted icon set is too big");
    return { data, index, skipped };
  }

  function brButtons() {
    $("dkBrNet").disabled = $("dkBrFile").disabled = brBusy || !brState || !brState.sd;
    $("dkBrRemove").disabled = brBusy || !brState || !brState.sd || !brState.loaded;
  }
  function brStatus(s) {
    brState = s;
    $("dkBrDot").className = "dk-dot" + (s.loaded ? " ok" : "");
    brProgress(!s.sd ? "needs a microSD card" : s.loaded
      ? s.count + " icons, " + s.version + ", " + (s.size / 1024 / 1024).toFixed(2) + " MB" : "not installed");
    brButtons();
  }
  function clearBrand() {
    cbi = null;
    cbiNames = [];
    if (cbiFace) document.fonts.delete(cbiFace);
    cbiFace = null;
  }
  async function loadBrand(size) {
    const responses = await Promise.all([fetch("/cbi.otf?v=" + size), fetch("/cbi.names?v=" + size)]);
    for (const r of responses) if (!r.ok) throw new Error("HTTP " + r.status);
    const [buf, text] = await Promise.all([responses[0].arrayBuffer(), responses[1].text()]);
    const lines = text.split("\n"), header = lines.shift();
    if (lines[lines.length - 1] === "") lines.pop();
    if (!header.startsWith("#") || !brandVersion.test(header.slice(1)) || !lines.length || lines.length > 20000 ||
        lines.some((n, i) => !validBrandName(n) || (i && brandOrder(lines[i - 1], n) >= 0)))
      throw new Error("Invalid brand names file");
    const face = new FontFace("dkcbi", buf);
    await face.load();
    clearBrand();
    cbi = new Map(lines.map((n, i) => [n, 0x100000 + i]));
    cbiNames = lines;
    cbiFace = face;
    document.fonts.add(face);
    lateRender();
  }
  async function brRefresh() {
    brBusy = true;
    brButtons();
    try {
      const s = await api("/api/deck/brand");
      brStatus(s);
      if (s.loaded) await loadBrand(s.size);
      else clearBrand();
    } catch (e) {
      $("dkBrDot").className = "dk-dot err";
      brProgress("Brand icons unavailable: " + e.message);
    } finally { brBusy = false; brButtons(); }
  }
  async function brInstall(files) {
    if (brBusy || !brState || !brState.sd) return;
    brBusy = true;
    brButtons();
    $("dkBrDot").className = "dk-dot busy";
    try {
      let icons = new Map(), version = "file";
      if (files) {
        brProgress("Reading the .js files...");
        const srcs = [];
        for (const f of files) {
          if (f.size > 12 * 1024 * 1024) throw new Error("The .js file is too big: " + f.name);
          srcs.push(await f.text());
        }
        // A loader picked along with its chunks adds nothing but the icon count.
        const lds = srcs.map(brandLoader),
          ld = srcs.length > 1 ? lds.find(Boolean) : null;
        (ld ? srcs.filter((t, k) => !lds[k]) : srcs).forEach((t) => parseBrandSource(t, icons));
        if (ld && icons.size !== ld.count)
          throw new Error("Got " + icons.size + " icons, the loader lists " + ld.count + ": pick all " + ld.chunks.length + " cbi-*.js files");
      } else {
        brProgress("Finding the latest GitHub release...");
        const release = await fetch("https://api.github.com/repos/elax46/custom-brand-icons/releases/latest");
        if (!release.ok) throw new Error("GitHub HTTP " + release.status);
        const tag = (await release.json()).tag_name;
        if (typeof tag !== "string" || !brandVersion.test(tag)) throw new Error("Invalid GitHub release tag");
        version = tag.replace(/^v(?=\d)/, "");
        brProgress("Downloading Custom Brand Icons " + version + "...");
        const base = "https://cdn.jsdelivr.net/gh/elax46/custom-brand-icons@" + encodeURIComponent(tag) + "/dist/",
          src = await fetchBrandText(base + "custom-brand-icons.js"),
          ld = brandLoader(src);
        if (!ld) parseBrandSource(src, icons);
        else {
          for (let i = 0; i < ld.chunks.length; i++) {
            brProgress("Downloading Custom Brand Icons " + version + " (" + (i + 1) + "/" + ld.chunks.length + ")...");
            parseBrandSource(await fetchBrandText(base + ld.chunks[i]), icons);
          }
          if (icons.size !== ld.count) throw new Error("Got " + icons.size + " icons, the release lists " + ld.count);
        }
      }
      const { data, index, skipped } = await convertBrand(icons, version);
      brProgress("Sending to the device and installing...");
      const fd = new FormData();
      fd.append("font", new Blob([data], { type: "font/otf" }), "cbi.otf");
      fd.append("names", new Blob([index], { type: "text/plain" }), "cbi.names");
      const s = await api("/api/deck/brand", { method: "POST", body: fd });
      clearBrand();
      brStatus(s);
      try {
        await loadBrand(s.size);
        if (skipped.length) brProgress($("dkBrState").textContent + " (skipped, too complex: " + skipped.join(", ") + ")");
      } catch (e) { brProgress("Installed, but the portal could not read the font: " + e.message); }
    } catch (e) {
      $("dkBrDot").className = "dk-dot err";
      brProgress("Not installed: " + e.message + (files ? "" : '. Download the .js files from the release\'s dist folder and use "Upload .js files".'));
    } finally { brBusy = false; brButtons(); }
  }
  $("dkBrNet").onclick = () => brInstall(null);
  $("dkBrFile").onclick = () => $("dkBrInput").click();
  $("dkBrInput").onchange = (e) => {
    const files = [...e.target.files];
    e.target.value = "";
    if (files.length) brInstall(files);
  };
  $("dkBrRemove").onclick = async () => {
    if (brBusy || !brState || !brState.sd) return;
    brBusy = true;
    brButtons();
    brProgress("Removing brand icons...");
    try {
      const s = await api("/api/deck/brand/remove", { method: "POST" });
      clearBrand();
      brStatus(s);
      if (deck) renderPage();
    } catch (e) { brProgress("Could not remove brand icons: " + e.message); }
    finally { brBusy = false; brButtons(); }
  };

  function renderIcons() {
    const t = pages()[cur].tiles[icFor];
    const q = $("dkIcQ").value.trim().toLowerCase().replace(/^mdi:/, "");
    const cur0 = (t[icKey] || "").replace(/^mdi:/, "");
    const all = mdiNames.concat(cbiNames.map((n) => "phu:" + n));
    const list = q ? all.filter((n) => n.toLowerCase().includes(q)) : all;
    const shown = list.slice(0, 240);
    $("dkIcInfo").textContent =
      (t[icKey]
        ? "Chosen: " + t[icKey]
        : icKey === "onIcon"
          ? "On icon: the same as the tile's icon"
          : "Automatic (the entity icon in HA, else a default)") +
      " - " +
      list.length +
      " match" +
      (list.length === 1 ? "" : "es") +
      (list.length > shown.length ? ", showing " + shown.length : "");
    $("dkIcGrid").innerHTML =
      shown
        .map(
          (n) =>
            '<button type="button" class="dk-ibtn' +
            (n === cur0 ? " on" : "") +
            '" data-n="' +
            esc(n) +
            '" title="' +
            esc(n.startsWith("phu:") ? n : "mdi:" + n) +
            '"><i>' +
            String.fromCodePoint(iconCp(n)) +
            "</i><small>" +
            esc(n) +
            "</small></button>",
        )
        .join("") || '<p class="dk-empty">Nothing matches.</p>';
    $("dkIcGrid")
      .querySelectorAll("[data-n]")
      .forEach((b) => (b.onclick = () => setIcon(b.dataset.n.startsWith("phu:") ? b.dataset.n : "mdi:" + b.dataset.n)));
  }
  function setIcon(v) {
    const t = pages()[cur].tiles[icFor];
    if (v) t[icKey] = v;
    else delete t[icKey];
    if (icKey === "icon" && v && v !== "none" && t.iconStyle === "text") delete t.iconStyle;
    setDirty(true);
    $("dkIcPick").classList.remove("show");
    renderPage();
  }
  function openIcons(i, key) {
    if (!mdi && !cbi) {
      alert("Install the icon font first (Icons card above).");
      return;
    }
    icFor = i;
    icKey = key || "icon";
    const opt = iconOptional(pages()[cur].tiles[i]);
    $("dkIcAuto").textContent = icKey === "onIcon" ? "Same" : opt ? "No icon" : "Automatic";
    $("dkIcNone").hidden = icKey === "onIcon" || opt;
    $("dkIcQ").value = "";
    $("dkIcPick").classList.add("show");
    renderIcons();
    $("dkIcQ").focus();
  }
  $("dkIcQ").oninput = renderIcons;
  $("dkIcAuto").onclick = () => setIcon("");
  $("dkIcNone").onclick = () => setIcon("none");
  $("dkIcClose").onclick = () => $("dkIcPick").classList.remove("show");
  $("dkIcPick").onclick = (e) => {
    if (e.target === $("dkIcPick")) $("dkIcPick").classList.remove("show");
  };

  window.dkHeaderSync = (on) => {
    if (on === headerOn) return;
    headerOn = on;
    if (deck) renderPage();
  };

  /* The Sleep card's "After waking show" list (portal.js). */
  const pagesSync = () =>
    window.snPagesSync &&
    window.snPagesSync(
      deck.pages.filter((p) => p.type !== "metrics").map((p, i) => ({ id: p.id || "page" + (i + 1), name: p.name })),
    );

  /* save; the Printers page saves the same deck from its save bar */
  async function saveDeck() {
    const rev = deckRev,
      body = JSON.stringify(deck);
    try {
      await api("/api/deck", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: body,
      });
      notePrnSaved(JSON.parse(body).printers);
      if (rev === deckRev) setDirty(false);
      pagesSync();
      return true;
    } catch (e) {
      alert("Not saved: " + e.message);
      return false;
    }
  }
  /* Typed serial and code of LAN printers; empty fields keep what is stored. */
  const typedSecrets = () =>
    (deck && deck.printers ? deck.printers : []).filter((d) => {
      const v = prnSec.get(d);
      return d.source !== "ha" && v && (v.s || v.c);
    });
  /* Taken before the deck is sent, so each secret goes to the id that deck holds. */
  const secretSnap = () =>
    typedSecrets().map((d) => {
      const v = prnSec.get(d);
      return { d: d, id: d.id, s: v.s || "", c: v.c || "" };
    });
  async function storeSecrets(list) {
    for (const x of list) {
      const q = new URLSearchParams();
      q.set("id", x.id);
      q.set("serial", x.s);
      q.set("code", x.c);
      await api("/api/printers/secret", { method: "POST", body: q });
      const v = prnSec.get(x.d); /* retyped while it was sent: keep the newer one */
      if (v && (v.s || "") === x.s && (v.c || "") === x.c) prnSec.delete(x.d);
    }
    if (list.length) {
      renderPrinters();
      printersStatus();
    }
  }
  $("dkSave").onclick = saveDeck;
  /* The Printers page's save bar (portal.js) also stores the printer list and typed secrets. */
  window.snPageSave = window.snPageSave || {};
  /* Pages, tiles and printers are one deck.json: this bar saves and reverts editor changes too. */
  window.snPageSave.printers = {
    dirty: () => dirty || typedSecrets().length > 0,
    note: () => (dirty ? "Unsaved deck changes (printers, pages and tiles)" : "Unsaved changes"),
    revertAsk: () =>
      dirty ? "Revert also drops the unsaved changes on Pages & tiles. Revert?" : "",
    async save() {
      /* The device must know the printer before its serial and code apply. */
      const snap = secretSnap();
      if (dirty && !(await saveDeck())) return false;
      try {
        await storeSecrets(snap);
        return true;
      } catch (e) {
        alert("Serial and code not saved: " + e.message);
        return false;
      }
    },
    async revert() {
      if (dirty) await loadDeck();
      else
        (deck && deck.printers ? deck.printers : []).forEach((d) => prnSec.delete(d));
      renderPrinters();
      if (window.snSaveBarUpdate) window.snSaveBarUpdate();
    },
  };
  window.addEventListener("beforeunload", (e) => {
    if (dirty || typedSecrets().length) {
      e.preventDefault();
      e.returnValue = "";
    }
  });
  function useDeck(r) {
    deck = r.deck;
    deck.pages = deck.pages.filter((p) => p.type !== "metrics");
    /* Up to 1.7.0 "printer" on a page was its printer and a condition at once; read as deck_config.cpp does. */
    deck.pages.forEach((p) => {
      if (p.printer) {
        p.printerPage = p.printerPage || p.printer;
        if (!p.when) {
          p.when = { printer: p.printer, state: "on" };
          delete p.auto;
        }
      }
      delete p.printer;
    });
    headerOn = r.header !== false;
    notePrnSaved(deck.printers);
  }
  /* Revert on the Printers page: the deck as stored, so unsaved editor changes go too. */
  async function loadDeck() {
    try {
      useDeck(await api("/api/deck"));
    } catch (e) {
      alert("Not reloaded: " + e.message);
      return;
    }
    sel = more = -1;
    moreFrame = null;
    msel.clear();
    cur = Math.max(0, Math.min(cur, pages().length - 1));
    setDirty(false);
    render();
    pagesSync();
  }

  $("dkPrnAdd").onclick = () => {
    deck.printers = deck.printers || [];
    let n = deck.printers.length + 1;
    while (deck.printers.some((d) => d.id === "printer" + n)) n++;
    deck.printers.push({ id: "printer" + n, name: "Printer " + n, ip: "" });
    setDirty(true);
    renderPrinters();
    const ip = document.querySelector('[data-pr="' + (deck.printers.length - 1) + '"][data-prk="ip"]');
    if (ip) ip.focus();
  };
  (async function init() {
    const host = document.getElementById("prnListHost");
    if (host) host.appendChild($("dkPrnCard"));
    haStatus();
    printersStatus();
    setInterval(() => {
      if (visible()) {
        haStatus();
        printersStatus();
      }
    }, 3000);
    /* The pages first: the deck sends one file at a time, and the icon fonts are 1-2 MB each. */
    try {
      const [r] = await Promise.all([api("/api/deck"), loadPc()]);
      ori = ori || "landscape";
      useDeck(r);
      render();
      pagesSync();
    } catch (e) {
      $("dkPage").innerHTML = '<p class="dk-empty">' + esc(e.message) + "</p>";
    }
    try {
      await loadEnts();
    } catch (e) {}
    icRefresh();
    brRefresh();
  })();
})();
