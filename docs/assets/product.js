// Preserve the report section links shared before the product homepage.
if (/^#(?:s3-\d+|ai|video)$/.test(location.hash))
  location.replace("report.html" + location.hash);
const get = (id) => document.getElementById(id);
const samples = {
  pla: {
    label: "PLA · Natural white",
    color: "#e9e5d6",
    grams: 120,
    time: "8 h",
  },
  petg: {
    label: "PETG · Cobalt blue",
    color: "#406be4",
    grams: 250,
    time: "16 h 40 min",
  },
};
const views = {
  "prototype-spool.jpg": "White filament on rollers inside the prototype",
  "box-side.jpg": "Side view of the actual box",
  "box-top.jpg": "Electronics and roller assembly from above",
};
document.querySelectorAll("[data-view]").forEach(
  (b) =>
    (b.onclick = () => {
      get("heroPhoto").src = "assets/" + b.dataset.view;
      get("heroPhoto").alt = views[b.dataset.view];
      document
        .querySelectorAll("[data-view]")
        .forEach((x) => x.setAttribute("aria-pressed", String(x === b)));
    }),
);
let filmUrl;
get("chooseFilm").onchange = (e) => {
  const f = e.target.files[0];
  if (!f) return;
  if (filmUrl) URL.revokeObjectURL(filmUrl);
  filmUrl = URL.createObjectURL(f);
  const v = get("filmPlayer");
  v.src = filmUrl;
  v.hidden = false;
  get("poster").hidden = true;
  v.play().catch(() => {});
};
let current = null,
  generation = 0,
  identified = false;
function tint() {
  const img = get("boxImg"),
    c = get("tint");
  c.hidden = true;
  if (
    !identified ||
    !current ||
    !img.complete ||
    !img.naturalWidth ||
    !img.src.endsWith("/dryspool-carbon.png")
  )
    return;
  const w = 440,
    h = Math.round((w * 1240) / 1268);
  c.width = w;
  c.height = h;
  const ctx = c.getContext("2d", { willReadFrequently: true });
  ctx.drawImage(img, 0, 0, w, h);
  const x = Math.floor((409 * w) / 1268),
    y = Math.floor((219 * w) / 1268),
    p = ctx.getImageData(
      x,
      y,
      Math.ceil((475 * w) / 1268),
      Math.ceil((540 * w) / 1268),
    );
  ctx.clearRect(0, 0, w, h);
  const rgb = samples[current].color
    .slice(1)
    .match(/../g)
    .map((v) => parseInt(v, 16));
  for (let i = 0; i < p.data.length; i += 4) {
    const [r, g, b] = p.data.subarray(i, i + 3);
    p.data[i + 3] *= Math.max(
      0,
      Math.min(1, ((r - b) / Math.max(1, r) - 0.4) / 0.43, (r - g) / 22),
    );
    if (!p.data[i + 3]) continue;
    const light = (0.35 * r + 0.62 * g + 0.03 * b) / 158;
    for (let j = 0; j < 3; j++) {
      const base = 12 + 0.88 * rgb[j];
      p.data[i + j] =
        base * Math.min(1, light) + (255 - base) * Math.max(0, light - 1);
    }
  }
  ctx.putImageData(p, x, y);
  c.hidden = false;
}
get("boxImg").onload = tint;
function setState(label, lamp) {
  get("state").textContent = label;
  get("state").style.setProperty("--lamp", lamp);
}
function change(id) {
  if (id === current) return;
  const step = ++generation;
  current = id;
  identified = false;
  get("tint").hidden = true;
  get("dot").hidden = true;
  get("weight").textContent = "—";
  get("duration").textContent = "—";
  get("box").draggable = !!id;
  get("unload").disabled = !id;
  document.querySelectorAll(".spool").forEach((b) => {
    b.classList.toggle("active", b.dataset.id === id);
    b.setAttribute("aria-pressed", String(b.dataset.id === id));
  });
  get("boxImg").src = id
    ? "assets/dryspool-identifying.png"
    : "assets/dryspool-empty.png";
  get("boxImg").alt = id
    ? "Spool inside the box, being identified"
    : "Empty DrySpool box";
  get("material").textContent = id ? "Reading NFC tag…" : "No spool loaded";
  get("hint").textContent = id
    ? "Drag back to the shelf to unload"
    : "Drop spool here";
  setState(id ? "Identifying" : "No spool", id ? "#f0ae61" : "#9ea397");
  get("announce").textContent = id ? "Identifying spool" : "No spool";
  if (!id) return;
  const s = samples[id];
  setTimeout(() => {
    if (step !== generation) return;
    identified = true;
    get("boxImg").src = "assets/dryspool-carbon.png";
    get("boxImg").alt = s.label + " in the box";
    get("dot").hidden = false;
    get("dot").style.setProperty("--swatch", s.color);
    get("material").textContent = s.label;
    setState("Weighing", "#f0ae61");
    get("announce").textContent = s.label + " identified, weighing";
  }, 650);
  setTimeout(() => {
    if (step !== generation) return;
    get("weight").textContent = s.grams + " g";
    get("duration").textContent = s.time;
    setState("Ready", "#8acf96");
    get("announce").textContent = s.label + ", " + s.grams + " grams remaining";
  }, 1450);
}
const key = "application/x-dryspool";
function drag(e, value) {
  e.dataTransfer.setData(key, value);
  e.dataTransfer.effectAllowed = "move";
}
function dropArea(node, allowed, act) {
  node.ondragover = (e) => {
    if (e.dataTransfer.types.includes(key)) {
      e.preventDefault();
      node.classList.add("over");
    }
  };
  node.ondragleave = (e) => {
    if (!node.contains(e.relatedTarget)) node.classList.remove("over");
  };
  node.ondrop = (e) => {
    e.preventDefault();
    node.classList.remove("over");
    const v = e.dataTransfer.getData(key);
    if (allowed(v)) act(v);
  };
}
document.querySelectorAll(".spool").forEach((b) => {
  b.onclick = () => change(b.dataset.id);
  b.ondragstart = (e) => drag(e, b.dataset.id);
});
get("boxImg").draggable = false;
get("box").ondragstart = (e) => {
  if (current) drag(e, "unload");
  else e.preventDefault();
};
dropArea(get("target"), (v) => Object.hasOwn(samples, v), change);
dropArea(
  get("rack"),
  (v) => v === "unload",
  () => change(null),
);
get("unload").onclick = () => change(null);
