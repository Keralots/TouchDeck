// A tile's options: PC commands, tap and hold actions and the options panel of entity tiles.
/* "Warn at" and "Critical at" of a sensor or metric. */
const levelFields = (t, i, hint) =>
  [
    ["warn", "Warn at"],
    ["crit", "Critical at"],
  ]
    .map(
      ([k, label]) =>
        '<div class="field">' +
        lbl(label, hint) +
        '<input type="number" step="any" data-th="' +
        i +
        '" data-tk="' +
        k +
        '" value="' +
        esc(t[k] == null ? "" : t[k]) +
        '" placeholder="Unset"></div>',
    )
    .join("");
const opt = (v, l, on) => '<option value="' + esc(v) + '"' + (on ? " selected" : "") + ">" + esc(l) + "</option>";
const isHttpSensor = (t) => t.type === "sensor" && !!t.http;
const isHttp = (t) => !!(t.tap && t.tap.action === "http");
const isPcCmd = (t) => !!(t.tap && t.tap.action === "pc");
/* PC commands: [cmd, label, icon]; the last three ask on the device by default. */
const PCCMD = [
  ["media_play_pause", "Play / pause", "play-pause"],
  ["media_next", "Next track", "skip-next"],
  ["media_prev", "Previous track", "skip-previous"],
  ["media_stop", "Stop", "stop"],
  ["volume_up", "Volume up", "volume-plus"],
  ["volume_down", "Volume down", "volume-minus"],
  ["volume_mute", "Mute", "volume-mute"],
  ["lock", "Lock", "lock"],
  ["sleep", "Sleep", "power-sleep"],
  ["restart", "Restart", "restart"],
  ["shutdown", "Shut down", "power"],
  ["hotkey", "Hotkey", "keyboard"],
];
const RISKY = ["sleep", "restart", "shutdown"];
function pcCmdSet(t, cmd) {
  const c = PCCMD.find((x) => x[0] === cmd) || PCCMD[0];
  const old = PCCMD.find((x) => x[0] === (t.tap && t.tap.cmd));
  t.tap = Object.assign(
    { action: "pc", cmd: c[0] },
    t.tap && t.tap.pc ? { pc: t.tap.pc } : {},
    c[0] === "hotkey" ? { keys: (t.tap && t.tap.keys) || "ctrl+shift+m" } : {},
  );
  if (!t.label || (old && t.label === old[1])) t.label = c[1];
  if (!t.icon || (old && t.icon === "mdi:" + old[2])) t.icon = "mdi:" + c[2];
  if (RISKY.includes(c[0])) t.confirm = "always";
  else if (old && RISKY.includes(old[0]) && t.confirm === "always") delete t.confirm;
}
const pageName = (id) => {
  const q = pages().find((x) => x.id === id);
  return q ? q.name || q.id : id;
};
/* What a tap or hold does, for the tile row. */
function actText(a) {
  if (a.action === "page") return "open page " + pageName(a.page);
  if (a.action === "more-info") return "open its card";
  if (a.action === "http") return "HTTP " + (a.method || "GET") + " " + (a.url || "");
  if (a.action === "pc") return "PC " + (PCCMD.find((c) => c[0] === a.cmd) || [0, a.cmd])[1];
  if (a.action === "call-service") return "service " + a.domain + "." + a.service;
  return a.action === "none" ? "nothing" : a.action || "";
}
/* Labels and icons the editor set itself; a user's own stay when the action changes. */
const PAGE_ICON = "mdi:chevron-right";
const autoLabel = (t) =>
  !t.label ||
  t.label === "HTTP" ||
  t.label === "Button" ||
  t.label === "Screensaver" ||
  PCCMD.some((c) => c[1] === t.label) ||
  pages().some((q) => (q.name || q.id) === t.label);
const autoIcon = (t) =>
  !t.icon || t.icon === "mdi:web" || t.icon === PAGE_ICON || PCCMD.some((c) => "mdi:" + c[2] === t.icon);
