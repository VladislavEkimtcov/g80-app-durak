# g80-app-durak

Podkidnoy Durak (2 players, 36 cards) for the Genesis G80 "Apps" launcher (`libg80app`, [spec 50](specs/50_durak.md)).

## Building

Clone alongside `g80-platform` (or set `G80_PLATFORM` to its path):

```bash
./build.sh target   # -> build/durak/{app.json,bin/durak,data/icon.png} + build/durak_tools/durakcli
./build.sh host     # -> build/host/durak/{durak,durakcli,durakcli_O2,test_durak}
./build.sh all      # both host and target
```

If `g80-platform/build/sdk/libg80app.a` (or `build/host/sdk/libg80app.a`) is missing, `build.sh` invokes `$G80_PLATFORM/build.sh` automatically.

## Testing

```bash
./test.sh                # unit tests, save.txt parity, 10,000-game differential test, AI timings, headless screens
./test.sh --quick        # same with a 500-game differential test
python3 test_diff.py     # differential test against the Python oracle in oracle/
python3 test_save.py     # save.txt compatibility against the Python oracle
```

## Releasing

1. Bump [`VERSION`](VERSION) to `X.Y.Z`, commit, tag `vX.Y.Z`, and push the tag:

   ```bash
   git tag vX.Y.Z
   git push origin main vX.Y.Z
   ```

   The release workflow checks that the tag equals `v$(cat VERSION)`, runs `./test.sh` and `./package.sh`, and attaches `dist/durak-X.Y.Z.g80pkg` to the GitHub Release.
2. List the release in `g80-source` with:

   ```bash
   tools/g80source.py add <Release asset URL>
   ```
