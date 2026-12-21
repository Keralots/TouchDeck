// Animated icons (Statecons): the pack's status and upload, its pictures and the picker.
// Pack layout: "SCPK", u32 header length, header JSON, A8 masks (tools/pack.js in Statecons).
let scPack = null;
const scPics = new Map(); // "id|state|off|on" -> data URL
function scParse(buf) {
  const d = new DataView(buf);
  if (d.getUint32(0) !== 0x5343504b) throw new Error("not a Statecons pack");
  const n = d.getUint32(4, true),
    head = JSON.parse(new TextDecoder().decode(new Uint8Array(buf, 8, n)));
  return { icons: head.icons, levels: head.levels, masks: new Uint8Array(buf, 8 + n) };
}
async function loadScons(v) {
  const r = await fetch("/statecons.pack?v=" + v);
  if (!r.ok) throw new Error("HTTP " + r.status);
  scPack = scParse(await r.arrayBuffer());
  scPics.clear();
  lateRender();
}
const scRgb = (hex) => [1, 3, 5].map((k) => parseInt(hex.slice(k, k + 2), 16));
const scMatrix = (p, q) =>
  new DOMMatrix()
    .translate(q.x + p.pivot[0], q.y + p.pivot[1])
    .rotate(q.r)
    .skewX(q.h)
    .skewY(q.k)
    .scale(q.sx, q.sy)
    .translate(-p.pivot[0], -p.pivot[1]);
/* An icon at rest in state 0 or 1, drawn as the device does: ink and surface parts cut holes. */
function scPic(id, state, off, on) {
  const ic = scPack && scPack.icons[id];
  if (!ic) return "";
  const key = [id, state, off, on].join("|");
  if (scPics.has(key)) return scPics.get(key);
  const PX = 64,
    lv = scPack.levels.length - 1,
    k = scPack.levels[lv] / 24,
    cv = document.createElement("canvas"),
    done = {};
  cv.width = cv.height = PX;
  const c = cv.getContext("2d"),
    unit = new DOMMatrix().scale(PX / 24);
  for (const { name, masks } of ic.parts) {
    const p = { pivot: [12, 12], fill: {}, ...ic.motion.parts[name] },
      q = {
        ...{ x: 0, y: 0, sx: 1, sy: 1, r: 0, h: 0, k: 0, a: 1, c: 0 },
        ...((p.pose || {})[ic.motion.states[state]] || {}),
      };
    const own = scMatrix(p, q),
      m = p.parent ? done[p.parent].multiply(own) : own,
      [o, x, y, w, h] = masks[lv];
    done[name] = own;
    if (!w || !h || q.a <= 0) continue;
    const from = p.fill.from || "off",
      to = p.fill.to || "accent",
      tone = q.c >= 0.5 ? to : from,
      cut = tone === "ink" || tone === "surface",
      rgb = scRgb({ off, accent: on, white: "#ffffff" }[tone] || (cut ? "#000000" : tone));
    const g = document.createElement("canvas");
    g.width = w;
    g.height = h;
    const px = new ImageData(w, h);
    for (let i = 0; i < w * h; i++) px.data.set([...rgb, scPack.masks[o + i]], i * 4);
    g.getContext("2d").putImageData(px, 0, 0);
    c.save();
    c.setTransform(p.wipe ? unit.multiply(m) : unit);
    const box = p.wipe || p.clip;
    if (box) {
      c.beginPath();
      c.rect(...box);
      c.clip();
    }
    c.setTransform(p.wipe ? unit : unit.multiply(m));
    c.globalAlpha = Math.min(1, q.a);
    if (cut) c.globalCompositeOperation = "destination-out";
    c.drawImage(g, x / k, y / k, w / k, h / k);
    c.restore();
  }
  const url = cv.toDataURL();
  scPics.set(key, url);
  return url;
}
const SC_OFF = "#97A4B8";
const scTitle = (id) => (scPack && scPack.icons[id] ? scPack.icons[id].motion.title : id);
const scImg = (id, state, on, off) => {
  const u = scPic(id, state, off || SC_OFF, on);
  return u ? '<img class="dk-sc" alt="" src="' + u + '">' : "";
};
/* A tile's animated icon in its on colours, "" without one (or without the pack). */
const scTile = (t) => (t.anim ? scImg(t.anim, 1, t.onIconColor || t.color || autoCol(t), t.iconColor) : "");
/* Charts draw their icon beside the name: no room for an animated one. */
const scField = (t, i) =>
  iconOptional(t)
    ? ""
    : '<div class="field">' +
      lbl(
        "Animated icon",
        "Takes the place of the tile's icon and plays each change of state, such as a lock opening. On a button without an entity it plays once per tap. Off parts use Off icon colour, the rest On icon colour. Upload the icons in the Icons card.",
      ) +
      '<div class="dk-row"><button type="button" class="btn dk-oib" data-an="' +
      i +
      '">' +
      (t.anim ? scTile(t) + esc(scTitle(t.anim)) : "None") +
      "</button>" +
      (t.anim ? '<button type="button" class="btn" data-ana="' + i + '">None</button>' : "") +
      "</div></div>";
