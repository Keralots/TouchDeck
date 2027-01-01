// The panel beside the grid: the selected tile, the selected group, or the page's tiles and settings.
const panelView = () => (msel.size ? "group" : sel >= 0 ? "tile" : ptab);
const panelKey = (p) => (sel >= 0 ? "t-" + p.tiles[sel].id : panelView());
function panelHtml(v) {
  const { p, ps, at } = v,
    view = panelView();
  if (view === "group") return groupBar(p, ps, at);
  if (view === "tile") return tilePanel(v);
  return (
    '<div class="dk-ptabs" role="tablist">' +
    [
      ["tiles", "Tiles on this page"],
      ["page", "Page settings"],
    ]
      .map(
        ([k, label]) =>
          '<button type="button" role="tab" data-pt2="' +
          k +
          '" aria-selected="' +
          (view === k) +
          '"' +
          (view === k ? ' class="on"' : "") +
          ">" +
          label +
          "</button>",
      )
      .join("") +
    "</div>" +
    (view === "page" ? pageSettings(v) : tileList(v))
  );
}
function tilePanel({ p, ps }) {
  const t = p.tiles[sel];
  return (
    '<div class="dk-pcap"><span class="dk-sec">Selected tile</span>' +
    (hidT(t) ? '<span class="dk-tsub">hidden in this preview</span>' : "") +
    '<button type="button" class="dk-close" id="dkClose" title="Close (Esc)" aria-label="Close">&#215;</button></div>' +
    tileRow(t, sel) +
    '<div class="dk-pfoot">' +
    (ps.length > 1
      ? '<select id="dkMvPg" aria-label="Move to page"><option value="">Move to page...</option>' +
        ps.map((q, i) => (i === cur ? "" : opt(String(i), q.name || q.id, false))).join("") +
        "</select>"
      : "") +
    '<button type="button" class="btn btn-danger" data-x="' +
    sel +
    '">Remove</button></div>'
  );
}
/* The tiles in their order, which is also how tiles without a place fill the page. */
function tileList({ p, c, r, at }) {
  let cells = 0;
  at.forEach((a) => {
    if (a) cells += (a.w * a.h) / 4;
  });
  return (
    '<div class="dk-tiles" id="dkTiles">' +
    p.tiles
      .map((t, k) =>
        offT(t)
          ? ""
          : '<div class="dk-li"><button type="button" class="dk-pick" data-pick="' +
            k +
            '">' +
            tileMark(t) +
            "<b>" +
            esc(tileName(t)) +
            "</b><em>" +
            (hidT(t) ? "hidden now" : esc(tileVal(t).v)) +
            '</em></button><button type="button" class="dk-up" data-u="' +
            k +
            '" title="Move up" aria-label="Move up"' +
            (k ? "" : " disabled") +
            ">&#8593;</button></div>",
      )
      .join("") +
    (p.tiles.length ? "" : '<p class="dk-empty">No tiles yet. Add one with "+ Add tile".</p>') +
    '</div><div class="dk-pnote"><p class="dk-cap">' +
    +cells.toFixed(2) +
    " of " +
    c * r +
    " cells used</p>" +
    pcList() +
    '<p class="field-hint">Drag a tile (on a touch screen hold it first) to move it, or onto another tile to swap them; the corner handle resizes, both in half-cell steps. Click a tile for its settings. To change several together, press Select and tap them, Ctrl+click or long-press them, or drag across them from an empty cell.</p></div>'
  );
}
function pageSettings({ ps, p, c, r, land }) {
  const pick = (scr.pick || { landscape: [6, 4], portrait: [4, 6] })[ori],
    oriHint =
      "Every page keeps a landscape and a portrait layout; the editor shows the one of the deck's rotation. To edit the other, turn the deck in Appearance > Rotation.",
    check = (id, on, off, title, hint) =>
      '<label class="check-row standalone"><input type="checkbox" id="' +
      id +
      '"' +
      (on ? " checked" : "") +
      (off ? " disabled" : "") +
      '><span class="check-box"></span><span class="check-text"><strong>' +
      title +
      '</strong><span class="ct-hint">' +
      hint +
      "</span></span></label>";
  return (
    '<div class="dk-pset" id="dkPset"><div class="field"><label class="field-label" for="dkPName">Page name</label><input type="text" id="dkPName" value="' +
    esc(p.name || "") +
    '"></div><div class="field"><span class="field-label">Grid (columns x rows)<button type="button" class="tip-btn" data-tg title="' +
    esc(oriHint) +
    '">?</button></span><p class="field-hint tip">' +
    esc(oriHint) +
    '</p><div class="dk-row"><select id="dkPCols" aria-label="Columns">' +
    gridOpts(pick[0], c) +
    '</select><span>x</span><select id="dkPRows" aria-label="Rows">' +
    gridOpts(pick[1], r) +
    "</select><span>" +
    (land ? "Landscape" : "Portrait") +
    "</span></div></div>" +
    pageWhenField(p) +
    check(
      "dkPStack",
      stackedAt(ps, cur),
      cur === 0,
      "Below the previous page",
      "Stacked pages form one column: swipe up and down between them, left and right to the next column. Move left/right moves a column head with its column, or swaps a stacked page within its column.",
    ) +
    check(
      "dkPHome",
      p.home,
      false,
      "Home page",
      "The deck starts on this page after power-on or a restart, and falls back to it when a shown page goes away. Only one page is home; while it is hidden (a condition or a printer that is off) the first page takes its place.",
    ) +
    '<div class="dk-row dk-pbtns"><button type="button" class="btn" id="dkPLeft">Move left</button><button type="button" class="btn" id="dkPRight">Move right</button><button type="button" class="btn" id="dkPDup">Duplicate</button><button type="button" class="btn btn-danger" id="dkPDel">Delete page</button></div></div>'
  );
}
function closePanel() {
  msel.clear();
  selectMode = false;
  deselect();
  renderPage();
}
function bindPanel({ el }) {
  if ($("dkClose")) $("dkClose").onclick = closePanel;
  el.querySelectorAll("[data-pt2]").forEach(
    (b) =>
      (b.onclick = () => {
        ptab = b.dataset.pt2;
        renderPage();
      }),
  );
  el.querySelectorAll("[data-pick]").forEach(
    (b) =>
      (b.onclick = (e) => {
        if (selectMode) return tapTile(pages()[cur], +b.dataset.pick, e, false);
        sel = +b.dataset.pick;
        renderPage();
      }),
  );
  $("dkPsetT").onclick = () => {
    msel.clear();
    selectMode = false;
    deselect();
    ptab = "page";
    renderPage();
    $("dkPanel").scrollIntoView({ block: "nearest", behavior: "smooth" });
  };
}
/* Narrow windows: the panel of a selected tile is a sheet over the page's end. Keep the tile above it. */
function sheetRoom() {
  const box = $("dkPanel");
  if (getComputedStyle(box).position !== "fixed") return;
  const t = document.querySelector("#dkGrid .dk-gt.sel, #dkGrid .dk-gt.msel");
  if (!t) return;
  const over = t.getBoundingClientRect().bottom + 12 - box.getBoundingClientRect().top;
  if (over > 0) window.scrollBy({ top: over, behavior: "instant" });
}
document.addEventListener("keydown", (e) => {
  if (e.key !== "Escape" || e.defaultPrevented || visiblePage() !== "deck" || tilePickerOpen()) return;
  if ((sel >= 0 || msel.size) && !document.querySelector(".dk-modal.show")) closePanel();
});
/* A tile's main fields and its options. */
function tileRow(t, i) {
  if (t.type === "metric") return metricRow(t, i);
  if (t.type === "clock") return clockRow(t, i);
  if (t.type === "media") return mediaRow(t, i);
  if (t.type === "viz") return vizRow(t, i);
  if (t.type === "weather") return weatherRow(t, i);
  if (t.type === "agent") return agentRow(t, i);
  if (t.type === "photo") return photoRow(t, i);
  if (isPcVol(t)) return pcVolRow(t, i);
  if (t.type === "printer") return printerRow(t, i);
  const d = domainOf(t.entity);
  const en = entMap[t.entity];
  const nm = en && en.name ? en.name : t.entity || (isHttpSensor(t) ? "HTTP sensor" : "No entity");
  const cp = iconOptional(t) ? iconCp(t.icon) : tileCp(t);
  const acts = isHttpSensor(t)
    ? ""
    : [t.tap && "Tap: " + actText(t.tap), t.hold && "Hold: " + actText(t.hold)].filter(Boolean).join(" \u00b7 ");
  return (
    '<div class="dk-tile">' +
    icBtn(
      t,
      i,
      cp,
      t.color || COL[d] || "#7DB5FF",
      esc((d || "?").slice(0, 2).toUpperCase()),
      t.icon === "none" ? "No icon" : cp ? t.icon || (en && en.icon) || "automatic" : "Choose an icon",
    ) +
    '<div class="dk-tmain"><input type="text" data-l="' +
    i +
    '" value="' +
    esc(t.label === "" ? " " : t.label || "") +
    '" placeholder="' +
    esc(nm) +
    '"><div class="dk-tsub">' +
    esc(t.entity || (isHttpSensor(t) ? "HTTP sensor" + (t.http.path ? ": " + t.http.path : "") : acts || "no entity")) +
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
    "</div>" +
    moreRow(t, i) +
    "</div>"
  );
}
