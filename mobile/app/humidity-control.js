"use client";
import { useEffect, useState } from 'react';
import { api } from './client-api';

export default function HumidityControl({box, connected, now, reload}) {
  const [draft,setDraft]=useState(null), [sending,setSending]=useState(false);
  const [command,setCommand]=useState(null), [error,setError]=useState('');
  const off=draft?.off ?? box.customOff ?? '', on=draft?.on ?? box.customOn ?? '';
  const acknowledged=command && box.humidityRequest===command.request;
  useEffect(() => {
    if (acknowledged && box.humidityError === 0) {
      setDraft(null);
    }
  }, [acknowledged,box.humidityError,command]);
  const waiting=command && !acknowledged && now<command.expires*1000;
  const valid=off!=='' && on!=='' && Number.isInteger(Number(off)) && Number.isInteger(Number(on)) && Number(off)>=0 && Number(on)<=100 && Number(off)<Number(on);
  const disabled=!connected || !box.humidityControl || sending || waiting;
  async function save(custom, nextOff=Number(off), nextOn=Number(on)) {
    if (disabled) return;
    setSending(true);setError('');setCommand(null);
    try {
      const {payload}=await api('/api/devices/'+encodeURIComponent(box.serial)+'/humidity', {off:nextOff,on:nextOn,custom},undefined,'PUT');
      setCommand({...payload,custom});
    } catch(e) {setError(e.message);} finally {setSending(false);reload();}
  }
  const feedback=error || (sending ? 'Sending…' : acknowledged ? (box.humidityError===0 ? 'Saved on box.' : 'Box could not save the thresholds. Try again.') : waiting ? 'Waiting for box confirmation…' : command ? 'No confirmation received. Check the box before retrying.' : '');
  const custom = box.humidityPolicy && box.rhSource === 'custom';
  const changed = draft && (off === '' || on === '' || Number(off) !== box.customOff || Number(on) !== box.customOn);
  const hasLimits = box.rhOn != null && box.rhOff != null;
  const source = {material:'Material guide', default:'Box default'}[box.rhSource] || 'Current settings';
  function edit(values) {
    setCommand(null);
    setError('');
    setDraft(values);
  }

  return <div className="humidity-control">
    <label className="threshold-switch">
      <span>Use custom thresholds</span>
      <input type="checkbox" role="switch" checked={waiting ? command.custom : custom}
        disabled={disabled || !box.humidityPolicy} onChange={e=>save(e.target.checked,box.customOff,box.customOn)} />
    </label>
    {custom ? <form onSubmit={e=>{e.preventDefault();if(valid && changed)save(true);}}>
      <div className="threshold-fields">
        <label>Fan starts at
          <span className="threshold-value"><input aria-label="Fan starts at (% RH)" type="number" inputMode="numeric" min="1" max="100" step="1"
            value={on} disabled={disabled} onChange={e=>edit({off,on:e.target.value})} /><span>% RH</span></span>
        </label>
        <label>Fan stops at
          <span className="threshold-value"><input aria-label="Fan stops at (% RH)" type="number" inputMode="numeric" min="0" max="99" step="1"
            value={off} disabled={disabled} onChange={e=>edit({on,off:e.target.value})} /><span>% RH</span></span>
        </label>
      </div>
      {changed && <div className="threshold-actions">
        {!valid && <small role="alert">Use whole percentages. The stop threshold must be lower than the start threshold.</small>}
        <button type="submit" disabled={disabled || !valid}>Save thresholds</button>
      </div>}
    </form> : <p className="threshold-summary">{hasLimits
      ? <>{source} · Starts at {box.rhOn}%, stops at {box.rhOff}% RH</>
      : 'Waiting for humidity thresholds.'}</p>}
    {!box.humidityPolicy && <p className="threshold-summary">Requires a report from firmware 0.2.5+0 or later.{box.firmware && ' Last reported version: '+box.firmware+'.'}</p>}
    <div role="status" className="threshold-feedback">{feedback}</div>
  </div>;
}
