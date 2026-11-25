import {apiInput,json,route} from '../../../../../lib/http.mjs';
import {ownedDevices} from '../../../../../lib/request-user.mjs';
import {commandTag} from '../../../../../lib/nfc.mjs';

import {readShadow} from '../../../../../lib/cloud.mjs';

export const POST = route(async (req,{params}) => {
  const store = await ownedDevices(req);
  const {serial} = await params;
  await store.require(serial);
  return json(await commandTag(serial,await apiInput(req),readShadow),202);
});
