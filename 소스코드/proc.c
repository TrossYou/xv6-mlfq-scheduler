#include "types.h"
#include "defs.h"
#include "param.h"
#include "memlayout.h"
#include "mmu.h"
#include "x86.h"
#include "proc.h"
#include "spinlock.h"
#include <stdbool.h>

struct ptable ptable;

static struct proc *initproc;

// MLFQ 인스턴스 생성
struct mlfq mlfq;

// 로그 활성화 플래그
int log_enabled = 0;

// TIME_QUANTUM 전역변수 선언
int time_quantum[NQUEUE] = {QUANTUM_0, QUANTUM_1, QUANTUM_2, QUANTUM_3};

int nextpid = 1;
extern void forkret(void);
extern void trapret(void);

static void  wakeup1(void *chan);

int get_time_quantum(int level){
  return time_quantum[level];
}

void increase_priority_level(struct proc *p){
  // init, idle, sh 프로세스는 항상 Level 3 큐에 위치해야 함
  if(p->pid <= 2 ) return;

  acquire(&mlfq.lock);
  if(p->q_level > 0){
    delete_from_queue(p);
    p->q_level--;
    p->time_quantum = time_quantum[p->q_level];
    add_to_queue(p);
    p->cpu_wait = 0; //대기 시간 초기화

#ifdef DEBUG
    cprintf("PID: %d Aging\n", p->pid);
#endif
  }
  release(&mlfq.lock);
}


void delete_from_queue(struct proc *p){
  int level = p->q_level; // 현재 프로세스의 큐 레벨
  int found = 0; // 프로세스를 찾았는지 여부

	for(int i = 0; i < mlfq.queue_size[level]; i++){
		if(mlfq.queues[level][i] == p){
      // 프로세스 성공!
      found = 1;
    // 프로세스를 찾았다면 이후의 프로세스를 앞으로 이동
      for(int j = i; j < mlfq.queue_size[level] -1;j++){
        mlfq.queues[level][j] = mlfq.queues[level][j+1];
      }
      break;
    }
  }
  // 프로세스를 찾았다면 큐 크기 줄임
  if(found){
    mlfq.queue_size[level]--;
    mlfq.queues[level][mlfq.queue_size[level]] = 0; // 마지막 항목은 0으로 설정
  }
}

void add_to_queue( struct proc *p){
	mlfq.queues[p->q_level][mlfq.queue_size[p->q_level]] = p;
	mlfq.queue_size[p->q_level]++;
}

void decrease_priority_level(struct proc *p){
  acquire(&mlfq.lock);
	// 현재 큐에서 프로세스 제거
	delete_from_queue(p);

	// q_level 낮추기 (최하위 큐면 유지)
	if(p->q_level < NQUEUE-1){
			p->q_level++;
	}

	// 새로운 큐에 프로세스 추가
	add_to_queue(p);

	// 프로세스 변수 초기화
	p->cpu_burst = 0;
	p->cpu_wait = 0;
	p->io_wait_time = 0;
	p->time_quantum = time_quantum[p->q_level];

  release(&mlfq.lock);
}

struct proc* select_proc(){
	struct proc *selected_p = 0;
  int max_io_wait_time = -1; //가장 I/O 시간이 긴 프로세스를 선택하기 위한 변수

  acquire(&mlfq.lock); // MLFQ lock 획득
  
	// 높은 우선순위 큐부터 검사
	for(int level = 0; level < NQUEUE ; level++){
		if(mlfq.queue_size[level] <= 0) continue;
    // 현재 큐의 프로세스 순회
		for(int i = 0 ; i < mlfq.queue_size[level];i++){
      struct proc *p = mlfq.queues[level][i];
      // RUNNABLE 상태인 프로세스 중 'io_wait_time'이 가장 높은 프로세스 선택
      if(p->state == RUNNABLE){

        if(p->io_wait_time >= max_io_wait_time){ //io_wait_time이 더 길거나 같으면 갱신 (같을때는 나중에 들어온 즉, i 가 큰 프로세스 선택)
            selected_p = p;
            max_io_wait_time = p->io_wait_time;
        }
      }
    }
    // 우선순위가 높은 큐에서 'RUNNABLE' 상태의 프로세스를 찾으면 즉시 반환
    if(selected_p != 0){
      release(&mlfq.lock);
      return selected_p;
		}
	}

