"use client";
import {useEffect, useState} from 'react';
import {SpecInputs} from './filament-specs';
import {materials} from '../lib/filament.mjs';
import {api} from './client-api';

export default function TagPanel({box, onRead, editing, busy, setBusy, connected, reload}) {
  const [status, setStatus] = useState('');
  const [initialG, setInitialG] = useState('1000');
  const [resetDraft, setResetDraft] = useState(null);
  const [confirmed, setConfirmed] = useState(false);
  const tag = box.nfc;
  useEffect(() => { setStatus(''); setInitialG('1000'); setResetDraft(null); setConfirmed(false); }, [box.serial, tag?.uid]);
  if (!tag || editing) return null;
  const blank = tag.state === 'blank';
  const canReuse = tag.canReset && tag.uid && (tag.state === 'ready' || tag.resetPending);
  const grams = Number(initialG);
  const disabled = editing || busy || tag.pending || !connected;

  function resetField(key,value) { setResetDraft(previous => ({...previous,[key]:value})); }
  async function run(op) {
    setBusy(true);
    setStatus(op === 'read' ? 'Reading tag…' : 'Resetting this spool…');
    try {
      const {payload} = await api('/api/devices/' + encodeURIComponent(box.serial) + '/nfc',
        {op, uid:tag.uid, wait:true, ...(op === 'replace' ? {initialG:grams,confirmUid:confirmed ? tag.uid : '',profile:resetDraft} : {})}, AbortSignal.timeout(80000));
      if (payload.profile) onRead(payload.profile);
      if (op === 'replace') { setResetDraft(null); setConfirmed(false); }
      if (op === 'read') {
        setStatus(payload.profile ? 'Filament updated from tag.' : payload.state === 'blank'
          ? 'Blank tag. Save the filament details, then set up your new spool.' : 'No filament details on this tag.');
      } else {
        setStatus('Tag replaced and verified. Keep the new spool still on the holder.');
      }
    } catch (error) {
      setStatus(error.message);
    } finally {
      setBusy(false);
      reload();
    }
  }

  return <>
    {status && <p className="supporting" role="status">{status}</p>}
    {blank && !busy && <p className="supporting">Blank tag detected. Choose Edit filament to set up a new spool.</p>}
    {!box.bindingSupported && <button type="button" className="textbutton" disabled={disabled}
      onClick={() => run('read')}>Read from tag</button>}
    {tag.resetPending && <p role="alert">Tag reset was interrupted. Open Reuse this tag to finish.</p>}
    {canReuse && <details className="filament-details" open={Boolean(resetDraft)} onToggle={event => {
      if (event.currentTarget.open && !resetDraft) {
        setResetDraft({material:'PLA',productName:'',brand:'',colorHex:'#FF823B',nominalG:1000});
        setInitialG('1000');setConfirmed(false);setStatus('');
      } else if (!event.currentTarget.open && resetDraft) {setResetDraft(null);setConfirmed(false);}
    }}>
    <summary>Reuse this tag</summary>
    {resetDraft && <form className="stack filament-editor reset-form" aria-label="Reset current spool" onSubmit={event => {event.preventDefault();if (!disabled && confirmed && tag.canReset && initialG.trim()!=='' && Number.isSafeInteger(grams) && grams>=0 && grams<=5000 && resetDraft.nominalG>=1 && grams<=resetDraft.nominalG) run('replace');}}>
      <h4>Reset spool — confirmation required</h4>
      <p>Tag UID: <strong>{tag.uid}</strong>. This removes its previous filament information and weighing baseline.
        Calibration, platform zero and other spools are kept.</p>
      <fieldset className="spec-section" disabled={disabled}><legend>Filament identity</legend>
        <label>Material<select value={resetDraft.material} onChange={e=>resetField('material',e.target.value)}>
          {materials.map(m=><option key={m}>{m}</option>)}</select></label>
        <label>Product name<input maxLength={63} value={resetDraft.productName} onChange={e=>resetField('productName',e.target.value)}/></label>
        <label>Brand<input maxLength={31} value={resetDraft.brand} onChange={e=>resetField('brand',e.target.value)}/></label>
        <label>Color swatch<input type="color" value={resetDraft.colorHex} onChange={e=>resetField('colorHex',e.target.value)}/></label>
      </fieldset>
      <SpecInputs draft={resetDraft} field={resetField} disabled={disabled} id="reset-spool"/>
      <label>Initial remaining filament (g)<input type="number" min="0" max="5000" step="1" required
        value={initialG} disabled={disabled} onChange={e=>setInitialG(e.target.value)}/></label>
      <p className="supporting">Use actual remaining filament for a used spool. For a new 1 kg spool, enter 1000 g for both labeled weight and initial remaining. Leave optional fields empty to clear them.</p>
      <label className="reset-confirm"><input type="checkbox" checked={confirmed} disabled={disabled} onChange={e=>setConfirmed(e.target.checked)}/>
        I confirm replacing the information and weighing baseline for tag {tag.uid}.</label>
      <div className="actions"><button className="primary-action" disabled={disabled || !confirmed || !tag.canReset || initialG.trim()==='' || !Number.isSafeInteger(grams) || grams<0 || grams>5000 || !(resetDraft.nominalG>=1) || grams>resetDraft.nominalG}>Reset and save new details</button>
        <button type="button" className="textbutton" disabled={busy} onClick={()=>{setResetDraft(null);setConfirmed(false);}}>Cancel</button></div>
    </form>}
    </details>}
  </>;
}
