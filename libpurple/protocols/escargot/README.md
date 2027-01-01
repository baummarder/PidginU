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
- Transaction-ID checks for the VER, CVR, and initial USR responses.
- No raw protocol lines are written to the debug log, because authentication
  responses can contain challenge material.
- Connection cancellation and cleanup for sockets, input watchers, and
  buffers.

The protocol currently stops when the server returns the Passport TWN
challenge. It does not send the password, does not claim that authentication
succeeded, and does not mark the account online.

## Remaining work

1. Capture and document the current Escargot Passport challenge and response
   flow with a disposable test account, without retaining passwords or
   reusable authentication tokens in logs.
2. Implement the supported HTTPS/TLS Passport exchange and validate redirect,
   status, and response parsing.
3. Complete the authenticated Notification-session state machine, including
   the server's post-authentication response and contact-list synchronization.
4. Implement presence updates and Switchboard session negotiation.
5. Implement incoming/outgoing text messages, reconnect behavior, and
   deterministic parser/command tests.
6. Verify successful login and text messaging against the live service and
   build on Windows and at least one Unix-like platform.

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
