#include <libdragon.h>
/* The game's engine sound, driven as al_n64.c drives it */
static void poll_some(int n)
{
    for (int i = 0; i < n; i++)
    {
        while (!audio_can_write()) {}
        short *b = audio_write_begin();
        mixer_poll(b, audio_get_buffer_length());
        audio_write_end();
    }
}
static uint32_t seed = 1;
static uint32_t rnd(uint32_t n) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed % n; }
int main(void)
{
    debug_init_isviewer();
    dfs_init(DFS_DEFAULT_LOCATION);
    audio_init(32000, AUDIO_DEFAULT_LATENCY);
    mixer_init(24);
    wav64_init_compression(2);
    static wav64_t wa, wb;
    wav64_open(&wa, "rom:/engine_large.wav64");
    wav64_open(&wb, "rom:/engine_small.wav64");
    wa.wave.loop_len = wa.wave.len; wb.wave.loop_len = wb.wave.len;     /* as al_n64.c does */
    wav64_t *a = &wa, *b = &wb;
    debugf("TEST len %d loop %d; %d %d, rate %.0f\n", a->wave.len, a->wave.loop_len, b->wave.len, b->wave.loop_len, a->wave.frequency);
    for (int round = 0; round < 3000; round++)
    {
        const int ch = rnd(2);
        wav64_t *w = rnd(4) ? a : b;
        const int op = rnd(6);
        if (round % 100 == 0) debugf("TEST round %d\n", round);
        if (op == 0 || !mixer_ch_playing(ch))
        {
            mixer_ch_play(ch, &w->wave);
            mixer_ch_set_loop(ch, rnd(8) != 0);
        }
        else if (op == 1) { float f = a->wave.frequency * (0.5f + rnd(150) / 100.0f); mixer_ch_set_freq(ch, f > 32000 ? 32000 : f); }
        else if (op == 2) mixer_ch_set_vol(ch, rnd(3) ? 0.5f : 0.0f, rnd(3) ? 0.5f : 0.0f);
        else if (op == 3) mixer_ch_stop(ch);
        else if (op == 4) mixer_ch_set_loop(ch, rnd(2));
        poll_some(1 + rnd(12));
    }
    debugf("TEST done\n");
    while (1) {}
}