  release(&mlfq.lock);
  // 실행할 프로세스가 없는 경우 0
	return 0;
}

void
pinit(void)
{
  initlock(&ptable.lock, "ptable");
}

// Must be called with interrupts disabled
int
cpuid() {
  return mycpu()-cpus;
}

// Must be called with interrupts disabled to avoid the caller being
// rescheduled between reading lapicid and running through the loop.
struct cpu*
mycpu(void)
{
  int apicid, i;
  
  if(readeflags()&FL_IF)
    panic("mycpu called with interrupts enabled\n");
  
  apicid = lapicid();
  // APIC IDs are not guaranteed to be contiguous. Maybe we should have
  // a reverse map, or reserve a register to store &cpus[i].
  for (i = 0; i < ncpu; ++i) {
    if (cpus[i].apicid == apicid)
      return &cpus[i];
  }
  panic("unknown apicid\n");
}

// Disable interrupts so that we are not rescheduled
// while reading proc from the cpu structure
struct proc*
myproc(void) {
  struct cpu *c;
  struct proc *p;
  pushcli();
  c = mycpu();
  p = c->proc;
  popcli();
  return p;
}

//PAGEBREAK: 32
// Look in the process table for an UNUSED proc.
// If found, change state to EMBRYO and initialize
// state required to run in the kernel.
// Otherwise return 0.
static struct proc*
allocproc(void)
{
  struct proc *p;
  char *sp;

  acquire(&ptable.lock);
  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++)
    if(p->state == UNUSED)
      goto found;

  release(&ptable.lock);
  return 0;

found:
  p->state = EMBRYO;
  p->pid = nextpid++;

	// idle, init, 쉘 프로세스는 항상 레벨 3
	if(p->pid <= 2){
		p->q_level = 3;
	} else { // 그 외 일반 프로세스
#ifdef DEBUG
		if(p->pid > 3)
			cprintf("PID: %d created\n", p->pid);
#endif
		p->q_level = 0;
	}

	p->cpu_wait = 0; 
	p->io_wait_time = 0;
	p->cpu_burst = 0;  
	p->end_time = -1;  	
	
	p->time_quantum = time_quantum[p->q_level];
	p->cpu_used = 0;
  acquire(&mlfq.lock); // MLFQ lock 획득
	add_to_queue(p);
  release(&mlfq.lock); // MLFQ lock 해제
  release(&ptable.lock);

  // Allocate kernel stack.
  if((p->kstack = kalloc()) == 0){
    p->state = UNUSED;
    return 0;
  }
	sp = p->kstack + KSTACKSIZE;

  // Leave room for trap frame.
  sp -= sizeof *p->tf;
  p->tf = (struct trapframe*)sp;

  // Set up new context to start executing at forkret,
  // which returns to trapret.
  sp -= 4;
  *(uint*)sp = (uint)trapret;

  sp -= sizeof *p->context;
  p->context = (struct context*)sp;
  memset(p->context, 0, sizeof *p->context);
  p->context->eip = (uint)forkret;

  return p;
}

