# SIP SIMPLE protocol scaffold

**Status: placeholder only — no network support.**

Native C/libpurple 2 PRPL scaffold for SIP SIMPLE instant messaging. This is specifically an IM/presence direction based on SIP MESSAGE and presence extensions; it is **not** a VoIP calling implementation and does not provide RTP audio/video.

## Scope to investigate

- SIP registration and digest authentication over TLS.
- SIP MESSAGE for instant messages (RFC 3428).
- Presence using appropriate SIP event packages and document formats.
- Contact identity and URI handling.
- Proxy discovery, timeouts, keepalives, and reconnect behavior.

## Implementation checklist

- [ ] Define supported SIP SIMPLE extensions and interoperability targets.
- [ ] Implement TLS validation and secure credential handling.
- [ ] Implement REGISTER lifecycle and digest authentication.
- [ ] Implement MESSAGE send/receive and content-type handling.
- [ ] Implement presence SUBSCRIBE/NOTIFY only for explicitly supported event packages.
- [ ] Add parser/state-machine tests and controlled-server integration tests.
- [ ] Verify Windows MinGW and supported Unix builds.
- [ ] Document that calling/RTP is out of scope unless separately implemented.

## Build files

- `Makefile.am` — Automake/libtool module definition.
- `Makefile.mingw` — Windows MinGW module definition.

Not wired into the default build. See the parent `README.md`.
