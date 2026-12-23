// The deck's weather place and source: one for every weather tile, the wallpapers' sky and the photo frame.
/* Weather from Open-Meteo or an HA weather entity: one place and source for the deck
   (deck.weather), the rest per tile. */
function wxPlace() {
  const w = deck.weather;
  if (w && w.entity) return "Home Assistant: " + ((entMap[w.entity] || {}).name || w.entity);
  if (!w || (!w.lat && !w.lon)) return "No place set yet";
  return (w.name ? w.name + " " : "") + "(" + (+w.lat).toFixed(2) + ", " + (+w.lon).toFixed(2) + ")";
}
function wxSources(w) {
  const ids = (ents || []).filter((e) => e.id.startsWith("weather.")).map((e) => e.id);
  if (w.entity && !ids.includes(w.entity)) ids.unshift(w.entity);
  return (
    opt("", "Open-Meteo", !w.entity) +
    ids.map((id) => opt(id, "Home Assistant: " + ((entMap[id] || {}).name || id), w.entity === id)).join("")
  );
}
function weatherCardHtml() {
  const w = deck.weather || {};
  return (
    '<div class="dk-more">' +
    '<div class="field dk-wx2">' +
    lbl(
      "Source",
      "Where every weather tile gets its weather. Open-Meteo needs only the place. A Home Assistant weather entity shows the same forecast as your dashboard, refreshed every 10 minutes; the place then only sets sunrise, sunset, the moon and the sky. Values the entity does not give are left out. The button updates the list of entities.",
    ) +
    '<div class="dk-row" style="flex-wrap:nowrap"><select id="dkWxSrc" style="flex:1;min-width:0">' +
    wxSources(w) +
    '</select><button type="button" class="btn" id="dkWxEnts" title="Update the entity list from Home Assistant">&#8635;</button></div></div>' +
    '<div class="field dk-wx2"><label class="field-label" for="dkWxCity">Place</label><div class="dk-row" style="flex-wrap:nowrap"><input type="text" id="dkWxCity" placeholder="City name" value="' +
    esc(w.name || "") +
    '" style="flex:1;min-width:0"><button type="button" class="btn" id="dkWxFind">Find</button>' +
    (w.entity
      ? '<button type="button" class="btn" id="dkWxHome" title="Take the place from Home Assistant\'s home zone">Home</button>'
      : "") +
    "</div></div>" +
    '<div class="field"><label class="field-label" for="dkWxLat">Latitude</label><input type="number" id="dkWxLat" step="0.0001" min="-90" max="90" value="' +
    (w.lat || "") +
    '"></div><div class="field"><label class="field-label" for="dkWxLon">Longitude</label><input type="number" id="dkWxLon" step="0.0001" min="-180" max="180" value="' +
    (w.lon || "") +
    '"></div><div class="field"><label class="field-label" for="dkWxUnits">Units</label><select id="dkWxUnits">' +
    opt("metric", "\u00B0C, km/h", w.units !== "imperial") +
    opt("imperial", "\u00B0F, mph", w.units === "imperial") +
    "</select></div>" +
    '<p class="field-hint wide" id="dkWxMsg">' +
    (w.entity
      ? "Forecast from Home Assistant. The place sets sunrise, sunset, the moon and the sky."
      : "One place for every weather tile. Forecast by Open-Meteo, no account needed.") +
    "</p>" +
    "</div>"
  );
}
/* The deck's last Home Assistant weather fetch, as the card last asked for it. */
let wxStat = { entity: "", at: 0, text: "" };
/* Drawn with the deck and again when the entity list arrives. */
function renderWeather() {
  if (!deck) return;
  $("dkWx").innerHTML = weatherCardHtml();
  bindWeather();
}
/* The weather tile's options and a new weather tile without a place lead here. */
function showWeatherCard() {
  $("dkWxCard").scrollIntoView({ block: "start", behavior: "smooth" });
  $("dkWxCity").focus({ preventScroll: true });
}
function bindWeather() {
  const msg = $("dkWxMsg");
  /* A typed city name alone never moves the place: it is stored with coordinates
       from Find, or with ones entered by hand. */
  const place = (name = (deck.weather || {}).name) => {
    const lat = parseFloat($("dkWxLat").value),
      lon = parseFloat($("dkWxLon").value);
    if (!(Math.abs(lat) <= 90) || !(Math.abs(lon) <= 180)) return;
    /* Keeps the units and the source. */
    const w = Object.assign({}, deck.weather, { lat: +lat.toFixed(4), lon: +lon.toFixed(4) });
    if (name) w.name = name;
    else delete w.name;
    deck.weather = w;
    edited(); // the weather tile rows show the place
  };
  ["dkWxLat", "dkWxLon"].forEach((id) => ($(id).onchange = () => place($("dkWxCity").value.trim())));
  $("dkWxUnits").onchange = () => {
    const w = Object.assign({}, deck.weather);
    if ($("dkWxUnits").value === "imperial") w.units = "imperial";
    else delete w.units;
    deck.weather = w;
    setDirty(true);
  };
  $("dkWxSrc").onchange = () => {
    const w = Object.assign({}, deck.weather),
      v = $("dkWxSrc").value;
    if (v) w.entity = v;
    else delete w.entity;
    deck.weather = w;
    edited();
    renderWeather(); // the Home button and the note depend on the source
  };
  /* loadEnts draws the card again once the list is in. */
  $("dkWxEnts").onclick = () =>
    loadEnts(true).catch((e) => {
      if ($("dkWxMsg")) $("dkWxMsg").textContent = e.message;
    });
  const src = (deck.weather || {}).entity;
  if ($("dkWxHome"))
    $("dkWxHome").onclick = async () => {
      const btn = $("dkWxHome");
      msg.textContent = "Asking Home Assistant...";
      try {
        const r = await api("/api/ha/home");
        /* The answer is late: the panel was rebuilt (source changed, closed or reopened). */
        if ($("dkWxHome") !== btn) return;
        $("dkWxLat").value = (+r.lat).toFixed(4);
        $("dkWxLon").value = (+r.lon).toFixed(4);
        /* The name only when there is none yet. */
        const name = (deck.weather || {}).name || r.name || "";
        $("dkWxCity").value = name;
        place(name);
        msg.textContent = "Home Assistant home" + (r.name ? " (" + r.name + ")" : "") + ". Save to apply.";
      } catch (e) {
        msg.textContent = e.message;
      }
    };
  /* How the deck's last fetch went, for the source it runs now: asked again only for a new source or after a minute. */
  if (src && wxStat.entity === src && Date.now() - wxStat.at < 60000) {
    if (wxStat.text) msg.textContent = wxStat.text;
  } else if (src) {
    wxStat = { entity: src, at: Date.now(), text: "" };
    api("/api/deck/weather").then(
      (s) => {
        if (!s || s.entity !== (deck.weather || {}).entity) return;
        if (s.error) wxStat.text = s.error;
        else if (s.age >= 0)
          wxStat.text = "Forecast from Home Assistant, updated " + Math.round(s.age / 60) + " min ago.";
        if (wxStat.text && $("dkWxMsg")) $("dkWxMsg").textContent = wxStat.text;
      },
      () => {},
    );
  }
  $("dkWxCity").oninput = () => {
    const q = $("dkWxCity").value.trim();
    if (q && q !== (deck.weather || {}).name) msg.textContent = "Press Find (or Enter) to look up " + q + ".";
  };
  $("dkWxCity").onkeydown = (e) => {
    if (e.key !== "Enter") return;
    e.preventDefault();
    $("dkWxFind").click();
  };
  /* The browser asks Open-Meteo's geocoder; the deck itself only needs the coordinates. */
  $("dkWxFind").onclick = () => {
    const q = $("dkWxCity").value.trim(),
      btn = $("dkWxFind");
    if (!q) return;
    msg.textContent = "Searching...";
    fetch("https://geocoding-api.open-meteo.com/v1/search?count=1&name=" + encodeURIComponent(q))
      .then((r) => r.json())
      .then((r) => {
        if ($("dkWxFind") !== btn) return; // late: the panel was rebuilt
        const g = r.results && r.results[0];
        if (!g) {
          msg.textContent = "Nothing found for that name. Enter the coordinates by hand.";
          return;
        }
        $("dkWxLat").value = g.latitude.toFixed(4);
        $("dkWxLon").value = g.longitude.toFixed(4);
        $("dkWxCity").value = g.name;
        place(g.name);
        msg.textContent = "Found " + g.name + (g.country ? ", " + g.country : "") + ". Save to apply.";
      })
      .catch(() => {
        msg.textContent = "Search failed (no internet in this browser?). Enter the coordinates by hand.";
      });
  };
}
