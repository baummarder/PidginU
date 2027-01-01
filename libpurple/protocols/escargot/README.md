# Escargot

### Porting candidate

The first source-level candidate is [msn-pecan](https://github.com/felipec/msn-pecan), a GPL-2.0 libpurple MSN plug-in with notification, switchboard, address-book, command, and session components. Its latest visible repository activity is from 2012, and its README lists MSNP18 as a future plan. It is therefore a legacy porting candidate only, not a drop-in implementation and not evidence of MSNP18 support. Review the full source, dependencies, API compatibility, and per-file licensing before importing anything. See [BACKEND-RESEARCH.md](../BACKEND-RESEARCH.md).



This is a built-in libpurple protocol module. It is compiled into libpurple
when selected as a static PRPL (the default PidginU configuration).

Current status: native registration only. No login, contact sync, presence,
or messaging is implemented; this is not yet a usable client.

Escargot is an MSN Messenger revival service. Its server project documents
MSNP2–MSNP18 support. PidginU should therefore integrate a compatible libpurple
MSN client implementation rather than inventing a separate Escargot HTTP API.
The implementation still needs verified support for the selected MSNP version,
login/authentication, notification and switchboard sessions, contact sync,
presence, and message delivery. Compatibility must be tested against a real
Escargot test account/server before the protocol is marked usable.
