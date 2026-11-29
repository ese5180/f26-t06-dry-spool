import test from 'node:test';
import assert from 'node:assert/strict';
import {readFile} from 'node:fs/promises';
import {PGlite} from '@electric-sql/pglite';
import {changedDevices,verifyRoutingToken,publishInvalidations} from '../lib/cloud-events.mjs';

test('routing rejects missing/wrong tokens and unconfigured secrets',()=>{
  const token='x'.repeat(40);
  assert.throws(()=>verifyRoutingToken('',token),{status:401});
  assert.throws(()=>verifyRoutingToken('y'.repeat(40),token),{status:401});
  assert.throws(()=>verifyRoutingToken(token,''),{status:503});
  verifyRoutingToken(token,token);
});
test('routing processes complete batches, deduplicates and ignores unrelated/malformed events',()=>{
  assert.deepEqual(changedDevices({type:'system.verification'}),[]);
  assert.deepEqual(changedDevices({type:'device.messages',messages:[
    {deviceId:'box-a',topic:'$aws/things/box-a/shadow/update/documents'},
    {deviceId:'box-a',topic:'$aws/things/box-a/shadow/update/delta'},
    {deviceId:'box-b',topic:'$aws/things/box-b/shadow/update/documents'},
    {deviceId:'bad/id',topic:'/shadow/update/documents'},
    {deviceId:'box-c',topic:'/m/temperature'},null
  ]}),['box-a','box-b']);
  assert.throws(()=>changedDevices({type:'device.messages',messages:{}}),{status:400});
});
test('only registered boxes produce notifications; no webhook measurements are persisted',async()=>{
  let rows;
  const db={from:table=> table==='dryspool_devices' ? {
    select(){return this;},in(){return {data:[{serial:'box-a'}]};}
  } : {upsert(value){rows=value;return {error:null};}}};
  await publishInvalidations(db,['box-a','unknown']);
  assert.equal(rows.length,1);
  assert.equal(rows[0].serial,'box-a');
  assert.deepEqual(Object.keys(rows[0]).sort(),['nonce','serial','updated_at']);
});
test('Realtime RLS exposes only owned invalidations and denies browser writes',async t=>{
  const db=new PGlite(); t.after(()=>db.close());
  await db.exec(`create schema auth; create table auth.users(id uuid primary key);
    create role anon; create role authenticated; create role service_role bypassrls;
    grant usage on schema auth to authenticated;
    create function auth.uid() returns uuid language sql stable as
      $$ select nullif(current_setting('request.jwt.claim.sub',true),'')::uuid $$;
    create publication supabase_realtime;`);
  for(const file of ['001_device_ownership.sql','002_device_events.sql'])
    await db.exec(await readFile(new URL('../db/'+file,import.meta.url),'utf8'));
  // Operators may retry after a previously successful or partial setup.
  await db.exec(await readFile(new URL('../db/002_device_events.sql',import.meta.url),'utf8'));
  await db.exec(`insert into auth.users values('00000000-0000-0000-0000-000000000001'),('00000000-0000-0000-0000-000000000002');
    insert into dryspool_devices(serial,owner_id,label) values
      ('a','00000000-0000-0000-0000-000000000001','A'),('b','00000000-0000-0000-0000-000000000002','B');
    insert into dryspool_device_events(serial,nonce) values ('a',gen_random_uuid()),('b',gen_random_uuid());
    set role authenticated;
    set request.jwt.claim.sub='00000000-0000-0000-0000-000000000001';`);
  assert.deepEqual((await db.query('select serial from dryspool_device_events')).rows,[{serial:'a'}]);
  await assert.rejects(db.exec("update dryspool_device_events set nonce=gen_random_uuid()"));
  await db.exec('reset role; set role anon;');
  await assert.rejects(db.query('select * from dryspool_device_events'));
});
