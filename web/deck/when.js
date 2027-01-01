// Conditions ("when"): when a tile or page shows, the Preview as if bar and the Visibility fields.
/* "when" on a printer: key = tile index, "p" for the page or "g" for the selected tiles. */
const whenKind = (w) => (!w ? "" : typeof w === "string" ? w : w.printer !== undefined ? "printer" : "entity");
const prnWhenHtml = (w, key) =>
  '<div class="field">' +
  lbl("Printer") +
  '<select data-wpr="' +
  key +
  '">' +
  (deck.printers || []).map((x) => opt(x.id, x.name || x.id, x.id === w.printer)).join("") +
  ((deck.printers || []).length > 1 || w.printer === "*" ? opt("*", "Any printer", w.printer === "*") : "") +
  "</select></div>" +
  '<div class="field">' +
  lbl("While it") +
  '<div class="dk-row"><select data-wpst="' +
  key +
  '" style="width:auto">' +
  opt("on", "is on", w.state !== "printing") +
  opt("printing", "prints", w.state === "printing") +
  "</select>" +
  (w.state === "printing"
    ? '<span class="dk-tsub" style="margin:0 6px">+</span><input type="number" min="0" max="1440" data-wpi="' +
      key +
      '" value="' +
      (w.idle | 0) +
      '" style="width:80px"><span class="dk-tsub" style="margin:0 0 0 6px">min after</span>'
    : "") +
  "</div></div>";
/* "when" on an entity: key = tile index or "g" for the selected tiles. */
/* pick = the tile's index: with a Pick button. */
const entWhenHtml = (w, key, pick) => {
  const s = String(w.state || ""),
    n = s[0] === "!",
    now = haVal(w.entity);
  return (
    '<div class="field">' +
    lbl("Entity") +
    (pick == null ? "" : '<div class="dk-row" style="flex-wrap:nowrap">') +
    '<input type="text"' +
    (pick == null ? "" : ' style="min-width:0"') +
    ' data-we="' +
    key +
    '" value="' +
    esc(w.entity || "") +
    '" placeholder="switch.pc_power" spellcheck="false">' +
    (pick == null ? "" : '<button type="button" class="btn" data-wep="' + pick + '">Pick</button></div>') +
    "</div>" +
    '<div class="field">' +
    lbl("State", "As Home Assistant reports it (on, off, home, playing...)." + (now ? " Now: " + now.s : "")) +
    '<div class="dk-row"><select data-wn="' +
    key +
    '" style="width:auto">' +
    opt("", "is", !n) +
    opt("!", "is not", n) +
    '</select><input type="text" data-ws="' +
    key +
    '" value="' +
    esc(n ? s.slice(1) : s) +
    '" placeholder="on" spellcheck="false"></div></div>'
  );
};
/* Equal for equal conditions, whatever the order of their keys. */
const whenKey = (w) => (w && typeof w === "object" ? JSON.stringify(w, Object.keys(w).sort()) : w || "");
const onPrn = (x, id) => !!x.when && typeof x.when === "object" && x.when.printer === id;
/* Every "when" choice, for pages, tiles and the group bar. PC_WHEN ones need a PC or its
 audio: printer tiles leave them out unless already set. "button" is for pages only. */
const WHEN_OPTS = [
  ["", "Always"],
  ["pc-on", "Only while the PC is on"],
  ["pc-off", "Only while the PC is off"],
  ["sound-on", "Only while the PC plays sound"],
  ["sound-off", "Only while the PC is silent"],
  ["music-on", "Only while music plays"],
  ["music-off", "Only while no music plays"],
  ["entity", "Only while an entity is in a state"],
  ["printer", "Only while a printer is on or printing"],
  ["button", "Only when a Go to page tile opens it"],
];
const PC_WHEN = /^(pc|sound|music)-/;
const whenOpts = (cur, { page = false, noPc = false, printer = true } = {}) =>
  WHEN_OPTS.filter(
    ([v]) => v === cur || (v === "button" ? page : v === "printer" ? printer : !(noPc && PC_WHEN.test(v))),
  );
