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
