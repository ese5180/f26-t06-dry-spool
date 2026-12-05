import test from 'node:test';
import assert from 'node:assert/strict';
import {commandTag,tagState,performTagAction} from '../lib/nfc.mjs';
import {device,saveFilament} from '../lib/cloud.mjs';
import {currentFilament} from '../lib/filament.mjs';
const now = 1800000000000, uid = '04010203040506';
function shadow() {
  return {reported:{dryspool:{sample_ms:now,nfc_ms:now},nfc:{api:1,uid,state:'ready',type:1,color:'#102030',remaining:620}},
    desired:{config:{filament:{version:1,source:'manual',updatedMs:now,material:'PETG',color:'Blue',colorHex:'#102030',brand:'Lab'}}}};
}
test('write sends the selected UID and saved material, expects a separate device receipt',async()=>{
  const s=shadow(); let sent;
  const response=await commandTag('box',{op:'write',uid,type:98,color:'wrong'},async(id,patch)=>{
    assert.equal(id,'box'); if(patch)sent=patch.desired.config.nfc; else return s;
  },()=>now);
  assert.equal(response.request,sent.request); assert.equal(sent.uid,uid);
  assert.equal(sent.type,1); assert.equal(sent.color,'#102030');
  s.desired.config.nfc=sent;
  assert.equal(tagState(s,now).pending,true);
  await assert.rejects(commandTag('box',{op:'scan'},async()=>s,()=>now),{status:409});
  s.reported.nfc.request=sent.request; s.reported.nfc.outcome='ok';
  assert.equal(tagState(s,now).pending,false);
  assert.equal(tagState(s,now).remaining,620);
});
test('refuse stale, unsupported, changed and nonempty tags before enqueueing writes',async()=>{
  for (const [op,change] of [['write',s=>s.reported.dryspool.sample_ms-=50000],
    ['scan',s=>delete s.reported.nfc],['init',()=>{}],['write',s=>s.reported.nfc.uid='04111111111111']]) {
    const s=shadow(); change(s);
    await assert.rejects(commandTag('box',{op,uid},async(id,patch)=>{assert.equal(patch,undefined);return s;},()=>now),{status:409});
  }
});
test('a blank scan can initialize and a missing swatch cannot write',async()=>{
  const s=shadow(); s.reported.nfc.state='blank';
  assert.ok((await commandTag('box',{op:'init',uid},async()=>s,()=>now)).request);
  s.reported.nfc.state='ready'; s.desired.config.filament.colorHex='';
  await assert.rejects(commandTag('box',{op:'write',uid},async()=>s,()=>now),{status:400});
});

function deviceReceipt(state, outcome = 'ok', onPoll = () => {}) {
  const s = shadow();
  s.desired.config.filament.updatedMs--;
  s.desired.config.filament.colorHex = '#888888';
  let time = now;
  async function read(_, patch) {
    if (patch) Object.assign(s.desired.config, patch.desired.config);
    return structuredClone(s);
  }
  async function delay(ms) {
    time += ms;
    Object.assign(s.reported.nfc, {state, outcome, request:s.desired.config.nfc.request});
    onPoll(s);
  }
  return {s, run: input => performTagAction('box', input, read, () => time, delay)};
}

test('Read imports only the confirmed physical profile, clearing the old color label and preserving weight', async () => {
  const {s,run} = deviceReceipt('ready');
  const result = await run({op:'read'});
  assert.deepEqual(result.profile, {material:'PETG',brand:'',color:'#102030',colorHex:'#102030',
    tagUid:uid,source:'tag',version:1,updatedMs:now});
  assert.deepEqual(currentFilament(s.desired.config),result.profile);
  assert.equal(s.reported.nfc.remaining,620);
  s.desired.config.filament.updatedMs = now+1000;
  assert.equal(currentFilament(s.desired.config).colorHex,'#888888');
  await run({op:'write',uid,wait:true});
  assert.deepEqual(Object.keys(s.desired.config.nfc).sort(), ['op','request','expires','uid','type','name','color','brand'].sort());
  assert.equal(s.desired.config.nfc.color,'#888888');
});

