"use client";
import {useEffect, useState} from 'react';
import {SpecInputs} from './filament-specs';
import {materials} from '../lib/filament.mjs';
import {api} from './client-api';

export default function TagPanel({box, profile, onRead, editing, busy, setBusy, connected, reload}) {
  const [status, setStatus] = useState('');
  const [initialG, setInitialG] = useState('1000');
  const [resetDraft, setResetDraft] = useState(null);
  const [confirmed, setConfirmed] = useState(false);
  const [managementOpen, setManagementOpen] = useState(false);
  const tag = box.nfc;
  useEffect(() => { setStatus(''); setInitialG('1000'); setResetDraft(null); setConfirmed(false); setManagementOpen(false); }, [box.serial, tag?.uid]);
  if (!tag) return null;
  const blank = tag.state === 'blank';
  const needsRead = !blank && (tag.state !== 'ready' || !tag.uid);
  const grams = Number(initialG);
  const validInitial = initialG.trim() !== '' && Number.isSafeInteger(grams) && grams >= 1 && grams <= 5000;
  const disabled = editing || busy || tag.pending || !connected;

  function resetField(key,value) { setResetDraft(previous => ({...previous,[key]:value})); }
  async function run(op) {
    setBusy(true);
    setStatus(op === 'change' ? 'Releasing the current spool binding…' : op === 'read' ? 'Reading tag…' : op === 'replace' ? 'Resetting this spool…' : op === 'provision' ? 'Setting up new spool…' : 'Writing to tag…');
    try {
      const {payload} = await api('/api/devices/' + encodeURIComponent(box.serial) + '/nfc',
        {op, uid:tag.uid, wait:true, ...(['provision','replace'].includes(op) ? {initialG:grams} : {}),
          ...(op === 'replace' ? {confirmUid:confirmed ? tag.uid : '',profile:resetDraft} : {})}, AbortSignal.timeout(80000));
      if (payload.profile) onRead(payload.profile);
      if (op === 'replace') { setResetDraft(null); setConfirmed(false); }
      if (op === 'change') {
        setStatus('Binding released. Remove the spool completely, then place the next spool and align its tag. Saved baselines are kept.');
      } else if (op === 'read') {
        setStatus(payload.profile ? 'Filament updated from tag.' : payload.state === 'blank'
          ? 'Blank tag. Save the filament details, then set up your new spool.' : 'No filament details on this tag.');
      } else {
        setStatus(op === 'replace' ? 'Tag replaced. Its old weighing baseline was removed. Keep the spool still while a new baseline is established.' : op === 'provision' ? 'Tag initialized and initial weight saved. Leave the spool still on the holder for automatic weighing.' : payload.brandKept
          ? 'Tag updated. Existing brand kept because the saved brand is empty.' : 'Tag updated and verified.');
      }
    } catch (error) {
      setStatus(error.message);
    } finally {
      setBusy(false);
      reload();
    }
  }

  const hint = editing ? 'Save or cancel your filament edits first.' : !connected ? 'Box offline.'
    : status || (tag.pending ? 'Waiting for the box…' : box.spoolChanging ? 'Changing spool: remove it completely, then place and identify the next spool.' : needsRead ? (box.spoolBound ? (box.gramsLive ? 'Tag temporarily out of range. Weighing continues for the bound spool.' : 'Spool identity retained. Current weight is unavailable.') : 'Place one tag on the reader.')
    : blank ? 'Blank tag. Save the filament details, then set up your new spool.' : !profile?.colorHex ? 'Save a material and swatch to write.' : '');
  return <section className="box spool-panel tag-management" aria-label="Tag management">
    {hint && <p className="tag-status" role="status">{hint}</p>}
    {tag.resetPending && <p role="alert">Previous reset was interrupted. Automatic weight updates are paused for this tag. Open Tag management, read it again, then retry Reset this spool.</p>}
    <details open={managementOpen} onToggle={event => {
      const open=event.currentTarget.open; setManagementOpen(open);
      if (!open) {setResetDraft(null);setConfirmed(false);}
    }}>
    <summary>Tag management</summary>
    <div className="tag-management-content">
    <p className="supporting">Blank tag: place it on the reader and select Read from tag. Save your filament details in Edit filament, then select Set up new spool.</p>
    <p className="supporting">Reuse a tag for a different spool: select Reset this spool, enter the new details and initial remaining weight, then confirm. To edit the same spool without resetting its weighing baseline, use Edit filament and Write to tag.</p>
    {blank && <div className="new-spool-setup">
      <label htmlFor="initial-filament-grams">New filament net weight (g)</label>
      <input id="initial-filament-grams" type="number" min="1" max="5000" step="1"
        value={initialG} disabled={disabled} onChange={event => setInitialG(event.target.value)} />
      <p className="supporting">For a new, unused spool. Enter filament weight only, excluding the spool.
        We save this as both full capacity and initial remaining weight. Keep the spool still on the holder;
        its weighing baseline is created automatically after three stable readings.</p>
      {!validInitial && <p role="alert">Enter a whole number from 1 to 5000 g.</p>}
      {!tag.canProvision && <p role="status">Update the box firmware to set up a new spool here.</p>}
    </div>}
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
    {box.bindingSupported && <button type="button" className="textbutton" disabled={disabled || !!resetDraft}
      onClick={()=>run('change')}>Change spool</button>}
    <div className="tag-actions">
      <button type="button" className="primary-action tag-read" disabled={disabled || !!resetDraft}
        onClick={() => run('read')}>Read from tag</button>
      <button type="button" className="primary-action" disabled={disabled || !!resetDraft || needsRead || !profile?.colorHex || (blank && (!tag.canProvision || !validInitial))}
        onClick={() => run(blank ? 'provision' : 'write')}>{blank ? 'Set up new spool' : 'Write to tag'}</button>
    </div>
    {!blank && !resetDraft && <>
      <button type="button" className="textbutton" disabled={disabled || !tag.canReset || (!tag.resetPending && needsRead)}
        onClick={()=>{setResetDraft({material:'PLA',productName:'',brand:'',colorHex:'#FF823B',nominalG:1000});setInitialG('1000');setConfirmed(false);setStatus('');}}>Reset this spool</button>
      {!tag.canReset && <p className="supporting">Update the box firmware to reset an existing spool here.</p>}
    </>}
    </div>
    </details>
  </section>;
}
