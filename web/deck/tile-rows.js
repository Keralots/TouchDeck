// Rows of the clock, weather, AI agent, visualizer and now playing tiles, and their fields.
/* The clock tile: no entity or actions, just its size and colours. */
function clockRow(t, i) {
  return (
    '<div class="dk-tile' +
    (i === sel ? " sel" : "") +
    '"><div class="dk-ic" style="background:' +
    (t.color || "#E6E8EC") +
    '">12</div><div class="dk-tmain"><b>Clock</b><div class="dk-tsub">Time and date (24h and time zone from Time settings)</div></div>' +
    '<div class="dk-tact"><select data-cd="' +
    i +
    '" style="width:auto" title="Small tiles leave the date out unless Always">' +
    opt("", "Date if it fits", t.date !== "always") +
    opt("always", "Date always", t.date === "always") +
    "</select>" +
    '<select data-cl="' +
    i +
    '" style="width:auto" title="Roll: digits roll in. Orbit: a comet runs round the tile once a minute. Falling blocks: block digits over a self-playing block game. Breakout: a ball knocks the changing digit apart. Rocks: a little ship shoots it. These three need 2x1 or bigger.">' +
    opt("", "Classic", !t.style) +
    opt("roll", "Roll", t.style === "roll") +
    opt("orbit", "Orbit", t.style === "orbit" && t.ring !== "tick") +
    opt("orbit-tick", "Orbit, ticking", t.style === "orbit" && t.ring === "tick") +
    opt("blocks", "Falling blocks", t.style === "blocks") +
    opt("breakout", "Breakout", t.style === "breakout") +
    opt("rocks", "Rocks", t.style === "rocks") +
    "</select>" +
    sizeSel(t, i) +
    rowTail(i) +
    "</div>" +
    (i === more
      ? '<div class="dk-more">' + grp("Show", skyChecks(t, i), true) + colorField(t, i) + whenField(t, i) + "</div>"
      : "") +
    "</div>"
  );
}
/* Sunrise and sunset, and the moon's phase, on clock and weather tiles where there is room. */
function skyChecks(t, i) {
  const box = (k, label, hint) =>
    '<label class="check-row standalone" title="' +
    hint +
    '"><input type="checkbox" data-sky="' +
    i +
    '" data-sk="' +
    k +
    '"' +
    (t[k] ? " checked" : "") +
    '><span class="check-box"></span><span class="check-text"><strong>' +
    label +
    "</strong></span></label>";
  return (
    box(
      "sun",
      "Sunrise and sunset",
      "Sunrise and sunset of the day at the deck's weather place (the Weather card). Small tiles leave them out.",
    ) +
    box(
      "moon",
      "Moon phase",
      t.type === "clock"
        ? "The moon as it is tonight, after the date. Left out when the date is."
        : "The moon as it is tonight and how much of it is lit. Small tiles leave it out.",
    )
  );
}
function wxField(t, i) {
  return grp(
    "Weather",
    '<div class="field wide"><label class="field-label">Place</label><div class="dk-row"><span>' +
      esc(wxPlace()) +
      '</span><button type="button" class="btn" data-wxgo>Weather place</button></div></div>' +
      '<label class="check-row standalone" title="The icons move: sun rays, drifting clouds, falling rain and snow."><input type="checkbox" id="dkWxAnim"' +
      (t.animate === false ? "" : " checked") +
      '><span class="check-box"></span><span class="check-text"><strong>Animated icons</strong></span></label>' +
      skyChecks(t, i) +
      [
        ["feels", "Feels like"],
        ["humidity", "Humidity"],
        ["wind", "Wind"],
      ]
        .map(
          ([k, label]) =>
            '<label class="check-row standalone" title="Shown beside the temperature where there is room. When not every line fits, sunrise and sunset, the moon, feels like and wind are kept first."><input type="checkbox" data-wxe="' +
            k +
            '"' +
            (t[k] === false ? "" : " checked") +
            '><span class="check-box"></span><span class="check-text"><strong>' +
            label +
            "</strong></span></label>",
        )
        .join("") +
      '<div class="field">' +
      lbl("Forecast days", "How many of the next days the forecast shows. Fewer days get larger text and icons.") +
      '<select id="dkWxDays">' +
      opt("", "As many as fit", !t.days) +
      [2, 3, 4, 5, 6].map((n) => opt(String(n), n + " days", t.days === n)).join("") +
      '</select></div><div class="field">' +
      lbl(
        "Days and hours",
        "A tap on the tile flips between the next days and the next hours. It can flip back to this tile's view after a while, or keep turning by itself.",
      ) +
      '<select id="dkWxFlip">' +
      opt("", "Flip on a tap", !t.flipBack && !t.flipEvery) +
      /* A hand-set time joins the list, so the select shows what the tile does. */
      [...new Set([10, 30, 60, t.flipEvery ? 0 : t.flipBack || 0])]
        .filter(Boolean)
        .map((s) => opt("b" + s, "Back after " + s + " s", !t.flipEvery && t.flipBack === s))
        .join("") +
      [...new Set([10, 30, 60, t.flipEvery || 0])]
        .filter(Boolean)
        .map((s) => opt("e" + s, "Turn every " + s + " s", t.flipEvery === s))
        .join("") +
      '</select></div><div class="field">' +
      lbl(
        "Forecast layout",
        "Rows put each day on its own line, with a bar from its low to its high where there is room. Columns put the days side by side. Auto picks rows on narrow or very tall tiles and columns on the rest.",
      ) +
      '<select id="dkWxLayout">' +
      opt("", "Auto", !t.layout) +
      opt("rows", "Rows", t.layout === "rows") +
      opt("columns", "Columns", t.layout === "columns") +
      "</select></div>" +
      '<label class="check-row standalone" title="The day\'s high and low on one line (5\u00B0/0\u00B0) under each day, so the icons get the freed line. Columns too narrow for it keep them one under the other."><input type="checkbox" id="dkWxHiLo"' +
      (t.hiLo === "inline" ? " checked" : "") +
      '><span class="check-box"></span><span class="check-text"><strong>High / low on one line</strong></span></label>',
    true,
  );
}
function weatherRow(t, i) {
  const fc = t.forecast || "days";
  return (
    '<div class="dk-tile' +
    (i === sel ? " sel" : "") +
    '"><div class="dk-ic" style="background:' +
    (t.color || "#4FA3FF") +
    '">\u00B0</div><div class="dk-tmain"><b>Weather</b><div class="dk-tsub">' +
    esc(wxPlace()) +
    "</div></div>" +
    '<div class="dk-tact"><select data-wf="' +
    i +
    '" style="width:auto" title="Shown when the tile has room; a tap on the tile flips days and hours">' +
    opt("days", "Next days", fc === "days") +
    opt("hours", "Next hours", fc === "hours") +
    opt("none", "No forecast", fc === "none") +
    "</select>" +
    sizeSel(t, i) +
    rowTail(i) +
    "</div>" +
    (i === more ? '<div class="dk-more">' + wxField(t, i) + colorField(t, i) + whenField(t, i) + "</div>" : "") +
    "</div>"
  );
}
/* Audio visualizer: spectrum bars or a scope, fed by the companion's audio stream. */
/* AI Agent tile: a tap starts or ends a conversation (AI Agent page). */
function agentRow(t, i) {
  const cp = iconCp(t.icon) || iconCp("mdi:robot-outline");
  return (
    '<div class="dk-tile' +
    (i === sel ? " sel" : "") +
    '">' +
    icBtn(t, i, cp, t.color || "#B388FF", "AI", t.icon || "automatic: follows the conversation") +
    '<div class="dk-tmain"><input type="text" data-l="' +
    i +
    '" value="' +
    esc(t.label === "" ? " " : t.label || "") +
    '" placeholder="AI Agent"><div class="dk-tsub">Tap to talk, tap again to end the conversation</div></div>' +
    '<div class="dk-tact">' +
    sizeSel(t, i) +
    rowTail(i) +
    "</div>" +
    (i === more ? '<div class="dk-more">' + colorField(t, i) + whenField(t, i) + "</div>" : "") +
    "</div>"
  );
}
function vizRow(t, i) {
  const scope = t.style === "scope";
  return (
    '<div class="dk-tile' +
    (i === sel ? " sel" : "") +
    '"><div class="dk-ic" style="background:' +
    (t.color || "#7DB5FF") +
    '">' +
    (scope ? "~" : "EQ") +
    '</div><div class="dk-tmain"><b>' +
    (scope ? "Oscilloscope" : "Visualizer") +
    '</b><div class="dk-tsub">What the PC plays (needs audio streaming in the companion)</div></div>' +
    '<div class="dk-tact"><select data-vs="' +
    i +
    '" style="width:auto">' +
    opt("bars", "Bars", !scope) +
    opt("scope", "Scope", scope) +
    "</select>" +
    sizeSel(t, i) +
    rowTail(i) +
    "</div>" +
    (i === more ? '<div class="dk-more">' + colorField(t, i) + whenField(t, i) + "</div>" : "") +
    "</div>"
  );
}
/* Now playing source: a PC (companion), a Home Assistant media player (#6),
   or auto: whichever of the two plays. */
