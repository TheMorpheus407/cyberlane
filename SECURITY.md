# Security Policy

Cyberlane is a work in progress MOBA built with C++ and Unreal Engine, with additional packages and tools in this repository. Security reports about the game client, networking code, build tooling, and project packages are welcome.

## Supported versions

Security fixes are applied to the latest code on the `main` branch. Please check whether the issue still occurs on the latest `main` before reporting it, unless doing so would be unsafe.

## Reporting a vulnerability

Please do not open a public issue for a suspected vulnerability, and do not publish working exploits for multiplayer or account related issues before a fix is available.

Report it privately instead:

1. Use GitHub private vulnerability reporting for this repository, if it is enabled under the Security tab.
2. If that is not available, contact the maintainer privately through the contact details on their GitHub profile and ask for a private channel before sharing details.

A useful report includes:

- A clear description of the issue and its impact.
- The affected area, for example `unreal/`, `native/`, `packages/`, `tools/`, or `port/`.
- Steps to reproduce, with the smallest example you can provide. Use test accounts and made up data only.
- Your operating system, Unreal Engine version if relevant, and the commit you tested.
- Any suggested fix, if you have one.

## What to expect

The maintainer will acknowledge the report, investigate, and work on a fix. Please allow a reasonable amount of time for a fix to be prepared before disclosing the issue publicly. Reporters who wish to be credited will be named in the fix commit or release notes.

## Scope notes

- Treat network input, saved data, mods, and downloaded content as untrusted. Reports about remote code execution, account or session compromise, cheating that exposes other players' data, and crashes triggered by crafted input are in scope.
- Do not include passwords, tokens, private keys, or other players' personal data in reports, tests, or fixtures. Redact them and use synthetic examples instead.
