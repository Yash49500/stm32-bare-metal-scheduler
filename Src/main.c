#include <stdint.h>

/* ---------------------------------------------------------
   Register Definitions
   All addresses derived from RM0383
   --------------------------------------------------------- */

//   RCC - Reset and Clock Control
//   Base: 0x40023800
//   AHB1ENR offset: 0x30


#define RCC_AHB1ENR    (*(volatile uint32_t *)0x40023830)
#define SYST_CSR       (*(volatile uint32_t *)0xE000E010)
#define SYST_RVR       (*(volatile uint32_t *)0xE000E014)
#define SYST_CVR       (*(volatile uint32_t *)0xE000E018)


// GPIOC
//   Base: 0x40020800
#define GPIOC_MODER    (*(volatile uint32_t *)0x40020800)
#define GPIOC_BSRR     (*(volatile uint32_t *)0x40020818)

/* ---------------------------------------------------------
   Bit Definitions
   --------------------------------------------------------- */

#define RCC_GPIOC_EN   (1U << 2)   // Bit 2 enables GPIOC clock
#define PIN13_SET      (1U << 13)   //BSRR lower: set PC13 high
#define PIN13_RESET    (1U << 29)   //BSRR upper: reset PC13 low



volatile uint32_t tick_count = 0;

//---------------------------------------------------------------------------------------------------TASK STATE ENUM--------------------------------------------------------------------------------------
typedef enum {
    TASK_RUNNING = 0,
    TASK_READY   = 1,
    TASK_BLOCKED = 2
} TaskState_t;

//---------------------------------------------------------------------------------------------------TASK STRUCTURE--------------------------------------------------------------------------------------

typedef struct {
    uint32_t    stack[256];
    uint32_t   *sp;
    uint32_t    priority;
    TaskState_t state;      // type is now self-documenting
    char        name[16];
} TCB_t;

//------------------------------------------------------------------------------------------------- Task Declaration -----------------------------------------------------------------------------------------

TCB_t tcb_led;
TCB_t tcb_counter;
TCB_t tcb_idle;

volatile uint32_t current_task = 0;  // index into task array
TCB_t *tasks[3] = {&tcb_led, &tcb_counter, &tcb_idle};

//-------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------

//----------------------------------------------------------------------------------------------------------------- Task Scheduler Init -----------------------------------------------------------------------

void scheduler_task_init(TCB_t *tcb, void (*task_func)(void), uint32_t priority, const char *name) {

//   Set up fake exception frame at top of stack
//     Hardware expects this layout on exception return
    tcb->stack[255] = 0x01000000;        // xPSR: Thumb bit set
    tcb->stack[254] = (uint32_t)task_func; // PC: start of task
    tcb->stack[253] = 0xFFFFFFFD;        // LR: EXC_RETURN value
    tcb->stack[252] = 0x00000000;        // R12
    tcb->stack[251] = 0x00000000;        // R3
    tcb->stack[250] = 0x00000000;        // R2
    tcb->stack[249] = 0x00000000;        // R1
    tcb->stack[248] = 0x00000000;        // R0

    // Set up R4-R11 (manually saved by scheduler)
    tcb->stack[247] = 0x00000000;        // R11
    tcb->stack[246] = 0x00000000;        // R10
    tcb->stack[245] = 0x00000000;        // R9
    tcb->stack[244] = 0x00000000;        // R8
    tcb->stack[243] = 0x00000000;        // R7
    tcb->stack[242] = 0x00000000;        // R6
    tcb->stack[241] = 0x00000000;        // R5
    tcb->stack[240] = 0x00000000;        // R4

    // SP points to R4 position — top of saved frame
    tcb->sp = &tcb->stack[240];

    // Set task metadata
    tcb->priority = priority;
    tcb->state    = TASK_READY;

    // Copy name string into TCB
    uint32_t i = 0;
    while(name[i] && i < 15) {
        tcb->name[i] = name[i];
        i++;
    }
    tcb->name[i] = '\0';
}

