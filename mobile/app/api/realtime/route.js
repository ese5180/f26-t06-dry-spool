import {requireUser,sessionClient} from '../../../lib/accounts.mjs';
import {ApiError,json,route} from '../../../lib/http.mjs';

export const dynamic = 'force-dynamic';
export const GET = route(async req => {
  const user = await requireUser(req);
  if (process.env.DRYSPOOL_REALTIME_ENABLED !== 'true') return json({enabled:false});
  const client = await sessionClient();
  const {data,error} = await client.auth.getSession();
  const session = data?.session;
  if (error || !session || session.user.id !== user.id) throw new ApiError(401,'Please sign in.');
  // Only this user's short-lived access token; never the refresh/service-role/cloud token.
  return json({enabled:true, url:process.env.SUPABASE_URL,
    key:process.env.SUPABASE_PUBLISHABLE_KEY,
    token:session.access_token, expiresAt:session.expires_at});
});
