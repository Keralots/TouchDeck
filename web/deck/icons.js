// Icon fonts (Material Design Icons, brand icons) and the icon picker.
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
const iconOptional = (t) =>
  t.type === "metric" || chartSensor(t);
const chartSensor = (t) => t.type === "sensor" && t.style === "chart" && !(t.rows || []).length;
/* A metric tile that shows an icon, and one that can show it large. */
const metricIcon = (t) => t.type === "metric" && t.icon !== "none" && !!(iconCp(t.icon) || scTile(t));
const metricLarge = (t) => t.type === "metric" && t.style !== "rows";
/* The round button of a tile's row: shows the icon the deck draws, opens the picker. */
function icBtn(t, i, cp, bg, text, title) {
  const sc = t.icon === "none" ? "" : scTile(t);
  return (
    '<button type="button" class="dk-ic' +
    (sc ? " sc" : cp ? " mdi" : "") +
    '" data-ic="' +
    i +
    '" title="' +
    esc(sc ? scTitle(t.anim) + " (animated)" : title) +
    '"' +
    (sc ? "" : ' style="background:' + bg + '"') +
    ">" +
    (sc || (cp ? String.fromCodePoint(cp) : text)) +
    "</button>"
  );
}
/* Names or icons arrived: draw again, but not under somebody's typing or dragging. */
function lateRender() {
  if (!deck) return;
  const a = document.activeElement,
    band = $("dkBand");
  if (
    (($("dkPage").contains(a) || $("dkWx").contains(a)) && a.matches("input:not([type=checkbox]),select,textarea")) ||
    tilePickerOpen() ||
    document.querySelector(".dk-gt.drag, .dk-gt.lift") ||
    (band && !band.hidden)
  ) {
    setTimeout(lateRender, 400);
    return;
  }
  renderPage();
  renderWeather();
  renderMotion();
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
  $("dkIcState").textContent = s.loaded ? s.count + " icons, " + Math.round(s.size / 1024) + " KB" : "not installed";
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
async function icDownload() {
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
}
$("dkIcNet").onclick = icDownload;
$("dkIcFile").onclick = () => $("dkIcInput").click();
$("dkIcInput").onchange = (e) => {
  const f = e.target.files[0];
  e.target.value = "";
  if (f) icInstall(f);
};
let cbi = null,
  cbiNames = [],
  cbiFace = null,
  brState = null,
  brBusy = false,
  opentypeLoad = null;
const brandEncoder = new TextEncoder();
const validBrandName = (n) => /^[\p{L}\p{N}_.-]+$/u.test(n) && brandEncoder.encode(n).length <= 127;
const brandOrder = (a, b) => {
  const x = brandEncoder.encode(a),
    y = brandEncoder.encode(b);
  for (let i = 0; i < Math.min(x.length, y.length); i++) if (x[i] !== y[i]) return x[i] - y[i];
  return x.length - y.length;
};
const brandVersion = /^[A-Za-z0-9_.+-]{1,63}$/;
const brProgress = (text) => {
  $("dkBrState").textContent = text;
};
const brYield = () => new Promise((resolve) => setTimeout(resolve, 0));

/* One file (var icons = {...}) or, since release 2026.11.2, a loader listing
   chunk files (export default {...}); icons collects across chunks. */
function brandLoader(src) {
  const c = /\bvar\s+CHUNKS\s*=\s*(\[[^\]]*\])/.exec(src),
    m = /\bvar\s+MANIFEST\s*=\s*(\{[^}]*\})/.exec(src);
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
    throw new Error(
      brandLoader(src) ? "This is the loader only: pick its cbi-*.js chunk files too" : "No icons object in this file",
    );
  const quoted = '"(?:[^"\\\\\\r\\n]|\\\\.)*"';
  const number = "-?(?:0|[1-9]\\d*)(?:\\.\\d+)?(?:[eE][+-]?\\d+)?";
  const entry = new RegExp(
    "(" + quoted + ")\\s*:\\s*(\\[\\s*" + (number + "\\s*,\\s*").repeat(4) + quoted + "\\s*\\])",
    "y",
  );
  let at = start.index + start[0].length;
  const space = () => {
    while (/\s/.test(src[at] || "") && at < src.length) at++;
  };
  while (true) {
    space();
    if (src[at] === "}") break;
    entry.lastIndex = at;
    const m = entry.exec(src);
    if (!m) throw new Error("Invalid icon entry near character " + at);
    const name = JSON.parse(m[1]),
      value = JSON.parse(m[2]);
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
  let i = 0,
    cmd = "",
    x = 0,
    y = 0,
    sx = 0,
    sy = 0,
    cx = 0,
    cy = 0,
    qx = 0,
    qy = 0,
    prev = "";
  const out = [],
    number = /[+-]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?/iy;
  const space = () => {
    while (i < d.length && /[\s,]/.test(d[i])) i++;
  };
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
    const rel = cmd === cmd.toLowerCase(),
      C = cmd.toUpperCase();
    if (!prev && C !== "M") throw new Error("Path must start with M");
    const ox = rel ? x : 0,
      oy = rel ? y : 0;
    if (C === "M") {
      x = ox + num();
      y = oy + num();
      sx = x;
      sy = y;
      out.push(["M", x, y]);
      cmd = rel ? "l" : "L";
    } else if (C === "L") {
      x = ox + num();
      y = oy + num();
      out.push(["L", x, y]);
    } else if (C === "H") {
      x = ox + num();
      out.push(["L", x, y]);
    } else if (C === "V") {
      y = oy + num();
      out.push(["L", x, y]);
    } else if (C === "C") {
      const a = [ox + num(), oy + num(), ox + num(), oy + num(), ox + num(), oy + num()];
      out.push(["C", ...a]);
      cx = a[2];
      cy = a[3];
      x = a[4];
      y = a[5];
    } else if (C === "S") {
      const r1x = /[CS]/.test(prev) ? 2 * x - cx : x,
        r1y = /[CS]/.test(prev) ? 2 * y - cy : y;
      const a = [ox + num(), oy + num(), ox + num(), oy + num()];
      out.push(["C", r1x, r1y, ...a]);
      cx = a[0];
      cy = a[1];
      x = a[2];
      y = a[3];
    } else if (C === "Q" || C === "T") {
      let px, py;
      if (C === "Q") {
        px = ox + num();
        py = oy + num();
      } else {
        px = /[QT]/.test(prev) ? 2 * x - qx : x;
        py = /[QT]/.test(prev) ? 2 * y - qy : y;
      }
      const ex = ox + num(),
        ey = oy + num();
      out.push([
        "C",
        x + (2 / 3) * (px - x),
        y + (2 / 3) * (py - y),
        ex + (2 / 3) * (px - ex),
        ey + (2 / 3) * (py - ey),
        ex,
        ey,
      ]);
      qx = px;
      qy = py;
      x = ex;
      y = ey;
    } else if (C === "A") {
      const rx = num(),
        ry = num(),
        rot = num(),
        la = flag(),
        sw = flag(),
        ex = ox + num(),
        ey = oy + num();
      for (const c of brandArc(x, y, rx, ry, rot, la, sw, ex, ey)) out.push(["C", ...c]);
      x = ex;
      y = ey;
    } else if (C === "Z") {
      out.push(["Z"]);
      x = sx;
      y = sy;
      cmd = "";
    } else throw new Error("Unsupported path command: " + cmd);
    if (out.length > 100000) throw new Error("Path is too complex");
    prev = C;
  }
  if (!out.length) throw new Error("Empty icon path");
  return out;
}