//------------------------------------------------------------------------------------------------------------ SysTick Init function -------------------------------------------------------------------
void SysTick_Init( uint32_t reload_val )
{

	SYST_CVR = 0 ; //CLEAR CURRENT VALUE
	SYST_RVR = reload_val ; //LOADING VALUE TO RVR
	SYST_CSR = (1U << 0) |
			   (1U << 1) |
			   (1U << 2);
}
//------------------------------------------------------------------------------------------------------------- Delay_ms ----------------------------------------------------------------------------------
void delay_ms (uint32_t ms)
{
	//  SysTick_Init(15999);
	uint32_t start = tick_count;
	while (tick_count < start+ ms) {}

}

//---------------------------------------------------------------------------------------------------------------- Task LED -------------------------------------------------------------------------------

void task_led(void) {
    while(1) {
        GPIOC_BSRR = PIN13_SET;    // LED OFF
        delay_ms(500);
        GPIOC_BSRR = PIN13_RESET;  // LED ON
        delay_ms(500);
    }
}

//---------------------------------------------------------------------------------------------------------------- Task counter -------------------------------------------------------------------------------

void task_counter(void) {
    volatile uint32_t count = 0;
    while(1) {
        count++;
        delay_ms(100);
    }
}

//----------------------------------------------------------------------------------------------------------------- Task Idle -------------------------------------------------------------------------------

void task_idle(void) {
    while(1) {
        // do nothing — runs when no other task is ready
        // CPU sits here burning cycles
        __asm volatile("NOP");
    }
}

//-------------------------------------------------------------------------------------------------------------- SysTick Handler ------------------------------------------------------------------

void SysTick_Handler(void) {

    tick_count++;

    // Save R4-R11 of current task

    __asm volatile("PUSH {R4-R11}");

    // Save current PSP into current TCB

    __asm volatile(
        "MRS R0, PSP          \n"  // read Process Stack Pointer into R0
        "STR R0, %0           \n"  // store R0 into tasks[current_task]->sp
        : "=m" (tasks[current_task]->sp)
        :
        : "r0"
    );

    // Step 3: Pick next task (round robin)

    current_task++;
    if(current_task >= 3) {
        current_task = 0;
    }

    // Load next task's SP into PSP

    __asm volatile(
        "LDR R0, %0           \n"  // load tasks[current_task]->sp into R0
        "MSR PSP, R0          \n"  // write R0 into Process Stack Pointer
        :
        : "m" (tasks[current_task]->sp)
        : "r0"
    );

    // Restore R4-R11 of next task

    __asm volatile("POP {R4-R11}");

    // Return using PSP

    __asm volatile("BX LR");
}

//-------------------------------------------------------------------------------------------------------- Scheduler_start -----------------------------------------------------------------------

void scheduler_start(void) {

    /* Set PSP to first task's stack pointer */
    __asm volatile(
        "LDR R0, %0       \n"  // load tasks[0]->sp into R0
        "MSR PSP, R0      \n"  // set PSP to first task's stack
        :
        : "m" (tasks[0]->sp)
        : "r0"
    );

    /* Switch to PSP — write 0x02 to CONTROL register */
    __asm volatile(
        "MOV R0, #0x02    \n"  // CONTROL.SPSEL = 1 means use PSP
        "MSR CONTROL, R0  \n"  // write to CONTROL register
        "ISB              \n"  // instruction sync barrier — mandatory after MSR CONTROL
        ::: "r0"
    );

    /* Jump to first task directly */
    task_led();
}



// ----------------------------------------------------------------------------------------------------------------- Main ---------------------------------------------------------------------------

int main(void) {
    RCC_AHB1ENR |= RCC_GPIOC_EN;
    GPIOC_MODER &= ~(3U << 26);
    GPIOC_MODER |=  (1U << 26);
    SysTick_Init(15999);

    scheduler_task_init(&tcb_led,     task_led,     1, "LED");
    scheduler_task_init(&tcb_counter, task_counter, 1, "COUNTER");
    scheduler_task_init(&tcb_idle,    task_idle,    0, "IDLE");

    scheduler_start();

}
