"use client";

import { useId, useState } from 'react';
import { SpecInputs, SpecSummary } from './filament-specs';
import { materials } from '../lib/filament.mjs';
import { storageGuidance, storageSource } from '../lib/storage.mjs';
import { api } from './client-api';

// Tags carry RGB values. Show a broad color family next to the exact swatch.
function colorName(hex) {
  const [r,g,b] = hex.slice(1).match(/../g).map(v => parseInt(v,16)/255);
  const hi = Math.max(r,g,b), lo = Math.min(r,g,b), range = hi-lo;
  if (hi < 0.13) return 'Black';
  if (lo > 0.91) return 'White';
  if (range < 0.10) return 'Gray';
  const h = ((hi === r ? (g-b)/range : hi === g ? 2+(b-r)/range : 4+(r-g)/range)*60+360)%360;
  if (h < 15 || h >= 345) return 'Red';
  if (h < 48) return hi < 0.65 ? 'Brown' : 'Orange';
  if (h < 68) return 'Yellow';
  if (h < 165) return 'Green';
  if (h < 195) return 'Cyan';
  if (h < 255) return 'Blue';
  if (h < 295) return 'Purple';
  return 'Pink';
}

export default function FilamentPanel({box, view, profile: spool, onSave, editing, setEditing, tagBusy, setTagBusy, receipt, setReceipt, connected, reload, children}) {
  const materialId = useId();
  const [draft, setDraft] = useState(null);
  const [saving, setSaving] = useState(false);
  const [error, setError] = useState('');
  const [message, setMessage] = useState('');
  const guidance = storageGuidance(spool?.material, connected ? box.humidity : null);
  const custom = draft && !materials.includes(draft.material);

  const path='/api/devices/'+encodeURIComponent(box.serial);
  const mountedUid=box.nfc?.uid || box.boundUid || null;

  const writableNow = connected && box.nfc?.uid && ['ready','blank'].includes(box.nfc.state) &&
    (!box.spoolBound || box.tagPresent);

  async function writeSaved({uid, version, newSpool}, retry) {
    const target = {uid, version, newSpool};
    setTagBusy(true);
    const pending = {...target,text:retry ? 'Checking the tag…' : 'Profile saved. Writing to tag…'};
    setReceipt(pending);
    // Ignore a late response once removal, a different UID or a new edit clears this operation.
    const finish = result => setReceipt(current => current === pending ? {...target,...result} : current);
    try {
      await api(path+'/nfc',{op:'writeSaved',uid:target.uid,profileVersion:target.version,
        newSpool:target.newSpool,retry},AbortSignal.timeout(135000));
      finish({text:'Saved to tag ✓'});
    } catch (err) {
      finish({failed:true,text:'Profile saved. Tag write unconfirmed. '+err.message});
    } finally {setTagBusy(false);reload();}
  }

  function edit() {
    setDraft({...(spool || box.tagWeights), expectedUid:mountedUid, writeTag:Boolean(writableNow), expectedMount:box.mountId, newSpool:box.nfc?.state==='blank', productName: spool?.productName || '', material: spool?.material || 'PLA', color: spool?.colorHex || spool?.color || '',
      colorHex: spool?.colorHex || '', brand: spool?.brand || ''});
    setError('');
    setMessage('');
    setReceipt(null);
    setEditing(true);
  }
  function field(name, value) {setDraft(previous => ({...previous, [name]: value}));}
  async function save(event) {
    event.preventDefault();
    if (draft.writeTag && !draft.colorHex) {setError('Choose a color swatch for the tag.');return;}
    setSaving(true);
    setError('');
    try {
      const {payload} = await api('/api/devices/' + encodeURIComponent(box.serial) + '/filament',
        {profile: draft}, undefined, 'PUT');
      onSave(payload.profile);
      setEditing(false);
      if (draft.writeTag && payload.profile.tagUid) {
        await writeSaved({uid:payload.profile.tagUid,version:payload.profile.updatedMs,newSpool:draft.newSpool},false);
      } else {setMessage('Profile saved.');}
      reload();
    } catch (err) {
      setError(err.message);
    } finally {
      setSaving(false);
    }
  }

  return <section className="box spool-panel" aria-label="Filament information">
    <div className="section-title"><h3>Filament</h3>
      {!editing && view !== 'empty' && !box.spoolChanging && <button type="button" className="edit-profile" disabled={tagBusy} onClick={edit}>Edit filament</button>}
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
        <label>Color swatch <span className="field-hint">{draft.writeTag ? 'Required for tag' : 'Optional'}</span>
          <input type="color" aria-label="Color swatch" value={draft.colorHex || '#FF823B'} disabled={saving}
            onChange={event => {const hex = event.target.value.toUpperCase(); setDraft({...draft, colorHex:hex, color:hex});}} />
        </label>
        <span>{draft.colorHex || 'Not set'}</span>
        {draft.colorHex && <button type="button" className="textbutton" disabled={saving}
          onClick={() => setDraft({...draft, colorHex:'', color:''})}>Remove swatch</button>}
      </div>
      </fieldset>
      <SpecInputs draft={draft} field={field} disabled={saving} id={materialId} />
      {draft.newSpool && <p className="supporting">Blank tag setup uses the labeled net weight as the initial remaining weight for a new, unused spool.</p>}
      {error && <p className="profile-error" role="alert">{error}</p>}
      <div className="actions"><button className="primary-action" disabled={saving}>{saving ? 'Saving…' : draft.writeTag ? 'Save & write to tag' : 'Save profile'}</button>
        <button type="button" className="textbutton" disabled={saving} onClick={() => {setEditing(false); setError('');}}>Cancel</button></div>
    </form> : <>
      {message && <p className="supporting" role="status">{message}</p>}
      {receipt && <div role="status" className={receipt.failed ? 'profile-error' : 'profile-saved'}>{receipt.text}
        {receipt.failed && <button type="button" className="textbutton" disabled={!connected || tagBusy || (mountedUid && mountedUid!==receipt.uid)}
          onClick={()=>writeSaved(receipt,true)}>Retry write</button>}</div>}
      {spool && <p className="profile-source">{spool.detected ? 'Detected on box' : spool.source === 'tag' ? 'Read from tag' : 'Manual profile'}</p>}
      {spool ? <>
        <div className="filament-profile"><strong>{spool.material || 'Material unknown'}</strong>
          <span className="filament-color" title={spool.colorHex}>{spool.colorHex && <i className="color-swatch" style={{backgroundColor: spool.colorHex}} />}{spool.colorHex ? colorName(spool.colorHex) : spool.color || 'Color not set'}</span></div>
        {(spool.brand || spool.productName) && <p className="supporting">{[spool.brand,spool.productName].filter(Boolean).join(' · ')}</p>}
        <SpecSummary profile={spool} tagSavedG={box.tagSavedG} />
        <details className="filament-details"><summary>Storage guidance</summary>
        {guidance ? <div className={'storage-advice' + (guidance.above ? ' alert' : '')}>
          <strong>Storage guide: below {guidance.max}% RH</strong>
          <span>{guidance.above === null ? 'Waiting for a fresh humidity reading.' : guidance.above ? 'Above the recommended limit.' : 'Within the recommended limit.'} {guidance.note || ''}</span>
        </div> : <p className="supporting">No verified storage limit for this material yet.</p>}
        {guidance && <p className="source-note">Storage recommendation from <a href={storageSource} target="_blank" rel="noopener noreferrer">Prusa ↗</a></p>}
        </details>
        {['diameter','nozzleMin','nozzleMax','bedMin','bedMax'].some(key => spool[key] != null) &&
          <details className="filament-details"><summary>Print settings</summary><SpecSummary profile={spool} print /></details>}
      </> : <p className="supporting">{view === 'empty' ? 'No spool' : view === 'pending' ? 'Waiting for spool identification' : 'No filament profile available'}</p>}

      {!spool && view === 'loaded' && box.boundUid &&
        <SpecSummary profile={box.tagWeights || {}} tagSavedG={box.tagSavedG} />}
      {children}
    </>}
  </section>;
}
