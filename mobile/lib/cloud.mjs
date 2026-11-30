import { randomInt } from 'node:crypto';
import { ApiError } from './http.mjs';
import { validSerial } from './ownership.mjs';
import { filamentProfile, shadowProfile } from './filament.mjs';

import {tagState, displayedFilament} from './nfc.mjs';

const modes = ['auto', 'on', 'off'];
const phases = ['queued', 'checking', 'transferring', 'restarting', 'idle', 'failed', 'up_to_date'];
const finite = n => Number.isFinite(n) ? n : null;

export function device(slot, shadow, now = Date.now()) {
  const sample = shadow.reported?.dryspool || {};
  const ts = Number.isSafeInteger(sample.sample_ms) ? sample.sample_ms : 0;
  const online = ts > 0 && now - ts >= -5000 && now - ts < 45000;
  const desired = shadow.desired?.config?.fan;
  const ack = shadow.reported?.config?.fan;
  const pending = Boolean(desired?.request > 0 && desired.expires * 1000 > now &&
    !(ack?.request === desired.request && ack.mode === desired.mode && ack.expires === desired.expires));
  const env = sample.env_valid === true;
  const liveWeight = sample.grams_valid === true && sample.platform_empty !== true && (sample.binding_api !== 1 || (sample.spool_bound === true && sample.spool_changing !== true));
  const fan = sample.fan_valid === true && typeof sample.fan_on === 'boolean' ? sample.fan_on : null;
  const nfc = tagState(shadow,now);
  const spool = displayedFilament(shadow,nfc);
  return {
    slot, device: 'DrySpool ' + slot, ts, online, pending, desired: desired?.mode ?? null,
    desiredId: desired?.request ?? null,
    temperature: env && Number.isFinite(sample.temperature_mc) ? sample.temperature_mc / 1000 : null,
    humidity: env && Number.isFinite(sample.humidity_mpct) ? sample.humidity_mpct / 1000 : null,
    grams: liveWeight ? finite(sample.filament_g)
      : (Number.isSafeInteger(sample.last_weight_ms) && sample.last_weight_ms > 0 ? finite(sample.last_weight_g) : null),
    gramsLive: liveWeight && online,
    gramsAt: liveWeight ? ts : (Number.isSafeInteger(sample.last_weight_ms) ? sample.last_weight_ms : null),
    fan, spool,
    nfc,
    bindingSupported: sample.binding_api === 1,
    spoolBound: sample.spool_bound === true, tagPresent: sample.tag_present === true,
    spoolChanging: sample.spool_changing === true,
    platformEmpty: sample.platform_empty === true,
    boundUid: /^[0-9a-f]{14}$/i.test(sample.bound_uid || '') ? sample.bound_uid.toLowerCase() : null,
    humidityControl: sample.humidity_api === 1,
    rhOff: finite(sample.rh_off), rhOn: finite(sample.rh_on),
    humidityRequest: sample.humidity_request ?? null, humidityError: sample.humidity_error ?? null,
    mode: modes.includes(sample.mode) ? sample.mode : null,
    firmware: typeof sample.firmware === 'string' ? sample.firmware : null,
    ota: phases.includes(sample.ota) ? sample.ota : null,
    otaControl: sample.ota_api === 1 && Number.isInteger(sample.ota_boot) && sample.ota_boot > 0,
    otaBoot: sample.ota_boot ?? null, otaRequest: sample.ota_request ?? null,
    otaError: sample.ota_error ?? null,
    otaPending: shadow.desired?.config?.fota?.boot === sample.ota_boot &&
      shadow.desired?.config?.fota?.expires * 1000 > now &&
      shadow.desired?.config?.fota?.request !== sample.ota_request,
    request: Number.isInteger(sample.request) ? sample.request : null,
    control: online && sample.fan_api === 1 && fan !== null
  };
}

export async function saveFilament(id, value, read = readShadow, clock = Date.now) {
  const fields = filamentProfile(value);
  const tag = tagState(await read(id),clock());
  const uid = tag?.uid ?? null;
  if (value.expectedUid !== undefined && value.expectedUid !== uid) {
    throw new ApiError(409,'The spool changed while you were editing. Cancel and reopen Edit filament for the current spool.');
  }
  const profile = {...fields, ...(uid ? {tagUid:uid} : {}), source: 'manual', version: 1, updatedMs: clock()};
  // Merge only metadata; never replace fan commands or reported sensor state.
  await read(id, {desired: {config: {filament: shadowProfile(profile)}}});
  return profile;
}

