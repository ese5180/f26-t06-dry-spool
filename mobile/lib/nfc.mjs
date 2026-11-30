import {randomInt} from 'node:crypto';
import {ApiError} from './http.mjs';
import {currentFilament, savedFilament, shadowProfile, specifications, filamentProfile} from './filament.mjs';

import {materialTypes} from './tag-materials.mjs';

export function tagState(shadow, now = Date.now()) {
  const tag = shadow.reported?.nfc;
  const sample = shadow.reported?.dryspool;
  if (![1,2,3,4].includes(tag?.api) || !Number.isSafeInteger(sample?.sample_ms) || sample.nfc_ms !== sample.sample_ms) return null;
  const desired = shadow.desired?.config?.nfc;
  return {
    canProvision: tag.api >= 3, canReset: tag.api >= 4, resetPending: tag.resetPending === true,
    specs: tag.api >= 2 ? Object.fromEntries(Object.keys(specifications)
      .filter(key => Number.isFinite(tag[key]) && tag[key] >= specifications[key].min)
      .map(key => [key,Number(tag[key].toFixed(4))])) : {},
    state: tag.state, uid: /^[0-9a-f]{14}$/i.test(tag.uid) ? tag.uid.toLowerCase() : null,
    name: tag.name || '', brand: tag.brand || '', color: tag.color || '',
    material: materialTypes[tag.type] || null,
    remaining: Number.isFinite(tag.remaining) && tag.remaining >= 0 ? tag.remaining : null,
    request: tag.request || null, outcome: tag.outcome,
    pending: !!desired?.request && desired.request !== tag.request && desired.expires * 1000 > now
  };
}

function tagProfile(tag, updatedMs, strict = false) {
  if (tag?.state !== 'ready' || !tag.uid) return null;
  const colorHex = /^#[0-9a-f]{6}([0-9a-f]{2})?$/i.test(tag.color) ? tag.color.slice(0,7).toUpperCase() : '';
  if (!(tag.material || tag.name || colorHex || tag.brand || Object.keys(tag.specs).length)) return null;
  const profile = savedFilament({material:tag.material || '', productName:tag.name, ...tag.specs,
    brand:tag.brand, color:colorHex, colorHex, tagUid:tag.uid, source:'tag', version:1, updatedMs});
  if (!profile && strict) throw new ApiError(422,'The tag has invalid filament information.');
  return profile;
}

// Resolve this on the server for both the displayed spool and a subsequent write.
// An automatic detection reads the reported shadow without issuing another RF command.
export function displayedFilament(shadow, tag = tagState(shadow)) {
  const saved = currentFilament(shadow.desired?.config);
  if (saved?.tagUid && saved.tagUid === tag?.uid) return saved;
  const reportedMs = (shadow.metadata?.reported?.nfc?.uid?.timestamp || 0) * 1000;
  // Profiles saved by an older dashboard have no UID. Respect a more recent
  // edit until the reader reports another observation.
  if (saved && !saved.tagUid && saved.updatedMs >= reportedMs) return saved;
  const detected = tagProfile(tag, reportedMs || shadow.reported?.dryspool?.sample_ms);
  return detected ? {...detected, detected:true} : saved;
}

