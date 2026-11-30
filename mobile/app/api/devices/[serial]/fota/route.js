import {apiInput,json,route} from '../../../../../lib/http.mjs';
import {startFota} from '../../../../../lib/cloud.mjs';
import {ownedDevices} from '../../../../../lib/request-user.mjs';
export const POST=route(async(req,context)=>{
 const store=await ownedDevices(req);const {serial}=await context.params;
 await store.require(serial);
 const {confirm}=await apiInput(req);
 return json(await startFota(serial,confirm),202);
});
