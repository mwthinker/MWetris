# TetrisEngine Notes

## Scope
- `srcLib/tetris` is the reusable rules/board/AI library consumed by app, network, tests, and CLI.
- `src` is only the CLI simulator; keep app/UI or network behavior out of `srcLib`.

## Build/Test
- `TetrisEngine_Test` is opt-in: configure with `-DTetrisEngine_Test=1` before expecting `build_debug/TetrisEngine/TetrisEngine_Test/` to exist.
- Focus tests with `ctest --test-dir build_debug/TetrisEngine/TetrisEngine_Test -R 'TetrisTest.testName' --output-on-failure`.
- Benchmarks are also opt-in with `-DTetrisEngine_Benchmark=1`.

## CLI Gotchas
- CLI flags use argparse in `src/flags.cpp`.
- Select ordered result fields by repeating `-o/--output`.
- Random-file input for `-f/--file-data` expects block numbers `0..6` (`I,J,L,O,S,T,Z`) and loops back to file start at EOF.
- AI scoring uses `AiWeights`; zero-weight features are skipped. Validate CLI weight changes with `TetrisEngine --help` or a short simulator run.
