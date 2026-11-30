"use client";
import { useState } from 'react';
import { api } from './client-api';

export default function HumidityControl({box, connected, now, reload}) {
  const [draft,setDraft]=useState(null), [sending,setSending]=useState(false);
  const [command,setCommand]=useState(null), [error,setError]=useState('');
  const off=draft?.off ?? box.rhOff ?? '', on=draft?.on ?? box.rhOn ?? '';
  const acknowledged=command && box.humidityRequest===command.request;
  const waiting=command && !acknowledged && now<command.expires*1000;
  const valid=off!=='' && on!=='' && Number.isInteger(Number(off)) && Number.isInteger(Number(on)) && Number(off)>=0 && Number(on)<=100 && Number(off)<Number(on);
  const disabled=!connected || !box.humidityControl || sending || waiting;
  async function save(e) {
    e.preventDefault(); if (!valid || disabled) return;
    setSending(true);setError('');setCommand(null);
    try {
      const {payload}=await api('/api/devices/'+encodeURIComponent(box.serial)+'/humidity', {off:Number(off),on:Number(on)},undefined,'PUT');
      setCommand(payload);
    } catch(e) {setError(e.message);} finally {setSending(false);reload();}
  }
  const feedback=error || (sending ? 'Sending…' : acknowledged ? (box.humidityError===0 ? 'Saved on box.' : 'Box could not save the thresholds. Try again.') : waiting ? 'Waiting for box confirmation…' : command ? 'No confirmation received. Check the box before retrying.' : 'Applies in Auto mode. Manual On / Off stays unchanged.');
  return <form className="humidity-control" onSubmit={save}>
    <h4>Auto humidity thresholds</h4>
    <div className="spec-grid">
      <label>Turn fan on at (% RH)<input type="number" min="1" max="100" step="1" value={on} disabled={disabled}
        onChange={e=>setDraft({off,on:e.target.value})} /></label>
      <label>Turn fan off at (% RH)<input type="number" min="0" max="99" step="1" value={off} disabled={disabled}
        onChange={e=>setDraft({on,off:e.target.value})} /></label>
    </div>
    {box.rhOn!=null && <p className="supporting">On ≥ {box.rhOn}% · Off ≤ {box.rhOff}% · between them, keep the current state.</p>}
    {!valid && draft && <p role="alert">Off must be lower than On; use whole percentages from 0 to 100.</p>}
    <button className="primary-action" disabled={disabled || !valid}>Save thresholds</button>
    <p className="supporting" role="status">{box.humidityControl ? feedback : 'This firmware does not yet support web humidity settings.'}</p>
  </form>;
}
