import {timingSafeEqual, randomUUID} from 'node:crypto';
import {ApiError} from './http.mjs';
import {validSerial} from './ownership.mjs';

export function verifyRoutingToken(supplied, expected) {
  if (!expected || expected.length < 32) throw new ApiError(503, 'Message routing is not configured.');
  const a = Buffer.from(supplied || ''), b = Buffer.from(expected);
  if (a.length !== b.length || !timingSafeEqual(a,b)) throw new ApiError(401, 'Invalid routing token.');
}

export function changedDevices(envelope) {
  if (envelope?.type !== 'device.messages') return [];
  if (!Array.isArray(envelope.messages) || envelope.messages.length > 1000)
    throw new ApiError(400, 'Invalid message batch.');
  return [...new Set(envelope.messages.filter(m => validSerial(m?.deviceId) &&
    typeof m.topic === 'string' && /\/shadow\/update\/(documents|delta)$/.test(m.topic))
    .map(m => m.deviceId))];
}

export async function publishInvalidations(db, serials) {
  if (!serials.length) return;
  // Ignore boxes not registered in DrySpool. Do not trust webhook state or ordering:
  // clients fetch the authoritative shadow on notification, including duplicates.
  const {data, error} = await db.from('dryspool_devices').select('serial').in('serial',serials);
  if (error) throw new ApiError(503, 'Event storage unavailable.');
  if (!data.length) return;
  const {error: failed} = await db.from('dryspool_device_events').upsert(data.map(({serial}) =>
    ({serial, nonce:randomUUID(), updated_at:new Date().toISOString()})));
  if (failed) throw new ApiError(503, 'Event storage unavailable.');
}
