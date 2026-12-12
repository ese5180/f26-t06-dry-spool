const get = (id) => document.getElementById(id);
if ("IntersectionObserver" in window) {
  const reveal = new IntersectionObserver((entries) => {
    for (const entry of entries) {
      if (entry.isIntersecting) {
        entry.target.classList.add("in-view");
        reveal.unobserve(entry.target);
      }
    }
  }, { threshold: 0.14 });
  document.querySelectorAll("[data-reveal]").forEach((panel) => reveal.observe(panel));
  const readings = new IntersectionObserver((entries, observer) => {
    for (const entry of entries) {
      if (entry.isIntersecting) {
        entry.target.classList.add("show-readings");
        observer.unobserve(entry.target);
      }
    }
  }, { threshold: 0.64 });
  const example = document.querySelector(".weight-photo figcaption");
  example.classList.add("sequence-ready");
  readings.observe(example);
}
const heroTrack = document.querySelector(".hero-track");
const hero = heroTrack.querySelector(".hero");
const siteHeader = document.querySelector("header");
const tagComparison = document.querySelector(".tag-comparison");
const motionPreference = matchMedia("(prefers-reduced-motion: reduce)");
const limit = (value) => Math.min(1, Math.max(0, value));
const chapters = Array.from(document.querySelectorAll(".story-links a"), (link) => ({
  link,
  section: get(link.dataset.chapter || link.hash.slice(1)),
}));
let currentLink;
let overviewFrame = 0;

function updateCurrentChapter() {
  const readingLine = (siteHeader.offsetHeight + innerHeight) / 2;
  const active = chapters.find(({ section }) => {
    const bounds = section.getBoundingClientRect();
    return bounds.top <= readingLine && bounds.bottom > readingLine;
  })?.link;
  if (active === currentLink) return;
  currentLink?.removeAttribute("aria-current");
  active?.setAttribute("aria-current", "location");
  currentLink = active;
}

function updateOverviewMotion() {
  const bounds = heroTrack.getBoundingClientRect();
  const travel = bounds.height - hero.offsetHeight;
  const top = siteHeader.offsetHeight;
  const zoom = limit((top - bounds.top) / (travel > 1 ? travel : hero.offsetHeight * 0.65));
  const comparison = tagComparison.getBoundingClientRect();
  const progress = limit((innerHeight - comparison.top) / (Math.min(comparison.height, innerHeight) * 0.76));
  hero.style.setProperty("--photo-zoom", (1 + zoom * 0.38).toFixed(3));
  hero.style.setProperty("--caption-alpha", (1 - zoom).toFixed(3));
  tagComparison.style.setProperty("--previous", limit(progress / 0.46).toFixed(3));
  tagComparison.style.setProperty("--next", limit((progress - 0.46) / 0.54).toFixed(3));
}
function scheduleOverview() {
  if (overviewFrame) return;
  overviewFrame = requestAnimationFrame(() => {
    overviewFrame = 0;
    updateCurrentChapter();
    if (!motionPreference.matches) updateOverviewMotion();
  });
}
function configureMotion() {
  document.documentElement.classList.toggle("story-motion", !motionPreference.matches);
  scheduleOverview();
}
addEventListener("scroll", scheduleOverview, { passive: true });
addEventListener("resize", scheduleOverview);
addEventListener("pageshow", scheduleOverview);
configureMotion();
motionPreference.addEventListener("change", configureMotion);
const samples = {
  pla: {
    label: "PLA · Natural white",
    color: "#e9e5d6",
    fanOn: 30,
    fanOff: 25,
  },
  petg: {
    label: "PETG · Cobalt blue",
    color: "#406be4",
    fanOn: 20,
    fanOff: 15,
  },
};
const viewButtons = document.querySelectorAll(".views button");
for (const button of viewButtons) {
  button.addEventListener("click", () => {
    for (const item of viewButtons) {
      const active = item === button;
      item.setAttribute("aria-pressed", String(active));
      get(item.getAttribute("aria-controls")).setAttribute("aria-hidden", String(!active));
    }
  });
}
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
function openLinkedSection() {
  const target = document.getElementById(location.hash.slice(1));
  if (target?.matches("details.entry")) {
    target.open = true;
    target.scrollIntoView();
  } else if (target?.matches("figure.cutaway")) {
    document.querySelector(`[data-shot][aria-controls="${target.id}"]`)?.click();
    get("inside").scrollIntoView();
  }
}
let current = null,
  generation = 0;