async function cloudRequest(path, patch, send) {
  const { NRF_ORG, NRF_PROJECT, DRYSPOOL_OAT } = process.env;
  if (![NRF_ORG, NRF_PROJECT, DRYSPOOL_OAT].every(Boolean)) {
    throw new ApiError(503, 'Set the nRF Cloud project and server token.');
  }
  const url = 'https://api.nrfcloud.com/v1/organizations/' + encodeURIComponent(NRF_ORG) +
    '/projects/' + encodeURIComponent(NRF_PROJECT) + path;
  let res;
  try {
    res = await send(url, {
      method: patch ? 'PATCH' : 'GET', headers: {
        Authorization: 'Bearer ' + DRYSPOOL_OAT, 'Content-Type': 'application/json'
      }, body: patch ? JSON.stringify(patch) : undefined,
      cache: 'no-store', redirect: 'error', signal: AbortSignal.timeout(8000)
    });
    if (res.ok) return patch ? undefined : await res.json();
  } catch {
    throw new ApiError(502, 'Lost connection to nRF Cloud. Refresh to try again.');
  }
  throw new ApiError(502, `nRF Cloud request failed (HTTP ${res.status}).`);
}

export function readShadow(id, patch, send = fetch) {
  if (!validSerial(id)) throw new ApiError(400, 'Invalid device ID.');
  return cloudRequest('/long-range/devices/' + encodeURIComponent(id) + '/state', patch, send);
}

export async function ownedCard({serial,label}, read = readShadow) {
  let shadow = {};
  let error;
  try {
    shadow = await read(serial);
  } catch (err) {
    error = err instanceof ApiError ? err.message : 'Could not read the cloud state.';
  }
  return { ...device('id-' + serial, shadow), serial, label, error };
}

export async function commandSerial(id, mode, read = readShadow, clock = Date.now) {
  if (!modes.includes(mode)) throw new ApiError(400, 'Invalid fan mode.');
  const shadow = await read(id);
  const now = clock();
  const current = device('id-' + id, shadow, now);
  if (!current.control) throw new ApiError(409, 'Wait for a fresh reading and a ready fan before sending a command.');
  if (current.pending) throw new ApiError(409, 'Waiting for the box to confirm the previous command.');
  const request = randomInt(1, 0x7fffffff);
  const expires = Math.floor(now / 1000) + 45;
  await read(id, { desired: { config: { fan: { mode, request, expires } } } });
  return { request, expires };
}

export async function setHumidity(id, off, on, read = readShadow, clock = Date.now) {
  if (!Number.isInteger(off) || !Number.isInteger(on) || off < 0 || on > 100 || off >= on)
    throw new ApiError(400, 'Use whole percentages: 0 ≤ off < on ≤ 100.');
  const shadow = await read(id); const now = clock(); const current = device('id-'+id,shadow,now);
  if (!current.online || !current.humidityControl) throw new ApiError(409,'Wait for an online box with humidity control support.');
  const pending = shadow.desired?.config?.humidity;
  if (pending?.request && pending.expires*1000>now && current.humidityRequest!==pending.request)
    throw new ApiError(409,'Waiting for the previous humidity setting to be confirmed.');
  const request=randomInt(1,0x7fffffff), expires=Math.floor(now/1000)+45;
  await read(id,{desired:{config:{humidity:{off,on,request,expires}}}});
  return {request,expires};
}

export async function ownedFleet(boxes, read = readShadow) {
  const rows = [];
  for (let i = 0; i < boxes.length; i += 8) {
    rows.push(...await Promise.all(boxes.slice(i, i + 8).map(box => ownedCard(box, read))));
  }
  return rows;
}

export async function startFota(id, confirm, read=readShadow, clock=Date.now) {
 if (confirm !== true) throw new ApiError(400,'Confirm the update and automatic restart first.');
 const now=clock(), shadow=await read(id), d=device('id-'+id,shadow,now);
 if (!d.online || !d.otaControl) throw new ApiError(409,'Wait for an online box with web firmware updates enabled.');
 if (d.otaPending || ['queued','checking','transferring','restarting'].includes(d.ota))
  throw new ApiError(409,'A firmware update request is already in progress.');
 const command={op:'install',request:randomInt(1,0x7fffffff),expires:Math.floor(now/1000)+45,boot:d.otaBoot};
 await read(id,{desired:{config:{fota:command}}});
 return command;
}
