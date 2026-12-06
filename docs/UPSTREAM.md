# Upstream

`keeperfx/` is KeeperFX v1.4.0 (GPL-2.0, keeperfx/LICENSE) from
https://github.com/dkfans/keeperfx, tag `v1.4.0`, commit `392c7ebdbbd6da6e9596ac769edb4353a01dca5f`,
taken with `git archive` (no history).

Changes for the RP2350 are marked `frank-dk1:` inside `#ifdef FRANK_DK1`
and listed in MODIFICATIONS.md.

`third_party/centijson/` is centijson (MIT, third_party/centijson/LICENSE.md)
from https://github.com/mity/centijson, commit `8c7a5fb42d9f55044d60592809288164adb4ca95`: the JSON DOM under
KeeperFX's TOML reader (keeperfx/deps/centitoml).

`third_party/miniz/` is miniz 3.1.2 (MIT, third_party/miniz/LICENSE), the
release's amalgamated miniz.c/miniz.h (miniz-3.1.2.zip, sha256
f0446d863f9c19926ad9483c523fdc42e42b8d4a6a431d27e09d49c79a140d9a): zlib's
compress/uncompress/crc32 for the engine (src/compat/zlib.h).
