// Animated icons (Tweenicons): the pack's status and upload, its pictures and the picker.
// Pack layout: "TWPK", u32 header length, header JSON, a deflated block per icon (Tweenicons SPEC.md).
let scPack = null;
const scPics = new Map(); // "id|state|off|on" -> data URL
async function scUnpack(bytes) {
  const s = new Blob([bytes]).stream().pipeThrough(new DecompressionStream("deflate-raw")),
    b = await new Response(s).arrayBuffer(),
    n = new DataView(b).getUint32(0, true);
  return { ...JSON.parse(new TextDecoder().decode(new Uint8Array(b, 4, n))), masks: new Uint8Array(b, 4 + n) };
}
async function scParse(buf) {
  if (!window.DecompressionStream) throw new Error("this browser is too old for animated icons");
  const d = new DataView(buf);
  if (d.getUint32(0) !== 0x5457504b) throw new Error("not a Tweenicons pack");
  const n = d.getUint32(4, true),
    head = JSON.parse(new TextDecoder().decode(new Uint8Array(buf, 8, n))),
    icons = Object.create(null);
  await Promise.all(
    Object.keys(head.icons).map(async (id) => {
      const e = head.icons[id];
      icons[id] = null; // keeps the pack's order
      icons[id] = await scUnpack(new Uint8Array(buf, 8 + n + e.at, e.size));
    }),
  );
  return { icons, levels: head.levels };
}
/* The pictures are of the pack on the device or of none. */
async function loadTween(v) {
  scPack = null;
  scPics.clear();
  const r = await fetch("/tweenicons.pack?v=" + v, { signal: AbortSignal.timeout(120000) });
  if (!r.ok) throw new Error("HTTP " + r.status);
  scPack = await scParse(await r.arrayBuffer());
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
    fits = scPack.levels.findIndex((l) => l >= PX),
    lv = fits < 0 ? scPack.levels.length - 1 : fits,
    k = scPack.levels[lv] / 24,
    cv = document.createElement("canvas"),
    done = {};
  cv.width = cv.height = PX;
  const c = cv.getContext("2d"),
    unit = new DOMMatrix().scale(PX / 24);
  for (const { name, masks } of ic.parts) {
    const p = { pivot: [12, 12], ...(ic.motion.parts || {})[name] },
      fill = p.fill || {},
      q = {
        ...{ x: 0, y: 0, sx: 1, sy: 1, r: 0, h: 0, k: 0, a: 1, c: 0 },
        ...((p.pose || {})[ic.motion.states[state]] || {}),
      };
    const own = scMatrix(p, q),
      m = p.parent ? done[p.parent].multiply(own) : own,
      [o, x, y, w, h] = masks[lv];
    done[name] = own;
    if (!w || !h || q.a <= 0) continue;
    const from = fill.from || "off",
      to = fill.to || "accent",
      tone = q.c >= 0.5 ? to : from,
      cut = tone === "ink" || tone === "surface",
      rgb = scRgb({ off, accent: on, white: "#ffffff" }[tone] || (cut ? "#000000" : tone));
    const g = document.createElement("canvas");
    g.width = w;
    g.height = h;
    const px = new ImageData(w, h);
    for (let i = 0; i < w * h; i++) px.data.set([...rgb, ic.masks[o + i]], i * 4);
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
const scOn = (t) => t.onIconColor || t.color || (t.type === "agent" ? "#B388FF" : autoCol(t));
/* Chart sensors draw their icon beside the name and have no animated one. */
const scTile = (t) => (t.anim && !chartSensor(t) ? scImg(t.anim, 1, scOn(t), t.iconColor) : "");
/* How much animated icons move: the deck's setting, a tile may have its own. */
const SC_MOTION = [
  ["continuous", "Continuous"],
  ["once", "Once"],
  ["off", "Off"],
];
const SC_MOTION_HINT =
  "Continuous: plays the change, and icons such as a fan keep moving while the thing works. Once: plays the change, then stands still. Off: changes without movement.";
let scBoardMotion = "continuous"; // of a deck that sets none
const scDeckMotion = () => (SC_MOTION.some((m) => m[0] === deck.motion) ? deck.motion : scBoardMotion);
const scMotionOpts = (v) => SC_MOTION.map((m) => opt(m[0], m[1], m[0] === v)).join("");
function motionField(t, i) {
  if (t.icon === "none" || !scTile(t)) return "";
  const own = SC_MOTION.some((m) => m[0] === t.motion) ? t.motion : "",
    st = t.iconState,
    lim = st && typeof st === "object" ? ["above", "below"].find((k) => k in st) || "" : "",
    ent = !!st && typeof st === "object" && !lim,
    metric = t.type === "metric";
  return (
    '<div class="field">' +
    lbl("Motion", SC_MOTION_HINT + " Default follows the setting on the Icons card.") +
    '<select data-scm="' +
    i +
    '">' +
    opt("", "Default (" + SC_MOTION.find((m) => m[0] === scDeckMotion())[1] + ")", !own) +
    scMotionOpts(own) +
    '</select></div><div class="field">' +
    lbl(
      "Icon state",
      (metric
        ? "Auto: the icon plays larger changes of the value, stays active while the value warns, and for a fan or pump speed in RPM while it turns. Above and Below: active past a value of your own; icons such as a fan or a disk keep moving then."
        : "Auto: the icon follows the tile's own entity.") +
        " Always on: it shows its active state, and moves, all the time; for a tile whose value says nothing about it, such as the time a dishwasher ends. By another entity: active while that entity is in the state you give. While the entity is unavailable the icon rests.",
    ) +
    '<select data-scs="' +
    i +
    '">' +
    opt("", "Auto", !ent && st !== "on") +
    opt("on", "Always on", st === "on") +
    (metric ? opt("above", "Above a value", lim === "above") + opt("below", "Below a value", lim === "below") : "") +
    opt("ent", "By another entity", ent) +
    "</select></div>" +
    (lim
      ? '<div class="field">' +
        lbl(
          lim === "above" ? "Active from" : "Active down from",
          "In the unit the PC sends, as in the metric list" + (metricUnit(t) ? ": " + metricUnit(t) : "") + ".",
        ) +
        '<input type="number" step="any" data-scl="' +
        i +
        '" value="' +
        esc(st[lim]) +
        '"></div>'
      : "") +
    (ent ? entWhenHtml(st, "s" + i, i) : "")
  );
}
function renderMotion() {
  $("dkScMotion").innerHTML =
    deck && scPack
      ? '<div class="field" style="margin-top:12px;max-width:260px">' +
        lbl("Motion", SC_MOTION_HINT + " A tile can have its own setting (Appearance). Each moving icon costs some speed.") +
        '<select id="dkScMo">' +
        scMotionOpts(scDeckMotion()) +
        "</select></div>"
      : "";
  if ($("dkScMo"))
    $("dkScMo").onchange = (e) => {
      deck.motion = e.target.value;
      setDirty(true);
      renderPage();
    };
}
/* "largeIcon" and "nameSize": for every tile with the Large icon style. */
const LG_ICON = 48;
/* As the firmware reads it: an imported deck can hold anything. */
const lgIcon = () =>
  Number.isInteger(deck.largeIcon) ? Math.min(56, Math.max(32, deck.largeIcon)) & ~1 : LG_ICON;
function renderIconSize() {
  if (!deck) return;
  const v = lgIcon();
  $("dkLgSize").innerHTML =
    lbl(
      "Large icon size",
      "Of every tile with the icon style Large, animated or not, on the whole deck. Default 48 px. A tile too low for a bigger icon shows it as large as it fits; a tile without a name keeps filling itself with its icon.",
    ) +
    '<div class="range-row"><input type="range" id="dkLgPx" min="32" max="56" step="2" aria-label="Large icon size" value="' +
    v +
    '"><span class="range-val">' +
    v +
    ' px</span></div><div class="field" style="margin-top:12px;max-width:260px">' +
    lbl(
      "Name size",
      "Of the names on the same tiles. Auto: each name in the largest font it fits, so they can differ. Small: all in 14 px. Medium: 17 px. Large: 20 px where it fits, also on two lines in place of the state. A name too long for its tile still gets smaller.",
    ) +
    '<select id="dkLgName">' +
    [["", "Auto"], ["small", "Small"], ["medium", "Medium"], ["large", "Large"]]
      .map((o) => opt(o[0], o[1], o[0] === (deck.nameSize || "")))
      .join("") +
    "</select></div>";
  $("dkLgName").onchange = (e) => {
    if (e.target.value) deck.nameSize = e.target.value;
    else delete deck.nameSize;
    setDirty(true);
  };
  $("dkLgPx").oninput = (e) => {
    const px = +e.target.value;
    if (px === LG_ICON) delete deck.largeIcon;
    else deck.largeIcon = px;
    e.target.nextElementSibling.textContent = px + " px";
    setDirty(true);
  };
  $("dkLgPx").onchange = () => (undoField = null); // each drag is an undo step
}
let scSeen = null;
/* "x-falling" is played by the tile of "x" itself when its reading drops. */
const scVariant = (id) => id.endsWith("-falling") && !!scPack.icons[id.slice(0, -8)];
function renderTween() {
  const t = pages()[cur].tiles[icFor],
    q = $("dkIcQ").value.trim().toLowerCase(),
    ids = Object.keys(scPack.icons).filter((id) => !scVariant(id) && (id + " " + scTitle(id)).toLowerCase().includes(q)),
    on = scOn(t);
  $("dkIcInfo").textContent =
    (t.anim ? "Chosen: " + scTitle(t.anim) : "Not animated") +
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
          '"><span></span><small>' +
          esc(scTitle(id)) +
          "</small></button>",
      )
      .join("") || '<p class="dk-empty">Nothing matches.</p>';
  /* Hundreds of icons: each is drawn when it scrolls into view. */
  if (scSeen) scSeen.disconnect();
  scSeen = new IntersectionObserver((es) =>
    es.forEach((e) => {
      if (!e.isIntersecting) return;
      scSeen.unobserve(e.target);
      const id = e.target.dataset.n;
      e.target.firstChild.innerHTML = scImg(id, 0, on, t.iconColor) + scImg(id, 1, on, t.iconColor);
    }),
  );
  $("dkIcGrid")
    .querySelectorAll("[data-n]")
    .forEach((b) => {
      b.onclick = () => setIcon(b.dataset.n);
      scSeen.observe(b);
    });
}
function scStatus(s) {
  scBoardMotion = s.motion || scBoardMotion;
  $("dkScDot").className = "dk-dot " + (s.loaded ? "ok" : "");
  $("dkScState").textContent = s.loaded ? s.count + " icons, " + Math.round(s.size / 1024) + " KB" : "not installed";
}
let scLoading = Promise.resolve(); // status and pictures, never rejects
let scBusy = false;
function scRefresh() {
  if (!scBusy) scLoading = scReload();
}
async function scReload() {
  try {
    const s = await api("/api/deck/tweenicons");
    scStatus(s);
    if (s.loaded) await loadTween(s.version);
  } catch (e) {
    $("dkScState").textContent = "status unavailable: " + e.message;
  }
}
const SC_REPO = "Keralots/Tweenicons";
async function scDownload() {
  $("dkScState").textContent = "Finding the latest GitHub release...";
  const release = await fetch("https://api.github.com/repos/" + SC_REPO + "/releases/latest", {
    signal: AbortSignal.timeout(30000),
  });
  if (!release.ok) throw new Error(release.status === 404 ? "no release on GitHub yet" : "GitHub HTTP " + release.status);
  const tag = (await release.json()).tag_name;
  if (typeof tag !== "string" || !brandVersion.test(tag)) throw new Error("Invalid GitHub release tag");
  $("dkScState").textContent = "Downloading Tweenicons " + tag + "...";
  /* Not the release's own file: GitHub lets no other page read those. */
  const r = await fetch("https://cdn.jsdelivr.net/gh/" + SC_REPO + "@" + encodeURIComponent(tag) + "/pack/tweenicons.pack", {
    signal: AbortSignal.timeout(120000),
  });
  if (!r.ok) throw new Error("Download HTTP " + r.status);
  return r.blob();
}
/* file: a picked .pack, null = the latest release. */
async function scInstall(file) {
  const buttons = [$("dkScNet"), $("dkScFile")];
  $("dkScDot").className = "dk-dot busy";
  buttons.forEach((b) => (b.disabled = true));
  scBusy = true;
  try {
    const pack = file || (await scDownload());
    /* The deck answers one request at a time: not while it still sends the old pack. */
    $("dkScState").textContent = "Waiting for the device...";
    await scLoading;
    $("dkScState").textContent = "Sending to the device and installing...";
    const fd = new FormData();
    fd.append("pack", pack, "tweenicons.pack");
    const s = await api("/api/deck/tweenicons", { method: "POST", body: fd });
    scStatus(s);
    await loadTween(s.version).catch((err) => {
      $("dkScState").textContent += ", but the portal could not read them: " + err.message;
    });
  } catch (err) {
    /* The old pack may be gone: it makes room for the new one. */
    const s = await api("/api/deck/tweenicons").catch(() => null);
    if (s && !s.loaded) {
      scPack = null;
      scPics.clear();
      lateRender();
    }
    $("dkScDot").className = "dk-dot err";
    $("dkScState").textContent = "Not installed: " + err.message;
  } finally {
    scBusy = false;
    buttons.forEach((b) => (b.disabled = false));
  }
}
$("dkScNet").onclick = () => scInstall(null);
$("dkScFile").onclick = () => $("dkScInput").click();
$("dkScInput").onchange = (e) => {
  const f = e.target.files[0];
  e.target.value = "";
  if (f) scInstall(f);
};