//PAGEBREAK: 32
// Set up first user process.
void
userinit(void)
{
  struct proc *p;
  extern char _binary_initcode_start[], _binary_initcode_size[];

  p = allocproc();
  
  initproc = p;
  if((p->pgdir = setupkvm()) == 0)
    panic("userinit: out of memory?");
  inituvm(p->pgdir, _binary_initcode_start, (int)_binary_initcode_size);
  p->sz = PGSIZE;
  memset(p->tf, 0, sizeof(*p->tf));
  p->tf->cs = (SEG_UCODE << 3) | DPL_USER;
  p->tf->ds = (SEG_UDATA << 3) | DPL_USER;
  p->tf->es = p->tf->ds;
  p->tf->ss = p->tf->ds;
  p->tf->eflags = FL_IF;
  p->tf->esp = PGSIZE;
  p->tf->eip = 0;  // beginning of initcode.S

  safestrcpy(p->name, "initcode", sizeof(p->name));
  p->cwd = namei("/");

  // this assignment to p->state lets other cores
  // run this process. the acquire forces the above
  // writes to be visible, and the lock is also needed
  // because the assignment might not be atomic.
  acquire(&ptable.lock);

  p->state = RUNNABLE;

  release(&ptable.lock);
}

// Grow current process's memory by n bytes.
// Return 0 on success, -1 on failure.
int
growproc(int n)
{
  uint sz;
  struct proc *curproc = myproc();

  sz = curproc->sz;
  if(n > 0){
    if((sz = allocuvm(curproc->pgdir, sz, sz + n)) == 0)
      return -1;
  } else if(n < 0){
    if((sz = deallocuvm(curproc->pgdir, sz, sz + n)) == 0)
      return -1;
  }
  curproc->sz = sz;
  switchuvm(curproc);
  return 0;
}

// Create a new process copying p as the parent.
// Sets up stack to return as if from system call.
// Caller must set state of returned proc to RUNNABLE.
int
fork(void)
{
  int i, pid;
  struct proc *np;
  struct proc *curproc = myproc();

  // Allocate process.
  if((np = allocproc()) == 0){
    return -1;
  }

  // Copy process state from proc.
  if((np->pgdir = copyuvm(curproc->pgdir, curproc->sz)) == 0){
    kfree(np->kstack);
    np->kstack = 0;
    np->state = UNUSED;
    return -1;
  }
  np->sz = curproc->sz;
  np->parent = curproc;
  *np->tf = *curproc->tf;

  // Clear %eax so that fork returns 0 in the child.
  np->tf->eax = 0;

  for(i = 0; i < NOFILE; i++)
    if(curproc->ofile[i])
      np->ofile[i] = filedup(curproc->ofile[i]);
  np->cwd = idup(curproc->cwd);

  safestrcpy(np->name, curproc->name, sizeof(curproc->name));

  pid = np->pid;

	// 프로세스 우선순위 큐 초기화
  acquire(&ptable.lock);
	
	// 프로세스를 RUNNABLE 상태로 설정하고 큐에 추가
  np->state = RUNNABLE;

  release(&ptable.lock);
  return pid;
}

// Exit the current process.  Does not return.
// An exited process remains in the zombie state
// until its parent calls wait() to find out it exited.
void
exit(void)
{
  struct proc *curproc = myproc();
  struct proc *p;
  int fd;

  if(curproc == initproc)
    panic("init exiting");

  // Close all open files.
  for(fd = 0; fd < NOFILE; fd++){
    if(curproc->ofile[fd]){
      fileclose(curproc->ofile[fd]);
      curproc->ofile[fd] = 0;
    }
  }

  begin_op();
  iput(curproc->cwd);
  end_op();
  curproc->cwd = 0;

  acquire(&ptable.lock);

  // Parent might be sleeping in wait().
  wakeup1(curproc->parent);

  // Pass abandoned children to init.
  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
    if(p->parent == curproc){
      p->parent = initproc;
      if(p->state == ZOMBIE)
        wakeup1(initproc);
    }
  }
	
	// queue 에서 프로세스 제거
  acquire(&mlfq.lock); // MLFQ lock 획득
	delete_from_queue(curproc);
  release(&mlfq.lock);
	//end_time 기록 (프로세스가 종료될 때)
	
	curproc->q_level = -1; //유효하지 않은 값
	curproc->cpu_burst = 0;
	curproc->cpu_wait = 0;
	curproc->io_wait_time = 0;
	curproc->cpu_used = 0;
	curproc->time_quantum = 0;
	curproc->end_time = ticks;  //현재 ticks 값으로 종료 시간 기록
	
  // Jump into the scheduler, never to return.
  curproc->state = ZOMBIE;
  sched();
  panic("zombie exit");
}

