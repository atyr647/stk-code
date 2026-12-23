// N64, -DSTK_N64_LOG_HEAP=ON: where a race frame's time goes, reported by the
// heartbeat in main_loop.cpp. STK_N64_TIME(slot) times the rest of its block.
#ifndef STK_N64_TIME_H
#define STK_N64_TIME_H

#if defined(N64) && defined(STK_N64_LOG_HEAP)
enum
{
    N64T_DRAW,          // IrrDriver::update
    N64T_STEP,          // one physics step: the whole of updateRace
    N64T_KARTS,
    N64T_PHYSICS,
    N64T_OBJECTS,
    N64T_PROJECTILES,
    N64T_GRAPHICS,      // World::updateGraphics
    N64T_TRACK,         // World::updateTrack
    N64T_COUNT
};
extern unsigned stk_n64_time[N64T_COUNT];   // CPU counter ticks
extern unsigned stk_n64_calls[N64T_COUNT];

struct StkN64Timer
{
    int m_slot;
    unsigned m_start;
    static unsigned now()
    {
        unsigned t;
        __asm__ volatile("mfc0 %0, $9" : "=r"(t));     // Count, 46.875 MHz
        return t;
    }
    StkN64Timer(int slot) : m_slot(slot), m_start(now()) {}
    ~StkN64Timer()
    {
        stk_n64_time[m_slot] += now() - m_start;
        stk_n64_calls[m_slot]++;
    }
};
#define STK_N64_TIME(slot) StkN64Timer n64_timer_##slot(slot)
#else
#define STK_N64_TIME(slot)
#endif

#endif
