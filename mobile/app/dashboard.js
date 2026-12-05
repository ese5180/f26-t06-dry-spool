"use client";

import { useEffect, useState } from "react";
import PrintEstimate from "./print-estimate";
import ProductView from "./product-view";
import { storageGuidance } from "../lib/storage.mjs";
import { api } from "./client-api";
import { subscribeUpdates } from "./live-updates";
import { Brand, Icon } from "./ui";
import TagPanel from './tag-panel';
import FilamentPanel from "./filament-panel";
import HumidityControl from "./humidity-control";
import FotaControl from "./fota-control";
import { retainBoundProfile, spoolView, visibleProfile, weightReading, weightStatus } from "../lib/weight-status.mjs";

const MODES = { auto: "Auto", on: "On", off: "Off" };
const OTA_PHASES = {
  queued: "Update queued", up_to_date: "Up to date", checking: "Checking for updates", transferring: "Downloading firmware", restarting: "Restarting",
  idle: "Idle", failed: "Update failed",
};
const releasesUrl = process.env.NEXT_PUBLIC_NRF_CLOUD_RELEASES_URL;
const metricsUrl = process.env.NEXT_PUBLIC_NRF_CLOUD_METRICS_URL;
const controlAge = 45_000;

function boxStatus(data, now, cloudError) {
  if (cloudError || data.error) return "Connection unavailable";
  if (!data.ts) return "Waiting for first reading";
  return data.online && now - data.ts < controlAge ? "Online" : "Offline";
}

function ReadingValue({ value, unit, placeholder = 'No reading', maximumFractionDigits = 1 }) {
  return Number.isFinite(value)
    ? <>{value.toLocaleString("en-US", { maximumFractionDigits })} <small>{unit}</small></>
    : <span className="missing-reading">{placeholder}</span>;
}

function Metric({ name, icon, ...reading }) {
  return <div className="metric">
    <dt><Icon name={icon} /><span>{name}</span></dt>
    <dd><ReadingValue {...reading} /></dd>
  </div>;
}

function SummaryMetric({ name, ...reading }) {
  return <span className="summary-metric">
    <span className="summary-label">{name}</span>
    <span className="summary-value"><ReadingValue {...reading} /></span>
  </span>;
}

