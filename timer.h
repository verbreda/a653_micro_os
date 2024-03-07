#if !defined(_TIMER_H)
#define  _TIMER_H 

#ifdef __cplusplus
extern "C" {
#endif

void TimerStart(void);

typedef void(*TickHandler_t)(void);

void TickSetCallback(TickHandler_t callback);

void sleep(uint32_t s);
void msleep(uint32_t ms);

void timer_handler(void);

uint64_t GetTicks(void);
uint64_t GetTimeMS(void);

#ifdef __cplusplus
}
#endif

#endif  /* _TIMER_H  */