function brandArc(x1, y1, rx, ry, phiDeg, fa, fs, x2, y2) {
  if (x1 === x2 && y1 === y2) return [];
  if (rx === 0 || ry === 0) return [[x1, y1, x2, y2, x2, y2]];
  const phi = ((phiDeg % 360) * Math.PI) / 180,
    cp = Math.cos(phi),
    sp = Math.sin(phi);
  const dx = (x1 - x2) / 2,
    dy = (y1 - y2) / 2;
  const x1p = cp * dx + sp * dy,
    y1p = -sp * dx + cp * dy;
  rx = Math.abs(rx);
  ry = Math.abs(ry);
  const lam = (x1p * x1p) / (rx * rx) + (y1p * y1p) / (ry * ry);
  if (lam > 1) {
    rx *= Math.sqrt(lam);
    ry *= Math.sqrt(lam);
  }
  const num = rx * rx * ry * ry - rx * rx * y1p * y1p - ry * ry * x1p * x1p;
  const den = rx * rx * y1p * y1p + ry * ry * x1p * x1p;
  let co = Math.sqrt(Math.max(0, num / den));
  if (fa === fs) co = -co;
  const cxp = (co * rx * y1p) / ry,
    cyp = (-co * ry * x1p) / rx;
  const cx = cp * cxp - sp * cyp + (x1 + x2) / 2,
    cy = sp * cxp + cp * cyp + (y1 + y2) / 2;
  const ang = (ux, uy, vx, vy) => Math.atan2(ux * vy - uy * vx, ux * vx + uy * vy);
  const t1 = ang(1, 0, (x1p - cxp) / rx, (y1p - cyp) / ry);
  let dt = ang((x1p - cxp) / rx, (y1p - cyp) / ry, (-x1p - cxp) / rx, (-y1p - cyp) / ry);
  if (!fs && dt > 0) dt -= 2 * Math.PI;
  else if (fs && dt < 0) dt += 2 * Math.PI;
  const segs = Math.ceil(Math.abs(dt) / (Math.PI / 2)),
    step = dt / segs,
    k = (4 / 3) * Math.tan(step / 4),
    res = [];
  const pt = (t) => [
    cx + rx * Math.cos(t) * cp - ry * Math.sin(t) * sp,
    cy + rx * Math.cos(t) * sp + ry * Math.sin(t) * cp,
  ];
  const dv = (t) => [-rx * Math.sin(t) * cp - ry * Math.cos(t) * sp, -rx * Math.sin(t) * sp + ry * Math.cos(t) * cp];
  for (let s = 0; s < segs; s++) {
    const a = t1 + s * step,
      b = a + step,
      p0 = pt(a),
      p3 = pt(b),
      d0 = dv(a),
      d3 = dv(b);
    res.push([p0[0] + k * d0[0], p0[1] + k * d0[1], p3[0] - k * d3[0], p3[1] - k * d3[1], p3[0], p3[1]]);
  }
  return res;
}