function Box({ data, networkError, now, reload, openSettings }) {
  const {slot, label} = data;
  const [sending, setSending] = useState(false);
  const [command, setCommand] = useState(null);
  const [error, setError] = useState("");
  const [editingKey, setEditingKey] = useState(null);
  const [tagBusy, setTagBusy] = useState(false);
  const [writeReceipt, setWriteReceipt] = useState(null);
  const [recentProfile, setRecentProfile] = useState(null);
  const view = spoolView(data);
  const currentUid = data.boundUid || data.nfc?.uid;
  if (writeReceipt && (view === 'empty' || (currentUid && currentUid !== writeReceipt.uid))) {
    setWriteReceipt(null);
  }
  const editorKey = [(view === 'identified' ? 'loaded' : view), data.boundUid || data.nfc?.uid || data.mountId].join('/');
  if (editingKey !== null && editingKey !== editorKey) setEditingKey(null);
  const editingFilament = editingKey === editorKey;
  const setEditingFilament = active => setEditingKey(active ? editorKey : null);
  const current = visibleProfile(data, data.spool);
  const recent = visibleProfile(data, recentProfile);
  const profile = recent && (!current?.tagUid || recent.tagUid === current.tagUid) &&
    recent.updatedMs > (current?.updatedMs || 0) ? recent : current;
  const timestamp = data?.ts;
  const age = now - timestamp;
  const fresh = Number.isFinite(timestamp) && timestamp > 0 && age >= -10_000 && age < controlAge;
  const connected = !networkError && !data?.error && data?.online !== false && fresh;
  const ack = command && data?.request === command.id && data?.mode === command.mode && data?.control;
  const waiting = command && !ack && now - command.sent < 30_000;
  const blocked = !connected || !data?.control || sending || waiting || data?.pending;
  const state = boxStatus(data, now, networkError);
  const output = data?.fan === true ? "On" : data?.fan === false ? "Off" : "Unknown";
  const firmware = typeof data?.firmware === "string" ? data.firmware.trim() : "";
  const ota = Object.hasOwn(OTA_PHASES, data?.ota) ? OTA_PHASES[data.ota] : "";
  const feedback = error || (sending ? "Sending…" : ack ? "Box confirmed · " + MODES[command.mode] :
    waiting || data?.pending ? "Command sent. Waiting for the box to confirm." : command ? "No confirmation from the box yet." :
    data?.error || (connected && !data.control ? "This box is reporting readings only." : ""));
  async function control(mode) {
    setSending(true);
    setCommand(null);
    setError("");
    try {
      const {payload: result} = await api("/api/" + encodeURIComponent(slot) + "/fan", { mode });
      if (!result.request) throw new Error("The cloud did not return a command ID.");
      setCommand({ id: result.request, mode, sent: Date.now() });
    } catch (e) {
      setError(e.message);
    } finally {
      setSending(false);
      reload();
    }
  }

  return <article className="device-detail">
    <div className="boxheading">
      <h1>{label}</h1>
      <div className="box-status-actions">
        {openSettings && <button type="button" className="iconbutton" aria-label={"Settings for " + label} onClick={openSettings}><Icon name="settings" /></button>}
      </div>
    </div>
    <div className="device-status"><span className={"state" + (connected ? " active" : "")}><i />{state}</span>
    <p className="last-report">{data.preview ? 'Simulated readings' : timestamp > 0 ? <>Last report <time dateTime={new Date(timestamp).toISOString()}>
      {new Date(timestamp).toLocaleString()}</time></> : "No reports yet"}</p>
    </div>
    {!connected && timestamp > 0 && <p className="stale-note">Last recorded readings</p>}
    <div className="device-overview">
      <ProductView color={profile?.colorHex} state={view} />
      <dl className={"readings" + (!connected ? " stale" : "")}>
        <Metric name="Humidity" icon="humidity" value={data?.humidity} unit="% RH" />
        <Metric name="Temperature" icon="temperature" value={data?.temperature} unit="°C" />
        <Metric icon="filament" {...weightReading(data, connected)} />
        <PrintEstimate grams={view === 'loaded' && connected && data.gramsLive ? data.grams : null}
          placeholder={view === 'empty' ? 'No spool' : 'Awaiting live weight'} />
      </dl>
    </div>
    {view === 'loaded' && !connected && Number.isFinite(data.grams) && <p className="stale-note" role="status">
      Last confirmed weight.
      {data.gramsAt > 0 && <> Recorded {new Date(data.gramsAt).toLocaleString()}.</>}
    </p>}
    {data.bindingSupported && <p className={connected && (view === 'identified' || (view === 'pending' && (data.mountId || data.spoolChanging))) ? 'mount-progress' : 'supporting'} role="status">{weightStatus(data, connected)}</p>}
    {!data.preview && <><div className="device-panels">
    <FilamentPanel key={editorKey} box={data} view={view} profile={profile} onSave={setRecentProfile} editing={editingFilament}
      setEditing={setEditingFilament} tagBusy={tagBusy || data.nfc?.pending} setTagBusy={setTagBusy}
      receipt={view !== 'empty' && !data.spoolChanging && currentUid === writeReceipt?.uid ? writeReceipt : null} setReceipt={setWriteReceipt} connected={connected} reload={reload}>
    <TagPanel box={data} onRead={setRecentProfile} editing={editingFilament}
      busy={tagBusy} setBusy={setTagBusy} connected={connected} reload={reload} />
    </FilamentPanel>
    <section className="box controls">
      <div className="controlheading"><h3>Fan mode</h3><span>Fan {connected ? output.toLowerCase() : "state unknown"}</span></div>
      <div className="segments" role="group" aria-label={label + " fan controls"}>
        {Object.entries(MODES).map(([mode, name]) =>
          <button key={mode} type="button" disabled={!!blocked}
            aria-pressed={data?.mode === mode} onClick={() => control(mode)}>{name}</button>)}
      </div>
      {feedback && <p role="status" className="feedback">{feedback}</p>}
    {data.mode === 'auto' && <HumidityControl key={data.serial} box={data} connected={connected} now={now} reload={reload} />}
    </section>
    </div>
    {(firmware || ota) && <dl className="firmware" aria-label={label + " firmware"}>
      {firmware && <div><dt>Firmware version</dt><dd>{firmware}</dd></div>}
      {ota && <div><dt>Update status</dt><dd>{ota}</dd></div>}
    </dl>}
    <FotaControl key={data.serial} box={data} connected={connected} now={now} reload={reload}/></>}
  </article>;
}