export async function commandTag(serial, input, read, clock = Date.now) {
  const op = input?.op;
  if (!['scan','init','write','provision','replace','change'].includes(op)) throw new ApiError(400,'Choose a tag operation.');
  const shadow = await read(serial);
  const now = clock(), tag = tagState(shadow,now);
  const age = now - (shadow.reported?.dryspool?.sample_ms || 0);
  if (!tag || age < -5000 || age >= 45000) throw new ApiError(409,'Wait for the NFC-enabled box to come online.');
  if (tag.pending) throw new ApiError(409,'The box is still processing the previous request.');
  const command = {op, request: randomInt(1,0x7fffffff), expires: Math.floor(now/1000)+45};
  if (op === 'change' && shadow.reported?.dryspool?.binding_api !== 1) throw new ApiError(409,'Update the box firmware to change spools here.');
  if (op !== 'scan' && op !== 'change') {
    if (!tag.uid || tag.uid !== input.uid || (tag.state !== (['init','provision'].includes(op) ? 'blank' : 'ready') && !(op === 'replace' && tag.resetPending)))
      throw new ApiError(409,'Scan the tag again before writing.');
    command.uid = tag.uid;
  }
  if (op === 'replace' && (!tag.canReset || input.confirmUid !== tag.uid))
    throw new ApiError(409,'Confirm the current tag UID to reset this spool.');
  if (op === 'write' || op === 'provision' || op === 'replace') {
    const profile = op === 'replace' ? filamentProfile(input.profile) : displayedFilament(shadow,tag);
    if (!profile || !profile.colorHex) throw new ApiError(400,'Save a filament profile with a color swatch first.');
    const type = Object.entries(materialTypes).find(([,name]) => name === profile.material.toUpperCase());
    if (!type) throw new ApiError(400,'Choose a specific supported material for the tag.');
    if (Buffer.byteLength(profile.brand) > 31) throw new ApiError(400,'Tag brand must fit in 31 UTF-8 bytes.');
    const keys = Object.keys(specifications);
    if (shadow.reported.nfc.api >= 2) {
      command.specs = Object.fromEntries(keys.map(key => [key,profile[key] ?? null]));
    } else if (keys.some(key => profile[key] != null)) {
      throw new ApiError(409,'Update the box firmware to write weights and print settings.');
    }
    Object.assign(command,{type:Number(type[0]), name:profile.productName || (op === 'replace' ? profile.material : tag.name || profile.material), color:profile.colorHex, brand:profile.brand});
  }
  if (op === 'provision' || op === 'replace') {
    if (!tag.canProvision) throw new ApiError(409,'Update the box firmware to initialize a new spool.');
    if (!Number.isSafeInteger(input.initialG) || input.initialG < (op === 'replace' ? 0 : 1) || input.initialG > 5000)
      throw new ApiError(400,'Enter a valid whole-gram initial remaining weight (new spool: 1–5000; reset: 0–5000).');
    command.initialG = input.initialG;
    // New, unused spool: nominal capacity and initial remaining are the same.
    if (op === 'provision') command.specs.nominalG = input.initialG;
    else {
      if (!Number.isFinite(command.specs.nominalG) || command.specs.nominalG < 1 || input.initialG > command.specs.nominalG)
        throw new ApiError(400,'Enter the full filament capacity, at least as large as its remaining weight.');
      command.confirmUid = tag.uid;
    }
  }
  await read(serial,{desired:{config:{nfc:command}}});
  return {request:command.request,expires:command.expires};
}

const errors = {
  range: 'Check the spool weights and temperature ranges against the current tag.',
  absent: 'No tag found. Place one tag on the reader and try again.',
  changed: 'The tag changed. Read the current tag before writing.',
  expired: 'The command expired. Try again.',
  busy: 'Reader busy. Leave one tag on the reader and try again.',
  locked: 'This tag is write-protected.',
  unsupported: 'This tag format is unsupported.'
};

export async function performTagAction(serial, input, read, clock = Date.now,
  delay = ms => new Promise(resolve => setTimeout(resolve, ms))) {
  const importing = input?.op === 'read';
  const started = clock();
  const command = await commandTag(serial, importing ? {op:'scan'} : input, read, clock);
  if (!importing && input?.wait !== true) return command;

  while (clock() < command.expires * 1000 + 3000) {
    await delay(1500);
    const shadow = await read(serial);
    const config = shadow.desired?.config;
    if (config?.nfc?.request !== command.request) {
      if (config?.nfc?.expires > command.expires) throw new ApiError(409, 'Another tag operation started. Read again.');
      continue;
    }
    const tag = tagState(shadow, clock());
    if (tag?.request !== command.request) continue;
    if (tag.outcome !== 'ok') throw new ApiError(409, errors[tag.outcome] || 'Tag operation failed. Try again.');
    if (!importing && ['provision','replace'].includes(input.op)) {
      if (tag.state !== 'ready' || tag.uid !== input.uid || tag.remaining !== input.initialG ||
          tag.specs.nominalG !== (input.op === 'replace' ? input.profile.nominalG : input.initialG))
        throw new ApiError(409,'The tag changed after setup. Read it again to check its weight.');
      const profile = tagProfile(tag,started,true);
      // Do not leave an older manually entered capacity masking the new tag value.
      if (profile && (currentFilament(config)?.updatedMs || 0) < started) {
        await read(serial,{desired:{config:{readFilament:shadowProfile(profile)}}});
        return {...command,state:tag.state,profile};
      }
      return {...command,state:tag.state};
    }
    if (!importing) {
      const brandKept = input.op === 'write' && !config.nfc.brand && Boolean(tag.brand);
      return {...command, state:tag.state, brandKept};
    }
    if (tag.state === 'blank') return {...command, state:'blank'};
    if (tag.state !== 'ready' || !tag.uid) throw new ApiError(409, 'Tag changed. Read again.');
    const profile = tagProfile(tag,started,true);
    if (!profile) return {...command, state:'empty'};
    if ((currentFilament(config)?.updatedMs || 0) >= started) {
      throw new ApiError(409, 'The filament profile changed during the read. Read again to replace it.');
    }
    // Keep imports separate so a slow device receipt cannot overwrite a newer manual edit.
    await read(serial, {desired:{config:{readFilament:shadowProfile(profile)}}});
    return {...command, state:'ready', profile};
  }
  throw new ApiError(504, 'No confirmation from the box. Read again to check the tag.');
}