// Wait for a child process to exit and return its pid.
// Return -1 if this process has no children.
int
wait(void)
{
  struct proc *p;
  int havekids, pid;
  struct proc *curproc = myproc();
  
  acquire(&ptable.lock);
  for(;;){
    // Scan through table looking for exited children.
    havekids = 0;
    for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
      if(p->parent != curproc)
        continue;
      havekids = 1;
      if(p->state == ZOMBIE){
        // Found one.
        pid = p->pid;
        kfree(p->kstack);
        p->kstack = 0;
        freevm(p->pgdir);
        p->pid = 0;
        p->parent = 0;
        p->name[0] = 0;
        p->killed = 0;
        p->state = UNUSED;
        release(&ptable.lock);
        return pid;
      }
    }

    // No point waiting if we don't have any children.
    if(!havekids || curproc->killed){
      release(&ptable.lock);
      return -1;
    }

    // Wait for children to exit.  (See wakeup1 call in proc_exit.)
    sleep(curproc, &ptable.lock);  //DOC: wait-sleep
  }
}

//PAGEBREAK: 42
// Per-CPU process scheduler.
// Each CPU calls scheduler() after setting itself up.
// Scheduler never returns.  It loops, doing:
//  - choose a process to run
//  - swtch to start running that process
//  - eventually that process transfers control
//      via swtch back to the scheduler.
void
scheduler(void)
{
  struct proc *p;
  struct cpu *c = mycpu();
  c->proc = 0;
 	p = 0;
 
  for(;;){
    // Enable interrupts on this processor.
    sti();

		// ptable 락 획득
		acquire(&ptable.lock);
			
		p = select_proc();
    if(p == 0){ 
      release(&ptable.lock);
      continue;
    }
		
    // 프로세스 실행
		c->proc = p;
		switchuvm(p);
		p->state = RUNNING;
		// cpu_wait 초기화
		p->cpu_wait = 0;

		swtch(&(c->scheduler), p->context);
		switchkvm();

		c->proc = 0;

		release(&ptable.lock);
	}
}


// Enter scheduler.  Must hold only ptable.lock
// and have changed proc->state. Saves and restores
// intena because intena is a property of this
// kernel thread, not this CPU. It should
// be proc->intena and proc->ncli, but that would
// break in the few places where a lock is held but
// there's no process.
void
sched(void)
{
	//cprintf("sched called!\n");
  int intena;
  struct proc *p = myproc();

  if(!holding(&ptable.lock))
    panic("sched ptable.lock");
  if(mycpu()->ncli != 1)
    panic("sched locks");
  if(p->state == RUNNING)
    panic("sched running");
  if(readeflags()&FL_IF)
    panic("sched interruptible");
  intena = mycpu()->intena;
  swtch(&p->context, mycpu()->scheduler);
  mycpu()->intena = intena;
}

// Give up the CPU for one scheduling round.
void
yield(void)
{
  acquire(&ptable.lock);  //DOC: yieldlock
	struct proc *p = myproc();
  p->state = RUNNABLE;

	// 프로세스 cpu_burst, cpu_wait,io_wait_time 초기화
	p->cpu_burst = 0;
	p->cpu_wait = 0;

  // 프로세스 한 단계 낮추기
  decrease_priority_level(p);

  sched();
  release(&ptable.lock);
}