/* A new condition of kind v: entity / printer pick the given ones. Undefined = Always. */
const newWhen = (v, ent, prn) =>
  !v ? undefined : v === "entity" ? { entity: ent || "", state: "on" } : v === "printer" ? prnWhenNew(prn) : v;
const prnWhenNew = (id) => ({ printer: id || ((deck.printers || [])[0] || {}).id || "", state: "printing", idle: 30 });
/* A page can follow a condition too; "auto" slides to it when it appears. */
function pageWhenField(p) {
  const w = p.when,
    k = whenKind(w);
  let h =
    '<div class="grid-2"><div class="field"><label class="field-label">Page shown</label><select id="dkPWh">' +
    whenOpts(k, { page: true })
      .map((o) => opt(o[0], o[1], k === o[0]))
      .join("") +
    "</select></div>";
  if (k === "printer") h += prnWhenHtml(w, "p");
  if (k === "entity") h += entWhenHtml(w, "p");
  h += "</div>";
  if (k === "button")
    h +=
      '<p class="field-hint">Left out of the swipes and the page dots. A Go to page tile slides to it, and it goes again once you leave it.</p>';
  else if (k)
    h +=
      '<label class="check-row standalone"><input type="checkbox" id="dkPAuto"' +
      (p.auto ? " checked" : "") +
      '><span class="check-box"></span><span class="check-text"><strong>Switch to it when it appears</strong><span class="ct-hint">The deck slides to this page when the condition starts to hold (the PC counts as on with its first packet), and back to the page shown before when it stops. A page that goes away while shown always hands over to another page first.</span></span></label>';
  return h;
}
/* "when" tiles: k names the condition (a PC, or an entity and state), neg = shown while it is not met.
 pv holds the preview's answer per condition (default met); a tile it hides is laid out like an off one. */
