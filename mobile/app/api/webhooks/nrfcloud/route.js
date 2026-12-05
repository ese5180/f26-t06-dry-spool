import {database} from '../../../../lib/accounts.mjs';
import {ApiError,json,route} from '../../../../lib/http.mjs';
import {verifyRoutingToken,changedDevices,publishInvalidations} from '../../../../lib/cloud-events.mjs';

export const runtime = 'nodejs';
export const POST = route(async req => {
  verifyRoutingToken(req.headers.get('x-api-key'), process.env.DRYSPOOL_ROUTING_TOKEN);
  const reader = req.body?.getReader();
  if (!reader) throw new ApiError(400,'Missing message.');
  const chunks = [];
  let bytes = 0;
  for (;;) {
    const {done,value} = await reader.read();
    if (done) break;
    bytes += value.length;
    if (bytes > 1_048_576) { await reader.cancel(); throw new ApiError(413,'Message batch too large.'); }
    chunks.push(value);
  }
  let envelope;
  try { envelope = JSON.parse(Buffer.concat(chunks).toString('utf8')); }
  catch { throw new ApiError(400,'Invalid JSON.'); }
  const serials = changedDevices(envelope);
  if (serials.length) await publishInvalidations(database(),serials);
  // nRF Cloud automatic destination verification; never log verification tokens.
  const team = process.env.DRYSPOOL_ROUTING_TEAM_ID || req.headers.get('x-nrfcloud-team-id');
  return json({accepted:true},200, team ? {'x-nrfcloud-team-id':team} : {});
});