function mediaSrcSel(t, i) {
  const cur = pcOf(t),
    auto = !!(t.entity && t.auto);
  let o = pcs.length
    ? pcs
        .map((x) => opt("pc:" + x.id, "PC: " + x.name + (x.online ? "" : " (offline)"), !t.entity && cur === x))
        .join("")
    : opt("pc:", "PC (companion)", !t.entity);
  if (!t.entity && t.pc && !cur) o += opt("pc:" + t.pc, "Unknown PC", true);
  o += opt("ha", "Home Assistant player", !!t.entity && !auto);
  o += pcs.length
    ? pcs.map((x) => opt("auto:" + x.id, "Auto: PC " + x.name + " or HA player", auto && cur === x)).join("")
    : opt("auto:", "Auto: PC or HA player", auto);
  if (auto && t.pc && !cur) o += opt("auto:" + t.pc, "Auto: unknown PC or HA player", true);
  return (
    '<select data-ms="' +
    i +
    '">' +
    o +
    "</select>" +
    (t.entity
      ? '<button type="button" class="btn" data-e="' +
        i +
        '">' +
        esc((entMap[t.entity] || {}).name || t.entity) +
        "</button>"
      : "")
  );
}
/* A BluOS player (Bluesound, NAD) behind the HA player: its queue, shuffle,
   repeat and love/ban come straight from it. */
