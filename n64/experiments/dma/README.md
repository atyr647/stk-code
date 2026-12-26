# Lost cartridge-read wake-up

Checks `n64/patches/libdragon-dma-lost-wakeup.patch`.

    N64_INST=... ./run.sh

Without the patch: `TEST LOST` on the first read. With it: `woke after all 200`.