let pv = {};
const whenOf = (t) => {
  const w = t.when;
  if (w === "pc-on" || w === "pc-off")
    return { k: "pc:" + ((isPcCmd(t) ? t.tap.pc : t.pc) || (pcs[0] || {}).id || ""), neg: w === "pc-off" };
  if (w === "sound-on" || w === "sound-off") return { k: "sound", neg: w === "sound-off" };
  if (w === "music-on" || w === "music-off") return { k: "music", neg: w === "music-off" };
  if (w && typeof w === "object" && w.printer !== undefined)
    return { k: "p:" + w.printer + (w.state === "printing" ? ":printing" : ""), neg: false };
  if (w && typeof w === "object") {
    const s = String(w.state || ""),
      n = s[0] === "!";
    return { k: "e:" + (w.entity || "") + "=" + (n ? s.slice(1) : s), neg: n };
  }
  return null;
};
const hidT = (t) => {
  if (offT(t)) return true;
  const c = whenOf(t);
  return !!c && (pv[c.k] !== false) === c.neg;
};
function whenBar(p) {
  const ks = [],
    here = new Set();
  pages().forEach((q) =>
    q.tiles.forEach((t) => {
      const c = whenOf(t);
      if (!c || offT(t)) return;
      if (!ks.includes(c.k)) ks.push(c.k);
      if (q === p) here.add(c.k);
    }),
  );
  if (!ks.length) return "";
  const name = (k) => {
    if (k.startsWith("pc:")) {
      const pc = pcs.find((x) => x.id === k.slice(3)) || (k === "pc:" && pcs[0]);
      return (pc ? pc.name : "PC") + " on";
    }
    if (k === "sound") return "PC sound";
    if (k === "music") return "Music";
    if (k.startsWith("p:")) {
      const [id, st] = k.slice(2).split(":"),
        pr = (deck.printers || []).find((x) => x.id === id);
      return (id === "*" ? "Any printer" : pr ? pr.name || pr.id : id) + (st ? " printing" : " on");
    }
    const [id, st] = k.slice(2).split("="),
      en = entMap[id];
    /* States such as BSH.Common.EnumType.OperationState.Run: the last word says it. */
    return ((en && en.name) || id) + ": " + (/^[\w.]*[A-Za-z]\.[A-Z]\w*$/.test(st) ? st.split(".").pop() : st);
  };
  return (
    '<div class="dk-row dk-asif"><span class="field-label" style="margin:0">Preview as if</span>' +
    ks
      .map((k) => {
        const on = pv[k] !== false;
        return (
          '<button type="button" class="chip page-tab' +
          (on ? " on" : "") +
          '" aria-pressed="' +
          on +
          '" data-pv="' +
          esc(k) +
          '" data-pvv="' +
          (on ? 0 : 1) +
          '" title="' +
          esc(here.has(k) ? k.slice(2) : "No tile on this page depends on it") +
          '"' +
          (here.has(k) ? "" : " disabled") +
          ">" +
          esc(name(k)) +
          "</button>"
        );
      })
      .join("") +
    "</div>"
  );
}
function whenField(t, i) {
  const w = t.when,
    k = whenKind(w);
  const hint = !k
    ? ""
    : (k === "entity"
        ? "The state as Home Assistant reports it (on, off, home, playing...). Hidden until it is known."
        : k === "printer"
          ? "On = the printer is powered and reports. Prints = a job runs, and for the minutes after it ends (0 = only during the job)."
          : k.startsWith("sound")
            ? "Needs the companion's Audio visualizer switch. Sound counts after 2 s, silence after 30 s."
            : k.startsWith("music")
              ? "Music = the PC plays sound (companion Audio visualizer switch) or a Home Assistant player of a Now playing tile plays a stream (not one of its inputs). Silence counts after 30 s."
              : "The PC counts as off about a minute after its companion goes quiet.") +
      " Its cell is free otherwise: another tile with the opposite condition can take it. Switch the Preview above the grid to place it.";
  let h =
    '<div class="field">' +
    lbl("Show", hint) +
    '<select data-wh="' +
    i +
    '">' +
    whenOpts(k, { noPc: t.type === "printer" })
      .map((o) => opt(o[0], o[1], k === o[0]))
      .join("") +
    "</select></div>";
  if (k === "printer") h += prnWhenHtml(w, i);
  if (k === "entity") h += entWhenHtml(w, i);
  return grp("Visibility", h);
}
/* "attention": the tile glows once its entity has stayed in a state for "min" minutes. */
const attnState = (t) => ({ lock: "unlocked", cover: "open", media_player: "playing" })[domainOf(t.entity)] || "on";
function attentionField(t, i) {
  const a = t.attention,
    s = String((a && a.state) || ""),
    n = s[0] === "!";
  let h =
    '<div class="field">' +
    lbl(
      "Edge glow",
      "The edge of the tile glows softly every few seconds once the entity has stayed in a state for a time, for example a door left open. The time is counted by Home Assistant, so a restart of the device does not reset it. No sound, and a dark screen stays dark.",
    ) +
    '<select data-at="' +
    i +
    '">' +
    opt("", "Off", !a) +
    opt("on", "When it stays in a state", !!a) +
    "</select></div>";
  if (a)
    h +=
      '<div class="field">' +
      lbl("State", "The state as Home Assistant reports it (on, open, unlocked...).") +
      '<div class="dk-row" style="flex-wrap:nowrap"><select data-atn="' +
      i +
      '" style="width:auto">' +
      opt("", "is", !n) +
      opt("!", "is not", n) +
      '</select><input type="text" data-ats="' +
      i +
      '" value="' +
      esc(n ? s.slice(1) : s) +
      '" placeholder="' +
      attnState(t) +
      '" style="min-width:0" spellcheck="false"></div></div>' +
      '<div class="field">' +
      lbl("For") +
      '<div class="dk-row"><input type="number" min="0" max="1440" data-atm="' +
      i +
      '" value="' +
      (a.min | 0) +
      '" style="width:80px"><span class="dk-tsub" style="margin:0 0 0 6px">min</span></div></div>';
  return grp("Attention", h);
}
/* "progress": a ring round the tile, from its own entity or another one. */
const ringRow = (t, i, auto) =>
  colRow(
    t,
    i,
    "ringColor",
    "Ring colour",
    auto,
    t.type === "printer"
      ? "Orange while paused and red on an error."
      : "Auto follows Accent colour. Warn and critical levels of a sensor colour the ring too.",
  );
