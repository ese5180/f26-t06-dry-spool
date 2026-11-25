"use client";
import {useState} from 'react';
import {api} from './client-api';

export default function TagPanel({box, profile, onRead, editing, busy, setBusy, connected, reload}) {
  const [status, setStatus] = useState('');
  const tag = box.nfc;
  if (!tag) return null;
  const blank = tag.state === 'blank';
  const needsRead = !blank && (tag.state !== 'ready' || !tag.uid);
  const disabled = editing || busy || tag.pending || !connected;

  async function run(op) {
    setBusy(true);
    setStatus(op === 'read' ? 'Reading tag…' : op === 'init' ? 'Initializing tag…' : 'Writing to tag…');
    try {
      const {payload} = await api('/api/devices/' + encodeURIComponent(box.serial) + '/nfc',
        {op, uid:tag.uid, wait:true}, AbortSignal.timeout(80000));
      if (payload.profile) onRead(payload.profile);
      if (op === 'read') {
        setStatus(payload.profile ? 'Filament updated from tag.' : payload.state === 'blank'
          ? 'Blank tag. Initialize it to write filament.' : 'No filament details on this tag.');
      } else {
        setStatus(op === 'init' ? 'Tag initialized. You can now write filament.' : payload.brandKept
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
    : status || (tag.pending ? 'Waiting for the box…' : needsRead ? 'Place one tag on the reader.'
    : blank ? 'Blank tag. Initialize it to write filament.' : !profile?.colorHex ? 'Save a material and swatch to write.' : '');
  return <section className="box spool-panel" aria-label="Spool tag">
    <div className="section-title"><h3>Spool tag</h3></div>
    <div className="tag-actions">
      <button type="button" className="primary-action tag-read" disabled={disabled}
        onClick={() => run('read')}>Read from tag</button>
      <button type="button" className="primary-action" disabled={disabled || needsRead || (!blank && !profile?.colorHex)}
        onClick={() => run(blank ? 'init' : 'write')}>{blank ? 'Initialize tag' : 'Write to tag'}</button>
    </div>
    <p className="tag-status" role="status">{hint}</p>
  </section>;
}
