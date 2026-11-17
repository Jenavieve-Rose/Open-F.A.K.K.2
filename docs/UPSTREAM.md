# Upstream sources

The folders under `vendor/` are pristine copies of donor code. They are never edited: changes are made in the forked copies under `engine/` and `game/`. `scripts/vendor-hash.sh --check` (run by `scripts/audit.sh`) fails if any file under `vendor/` changes.

Tree hash = SHA-256 of the sorted `shasum -a 256` list of every file in the folder.

| Folder | Origin | Version | Files | Tree hash (SHA-256) | Licence | Copied |
| --- | --- | --- | --- | --- | --- | --- |
| `vendor/ritual` | `fakk2-master/source/source` — Ritual Entertainment's released F.A.K.K.2 tools and source, game version 1.02 | 1.02 | 231 | `798444b10a506ab171538538b783f7cbd3ff5e006cb08f0f3b99a1097dc1bc3b` | Ritual limited licence (`game/LICENSE-ritual.md`) | 2026-11-17 |
| `vendor/openmohaa` | `openmohaa-main` snapshot of https://github.com/openmoh/openmohaa | 0.83.0 (`cmake/identity.cmake`) | 2586 | `d596f1f3c8390edfafee5a1269869ed00df58535575145e8ed9bfd5855fe29b1` | GPL-2.0 (`COPYING.txt`) | 2026-11-17 |
| `vendor/quake3e` | `code/renderervk` and `COPYING.txt` from https://github.com/ec-/Quake3e | commit `dec793de9677bc9c16c7027e8905c2d4f4643a19` (2026-11-15) | 47 | `9934442906688c47fb5d8c5cfbb03ddf04f01c6b9802e34145e7f0e82afbda24` | GPL-2.0 (`COPYING.txt`) | 2026-11-17 |

## Exclusions

These files were left out of the copies because the tree must hold no Windows binaries or game data (audit S6):

- `vendor/openmohaa`: the `build/` folder, `code/gamespy/qr2/querytest.exe`, `code/gamespy/pt/fpupdate/fpupdate.exe`, `code/thirdparty/libs/win32/SDL2.dll`, `code/thirdparty/libs/win64/SDL2.dll`.
- All copies: `.DS_Store` files.

## Updating a copy

1. Replace the folder with the new upstream files, applying the exclusions above.
2. Run `scripts/vendor-hash.sh` and record the new hash, version and date in the table.
3. Re-apply any forked changes under `engine/` or `game/` in a separate commit.
