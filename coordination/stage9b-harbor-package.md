# Stage 9B authorized Harbor packaging — 2026-12-28 (Australia/Sydney)
User expressly authorized packaging RESONANT-SKY-UI-stage9B.fwsc for Harbor. Source c565150fb5a56a1ee156ac29cf79711600fb4600 validated by CI 52111655961 job 161135843863 SUCCESS. Isolated branch feature/resonant-sky-locus-stage9b-package; package-only commits 161dc5ccac0cf6a5aef428fc835a945f454eb2a2 script, 6d437184ffbe9b09f2d7485f2ef2a6111cab7525 workflow. Packaging CI 52112613206 in progress. Pinned app SHA-256 391a6d691f6d0696c62590a7d936f8e9d50045524b57023aed549e44d14ea041, app 223836 B, OTA 42ac572eb07b1989294bf58abadba442a41c1e7a84fadde6a241f18b68207aa4, RAM/POOL/flash free 4220/8664/357728 B, exact overlay. Independent decode/CRC/checksum required on downloaded artifact. No protected refs, merge/release/flash. Restore manual-only packaging workflow after successful run. Harbor runtime still pending.


## Delivery verification

- Workflow run 52112613206, job 161138878610: SUCCESS (all regressions, native build, packaging validation and artifact upload).
- Artifact 17977591358: 341224 bytes; ZIP SHA-256 203364b6f92d8f6916952de8d85c2192f3748e8d3c6e85797d888f7d9ec1725a, matched downloaded archive.
- Standalone RESONANT-SKY-UI-stage9B.fwsc: 610152 bytes; SHA-256 63db24dba1c52d06f00242f98cbdf2e1191294bd435bdaa9463b0d8701ce16b8.
- Independent verification: product FM-1_902, all CRCs pass, decoded app exact (391a6d691f6d0696c62590a7d936f8e9d50045524b57023aed549e44d14ea041), loader SHA-256 42ac572eb07b1989294bf58abadba442a41c1e7a84fadde6a241f18b68207aa4. Native reserve checks passed.
- Saved in Library: libfile_f525e3c28248819193fc928f02eb15d6, version 0; local file checksum rechecked after save.
- Manual-only package trigger restored at 4a0728ba1a48ec6ee128daf020b2b518725fffe1.
- Awaiting Harbor runtime validation; no flash, release or protected-branch merge performed.
