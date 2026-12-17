# The Bouncer port

Brief: docs/BRIEF.md

Read the brief, load the `recomp-port-baseline` skill, then run `bd ready`.

- Test with `python tools/devtest.py` (`build`, then `check`). Add a check for each bug fixed there.
- `ps2-native-recomp/` is a pinned submodule. Its changes live in `patches/`; never commit inside it.
- Never use the real card `ps2-native-recomp/games/bouncer/bouncer.ps2` or its `keys.ini` in a test.
- No game data, generated code or private paths in tracked files (`python tools/check_repo.py`). Run it before every push: `origin` is public.
