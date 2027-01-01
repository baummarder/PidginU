# Escargot

PidginU's native Escargot protocol module is being built as an MSNP client.
It is not yet a usable messenger account.

## Implemented foundation

- Uses libpurple's proxy-aware asynchronous connection API.
- Connects to the configured notification server (default
  `ds.escargot.nina.chat:1863`).
- Sends an MSNP `VER` negotiation advertising protocol generations from
  MSNP18 down to MSNP2 and CVR0.
- Buffers fragmented TCP input and extracts CRLF-delimited response lines.
- Validates the basic `VER` response shape and handles connection, read,
  malformed-response, and oversized-line errors.
- Cleans up the socket, input watcher, and parser buffer on disconnect.

This is a transport/bootstrap milestone only. It deliberately sends no
username, password, Passport token, or other authentication material. It
also does not claim the account is online after the server's VER response.

## Remaining implementation

1. Confirm the exact negotiated MSNP version and server behavior against
   Escargot using a disposable test account (the VER stage itself needs no
   credentials).
2. Port a compatible Passport/Nexus authentication flow, including TLS and
   challenge validation, without logging secrets.
3. Implement the Notification session commands and state machine (including
   CVR/USR, SYN and contact-list synchronization as required by the selected
   protocol generation).
4. Implement presence updates and Switchboard session negotiation.
5. Implement text-message send/receive, reconnect behavior, and regression
   tests.
6. Verify the complete flow against the live service before describing login
   as functional.

## Porting reference

[msn-pecan](https://github.com/felipec/msn-pecan) is a GPL-2.0 legacy
libpurple MSN implementation and a source-level reference, not a drop-in
module. Its old age, API differences, and historical authentication flow
must be reviewed before porting. Preserve applicable copyright and license
notices for any code actually imported. Media, P2P, file transfer, and
compression remain outside the initial text-only scope.

See [BACKEND-RESEARCH.md](../BACKEND-RESEARCH.md) for the existing port map.
