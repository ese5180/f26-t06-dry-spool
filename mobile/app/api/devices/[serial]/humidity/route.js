import { apiInput, json, route } from '../../../../../lib/http.mjs';
import { setHumidity } from '../../../../../lib/cloud.mjs';
import { ownedDevices } from '../../../../../lib/request-user.mjs';
export const PUT = route(async (req, context) => {
 const store=await ownedDevices(req); const {serial}=await context.params;
 await store.require(serial);
 const {off,on,custom}=await apiInput(req);
 return json(await setHumidity(serial,off,on,undefined,undefined,custom),202);
});
