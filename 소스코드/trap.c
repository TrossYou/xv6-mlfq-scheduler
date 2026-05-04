#include "types.h"
#include "defs.h"
#include "param.h"
#include "memlayout.h"
#include "mmu.h"
#include "proc.h"
#include "x86.h"
#include "traps.h"
#include "spinlock.h"

// Interrupt descriptor table (shared by all CPUs).
struct gatedesc idt[256];
extern uint vectors[];  // in vectors.S: array of 256 entry pointers
struct spinlock tickslock;
uint ticks;

void
tvinit(void)
{
  int i;

  for(i = 0; i < 256; i++)
    SETGATE(idt[i], 0, SEG_KCODE<<3, vectors[i], 0);
  SETGATE(idt[T_SYSCALL], 1, SEG_KCODE<<3, vectors[T_SYSCALL], DPL_USER);

  initlock(&tickslock, "time");
}

void
idtinit(void)
{
  lidt(idt, sizeof(idt));
}

// 모든 프로세스의 대기 시간을 증가시키고, Aging 메커니즘을 적용하여 프로세스 우선순위를 상승시키는 함수
void increase_waits_and_check_aging(void) {
	struct proc *p;

	// ptable의 모든 프로세스를 순회
  for (p = ptable.proc; p < &ptable.proc[NPROC]; p++) {
    if (p->state == RUNNABLE) {
      // RUNNABLE 상태의 프로세스의 cpu_wait를 증가
      p->cpu_wait++;
    } else if (p->state == SLEEPING) {
      // SLEEPING 상태의 프로세스의 io_wait_time을 증가
      p->io_wait_time++;
    }

    // aging 조건을 만족하는 경우 우선순위를 한 단계 상승
    if(p->cpu_wait>=250){
      increase_priority_level(p);
    }
  }
}

//PAGEBREAK: 41
void
trap(struct trapframe *tf)
{
  if(tf->trapno == T_SYSCALL){
    if(myproc()->killed)
      exit();
    myproc()->tf = tf;
    syscall();
    if(myproc()->killed)
      exit();
    return;
  }

  switch(tf->trapno){
  case T_IRQ0 + IRQ_TIMER:
    if(cpuid() == 0){
      acquire(&tickslock);
      ticks++;

    struct proc* p = myproc();
    //cpu_burst, cpu_sued 추가	
    if(p && p->pid > 2) { 
      p->cpu_burst++;
      p->cpu_used++;
      // 프로세스 종료 조건 검사
      if( p->cpu_used == p->end_time) {
#ifdef DEBUG
          cprintf("PID: %d uses %d ticks in mlfq[%d], total(%d/%d)\n",
                  p->pid, p->cpu_burst, p->q_level, p->cpu_used, p->end_time);
          cprintf("PID: %d, used %d ticks. terminated\n", p->pid, p->cpu_used);
#endif
        // kill(p->pid); //프로세스 종료
        p->killed = 1; // 추가로 killed 플래그 설정
      }
    }

      acquire(&ptable.lock);
      increase_waits_and_check_aging();
      release(&ptable.lock);
      wakeup(&ticks);
      release(&tickslock);
    }

    lapiceoi();
    break;
  case T_IRQ0 + IRQ_IDE:
    ideintr();
    lapiceoi();
    break;
  case T_IRQ0 + IRQ_IDE+1:
    // Bochs generates spurious IDE1 interrupts.
    break;
  case T_IRQ0 + IRQ_KBD:
    kbdintr();
    lapiceoi();
    break;
  case T_IRQ0 + IRQ_COM1:
    uartintr();
    lapiceoi();
    break;
  case T_IRQ0 + 7:
  case T_IRQ0 + IRQ_SPURIOUS:
    cprintf("cpu%d: spurious interrupt at %x:%x\n",
            cpuid(), tf->cs, tf->eip);
    lapiceoi();
    break;

  //PAGEBREAK: 13
  default:
    if(myproc() == 0 || (tf->cs&3) == 0){ //p가 NULL인지 확인
      // In kernel, it must be our mistake.
      cprintf("unexpected trap %d from cpu %d eip %x (cr2=0x%x)\n",
              tf->trapno, cpuid(), tf->eip, rcr2());
      panic("trap");
    }
    // if(p){
      // In user space, assume process misbehaved.
      cprintf("pid %d %s: trap %d err %d on cpu %d "
              "eip 0x%x addr 0x%x--kill proc\n",
              myproc()->pid, myproc()->name, tf->trapno,
              tf->err, cpuid(), tf->eip, rcr2());
      myproc()->killed = 1;
      break;
    // }
  }

  // Force process exit if it has been killed and is in user space.
  // (If it is still executing in the kernel, let it keep running
  // until it gets to the regular system call return.)
  if(myproc() && myproc()->killed && (tf->cs&3) == DPL_USER)
    exit();

  // Force process to give up CPU on clock tick.
  // If interrupts were on while locks held, would need to check nlock.
  // CPU를 양보할 시점 확인
  struct proc *p = myproc();
  if(p&& p->state == RUNNING && tf->trapno == T_IRQ0+IRQ_TIMER){
		if(p->cpu_burst >= p->time_quantum){
			acquire(&tickslock);
      if(p->pid > 3){
#ifdef DEBUG
				cprintf("PID: %d uses %d ticks in mlfq[%d], total(%d/%d)\n",
								p->pid, p->cpu_burst, p->q_level, p->cpu_used, p->end_time);
#endif
      }
      release(&tickslock);
      yield();
    }	
	}
  // Check if the process has been killed since we yielded
  if(myproc() && myproc()->killed && (tf->cs&3) == DPL_USER)
    exit();
}