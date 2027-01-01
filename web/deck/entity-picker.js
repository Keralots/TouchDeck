// The Home Assistant entity picker.
function setList(r) {
  ents = (r.entities || []).slice().sort((a, b) => (a.id < b.id ? -1 : a.id > b.id ? 1 : 0));
  entMap = {};
  ents.forEach((e) => (entMap[e.id] = e));
  $("dkListInfo").textContent = r.updated
    ? ents.length + " entities, list from " + new Date(r.updated * 1000).toLocaleString()
    : 'No list yet - press "Update from HA"';
}
async function loadEnts(refresh) {
  if (ents && !refresh) return;
  $("dkEnts").innerHTML =
    '<p class="dk-empty">' + (refresh ? "Fetching the entity list from Home Assistant..." : "Loading...") + "</p>";
  $("dkListUpdate").disabled = true;
  entsBusy = true;
  try {
    setList(await api("/api/ha/entities" + (refresh ? "?refresh=1" : "")));
    entsErr = "";
    lateRender();
  } catch (e) {
    entsErr = e.message;
    $("dkEnts").innerHTML =
      typedRow() + '<p class="dk-empty">' + esc(e.message) + "<br>Check the Home Assistant settings above.</p>";
    bindEnts();
    throw e;
  } finally {
    entsBusy = false;
    $("dkListUpdate").disabled = false;
  }
}
/* A full entity id typed in the search can be used without the list (#5). */
function typedRow() {
  const q = $("dkQ").value.trim().toLowerCase();
  if (!/^[a-z0-9_]+\.[a-z0-9_]+$/.test(q) || entMap[q]) return "";
  return (
    '<div class="dk-ent" data-id="' +
    esc(q) +
    '"><div><b>Use ' +
    esc(q) +
    "</b><small>not on the list from Home Assistant</small></div></div>"
  );
}
function bindEnts() {
  $("dkEnts")
    .querySelectorAll("[data-id]")
    .forEach((r) => (r.onclick = () => pick(r.dataset.id)));
}
$("dkListUpdate").onclick = async () => {
  try {
    await loadEnts(true);
    renderEnts();
  } catch (e) {}
};
function renderDomains() {
  $("dkDomains").innerHTML = DOMS.map(
    (d) => '<span class="chip' + (d[0] === dom ? " on" : "") + '" data-d="' + d[0] + '">' + d[1] + "</span>",
  ).join("");
  $("dkDomains")
    .querySelectorAll("[data-d]")
    .forEach(
      (c) =>
        (c.onclick = () => {
          dom = c.dataset.d;
          renderDomains();
          renderEnts();
        }),
    );
}
function renderEnts() {
  if (entsBusy) return;
  if (!ents || !ents.length) {
    $("dkEnts").innerHTML =
      typedRow() +
      '<p class="dk-empty">' +
      (entsErr
        ? esc(entsErr) + "<br>Check the Home Assistant settings above."
        : 'No entity list on the device yet. Press "Update from HA".') +
      "<br>Or type a full entity id, for example light.kitchen.</p>";
    bindEnts();
    return;
  }
  const q = $("dkQ").value.trim().toLowerCase();
  let list = ents.filter(
    (e) =>
      (!dom || domainOf(e.id) === dom) &&
      (!q || e.id.toLowerCase().includes(q) || (e.name || "").toLowerCase().includes(q)),
  );
  if (!dom && !q) {
    const pri = (e) => {
      const d = domainOf(e.id);
      return TOGGLE.includes(d) || ["scene", "script", "button", "input_button"].includes(d)
        ? 0
        : d === "sensor"
          ? 1
          : 2;
    };
    list = list.slice().sort((a, b) => pri(a) - pri(b));
  }
  const shown = list.slice(0, 250);
  const typed = typedRow();
  const rows = shown.length
    ? shown
        .map(
          (e) =>
            '<div class="dk-ent" data-id="' +
            esc(e.id) +
            '"><div><b>' +
            esc(e.name || e.id) +
            "</b><small>" +
            esc(e.id) +
            '</small></div><span class="st">' +
            esc(e.state) +
            (e.unit ? " " + esc(e.unit) : "") +
            "</span></div>",
        )
        .join("") +
      (list.length > shown.length
        ? '<p class="dk-empty">' + (list.length - shown.length) + " more - refine the search</p>"
        : "")
    : typed
      ? ""
      : '<p class="dk-empty">Nothing matches.</p>';
  $("dkEnts").innerHTML = typed + rows;
  bindEnts();
}
/* set(tile, id): the picked entity goes there instead of being the tile's own. */
async function openPicker(i, auto, keep, set) {
  pickFor = i;
  pickSet = set || null;
  pickAuto = !!auto;
  pickKeep = !!keep;
  const pt = i >= 0 ? pages()[cur].tiles[i] : null;
  if (pt && pt.type === "media" && !set) {
    domBefore = dom; // only this picker is limited to players
    dom = "media_player";
  }
  $("dkQ").value = "";
  $("dkPicker").classList.add("show");
  renderDomains();
  try {
    await loadEnts();
    renderEnts();
    $("dkQ").focus();
  } catch (e) {}
}
function closePicker() {
  $("dkPicker").classList.remove("show");
  if (domBefore !== null) {
    dom = domBefore;
    domBefore = null;
  }
}
/* deck.json "led" is set on the Hardware page (portal.js sets window.snLedEntity); keep this copy in step
 so a save from here does not bring back the old entity. */
function ledSync() {
  if (!deck || window.snLedEntity === undefined) return;
  if (window.snLedEntity) deck.led = { entity: window.snLedEntity };
  else delete deck.led;
}
window.dkLedSync = ledSync;
function pick(id) {
  const p = pages()[cur];
  const type = autoType(domainOf(id));
  if (pickFor < 0) addTile(p, { id: "t" + Date.now().toString(36), type: type, entity: id });
  else if (pickSet) pickSet(p.tiles[pickFor], id);
  else if (p.tiles[pickFor].type === "media") {
    if (domainOf(id) !== "media_player") {
      alert("Now playing needs a media player (media_player.*).");
      return;
    }
    p.tiles[pickFor].entity = id;
    if (pickAuto) p.tiles[pickFor].auto = true;
    if (!p.tiles[pickFor].auto) delete p.tiles[pickFor].pc;
  } else if (pickKeep) {
    const t = p.tiles[pickFor];
    t.entity = id;
    if (autoLabel(t) && !(t.tap && t.tap.action === "page")) delete t.label;
    if (autoIcon(t) && !(t.tap && t.tap.action === "page")) delete t.icon;
  } else {
    const t = p.tiles[pickFor];
    t.entity = id;
    t.type = type;
    delete t.http;
    delete t.unit;
    delete t.detail;
    delete t.label;
    delete t.sub;
    delete t.icon;
    delete t.tap;
  }
  setDirty(true);
  closePicker();
  renderPage();
}
$("dkQ").oninput = renderEnts;
$("dkPickClose").onclick = closePicker;
$("dkPicker").onclick = (e) => {
  if (e.target === $("dkPicker")) closePicker();
};
