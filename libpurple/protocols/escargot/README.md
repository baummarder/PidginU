# Escargot

### Porting candidate

The first source-level candidate is [msn-pecan](https://github.com/felipec/msn-pecan), a GPL-2.0 libpurple MSN plug-in with notification, switchboard, address-book, command, and session components. Its latest visible repository activity is from 2012, and its README lists MSNP18 as a future plan. It is therefore a legacy porting candidate only, not a drop-in implementation and not evidence of MSNP18 support. Review the full source, dependencies, API compatibility, and per-file licensing before importing anything. See [BACKEND-RESEARCH.md](../BACKEND-RESEARCH.md).



This is a built-in libpurple protocol module. It is compiled into libpurple
when selected as a static PRPL (the default PidginU configuration).

Current status: native registration only. No login, contact sync, presence,
or messaging is implemented; this is not yet a usable client.

The account's notification-server default is ds.escargot.nina.chat (TCP
port 1863), matching Escargot's current MSNP migration guidance. This is
only configuration groundwork: the current scaffold does not yet open a
socket or use these values. Do not treat the account as login-capable until
the MSNP notification flow and Passport authentication have been ported and
tested end-to-end.

Escargot is an MSN Messenger revival service. Its server project documents
MSNP2–MSNP18 support. PidginU should therefore integrate a compatible libpurple
MSN client implementation rather than inventing a separate Escargot HTTP API.
The implementation still needs verified support for the selected MSNP version,
login/authentication, notification and switchboard sessions, contact sync,
presence, and message delivery. Compatibility must be tested against a real
Escargot test account/server before the protocol is marked usable.


## Required login implementation

A working login is not a single HTTP request. The legacy libpurple candidate
contains a multi-stage MSNP client:

1. Establish the notification-server session and negotiate an MSNP version.
2. Parse the server's transfer/authentication hand-off data.
3. Perform the Passport/Nexus challenge-response exchange over TLS, without
   logging credentials, challenge tokens, or authorization headers.
4. Return to the notification service with the resulting authentication
   material and complete the session handshake.
5. Synchronize the address book and presence state.
6. Open switchboard sessions for conversations and implement text message
   send/receive.

The old msn-pecan code provides useful protocol reference material, but it
must be ported as a coherent implementation, not copied as isolated
authentication snippets. Its build enables optional media, P2P, file-transfer,
and compression components; those are explicitly out of scope for the first
text-only Escargot milestone. The port must also be checked against this
repository's exact libpurple 2.14 API and current Escargot behavior.

### First acceptance milestone

- A valid test account can authenticate against the current Escargot service.
- Invalid credentials produce a clear authentication error.
- Network, TLS, and unsupported-version failures are distinguishable.
- No password, Passport token, or challenge material appears in logs.
- The client reaches the authenticated notification session without
  claiming that contacts or messaging work before those features land.