function progressField(t, i) {
  const g = t.progress,
    num = (k, label, def) =>
      '<div class="field">' +
      lbl(label, k === "min" ? "The value where the ring is empty." : "The value where the ring is full.") +
      '<input type="number" step="any" data-pgn="' +
      i +
      '" data-pgk="' +
      k +
      '" value="' +
      (g[k] == null ? "" : esc(String(g[k]))) +
      '" placeholder="' +
      def +
      '" style="width:100px"></div>';
  let h =
    '<div class="field">' +
    lbl(
      "Show",
      "A ring round the edge of the tile that fills with a value: a battery, a dishwasher's progress. No ring while the value is at the minimum or missing.",
    ) +
    '<select data-pg="' +
    i +
    '">' +
    opt("", "Off", !g) +
    opt("own", "This tile's value", !!g && g.entity === undefined) +
    opt("ent", "Another entity", !!g && g.entity !== undefined) +
    "</select></div>";
  if (g && g.entity !== undefined)
    h +=
      '<div class="field">' +
      lbl("Entity", "The sensor with the progress, for example in percent. The tile keeps showing its own entity.") +
      '<div class="dk-row" style="flex-wrap:nowrap"><input type="text" data-pge="' +
      i +
      '" value="' +
      esc(g.entity) +
      '" placeholder="sensor.dishwasher_progress" style="min-width:0" spellcheck="false"><button type="button" class="btn" data-pgp="' +
      i +
      '">Pick</button></div></div>';
  if (g) h += num("min", "Empty at", 0) + num("max", "Full at", 100) + ringRow(t, i, t.color || autoCol(t));
  return grp("Progress ring", h, true);
}
/* Visibility and Attention fields of tiles and pages. */
function bindConditions(v) {
  const { el, p } = v;
  el.querySelectorAll("[data-wh]").forEach(
    (x) =>
      (x.onchange = (e) => {
        const t = p.tiles[+x.dataset.wh],
          v = e.target.value;
        if (!v) delete t.when;
        else t.when = newWhen(v, domainOf(t.entity) ? t.entity : "", t.printer);
        edited();
      }),
  );
  /* Change the condition behind key ("s3" = tile 3's icon state); a selection stays shown in the preview, as in dkGWhen. */
  const whenEdit = (key, fn) => {
    if (key[0] === "s") {
      fn(p.tiles[+key.slice(1)].iconState);
      setDirty(true);
      return;
    }
    const ts = key === "g" ? [...msel] : [key === "p" ? p : p.tiles[+key]];
    ts.forEach((t) => {
      fn(t.when);
      const c = whenOf(t);
      if (key === "g") pv[c.k] = !c.neg;
    });
    setDirty(true);
  };
  el.querySelectorAll("[data-wpr]").forEach(
    (x) =>
      (x.onchange = (e) => {
        whenEdit(x.dataset.wpr, (w) => (w.printer = e.target.value));
        renderPage();
      }),
  );
  el.querySelectorAll("[data-wpst]").forEach(
    (x) =>
      (x.onchange = (e) => {
        whenEdit(x.dataset.wpst, (w) => {
          w.state = e.target.value;
          if (w.state === "printing") w.idle = w.idle === undefined ? 30 : w.idle;
          else delete w.idle;
        });
        renderPage();
      }),
  );
  el.querySelectorAll("[data-wpi]").forEach((x) => {
    x.oninput = (e) => {
      whenEdit(x.dataset.wpi, (w) => (w.idle = Math.max(0, Math.min(1440, parseInt(e.target.value, 10) || 0))));
    };
  });
  el.querySelectorAll("[data-we]").forEach((x) => {
    x.oninput = (e) => {
      whenEdit(x.dataset.we, (w) => (w.entity = e.target.value.trim()));
      showSummary(v);
    };
    x.onchange = () => renderPage();
  });
  el.querySelectorAll("[data-wep]").forEach(
    (x) => (x.onclick = () => openPicker(+x.dataset.wep, false, false, (t, id) => (t.iconState.entity = id))),
  );
  const attn = (sel, ev, fn) =>
    el.querySelectorAll("[" + sel + "]").forEach((x) => {
      x[ev] = (e) => {
        fn(p.tiles[+x.getAttribute(sel)], e.target.value, x.getAttribute(sel));
        setDirty(true);
        if (sel === "data-at") renderPage();
      };
    });
  /* From the fields, not the stored text: a typed "!" is no "is not". */
  const attnText = (t, i) => {
    const f = (k) => el.querySelector("[" + k + '="' + i + '"]').value;
    t.attention.state = f("data-atn") + f("data-ats").trim().replace(/^!+/, "");
  };
  attn("data-at", "onchange", (t, v) => {
    if (v) t.attention = { state: attnState(t), min: 10 };
    else delete t.attention;
  });
  attn("data-atn", "onchange", (t, v, i) => attnText(t, i));
  attn("data-ats", "oninput", (t, v, i) => attnText(t, i));
  attn("data-atm", "oninput", (t, v) => (t.attention.min = Math.max(0, Math.min(1440, parseInt(v, 10) || 0))));
  el.querySelectorAll("[data-pg]").forEach(
    (x) =>
      (x.onchange = () => {
        const t = p.tiles[+x.dataset.pg];
        if (!x.value) {
          delete t.progress;
          delete t.ringColor;
        } else {
          t.progress = Object.assign({}, t.progress);
          if (x.value === "ent") t.progress.entity = "";
          else delete t.progress.entity;
        }
        edited();
      }),
  );
  el.querySelectorAll("[data-pge]").forEach((x) => {
    x.oninput = () => {
      p.tiles[+x.dataset.pge].progress.entity = x.value.trim();
      setDirty(true);
    };
  });
  el.querySelectorAll("[data-pgp]").forEach(
    (x) => (x.onclick = () => openPicker(+x.dataset.pgp, false, false, (t, id) => (t.progress.entity = id))),
  );
  el.querySelectorAll("[data-pgn]").forEach((x) => {
    x.oninput = () => {
      const g = p.tiles[+x.dataset.pgn].progress,
        v = parseFloat(x.value);
      if (isNaN(v)) delete g[x.dataset.pgk];
      else g[x.dataset.pgk] = v;
      setDirty(true);
    };
  });
  const isNot = (w) => String(w.state || "")[0] === "!";
  el.querySelectorAll("[data-wn]").forEach(
    (x) =>
      (x.onchange = (e) => {
        whenEdit(x.dataset.wn, (w) => (w.state = e.target.value + String(w.state || "").slice(isNot(w) ? 1 : 0)));
        renderPage();
      }),
  );
  el.querySelectorAll("[data-ws]").forEach((x) => {
    x.oninput = (e) => {
      whenEdit(x.dataset.ws, (w) => (w.state = (isNot(w) ? "!" : "") + e.target.value.trim().replace(/^!+/, "")));
      showSummary(v);
    };
    x.onchange = () => renderPage();
  });
}
