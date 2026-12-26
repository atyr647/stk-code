/* A cartridge read collected by another thread must still wake its waiter.
 *
 * The main thread starts a read and sleeps until it is done, as any file read
 * does. A second thread collects the completion first, with interrupts off --
 * what dma_finished(), a full queue or a debug print (io_write) can do in the
 * game, where the sound mixer makes its own reads. */
#include <libdragon.h>

#define BYTES     (64 * 1024)

static uint8_t buf[BYTES] __attribute__((aligned(16)));
static volatile uint64_t ticket;
static volatile int waiting, done_reads;

static int collector(void *arg)
{
    int stuck_on = -1;
    uint32_t since = 0;
    while (1)
    {
        disable_interrupts();
        if (waiting)
        {
            while (*PI_STATUS & 1) {}           /* the transfer ends ... */
            dma_finished(ticket);               /* ... and is collected here */
        }
        enable_interrupts();
        if (stuck_on != done_reads)
            stuck_on = done_reads, since = TICKS_READ();
        else if (TICKS_SINCE(since) > TICKS_FROM_MS(1000))
        {
            debugf("TEST LOST: the reader still sleeps after %d reads\n", done_reads);
            debugf("TEST done\n");
            while (1) {}
        }
    }
    return 0;
}

static void tick(int ovfl) {}

int main(void)
{
    debug_init_isviewer();
    timer_init();                   /* before kernel_init, as the game does */
    kernel_init();
    new_timer(TICKS_FROM_MS(5), TF_CONTINUOUS, tick);   /* something to reschedule on */
    kthread_new("collector", 4096, -1, collector, NULL);
    for (int i = 0; i < 200; i++)
    {
        data_cache_hit_writeback_invalidate(buf, BYTES);
        ticket = dma_read_async(buf, 0x10001000, BYTES);
        waiting = 1;
        dma_wait_finished(ticket);
        waiting = 0;
        done_reads++;
    }
    debugf("TEST ok: woke after all %d reads\n", done_reads);
    debugf("TEST done\n");
    while (1) {}
}
