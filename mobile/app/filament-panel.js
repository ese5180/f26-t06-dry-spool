"use client";

import { useId, useState } from 'react';
import { SpecInputs, SpecSummary } from './filament-specs';
import { materials } from '../lib/filament.mjs';
import { storageGuidance, storageSource } from '../lib/storage.mjs';
import { api } from './client-api';

export default function FilamentPanel({box, profile: spool, onSave, editing, setEditing, tagBusy, connected, reload}) {
  const materialId = useId();
  const [draft, setDraft] = useState(null);
  const [saving, setSaving] = useState(false);
  const [error, setError] = useState('');
  const [message, setMessage] = useState('');
  const guidance = storageGuidance(spool?.material, connected ? box.humidity : null);
  const custom = draft && !materials.includes(draft.material);

  function edit() {
    setDraft({...spool, expectedUid:box.nfc?.uid ?? null, productName: spool?.productName || '', material: spool?.material || 'PLA', color: spool?.colorHex || spool?.color || '',
      colorHex: spool?.colorHex || '', brand: spool?.brand || ''});
    setError('');
    setMessage('');
    setEditing(true);
  }
  function field(name, value) {setDraft(previous => ({...previous, [name]: value}));}
  async function save(event) {
    event.preventDefault();
    setSaving(true);
    setError('');
    try {
      const {payload} = await api('/api/devices/' + encodeURIComponent(box.serial) + '/filament',
        {profile: draft}, undefined, 'PUT');
      onSave(payload.profile);
      setEditing(false);
      setMessage('Filament profile saved.');
      reload();
    } catch (err) {
      setError(err.message);
    } finally {
      setSaving(false);
    }
  }

  return <section className="box spool-panel" aria-label="Filament information">
    <div className="section-title"><h3>Filament</h3>
      {!editing && <button type="button" className="edit-profile" disabled={tagBusy} onClick={edit}>Edit filament</button>}
    </div>
    {editing ? <form className="stack filament-editor" aria-label="Edit filament" onSubmit={save}>
      <fieldset className="spec-section" disabled={saving}><legend>Filament identity</legend>
      <div className="spec-grid">
      <label className="spec-wide">Product name<input value={draft.productName} maxLength={63}
        placeholder="e.g. PETG Galaxy Black" onChange={event => field('productName',event.target.value)} /></label>
      <label>Brand<input value={draft.brand} list={materialId+'brands'} maxLength={80}
        placeholder="Select or enter brand" onChange={event => field('brand',event.target.value)} />
        <datalist id={materialId+'brands'}>{['Prusament','Polymaker','Bambu Lab','eSUN','Overture'].map(b => <option key={b}>{b}</option>)}</datalist>
      </label>
      <div className="material-field"><label htmlFor={materialId}>Material</label><select id={materialId} value={custom ? 'custom' : draft.material}
        disabled={saving} onChange={event => field('material', event.target.value === 'custom' ? '' : event.target.value)}>
        {materials.map(material => <option key={material}>{material}</option>)}
        <option value="custom">Other material</option>
      </select></div>
      {custom && <label>Material name<input value={draft.material} maxLength={40} required disabled={saving}
        placeholder="e.g. PA11-CF" onChange={event => field('material', event.target.value)} /></label>}
      </div>
      {!draft.colorHex && <label>Color name<input value={draft.color} maxLength={80}
        disabled={saving} placeholder="e.g. Galaxy Black" onChange={event => field('color', event.target.value)} /></label>}
      <div className="color-choice">
        <label>Color swatch <span className="field-hint">Optional</span>
          <input type="color" aria-label="Color swatch" value={draft.colorHex || '#FF823B'} disabled={saving}
            onChange={event => {const hex = event.target.value.toUpperCase(); setDraft({...draft, colorHex:hex, color:hex});}} />
        </label>
        <span>{draft.colorHex || 'Not set'}</span>
        {draft.colorHex && <button type="button" className="textbutton" disabled={saving}
          onClick={() => setDraft({...draft, colorHex:'', color:''})}>Remove swatch</button>}
      </div>
      </fieldset>
      <SpecInputs draft={draft} field={field} disabled={saving} id={materialId} />
      {error && <p className="profile-error" role="alert">{error}</p>}
      <div className="actions"><button className="primary-action" disabled={saving}>{saving ? 'Saving…' : 'Save filament'}</button>
        <button type="button" className="textbutton" disabled={saving} onClick={() => {setEditing(false); setError('');}}>Cancel</button></div>
    </form> : <>
      <p className="profile-source">{!spool ? 'No profile' : spool.detected ? 'Detected on box' : spool.source === 'tag' ? 'Read from tag' : 'Manual profile'}</p>
      {spool ? <>
        {spool.productName && spool.productName.toLowerCase() !== spool.material?.toLowerCase() && <h4 className="spool-name">{spool.productName}</h4>}
        <div className="filament-profile"><strong>{spool.material || 'Material unknown'}</strong>
          <span className="filament-color">{spool.colorHex && <i className="color-swatch" style={{backgroundColor: spool.colorHex}} />}{spool.colorHex ? <span className="sr-only">{spool.colorHex}</span> : spool.color || 'Color not set'}</span>
          {spool.brand && <span>{spool.brand}</span>}</div>
        {spool.nominalG != null && <p className="supporting">Labeled weight · {spool.nominalG} g</p>}
        <details className="filament-details"><summary>Details &amp; storage guide</summary>
        <SpecSummary profile={spool} />
        {box.nfc?.state === 'ready' && box.nfc.remaining != null &&
          <p className="supporting">Last tag weight · {box.nfc.remaining} g remaining</p>}
        {guidance ? <div className={'storage-advice' + (guidance.above ? ' alert' : '')}>
          <strong>Storage guide: below {guidance.max}% RH</strong>
          <span>{guidance.above === null ? 'Waiting for a fresh humidity reading.' : guidance.above ? 'Above the recommended limit.' : 'Within the recommended limit.'} {guidance.note || ''}</span>
        </div> : <p className="supporting">No verified storage limit for this material yet.</p>}
        {guidance && <p className="source-note">Storage recommendation, not the fan control threshold. Source: <a href={storageSource} target="_blank" rel="noopener noreferrer">Prusa ↗</a></p>}
        </details>
      </> : <p className="supporting">Add your filament’s material and color to keep track of this spool.</p>}

      {message && spool?.source === 'manual' && <p className="profile-saved" role="status">{message}</p>}
    </>}
  </section>;
}