function renderScons() {
  const t = pages()[cur].tiles[icFor],
    q = $("dkIcQ").value.trim().toLowerCase(),
    ids = Object.keys(scPack.icons).filter((id) => (id + " " + scTitle(id)).toLowerCase().includes(q)),
    on = t.onIconColor || t.color || autoCol(t);
  $("dkIcInfo").textContent =
    (t.anim ? "Chosen: " + scTitle(t.anim) : "No animated icon") +
    " - " +
    ids.length +
    " match" +
    (ids.length === 1 ? "" : "es");
  $("dkIcGrid").innerHTML =
    ids
      .map(
        (id) =>
          '<button type="button" class="dk-ibtn' +
          (id === t.anim ? " on" : "") +
          '" data-n="' +
          esc(id) +
          '" title="' +
          esc(scPack.icons[id].motion.states.join(" / ")) +
          '"><span>' +
          scImg(id, 0, on, t.iconColor) +
          scImg(id, 1, on, t.iconColor) +
          "</span><small>" +
          esc(scTitle(id)) +
          "</small></button>",
      )
      .join("") || '<p class="dk-empty">Nothing matches.</p>';
  $("dkIcGrid")
    .querySelectorAll("[data-n]")
    .forEach((b) => (b.onclick = () => setIcon(b.dataset.n)));
}
function scStatus(s) {
  $("dkScDot").className = "dk-dot " + (s.loaded ? "ok" : "");
  $("dkScState").textContent = s.loaded ? s.count + " icons, " + Math.round(s.size / 1024) + " KB" : "not installed";
}
async function scRefresh() {
  try {
    const s = await api("/api/deck/statecons");
    scStatus(s);
    if (s.loaded) await loadScons(s.version);
  } catch (e) {
    $("dkScState").textContent = "status unavailable: " + e.message;
  }
}
$("dkScFile").onclick = () => $("dkScInput").click();
$("dkScInput").onchange = async (e) => {
  const f = e.target.files[0];
  e.target.value = "";
  if (!f) return;
  $("dkScDot").className = "dk-dot busy";
  $("dkScState").textContent = "Sending to the device and installing...";
  $("dkScFile").disabled = true;
  try {
    const fd = new FormData();
    fd.append("pack", f, "statecons.pack");
    const s = await api("/api/deck/statecons", { method: "POST", body: fd });
    await loadScons(s.version);
    scStatus(s);
  } catch (err) {
    $("dkScDot").className = "dk-dot err";
    $("dkScState").textContent = "Not installed: " + err.message;
  } finally {
    $("dkScFile").disabled = false;
  }
};
