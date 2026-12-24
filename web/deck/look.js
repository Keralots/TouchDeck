// Tile look: colours, opacity, icons and the shared field helpers (labels, groups, row buttons).
/* Tile colours: a picker, presets, Auto = the key left out of deck.json. */
const SW = [
  "#F6C56B",
  "#FFB35C",
  "#FF8A7A",
  "#E66767",
  "#D55181",
  "#B3A6FF",
  "#9085E9",
  "#7DB5FF",
  "#3987E5",
  "#5CC9A7",
  "#00A35C",
  "#C98500",
];
const TXT = ["#FFFFFF", "#E6E8EC", "#1D2129"];
const autoCol = (t) => (t.type === "metric" ? PAL[((t.metric || 1) - 1) % 8] : COL[domainOf(t.entity)] || "#7DB5FF");
/* WCAG contrast against a dark tile (Midnight, Glass) and a light one (Daylight). */
const lum = (h) => {
  const v = [1, 3, 5]
    .map((i) => parseInt(h.substr(i, 2), 16) / 255)
    .map((c) => (c <= 0.03928 ? c / 12.92 : Math.pow((c + 0.055) / 1.055, 2.4)));
  return 0.2126 * v[0] + 0.7152 * v[1] + 0.0722 * v[2];
};
const contrast = (a, b) => {
  const x = lum(a),
    y = lum(b);
  return (Math.max(x, y) + 0.05) / (Math.min(x, y) + 0.05);
};
function readHint(c) {
  if (!c) return "";
  const w = [];
  if (contrast(c, "#1A1D23") < 3) w.push("Midnight and Glass");
  if (contrast(c, "#FFFFFF") < 3) w.push("Daylight");
  return w.length ? "Hard to read on " + w.join(" and ") : "";
}
/* A field label with its hint behind "?": hover shows it, a click unfolds it. */
function lbl(label, hint, warn) {
  return (
    '<label class="field-label">' +
    label +
    (hint ? '<button type="button" class="tip-btn" data-tg title="' + esc(hint) + '">?</button>' : "") +
    (warn ? '<span class="dk-warn">' + esc(warn) + "</span>" : "") +
    "</label>" +
    (hint ? '<p class="field-hint tip">' + esc(hint) + "</p>" : "")
  );
}
const secH = (name) => '<div class="dk-sec">' + name + "</div>";
/* o: sw (swatches, default SW), warn (beside the label), extra (buttons before Auto). */
/* "opacity" also offers No glass ("clear": true), which greys Background and Opacity. */
const GREY = "opacity:.4;pointer-events:none",
  clearOn = (t) => !!t.clear && (document.getElementById("theme") || {}).value === "2";
