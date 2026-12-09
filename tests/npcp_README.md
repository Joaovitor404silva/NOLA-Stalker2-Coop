# NPC sync under latency: the live check (w/npcspawn, 1.4.1)

`npcp_lag.plan` cold boots pair 2 with 60 ms delay each way, 40 ms jitter and 2% packet loss (boot-only net flags), waits in a
calm town, then `npcp_lagfight_spec.txt` spawns five blind dogs with the spec verb `spawn` (never with a scene: the scene runner
stalls the host) and the plan waits 60 s. Read the client's 10 s stats, not the spec verdict:

- `playout natkinauto= ... kin em_movimento quadros= extrapolados= travados=`: share of moving-copy frames past the newest sample.
- `natpoll=1 lidas=`: snapshots the copy code got, of 100 per 10 s.
- `relay stats 10s: ... over 1200 B: | frag tx= rx= whole= repaired= lost=` on both sides.

Before (all three off: `netfrag=0,natkinauto=0,natfeedall=0`, netloss=0.06 for the unsplit datagram): 99.9% extrapolated, 0.57% frozen,
50-92 snapshots read, ~6% lost. After: 1.3-1.6% extrapolated, 0 frozen, 95-100 read, 0 lost, nothing over 1200 B.

`npcp_report_spec.txt` runs the report command (dev builds; the same code as Ctrl+F10) on both sides. Check the newest file in
`<bridge>\reports` for raw IPs and names by hand; the masking itself is covered by `tests\slog`.

A plan needs `harness.ps1 down -Cold` first, a lock taken from the folder the plan is run from, and at most 2 `run` steps per lock.
