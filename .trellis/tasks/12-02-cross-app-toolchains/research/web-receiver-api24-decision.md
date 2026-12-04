# Web API 24 compatibility check for the Core receiver

On December 4, 2026, root approved a hosted compile of the accepted receiver at
`97cad7ed134f6f9f3f1dae00a1a4a51586b4a524`. Core job `144777261962`
compiled that revision with HarmonyOS API 26. Before any Web receiver wiring,
the Web OHOS package job must compile the same sources with its verified API 24
command-line tools archive. Its SHA-256 is
`3d37eb5a3a81358a9731c35265f4f29d8ecf1028b0bbbb777f2928cd6990aa83`.

Use a fresh fixture in the hosted runner's temporary directory. Synchronize the
ten modules from Core Git blobs and check them before and after assembly. The
canonical synchronization manifest has SHA-256
`075d71ab737c731414a804c094583484210efeb0ddd045df2e9f045a68c497de`.
The Core fixture imports all ten modules and type-checks the factory with
`ReceiverPorts`. Use the archive's bundled Node, Hvigor and OHOS plugin to
assemble the unsigned fixture. Verify its bundle, bytecode, compile SDK version,
API 18 minimum and API 24 target. Keep the fixture outside the Web HAP and APP.

Root owns the workflow and receipt. The Web product continues to use Core
`b756b2eaf9fb941d6bdad30a7ba4262d7341e2ce`. Actual Web platform ports,
caller authentication, canonical capability generation, grant lifetime, preview
UI and device execution require their own implementation and hosted evidence.