test('blank, empty, absent and interrupted reads leave the saved profile intact', async () => {
  const blank = deviceReceipt('blank');
  assert.equal((await blank.run({op:'read'})).state,'blank');
  const empty = deviceReceipt('ready','ok',s=>Object.assign(s.reported.nfc,{type:-1,color:'',name:'',brand:''}));
  assert.equal((await empty.run({op:'read'})).state,'empty');
  const absent = deviceReceipt('absent','absent');
  await assert.rejects(absent.run({op:'read'}),{status:409});
  const stale = deviceReceipt('ready','ok',s=>{s.reported.nfc.request=123.5;});
  await assert.rejects(stale.run({op:'read'}),{status:504});
  const edited = deviceReceipt('ready','ok',s=>{s.desired.config.filament.updatedMs=now+1;});
  await assert.rejects(edited.run({op:'read'}),{status:409});
  for (const {s} of [blank,empty,absent,stale,edited]) assert.equal(s.desired.config.readFilament,undefined);
});

test('extended profiles round trip with a distinct product name and do not change measured remaining', async () => {
  const {s, run} = deviceReceipt('ready');
  Object.assign(s.reported.nfc,{api:2,name:'Ocean PETG',brand:'Lab',nominalG:750,emptyG:175,
    diameter:2.85,bedMin:0,bedMax:70,nozzleMin:230,nozzleMax:245});
  const {profile} = await run({op:'read'});
  assert.equal(profile.productName,'Ocean PETG');
  assert.equal(profile.diameter,2.85);
  await run({op:'write',uid,wait:true});
  const cmd = s.desired.config.nfc;
  assert.equal(cmd.name,'Ocean PETG');
  assert.deepEqual(cmd.specs,{nominalG:750,emptyG:175,diameter:2.85,bedMin:0,bedMax:70,nozzleMin:230,nozzleMax:245});
  assert.equal('remaining' in cmd,false);
  s.reported.nfc.api=1;
  await assert.rejects(run({op:'write',uid}),{status:409});
});

test('newly reported spool wins on page load and refresh, while a manual edit stays with its UID',async()=>{
  const s=shadow(), other='04ff0203040506';
  s.metadata={reported:{nfc:{uid:{timestamp:now/1000}}}};
  s.desired.config.filament.updatedMs=now-2000;
  Object.assign(s.reported.nfc,{api:2,name:'Ocean PETG',brand:'Lab',diameter:1.75});
  const view=()=>device('box',s,now).spool;
  assert.equal(view().productName,'Ocean PETG');
  assert.equal(view().diameter,1.75);
  assert.equal(view().detected,true);
  const read=async(_,patch)=>{if(patch)Object.assign(s.desired.config,patch.desired.config);return s};
  await saveFilament('box',{material:'PETG',colorHex:'#888888',expectedUid:uid},read,()=>now+1);
  s.metadata.reported.nfc.uid.timestamp+=10;
  assert.equal(view().colorHex,'#888888');
  Object.assign(s.reported.nfc,{uid:other,type:0,brand:'Acme',name:'Forest PLA',color:'#24ab36'});
  assert.equal(view().productName,'Forest PLA');
  assert.equal(view().colorHex,'#24AB36');
  assert.equal(view().tagUid,other);
  await assert.rejects(saveFilament('box',{material:'PETG',colorHex:'#888888',expectedUid:uid},read),{status:409});
  const cmd=await commandTag('box',{op:'write',uid:other},read,()=>now);
  assert.equal(s.desired.config.nfc.request,cmd.request);
  assert.equal(s.desired.config.nfc.name,'Forest PLA');
  assert.equal(s.desired.config.nfc.color,'#24AB36');
  assert.equal(s.desired.config.filament.tagUid,uid);
});

test('new spool sends one blank-only command with initial net mass and preserves stored config', async () => {
  const s=shadow(); Object.assign(s.reported.nfc,{api:3,state:'blank',remaining:-1});
  s.desired.config.fan={mode:'auto'};
  s.desired.config.filament.nominalG=750;
  const previous=structuredClone(s);
  let sent;
  await commandTag('box',{op:'provision',uid,initialG:1000},async(_,patch)=>{
    if(patch)sent=patch; else return s;
  },()=>now);
  assert.equal(sent.desired.config.nfc.initialG,1000);
  assert.equal(sent.desired.config.nfc.specs.nominalG,1000);
  assert.equal(sent.desired.config.nfc.uid,uid);
  assert.equal(sent.desired.config.nfc.type,1);
  assert.deepEqual(Object.keys(sent.desired.config),['nfc']);
  assert.deepEqual(s,previous);
  assert.equal(tagState(s,now).canProvision,true);
});