// A fork child's very first scheduling by scheduler()
// will swtch here.  "Return" to user space.
void
forkret(void)
{
  static int first = 1;
  // Still holding ptable.lock from scheduler.
  release(&ptable.lock);

  if (first) {
    // Some initialization functions must be run in the context
    // of a regular process (e.g., they call sleep), and thus cannot
    // be run from main().
    first = 0;
    iinit(ROOTDEV);
    initlog(ROOTDEV);
  }

  // Return to "caller", actually trapret (see allocproc).
}

// Atomically release lock and sleep on chan.
// Reacquires lock when awakened.
void
sleep(void *chan, struct spinlock *lk)
{
  struct proc *p = myproc();
  
  if(p == 0)
    panic("sleep");

  if(lk == 0)
    panic("sleep without lk");

  // Must acquire ptable.lock in order to
  // change p->state and then call sched.
  // Once we hold ptable.lock, we can be
  // guaranteed that we won't miss any wakeup
  // (wakeup runs with ptable.lock locked),
  // so it's okay to release lk.
  if(lk != &ptable.lock){  //DOC: sleeplock0
    acquire(&ptable.lock);  //DOC: sleeplock1
    release(lk);
  }
  // Go to sleep.
  p->chan = chan;
  p->state = SLEEPING;

  sched();

  // Tidy up.
  p->chan = 0;

  // Reacquire original lock.
  if(lk != &ptable.lock){  //DOC: sleeplock2
    release(&ptable.lock);
    acquire(lk);
  }
}

//PAGEBREAK!
// Wake up all processes sleeping on chan.
// The ptable lock must be held.
static void 
wakeup1(void *chan)
{
  struct proc *p;

  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
    if(p->state == SLEEPING && p->chan == chan){
      p->state = RUNNABLE;
		}
	}
}

// Wake up all processes sleeping on chan.
void
wakeup(void *chan)
{

  acquire(&ptable.lock);
	wakeup1(chan);
  release(&ptable.lock);
}

// Kill the process with the given pid.
// Process won't exit until it returns
// to user space (see trap in trap.c).
int
kill(int pid)
{
  struct proc *p;

  acquire(&ptable.lock);
  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
    if(p->pid == pid){
      p->killed = 1;
      // Wake process from sleep if necessary.
      if(p->state == SLEEPING)
        p->state = RUNNABLE;
      release(&ptable.lock);
      return 0;
    }
  }
  release(&ptable.lock);
  return -1;
}

//PAGEBREAK: 36
// Print a process listing to console.  For debugging.
// Runs when user types ^P on console.
// No lock to avoid wedging a stuck machine further.
void
procdump(void)
{
  static char *states[] = {
  [UNUSED]    "unused",
  [EMBRYO]    "embryo",
  [SLEEPING]  "sleep ",
  [RUNNABLE]  "runble",
  [RUNNING]   "run   ",
  [ZOMBIE]    "zombie"
  };
  int i;
  struct proc *p;
  char *state;
  uint pc[10];

  for(p = ptable.proc; p < &ptable.proc[NPROC]; p++){
    if(p->state == UNUSED)
      continue;
    if(p->state >= 0 && p->state < NELEM(states) && states[p->state])
      state = states[p->state];
    else
      state = "???";
   		cprintf("%d %s %s", p->pid, state, p->name);
    if(p->state == SLEEPING){
      getcallerpcs((uint*)p->context->ebp+2, pc);
      for(i=0; i<10 && pc[i] != 0; i++)
        cprintf(" %p", pc[i]);
    }
    cprintf("\n");
  }
}

//queue 초기화 함수
void init_mlfq(void){
	// MLFQ 락 초기화
	initlock(&mlfq.lock, "mlfq_lock");  
	
	// 각 큐 초기화
	for(int i = 0 ; i < NQUEUE; i++){
		mlfq.queue_size[i] = 0;  // 초기 크기는 0
		for(int j = 0;j < NPROC; j++){
			mlfq.queues[i][j] = 0;  // 각 큐의 포인터 초기화	
		}
	}
}