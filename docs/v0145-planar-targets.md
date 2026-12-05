# v0145 — staged planar screen/DDB/mono target routing

## Scope

The v0144 screen host and v0141 candidate row-interleaved memory DDB
provider now share a private Win16-local target resolver, with existing
mono DDB address/binding machinery and shared GDI raster functions.
No changes to common renderer, live INDEX8 DDI, native mode selection
or capability advertisement. No new driver source is linked into
PALWIN31; the same-width build marker is the only native change.

## Operand and storage contract

`pal_planar_target.[ch]` accepts caller-copied private BITMAP header
images and nonzero DDI identity tokens (no far-pointer access). NULL
bitmap denotes the single installed screen, whose token, active
PDEVICE, hardware binding and logical format must validate. A
memory header cannot claim the screen token. All operations require
an active session, including RAM-only operations.

- Screen: existing RG_Device, logical packed INDEX4, mode-12 aperture.
- 4x1 memory DDB: existing planar provider, row-interleaved plane
  rows, logical packed INDEX4.
- 1x1 memory DDB: existing mono header validation, logical row
  address mapping (small/huge) and RG_Device binding.
- Reject 1x8, packed 1x4 and other unsupported headers; no silent
  color reinterpretation.

Each prepared memory operand has its own short-lived context. Logical
addresses are mapped to checked selector byte callbacks; screen
callbacks remain in existing hardware binding. Resolve both required
operands before raster access. Equal memory views normalize to one
device, even if two header tokens differ, preserving overlap direction.
Conflicting views with equal tokens or overlapping selector/byte ranges
are refused. Huge selector ranges conservatively include gaps. Disjoint
small spans in one selector are allowed. Caller must provide a single
stable address space without hidden selector aliases (cannot infer OS
selector aliasing from a near header). No callbacks retained across
calls. Caller serializes drawing and owns cursor exclusion.

## Raster operations

Pixel and ScanLR reuse shared physical raw semantics for all targets.
Blit uses shared solid-pattern ROP3 traversal with matching raw
INDEX4/INDEX1 copies, all binary ROPs and explicit mono mask transfers.
Truth-table source-independent operations ignore the source entirely;
pattern-independent operations ignore pattern. Dependent pattern
requires explicit destination-format raw pixel, not a realized brush.

Mixed transfers require explicit physical background nibble; mono->4
also requires physical text nibble. Source mono 0 becomes text,
1 background, then ROP3 executes against raw destination. Color->mono
maps source matching background to 1, all else 0; text unused.
Same-format transfer never performs color conversion. Physical objects,
tile brush realization, full DRAWMODE parsing and native cursor/DIB
marshalling remain later work.

## Validation

Targeted fixture extends actual staged mode-12 RG_Hardware with
independent planar DOS mock and separate guarded selector byte storage.
9 ordered target pairs x 256 ROP3 truth tables x 6 destination pixels
= 13824 comparisons to independent per-bit oracle. Full raw small DDB
and mono buffer comparisons after each operation. Huge 641x480 planar
DDB and 641x820 mono DDB exercise selector crossings, odd-width tails,
row/selector padding, clipped reduction and expansion, point scans
and overlap through distinct header tokens. Full raw memory comparison
checks source/padding preservation. Invalid source/format/identity,
conflicting aliases, missing or out-of-range physical colors/pattern,
and inactive screen refused without memory accesses. Tests do not
establish private native DDI layout or native selector mapping.

No native rebuild or 86Box repeat required. Native baseline v0136
remains unchanged (1409 primary code bytes free, KERNEL-only imports).
Next v0146: staged planar physical pen/brush and DRAWMODE conversion
including mono dither and resolved tiles; then geometry/text/cursor/DIB
and platform mode/VDD lifecycle with Win16-local segment audit.
Retain second chipset S3 software baseline and acceleration goal,
Paintbrush selection-lag comparison and slow planar scalar-I/O backlog.
