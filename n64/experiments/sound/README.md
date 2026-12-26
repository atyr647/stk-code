# Engine sound stress test

Plays the game's engine sounds as `n64/compat/src/al_n64.c` does, with random
play, stop, loop, pitch and volume changes. Checks
`n64/patches/libdragon-ulc-unaligned-seek.patch`.

    N64_INST=... make
    LOG_UNTIL='TEST done|ASSERTION' ../../tools/ares_run.sh $PWD/ulctest.z64 $PWD/t.png 420
    grep -a 'TEST done\|ASSERTION' t.log

Without the patch it asserts `wpos % ULC_BLOCK_SIZE == 0` at once.
It only shows that nothing crashes, not that the sound is right.
