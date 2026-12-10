# Windows 3.1 display resources (v0199)

This directory begins the independent resource subsystem. The JSON file
records only the identities, flags and aligned allocation lengths reported
by the maintainer's local VGA.DRV inventory. It contains no donor artwork,
code, font glyphs, strings or resource payloads. It is evidence, not an
input requirement for the eventual generator.

One Win31 resource profile, shared by ET4000 and S3 at the current 96 DPI,
should generate new assets and serialized OEMBIN data. The legacy donor
binding remains the control; nothing in this milestone changes the native
driver or its resources.

See [resource contract](../../../docs/v0199-resource-contract.md).

## First original set (v0200)

The shared profile and generator are used by
`sh tools/build-palwin31-complete.sh --original ET4K` (or S3T64).
See [v0200 design and native trial](../../../docs/v0200-original-resources.md).
As of v0201 original resources are the default; omit --original.
The legacy donor route remains available as an explicit comparison. No third-party images or physical font resources
are required by the generator.

The maintainer's STRINGS dump confirmed that private donor IDs 1000
and 1010 are console-mode initialization/unsupported-adapter errors,
not required Palettium resources. Omit permanently from original builds;
no donor message payload is copied (see v0202 probe notes).