function Install() {
  const [prompt, setPrompt] = useState(null);
  const [showHelp, setShowHelp] = useState(false);
  const [installed, setInstalled] = useState(false);
  useEffect(() => {
    function ready(event) { event.preventDefault(); setPrompt(event); }
    function done() { setInstalled(true); setPrompt(null); setShowHelp(false); }
    setInstalled(matchMedia("(display-mode: standalone)").matches || navigator.standalone === true);
    addEventListener("beforeinstallprompt", ready);
    addEventListener("appinstalled", done);
    if ("serviceWorker" in navigator) navigator.serviceWorker.register("/sw.js").catch(() => {});
    return () => {
      removeEventListener("beforeinstallprompt", ready);
      removeEventListener("appinstalled", done);
    };
  }, []);
  if (installed) return null;
  return <div className="install"><button type="button" className="textbutton"
    aria-expanded={showHelp} onClick={async () => {
      if (!prompt) { setShowHelp(!showHelp); return; }
      try { await prompt.prompt(); await prompt.userChoice; } finally { setPrompt(null); }
    }}>Add to Home Screen</button>
    {showHelp && <p role="status" className="installhelp">On iPhone, tap Share in Safari, then Add to Home Screen. On Android, open the browser menu and choose Install app or Add to Home screen.</p>}
  </div>;
}

function DeviceSettings({box, reload}) {
  const [error, setError] = useState("");
  const [saved, setSaved] = useState(false);
  const [busy, setBusy] = useState(false);
  async function rename(event) {
    event.preventDefault();
    const label = new FormData(event.currentTarget).get("label");
    setBusy(true);
    setError("");
    setSaved(false);
    try {
      await api("/api/devices/" + encodeURIComponent(box.serial), {label}, undefined, "PATCH");
      setSaved(true);
      reload();
    } catch (err) {
      setError(err.message);
    } finally {
      setBusy(false);
    }
  }
  return <section className="box settings-panel">
    <h2>{box.label}</h2>
    <p className="serial">{box.serial}</p>
    <form className="stack" onSubmit={rename}>
      <label>Box name<input name="label" defaultValue={box.label} maxLength={64} required /></label>
      <button className="primary-action" disabled={busy}>Save name</button>
    </form>
    {saved && <p role="status">Name saved.</p>}
    {error && <p role="alert">{error}</p>}
  </section>;
}

