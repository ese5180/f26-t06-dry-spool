import test from 'node:test';
import assert from 'node:assert/strict';
import {retainBoundProfile, weightStatus, spoolView, visibleProfile, weightReading} from '../lib/weight-status.mjs';
import {device} from '../lib/cloud.mjs';
test('empty and invalid weights cannot claim active weighing',()=>{
 const s={reported:{dryspool:{sample_ms:100000,binding_api:1,spool_bound:false,platform_empty:true,grams_valid:false,last_weight_g:983,last_weight_ms:90000}}};
 const d=device('A',s,100001);
 assert.equal(d.gramsLive,false);assert.equal(d.grams,983);
 assert.equal(weightStatus(d,true),'Platform empty · no spool bound');
 assert.match(weightStatus({...d,platformEmpty:false,spoolBound:true,tagPresent:true},true),/current weight unavailable/);
 assert.match(weightStatus({...d,platformEmpty:false,spoolBound:true,tagPresent:false},true),/current weight unavailable/);
 assert.match(weightStatus({...d,platformEmpty:false,spoolBound:true,gramsLive:true,tagPresent:false},true),/weighing continues/);
 assert.match(weightStatus(d,false),/offline/);
 assert.match(weightStatus({...d,platformEmpty:false,spoolChanging:true},true),/Changing spool/);
});

test('unload, identification, and intermittent RF contact drive the same detail and card readings', () => {
 const old = {tagUid:'01020304050607', material:'PETG'};
 const box = {bindingSupported:true, platformEmpty:true, grams:983, spool:old};
 assert.equal(spoolView(box),'empty');
 assert.equal(weightReading(box,true).placeholder,'No spool');
 assert.equal(visibleProfile(box,old),null);
 box.platformEmpty=false;
 assert.equal(spoolView(box),'pending');
 assert.equal(weightReading(box,true).placeholder,'Awaiting reading');
 assert.equal(visibleProfile(box,old),null);
 Object.assign(box,{spoolBound:true, boundUid:'10111213141516', tagPresent:false, gramsLive:true, grams:0});
 const current = {tagUid:box.boundUid,material:'PLA'};
 assert.equal(spoolView(box),'loaded');
 assert.equal(visibleProfile(box,old),null);
 assert.equal(visibleProfile(box,current),current);
 assert.equal(weightReading(box,true).value,0);
 assert.equal(weightReading(box,false).name,'Last confirmed weight');
 box.spoolChanging=true;
 assert.equal(spoolView(box),'pending');
 assert.equal(visibleProfile(box,current),null);
});

test('legacy boxes retain their profile and a newly detected blank tag can be set up', () => {
 const profile = {tagUid:'01020304050607'};
 assert.equal(visibleProfile({},profile),profile);
 const blank = {bindingSupported:true,nfc:{state:'blank',uid:profile.tagUid}};
 assert.equal(visibleProfile(blank,profile),profile);
 assert.equal(visibleProfile(blank,{tagUid:'another'}),null);
});

test('retain a reported color through RF loss only for the same bound box and spool', () => {
 const uid = '01020304050607';
 const previous = {serial:'A',bindingSupported:true,spoolBound:true,boundUid:uid,spool:{tagUid:uid,colorHex:'#334455'}};
 const next = {...previous,tagPresent:false,spool:null};
 assert.equal(retainBoundProfile(next,previous).spool,previous.spool);
 for (const change of [{boundUid:'10111213141516'},{serial:'B'},{platformEmpty:true},{spoolChanging:true}]) {
   assert.equal(retainBoundProfile({...next,...change},previous).spool,null);
 }
});

test('tag memory and live net mass can differ; RF loss, zero, unload and UID changes stay distinct',()=>{
 const uid='04010203040506';
 const sample={sample_ms:12000,nfc_ms:12000,binding_api:1,spool_bound:true,bound_uid:uid,grams_valid:true,filament_g:570};
 const nfc={api:5,state:'ready',uid,remaining:620,nominalG:1000,emptyG:200,type:1};
 const get=()=>({...device('A',{reported:{dryspool:sample,nfc}},12001),serial:'A'});
 const seen=get();
 assert.equal(seen.tagSavedG,620);assert.equal(seen.grams,570);
 Object.assign(nfc,{state:'absent',uid:''});
 assert.equal(retainBoundProfile(get(),seen).tagSavedG,620);
 sample.tag_saved_g=0;
 assert.equal(retainBoundProfile(get(),seen).tagSavedG,0);
 nfc.api=4; // Rollback can leave the v5-only value in the merged shadow.
 assert.equal(get().tagSavedG,null);
 nfc.api=5;
 sample.tag_saved_g=-1;
 assert.equal(retainBoundProfile(get(),seen).tagSavedG,null);
 delete sample.tag_saved_g;
 sample.bound_uid='04010203040507';
 assert.equal(retainBoundProfile(get(),seen).tagSavedG,null);
 sample.platform_empty=true;
 assert.equal(get().tagSavedG,null);
});

test('first load, confirmed identity, and net weight progress independently', () => {
 const uid='04010203040506';
 const sample={binding_api:2,mount_id:8,sample_ms:1000,nfc_ms:1000,grams_valid:true,filament_g:777};
 const nfc={api:6,state:'ready',uid,type:1,color:'#4466AA',remaining:620};
 const box=()=>device('A',{reported:{dryspool:sample,nfc}},1100);
 let d=box();
 assert.equal(spoolView(d),'pending');
 assert.match(weightStatus(d,true),/Identifying spool/);
 assert.equal(visibleProfile(d,d.spool),null);
 assert.equal(d.gramsLive,false);
 Object.assign(sample,{identified:true,bound_uid:uid,tag_material:1,tag_color:'#4466aa'});
 d=box();
 assert.equal(spoolView(d),'identified');
 assert.equal(visibleProfile(d,d.spool).colorHex,'#4466AA');
 assert.equal(weightReading(d,true).value,undefined);
 Object.assign(nfc,{state:'absent',uid:''});
 d=box();
 assert.equal(d.spool.tagUid,uid);
 assert.equal(d.spool.material,'PETG');
 assert.equal(d.spool.colorHex,'#4466AA');
 Object.assign(sample,{spool_bound:true,filament_g:580});
 assert.equal(weightReading(box(),true).value,580);
 Object.assign(sample,{spool_changing:true});
 assert.equal(visibleProfile(box(),d.spool),null);
 assert.equal(box().gramsLive,false);
 Object.assign(sample,{platform_empty:true});
 assert.equal(spoolView(box()),'empty');
});
