import {randomInt} from 'node:crypto';
import {ApiError} from './http.mjs';
import {savedFilament} from './filament.mjs';

import {materialTypes} from './tag-materials.mjs';

export function tagState(shadow, now = Date.now()) {
  const tag = shadow.reported?.nfc;
  const sample = shadow.reported?.dryspool;
  if (tag?.api !== 1 || !Number.isSafeInteger(sample?.sample_ms) || sample.nfc_ms !== sample.sample_ms) return null;
  const desired = shadow.desired?.config?.nfc;
  return {
    state: tag.state, uid: /^[0-9a-f]{14}$/i.test(tag.uid) ? tag.uid.toLowerCase() : null,
    name: tag.name || '', brand: tag.brand || '', color: tag.color || '',
    material: materialTypes[tag.type] || null,
    remaining: Number.isFinite(tag.remaining) && tag.remaining >= 0 ? tag.remaining : null,
    request: tag.request || null, outcome: tag.outcome,
    pending: !!desired?.request && desired.request !== tag.request && desired.expires * 1000 > now
  };
}

export async function commandTag(serial, input, read, clock = Date.now) {
  const op = input?.op;
  if (!['scan','init','write'].includes(op)) throw new ApiError(400,'Choose a tag operation.');
  const shadow = await read(serial);
  const now = clock(), tag = tagState(shadow,now);
  const age = now - (shadow.reported?.dryspool?.sample_ms || 0);
  if (!tag || age < -5000 || age >= 45000) throw new ApiError(409,'Wait for the NFC-enabled box to come online.');
  if (tag.pending) throw new ApiError(409,'The box is still processing the previous request.');
  const command = {op, request: randomInt(1,0x7fffffff), expires: Math.floor(now/1000)+45};
  if (op !== 'scan') {
    if (!tag.uid || tag.uid !== input.uid || tag.state !== (op === 'init' ? 'blank' : 'ready'))
      throw new ApiError(409,'Scan the tag again before writing.');
    command.uid = tag.uid;
  }
  if (op === 'write') {
    const profile = savedFilament(shadow.desired?.config?.filament);
    if (!profile || !profile.colorHex) throw new ApiError(400,'Save a filament profile with a color swatch first.');
    const type = Object.entries(materialTypes).find(([,name]) => name === profile.material.toUpperCase());
    if (!type) throw new ApiError(400,'Choose a specific supported material for the tag.');
    if (Buffer.byteLength(profile.brand) > 31) throw new ApiError(400,'Tag brand must fit in 31 UTF-8 bytes.');
    Object.assign(command,{type:Number(type[0]), name:profile.material, color:profile.colorHex, brand:profile.brand});
  }
  await read(serial,{desired:{config:{nfc:command}}});
  return {request:command.request,expires:command.expires};
}