async function loadOpentype() {
  if (window.opentype) return window.opentype;
  if (!opentypeLoad)
    opentypeLoad = new Promise((resolve, reject) => {
      const script = document.createElement("script");
      script.src = "https://cdn.jsdelivr.net/npm/opentype.js@1.3.4/dist/opentype.min.js";
      script.onload = () =>
        window.opentype ? resolve(window.opentype) : reject(new Error("Font converter unavailable"));
      script.onerror = () => {
        script.remove();
        reject(new Error("Could not download the font converter"));
      };
      document.head.appendChild(script);
    }).catch((e) => {
      opentypeLoad = null;
      throw e;
    });
  return opentypeLoad;
}

async function convertBrand(icons, version) {
  const names = [...icons.keys()].sort(brandOrder);
  if (!brandVersion.test(version)) throw new Error("Invalid release version");
  brProgress("Loading the font converter...");
  const ot = await loadOpentype();
  const notdef = () => new ot.Glyph({ name: ".notdef", unicode: 0, advanceWidth: 512, path: new ot.Path() });
  const cffLen = (glyphs) => {
    const d = new DataView(
      new ot.Font({
        familyName: "t",
        styleName: "Regular",
        unitsPerEm: 512,
        ascender: 448,
        descender: -64,
        glyphs,
      }).toArrayBuffer(),
    );
    for (let i = 0, n = d.getUint16(4); i < n; i++)
      if (d.getUint32(12 + 16 * i) === 0x43464620) return d.getUint32(12 + 16 * i + 12);
    return 0;
  };
  const emptyCff = cffLen([notdef()]);
  const glyphs = [notdef()],
    kept = [],
    skipped = [];
  const X = (v) => Math.round((v * 512) / 24),
    Y = (v) => Math.round(448 - (v * 512) / 24);
  for (let i = 0; i < names.length; i++) {
    if (i % 24 === 0) {
      brProgress("Converting " + names.length + " icons... " + i + "/" + names.length);
      await brYield();
    }
    const path = new ot.Path();
    try {
      const cmds = parseBrandPath(icons.get(names[i]));
      for (const c of cmds) {
        if (c.slice(1).some((v) => !Number.isFinite(v) || Math.abs(v) > 1e7))
          throw new Error("Invalid path coordinate");
        if (c[0] === "M") path.moveTo(X(c[1]), Y(c[2]));
        else if (c[0] === "L") path.lineTo(X(c[1]), Y(c[2]));
        else if (c[0] === "C") path.curveTo(X(c[1]), Y(c[2]), X(c[3]), Y(c[4]), X(c[5]), Y(c[6]));
        else path.close();
      }
      // Browsers reject a font with a charstring over 64 KB (Type 2 limit); only huge paths can reach it.
      if (cmds.length > 4000) {
        const g = new ot.Glyph({ name: names[i], unicode: 0x100000, advanceWidth: 512, path });
        if (cffLen([notdef(), g]) - emptyCff > 65535) {
          skipped.push(names[i]);
          continue;
        }
      }
    } catch (e) {
      throw new Error(names[i] + ": " + e.message);
    }
    glyphs.push(new ot.Glyph({ name: names[i], unicode: 0x100000 + kept.length, advanceWidth: 512, path }));
    kept.push(names[i]);
  }
  if (!kept.length) throw new Error("No usable icons in this file");
  brProgress("Building the font...");
  await brYield();
  const font = new ot.Font({
    familyName: "Custom Brand Icons",
    styleName: "Regular",
    unitsPerEm: 512,
    ascender: 448,
    descender: -64,
    glyphs,
  });
  const data = font.toArrayBuffer(),
    index = "#" + version + "\n" + kept.join("\n") + "\n";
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
  brProgress(
    !s.sd
      ? "needs a microSD card"
      : s.loaded
        ? s.count + " icons, " + s.version + ", " + (s.size / 1024 / 1024).toFixed(2) + " MB"
        : "not installed",
  );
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
  const lines = text.split("\n"),
    header = lines.shift();
  if (lines[lines.length - 1] === "") lines.pop();
  if (
    !header.startsWith("#") ||
    !brandVersion.test(header.slice(1)) ||
    !lines.length ||
    lines.length > 20000 ||
    lines.some((n, i) => !validBrandName(n) || (i && brandOrder(lines[i - 1], n) >= 0))
  )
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
  } finally {
    brBusy = false;
    brButtons();
  }
}
async function brInstall(files) {
  if (brBusy || !brState || !brState.sd) return;
  brBusy = true;
  brButtons();
  $("dkBrDot").className = "dk-dot busy";
  try {
    let icons = new Map(),
      version = "file";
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
        throw new Error(
          "Got " +
            icons.size +
            " icons, the loader lists " +
            ld.count +
            ": pick all " +
            ld.chunks.length +
            " cbi-*.js files",
        );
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
      if (skipped.length)
        brProgress($("dkBrState").textContent + " (skipped, too complex: " + skipped.join(", ") + ")");
    } catch (e) {
      brProgress("Installed, but the portal could not read the font: " + e.message);
    }
  } catch (e) {
    $("dkBrDot").className = "dk-dot err";
    brProgress(
      "Not installed: " +
        e.message +
        (files ? "" : '. Download the .js files from the release\'s dist folder and use "Upload .js files".'),
    );
  } finally {
    brBusy = false;
    brButtons();
  }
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
  } catch (e) {
    brProgress("Could not remove brand icons: " + e.message);
  } finally {
    brBusy = false;
    brButtons();
  }
};

