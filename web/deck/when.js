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
const entWhenHtml = (w, key) => {
  const s = String(w.state || ""),
    n = s[0] === "!";
  return (
    '<div class="field">' +
    lbl("Entity") +
    '<input type="text" data-we="' +
    key +
    '" value="' +
    esc(w.entity || "") +
    '" placeholder="switch.pc_power" spellcheck="false"></div>' +
    '<div class="field">' +
    lbl("State") +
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
    ([v]) =>
      v === cur ||
      (v === "button" ? page : v === "printer" ? printer : !(noPc && PC_WHEN.test(v))),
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
