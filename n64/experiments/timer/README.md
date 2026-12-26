# libdragon timer test

Checks `n64/patches/libdragon-timer-overdue.patch`.

    N64_INST=... make
    LOG_UNTIL='TEST done' ../../tools/ares_run.sh $PWD/timertest.z64 $PWD/t.png 120
    grep TEST t.log

Without the patch: `timer: LOST`, `sleep: NEVER WOKE`, `repeating: 0 more`.
With it: `fired`, `woke`, `50 more`, and each sleep takes as long as asked.
