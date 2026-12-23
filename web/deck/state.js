// Shared state: the deck being edited, the editor's selection, tile types and the screen limits.
const $ = (id) => document.getElementById(id);
const TOGGLE = [
  "light",
  "switch",
  "fan",
  "input_boolean",
  "lock",
  "cover",
  "media_player",
  "climate",
  "automation",
  "siren",
  "humidifier",
  "valve",
];
const SENSOR = ["sensor", "binary_sensor", "weather", "sun", "person", "device_tracker", "zone"];
/* Domains a slider tile can drive (brightness, position, speed, volume, value). */
const SLIDER = ["light", "cover", "fan", "media_player", "input_number", "number"];
const autoType = (d) =>
  d === "cover" ? "cover" : TOGGLE.includes(d) ? "toggle" : SENSOR.includes(d) ? "sensor" : "action";
const DOMS = [
  ["", "All"],
  ["light", "Lights"],
  ["switch", "Switches"],
  ["fan", "Fans"],
  ["scene", "Scenes"],
  ["script", "Scripts"],
  ["lock", "Locks"],
  ["cover", "Covers"],
  ["media_player", "Media"],
  ["climate", "Climate"],
  ["button", "Buttons"],
  ["input_boolean", "Helpers"],
  ["automation", "Automations"],
  ["sensor", "Sensors"],
  ["binary_sensor", "Binary sensors"],
  ["camera", "Cameras"],
];
const COL = {
  light: "#F6C56B",
  switch: "#5CC9A7",
  fan: "#5CC9A7",
  input_boolean: "#5CC9A7",
  scene: "#B3A6FF",
  script: "#B3A6FF",
  lock: "#9DB8FF",
  cover: "#9DB8FF",
};
/* Serial and code typed per printer object, until the Printers save bar stores them. */
const prnSec = new WeakMap();
/* The deck being edited; ori is the orientation the editor shows (the deck's rotation). */
let deck = null,
  dirty = false,
  headerOn = true /* the top bar, set on the General page */,
  ori = null,
  pcm = []; /* the default PC's metrics */
/* A new deck whose setup guide has not run yet; the deck's address. */
let setupNew = false,
  devIp = "",
  devHost = "";
/* Home Assistant entities for the picker; dom is its domain filter. */
let ents = null,
  entMap = {},
  entsErr = "",
  entsBusy = false,
  dom = "",
  domBefore = null;
/* What the open entity picker fills in. */
let pickFor = -1,
  pickAuto = false,
  pickKeep = false,
  pickSet = null; // openPicker: where the picked entity goes, null = the tile

/* Editor view state. cur = page shown, sel = selected tile, more = tile whose options are open
 (indexes into selPage, reset when another page shows). */
let cur = 0,
  sel = -1,
  more = -1,
  selPage = null,
  /* The frame a tap selected while the options were open: the next tap on one of its tiles opens it again (#32). */
  moreFrame = null;
/* Tiles selected together on the current page (the group bar), kept as objects so a reorder keeps them. */
const msel = new Set();
/* The tile picked in the preview: while it is the selected one, its row stands first, apart from the list
 (a view only, the order stays). */
let picked = null,
  showPicked = false;
/* Group bar: the frame the selected tiles make up exactly (else null), its open section
 (style, frame, show, page or "" for none) and a note shown once after a move or copy that could not keep the arrangement. */
let gframe = null,
  gtab = "",
  gnote = "";
/* Page settings fold away; a new page opens them so it can be named. */
let psetOpen = false;
/* Select mode: a tap on a tile adds it to the selection or takes it out, and tiles do not drag. */
let selectMode = false;
/* The open section of a tile's options (OPT_SECTIONS); it stays when another tile opens. */
let otab = "content";
function deselect() {
  sel = -1;
  more = -1;
}
const scrollToRow = (s) => {
  const row = document.querySelector(s);
  if (row) row.scrollIntoView({ block: "nearest", behavior: "smooth" });
};
/* The deck rejects a page past screen.maxTiles on save, hidden tiles included: say so now. */
function tileRoom(q, n) {
  const m = scr.maxTiles || 24;
  if (q.tiles.length + n <= m) return true;
  alert("A page holds at most " + m + " tiles and " + (q.name || q.id) + " has " + q.tiles.length + ".");
  return false;
}
function addTile(p, t) {
  if (!tileRoom(p, 1)) return false;
  p.tiles.push(t);
  picked = t;
  showPicked = true;
  sel = p.tiles.length - 1;
  msel.clear();
}
const PAL = ["#3987E5", "#00A35C", "#D55181", "#C98500", "#199E70", "#D95926", "#9085E9", "#E66767"];
/* The device's landscape screen and grid limits (older firmware: the 3.5" deck). */
let scr = { w: 480, h: 320, gridMax: 6, grid: { landscape: [4, 3], portrait: [3, 4] } };
