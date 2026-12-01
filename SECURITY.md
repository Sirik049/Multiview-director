# Security

The beta DLL is not Authenticode-signed. Download only from the project's own release channel after publication. Verify the SHA-256 against the release checksum and scan the final binary with your own security software.

Developer-supplied CFG-enabled V015.2 DLL SHA-256:

```text
96e6a3b2a74ee140c72a4a546da4a47cca7278992e6914174136359b63eaa65d
```

The developer has confirmed CFG instrumentation and practical operation in OBS. Static source and binary review found no obvious direct network/telemetry or process-launch behavior; this is not a guarantee of safety or a reproducible-build attestation. A Microsoft Defender custom scan completed on December 1, 2026, with no detection reported in the reviewed event log. No independent penetration test or dynamic malware analysis is claimed.

Protect Program is an operational safeguard for visibility actions from this dock, not a security sandbox. Native OBS, scripts, other plugins and shared source changes may affect output independently. Test before live use. Configuration is stored locally through the OBS module configuration path.

## Reporting a vulnerability

Use a private vulnerability report through the repository's Security tab if enabled. If unavailable, request a private contact channel in an issue without including exploit details, credentials or sensitive logs. Please include the affected version, environment, minimal reproduction and impact. No response-time commitment is made.