function pageAuto(t) {
  if (t.type === "photo" || t.entity || !t.tap || t.tap.action !== "page") return;
  if (autoLabel(t)) t.label = pageName(t.tap.page);
  if (autoIcon(t)) t.icon = PAGE_ICON;
}
const tapName = (a) =>
  a.action === "page"
    ? "Open page " + a.page
    : a.action === "call-service"
      ? "Service " + a.domain + "." + a.service
      : a.action;
const hdrText = (h) =>
  Object.keys(h || {})
    .map((k) => k + ": " + h[k])
    .join("\n");
/* Tap and hold choices for Home Assistant tiles (#8); none set = the type's default. */
const HA_ACTS = [
  ["toggle", "Toggle"],
  ["more-info", "Open its card"],
  ["page", "Go to page"],
  ["none", "Nothing"],
];
function tapDefault(t) {
  const d = domainOf(t.entity);
  if (t.type === "sensor" || d === "input_number" || d === "number") return "Open its card";
  if (t.type === "toggle" && d === "climate") return "Open its card";
  if (d === "camera") return "Open its card";
  if (t.type === "cover") return "Open or close, stop while moving";
  return "Toggle";
}
function setAct(t, key, v) {
  if (!v) delete t[key];
  else if (v === "page") {
    const ps = pages(),
      to = ps.find((q, j) => j !== cur) || ps[cur];
    t[key] = { action: "page", page: to.id };
  } else t[key] = { action: v };
}
function pageField(t, i, key) {
  return (
    '<div class="field">' +
    lbl("Page") +
    '<select data-apg="' +
    i +
    '" data-akey="' +
    key +
    '">' +
    pages()
      .map((q) => opt(q.id, q.name || q.id, q.id === t[key].page))
      .join("") +
    "</select></div>"
  );
}
function actField(t, i, key, def) {
  const a = t[key] || {},
    v = t[key] ? a.action || "" : "",
    list = HA_ACTS.filter(
      (x) => !(x[0] === "toggle" && t.type === "sensor") && (t.entity || (x[0] !== "toggle" && x[0] !== "more-info")),
    ),
    known = !t[key] || list.some((x) => x[0] === v);
  return (
    '<div class="field">' +
    lbl(key === "tap" ? "On tap" : "On hold") +
    '<select data-act="' +
    i +
    '" data-akey="' +
    key +
    '">' +
    opt("", "Default: " + def, !t[key]) +
    list.map((x) => opt(x[0], x[1], known && v === x[0])).join("") +
    (known ? "" : opt("keep", tapName(a), true)) +
    "</select></div>" +
    (v === "page" ? pageField(t, i, key) : "")
  );
}
/* A tile's "more options": sensor, action, icon, colours, on state, visibility. */
function moreRow(t, i) {
  let h = "";
  if (t.type === "sensor") {
    h +=
      '<div class="field">' +
      lbl("Style") +
      '<select data-st="' +
      i +
      '">' +
      opt("number", "Number", t.style !== "chart") +
      opt("chart", "Chart", t.style === "chart") +
      "</select></div>" +
      '<div class="field">' +
      lbl("Show as", "Duration turns a number in s, min, h or d into 1h 49m.") +
      '<select data-fm="' +
      i +
      '">' +
      opt("", "Value", t.format !== "duration") +
      opt("duration", "Duration (s, min, h, d)", t.format === "duration") +
      "</select></div>" +
      '<div class="field">' +
      lbl("Decimals", "Auto shows one decimal, two below 1.") +
      '<select data-dp="' +
      i +
      '">' +
      opt("", "Auto", t.decimals == null) +
      [0, 1, 2, 3].map((n) => opt(String(n), String(n), t.decimals === n)).join("") +
      "</select></div>";
    if (t.style === "chart" && !isHttpSensor(t))
      h +=
        '<div class="field">' +
        lbl(
          "History hours",
          "Defaults to 24 h; longer periods take longer to load from Home Assistant (a chatty sensor over a week can take many seconds).",
        ) +
        '<input type="number" min="1" max="168" step="1" data-sh="' +
        i +
        '" value="' +
        esc(t.hours == null ? 24 : t.hours) +
        '"></div>';
    h += levelFields(
      t,
      i,
      isHttpSensor(t) ? "" : "Thresholds use the sensor unit; Critical lower than Warn = low is bad.",
    );
    if (!(t.rows && t.rows.length))
      h +=
        '<div class="field">' +
        lbl(
          "Icon colour",
          "Follows thresholds: the icon turns amber or red with the reading. From Home Assistant: the entity's icon_color attribute (#RRGGBB), set by a template sensor.",
        ) +
        '<select data-il="' +
        i +
        '">' +
        opt("", "Own colour", !t.iconLevel && !t.iconFromHa) +
        opt("level", "Follows thresholds", !!t.iconLevel) +
        opt("ha", "From Home Assistant", !t.iconLevel && !!t.iconFromHa) +
        "</select></div>" +
        colRow(
          t,
          i,
          "okColor",
          "OK colour",
          "#5cc9a7",
          "With Warn or Critical set: the reading, and an icon that follows thresholds, while neither is reached. Auto keeps the normal colours.",
        );
  }
  const sensorPart = h;
  let wideAct = false;
  h = "";
  if (t.type === "action" || isHttpSensor(t)) {
    const tp = t.tap || {},
      k = isHttp(t)
        ? "http"
        : !t.tap
          ? ""
          : HA_ACTS.some((a) => a[0] === tp.action) || tp.action === "screensaver"
            ? tp.action
            : "keep";
    const kk = isPcCmd(t) ? "pc" : k;
    h +=
      '<div class="field">' +
      lbl("On tap") +
      '<select data-ak="' +
      i +
      '">' +
      opt("", isHttpSensor(t) ? "None" : "Home Assistant entity", kk === "") +
      (isHttpSensor(t) ? "" : HA_ACTS.map((a) => opt(a[0], a[1], kk === a[0])).join("")) +
      opt("http", "HTTP request", kk === "http") +
      opt("pc", "PC command", kk === "pc") +
      (isHttpSensor(t) ? "" : opt("screensaver", "Start screensaver", kk === "screensaver")) +
      (kk === "keep" ? opt("keep", tapName(tp), true) : "") +
      "</select></div>";
    if (kk === "page") h += pageField(t, i, "tap");
    if (t.type === "action") {
      const en = t.entity && entMap[t.entity];
      const ha = kk === "" || kk === "toggle" || kk === "more-info";
      h +=
        '<div class="field">' +
        lbl("Entity", ha ? "" : "Optional with this action.") +
        '<div class="dk-row" style="margin:0;flex-wrap:nowrap"><span class="dk-tsub" style="margin:0;flex:1">' +
        esc(t.entity ? (en && en.name ? en.name + " (" + t.entity + ")" : t.entity) : "None") +
        '</span><button type="button" class="btn" data-ep="' +
        i +
        '">Choose</button>' +
        (t.entity ? '<button type="button" class="btn" data-ex="' + i + '" title="Remove">&#215;</button>' : "") +
        "</div></div>";
    }
    if (kk === "pc") {
      wideAct = true;
      const tg = pcs.find((x) => x.id === (tp.pc || "")) || (!tp.pc && pcs[0]);
      h +=
        '<div class="field">' +
        lbl("Command", "Sleep, Restart and Shut down ask on the device before they run.") +
        '<select data-pcc="' +
        i +
        '">' +
        PCCMD.map((c) => opt(c[0], c[1], tp.cmd === c[0])).join("") +
        "</select></div>";
      if (tp.cmd === "hotkey")
        h +=
          '<div class="field">' +
          lbl(
            "Keys",
            "Joined with +, up to 5: ctrl, shift, alt, win, a-z, 0-9, f1-f24, space, enter, tab, esc, backspace, delete, insert, home, end, pageup, pagedown, up, down, left, right, printscreen. The PC gets them in its focused window.",
          ) +
          '<input type="text" data-pck="' +
          i +
          '" value="' +
          esc(tp.keys || "") +
          '" placeholder="ctrl+shift+m" spellcheck="false"></div>';
      h +=
        '<div class="field">' +
        lbl(
          "PC",
          tg && tg.paired
            ? "Paired with " + tg.name + "."
            : 'Pair the PC first: TouchDeck Companion, Device page, "Pair for control".',
          tg && tg.paired ? "" : "Not paired",
        ) +
        '<select data-pcp="' +
        i +
        '">' +
        opt("", "Default PC" + (pcs[0] ? " (" + pcs[0].name + ")" : ""), !tp.pc) +
        pcs.map((x) => opt(x.id, x.name + (x.paired ? "" : " - not paired"), tp.pc === x.id)).join("") +
        "</select></div>";
    }
    if (k === "http") {
      wideAct = true;
      const body = typeof tp.body === "object" && tp.body !== null ? JSON.stringify(tp.body) : tp.body || "";
      h +=
        '<div class="field">' +
        lbl("Method") +
        '<select data-hm="' +
        i +
        '">' +
        ["GET", "POST", "PUT", "PATCH", "DELETE"].map((m) => opt(m, m, (tp.method || "GET") === m)).join("") +
        "</select></div>" +
        '<div class="field wide">' +
        lbl("URL") +
        '<input type="text" data-hu="' +
        i +
        '" value="' +
        esc(tp.url || "") +
        '" placeholder="http://192.168.0.50/cm?cmnd=Power%20Toggle" spellcheck="false">' +
        '<p class="field-hint" style="margin:4px 0 0">Plain http on the local network. The request is stored in the deck configuration, which anyone on your network can read through this portal: avoid putting important passwords in it.</p></div>' +
        '<div class="field">' +
        lbl(
          "Body (optional)",
          "A body that starts with { or [ goes out as application/json, other text as text/plain.",
        ) +
        '<textarea data-hb="' +
        i +
        '" spellcheck="false">' +
        esc(body) +
        "</textarea></div>" +
        '<div class="field">' +
        lbl("Headers", "One per line, as Name: value.") +
        '<textarea data-hh="' +
        i +
        '" spellcheck="false" placeholder="Authorization: Bearer ...">' +
        esc(hdrText(tp.headers)) +
        "</textarea></div>" +
        '<div class="field">' +
        lbl("Content type", "Automatic: application/json for a JSON body, else text/plain.") +
        '<input type="text" data-hc="' +
        i +
        '" value="' +
        esc(tp.contentType || "") +
        '" placeholder="automatic" spellcheck="false"></div>' +
        '<div class="field wide"><div class="dk-row"><button type="button" class="btn" data-ht="' +
        i +
        '">Test</button><span class="dk-tsub" id="dkHt' +
        i +
        '" style="margin:0;white-space:normal;flex:1">Sends the request from the device and shows the answer.</span></div></div>';
    }
  } else if (!isHttpSensor(t)) {
    h += actField(t, i, "tap", tapDefault(t));
  }
  if ((t.entity || t.type === "action") && !isHttpSensor(t))
    h += actField(t, i, "hold", t.entity ? "Open its card" : "Nothing");
  const cf = t.confirm || "";
  h +=
    '<div class="field">' +
    lbl(
      "Confirm on the device",
      "With the PIN (Security page) nothing on the tile works without it, its card and slider included; once entered the tile stays open for 30 s after its last use. While no PIN is set it asks before every action. Another tile with the same entity is not locked.",
    ) +
    '<select data-cf="' +
    i +
    '">' +
    [
      ["", "No"],
      ["off", "Before turning off"],
      ["always", "Before every action"],
      ["pin", "With the PIN"],
    ]
      .map((o) => opt(o[0], o[1], cf === o[0]))
      .join("") +
    "</select></div>";
  return (
    '<div class="dk-more">' +
    (isHttpSensor(t) ? httpSensorFields(t, i) : "") +
    (sensorPart ? grp("Sensor", sensorPart, true) : "") +
    grp(t.type === "sensor" ? "Tap" : "Action", h, wideAct) +
    (presetTile(t) ? presetField(t, i) : "") +
    (climateTile(t) ? climateField(t, i) : "") +
    (climTile(t) ? climField(t, i) : "") +
    (cameraTile(t) ? cameraField(t, i) : "") +
    whenField(t, i) +
    (t.entity && !isHttpSensor(t) ? attentionField(t, i) + progressField(t, i) : "") +
    iconFields(t, i) +
    colorField(t, i) +
    "</div>"
  );
}
/* A tile's options: move to another page, tap and hold, icons, presets, climate, camera. */
function bindTileOptions(v) {
  const { ps, el, p } = v;
  /* Another page: same size, first free place there (its cells are dropped). */
  if ($("dkMvPg"))
    $("dkMvPg").onchange = () => {
      const q = ps[$("dkMvPg").value];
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
      deselect();
      edited();
    };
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
        edited();
      }),
  );
  el.querySelectorAll("[data-apg]").forEach(
    (x) =>
      (x.onchange = (e) => {
        const t = p.tiles[+x.dataset.apg];
        t[x.dataset.akey].page = e.target.value;
        pageAuto(t);
        edited();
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
        edited();
      }),
  );
  el.querySelectorAll("[data-li]").forEach(
    (x) =>
      (x.onclick = () => {
        const t = p.tiles[+x.dataset.li];
        if (t.lightIcon) delete t.lightIcon;
        else t.lightIcon = true;
        edited();
      }),
  );
  const presetOf = (x, k) => (p.tiles[+x.dataset[k]].presets || [])[+x.dataset.lpj];
  el.querySelectorAll("[data-lpa]").forEach(
    (x) =>
      (x.onclick = () => {
        const t = p.tiles[+x.dataset.lpa];
        (t.presets = t.presets || []).push(t.presets.length % 2 ? { kelvin: 2700 } : { color: "#FF8800" });
        edited();
      }),
  );
  el.querySelectorAll("[data-lpx]").forEach(
    (x) =>
      (x.onclick = () => {
        const t = p.tiles[+x.dataset.lpx];
        t.presets.splice(+x.dataset.lpj, 1);
        if (!t.presets.length) delete t.presets;
        edited();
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
        edited();
      }),
  );
  el.querySelectorAll("[data-lpkv]").forEach(
    (x) =>
      (x.onchange = (e) => {
        presetOf(x, "lpkv").kelvin = +e.target.value;
        edited();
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
        edited();
      }),
  );
  el.querySelectorAll("[data-scm]").forEach(
    (x) =>
      (x.onchange = (e) => {
        const t = p.tiles[+x.dataset.scm];
        if (e.target.value) t.motion = e.target.value;
        else delete t.motion;
        setDirty(true);
      }),
  );
  el.querySelectorAll("[data-scs]").forEach(
    (x) =>
      (x.onchange = (e) => {
        const t = p.tiles[+x.dataset.scs];
        /* A tile shown by an entity's state most likely means the same one. */
        if (e.target.value === "ent")
          t.iconState =
            t.when && t.when.entity ? { entity: t.when.entity, state: t.when.state } : { entity: "", state: "on" };
        else if (["above", "below"].includes(e.target.value)) {
          const m = mlist(t).find((y) => y.id === t.metric);
          t.iconState = { [e.target.value]: (m && Math.round(m.value)) || 0 };
        } else if (e.target.value) t.iconState = e.target.value;
        else delete t.iconState;
        edited();
      }),
  );
  el.querySelectorAll("[data-scl]").forEach(
    (x) =>
      (x.oninput = (e) => {
        const st = p.tiles[+x.dataset.scl].iconState,
          v = e.target.value.trim();
        if (!v || !Number.isFinite(+v)) return;
        st["above" in st ? "above" : "below"] = +v;
        setDirty(true);
      }),
  );
  el.querySelectorAll("[data-stx]").forEach(
    (x) =>
      (x.onchange = (e) => {
        setStateText(p.tiles[+x.dataset.stx], e.target.value);
        edited();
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
  const tapOf = (x) =>
    p.tiles[
      +(x.dataset.ak || x.dataset.hm || x.dataset.hu || x.dataset.hb || x.dataset.hh || x.dataset.hc || x.dataset.ht)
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
        edited();
      }),
  );
  el.querySelectorAll("[data-pcc]").forEach(
    (x) =>
      (x.onchange = (e) => {
        pcCmdSet(p.tiles[+x.dataset.pcc], e.target.value);
        edited();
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
        edited();
      }),
  );
  el.querySelectorAll("[data-hm]").forEach(
    (x) =>
      (x.onchange = (e) => {
        tapOf(x).tap.method = e.target.value;
        edited();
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
}
