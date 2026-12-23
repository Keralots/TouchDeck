// What the tiles show now, from GET /api/deck/values: states of the entities the deck follows and
// metric values. A tile that is not saved yet has no value.
let vals = { link: "", ha: {}, pc: {} };
async function loadValues() {
  if (!deck || document.hidden || visiblePage() !== "deck") return;
  try {
    vals = await api("/api/deck/values");
  } catch (e) {
    vals = { link: "", ha: {}, pc: {} };
  }
  showValues();
}
const haVal = (id) => (vals.link === "connected" && vals.ha[id]) || null;
const isNum = (s) => s !== "" && isFinite(s);
/* formatValue() and formatDuration() of deck_ui_bind.cpp. */
function fmtNum(v, dec) {
  if (dec != null) return v.toFixed(dec);
  if (Math.abs(v) >= 1) return Math.abs(v - Math.round(v)) < 0.05 ? String(Math.round(v)) : v.toFixed(1);
  return String(+v.toFixed(2) || 0);
}
function fmtDur(v, unit) {
  const k = { ms: 0.001, s: 1, min: 60, h: 3600, d: 86400 }[unit];
  if (!k) return null;
  const t = Math.floor(Math.abs(v * k)),
    d = Math.floor(t / 86400),
    h = Math.floor((t % 86400) / 3600),
    m = Math.floor((t % 3600) / 60),
    sign = v < 0 ? "-" : "";
  if (t < 60 && k < 60) return sign + t + "s";
  if (t < 3600) return sign + m + "m";
  if (t < 86400) return sign + h + "h" + (m ? " " + m + "m" : "");
  return sign + d + "d" + (h ? " " + h + "h" : "");
}
const withUnit = (s, u) => s + (u ? (u[0] === "\u00b0" ? "" : " ") + u : "");
const stateOn = (d, s) =>
  d === "lock"
    ? s === "locked"
    : d === "cover"
      ? s === "open" || s === "opening"
      : d === "media_player"
        ? s === "playing"
        : d === "climate"
          ? s !== "off"
          : s === "on" || s === "home";
/* v = the text, on = lit like on the deck, dim = a plain state rather than a reading. */
function tileVal(t) {
  if (t.type === "clock")
    return { v: new Date().toLocaleTimeString([], { hour: "numeric", minute: "2-digit", hour12: !clock24 }) };
  if (t.type === "metric") {
    const pc = pcOf(t),
      now = pc && (vals.pc[pc.id] || []).find((x) => x[0] === t.metric),
      m = mlist(t).find((x) => x.id === t.metric);
    return { v: now ? withUnit(fmtNum(now[1]), m && m.unit) : "" };
  }
  if (t.type === "printer") {
    const s = prnStat[t.printer] || {};
    if (s.link !== "online") return { v: "Offline", dim: true };
    return { v: ["hero", "ring", "summary"].includes(t.show || "hero") && s.progress > 0 ? s.progress + " %" : "" };
  }
  const e = haVal(t.entity),
    d = domainOf(t.entity);
  if (!e || t.type === "action" || t.http) return { v: t.sub || "", dim: true };
  if (e.s === "unavailable" || e.s === "unknown") return { v: "Unavailable", dim: true };
  const on = ["toggle", "slider", "cover"].includes(t.type) && stateOn(d, e.s);
  if (t.type === "media" && e.m) return { v: e.m, dim: e.s !== "playing" };
  if (d === "climate" && e.s !== "off" && e.t != null) return { v: fmtNum(e.t) + "\u00b0", on: on };
  if (isNum(e.s)) {
    const n = parseFloat(e.s);
    return { v: (t.format === "duration" && fmtDur(n, e.u)) || (e.u ? withUnit(fmtNum(n, t.decimals), e.u) : e.s) };
  }
  if (d === "light" && on && e.l != null) return { v: e.l + "%", on: on };
  const s = withUnit(e.s, e.u).replace(/_/g, " ");
  return { v: s.charAt(0).toUpperCase() + s.slice(1), on: on, dim: !on && d !== "sensor" };
}
/* progressFrac() of deck_ui_progress.cpp: 0..1, 0 without a value. */
function ringFrac(t) {
  const g = t.progress,
    id = g.entity === undefined ? t.entity : g.entity,
    e = haVal(id);
  if (!e) return 0;
  const lo = g.min == null ? 0 : g.min,
    hi = g.max == null ? 100 : g.max,
    range = (g.min != null || g.max != null) && lo !== hi,
    v = isNum(e.s) ? parseFloat(e.s) : e.l == null ? NaN : e.l;
  const f = range ? (v - lo) / (hi - lo) : v / 100;
  return f > 0 ? Math.min(1, f) : 0;
}
/* The ring starts at the top middle, as on the deck. */
function drawRings() {
  document.querySelectorAll("#dkGrid .dk-ring").forEach((svg) => {
    const t = pages()[cur].tiles[+svg.parentElement.dataset.g];
    if (!t || !t.progress) return;
    const w = svg.clientWidth,
      h = svg.clientHeight,
      f = ringFrac(t),
      i = 1.5,
      r = Math.max(1, Math.min(6, h / 2 - i)),
      arc = (x, y) => "a" + r + " " + r + " 0 0 1 " + x + " " + y,
      p = svg.firstChild;
    p.setAttribute(
      "d",
      `M${w / 2} ${i}H${w - i - r}${arc(r, r)}V${h - i - r}${arc(-r, r)}H${i + r}${arc(-r, -r)}V${i + r}${arc(r, -r)}Z`,
    );
    p.setAttribute("pathLength", 100);
    p.style.stroke = t.ringColor || t.color || COL[domainOf(t.entity)] || "#7DB5FF";
    p.style.strokeDasharray = f >= 1 ? "none" : f * 100 + " 200";
    p.style.display = f ? "" : "none";
  });
}
/* Fills the values in place: a drag or a field with the focus is not disturbed. */
function showValues() {
  const p = pages()[cur];
  if (!p) return;
  document.querySelectorAll("#dkPage .dk-gt[data-g]").forEach((n) => {
    const t = p.tiles[+n.dataset.g],
      gv = n.querySelector(".dk-gv");
    if (!t || !gv) return;
    const x = tileVal(t);
    gv.lastChild.textContent = x.v;
    gv.classList.toggle("dim", !!x.dim);
    n.classList.toggle("lit", !!x.on);
    n.style.setProperty("--c", t.onColor || t.color || COL[domainOf(t.entity)] || "#7DB5FF");
  });
  document.querySelectorAll("#dkTiles [data-pick]").forEach((n) => {
    const t = p.tiles[+n.dataset.pick];
    if (t) n.lastElementChild.textContent = hidT(t) ? "hidden now" : tileVal(t).v;
  });
  drawRings();
}
