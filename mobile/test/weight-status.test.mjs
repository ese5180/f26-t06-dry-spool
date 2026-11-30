import test from 'node:test';
import assert from 'node:assert/strict';
import {weightStatus} from '../lib/weight-status.mjs';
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
