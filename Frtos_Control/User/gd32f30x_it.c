#include "gd32f30x_it.h"
#include "systick.h"

void NMI_Handler(void) {}

void HardFault_Handler(void) {
  while (1) {
  }
}

void MemManage_Handler(void) {
  while (1) {
  }
}

void BusFault_Handler(void) {
  while (1) {
  }
}

void UsageFault_Handler(void) {
  while (1) {
  }
}

void DebugMon_Handler(void) {}

// for Free Rtos

#if 0

void SVC_Handler(void){}
void PendSV_Handler(void){}
// For Free Rtos
void SysTick_Handler(void){delay_decrement();}
#endif
