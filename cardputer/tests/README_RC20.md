# rc20 test coverage and hardware checks

Run `./tools/run_host_tests.sh` for ASan/UBSan pure C models plus NVS stubs.

New automated cases:
- Three arcade models: 10,000 deterministic key/step pairs per game, bounds
  queries, score invariants, speed floor; explicit Tetris line clear, race
  collision/restart, platform jump.
- Calculator: precedence, parentheses, unary signs, decimals, division by zero,
  incomplete input, non-finite results and depth limit.
- Existing Turkish RSS and preferences regression tests remain enabled.

Required physical checks (not performed by the agent):
1. Open each of the four games; start, pause, resume, lose, restart and exit.
2. Power cycle after a new record and check all four saved records.
3. Tetris: rotate at walls; complete multiple lines; stack to the ceiling.
4. Platform: jump onto a raised tile, avoid floor gaps; test keyboard repeat.
5. Race: dodge obstacles, verify collisions and increasing speed.
6. Calculator: type `(12+3)*2`, Enter -> 30; backspace; clear; invalid division.
7. Set idle clock to 30s; wait on home; first key wakes without launching app.
8. Play HTTPS MP3, stop rapidly, switch to SD audio; verify no crash/leak.
9. Fetch RSS while radio is queued/running: request must be rejected, not queued.
10. Exercise TLS failure and low-heap allocation paths, verify list recovery.

Only one news source (TRT) currently exists in this approved base; there is no
multi-feed selector. The reserved last_news_feed field is not presented as an
implemented multi-feed feature.
