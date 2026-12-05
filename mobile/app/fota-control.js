"use client";
import {useState} from 'react';
import {api} from './client-api';
export default function FotaControl({box,connected,now,reload}) {
 const [confirm,setConfirm]=useState(false),[sending,setSending]=useState(false);
 const [command,setCommand]=useState(null),[error,setError]=useState('');
 const accepted=command && box.otaRequest===command.request;
 const rebooted=command && box.otaBoot!==command.boot;
 const waiting=command && !accepted && !rebooted && now<command.expires*1000;
 const running=['queued','checking','transferring','restarting'].includes(box.ota);
 const disabled=!connected || !box.otaControl || sending || waiting || box.otaPending || running;
 async function start() {
  if(disabled || !confirm) return;
  setSending(true);setError('');setCommand(null);
  try {const {payload}=await api('/api/devices/'+encodeURIComponent(box.serial)+'/fota',{confirm:true});setCommand({...payload,version:box.firmware});setConfirm(false);}
  catch(e){setError(e.message);}finally{setSending(false);reload();}
 }
 const states={queued:'Update request accepted.',checking:'Checking for an assigned release…',transferring:'Downloading firmware…',restarting:'Restarting to apply the update…',up_to_date:'No update is currently offered to this box.',failed:'Firmware update failed. Check the box connection and release settings.'};
 const feedback=error || (sending?'Sending update request…':rebooted?(box.firmware!==command.version?'Box reconnected with firmware '+box.firmware+'.':'Box restarted. Verify the firmware version; an upgrade is not confirmed.'):
  waiting?'Waiting for box confirmation…':(accepted || running)?states[box.ota] || 'Request acknowledged.':command?'No confirmation received. Check the box before retrying.':'');
 return <section className="fota-control" aria-label="Firmware update">
  <button type="button" className="primary-action" disabled={disabled} onClick={()=>setConfirm(true)}>Check &amp; install update</button>
  {!box.otaControl && <p className="supporting">This firmware does not support web update commands yet.</p>}
  {confirm && <div className="fota-confirm" role="group" aria-label="Confirm firmware update">
   <p>Check for the release assigned to this box and install it if available. The box will restart and readings will pause briefly. Keep power connected.</p>
   <div className="actions"><button type="button" className="primary-action" disabled={disabled} onClick={start}>Confirm update</button>
   <button type="button" className="textbutton" disabled={sending} onClick={()=>setConfirm(false)}>Cancel</button></div>
  </div>}
  {feedback && <p className="supporting" role="status">{feedback}</p>}
 </section>;
}
