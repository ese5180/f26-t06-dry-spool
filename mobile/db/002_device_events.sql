begin;
-- An invalidation signal only: sensor state and secrets stay out of Realtime.
create table if not exists public.dryspool_device_events (
  serial text primary key references public.dryspool_devices(serial) on delete cascade,
  nonce uuid not null,
  updated_at timestamptz not null default now()
);
alter table public.dryspool_device_events enable row level security;
revoke all on public.dryspool_device_events from public, anon, authenticated;
grant select on public.dryspool_device_events to authenticated;
grant select, insert, update on public.dryspool_device_events to service_role;

create or replace function public.dryspool_owns_device(device_serial text) returns boolean
language sql stable security definer set search_path = '' as $$
  select exists(select 1 from public.dryspool_devices
    where serial = device_serial and owner_id = (select auth.uid()));
$$;
revoke all on function public.dryspool_owns_device(text) from public;
grant execute on function public.dryspool_owns_device(text) to authenticated;
do $$ begin
  if not exists (select 1 from pg_policies where schemaname = 'public'
    and tablename = 'dryspool_device_events' and policyname = 'owner_events') then
    create policy owner_events on public.dryspool_device_events for select to authenticated
      using (public.dryspool_owns_device(serial));
  end if;
  if not exists (select 1 from pg_publication_tables where pubname = 'supabase_realtime'
    and schemaname = 'public' and tablename = 'dryspool_device_events') then
    alter publication supabase_realtime add table public.dryspool_device_events;
  end if;
end $$;
commit;