function bluosField(t, i) {
  if (!t.entity) return "";
  let h =
    '<div class="field">' +
    lbl(
      "BluOS player",
      "Address of a Bluesound or other BluOS player, for example 192.168.0.64. The cover opens the player card; with this address it also shows the play queue, shuffle, repeat and love/ban.",
    ) +
    '<input type="text" data-bl="' +
    i +
    '" value="' +
    esc(t.bluos || "") +
    '" placeholder="192.168.0.64" spellcheck="false"></div>';
  if (t.bluos)
    h +=
      '<div class="field">' +
      lbl(
        "Knob on this tile",
        "Browse the queue: turning a knob that follows this tile opens the player card and moves through the queue, a press plays the track. While the card is open the first knob browses and the second sets the volume.",
      ) +
      '<select data-bk="' +
      i +
      '">' +
      opt("", "Volume", t.knob !== "tracks") +
      opt("tracks", "Browse the queue", t.knob === "tracks") +
      "</select></div>";
  return grp("BluOS", h);
}
function mediaRow(t, i) {
  return (
    '<div class="dk-tile' +
    (i === sel ? " sel" : "") +
    '"><div class="dk-ic" style="background:' +
    (t.color || "#E6E8EC") +
    '">' +
    (t.entity ? (t.auto ? "A" : "HA") : "PC") +
    '</div><div class="dk-tmain"><b>Now playing</b><div class="dk-tsub">' +
    (t.entity
      ? t.auto
        ? "The PC or " + esc(t.entity) + ", whichever plays (the PC when both do)"
        : "Track and playback controls from " + esc(t.entity)
      : "Cover, track and playback controls") +
    "</div></div>" +
    '<div class="dk-tact">' +
    mediaSrcSel(t, i) +
    sizeSel(t, i) +
    rowTail(i) +
    "</div>" +
    (i === more
      ? '<div class="dk-more">' +
        colorField(t, i) +
        bluosField(t, i) +
        whenField(t, i) +
        (t.entity ? attentionField(t, i) + progressField(t, i) : "") +
        "</div>"
      : "") +
    "</div>"
  );
}
/* Media, clock, sky, visualizer and weather tile fields. */
function bindRowFields(v) {
  const { el, p } = v;
  el.querySelectorAll("[data-ms]").forEach(
    (x) =>
      (x.onchange = () => {
        const i = +x.dataset.ms,
          t = p.tiles[i];
        if (x.value === "ha" && t.entity) {
          delete t.auto;
          delete t.pc;
          edited();
          return;
        }
        if (x.value.startsWith("auto:")) {
          if (t.entity) t.auto = true; // else the picker sets it with the player
          if (x.value.length > 5) t.pc = x.value.slice(5);
          else delete t.pc;
          edited();
          if (!t.entity) openPicker(i, true);
          return;
        }
        if (x.value === "ha") {
          delete t.auto;
          renderPage(); // the select shows the old source until a player is picked
          openPicker(i);
          return;
        }
        delete t.entity;
        delete t.attention;
        delete t.progress;
        delete t.ringColor;
        delete t.auto;
        if (x.value.length > 3) t.pc = x.value.slice(3);
        else delete t.pc;
        edited();
      }),
  );
  el.querySelectorAll("[data-bl]").forEach(
    (x) =>
      (x.onchange = () => {
        const t = p.tiles[+x.dataset.bl],
          v = x.value.trim();
        if (v) t.bluos = v;
        else {
          delete t.bluos;
          delete t.knob;
        }
        edited();
      }),
  );
  el.querySelectorAll("[data-bk]").forEach(
    (x) =>
      (x.onchange = () => {
        const t = p.tiles[+x.dataset.bk];
        if (x.value) t.knob = x.value;
        else delete t.knob;
        setDirty(true);
      }),
  );
  el.querySelectorAll("[data-sky]").forEach(
    (x) =>
      (x.onchange = () => {
        const t = p.tiles[+x.dataset.sky];
        if (x.checked) t[x.dataset.sk] = true;
        else delete t[x.dataset.sk];
        setDirty(true);
      }),
  );
  el.querySelectorAll("[data-cd]").forEach(
    (x) =>
      (x.onchange = () => {
        const t = p.tiles[+x.dataset.cd];
        if (x.value === "always") t.date = "always";
        else delete t.date;
        edited();
      }),
  );
  el.querySelectorAll("[data-cl]").forEach(
    (x) =>
      (x.onchange = () => {
        const t = p.tiles[+x.dataset.cl];
        delete t.style;
        delete t.ring;
        if (x.value) t.style = x.value === "orbit-tick" ? "orbit" : x.value;
        if (x.value === "orbit-tick") t.ring = "tick";
        if (t.style !== "orbit") delete t.chartColor;
        edited();
      }),
  );
  el.querySelectorAll("[data-vs]").forEach(
    (x) =>
      (x.onchange = () => {
        const t = p.tiles[+x.dataset.vs];
        if (x.value === "scope") t.style = "scope";
        else delete t.style;
        edited();
      }),
  );
  el.querySelectorAll("[data-wf]").forEach(
    (x) =>
      (x.onchange = () => {
        const t = p.tiles[+x.dataset.wf];
        if (x.value === "days") delete t.forecast;
        else t.forecast = x.value;
        edited();
      }),
  );
  el.querySelectorAll("[data-wxgo]").forEach((x) => (x.onclick = showWeatherCard));
  if ($("dkWxAnim")) {
    const t = p.tiles[more];
    $("dkWxAnim").onchange = () => {
      if ($("dkWxAnim").checked) delete t.animate;
      else t.animate = false;
      setDirty(true);
    };
    el.querySelectorAll("[data-wxe]").forEach(
      (x) =>
        (x.onchange = () => {
          if (x.checked) delete t[x.dataset.wxe];
          else t[x.dataset.wxe] = false;
          setDirty(true);
        }),
    );
    $("dkWxHiLo").onchange = () => {
      if ($("dkWxHiLo").checked) t.hiLo = "inline";
      else delete t.hiLo;
      setDirty(true);
    };
    $("dkWxLayout").onchange = () => {
      const v = $("dkWxLayout").value;
      if (v) t.layout = v;
      else delete t.layout;
      setDirty(true);
    };
    $("dkWxDays").onchange = () => {
      const n = +$("dkWxDays").value;
      if (n) t.days = n;
      else delete t.days;
      setDirty(true);
    };
    $("dkWxFlip").onchange = () => {
      const v = $("dkWxFlip").value;
      delete t.flipBack;
      delete t.flipEvery;
      if (v) t[v[0] === "b" ? "flipBack" : "flipEvery"] = +v.slice(1);
      setDirty(true);
    };
  }
}
