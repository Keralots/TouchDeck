// What the tiles show now, from GET /api/deck/values: states of the entities the deck follows, metric
// texts and the time. A tile that is not saved yet has no value.
const NO_VALS = { link: "", clock: "", ha: {}, pc: {} };
let vals = NO_VALS;
async function loadValues() {
  if (!deck || document.hidden || visiblePage() !== "deck") return;
  const v = await api("/api/deck/values").catch(() => null);
  vals = v && v.ha && v.pc ? v : NO_VALS;
  showValues();
}
const haVal = (id) => (vals.link === "connected" && vals.ha[id]) || null;
const isNum = (s) => s !== "" && isFinite(s);
const gone = (e) => e.s === "unavailable" || e.s === "unknown";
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
const word = (s) => s.charAt(0).toUpperCase() + s.slice(1).replace(/_/g, " ");
const isNumDom = (d) => d === "number" || d === "input_number";
/* sliderFrac(): the entity's level 0..1, -1 without one. */
function levelOf(d, e) {
  if (gone(e)) return -1;
  if (isNumDom(d)) {
    const [lo, hi] = e.r || [0, 100];
    return isNum(e.s) && hi > lo ? Math.min(1, Math.max(0, (e.s - lo) / (hi - lo))) : -1;
  }
  if (d === "light") return e.s !== "on" ? 0 : e.l == null ? 1 : e.l / 100;
  return e.l != null ? e.l / 100 : d === "fan" && e.s === "off" ? 0 : -1;
}
/* prettyState() */
function stateText(d, e, dec) {
  if (d === "light" && e.s === "on" && e.l != null) return e.l + "%";
  if (d === "scene") return "Scene";
  if (d === "script") return e.s === "on" ? "Running" : "Script";
  if (d === "button" || d === "input_button") return "Press";
  if (e.u) return withUnit(isNum(e.s) ? fmtNum(+e.s, dec) : e.s, e.u);
  return word(e.s);
}
/* climateTileText() */
function climateText(e, temps) {
  const deg = (v) => fmtNum(v, Math.abs(v - Math.round(v)) < 0.05 ? 0 : 1),
    goal =
      e.s === "off" ? "" : e.t != null ? deg(e.t) + "\u00b0" : e.tr ? deg(e.tr[0]) + "-" + deg(e.tr[1]) + "\u00b0" : "";
  return (
    word(e.s) +
    (goal && temps !== "current" && temps !== "none" ? " " + goal : "") +
    (e.c != null && temps && temps !== "target" && temps !== "none" ? " \u2022 " + deg(e.c) + "\u00b0" : "")
  );
}
/* What the deck writes on the tile. */
function entityText(t, d, e) {
  const f = levelOf(d, e);
  if (d === "climate") return climateText(e, t.temps);
  if (t.type === "cover" && e.s !== "opening" && e.s !== "closing" && e.l != null)
    return e.l <= 0 ? "Closed" : e.l >= 100 ? "Open" : e.l + "%";
  if (t.type === "slider" && f >= 0 && !isNumDom(d))
    return (d === "light" || d === "fan") && f <= 0 ? "Off" : Math.round(f * 100) + "%";
  if (t.type === "sensor" && isNum(e.s)) {
    const dur = t.format === "duration" && fmtDur(+e.s, e.u);
    if (dur) return dur;
    if (t.style === "chart") return withUnit(fmtNum(+e.s, t.decimals), e.u);
  }
  return stateText(d, e, t.decimals);
}
const metricVal = (t, id) => {
  const pc = pcOf(t),
    now = pc && (vals.pc[pc.id] || []).find((x) => x[0] === id);
  return now ? now[1] : "";
};
/* v = the text, on = lit like on the deck, dim = a plain state rather than a reading. */
function tileVal(t) {
  if (t.type === "clock") return { v: vals.clock || "" };
  if (t.type === "metric")
    return {
      v:
        t.style === "rows"
          ? (t.rows || [])
              .map((id) => metricVal(t, id))
              .filter(Boolean)
              .join(", ")
          : metricVal(t, t.metric),
    };
  if (t.type === "printer") {
    const s = prnStat[t.printer] || {};
    if (s.link !== "online") return { v: "Offline", dim: true };
    return { v: ["hero", "ring", "summary"].includes(t.show || "hero") && s.progress > 0 ? s.progress + " %" : "" };
  }
  if (t.type === "photo")
    return {
      v: photoVals(t)
        .map((id) => [domainOf(id), haVal(id)])
        .filter((x) => x[1] && !gone(x[1]))
        .map(([d, e]) => (d === "climate" ? climateText(e) : stateText(d, e)))
        .join(" \u2022 "),
    };
  const e = haVal(t.entity),
    d = domainOf(t.entity);
  if (t.sub || !e || t.http) return { v: t.sub || "", dim: true };
  if (t.type === "media") {
    /* An Auto tile shows the player only while it plays. */
    const plays = e.s === "playing" || (e.s === "paused" && !t.auto);
    return { v: plays && e.m ? e.m : t.auto ? "" : gone(e) ? "Unavailable" : word(e.s), dim: e.s !== "playing" };
  }
  if (gone(e)) return { v: "Unavailable", dim: true };
  const on = ["toggle", "slider", "cover"].includes(t.type) && stateOn(d, e.s);
  if (t.stateText === "hide" && stateTile(t)) return { v: "", on: on };
  return { v: entityText(t, d, e), on: on, dim: !on && d !== "sensor" && !isNum(e.s) };
}
/* progressFrac() of deck_ui_progress.cpp: 0..1, 0 without a value. */
function ringFrac(t) {
  const g = t.progress,
    id = g.entity === undefined ? t.entity : g.entity,
    d = domainOf(id),
    e = haVal(id);
  if (!e || gone(e)) return 0;
  const lo = g.min == null ? 0 : g.min,
    hi = g.max == null ? 100 : g.max,
    range = (g.min != null || g.max != null) && lo !== hi;
  let v = +e.s;
  if (!isNum(e.s) || (!range && isNumDom(d))) {
    v = levelOf(d, e) * 100;
    if (v < 0) return 0;
  }
  const f = range ? (v - lo) / (hi - lo) : v / 100;
  return f > 0 ? Math.min(1, f) : 0;
}
/* A ring on the sensor's own value takes its warn and critical colours. */
function ringColour(t) {
  const e = haVal(t.entity);
  if (t.type === "sensor" && t.progress.entity === undefined && e && isNum(e.s)) {
    const low = t.warn != null && t.crit != null && t.crit < t.warn,
      past = (x) => x != null && (low ? +e.s <= x : +e.s >= x);
    if (past(t.crit)) return "#E5484D";
    if (past(t.warn)) return "#E5A50A";
  }
  return t.ringColor || t.color || COL[domainOf(t.entity)] || "#7DB5FF";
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
    p.style.stroke = ringColour(t);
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