function colRow(t, i, k, label, auto, hint, o = {}) {
  /* An imported deck can hold anything here: the deck ignores what is no colour. */
  const hex = (v) => (typeof v === "string" && /^#[0-9a-f]{6}$/i.test(v) ? v.toLowerCase() : ""),
    on = hex(t[k]),
    c = on || hex(auto) || "#7db5ff";
  return (
    '<div class="field wide">' +
    lbl(label, hint, o.warn) +
    '<div class="dk-row dk-sw"' +
    (o.off ? ' style="' + GREY + '"' : "") +
    '><input type="color" data-co="' +
    i +
    '" data-ck="' +
    k +
    '" value="' +
    c +
    '" title="Any colour">' +
    (o.sw || SW)
      .map(
        (s) =>
          '<button type="button" class="dk-swb' +
          (on === s.toLowerCase() ? " on" : "") +
          '" data-cs="' +
          i +
          '" data-ck="' +
          k +
          '" data-v="' +
          s +
          '" style="background:' +
          s +
          '" title="' +
          s +
          '"></button>',
      )
      .join("") +
    (o.extra || "") +
    '<button type="button" class="btn' +
    (t[k] ? "" : " on") +
    '" data-ca="' +
    i +
    '" data-ck="' +
    k +
    '">Auto</button></div></div>'
  );
}
/* A titled group of fields. A wide one takes whole rows and lays its fields
 out in columns; a narrow one flows into the panel's grid field by field,
 its title (--t, drawn by CSS) over the first field, a blank line over the rest. */
function grp(title, inner, wide) {
  const sec = ' data-sec="' + (OPT_SECTION_OF[title] || "content") + '"';
  if (wide) return '<div class="dk-grp wide"' + sec + ">" + secH(title) + inner + "</div>";
  return '<div class="dk-grp flat"' + sec + ' style="--t:&quot;' + title + '&quot;">' + inner + "</div>";
}
/* A tile's options come in these sections, one open at a time (otab). Groups not named here are content. */
const OPT_SECTIONS = [
  ["content", "Content"],
  ["actions", "Actions"],
  ["look", "Appearance"],
  ["show", "Visibility"],
];
const OPT_SECTION_OF = {
  Tap: "actions",
  Action: "actions",
  Icon: "look",
  Colours: "look",
  "When on": "look",
  Attention: "look",
  "Progress ring": "look",
  Visibility: "show",
};
/* Section buttons over an open tile's options; fields outside a group count as content. */
function optionTabs(box) {
  const secOf = (n) => n.dataset.sec || "content",
    parts = [...box.children],
    have = OPT_SECTIONS.filter(([k]) => parts.some((n) => secOf(n) === k));
  if (have.length < 2) return;
  /* A tile without the last used section opens on its first one; otab keeps the choice for the next tile. */
  let open = have.some(([k]) => k === otab) ? otab : have[0][0];
  const nav = document.createElement("div");
  nav.className = "dk-row dk-otabs";
  nav.innerHTML = have
    .map(([k, label]) => '<button type="button" class="chip page-tab" data-otab="' + k + '">' + label + "</button>")
    .join("");
  box.prepend(nav);
  const show = () => {
    parts.forEach((n) => n.classList.toggle("hidden", secOf(n) !== open));
    nav.querySelectorAll("[data-otab]").forEach((b) => b.classList.toggle("on", b.dataset.otab === open));
  };
  nav.onclick = (e) => {
    const b = e.target.closest("[data-otab]");
    if (!b) return;
    otab = open = b.dataset.otab;
    show();
  };
  show();
}
const canOn = (t) => !["metric", "sensor", "clock", "media", "viz", "cover", "weather", "printer", "photo"].includes(t.type);
/* Colours, then the on state; icon colours sit with them, the icon's style in iconFields. */
function colorField(t, i) {
  const tx = TXT.concat(SW),
    theme = "Auto uses the theme text colour.";
  if (t.type === "clock")
    return grp(
      "Colours",
      colRow(t, i, "color", "Time colour", "#E6E8EC", theme, { sw: tx, warn: readHint(t.color) }) +
        colRow(t, i, "textColor", "Date colour", "#E6E8EC", theme, { sw: tx, warn: readHint(t.textColor) }) +
        (t.style === "orbit"
          ? colRow(t, i, "chartColor", "Ring colour", "#5CC9A7", "Auto uses the theme accent.")
          : "") +
        lookOff(t, i),
      true,
    );
  if (t.type === "weather")
    return grp(
      "Colours",
      colRow(t, i, "color", "Rain chance", "#4FA3FF", "Colour of the rain chance in the forecast.", { sw: tx }) +
        colRow(t, i, "textColor", "Text colour", "#E6E8EC", theme, { sw: tx, warn: readHint(t.textColor) }) +
        lookOff(t, i),
      true,
    );
  if (t.type === "viz")
    return grp(
      "Colours",
      colRow(t, i, "color", "Colour", "#7DB5FF", "Bars or trace colour.", { sw: tx, warn: readHint(t.color) }) +
        lookOff(t, i),
      true,
    );
  const m = t.type === "metric",
    tg = t.type === "toggle";
  const what = m
    ? "the name, and the chart or bar line unless Chart colour is set"
    : tg
      ? "the icon, and the whole tile while it is on, unless they have their own colours"
      : t.type === "slider"
        ? "the icon and the level fill"
        : t.type === "cover"
          ? "the icon, the shade and a pressed button"
          : "the icon";
  let h = colRow(
    t,
    i,
    "color",
    m ? "Colour" : "Accent colour",
    autoCol(t),
    "Colours " + what + ". Auto picks it from the " + (m ? "metric" : "entity type") + ".",
  );
  if (m)
    h += colRow(
      t,
      i,
      "chartColor",
      "Chart colour",
      t.color || autoCol(t),
      "The chart or bar line. Auto follows Colour.",
    );
  if (iconTile(t) || metricIcon(t))
    h += colRow(
      t,
      i,
      "iconColor",
      tg ? "Off icon colour" : "Icon colour",
      t.color || autoCol(t),
      m && scTile(t)
        ? "The animated icon at rest. Auto is grey; its active parts take Colour, or the warning colour."
        : "The icon" +
            (tg ? " while the tile is off" : "") +
            ". Auto follows " +
            (m ? "Colour." : "Accent colour.") +
            (tg ? "" : LIGHT_HINT(t)),
      { extra: tg ? "" : lightBtn(t, i) },
    );
  h +=
    colRow(t, i, "textColor", tg ? "Off text colour" : "Text colour", "#E6E8EC", (m ? "The value. " : "") + theme, {
      sw: tx,
      warn: readHint(t.textColor),
    }) + lookOff(t, i);
  if (t.type === "cover")
    h += opRow(
      t,
      i,
      "fillOpacity",
      "Position fill",
      "",
      themeBg() === "#FFFFFF" ? 40 : 50,
      "How strongly the shade (the closed part of the cover, in Accent colour) shows. 0% hides it, so open and closed look the same. Auto = 50%, 40% in Daylight.",
    );
  return grp("Colours", h, true) + (canOn(t) ? grp("When on", lookOn(t, i), true) : "");
}
/* Tile look: background, on state and Glass opacity; Auto = the theme and Glass look settings. */
const glassPct = (id, def) => {
  const e = document.getElementById(id);
  return e && e.value !== "" ? +e.value : def;
};
const CLEAR_HINT =
  " No glass: the picture shows sharp under it; a tint comes back only where auto text would not read.";
function opRow(t, i, k, label, gid, def, hint) {
  const set = t[k] != null,
    v = set ? t[k] : glassPct(gid, def),
    cl = k === "opacity",
    off = cl && clearOn(t);
  return (
    '<div class="field wide">' +
    lbl(label, hint + (cl ? CLEAR_HINT : "")) +
    '<div class="dk-row"><div class="range-row" style="flex:1' +
    (off ? ";" + GREY : "") +
    '"><input type="range" min="0" max="100" step="5" data-op="' +
    i +
    '" data-ok="' +
    k +
    '" value="' +
    v +
    '"' +
    (off ? " disabled" : "") +
    '><span class="range-val">' +
    v +
    "%</span></div>" +
    '<button type="button" class="btn' +
    (set ? "" : " on") +
    '"' +
    (off ? ' style="' + GREY + '"' : "") +
    ' data-oa="' +
    i +
    '" data-ok="' +
    k +
    '">Auto</button>' +
    (cl ? '<button type="button" class="btn' + (off ? " on" : "") + '" data-oc="' + i + '">No glass</button>' : "") +
    "</div></div>"
  );
}
const themeBg = () => {
  const th = (document.getElementById("theme") || {}).value;
  return th === "1" ? "#FFFFFF" : th === "2" ? "#0B0E13" : "#1A1D23";
};
const themeText = () => ((document.getElementById("theme") || {}).value === "1" ? "#1D2129" : "#E6E8EC");
function lookOff(t, i) {
  return (
    colRow(
      t,
      i,
      "bgColor",
      canOn(t) ? "Off background" : "Background",
      themeBg(),
      "The tile background" +
        (canOn(t) ? " while it is off" : "") +
        "; in Glass the tint of its glass, not used with No glass. Auto uses the theme.",
      { sw: ["#1A1D23", "#0B0E13", "#FFFFFF"].concat(SW), off: clearOn(t) },
    ) +
    opRow(
      t,
      i,
      "opacity",
      canOn(t) ? "Off opacity" : "Opacity",
      "glassTint",
      10,
      "Glass only: how much of the background colour covers the picture. Auto text may still darken it. Auto = Glass look.",
    )
  );
}
function lookOn(t, i) {
  let h = colRow(
    t,
    i,
    "onColor",
    "On background",
    t.color || autoCol(t),
    "The whole tile while it is on. Auto follows Accent colour.",
  );
  if (t.type === "toggle")
    h += colRow(
      t,
      i,
      "onIconColor",
      "On icon colour",
      t.iconStyle === "plain" || t.iconStyle === "large"
        ? t.onTextColor || "#221602"
        : (t.anim ? "" : t.iconColor) || t.color || autoCol(t),
      "The icon while the tile is on. Auto keeps Off icon colour in a circle (an animated icon takes Accent colour); without a circle the icon takes On text colour." +
        LIGHT_HINT(t),
      { extra: lightBtn(t, i) },
    );
  return (
    h +
    colRow(
      t,
      i,
      "onTextColor",
      "On text colour",
      "#221602",
      "Text while the tile is on. Auto picks dark text, or light text in Glass when the fill is faint or dark.",
      { sw: TXT.concat(["#221602"], SW), warn: readHint(t.onTextColor) },
    ) +
    opRow(
      t,
      i,
      "onOpacity",
      "On opacity",
      "glassOn",
      80,
      "Glass only: the On background fill. Below 50% the tile also gets an outline. Auto = Glass look.",
    )
  );
}
/* "Light": a light's icon takes its own colour from Home Assistant while on. */
const LIGHT_HINT = (t) =>
  domainOf(t.entity) === "light"
    ? " Light: while the light is on, the icon shows its colour from Home Assistant, dimmer at low brightness; a light without a colour only dims."
    : "";
const lightBtn = (t, i) =>
  domainOf(t.entity) === "light"
    ? '<button type="button" class="btn' + (t.lightIcon ? " on" : "") + '" data-li="' + i + '">Light</button>'
    : "";
/* Icon: style and the on icon (buttons, switches, sliders, sensors). */
function iconFields(t, i) {
  const textOk =
    ["action", "toggle", "slider"].includes(t.type) &&
    t.temps !== "stacked" &&
    !(t.presets && t.presets.length) &&
    !(t.climate && t.climate.big && domainOf(t.entity) === "climate");
  const large =
    (t.type === "sensor" && t.style !== "chart" && !t.rows && !(isHttpSensor(t) && t.detail)) ||
    (["action", "toggle", "slider"].includes(t.type) && !(t.presets && t.presets.length) && t.temps !== "stacked");
  let h =
    '<div class="field">' +
    lbl(
      "Icon style",
      "The round button left of the tile's name picks the icon. Without a circle the icon fills its place. No icon leaves its corner empty." +
        (textOk
          ? " Name only, centred puts the name in the middle of the tile, as large as it fits, with the state under it."
          : "") +
        (large
          ? " Large puts a big icon left of the name and the reading or state where the tile has room; on a smaller tile a button, switch or slider keeps the big icon in its corner, a sensor the normal layout."
          : ""),
    ) +
    '<select data-is="' +
    i +
    '">' +
    opt("", "In a circle", t.icon !== "none" && t.iconStyle !== "plain" && t.iconStyle !== "large") +
    opt("plain", "No circle", t.icon !== "none" && t.iconStyle === "plain") +
    (large || t.iconStyle === "large" ? opt("large", "Large", t.icon !== "none" && t.iconStyle === "large") : "") +
    opt("noicon", "No icon", t.icon === "none" && t.iconStyle !== "text") +
    (textOk || t.iconStyle === "text" ? opt("text", "Name only, centred", t.iconStyle === "text") : "") +
    "</select></div>";
  h += motionField(t, i);
  if (t.type === "toggle" && !scTile(t)) {
    const cp = iconCp(t.onIcon);
    h +=
      '<div class="field">' +
      lbl("On icon", "The icon while the tile is on. Same = the tile's own icon.") +
      '<div class="dk-row"><button type="button" class="btn dk-oib" data-oi="' +
      i +
      '">' +
      (cp ? "<i>" + String.fromCodePoint(cp) + "</i>" + esc(t.onIcon) : t.onIcon ? esc(t.onIcon) : "Same") +
      "</button>" +
      (t.onIcon ? '<button type="button" class="btn" data-oia="' + i + '">Same</button>' : "") +
      "</div></div>";
  }
  if (stateTile(t)) h += stateTextField('data-stx="' + i + '"', t.stateText === "hide" ? "hide" : "");
  return grp("Icon", h);
}
/* Tiles that write their state ("On", "62%") and can go without. */
const stateTile = (t) =>
  (["toggle", "slider", "cover"].includes(t.type) || (t.type === "action" && !!t.entity)) &&
  !isPcVol(t) &&
  !t.sub &&
  !(t.presets && t.presets.length) &&
  domainOf(t.entity) !== "climate";
/* v = "mixed" in the group bar when the tiles differ. */
const stateTextField = (attr, v) =>
  '<div class="field">' +
  lbl(
    "State text",
    'Hide leaves out the "On", "Off" or "62%" and gives the name its room; a small square tile shows its icon in the middle and the name under it. "Unavailable" still shows.',
  ) +
  "<select " +
  attr +
  ">" +
  (v === "mixed" ? '<option value="?" selected disabled>Mixed</option>' : "") +
  opt("", "Show", v === "") +
  opt("hide", "Hide", v === "hide") +
  "</select></div>";
function setStateText(t, v) {
  if (v) t.stateText = v;
  else delete t.stateText;
}
/* Tiles with an icon chip: icon style and icon colours apply. */
const iconTile = (t) => ["action", "toggle", "slider", "sensor", "cover", "agent"].includes(t.type) && !isPcVol(t);
/* Colour and opacity fields of tiles, the group bar and frames. */
function bindColours(v) {
  const { el, p } = v;
  /* "m" = the group bar: the selected tiles the option applies to. */
  const tg = (key, k) => (key === "m" ? groupTiles(k) : key === "f" ? [gframe] : [p.tiles[+key]]);
  el.querySelectorAll("[data-co]").forEach((x) => {
    x.oninput = (e) => {
      tg(x.dataset.co, x.dataset.ck).forEach((t) => (t[x.dataset.ck] = e.target.value.toUpperCase()));
      setDirty(true);
    };
    x.onchange = () => renderPage();
  });
  el.querySelectorAll("[data-cs]").forEach(
    (x) =>
      (x.onclick = () => {
        tg(x.dataset.cs, x.dataset.ck).forEach((t) => (t[x.dataset.ck] = x.dataset.v));
        edited();
      }),
  );
  el.querySelectorAll("[data-ca]").forEach(
    (x) =>
      (x.onclick = () => {
        tg(x.dataset.ca, x.dataset.ck).forEach((t) => delete t[x.dataset.ck]);
        edited();
      }),
  );
  el.querySelectorAll("[data-op]").forEach((x) => {
    x.oninput = (e) => {
      tg(x.dataset.op, x.dataset.ok).forEach((t) => (t[x.dataset.ok] = +e.target.value));
      x.nextElementSibling.textContent = e.target.value + "%";
      setDirty(true);
    };
    x.onchange = () => renderPage();
  });
  el.querySelectorAll("[data-oa]").forEach(
    (x) =>
      (x.onclick = () => {
        tg(x.dataset.oa, x.dataset.ok).forEach((t) => {
          delete t[x.dataset.ok];
          if (x.dataset.ok === "opacity") delete t.clear;
        });
        edited();
      }),
  );
  el.querySelectorAll("[data-oc]").forEach((x) => {
    const on = x.classList.contains("on");
    x.onclick = () => {
      tg(x.dataset.oc, "clear").forEach((t) => (on ? delete t.clear : (t.clear = true)));
      edited();
    };
  });
}
