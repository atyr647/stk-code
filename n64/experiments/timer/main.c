#include <libdragon.h>
/* Does a timer still fire if it comes due just before another one starts? */
static volatile uint32_t fired_at, thread_woke;
static void a_cb(int o) { fired_at = TICKS_READ(); }
static void b_cb(int o) {}
static void spin(uint32_t us) { uint32_t t = TICKS_READ(); while (TICKS_DISTANCE(t, TICKS_READ()) < (int32_t)TICKS_FROM_US(us)); }
static volatile int n_cont;
static void c_cb(int o) { n_cont++; }
static int sleeper(void *arg) { kthread_sleep(TICKS_FROM_MS(5)); thread_woke = TICKS_READ(); return 0; }
int main(void)
{
    debug_init_isviewer();
    timer_init();      /* before kernel_init: new threads copy the interrupt mask */
    kernel_init();
    timer_link_t *a, b;

    /* 1: timer A comes due while interrupts are off, then B is started */
    fired_at = 0;
    disable_interrupts();
    uint32_t t0 = TICKS_READ();
    a = new_timer(TICKS_FROM_US(100), TF_ONE_SHOT, a_cb);
    spin(300);
    start_timer(&b, TICKS_FROM_MS(1), TF_ONE_SHOT, b_cb);
    enable_interrupts();
    spin(200000);
    debugf("TEST timer: %s\n", fired_at ? "fired" : "LOST");

    /* 2: the same with a sleeping thread as A */
    thread_woke = 0;
    kthread_new("sleeper", 16384, 5, sleeper, 0);    /* runs, then sleeps */
    disable_interrupts();
    spin(7000);
    start_timer(&b, TICKS_FROM_MS(1), TF_ONE_SHOT, b_cb);
    enable_interrupts();
    spin(200000);
    debugf("TEST sleep: %s\n", thread_woke ? "woke" : "NEVER WOKE");
    /* 3: a repeating timer survives long stretches with interrupts off */
    new_timer(TICKS_FROM_MS(2), TF_CONTINUOUS, c_cb);
    for (int i = 0; i < 50; i++)
    {
        disable_interrupts(); spin(9000); start_timer(&b, TICKS_FROM_MS(1), TF_ONE_SHOT, b_cb); enable_interrupts();
        spin(2000);
    }
    int before = n_cont; spin(100000);
    debugf("TEST repeating: %d more in 100 ms (about 50 expected)\n", n_cont - before);

    /* 4: long sleeps are not cut short */
    for (int ms = 1; ms <= 5000; ms *= 17)
    {
        uint32_t t = TICKS_READ(); kthread_sleep(TICKS_FROM_MS(ms));
        debugf("TEST sleep %d ms took %lu ms\n", ms, (unsigned long)((uint32_t)(TICKS_READ() - t) / (TICKS_PER_SECOND / 1000)));
    }
    debugf("TEST done\n");
    while (1) {}
}
