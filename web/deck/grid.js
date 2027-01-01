// The grid preview: positions and sizes per orientation, layout, frames, taps and drags.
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
const hv = (v, d, a, b) => (typeof v === "number" && isFinite(v) ? Math.min(b, Math.max(a, Math.round(v * 2))) : d);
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
  at.every((o, j) => j === k || !o || o.x >= q.x + q.w || o.x + o.w <= q.x || o.y >= q.y + q.h || o.y + o.h <= q.y);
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
const rgba = (h, a) => "rgba(" + [1, 3, 5].map((n) => parseInt(h.substr(n, 2), 16)).join(",") + "," + a + ")";
/* A button or sensor's icon in the grid: in a circle or plain, in its icon colour. */
function gchip(t, col, cp) {
  if (t.icon === "none") return "";
  const plain = t.iconStyle === "plain" || t.iconStyle === "large" || t.type === "metric",
    ic = t.iconColor || col,
    sc = scTile(t);
  return (
    '<span class="dk-chip' +
    (plain ? " pl" : "") +
    '" style="color:' +
    ic +
    (plain ? "" : ";background:" + rgba(ic, 0.18)) +
    '">' +
    (sc ||
      "<i" +
        (cp ? "" : ' class="tx"') +
        ">" +
        (cp ? String.fromCodePoint(cp) : esc((domainOf(t.entity) || "?").slice(0, 2).toUpperCase())) +
        "</i>") +
    "</span>"
  );
}
/* The kinds without an entity: letters in place of an icon, colour, name. */
function tileKind(t) {
  if (t.type === "metric") {
    const m = mlist(t).find((x) => x.id === t.metric);
    return ["PC", PAL[((t.metric || 1) - 1) % 8], m ? m.name : "Metric #" + t.metric];
  }
  if (t.type === "media") return ["PC", "", "Now playing"];
  if (t.type === "clock") return ["12", "#E6E8EC", "Clock"];
  if (t.type === "printer") return ["3D", "#F5B83D", prnTileName(t)];
  if (t.type === "viz") return ["?", "", t.style === "scope" ? "Oscilloscope" : "Visualizer"];
  if (t.type === "weather") return ["?", "#4FA3FF", "Weather"];
  if (t.type === "photo") return ["", "", t.label || (t.source ? "Slideshow" : "Photo")];
  return null;
}
function tileName(t) {
  const k = tileKind(t),
    en = entMap[t.entity];
  if (k) return t.type === "metric" ? t.label || k[2] : k[2];
  if (t.type === "agent") return t.label || "AI Agent";
  return t.label || (en && en.name) || t.entity || "Tile";
}
function tileMark(t) {
  const k = tileKind(t),
    d = domainOf(t.entity),
    col = t.color || (k && k[1]) || COL[d] || "#7DB5FF",
    cp = t.type === "metric" ? iconCp(t.icon) : k ? 0 : tileCp(t);
  if (iconTile(t) || metricIcon(t)) return gchip(t, col, cp);
  return (
    '<i style="color:' +
    col +
    '"' +
    (cp ? "" : ' class="tx"') +
    ">" +
    (cp ? String.fromCodePoint(cp) : k ? k[0] : esc((d || "?").slice(0, 2).toUpperCase())) +
    "</i>"
  );
}
function gtile(t, k, a) {
  return (
    '<div class="dk-gt' +
    (k === sel ? " sel" : "") +
    (msel.has(t) ? " msel" : "") +
    (t.type === "clock" ? " clock" : "") +
    (t.type === "photo" ? " photo" : "") +
    '" data-g="' +
    k +
    '" style="' +
    (a ? "grid-area:" + garea(a) + ";" : "") +
    photoBg(t) +
    '"' +
    ">" +
    (t.type === "clock" || t.type === "photo" ? "" : tileMark(t)) +
    '<span class="dk-gv"><b>' +
    esc(tileName(t)) +
    "</b><span></span></span>" +
    (t.progress && a ? '<svg class="dk-ring" aria-hidden="true"><path/></svg>' : "") +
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
  for (let grew = true; grew;) {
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
    bg = f.dividerColor
      ? rgba(f.dividerColor, (f.dividerOpacity != null ? f.dividerOpacity : 100) / 100)
      : "var(--mute)",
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
        area = side
          ? s1 + 1 + "/" + (c.x + 1) + "/" + (s2 + 1) + "/" + (c.x + 2)
          : c.y + 1 + "/" + (s1 + 1) + "/" + (c.y + 2) + "/" + (s2 + 1),
        st = side
          ? "justify-self:start;width:" +
            w +
            "px;margin-left:" +
            mg +
            ";" +
            (full ? "margin-top:" + e1 + ";margin-bottom:" + e2 : "align-self:center;height:60%")
          : "align-self:start;height:" +
            w +
            "px;margin-top:" +
            mg +
            ";" +
            (full ? "margin-left:" + e1 + ";margin-right:" + e2 : "justify-self:center;width:60%");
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
  if (
    selectMode ||
    long ||
    ev.ctrlKey ||
    ev.metaKey ||
    ev.shiftKey ||
    (msel.size && ev.pointerType !== "mouse" && !isSel(frameMates(p, t)))
  ) {
    if (!msel.size && sel >= 0 && sel !== k && p.tiles[sel]) msel.add(p.tiles[sel]);
    if (msel.has(t)) msel.delete(t);
    else msel.add(t);
    deselect();
    renderPage();
    return;
  }
  /* A framed tile selects its frame first, a second tap the tile alone. */
  const fm = frameMates(p, t),
    grab = fm.length > 1 && !isSel(fm);
  msel.clear();
  if (grab) {
    fm.forEach((x) => msel.add(x));
    deselect();
    renderPage();
    return;
  }
  sel = k;
  renderPage();
}
/* Touch and pen: a swipe scrolls the page, holding a tile lifts it off the grid to be
 dragged; let go in place after LONG_MS it joins the selection, sooner it is a tap. */
const HOLD_MS = 300,
  LONG_MS = 450;
let lifted = false;
["pointerdown", "pointerup", "pointercancel"].forEach((x) =>
  document.addEventListener(x, (e) => e.isPrimary && (lifted = false), true),
);
function holdTile(e, p, at, k) {
  const n = e.currentTarget,
    t0 = performance.now(),
    end = () => {
      clearTimeout(tm);
      n.onpointermove = n.onpointerup = n.onpointercancel = null;
    };
  let x = e.clientX,
    y = e.clientY;
  const tm = setTimeout(() => {
    end();
    if (!n.isConnected) return; // drawn again meanwhile
    lifted = true;
    if (navigator.vibrate) navigator.vibrate(15);
    dragTile({ currentTarget: n, pointerId: e.pointerId, clientX: x, clientY: y, held: t0 }, p, at, k, false);
  }, HOLD_MS);
  n.onpointermove = (ev) => {
    if (ev.pointerId !== e.pointerId) return;
    x = ev.clientX;
    y = ev.clientY;
    if (Math.abs(x - e.clientX) + Math.abs(y - e.clientY) > 10) end();
  };
  n.onpointerup = (ev) => {
    if (ev.pointerId !== e.pointerId) return;
    end();
    if (pickFrame(p, at, k, ev)) renderPage();
    else tapTile(p, k, ev, false);
  };
  n.onpointercancel = (ev) => ev.pointerId === e.pointerId && end();
}
/* The end of a press that moved nothing; was = the selection before it, when it took a frame along. */
function pressEnd(e, ev, p, k, was) {
  const long = !!e.held && performance.now() - e.held >= LONG_MS;
  if (ev.type !== "pointerup" || (was && !long)) return renderPage();
  if (was) {
    msel.clear();
    was.forEach((t) => msel.add(t));
  }
  tapTile(p, k, ev, long);
}
/* A press on a framed tile that is not picked yet takes its whole frame along. */
function pickFrame(p, at, k, e) {
  const fm = frameMates(p, p.tiles[k]);
  if (!at[k] || sel === k || msel.has(p.tiles[k]) || e.ctrlKey || e.metaKey || e.shiftKey || fm.length < 2)
    return false;
  msel.clear();
  fm.forEach((x) => msel.add(x));
  deselect();
  return true;
}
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
function gdragGroup(e, p, at, k, was) {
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
  if (e.held) nodes.forEach((x) => x.classList.add("lift"));
  n.setPointerCapture(e.pointerId);
  n.onpointermove = (ev) => {
    if (ev.pointerId !== e.pointerId) return;
    const mx = ev.clientX - e.clientX,
      my = ev.clientY - e.clientY;
    if (!moved && Math.abs(mx) + Math.abs(my) < 6) return;
    moved = true;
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
    if (ev.pointerId !== e.pointerId) return;
    n.onpointermove = n.onpointerup = n.onpointercancel = null;
    if (!moved) return pressEnd(e, ev, p, k, was);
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
      if (!add && (msel.size || sel >= 0)) {
        msel.clear();
        deselect();
        renderPage();
      }
      return;
    }
    if (!add) msel.clear();
    at.forEach((a, i) => {
      if (a && ovl(a, box)) msel.add(p.tiles[i]);
    });
    deselect();
    renderPage();
  };
}
function gdrag(e, p, at, k, size) {
  if (e.button > 0 || !e.isPrimary) return;
  e.preventDefault();
  e.stopPropagation();
  if (selectMode) {
    const n = e.currentTarget,
      done = () => (n.onpointerup = n.onpointercancel = null);
    n.setPointerCapture(e.pointerId);
    n.onpointerup = (ev) => {
      done();
      if (Math.abs(ev.clientX - e.clientX) + Math.abs(ev.clientY - e.clientY) < 6) tapTile(p, k, ev, false);
    };
    n.onpointercancel = done;
    return;
  }
  if (e.pointerType !== "mouse" && !size) return holdTile(e, p, at, k);
  dragTile(e, p, at, k, size);
}
function dragTile(e, p, at, k, size) {
  const was = [...msel],
    fresh = !size && pickFrame(p, at, k, e);
  if (!size && at[k] && msel.size > 1 && msel.has(p.tiles[k])) return gdragGroup(e, p, at, k, fresh && was);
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
  if (e.held) tile.classList.add("lift");
  n.setPointerCapture(e.pointerId);
  n.onpointermove = (ev) => {
    if (ev.pointerId !== e.pointerId) return;
    const dx = ev.clientX - e.clientX,
      dy = ev.clientY - e.clientY;
    if (!moved && Math.abs(dx) + Math.abs(dy) < 6) return;
    moved = true;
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
    if (ev.pointerId !== e.pointerId) return;
    n.onpointermove = n.onpointerup = n.onpointercancel = null;
    if (!moved) return pressEnd(e, ev, p, k, null);
    if (ev.type === "pointerup" && tgt && tgt.ok) {
      pinAll(p, at);
      if (tgt.j >= 0) setPos(p.tiles[tgt.j], cell(tgt.to.x, tgt.to.y, tgt.to.w, tgt.to.h));
      setPos(p.tiles[k], cell(tgt.x, tgt.y, tgt.w, tgt.h));
      sel = k;
      setDirty(true);
    }
    renderPage();
  };
}
