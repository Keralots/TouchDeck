// PC tiles: the companion PCs and their metrics, metric rows and the PC volume slider.
async function loadPc() {
  try {
    const c = await api("/api/config");
    if (c.screen) scr = c.screen;
    setupNew = !!c.setup;
    devIp = c.ip || "";
    devHost = (c.network || {}).hostname || "touchdeck";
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
const pcOf = (t) => (t.pc === DECK.id ? DECK : pcs.find((x) => x.id === (t.pc || "")) || (!t.pc && pcs[0]) || null);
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
    (m ? "" : '<option value="' + t.metric + '" selected>#' + t.metric + " (not in the last packet)</option>");
  return (
    '<div class="dk-tile">' +
    icBtn(t, i, cp, col, "PC", cp ? t.icon : "Choose an icon") +
    '<div class="dk-tmain"><input type="text" data-l="' +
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
    "</div>" +
    (t.style === "rows" ? rowsField(t, i, ml) : "") +
    '<div class="dk-more">' +
    metricFields(t, i) +
    colorField(t, i) +
    whenField(t, i) +
    "</div>" +
    "</div>"
  );
}
/* The unit a metric's value is sent in (the deck may show 1500 KB/s as 1.5 MB/s). */
const metricUnit = (t) => (mlist(t).find((x) => x.id === t.metric) || {}).unit || "";
/* Icon size and the animated icon's motion, and the levels the value warns at. */
function metricFields(t, i) {
  const u = metricUnit(t);
  let h = "";
  if (metricIcon(t)) {
    if (metricLarge(t))
      h +=
        '<div class="field">' +
        lbl(
          "Icon size",
          "The round button left of the tile's name picks the icon. Large puts it left of the name and the number where the tile has room, above the number on a tall tile. A chart or bar gets a little shorter; a narrow one keeps the small icon. Icons > Large icon size sets how big.",
        ) +
        '<select data-is="' +
        i +
        '">' +
        opt("", "Small, before the name", t.iconStyle !== "large") +
        opt("large", "Large", t.iconStyle === "large") +
        "</select></div>";
    h += motionField(t, i);
  }
  return (
    (h ? grp("Icon", h) : "") +
    (t.style === "rows"
      ? ""
      : grp(
          "Warning",
          levelFields(
            t,
            i,
            "In the unit the PC sends" +
              (u ? ": " + u : "") +
              ". Critical lower than Warn = low is bad. Both unset: the warning threshold on the PC page decides, and a battery warns at 20 %.",
          ),
          true,
        ))
  );
}
/* Rows style: up to four metrics with bars, up to three more in the line under them. */
function rowsField(t, i, ml) {
  const sel = (kind, k, cur) =>
    "<select data-" +
    kind +
    '="' +
    i +
    ":" +
    k +
    '"><option value="">-</option>' +
    ml
      .map((x) => '<option value="' + x.id + '"' + (x.id === cur ? " selected" : "") + ">" + esc(x.name) + "</option>")
      .join("") +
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
    '<div class="dk-tile">' +
    icBtn(t, i, cp, t.color || "#7DB5FF", "PC", t.icon || "Choose an icon") +
    '<div class="dk-tmain"><input type="text" data-l="' +
    i +
    '" value="' +
    esc(t.label || "") +
    '" placeholder="PC volume"><div class="dk-tsub">' +
    (pcs.length > 1 && pcOf(t) ? esc(pcOf(t).name) + " v" : "V") +
    "olume: drag sideways to set it, tap mutes</div></div>" +
    '<div class="dk-tact">' +
    (pcs.length > 1
      ? '<select data-vpc="' + i + '">' + pcs.map((x) => opt(x.id, x.name, pcOf(t) === x)).join("") + "</select>"
      : "") +
    sizeSel(t, i) +
    "</div>" +
    '<div class="dk-more">' +
    colorField(t, i) +
    whenField(t, i) +
    "</div>" +
    "</div>"
  );
}
/* PC volume and PC metric tile fields. */
function bindPcTiles(v) {
  const { el, p } = v;
  el.querySelectorAll("[data-vpc]").forEach(
    (x) =>
      (x.onchange = (e) => {
        const t = p.tiles[+x.dataset.vpc];
        if (e.target.value === (pcs[0] && pcs[0].id)) delete t.pc;
        else t.pc = e.target.value;
        edited();
      }),
  );
  el.querySelectorAll("[data-pc]").forEach(
    (x) =>
      (x.onchange = (e) => {
        const t = p.tiles[+x.dataset.pc];
        t.pc = e.target.value;
        const ml = mlist(t);
        if (t.type === "metric" && ml.length && !ml.find((y) => y.id === t.metric)) t.metric = ml[0].id;
        if (t.style === "rows") Object.assign(t, defaultRows(t), { metric: defaultRows(t).rows[0] || t.metric });
        if (t.style === "rows" && !(t.detail || []).length) delete t.detail;
        edited();
      }),
  );
  el.querySelectorAll("[data-fpc]").forEach(
    (x) =>
      (x.onclick = async (e) => {
        e.preventDefault();
        const pc = pcs.find((y) => y.id === x.dataset.fpc);
        if (!pc || !confirm('Forget the PC "' + pc.name + '"? Its tiles show it as unknown until it sends again.'))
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
        edited();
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
      edited();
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
        edited();
      }),
  );
}
