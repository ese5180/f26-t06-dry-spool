import test from 'node:test';
import assert from 'node:assert/strict';
import {commandTag,tagState} from '../lib/nfc.mjs';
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
