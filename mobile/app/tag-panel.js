"use client";
import {useState} from 'react';
import {api} from './client-api';

const outcomes = {absent:'No tag found. Hold a single tag flat against the antenna and scan again.',
  changed:'The tag changed. Scan it again.', expired:'The request expired. Try again.',
  busy:'The reader is busy. Try again.', locked:'This tag is write-protected.',
  unsupported:'The reader could not use this tag format.', failed:'The operation failed. Hold the spool still and scan again.'};

export default function TagPanel({box,connected,reload}) {
  const [sent,setSent]=useState(null), [error,setError]=useState(''), [sending,setSending]=useState(false);
  const tag=box.nfc;
  if (!tag) return null;
  const confirmed=sent && sent.request===tag.request;
  const localPending=sent && !confirmed && sent.expires*1000>Date.now();
  const disabled=!connected || sending || tag.pending || localPending;
  async function run(op) {
    setError(''); setSending(true);
    try {
      const {payload}=await api('/api/devices/'+encodeURIComponent(box.serial)+'/nfc',{op,uid:tag.uid});
      setSent({...payload,op}); reload();
    } catch (err) { setError(err.message); } finally { setSending(false); }
  }
  const action=tag.state==='blank' ? 'init' : 'write';
  const message=confirmed ? (tag.outcome==='ok' ?
    ({scan:'Scan complete.',init:'Tag initialized and verified.',write:'Filament written and verified.'}[sent.op]) :
    outcomes[tag.outcome]) : localPending || tag.pending ? 'Waiting for the box…' :
    sent ? 'No confirmation received. Scan again to check the tag.' : outcomes[tag.state];
  return <section className="box spool-panel" aria-label="Spool tag">
    <div className="section-title"><h3>Spool tag</h3>
      <button type="button" className="edit-profile" disabled={!!disabled} onClick={()=>run('scan')}>Scan tag</button></div>
    {tag.uid && <p>Last scanned tag · <code>{tag.uid.toUpperCase()}</code></p>}
    {tag.state==='ready' && <p>{[tag.material || tag.name,tag.brand,tag.color,tag.remaining!==null ? tag.remaining+' g remaining' : ''].filter(Boolean).join(' · ') || 'No filament details on this tag yet.'}</p>}
    {tag.state==='idle' && <p>Place one NTAG215 on the reader and select Scan tag.</p>}
    {['blank','ready'].includes(tag.state) && <>
      <p>{action==='init' ? 'Set up this empty tag for filament.' : 'Write the saved profile’s material, color swatch and brand to this tag.'}</p>
      <button type="button" className="primary-action" disabled={!!disabled || (action==='write' && !box.spool?.colorHex)}
        onClick={()=>run(action)}>{action==='init' ? 'Initialize blank tag' : 'Write saved profile to tag'}</button>
      {action==='write' && !box.spool?.colorHex && <p>Use Edit filament to save a material and color swatch first.</p>}
    </>}
    {(error || message) && <p role="status">{error || message}</p>}
  </section>;
}
