import test from 'node:test';
import assert from 'node:assert/strict';
import {subscribeUpdates} from '../app/live-updates.js';
const flush=()=>new Promise(resolve=>setImmediate(resolve));
test('live updates refresh on subscription and events, with no timed data reads',async t=>{
  let change, state, requests=0, refreshes=0, disconnected=0, mode, auth;
  const client={realtime:{setAuth:async token=>{auth=token;},disconnect(){disconnected++;}},
    removeAllChannels:async()=>{},channel(){return {
      on(type,filter,fn){change=fn;return this;},subscribe(fn){state=fn;}
    };}};
  const stop=subscribeUpdates({changed(){refreshes++;},status:s=>{mode=s;},expired:()=>assert.fail()},
    {request:async()=>{requests++;return {payload:{enabled:true,url:'u',key:'k',token:'user-token',expiresAt:Date.now()/1000+3600}};},
      makeClient:(url,key,options)=>{assert.equal(options.auth.persistSession,false);return client;}});
  t.after(stop);
  await flush();
  assert.equal(auth,'user-token');
  state('SUBSCRIBED'); assert.equal(mode,'live'); assert.equal(refreshes,1);
  change(); assert.equal(refreshes,2); assert.equal(requests,1);
  state('CHANNEL_ERROR'); assert.equal(mode,'fallback');
  stop(); change(); state('SUBSCRIBED'); assert.equal(refreshes,2); assert.ok(disconnected);
});
test('unconfigured push retains polling; expired auth exits without subscribing',async()=>{
  let mode, expired=0;
  let stop=subscribeUpdates({changed:()=>assert.fail(),status:s=>{mode=s;},expired:()=>expired++},
    {request:async()=>({payload:{enabled:false}}),makeClient:()=>assert.fail()});
  await flush(); assert.equal(mode,'polling'); stop();
  stop=subscribeUpdates({changed:()=>assert.fail(),status:()=>assert.fail(),expired:()=>expired++},
    {request:async()=>{throw Object.assign(new Error(),{status:401});},makeClient:()=>assert.fail()});
  await flush(); assert.equal(expired,1); stop();
});