test('new spool rejects invalid mass, old firmware, nonblank tags and changed UID without writes', async () => {
  const cases=[...[-1,0,5001,1.5,'1000',null,undefined].map(initialG=>({initialG,status:400})),
    {change:s=>s.reported.nfc.api=2,status:409},
    {change:s=>s.reported.nfc.state='ready',status:409},
    {change:s=>s.reported.nfc.uid='04111111111111',status:409}];
  for(const c of cases){
    const s=shadow();Object.assign(s.reported.nfc,{api:3,state:'blank',remaining:-1});c.change?.(s);
    await assert.rejects(commandTag('box',{op:'provision',uid,initialG:'initialG' in c ? c.initialG :1000},
      async(_,patch)=>{assert.equal(patch,undefined);return s;},()=>now),{status:c.status});
  }
});

test('provision waits for a matching device receipt and does not claim a weighing baseline', async () => {
  const {s,run}=deviceReceipt('ready','ok',s=>Object.assign(s.reported.nfc,{remaining:1000,nominalG:1000}));Object.assign(s.reported.nfc,{api:3,state:'blank',remaining:-1});
  const result=await run({op:'provision',uid,initialG:1000,wait:true});
  assert.equal(result.state,'ready');
  assert.equal('baseline' in result,false);
  assert.equal(result.profile.nominalG,1000);
  assert.equal(currentFilament(s.desired.config).nominalG,1000);
  assert.equal(s.desired.config.nfc.initialG,1000);
});

test('reset requires API 4 and exact UID confirmation; uses fresh replacement profile',async()=>{
 const s=shadow();Object.assign(s.reported.nfc,{api:4,name:'Old spool'});
 const profile={material:'PLA',colorHex:'#112233',brand:'',nominalG:1000};
 let sent;
 const read=async(_,patch)=>{if(patch)sent=patch;return s;};
 for(const input of [{},{confirmUid:'04111111111111'}]){
  await assert.rejects(commandTag('box',{op:'replace',uid,initialG:800,profile,...input},read,()=>now),{status:409});
  assert.equal(sent,undefined);
 }
 await commandTag('box',{op:'replace',uid,confirmUid:uid,initialG:800,profile},read,()=>now);
 assert.equal(sent.desired.config.nfc.op,'replace');
 assert.equal(sent.desired.config.nfc.type,0);
 assert.equal(sent.desired.config.nfc.brand,'');
 assert.equal(sent.desired.config.nfc.name,'PLA');
 assert.equal(sent.desired.config.nfc.initialG,800);
 assert.equal(sent.desired.config.nfc.specs.nominalG,1000);
 assert.deepEqual(Object.keys(sent.desired.config),['nfc']);
 s.reported.nfc.api=3;
 await assert.rejects(commandTag('box',{op:'replace',uid,confirmUid:uid,initialG:800,profile},read,()=>now),{status:409});
});

test('reset refuses excess mass and does not overwrite newer edits after receipt',async()=>{
 const profile={material:'PLA',colorHex:'#112233',brand:'',nominalG:1000};
 const {s,run}=deviceReceipt('ready','ok',s=>Object.assign(s.reported.nfc,{remaining:800,nominalG:1000}));
 Object.assign(s.reported.nfc,{api:4});
 await assert.rejects(run({op:'replace',uid,confirmUid:uid,initialG:1001,profile,wait:true}),{status:400});
 const result=await run({op:'replace',uid,confirmUid:uid,initialG:800,profile,wait:true});
 assert.equal(result.profile.nominalG,1000);
 assert.equal(s.desired.config.nfc.initialG,800);
});

test('interrupted reset can retry only with matching UID and explicit confirmation',async()=>{
 const s=shadow();Object.assign(s.reported.nfc,{api:4,state:'unsupported',resetPending:true});
 const input={op:'replace',uid,confirmUid:uid,initialG:1000,profile:{material:'PLA',colorHex:'#112233',nominalG:1000}};
 assert.ok((await commandTag('box',input,async()=>s,()=>now)).request);
 s.reported.nfc.resetPending=false;
 await assert.rejects(commandTag('box',input,async()=>s,()=>now),{status:409});
});

test('changing spool does not require a readable tag or issue a reset/write', async()=>{
 const s=shadow();s.reported.dryspool.binding_api=1;s.reported.nfc.state='absent';s.reported.nfc.uid='';
 let sent;const read=async(id,patch)=>{if(patch)sent=patch;return s;};
 const q=await commandTag('box',{op:'change'},read,()=>now);
 assert.equal(sent.desired.config.nfc.op,'change');assert.equal(sent.desired.config.nfc.request,q.request);
 assert.equal(sent.desired.config.nfc.uid,undefined);assert.equal(sent.desired.config.nfc.initialG,undefined);
 delete s.reported.dryspool.binding_api;
 await assert.rejects(commandTag('box',{op:'change'},read,()=>now),{status:409});
});

