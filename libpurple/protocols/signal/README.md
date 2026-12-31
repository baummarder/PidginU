# Signal

This is a built-in libpurple protocol module and is linked into libpurple in
the default PidginU configuration.

The current source is only the native registration/integration shell. It does
not authenticate, send messages, or implement Signal cryptography. A working
implementation must use a maintained libsignal-compatible backend and must
not reimplement the Signal protocol primitives in this PRPL.

Planned backend boundary: a small C ABI adapter around a maintained,
security-reviewed libsignal implementation, with all UI/account lifecycle
callbacks marshalled onto libpurple's event loop. The adapter must handle
device linking, identity and session storage, attachments, delivery receipts,
and key-change events before this protocol can be considered usable.
