# Palettium backlog at v0316

- **Windows responsiveness.** The maintainer reports that Windows and many applications feel substantially slower since the recent VxD work. Identify which change introduced the slowdown.
- **Windows 3.1 and 3.11.** Consolidate duplicate Windows 3.11 graphics code and subdirectories into the Windows 3.1 implementation while retaining support for both. The maintainer cites the shared graphics DDK as the reason.
- **S3 Trio.** Finish the driver after the VxD work is complete.
- **S3 acceleration.** Audit which hardware drawing primitives the Trio backend exposes and why others are missing, starting with line drawing.
- **GDI-style API.** Explore a better Windows GDI-style drawing interface in Palettium, with software fallbacks for operations a hardware backend does not accelerate.

The v0316 PALDISP DOS-window test is pending until the maintainer returns.
