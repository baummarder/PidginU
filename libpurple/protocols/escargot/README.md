# Escargot

PidginU contains a native libpurple PRPL for Escargot/MSNP. The module is
still under development and is not yet a usable messenger account.

## Implemented foundation

- Proxy-aware asynchronous TCP connection using libpurple's proxy layer.
- Configurable notification host and port; defaults to
  `ds.escargot.nina.chat:1863`.
- Non-blocking output queue with partial-write handling.
- Fragment-safe input buffering and CRLF line framing, with a bounded line
  size.
- MSNP12 version negotiation (`VER`), client identification (`CVR`), and
  the initial Passport TWN identity request (`USR TWN I`).
- Notification-server redirects (`XFR NS`) during initial Passport negotiation,
  with a bounded redirect count and transport cleanup.
- HTTPS Passport authentication through the NINA/Escargot `GET /login`
  endpoint, using libpurple's TLS API and certificate verification.
- Extraction of the `from-PP` ticket from the HTTP authentication response
  and submission as the final `USR TWN S` command.
- Authenticated Notification-session startup using the MSNP12 `SYN` roster
  synchronization sequence and initial `CHG NLN` presence.
- Forward-list buddy creation, group-name decoding, initial presence
  notifications (`ILN`, `NLN`, `FLN`), and user-selectable Available/Away
  status changes.
- Server challenge responses (`CHL`/`QRY`) using the documented MSNP client
  identification pair, plus `PNG`/`QNG` keepalive handling.
- Transaction-ID checks for VER, CVR, initial USR, final USR, SYN, and the
  initial CHG response.
- No raw MSNP lines, passwords, or reusable authentication tickets are logged.
  Temporary credential and token buffers are cleared before being freed.
- Connection cancellation and cleanup for sockets, TLS connections, input
  watchers, and buffers.
- Built directly into libpurple as a native, statically registered PRPL on
  Autotools and MinGW builds; it is not installed as a separate protocol DLL.

The client has implementation paths for authenticated Notification and
basic one-to-one text messaging, in addition to roster and presence handling.
The Switchboard path supports outgoing `XFR`/`USR`/`CAL`/`JOI` sessions and
incoming `RNG`/`ANS` invitations. It exchanges length-framed UTF-8 text `MSG`
payloads and currently retains one active peer session at a time. These paths have not yet been compiled
or validated against a live Escargot account. Roster synchronization currently
materializes forward-list entries and assigns each contact to its first listed
group.

## Remaining work

1. Verify Passport authentication, roster synchronization, and presence
   against the live Escargot service using a disposable test account.
2. Validate outgoing and incoming Switchboard sessions and text message
   send/receive against a live Escargot account; add multi-session and
   reconnect handling.
3. Implement roster mutations, richer presence/status details, and reconnect
   handling.
4. Add deterministic parser/state-machine tests and handle server redirects.
5. Regenerate the Autotools build files, then build and validate on Windows
   and at least one Unix-like platform.

## Porting reference

[msn-pecan](https://github.com/felipec/msn-pecan) is a GPL-2.0 legacy
libpurple MSN implementation and a source-level reference, not a drop-in
module. Its notification implementation uses MSNP12 and its README explicitly
lists MSNP18 support as future work. Its Passport/TWN implementation is old
and must not be copied without confirming compatibility with the current
Escargot service. Preserve applicable copyright and license notices for any
code actually imported. Media, P2P, file transfer, and compression remain
outside the initial text-only scope.

See [BACKEND-RESEARCH.md](../BACKEND-RESEARCH.md) for the source audit and
porting decisions.
