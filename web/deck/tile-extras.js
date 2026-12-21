// Light presets, climate and camera fields, HTTP buttons and HTTP sensors.
/* Light presets: up to 4 round keys on the tile and its card, each a colour or a white shade. */
const presetTile = (t) => (t.type === "toggle" || t.type === "slider") && domainOf(t.entity) === "light";
/* Approximate colour of a white shade, the same fit the deck uses for the key. */
function kelvinHex(k) {
  const t = k / 100,
    c = (v) => Math.max(0, Math.min(255, Math.round(v)));
  const r = t <= 66 ? 255 : 329.698727446 * Math.pow(t - 60, -0.1332047592),
    g = t <= 66 ? 99.4708025861 * Math.log(t) - 161.1195681661 : 288.1221695283 * Math.pow(t - 60, -0.0755148492),
    b = t >= 66 ? 255 : t <= 19 ? 0 : 138.5177312231 * Math.log(t - 10) - 305.0447927307;
  return (
    "#" +
    [r, g, b]
      .map((v) => c(v).toString(16).padStart(2, "0"))
      .join("")
      .toUpperCase()
  );
}
const WHITES = [
  [2200, "Candle 2200 K"],
  [2700, "Warm 2700 K"],
  [3000, "Soft 3000 K"],
  [4000, "Neutral 4000 K"],
  [5000, "Daylight 5000 K"],
  [6500, "Cool 6500 K"],
];
function presetField(t, i) {
  const ps = t.presets || [];
  let h = "";
  ps.forEach((p, j) => {
    const white = p.kelvin != null,
      k = p.kelvin || 2700,
      ks = WHITES.some((w) => w[0] === k) ? WHITES : WHITES.concat([[k, k + " K"]]);
    h +=
      '<div class="dk-row dk-sw" style="margin-bottom:6px;flex-wrap:nowrap"><span class="dk-swb" style="background:' +
      (white ? kelvinHex(k) : p.color || "#FF8800") +
      ';cursor:default;flex:none"></span><select data-lpk="' +
      i +
      '" data-lpj="' +
      j +
      '" style="width:auto">' +
      opt("color", "Colour", !white) +
      opt("kelvin", "White", white) +
      "</select>" +
      (white
        ? '<select data-lpkv="' +
          i +
          '" data-lpj="' +
          j +
          '" style="width:auto">' +
          ks.map((w) => opt(w[0], w[1], w[0] === k)).join("") +
          "</select>"
        : '<input type="color" data-lpc="' +
          i +
          '" data-lpj="' +
          j +
          '" value="' +
          (p.color || "#FF8800").toLowerCase() +
          '" title="Colour">') +
      '<button type="button" class="btn" data-lpx="' +
      i +
      '" data-lpj="' +
      j +
      '" title="Remove">&#215;</button></div>';
  });
  if (ps.length < 4) h += '<button type="button" class="btn" data-lpa="' + i + '">+ Add preset</button>';
  return grp(
    "Presets",
    '<div class="field wide">' +
      lbl(
        "Light presets",
        "Round keys on the tile and on its card: a tap turns the light on in that colour or white shade, a ring marks the one it shows now. Small tiles have no room for them; a slider tile also sets brightness by dragging.",
      ) +
      h +
      "</div>",
    true,
  );
}
/* Climate tiles (#18): the temperatures after the mode, and which mode chips the card offers. */
const climateTile = (t) => ["toggle", "action", "sensor"].includes(t.type) && domainOf(t.entity) === "climate";
function climateField(t, i) {
  const tp = t.temps || "target";
  /* A chart tile draws its own value: only the card's modes apply there. */
  const temps =
    t.type === "sensor" && t.style === "chart"
      ? ""
      : '<div class="field">' +
        lbl(
          "Temperatures on the tile",
          "After the mode, for example Heat 21\u00B0 \u2022 19.5\u00B0: the set one, then the room's.",
        ) +
        '<select data-ctp="' +
        i +
        '">' +
        [
          ["target", "Set temperature"],
          ["current", "Room temperature"],
          ["both", "Both"],
          ...(t.type === "sensor" ? [] : [["stacked", "Both, the room's on a second line"]]),
          ["none", "None, the mode only"],
        ]
          .map((o) => opt(o[0], o[1], tp === o[0]))
          .join("") +
        "</select></div>";
  return grp(
    "Thermostat",
    temps +
      '<div class="field">' +
      lbl(
        "Modes on the card",
        "HVAC modes as Home Assistant names them, separated by commas, in the order the card shows them: heat, off. Empty shows every mode the thermostat reports. A mode it does not report is left out.",
      ) +
      '<input type="text" data-cmo="' +
      i +
      '" value="' +
      esc((t.modes || []).join(", ")) +
      '" placeholder="all" spellcheck="false"></div>',
    true,
  );
}
/* Climate tile big look (#27): all off by default; the rest needs "big". */
const climTile = (t) => t.type === "toggle" && domainOf(t.entity) === "climate";
function climField(t, i) {
  const c = t.climate || {};
  const ck = (k, label, hint) =>
    '<label class="check-row standalone" title="' +
    hint +
    '"><input type="checkbox" data-clo="' +
    i +
    '" data-clok="' +
    k +
    '"' +
    (c[k] ? " checked" : "") +
    '><span class="check-box"></span><span class="check-text"><strong>' +
    label +
    "</strong></span></label>";
  return grp(
    "Climate",
    ck(
      "big",
      "Big setpoint",
      "On a tile of about 2x2 or more: the setpoint big, with the mode, room temperature and humidity under it. A smaller tile shows the setpoint alone, large, with the mode under it where it fits.",
    ) +
      ck(
        "tint",
        "Tint by mode",
        "With Big setpoint, on any tile size: warm for heat, blue for cool and dry, green for auto, fan and heat/cool.",
      ) +
      ck("keys", "- / + keys", "With Big setpoint: keys beside the number; taps in a row are sent as one change.") +
      ck("modes", "Mode chips", "With Big setpoint: a row of modes along the bottom of tiles of about 3x2 or more.") +
      ck("modeIcons", "Chips as icons", "Mode chips as icons (power, fire, snowflake, fan) instead of words."),
    true,
  );
}
const cameraTile = (t) => domainOf(t.entity) === "camera";
function cameraField(t, i) {
  const c = t.camera || {};
  const num = (k, lo, hi, dflt) =>
    '<input type="number" min="' +
    lo +
    '" max="' +
    hi +
    '" step="1" data-cam="' +
    i +
    '" data-ck="' +
    k +
    '" value="' +
    esc(c[k] == null ? "" : String(c[k])) +
    '" placeholder="' +
    dflt +
    '"></div>';
  return grp(
    "Camera",
    '<div class="field">' +
      lbl(
        "Frames per second",
        "1 to 15, for the live card, which streams through Home Assistant. Frames over that are dropped.",
      ) +
      num("fps", 1, 15, 5) +
      '<div class="field">' +
      lbl("Tile picture every (s)", "A still on the tile, every 1 to 600 seconds. 0 shows no picture.") +
      num("snapSecs", 0, 600, 10),
    true,
  );
}
function parseHdrs(s) {
  const o = {};
  s.split("\n").forEach((l) => {
    const c = l.indexOf(":");
    if (c > 0) {
      const k = l.slice(0, c).trim(),
        v = l.slice(c + 1).trim();
      if (k) o[k] = v;
    }
  });
  return o;
}
function httpSensorFields(t, i) {
  const h = t.http;
  return grp(
    "HTTP sensor",
    [
      ["url", "URL", "http://192.168.0.10:8080/status"],
      ["path", "JSON path", "ups.load"],
      ["poll", "Poll (s)", "30"],
      ["unit", "Unit", "%"],
      ["detail", "Detail line", "runtime {ups.runtime_min|min}"],
    ]
      .map(
        ([k, label, ph]) =>
          '<div class="field' +
          (k === "url" || k === "detail" ? " wide" : "") +
          '"><label class="field-label">' +
          label +
          "</label><input " +
          (k === "poll" ? 'type="number" min="5" max="3600" step="1"' : 'type="text"') +
          ' data-hs="' +
          i +
          '" data-hsk="' +
          k +
          '" value="' +
          esc(k === "unit" || k === "detail" ? t[k] || "" : h[k] == null ? "" : h[k]) +
          '" placeholder="' +
          ph +
          '" spellcheck="false"></div>',
      )
      .join("") +
      '<p class="field-hint wide" style="margin:0">Detail line: a small line under the name. {path} inserts a value from the same reply, {path|min} shows a number of minutes as 1h 49m (also s, h, d). Test, then + Detail next to a value adds it.</p>' +
      '<div class="field wide"><label class="field-label">Headers (Name: value)</label><textarea data-hsh="' +
      i +
      '" spellcheck="false">' +
      esc(hdrText(h.headers)) +
      "</textarea></div>" +
      '<div class="field wide"><button type="button" class="btn" data-hst="' +
      i +
      '">Test</button><div id="dkHs' +
      i +
      '" style="max-height:260px;overflow:auto;overflow-wrap:anywhere">Fetch JSON from the device, then click a value to select its path.</div></div>',
    true,
  );
}
function sensorTree(out, data, t, i) {
  const tree = document.createElement("div");
  const add = (parent, value, path, label, usable) => {
    if (value !== null && typeof value === "object") {
      const d = document.createElement("details"),
        s = document.createElement("summary");
      d.open = path.length < 2;
      s.textContent = label + (Array.isArray(value) ? " []" : " {}");
      d.appendChild(s);
      const inner = document.createElement("div");
      inner.style.paddingLeft = "14px";
      d.appendChild(inner);
      parent.appendChild(d);
      Object.entries(value).forEach(([k, v]) =>
        add(
          inner,
          v,
          path.concat(k),
          k,
          usable && k !== "" && !k.includes(".") && (Array.isArray(value) || !/^\d+$/.test(k)),
        ),
      );
    } else {
      const row = document.createElement("div"),
        b = document.createElement("button");
      b.type = "button";
      b.className = "btn";
      b.style.whiteSpace = "normal";
      b.textContent = label + ": " + JSON.stringify(value);
      b.disabled = !usable;
      b.onclick = () => {
        t.http.path = path.join(".");
        const input = document.querySelector('[data-hs="' + i + '"][data-hsk="path"]');
        if (input) input.value = t.http.path;
        selected.textContent = (t.http.path || "(whole body)") + " = " + JSON.stringify(value);
        setDirty(true);
      };
      row.appendChild(b);
      if (usable && path.length) {
        const a = document.createElement("button");
        a.type = "button";
        a.className = "btn";
        a.textContent = "+ Detail";
        a.style.marginLeft = "6px";
        a.onclick = () => {
          t.detail = (t.detail ? t.detail + " " : "") + "{" + path.join(".") + "}";
          const input = document.querySelector('[data-hs="' + i + '"][data-hsk="detail"]');
          if (input) input.value = t.detail;
          setDirty(true);
        };
        row.appendChild(a);
      }
      parent.appendChild(row);
    }
  };
  const selected = document.createElement("div");
  out.appendChild(selected);
  add(tree, data, [], "JSON", true);
  out.appendChild(tree);
}
async function testHttpSensor(t, i) {
  const out = $("dkHs" + i),
    button = document.querySelector('[data-hst="' + i + '"]');
  out.textContent = "Fetching...";
  button.disabled = true;
  try {
    const r = await api("/api/deck/http-test?sensor=1", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ action: "http", method: "GET", url: t.http.url, headers: t.http.headers }),
    });
    for (let n = 0; n < 90; n++) {
      await new Promise((z) => setTimeout(z, 400));
      if (!out.isConnected) return;
      const s = await api("/api/deck/http-test?ticket=" + r.ticket);
      if (!s.done) continue;
      out.textContent = (s.code ? "HTTP " + s.code : "No answer") + (s.err ? " - " + s.err : "");
      if (s.body) {
        try {
          sensorTree(out, JSON.parse(s.body), t, i);
        } catch (e) {
          const raw = document.createElement("pre");
          raw.style.whiteSpace = "pre-wrap";
          raw.textContent = s.body.slice(0, 8192);
          out.appendChild(raw);
          const hint = document.createElement("div");
          hint.textContent =
            s.body.length >= 8192
              ? "Preview truncated to 8 KB. Enter the path manually."
              : "The reply is not valid JSON.";
          out.appendChild(hint);
        }
      }
      return;
    }
    out.textContent = "No result yet - try again";
  } catch (e) {
    out.textContent = e.message;
  } finally {
    button.disabled = false;
  }
}
async function testHttp(t, i) {
  const out = $("dkHt" + i);
  out.textContent = "Sending...";
  try {
    const r = await api("/api/deck/http-test", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify(t.tap),
    });
    for (let n = 0; n < 30; n++) {
      await new Promise((z) => setTimeout(z, 400));
      const s = await api("/api/deck/http-test?ticket=" + r.ticket);
      if (s.done) {
        out.textContent = s.code
          ? "HTTP " + s.code + (s.body ? " - " + s.body.slice(0, 300) : "")
          : s.err || "No answer";
        return;
      }
    }
    out.textContent = "No result yet - check the URL";
  } catch (e) {
    out.textContent = e.message;
  }
}
/* HTTP sensor fields and their test. */
function bindHttpSensor(v) {
  const { el, p } = v;
  el.querySelectorAll("[data-hs]").forEach((x) => {
    const update = () => {
      const t = p.tiles[+x.dataset.hs],
        k = x.dataset.hsk,
        v = x.value;
      if (k === "unit" || k === "detail") {
        if (v) t[k] = v;
        else delete t[k];
      } else if (k === "poll") {
        t.http.poll = Math.max(5, Math.min(3600, Math.round(+v) || 30));
        x.value = t.http.poll;
      } else t.http[k] = v.trim();
      setDirty(true);
    };
    if (x.dataset.hsk === "poll") x.onchange = update;
    else x.oninput = update;
  });
  el.querySelectorAll("[data-hsh]").forEach(
    (x) =>
      (x.oninput = () => {
        const h = p.tiles[+x.dataset.hsh].http,
          v = parseHdrs(x.value);
        if (Object.keys(v).length) h.headers = v;
        else delete h.headers;
        setDirty(true);
      }),
  );
  el.querySelectorAll("[data-hst]").forEach(
    (x) => (x.onclick = () => testHttpSensor(p.tiles[+x.dataset.hst], +x.dataset.hst)),
  );
}
