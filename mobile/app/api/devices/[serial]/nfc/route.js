import {apiInput,json,route} from '../../../../../lib/http.mjs';
import {ownedDevices} from '../../../../../lib/request-user.mjs';
import {performTagAction} from '../../../../../lib/nfc.mjs';

import {readShadow} from '../../../../../lib/cloud.mjs';

export const maxDuration = 120;

export const POST = route(async (req,{params}) => {
  const store = await ownedDevices(req);
  const {serial} = await params;
  await store.require(serial);
  const result = await performTagAction(serial,await apiInput(req),readShadow);
  return json(result, result.state ? 200 : 202);
});
