// The group bar: settings and actions for several selected tiles at once. A value the tiles
// do not share shows as Auto with "Mixed" beside it.
/* Orientations where tiles ts (those shown) cannot share a frame: the deck hides it there. */
function frameMiss(p, ts) {
  const ks = ts.filter((t) => !hidT(t)).map((t) => p.tiles.indexOf(t)),
    keep = ori,
    miss = [];
  if (ks.length < 2) return miss;
  for (const o of ["landscape", "portrait"]) {
    ori = o;
    if (!frameBox(layout(p), ks)) miss.push(o);
  }
  ori = keep;
  return miss;
}
/* Keys printer tiles have no option for: the group bar leaves them out. */
const NO_PRN = ["color", "textColor"];
function groupTiles(k) {
  return [...msel].filter((t) => !(t.type === "printer" && NO_PRN.includes(k)));
}
function groupBar(p, ps, at) {
  const ts = [...msel],
    of = (k) => ts.filter((t) => !(t.type === "printer" && NO_PRN.includes(k))),
    mixed = (k) => of(k).some((t, _, l) => t[k] !== l[0][k]),
    nPrn = ts.filter((t) => t.type === "printer").length,
    onlyPrn = nPrn === ts.length,
    /* Stays put for the whole selection, so it does not shift the layout as values change. */
    prnNote = (what) =>
      nPrn && !onlyPrn
        ? '<div class="field wide"><span class="dk-warn" style="margin:0">' +
          what +
          (nPrn === 1 ? " the printer tile." : " the " + nPrn + " printer tiles.") +
          "</span></div>"
        : "",
    f = {},
    fid = ts[0].frame;
  gframe = (fid && isSel(frameMates(p, ts[0])) && (p.frames || []).find((x) => x.id === fid)) || null;
  const can =
      !!gframe ||
      !!frameBox(
        at,
        ts.map((t) => p.tiles.indexOf(t)),
      ),
    full = !gframe && (p.frames || []).length >= 8,
    miss = ts.length > 1 && can && !full ? frameMiss(p, gframe ? p.tiles.filter((t) => t.frame === fid) : ts) : [],
    missNote = miss.length
      ? '<br><span class="dk-warn" style="margin:0">Not shown in ' +
        miss.join(" or ") +
        ": there these tiles do not touch or another tile sits between them.</span>"
      : "";
  ["bgColor", "opacity", "clear", "color", "textColor"].forEach((k) => {
    const l = of(k);
    if (l.length && !mixed(k) && l[0][k] !== undefined) f[k] = l[0][k];
  });
  const mx = (k) => (mixed(k) ? "Mixed" : ""),
    w0 = ts[0].when,
    k0 = whenKind(w0),
    wsame = ts.every((t) => whenKey(t.when) === whenKey(w0)),
    whens = whenOpts(wsame ? k0 : null, {
      noPc: ts.every((t) => t.type === "printer"),
      printer: prnOn() && (deck.printers || []).length > 0,
    });
  let h =
    '<div class="dk-tile sel dk-gbar"><div class="dk-tmain"><b>' +
    ts.length +
    (ts.length === 1 ? " tile" : " tiles") +
    ' selected</b><div class="dk-tsub">' +
    (gnote
      ? '<span class="dk-warn" style="margin:0">' + esc(gnote) + "</span>"
      : "Changes here apply to all of them.") +
    '</div></div><div class="dk-tact">';
  /* One section open at a time; gtab stays across renders. */
  const tabs = [["style", "Style"]];
  if (ts.length > 1 || gframe) tabs.push(["frame", "Frame"]);
  tabs.push(["show", "Show"]);
  if (ps.length > 1) tabs.push(["page", "Move / copy"]);
  if (!tabs.some((x) => x[0] === gtab)) gtab = "";
  h +=
    tabs
      .map(
        (x) =>
          '<button type="button" class="btn' +
          (gtab === x[0] ? " on" : "") +
          '" data-gt="' +
          x[0] +
          '" aria-expanded="' +
          (gtab === x[0]) +
          '">' +
          x[1] +
          "</button>",
      )
      .join("") +
    '<button type="button" class="btn btn-danger" id="dkGDel">Delete</button><button type="button" class="btn" id="dkGClr">Deselect</button></div>';
  if (!gtab) return h + "</div>";
  h += '<div class="dk-more">';
  if (gtab === "frame" && ts.length > 1)
    h +=
      '<div class="field wide"><label class="check-row standalone"><input type="checkbox" id="dkGFrame"' +
      (gframe ? " checked" : "") +
      (can && !full ? "" : " disabled") +
      '><span class="check-box"></span><span class="check-text"><strong>Frame</strong><span class="ct-hint">' +
      (full
        ? "A page holds at most 8 frames."
        : can
          ? "One card behind these tiles, which then lose their own background. A tap on one of them in the grid selects the frame, a second tap the tile."
          : "Only for tiles that touch each other with no other tile between them.") +
      missNote +
      "</span></span></label></div>";
  /* With a frame, Background and Opacity are the frame's: its tiles have none of their own. */
  const [bo, bk] = gframe ? [gframe, "f"] : [f, "m"];
  if (gtab === "style")
    h += grp(
      "Colours",
      colRow(
        bo,
        bk,
        "bgColor",
        gframe ? "Frame background" : "Background",
        themeBg(),
        "The " +
          (gframe ? "frame" : "tile") +
          " background; in Glass the tint of its glass, not used with No glass. Auto uses the theme.",
        {
          sw: ["#1A1D23", "#0B0E13", "#FFFFFF"].concat(SW),
          warn: gframe ? "" : mx("bgColor"),
          off: clearOn(bo),
        },
      ) +
        opRow(
          bo,
          bk,
          "opacity",
          gframe ? "Frame opacity" : "Opacity",
          "glassTint",
          10,
          "Glass only: how much of the background colour covers the picture. Auto = Glass look.",
        ) +
        (onlyPrn
          ? ""
          : colRow(
              f,
              "m",
              "color",
              "Accent colour",
              "#7DB5FF",
              "Each tile's accent (icon, metric name). Auto picks it per tile.",
              {
                warn: mx("color"),
              },
            ) +
            colRow(f, "m", "textColor", "Text colour", "#E6E8EC", "Auto uses the theme text colour.", {
              sw: TXT.concat(SW),
              warn: mx("textColor") || readHint(f.textColor),
            }) +
            prnNote("Accent and text colour are not set on")),
      true,
    );
  const sts = ts.filter(stateTile),
    hid = sts.filter((t) => t.stateText === "hide").length;
  if (gtab === "style" && sts.length)
    h += grp("Text", stateTextField('id="dkGStx"', !hid ? "" : hid === sts.length ? "hide" : "mixed"));
  if (gtab === "frame" && gframe)
    h += grp(
      "Dividers",
      '<div class="field">' +
        lbl("Dividers", "A thin line between the tiles in the frame where they touch.") +
        '<select id="dkGDiv">' +
        [
          ["", "Off"],
          ["short", "Short"],
          ["full", "Full"],
        ]
          .map((o) => opt(o[0], o[1], (gframe.dividers || "") === o[0]))
          .join("") +
        "</select></div>" +
        (gframe.dividers
          ? '<div class="field">' +
            lbl("Direction") +
            '<select id="dkGDivA">' +
            [
              ["", "Both"],
              ["cols", "Between columns only"],
              ["rows", "Between rows only"],
            ]
              .map((o) => opt(o[0], o[1], (gframe.dividerAxis || "") === o[0]))
              .join("") +
            "</select></div>" +
            '<div class="field">' +
            lbl("Thickness") +
            '<select id="dkGDivW">' +
            [1, 2, 3].map((n) => opt(String(n), n + " px", (gframe.dividerWidth || 1) === n)).join("") +
            "</select></div>"
          : "") +
        (gframe.dividers
          ? colRow(gframe, "f", "dividerColor", "Divider colour", themeText(), "Auto: the theme text colour.", {
              sw: TXT.concat(SW),
            }) +
            opRow(
              gframe,
              "f",
              "dividerOpacity",
              "Divider opacity",
              "",
              gframe.dividerColor ? 100 : 15,
              "Auto: 15 % with the auto colour, else 100 %.",
            )
          : ""),
    );
  if (gtab === "frame" && gframe)
    h += grp(
      "Outline",
      '<div class="field">' +
        lbl("Outline", "A line round the whole frame.") +
        '<select id="dkGOut">' +
        [0, 1, 2].map((n) => opt(String(n), n ? n + " px" : "Off", (gframe.outline || 0) === n)).join("") +
        "</select></div>" +
        (gframe.outline
          ? colRow(gframe, "f", "outlineColor", "Outline colour", themeText(), "Auto: the theme text colour.", {
              sw: TXT.concat(SW),
            }) +
            opRow(
              gframe,
              "f",
              "outlineOpacity",
              "Outline opacity",
              "",
              gframe.outlineColor ? 100 : 25,
              "Auto: 25 % with the auto colour, else 100 %.",
            )
          : ""),
    );
  if (gtab === "show")
    h += grp(
      "Visibility",
      '<div class="field">' +
        lbl("Show", "Sets the same condition on every selected tile.") +
        '<select id="dkGWhen">' +
        (wsame ? "" : '<option value="?" selected disabled>Mixed</option>') +
        whens.map((o) => opt(o[0], o[1], wsame && o[0] === k0)).join("") +
        "</select></div>" +
        (wsame && k0 === "printer" ? prnWhenHtml(w0, "g") : "") +
        (wsame && k0 === "entity" ? entWhenHtml(w0, "g") : "") +
        prnNote("PC, sound and music conditions are not set on"),
    );
  if (gtab === "page")
    h += grp(
      "Page",
      '<div class="field wide">' +
        lbl(
          "Move or copy to",
          "The tiles keep their arrangement, at the same place when it is free there, otherwise at the first place where they all fit. If there is no such place they go wherever there is room.",
        ) +
        '<div class="dk-row"><select id="dkGPg" style="width:auto">' +
        ps.map((q, i) => (i === cur ? "" : opt(String(i), q.name || q.id, false))).join("") +
        '</select><button type="button" class="btn" id="dkGMv">Move</button><button type="button" class="btn" id="dkGCp">Copy</button></div></div>',
      true,
    );
  return h + "</div></div>";
}
/* Move or copy the selected tiles to page q, keeping their arrangement in each
 orientation where it fits there; where it does not they lose their cells and flow. */