export default function Dashboard({account,signOut,onExpired}) {
  const [ownedBoxes, setDevices] = useState(null);
  const [previewState, setPreviewState] = useState('pending');
  const [selectedSlot, setSelectedSlot] = useState(null);
  const [tab, setTab] = useState("monitor");
  const [editing, setEditing] = useState(false);
  const [accountError, setAccountError] = useState("");
  const [error, setError] = useState("");
  const [now, setNow] = useState(0);
  const [refresh, setRefresh] = useState(0);
  const [updates, setUpdates] = useState("connecting");
  const reload = () => setRefresh(t => t + 1);
  useEffect(() => {
    let active = true, inFlight = false, again = false, live = false;
    let timer, request, stopUpdates;
    const settlingSince = new Map();
    async function refreshData() {
      if (document.hidden || !active) return;
      if (inFlight) { again = true; return; }
      clearTimeout(timer);
      inFlight = true;
      // A healthy websocket can outlive a stalled routing webhook.
      let pollDelay = live ? 15000 : 5000;
      request = new AbortController();
      const timeout = setTimeout(() => request.abort(),18_000);
      try {
        const {payload:value} = await api("/api/devices",undefined,request.signal);
        if (!active) return;
        if (!Array.isArray(value)) throw new Error("Unexpected device data format.");
        for (const box of value) {
          const settling = !box.spoolBound && (box.mountId || box.spoolChanging);
          const weightLost = box.spoolBound && !box.gramsLive && !box.tareInvalid;
          if (!live && box.online && box.earlyIdentity && !box.platformEmpty && (settling || weightLost)) {
            const since = settlingSince.get(box.serial) ?? Date.now();
            settlingSince.set(box.serial, since);
            if (Date.now() - since < 30000) pollDelay = 1200;
          } else {
            settlingSince.delete(box.serial);
          }
        }
        setDevices(previous => {
          const bySerial = new Map(previous?.map(box => [box.serial,box]));
          return value.map(box => retainBoundProfile(box,bySerial.get(box.serial)));
        });
        setError("");
      } catch (e) {
        if (!active) return;
        if (e.status === 401) { active = false; stopUpdates?.(); onExpired(); return; }
        setError(e.status ? e.message : "Lost connection to the cloud.");
        // A failed event-triggered read needs a bounded retry even without another event.
        pollDelay = 5000;
      } finally {
        clearTimeout(timeout);
        inFlight = false;
        if (active && !document.hidden) {
          setNow(Date.now());
          if (again) { again = false; clearTimeout(timer); timer = setTimeout(refreshData,100); }
          else timer = setTimeout(refreshData,pollDelay);
        }
      }
    }
    function startUpdates() {
      stopUpdates?.();
      stopUpdates = subscribeUpdates({changed:refreshData,expired:onExpired,status:mode => {
        if (!active) return;
        live = mode === 'live';
        setUpdates(mode);
        clearTimeout(timer);
        if (!live) refreshData();
      }});
    }
    function visibilityChanged() {
      clearTimeout(timer);
      if (document.hidden) { stopUpdates?.(); stopUpdates = undefined; }
      else { startUpdates(); refreshData(); }
    }
    document.addEventListener("visibilitychange",visibilityChanged);
    if (!document.hidden) { startUpdates(); refreshData(); }
    return () => {
      active = false; clearTimeout(timer); request?.abort(); stopUpdates?.();
      document.removeEventListener("visibilitychange",visibilityChanged);
    };
  }, [refresh,onExpired]);
  // Revoke controls locally when a cloud request takes longer than its freshness window.
  useEffect(() => {
    const timer = setInterval(() => setNow(Date.now()), 2000);
    return () => clearInterval(timer);
  }, []);
  const showPreview = process.env.NEXT_PUBLIC_DRYSPOOL_DEMO_PREVIEW === '1' && now > 0 &&
    tab === 'monitor' && new URLSearchParams(window.location.search).get('previewBox') === '1';
  const devices = showPreview && ownedBoxes ? [{
    serial:'local:virtual-preview', slot:'local:virtual-preview', label:'Virtual Demo Box', preview:true,
    ts:now, online:true, humidity:18.4, temperature:24.2, bindingSupported:true,
    platformEmpty:previewState === 'empty', spoolBound:previewState === 'loaded',
    tagPresent:previewState === 'loaded', gramsLive:previewState === 'loaded',
    grams:previewState === 'loaded' ? 420 : null,
    spool:previewState === 'loaded' ? {material:'PETG',colorHex:'#4775B5'} : null,
  }, ...ownedBoxes] : ownedBoxes;
  const selected = selectedSlot === "all" ? null :
    devices?.find(d => d.slot === selectedSlot) || devices?.[0];
  const onlineCount = devices?.filter(d => boxStatus(d, now, error) === "Online").length || 0;
  function navigate(page) {
    setTab(page);
    setEditing(false);
    setSelectedSlot(null);
  }
  function select(box, options = {}) {
    setSelectedSlot(box.slot);
    setEditing(!!options.edit);
    setTab(options.edit ? "devices" : "monitor");
  }
  return <div className="app-shell">
    <aside className="sidebar">
      <Brand />
      <nav className="app-navigation" aria-label="Dashboard">
        {[["monitor","Monitor"],["devices","Devices"],["settings","Settings"]].map(([id,label]) =>
          <button key={id} aria-current={tab === id ? "page" : undefined} onClick={() => navigate(id)}><Icon name={id} /><span>{label}</span></button>)}
      </nav>
      <div className="sidebar-account"><span>Signed in as</span><p>{account.email}</p></div>
    </aside>
    <main className="dashboard-content">
    <header className="brandbar">
      <Brand />
      <Install />
    </header>
    <p className="stale-note" role="status">{updates === "live" ? "Live updates" : updates === "connecting" ? "Connecting to updates…" : updates === "fallback" ? "Live connection interrupted · polling fallback" : "Cloud polling"}</p>
    <div className="toolbar">
      {tab === "monitor" && devices?.length > 0 && <label className="box-picker"><span className="sr-only">Choose box</span>
        <select value={selected?.slot || "all"} onChange={event => setSelectedSlot(event.target.value)}>
          {devices.map(box => <option key={box.slot} value={box.slot}>{box.label}</option>)}
          {devices.length > 1 && <option value="all">All boxes ({devices.length})</option>}
        </select><Icon name="chevron" />
      </label>}
    </div>
    {(tab !== "monitor" || !selected) && <div className="titlebar">
      <div><h1>{tab === "settings" ? "Settings" : "Your boxes"}</h1>
        {tab !== "settings" && devices && <p className="subtitle">{devices.length} {devices.length === 1 ? "box" : "boxes"} · {error ? "status unavailable" : onlineCount + " online"}</p>}
      </div>
    </div>}
    {error && <div className="notice" role="alert">{error}<button onClick={reload}>Retry</button></div>}
    {tab !== "settings" && !devices && !error && <p role="status">Loading your boxes…</p>}
    {tab !== "settings" && devices?.length === 0 && !error && <section className="empty-state">
      <h2>Welcome to DrySpool</h2><p>No boxes are linked to this account.</p>
    </section>}
    {tab === "monitor" && selected && <>
      {selected.preview && <label className="box-picker">Preview spool state
        <select value={previewState} onChange={e=>setPreviewState(e.target.value)}>
          <option value="empty">Empty</option><option value="pending">Identifying</option><option value="loaded">Identified</option>
        </select><Icon name="chevron" /></label>}
      <Box key={selected.serial} data={selected} networkError={!!error} now={now} reload={reload}
        openSettings={selected.preview ? undefined : () => select(selected,{edit:true})} />
    </>}
    {tab === "monitor" && !selected && devices?.length > 0 && <section className="overview" aria-label="Boxes">
      {devices.map(box => {
        const state = boxStatus(box, now, error);
        const live = state === "Online";
        const guidance = live && storageGuidance(visibleProfile(box,box.spool)?.material, box.humidity);
        return <button type="button" key={box.serial} className="summary-card box" onClick={() => select(box)}>
          <strong>{box.label}</strong><span className={"state" + (live ? " active" : "")}><i />{state}</span>
          <span className="summary-readings">
            <SummaryMetric name="Humidity" value={box.humidity} unit="% RH" />
            <SummaryMetric name="Temperature" value={box.temperature} unit="°C" />
            <SummaryMetric {...weightReading(box, live)} />
          </span>
          {guidance?.above && <span className="summary-alert">Above recommended humidity</span>}
          {!live && [box.humidity, box.temperature, box.grams].some(Number.isFinite) && <small>Last recorded</small>}
        </button>;
      })}
    </section>}
    {tab === "devices" && editing && selected && <>
      <button className="textbutton back" onClick={() => setEditing(false)}>← Your boxes</button>
      <DeviceSettings key={selected.serial} box={selected} reload={reload} />
    </>}
    {tab === "devices" && !editing && devices?.length > 0 && <ul className="managed-boxes box">
      {devices.map(box => <li key={box.serial}>
        <div><strong>{box.label}</strong><small>{boxStatus(box, now, error)}</small></div>
        <button className="textbutton" onClick={() => select(box,{edit:true})} aria-label={`Settings for ${box.label}`}>Settings</button>
      </li>)}
    </ul>}
    {tab === "settings" && <section className="box settings-panel">
      <h2>Account</h2><p>{account.email}</p>
      <button className="primary-action" onClick={async () => {
        setAccountError("");
        try { await signOut(); } catch (err) { setAccountError(err.message); }
      }}>Sign out</button>
      {accountError && <p role="alert">{accountError}</p>}
      {(metricsUrl || releasesUrl) && <nav className="cloudlinks settings-section" aria-label="Team cloud tools">
        {metricsUrl && <a href={metricsUrl} target="_blank" rel="noopener noreferrer">Metrics history ↗</a>}
        {releasesUrl && <a href={releasesUrl} target="_blank" rel="noopener noreferrer">Firmware releases ↗</a>}
      </nav>}
    </section>}
  </main>
  </div>;
}
