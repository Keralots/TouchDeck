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
