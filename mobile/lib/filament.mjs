import { ApiError } from './http.mjs';

export const materials = ['PLA', 'PETG', 'ABS', 'ASA', 'TPU', 'PC', 'PVA', 'PA'];

export const specifications = {
  nominalG: {label:'Labeled filament weight', unit:'g', min:1, max:65535},
  emptyG: {label:'Empty spool weight', unit:'g', min:0, max:65535},
  diameter: {label:'Filament diameter', unit:'mm', min:0.01, max:100},
  nozzleMin: {label:'Nozzle minimum', unit:'°C', min:0, max:65535},
  nozzleMax: {label:'Nozzle maximum', unit:'°C', min:0, max:65535},
  bedMin: {label:'Bed minimum', unit:'°C', min:0, max:65535},
  bedMax: {label:'Bed maximum', unit:'°C', min:0, max:65535}
};

function profileSpecs(value) {
  const result = {};
  for (const [key, {label, min, max, unit}] of Object.entries(specifications)) {
    const number = value[key];
    if (number == null || number === '') continue;
    if (!Number.isFinite(number) || number < min || number > max || (unit === '°C' && !Number.isInteger(number))) {
      throw new ApiError(400, 'Check the ' + label.toLowerCase() + ' (' + unit + ').');
    }
    result[key] = number;
  }
  for (const group of ['bed','nozzle']) {
    if (result[group+'Min'] > result[group+'Max']) throw new ApiError(400, 'The ' + group + ' minimum exceeds the maximum.');
  }
  return result;
}

// nRF Cloud merges object patches. Clear absent optional fields from the previous profile.
export function shadowProfile(profile) {
  const patch = {tagUid:null, productName:null, clearEmpty:null, mountId:null, materialType:null, ...profile};
  for (const key of Object.keys(specifications)) patch[key] = profile[key] ?? null;
  return patch;
}

export function filamentProfile(value) {
  return profileFields(value, true);
}

function profileFields(value, manual) {
  if (!value || typeof value !== 'object' || Array.isArray(value)) {
    throw new ApiError(400, 'Enter a filament material and color.');
  }
  const text = (field, limit, required = false) => {
    const raw = value[field];
    if (raw !== undefined && typeof raw !== 'string') throw new ApiError(400, 'Invalid ' + field + '.');
    const result = (raw || '').trim();
    if ((required && !result) || result.length > limit || /[\u0000-\u001f\u007f]/.test(result)) {
      throw new ApiError(400, 'Check the filament ' + field + '.');
    }
    return result;
  };
  const material = text('material', manual ? 40 : 63, manual);
  const color = text('color', 80);
  const brand = text('brand', 80);
  const productName = value.productName == null ? '' : text('productName',63);
  if (new TextEncoder().encode(productName).length > 63) throw new ApiError(400,'Product name must fit in 63 UTF-8 bytes.');
  const colorHex = text('colorHex', 7);
  if (colorHex && !/^#[\da-f]{6}$/i.test(colorHex)) {
    throw new ApiError(400, 'Choose a valid color.');
  }
  if (manual && !color && !colorHex) throw new ApiError(400, 'Enter a color name or choose a swatch.');
  return {material, color: color || colorHex.toUpperCase(), colorHex: colorHex.toUpperCase(), brand,
    ...(productName ? {productName} : {}), ...profileSpecs(value), ...(manual && value.clearEmpty === true && (value.emptyG == null || value.emptyG === '') ? {clearEmpty:true} : {})};
}

export function savedFilament(value) {
  if (!['manual','tag'].includes(value?.source) || value.version !== 1 || !Number.isSafeInteger(value.updatedMs) || value.updatedMs <= 0) return null;
  try {
    return {...profileFields(value, value.source === 'manual'), ...(Number.isSafeInteger(value.mountId) && value.mountId>0 ? {mountId:value.mountId} : {}), ...(/^[a-f0-9]{14}$/.test(value.tagUid) ? {tagUid:value.tagUid} : {}), source: value.source, version: 1, updatedMs: value.updatedMs};
  } catch {
    return null;
  }
}

export function currentFilament(config) {
  const edited = savedFilament(config?.filament);
  const scanned = savedFilament(config?.readFilament);
  return scanned && (!edited || scanned.updatedMs > edited.updatedMs) ? scanned : edited;
}
