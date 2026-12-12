const byId = (id) => document.getElementById(id);
const spools = {
  blue: { name: "Spool A", material: "PETG", color: "Cobalt blue", grams: 250 },
  white: {
    name: "Spool B",
    material: "PLA",
    color: "Natural white",
    grams: 120,
  },
};
const swatches = {
  "Natural white": "#e6dfca",
  "Cobalt blue": "#4874dc",
  Orange: "#ea7837",
};
const thresholds = { PLA: [30, 25], PETG: [20, 15] };
let fanOn = false;
const selected = () => spools[byId("spool").value];
function renderClimate() {
  const spool = selected();
  const [on, off] = spool ? thresholds[spool.material] : [40, 30];
  const rh = byId("rh").valueAsNumber;
  fanOn = rh >= on || (fanOn && rh > off);
  byId("fan").textContent = fanOn ? "On" : "Off";
  byId("humidity").textContent = rh + "% RH";
  byId("limits").textContent =
    (spool?.material || "Default") +
    " · On at " +
    on +
    "% RH · Off at " +
    off +
    "% RH";
}
function renderTime() {
  const spool = selected();
  const rate = byId("rate");
  const minutes =
    spool && rate.value && rate.validity.valid
      ? Math.floor((60 * spool.grams) / rate.valueAsNumber)
      : null;
  byId("time").textContent =
    minutes === null
      ? "—"
      : [
          Math.floor(minutes / 60) + " h",
          minutes % 60 ? (minutes % 60) + " min" : "",
        ]
          .join(" ")
          .trim();
}
function render() {
  const spool = selected();
  byId("reel").hidden = !spool;
  byId("edit").hidden = !spool;
  byId("edit").open = false;
  byId("weight").textContent = spool ? spool.grams + " g" : "No spool";
  byId("identity").textContent = spool
    ? spool.material + " · " + spool.color
    : "No spool";
  byId("tag").textContent = spool
    ? "Remaining on tag · " + spool.grams + " g"
    : "No tag on the platform.";
  if (spool) {
    byId("reel").style.setProperty("--filament", swatches[spool.color]);
    byId("reel").style.setProperty(
      "--fill",
      Math.min(67, 28 + (39 * spool.grams) / 300) + "%",
    );
    byId("material").value = spool.material;
    byId("color").value = spool.color;
    byId("start").value = spool.grams;
  }
  renderClimate();
  renderTime();
}
byId("spool").onchange = () => {
  byId("notice").textContent = "";
  render();
};
byId("rh").oninput = renderClimate;
byId("rate").oninput = renderTime;
byId("tagForm").onsubmit = (event) => {
  event.preventDefault();
  const spool = selected();
  if (!spool) return;
  Object.assign(spool, {
    material: byId("material").value,
    color: byId("color").value,
    grams: byId("start").valueAsNumber,
  });
  byId("spool").selectedOptions[0].textContent =
    spool.name + " · " + spool.material;
  render();
  byId("notice").textContent = "Saved to demo tag.";
  byId("edit").querySelector("summary").focus();
};
render();
function openTagEditor() {
  if (location.hash === "#edit" && selected()) byId("edit").open = true;
}
window.addEventListener("hashchange", openTagEditor);
openTagEditor();