function renderIcons() {
  $("dkIcTabs")
    .querySelectorAll("[data-ict]")
    .forEach((b) => b.classList.toggle("on", b.dataset.ict === icKey));
  if (icKey === "anim") return renderTween();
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
      .join("") ||
    '<p class="dk-empty">' + (all.length ? "Nothing matches." : "Install the icon font first (Icons card).") + "</p>";
  $("dkIcGrid")
    .querySelectorAll("[data-n]")
    .forEach((b) => (b.onclick = () => setIcon(b.dataset.n.startsWith("phu:") ? b.dataset.n : "mdi:" + b.dataset.n)));
}
function setIcon(v) {
  const t = pages()[cur].tiles[icFor];
  // An animated icon hides the tile's own, so the last pick of either kind wins.
  const key = icKey === "anim" && (!v || v === "none") ? "icon" : icKey;
  // A first animated icon on a number starts large: before the name it is too small to see much.
  if (key === "anim" && t.type === "metric" && (t.style || "number") === "number" && !t.anim && !t.icon) t.iconStyle = "large";
  if (key === "icon") {
    delete t.anim;
    delete t.motion;
    delete t.iconState;
  }
  if (v) t[key] = v;
  else delete t[key];
  if (key !== "onIcon" && v && v !== "none" && t.iconStyle === "text") delete t.iconStyle;
  if (key === "anim" && t.icon === "none") delete t.icon;
  setDirty(true);
  $("dkIcPick").classList.remove("show");
  renderPage();
}
function openIcons(i, key) {
  const t = pages()[cur].tiles[i],
    opt = iconOptional(t),
    font = mdi || cbi,
    two = !key && !chartSensor(t) && !!scPack;
  if (!font && !two) {
    alert("Install the icon font first (Icons card above).");
    return;
  }
  icFor = i;
  icKey = key || (two && (t.anim || !font) ? "anim" : "icon");
  $("dkIcTabs").hidden = !two;
  $("dkIcAuto").textContent = key ? "Same" : opt ? "No icon" : "Automatic";
  $("dkIcNone").hidden = !!key || opt;
  $("dkIcQ").value = "";
  $("dkIcPick").classList.add("show");
  renderIcons();
  $("dkIcQ").focus();
}
$("dkIcQ").oninput = renderIcons;
$("dkIcTabs")
  .querySelectorAll("[data-ict]")
  .forEach(
    (b) =>
      (b.onclick = () => {
        icKey = b.dataset.ict;
        renderIcons();
      }),
  );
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
