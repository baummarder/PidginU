# Experimental native protocol scaffolds

This directory contains **native C/libpurple 2 protocol-plugin scaffolds** for PidginU.

Included protocols:

- `escargot/` — Escargot / legacy MSN-compatible services
- `signal/` — Signal (requires a separately audited, maintained backend)
- `sip/` — SIP SIMPLE instant messaging and presence (not VoIP calling)

Discord, Matrix, and Stoat scaffolds have intentionally been removed from this branch.

## Important status

These are deliberately **scaffolds, not working protocol implementations**. Each plugin registers protocol metadata and a minimal callback skeleton, but login exits with an explicit "not implemented" error. No credentials are sent and no network connection is attempted.

They are kept outside the default `libpurple/protocols` build and are not installed or advertised in normal PidginU builds. This prevents users from mistaking placeholders for functional support.

## Build files

Each protocol directory contains:

- `protocol.c`: native libpurple 2 PRPL entry point and callback skeleton
- `Makefile.am`: Automake/libtool module definition
- `Makefile.mingw`: Windows MinGW module definition
- `README.md`: protocol-specific implementation plan and acceptance checklist

When a protocol is ready for an opt-in build, add its directory to the appropriate Automake/MinGW protocol lists and configure outputs. Do not add these placeholders to the default build until the network implementation and tests exist.

## Protocol scope notes

- **Signal:** the PRPL must delegate cryptographic protocol operations to a maintained and security-reviewed Signal backend. Do not reimplement Signal cryptography in the plugin. Backend licensing, Windows support, account linking, and secure key storage remain open engineering tasks.
- **SIP:** this scaffold targets SIP SIMPLE instant messaging (SIP MESSAGE and presence extensions). It does not implement VoIP calls, RTP, or audio/video media.

## API target

The scaffolds target this repository's libpurple **2.x** API (PidginU's 2.14.14-derived tree), not Purple 3. They use native C PRPL modules; they are not Python bridges, external transports, or UI plugins.

See the in-tree `libpurple/protocols/null/nullprpl.c` for a fuller example of the libpurple 2 protocol API.
