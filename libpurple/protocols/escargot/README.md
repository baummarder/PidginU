# Escargot

This is a built-in libpurple protocol module. It is compiled into libpurple
when selected as a static PRPL (the default PidginU configuration).

Current status: registration and transport are not implemented yet. This
module is an integration starting point, not a usable Escargot client.

Next implementation work: identify the supported Escargot server API and
authentication flow, then add asynchronous transport, session management,
buddy synchronization, presence and message handling. Do not assume that
legacy MSN wire compatibility implies Escargot API compatibility.
