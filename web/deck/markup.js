// The Deck section of the portal, served as /deck.js. The shared portal page
// carries an empty "deck" section and a hidden nav item; when /api/config says
// "deck": true, portal.js loads this script, which fills it. IDs and classes
// are prefixed (dk) so nothing collides with the portal.
// web/deck/*.js are its parts, joined in the order of DECK_PARTS in
// scripts/web_embed.py inside one function, so they share one scope;
// the build turns web/deck/deck.css into the CSS constant used below.
const st = document.createElement("style");
st.textContent = CSS;
document.head.appendChild(st);
const sec = document.getElementById("deckSection");
if (!sec) return;
sec.innerHTML = `<div class="page-header"><h1 class="page-h1">Pages &amp; tiles</h1><p class="page-lede">What the deck shows. Changes apply on Save without a restart.</p></div>
<div class="note hidden" id="dkHaNote"><span class="note-k">Setup</span><span>Home Assistant is not connected. <a href="#" data-page="ha">Set it up</a> to add its lights, switches and sensors.</span></div>
<div class="card" id="dkPrnCard"><div class="card-head"><h2 class="card-title">Printers</h2><span class="tag" id="dkPrnTag">Bambu Lab</span></div>
<p class="field-hint">Source Printer LAN talks to the printer directly (no LAN mode needed): give its IP, serial and access code, stored only on the device. Source Home Assistant reads a printer already added to the Bambu Lab integration (ha-bambulab) - nothing else to enter. With a plug (an HA switch), the deck connects to the printer only while the plug is on. The save bar at the bottom stores the printers, their serial and code and the settings below.</p>
<div id="dkPrnBody">
<div id="dkPrn"></div><div class="dk-row"><button type="button" class="btn" id="dkPrnAdd">+ Add printer</button></div></div></div>
<div class="card" id="dkPagesCard"><div class="card-head"><h2 class="card-title">Editor</h2></div>
<div class="dk-tabs" id="dkTabs"></div><div id="dkPage"><p class="dk-empty">Loading, please wait...</p></div></div>
<div class="card" id="dkWxCard"><div class="card-head"><h2 class="card-title">Weather</h2></div>
<p class="field-hint">One place and source for every weather tile, the wallpapers' sky (sunrise, sunset, the moon) and the weather in the photo frame. Saved with the deck: Save to device below.</p>
<div id="dkWx"></div></div>
<div class="card"><div class="card-head"><h2 class="card-title">Icons</h2><span class="tag" id="dkIcTag">-</span></div>
<p class="field-hint">Material Design Icons, the set Home Assistant uses (mdi:...). The font file (about 1.3 MB) is stored on the device; "Install" downloads it in this browser and sends it to the device. Without it the deck shows a few built-in symbols.</p>
<div class="dk-row" style="margin-top:10px"><button type="button" class="btn btn-accent" id="dkIcNet">Install MDI 7.4.47</button><button type="button" class="btn" id="dkIcFile">Upload .ttf file</button><input type="file" id="dkIcInput" accept=".ttf" hidden></div>
<div class="dk-status"><span class="dk-dot" id="dkIcDot"></span><span id="dkIcState">checking...</span></div>
<h3 class="card-title" style="margin-top:18px">Brand icons</h3>
<p class="field-hint">Custom Brand Icons (phu:) by elax46, installed from <a href="https://github.com/elax46/custom-brand-icons" target="_blank" rel="noopener">their GitHub</a>, not bundled. Needs a mounted microSD card. Enable it in <a href="#" data-page="maintenance">Maintenance &gt; microSD card</a>. You can also upload a .js subset from the upstream Icon Finder.</p>
<div class="dk-row" style="margin-top:10px"><button type="button" class="btn btn-accent" id="dkBrNet" disabled>Install latest from GitHub</button><button type="button" class="btn" id="dkBrFile" disabled>Upload .js files</button><button type="button" class="btn" id="dkBrRemove" disabled>Remove</button><input type="file" id="dkBrInput" accept=".js" multiple hidden></div>
<div class="dk-status"><span class="dk-dot" id="dkBrDot"></span><span id="dkBrState">checking...</span></div>
<h3 class="card-title" style="margin-top:18px">Animated icons</h3>
<p class="field-hint"><a href="https://github.com/Keralots/Tweenicons" target="_blank" rel="noopener">Tweenicons</a>: icons that play a change of state, such as a lock opening. Not bundled: install the latest pack or upload a .pack file, then pick one with the round icon button of a tile.</p>
<div class="dk-row" style="margin-top:10px"><button type="button" class="btn btn-accent" id="dkScNet">Install latest from GitHub</button><button type="button" class="btn" id="dkScFile">Upload .pack file</button><input type="file" id="dkScInput" accept=".pack" hidden></div>
<div class="dk-status"><span class="dk-dot" id="dkScDot"></span><span id="dkScState">checking...</span></div>
<div id="dkScMotion"></div>
<h3 class="card-title" style="margin-top:18px">Size</h3>
<div class="field" id="dkLgSize" style="margin-top:12px"></div></div>
<div class="dk-save"><span class="dk-msg" id="dkMsg">No changes</span><button type="button" class="btn btn-accent" id="dkSave">Save to device</button></div>`;
const haSec = document.getElementById("haSection");
if (haSec)
  haSec.innerHTML = `<div class="page-header"><h1 class="page-h1">Home Assistant</h1><p class="page-lede">The connection the entity tiles, scenes and printers use.</p></div>
<div class="card"><div class="card-head"><h2 class="card-title">Connection</h2><span class="tag" id="dkHaVer">-</span></div>
<div class="grid-2"><div class="field"><label class="field-label" for="dkHaUrl">Address</label><input type="text" id="dkHaUrl" placeholder="http://192.168.0.7:8123" autocomplete="off"></div>
<div class="field"><label class="field-label" for="dkHaToken">Long-lived access token</label><input type="password" id="dkHaToken" autocomplete="off" placeholder="paste the token"><p class="field-hint">HA profile, Security tab, Long-lived access tokens. Stored only on the device, never shown again.</p></div></div>
<div class="dk-row"><button type="button" class="btn btn-accent" id="dkHaSave">Save and connect</button><button type="button" class="btn" id="dkHaForget">Forget</button></div>
<div class="dk-status"><span class="dk-dot" id="dkHaDot"></span><span id="dkHaState">checking...</span></div><p class="maintenance-copy" style="margin:14px 0 0">The time can come from Home Assistant too: <a href="#" data-page="clock">Time</a>. Entities that wake the screen: <a href="#" data-page="light">Brightness &amp; sleep</a>.</p></div>`;
document.body.insertAdjacentHTML(
  "beforeend",
  `<div class="dk-modal" id="dkPicker"><div class="dk-sheet"><div class="dk-head">
<div class="dk-row"><input type="text" id="dkQ" placeholder="Search, or type a full entity id" autocomplete="off" style="flex:1"><button type="button" class="btn" id="dkPickClose">Close</button></div>
<div class="dk-chips" id="dkDomains"></div>
<div class="dk-status"><span id="dkListInfo">-</span><button type="button" class="btn" id="dkListUpdate" style="margin-left:auto;padding:5px 10px">Update from HA</button></div></div>
<div class="dk-list" id="dkEnts"></div></div></div>
<div class="dk-modal" id="dkIcPick"><div class="dk-sheet"><div class="dk-head">
<div class="dk-row"><input type="text" id="dkIcQ" placeholder="Search icons, e.g. lamp, fan, thermometer" autocomplete="off" style="flex:1"><button type="button" class="btn" id="dkIcAuto">Automatic</button><button type="button" class="btn" id="dkIcNone">None</button><button type="button" class="btn" id="dkIcClose">Close</button></div>
<div class="dk-row dk-ictabs" id="dkIcTabs"><button type="button" class="chip page-tab" data-ict="anim">Animated</button><button type="button" class="chip page-tab" data-ict="icon">Standard</button></div>
<div class="dk-status"><span id="dkIcInfo">-</span></div></div>
<div class="dk-igrid" id="dkIcGrid"></div></div></div>`,
);