function groupTo(p, q, copy) {
  const ts = p.tiles.filter((t) => msel.has(t)),
    keep = ori,
    plan = {};
  for (const o of ["landscape", "portrait"]) {
    ori = o;
    plan[o] = null;
    const as = layout(p),
      aq = layout(q),
      [gc, gr] = grid(q),
      c = gc * 2,
      r = gr * 2,
      rs = ts.map((t) => as[p.tiles.indexOf(t)]);
    if (rs.some((a) => !a)) continue;
    const x0 = Math.min(...rs.map((a) => a.x)),
      y0 = Math.min(...rs.map((a) => a.y)),
      fitAt = (x, y) => rs.every((a) => free(aq, -1, { x: a.x - x0 + x, y: a.y - y0 + y, w: a.w, h: a.h }, c, r));
    let spot = fitAt(x0, y0) ? [x0, y0] : null;
    for (let y = 0; y < r && !spot; y++) for (let x = 0; x < c && !spot; x++) if (fitAt(x, y)) spot = [x, y];
    if (!spot) continue;
    pinAll(q, aq);
    plan[o] = rs.map((a) => cell(a.x - x0 + spot[0], a.y - y0 + spot[1], a.w, a.h));
  }
  ori = keep;
  /* Their frames go along under ids free on q. */
  const fmap = {};
  ts.forEach((t) => {
    const f = t.frame && !fmap[t.frame] && (p.frames || []).find((x) => x.id === t.frame);
    if (!f) return;
    let n = 1;
    while ((q.frames || []).some((x) => x.id === "f" + n)) n++;
    fmap[t.frame] = "f" + n;
    q.frames = (q.frames || []).concat([Object.assign({}, f, { id: "f" + n })]);
  });
  const out = ts.map((t0, j) => {
    const t = copy ? JSON.parse(JSON.stringify(t0)) : t0;
    if (t.frame) t.frame = fmap[t.frame];
    t.pos = t.pos || {};
    for (const o of ["landscape", "portrait"]) {
      if (plan[o]) t.pos[o] = plan[o][j];
      else if (t.pos[o]) {
        delete t.pos[o].x;
        delete t.pos[o].y;
        if (!Object.keys(t.pos[o]).length) delete t.pos[o];
      }
    }
    if (!Object.keys(t.pos).length) delete t.pos;
    if (t.id) {
      let id = t.id,
        n = 2;
      while (q.tiles.some((x) => x.id === id)) id = t.id + "_" + n++;
      t.id = id;
    }
    q.tiles.push(t);
    return t;
  });
  if (!copy) p.tiles = p.tiles.filter((t) => !msel.has(t));
  pruneFrames(p);
  pruneFrames(q);
  msel.clear();
  out.forEach((t) => msel.add(t));
  return !!plan[ori];
}
/* The group bar's sections and actions. */
function bindGroupBar(v) {
  const { ps, el, p } = v;
  if (msel.size) {
    if ($("dkGStx"))
      $("dkGStx").onchange = (e) => {
        [...msel].filter(stateTile).forEach((t) => setStateText(t, e.target.value));
        edited();
      };
    $("dkGClr").onclick = () => {
      msel.clear();
      selectMode = false;
      renderPage();
    };
    el.querySelectorAll("[data-gt]").forEach(
      (b) =>
        (b.onclick = () => {
          gtab = gtab === b.dataset.gt ? "" : b.dataset.gt;
          renderPage();
        }),
    );
    if ($("dkGFrame"))
      $("dkGFrame").onchange = (e) => {
        if (e.target.checked) {
          let n = 1;
          while ((p.frames || []).some((f) => f.id === "f" + n)) n++;
          p.frames = (p.frames || []).concat([{ id: "f" + n }]);
          msel.forEach((t) => (t.frame = "f" + n));
        } else msel.forEach((t) => delete t.frame);
        pruneFrames(p);
        edited();
      };
    if ($("dkGDivA"))
      $("dkGDivA").onchange = (e) => {
        if (e.target.value) gframe.dividerAxis = e.target.value;
        else delete gframe.dividerAxis;
        edited();
      };
    if ($("dkGOut"))
      $("dkGOut").onchange = (e) => {
        if (+e.target.value) gframe.outline = +e.target.value;
        else {
          delete gframe.outline;
          delete gframe.outlineColor;
          delete gframe.outlineOpacity;
        }
        edited();
      };
    if ($("dkGDivW"))
      $("dkGDivW").onchange = (e) => {
        if (+e.target.value > 1) gframe.dividerWidth = +e.target.value;
        else delete gframe.dividerWidth;
        edited();
      };
    if ($("dkGDiv"))
      $("dkGDiv").onchange = (e) => {
        if (e.target.value) gframe.dividers = e.target.value;
        else {
          delete gframe.dividers;
          delete gframe.dividerColor;
          delete gframe.dividerWidth;
          delete gframe.dividerOpacity;
          delete gframe.dividerAxis;
        }
        edited();
      };
    /* A newly hidden tile would drop out of the selection: the preview switches to show it. */
    if ($("dkGWhen"))
      $("dkGWhen").onchange = (e) => {
        const v = e.target.value,
          ids = new Set([...msel].filter((t) => t.type === "printer").map((t) => t.printer)),
          prn = ids.size === 1 ? [...ids][0] : "",
          ents = new Set([...msel].map((t) => t.entity)),
          ent = ents.size === 1 && domainOf([...ents][0]) ? [...ents][0] : "";
        msel.forEach((t) => {
          if (t.type === "printer" && PC_WHEN.test(v)) return;
          if (v) t.when = newWhen(v, ent, prn);
          else delete t.when;
          const w = whenOf(t);
          if (w) pv[w.k] = !w.neg;
        });
        edited();
      };
    const toPage = (copy) => {
      const q = ps[+$("dkGPg").value];
      if (!q || !tileRoom(q, q === p && !copy ? 0 : msel.size)) return;
      gnote = groupTo(p, q, copy) ? "" : "They did not fit together on " + (q.name || q.id) + "; move them into place.";
      cur = ps.indexOf(q);
      deselect();
      setDirty(true);
      render();
      gnote = "";
    };
    if ($("dkGMv")) {
      $("dkGMv").onclick = () => toPage(false);
      $("dkGCp").onclick = () => toPage(true);
    }
    $("dkGDel").onclick = () => {
      p.tiles = p.tiles.filter((t) => !msel.has(t));
      pruneFrames(p);
      msel.clear();
      selectMode = false;
      deselect();
      edited();
    };
  }
}
