// The page editor: Add tile, page summary, renderPage() and the bindings of rows, settings and grid.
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
      ? group("Media", entry("dkAddMedia", "Now playing") + (window.snPc ? entry("dkAddViz", "Visualizer") : ""))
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
    shown =
      "While " +
      (pr ? pr.name || pr.id : w.printer || "a printer") +
      " is " +
      (w.state === "printing" ? "printing" : "on");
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
const showSummary = (v) => (v.el.querySelector(".dk-psum").textContent = pageSummary(v.p, v.c, v.r, v.land));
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
    deselect();
    moreFrame = null;
  }
  for (const t of msel) if (!p.tiles.includes(t) || hidT(t)) msel.delete(t);
  const top = msel.size ? -1 : p.tiles.indexOf(picked);
  if (top < 0 || top !== sel || hidT(picked)) picked = null;
  const [c, r] = grid(p);
  const v = { ps, el, p, c, r, land: ori === "landscape", at: layout(p) };
  el.innerHTML = pageHtml(v);
  /* Folded hints first: the rows must be in their place before anything scrolls to them. */
  if (window.snFoldTips) window.snFoldTips();
  el.querySelectorAll(".dk-tile:not(.dk-gbar) > .dk-more").forEach(optionTabs);
  if (showPicked) {
    showPicked = false;
    scrollToRow(".dk-picked .dk-tile");
  }
  bindRows(v);
  bindPageSettings(v);
  bindGrid(v);
  bindAddTile(v);
  bindGroupBar(v);
  bindConditions(v);
  bindTileOptions(v);
  bindColours(v);
  bindPrinterTiles(v);
  bindHttpSensor(v);
  bindRowFields(v);
  bindPcTiles(v);
}
/* The page's HTML: settings, grid preview, group bar and tile rows. */
function pageHtml(v) {
  const { ps, p, c, r, land, at } = v;
  const top = msel.size ? -1 : p.tiles.indexOf(picked),
    pick = (scr.pick || { landscape: [6, 4], portrait: [4, 6] })[ori],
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
    (selectMode ? " on" : "") +
    '" id="dkSelT" aria-pressed="' +
    selectMode +
    '" title="Tap tiles to select several, then change them together">' +
    (selectMode ? "Done" : "Select") +
    "</button>" +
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
      g += '<div class="dk-cell" style="grid-area:' + (2 * y + 1) + "/" + (2 * x + 1) + '/span 2/span 2"></div>';
  const hd = headerOn ? 30 : 0;
  /* Wide windows: grid preview (sticky) left, tile list right; narrow: stacked. */
  h +=
    '<div class="dk-split"><div class="dk-left"><div class="dk-grid' +
    (land ? "" : " pt") +
    (selectMode ? " selmode" : "") +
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
              divLines(
                f,
                b,
                p.tiles
                  .map((t, k) => k)
                  .filter((k) => p.tiles[k].frame === f.id && at[k])
                  .map((k) => at[k]),
              )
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
    '<p class="field-hint">Drag a tile to move it, or onto another tile, which then moves to where the dragged one was; the corner handle resizes. Both go in half-cell steps. Tap a tile to put its settings first in the list. To select several, press Select and tap them (or Ctrl+click or long-press them, or drag across them from an empty cell): they then move together and share one set of settings.</p>';
  if (sel >= 0 && p.tiles[sel] && ps.length > 1)
    h +=
      '<div class="dk-row"><span class="dk-tsub" style="margin:0">Move the selected tile to</span><select id="dkMvPg" style="width:auto">' +
      ps.map((q, i) => (i === cur ? "" : opt(String(i), q.name || q.id, false))).join("") +
      '</select><button type="button" class="btn" id="dkMv">Move</button></div>';
  const rows = p.tiles.map((t, i) => {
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
        t.entity || (isHttpSensor(t) ? "HTTP sensor" + (t.http.path ? ": " + t.http.path : "") : acts || "no entity"),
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
      rowTail(i) +
      "</div>" +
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
  return h;
}
/* Tile rows: select, reorder, remove, type, size, entity and the options toggle. */
function bindRows(v) {
  const { el, p } = v;
  /* A click on a row's free area selects its tile in the preview. */
  el.querySelectorAll("#dkTiles > .dk-tile").forEach((row) => {
    const x = row.querySelector("[data-x]");
    if (x)
      row.onclick = (e) => {
        const k = +x.dataset.x;
        if (e.target.closest("input,select,button,textarea,a,label,.dk-more")) return;
        if (selectMode) return tapTile(p, k, e, false);
        if (k === sel) return;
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
        edited();
      }),
  );
  el.querySelectorAll("[data-s]").forEach(
    (x) =>
      (x.onchange = (e) => {
        setSize(p.tiles[+x.dataset.s], e.target.value);
        edited();
      }),
  );
  el.querySelectorAll("[data-e]").forEach((x) => (x.onclick = () => openPicker(+x.dataset.e)));
  el.querySelectorAll("[data-ep]").forEach((x) => (x.onclick = () => openPicker(+x.dataset.ep, false, true)));
  el.querySelectorAll("[data-ex]").forEach(
    (x) =>
      (x.onclick = () => {
        delete p.tiles[+x.dataset.ex].entity;
        edited();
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
        edited();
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
        edited();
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
}
/* Page settings: name, grid, stacking, home, order, copy, delete, when it shows. */
function bindPageSettings(v) {
  const { ps, p, c, r } = v;
  $("dkPName").oninput = (e) => {
    p.name = e.target.value;
    setDirty(true);
    renderTabs();
    showSummary(v);
  };
  const setGrid = (gc, gr) => {
    p.layouts = p.layouts || {};
    p.layouts[ori] = { cols: gc, rows: gr };
    edited();
  };
  $("dkPCols").onchange = (e) => setGrid(+e.target.value, r);
  $("dkPRows").onchange = (e) => setGrid(c, +e.target.value);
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
    showSummary(v);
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
    deselect();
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
      q.tiles.forEach((t) =>
        ["tap", "hold"].forEach((k) => t[k] && t[k].action === "page" && t[k].page === p.id && links.push([t, k])),
      ),
    );
    if (
      !confirm(
        'Delete the page "' +
          (p.name || p.id) +
          '"?' +
          (links.length
            ? "\n" + links.length + (links.length > 1 ? " tiles open" : " tile opens") + " it; they will do nothing."
            : ""),
      )
    )
      return;
    links.forEach(([t, k]) => (t[k] = { action: "none" }));
    deck.pages.splice(deck.pages.indexOf(p), 1);
    cur = 0;
    setDirty(true);
    render();
  };
  $("dkPsetT").onclick = () => {
    psetOpen = !psetOpen;
    $("dkPset").classList.toggle("hidden", !psetOpen);
    $("dkPsetT").classList.toggle("on", psetOpen);
    $("dkPsetT").setAttribute("aria-expanded", String(psetOpen));
  };
  $("dkPWh").onchange = (e) => {
    const v = e.target.value;
    if (!v) {
      delete p.when;
      delete p.auto;
    } else p.when = newWhen(v, "", p.printerPage || (p.tiles.find((t) => t.type === "printer") || {}).printer);
    if (v === "button") delete p.auto;
    edited();
  };
  if ($("dkPAuto"))
    $("dkPAuto").onchange = (e) => {
      if (e.target.checked) p.auto = true;
      else delete p.auto;
      setDirty(true);
    };
}
/* The grid preview: drag, resize, band select and the Preview as if switches. */
function bindGrid(v) {
  const { el, p, at } = v;
  $("dkSelT").onclick = () => {
    selectMode = !selectMode;
    if (selectMode) {
      deselect();
      picked = null;
    }
    renderPage();
  };
  el.querySelectorAll("[data-g]").forEach((n) => (n.onpointerdown = (e) => gdrag(e, p, at, +n.dataset.g, false)));
  el.querySelectorAll("[data-rs]").forEach((n) => (n.onpointerdown = (e) => gdrag(e, p, at, +n.dataset.rs, true)));
  $("dkGrid").onpointerdown = (e) => {
    if (!e.target.closest(".dk-gt")) gband(e, p, at);
  };
  el.querySelectorAll("[data-pv]").forEach(
    (b) =>
      (b.onclick = () => {
        pv[b.dataset.pv] = b.dataset.pvv === "1";
        sel = -1;
        renderPage();
      }),
  );
}
/* The Add tile panel and what each of its buttons adds. */
function bindAddTile(v) {
  const { p } = v;
  $("dkAddToggle").onclick = () => setTilePickerOpen(!tilePickerOpen());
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
    edited();
  };
  if ($("dkAddMedia"))
    $("dkAddMedia").onclick = () => {
      const t = { id: "np" + Date.now().toString(36), type: "media" };
      setSize(t, "2x2");
      addTile(p, t);
      edited();
      if (!window.snPc) openPicker(p.tiles.indexOf(t)); /* PC off: a Home Assistant player */
    };
  if ($("dkAddAgent"))
    $("dkAddAgent").onclick = () => {
      const t = { id: "ai" + Date.now().toString(36), type: "agent" };
      setSize(t, "1x1");
      addTile(p, t);
      edited();
    };
  if ($("dkAddViz"))
    $("dkAddViz").onclick = () => {
      const t = { id: "z" + Date.now().toString(36), type: "viz" };
      setSize(t, "2x1");
      addTile(p, t);
      edited();
    };
  $("dkAddWeather").onclick = () => {
    const t = { id: "w" + Date.now().toString(36), type: "weather" };
    setSize(t, "2x2");
    addTile(p, t);
    edited();
    /* A deck without a place: go to the place fields. */
    if (!deck.weather || (!deck.weather.lat && !deck.weather.lon && !deck.weather.entity)) showWeatherCard();
  };
  $("dkAddClock").onclick = () => {
    const t = { id: "k" + Date.now().toString(36), type: "clock" };
    setSize(t, "2x1");
    addTile(p, t);
    edited();
  };
  if ($("dkAddPcCmd"))
    $("dkAddPcCmd").onclick = () => {
      const t = { id: "c" + Date.now().toString(36), type: "action" };
      pcCmdSet(t, "media_play_pause");
      addTile(p, t);
      more = p.tiles.length - 1;
      edited();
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
      edited();
    };
  $("dkAddHttp").onclick = () => {
    addTile(p, { id: "h" + Date.now().toString(36), type: "action", label: "Button", tap: { action: "none" } });
    more = p.tiles.length - 1;
    edited();
  };
  $("dkAddDev").onclick = async () => {
    if (!DECK.metrics.length) await loadPc();
    if (!DECK.metrics.length) {
      alert("This firmware has no deck metrics.");
      return;
    }
    const used = p.tiles.filter((t) => t.type === "metric" && t.pc === DECK.id).map((t) => t.metric);
    const m = DECK.metrics.find((x) => !used.includes(x.id)) || DECK.metrics[0];
    addTile(p, { id: "m" + Date.now().toString(36), type: "metric", pc: DECK.id, metric: m.id, style: "number" });
    edited();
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
      const usedIds = p.tiles.filter((t) => t.type === "metric" && (t.pc || pcs[0].id) === pc.id).map((t) => t.metric);
      const m = metrics.find((x) => !usedIds.includes(x.id)) || metrics[0];
      addTile(
        p,
        Object.assign(
          { id: "m" + Date.now().toString(36), type: "metric", metric: m.id, style: "number" },
          pcs.length > 1 ? { pc: pc.id } : {},
        ),
      );
      edited();
    };
}
function render() {
  renderTabs();
  renderPage();
  renderWeather();
  ledSync();
  renderPrinters();
}
