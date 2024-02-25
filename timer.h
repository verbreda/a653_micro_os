#if !defined(_TIMER_H)
#define  _TIMER_H 

void TimerStart(void);

typedef void(*TickHandler_t)(void);

void TickSetCallback(TickHandler_t callback);

void sleep(uint32_t s);
void msleep(uint32_t ms);

void timer_handler(void);

uint64_t GetTicks(void);
uint64_t GetTimeMS(void);

#endif  /* _TIMER_H  */