test('clearing a saved tare is explicit, UID-scoped and distinct from zero', async () => {
  const s=shadow(); Object.assign(s.reported.nfc,{api:5,emptyG:200});
  const read=async(_,patch)=>{if(patch)Object.assign(s.desired.config,patch.desired.config);return s;};
  const fields={material:'PETG',colorHex:'#888888',expectedUid:uid};
  await saveFilament('box',{...fields,emptyG:''},read,()=>now+1);
  assert.equal(currentFilament(s.desired.config).clearEmpty,true);
  s.reported.nfc.api=4;
  await assert.rejects(commandTag('box',{op:'write',uid},read,()=>now),/clearing/);
  s.reported.nfc.api=5;
  await commandTag('box',{op:'write',uid},read,()=>now);
  assert.equal(s.desired.config.nfc.specs.emptyG,-1);
  s.reported.nfc.request=s.desired.config.nfc.request;
  await saveFilament('box',{...fields,emptyG:0},read,()=>now+2);
  await commandTag('box',{op:'write',uid},read,()=>now);
  assert.equal(s.desired.config.nfc.specs.emptyG,0);
  assert.equal(currentFilament(s.desired.config).clearEmpty,undefined);
});

test('save and write pins the saved revision and UID; a verified retry skips duplicate writes',async()=>{
 const {s,run}=deviceReceipt('ready');
 Object.assign(s.reported.nfc,{api:6,name:'PETG',brand:'Lab'});
 Object.assign(s.desired.config.filament,{tagUid:uid,colorHex:'#102030',updatedMs:now});
 await run({op:'writeSaved',uid,profileVersion:now});
 assert.equal(s.desired.config.nfc.op,'write');
 const retry=await run({op:'writeSaved',uid,profileVersion:now,retry:true});
 assert.equal(retry.verified,true);
 assert.equal(s.desired.config.nfc.op,'scan');
 s.reported.nfc.uid='04010203040507';
 await assert.rejects(run({op:'writeSaved',uid,profileVersion:now,retry:true}),/original tag/);
 assert.equal(s.desired.config.nfc.op,'scan');
 s.reported.nfc.uid=uid;
 await assert.rejects(run({op:'writeSaved',uid,profileVersion:now-1}),/saved profile changed/);
});
test('weight sync sends only the UID; the device owns the final weight', async()=>{
 const s=shadow();
 const sample=s.reported.dryspool;
 Object.assign(s.reported.nfc,{api:6}); Object.assign(sample,{sync_ready:true,spool_bound:true,tag_present:true,grams_valid:true,bound_uid:uid});
 let sent;const read=async(_,patch)=>{if(patch)sent=patch.desired.config.nfc;return s};
 await commandTag('box',{op:'sync',uid,grams:99999},read,()=>now);
 assert.deepEqual(Object.keys(sent).sort(),['expires','op','request','uid']);
 for(const changes of [{sync_ready:false},{platform_empty:true},{bound_uid:'different'},{grams_valid:false}]) {
   const copy={...sample}; Object.assign(sample,changes);
   await assert.rejects(commandTag('box',{op:'sync',uid},read,()=>now),{status:409});
   s.reported.dryspool=Object.assign(sample,copy);delete sample.platform_empty;
 }
 s.reported.nfc.api=5;
 await assert.rejects(commandTag('box',{op:'sync',uid},read,()=>now),{status:409});
});
test('manual material belongs only to the current untagged mount',async()=>{
 const s=shadow(); Object.assign(s.reported.nfc,{api:6,uid:'',state:'absent'});
 s.reported.dryspool.mount_id=123;
 const read=async(_,patch)=>{if(patch) Object.assign(s.desired.config,patch.desired.config);return s};
 const fields={expectedUid:null,expectedMount:123,material:'PETG',color:'Blue'};
 const p=await saveFilament('box',fields,read,()=>now);
 assert.equal(p.mountId,123);assert.equal(p.materialType,1);assert.equal(p.tagUid,undefined);
 assert.equal(s.desired.config.nfc,undefined);
 s.reported.dryspool.mount_id=124;
 await assert.rejects(saveFilament('box',fields,read,()=>now),{status:409});
});