// Match the Auto hysteresis in firmware/src/control/fan_limits.h and fan.h.
const fallbackLimits = { fanOn: 40, fanOff: 30 };
let running = false;
let identifiedMaterial = null;
function updateClimate() {
  const humidity = get("rh").valueAsNumber;
  const temperature = get("temp").valueAsNumber;
  const material = identifiedMaterial ?? fallbackLimits;
  running =
    humidity >= material.fanOn || (running && humidity > material.fanOff);
  get("rhValue").textContent = humidity + "% RH";
  get("rhSetting").value = humidity + "%";
  get("tempValue").textContent = temperature + " °C";
  get("tempSetting").value = temperature + " °C";
  get("rh").setAttribute(
    "aria-valuetext",
    humidity + " percent relative humidity",
  );
  get("temp").setAttribute("aria-valuetext", temperature + " degrees Celsius");
  document.body.classList.toggle("fan-running", running);
  const status = "Auto fan · " + (running ? "On" : "Off");
  if (get("fanStatus").textContent !== status)
    get("fanStatus").textContent = status;
  get("fanLimits").textContent =
    "On at " + material.fanOn + "% RH · Off at " + material.fanOff + "%";
}
get("rh").addEventListener("input", updateClimate);
get("temp").addEventListener("input", updateClimate);
updateClimate();
const shotButtons = document.querySelectorAll("[data-shot]");
for (const button of shotButtons)
  button.addEventListener("click", () => {
    for (const item of shotButtons) {
      const selected = item === button;
      item.setAttribute("aria-pressed", String(selected));
      get(item.getAttribute("aria-controls")).hidden = !selected;
    }
  });
addEventListener("hashchange", openLinkedSection);
for (const link of document.querySelectorAll('.features a[href^="#shot-"]')) {
  link.addEventListener("click", () => {
    if (link.hash === location.hash) openLinkedSection();
  });
}
openLinkedSection();

function setState(label, lamp) {
  get("state").textContent = label;
  get("state").style.setProperty("--lamp", lamp);
}
function change(id) {
  if (id === current) return;
  const step = ++generation;
  current = id;
  identifiedMaterial = null;
  get("tagPosition").hidden = !id;
  updateClimate();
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
    ? "assets/studio-r013-pending.webp"
    : "assets/studio-r013-empty.webp";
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
  const grams = document.querySelector(`[data-id="${id}"] meter`).value;
  const minutes = Math.round((grams * 60) / 15);
  const hoursLeft = Math.floor(minutes / 60) + " h";
  const printTime =
    minutes % 60 ? hoursLeft + " " + (minutes % 60) + " min" : hoursLeft;
  setTimeout(() => {
    if (step !== generation) return;
    get("boxImg").src = "assets/studio-r013-" + id + ".webp";
    identifiedMaterial = s;
    updateClimate();
    get("boxImg").alt = s.label + " in the box";
    get("dot").hidden = false;
    get("dot").style.setProperty("--swatch", s.color);
    get("material").textContent = s.label;
    setState("Weighing", "#f0ae61");
    get("announce").textContent = s.label + " identified, weighing";
  }, 650);
  setTimeout(() => {
    if (step !== generation) return;
    get("weight").textContent = grams + " g";
    get("duration").textContent = printTime;
    setState("Ready", "#8acf96");
    get("announce").textContent = s.label + ", " + grams + " grams remaining";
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
