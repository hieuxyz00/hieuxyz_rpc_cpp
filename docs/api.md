# API and lifecycle

## Client options

| Field | Default | Meaning |
| --- | --- | --- |
| `token` | required | Authentication token |
| `apiBaseUrl` | `https://rpc-api.hieuxyz.workers.dev` | Image service |
| `alwaysReconnect` | `false` | Also retry normal close 1000 |
| `properties` | Windows / Discord Client / port device name | Identify properties |
| `connectionTimeout` | `30000` ms | Entire attempt through READY/RESUMED |
| `gatewayUrl` | `wss://gateway.discord.gg/` | TLS gateway endpoint |
| `reconnectDelay` | `5000` ms | Initial retry delay |
| `maxReconnectDelay` | `60000` ms | Retry-delay cap |

`Client::create(options)` returns `shared_ptr<Client>` with an immediately usable
default `rpc`. `run()` blocks until READY while network IO runs on an internal
thread; a terminal startup error throws. Use `close(true)` before final shutdown.
Destruction stops the context and joins its worker. Do not call `run()` from the
same IO thread or reuse a force-closed client; create a new instance.

Gateway state runs on one strand. Each connection attempt owns its socket,
buffers and timers so callbacks from an old socket cannot operate on a replacement.
One write queue serializes all WebSocket writes and owns frame buffers until
completion. A bounded queue prevents unlimited growth on a stalled connection.
TLS verifies both trust and the actual resume hostname.

DNS, connect, TLS/upgrade, read and heartbeat failures retry with exponential
backoff; readiness resets the delay. Latest presence is retained during outages
and replayed after READY/RESUMED. Sequence zero is valid. Codes 4007/4009 and
non-resumable INVALID_SESSION discard session state; invalid sessions wait 1–5
seconds. Codes 4004, 4010–4014 are terminal even with `alwaysReconnect` enabled.
Force close cancels pending retries. `close(false)` follows `alwaysReconnect`.

## Builders and images

`createRPC()` adds an instance; `removeRPC(instance)` destroys and removes only that
instance, then updates the aggregate. The last builder's status takes precedence.
Builder state/cache operations are synchronized; setters return a reference for
chaining. Aggregate updates are serialized so a slow earlier image lookup cannot
overwrite a later update. An empty builder emits no activity. Explicit defaults, zero and false
count as configured fields. Timestamps are Unix milliseconds; IDs have 17–20 ASCII
digits. Activity text and button labels are limited to 128/32 Unicode code points;
up to two buttons and matching URLs are sent.

The main README lists setters and clearers. Additional APIs:

- `setStatus(string)` sets online, idle, dnd, invisible or offline.
- `setPlatform(string | DiscordPlatform)` selects desktop, android, ios, samsung,
  xbox, ps4, ps5 or embedded.
- `addButton(label, url)` appends a button, subject to the two-button cap.
- `buildActivity()` resolves `optional<Activity>` without sending.
- `build()` / `updateRPC()` resolve all client activities and queue a presence update;
  there is no server delivery acknowledgement.
- `largeImageUrl()` / `smallImageUrl()` return resolved `optional<string>` values.
- `clear()` resets activity/images/app/platform and updates, retaining status/cache.
- `clearCache()` frees asset/application/renewal caches. `stopBackgroundRenewal()`
  stops checks. `destroy()` also clears images/activity; it is safe to call again.

`RpcImage::from_string` detects exact Discord CDN hosts, attachment/external paths,
application asset names and raw keys. Signed query strings are retained. Explicit
`DiscordImage`, `ExternalImage`, `LocalImage`, `RawImage`, `ApplicationImage` classes
are available through `shared_ptr<RpcImage>`; use `LocalImage(path, optional_name)`
for uploads. Replacing an image without text removes its old caption.

Asset/application caches are bounded; matching renewal message IDs are evicted
together. Uploaded attachments with metadata renew within one hour of expiry, on
reuse and during ten-minute checks. Failed application lookups retry later.

`ImageService(optional_api_base, optional_discord_api_base)` uses Discord REST v10
by default. HTTP has 10-second connect and 30-second total timeouts. Upload fields
are `file` and `file_name`; renewal sends JSON `asset_id`. libcurl runtime setup is
shared across service instances, and escaped URLs and MIME handles are released.

## Package builds and types

The library requires C++20. Compiler warnings are errors by default, including
incomplete enum switches; `HIEUXYZ_WARNINGS_AS_ERRORS=OFF` can relax this for a
different compiler. Warning flags are private to the library target. Platform
conversion uses an exhaustive enum switch rather than unchecked array indexing.
Prefer `ActivityType` and `DiscordPlatform` for enum completion. Public headers
carry Doxygen descriptions of options, units and lifecycle behavior.

The normal library build has no dependency on local verification sources.
Use `cmake --install` to install headers, the library and its CMake package config;
consumers link `hieuxyz_rpc::hieuxyz_rpc` after `find_package(hieuxyz_rpc REQUIRED)`.
