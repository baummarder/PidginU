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
- HTTPS Passport authentication through the NINA/Escargot `GET /login`
  endpoint, using libpurple's TLS API and certificate verification.
- Extraction of the `from-PP` ticket from the HTTP authentication response
  and submission as the final `USR TWN S` command.
- Transaction-ID checks for VER, CVR, initial USR, and final USR responses.
- No raw MSNP lines, passwords, or reusable authentication tickets are logged.
  Temporary credential and token buffers are cleared before being freed.
- Connection cancellation and cleanup for sockets, TLS connections, input
  watchers, and buffers.

The client now performs the Passport exchange and recognizes a successful
final USR response. It deliberately disconnects at that point because the
authenticated Notification session, contact synchronization, presence, and
messaging are not implemented yet. Therefore, the account is not yet usable
as a messenger.

## Remaining work

1. Verify the HTTPS Passport exchange and final USR response against the live
   Escargot service using a disposable test account.
2. Complete the authenticated Notification-session state machine and contact
   list synchronization.
3. Implement presence updates and Switchboard session negotiation.
4. Implement incoming/outgoing text messages, reconnect behavior, and
   deterministic parser/command tests.
5. Build and validate on Windows and at least one Unix-like platform.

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
