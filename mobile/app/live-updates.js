import {createClient} from '@supabase/supabase-js';
import {api} from './client-api.js';

// Realtime carries invalidations, not privileged cloud data. Every refresh still
// passes the existing server-side ownership checks. No steady-state data polling.
export function subscribeUpdates({changed,status,expired}, {request=api,makeClient=createClient} = {}) {
  let stopped = false, client, renewal, retry, attempt = 0;
  async function connect() {
    const run = ++attempt;
    clearTimeout(renewal);
    clearTimeout(retry);
    const old = client;
    client = undefined;
    if (old) { await old.removeAllChannels(); old.realtime.disconnect(); }
    try {
      const {payload:config} = await request('/api/realtime');
      if (stopped || run !== attempt) return;
      if (!config.enabled) { status('polling'); return; }
      const next = makeClient(config.url,config.key,{
        accessToken:async () => config.token,
        auth:{persistSession:false,autoRefreshToken:false,detectSessionInUrl:false}
      });
      client = next;
      await next.realtime.setAuth(config.token);
      if (stopped || run !== attempt) { next.realtime.disconnect(); return; }
      next.channel('dryspool-device-events')
        .on('postgres_changes',{event:'*',schema:'public',table:'dryspool_device_events'},() => {
          if (!stopped && run === attempt) changed();
        })
        .subscribe(state => {
          if (stopped || run !== attempt) return;
          if (state === 'SUBSCRIBED') { status('live'); changed(); }
          else if (['CHANNEL_ERROR','TIMED_OUT','CLOSED'].includes(state)) {
            status('fallback');
            clearTimeout(retry);
            retry = setTimeout(connect,15_000);
          }
        });
      renewal = setTimeout(connect,Math.max(5000,config.expiresAt*1000-Date.now()-60_000));
    } catch (error) {
      if (stopped || run !== attempt) return;
      if (error.status === 401) { expired(); return; }
      status('fallback');
      retry = setTimeout(connect,15_000);
    }
  }
  connect();
  return () => {
    stopped = true; attempt++;
    clearTimeout(renewal); clearTimeout(retry);
    if (client) { client.removeAllChannels(); client.realtime.disconnect(); }
  };
}
