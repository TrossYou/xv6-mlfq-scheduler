#include "spinlock.h"  // spinlock 구조체 정의 포함

// Per-CPU state
struct cpu {
  uchar apicid;                // Local APIC ID
  struct context *scheduler;   // swtch() here to enter scheduler
  struct taskstate ts;         // Used by x86 to find stack for interrupt
  struct segdesc gdt[NSEGS];   // x86 global descriptor table
  volatile uint started;       // Has the CPU started?
  int ncli;                    // Depth of pushcli nesting.
  int intena;                  // Were interrupts enabled before pushcli?
  struct proc *proc;           // The process running on this cpu or null
};

extern struct cpu cpus[NCPU];
extern int ncpu;

//PAGEBREAK: 17
// Saved registers for kernel context switches.
// Don't need to save all the segment registers (%cs, etc),
// because they are constant across kernel contexts.
// Don't need to save %eax, %ecx, %edx, because the
// x86 convention is that the caller has saved them.
// Contexts are stored at the bottom of the stack they
// describe; the stack pointer is the address of the context.
// The layout of the context matches the layout of the stack in swtch.S
// at the "Switch stacks" comment. Switch doesn't save eip explicitly,
// but it is on the stack and allocproc() manipulates it.
struct context {
  uint edi;
  uint esi;
  uint ebx;
  uint ebp;
  uint eip;
};

enum procstate { UNUSED, EMBRYO, SLEEPING, RUNNABLE, RUNNING, ZOMBIE };

// Per-process state
struct proc {
  uint sz;                     // Size of process memory (bytes)
  pde_t* pgdir;                // Page table
  char *kstack;                // Bottom of kernel stack for this process
  enum procstate state;        // Process state
  int pid;                     // Process ID
  struct proc *parent;         // Parent process
  struct trapframe *tf;        // Trap frame for current syscall
  struct context *context;     // swtch() here to run process
  void *chan;                  // If non-zero, sleeping on chan
  int killed;                  // If non-zero, have been killed
  struct file *ofile[NOFILE];  // Open files
  struct inode *cwd;           // Current directory
  char name[16];               // Process name (debugging)
  
  //scheduler를 위한 멤버변수 추가
	int q_level;      //4개의 큐 중 프로세스가 어떤 큐에 있는지
	int cpu_burst;	  //Time Quantum내에서 cpu 사용 시간 
	int cpu_wait;     //runnable 상태된 후 해당 큐에서 대기한 시간
	int io_wait_time;	//해당 큐에서 sleeping 상태 시간
	int end_time;     //프로그램의 cpu 총 할당량

	// 디버깅을 위한 추가 멤버변수
	int cpu_used;     // 프로그램의 cpu 사용량
	int time_quantum; // 프로세스의 큐 time quantum

};

// Process memory is laid out contiguously, low addresses first:
//   text
//   original data and bss
//   fixed-size stack
//   expandable heap

struct ptable{
	struct spinlock lock;
	struct proc proc[NPROC];
};

extern struct ptable ptable;

// MLFQ의 queue, lock을 관리하는 구조체
struct mlfq{
	struct proc* queues[NQUEUE][NPROC]; // NQUEUE(4)개의 feedback queues 배열을 가리키는 포인터
	int queue_size[NQUEUE];             // 각 queue의 크기
	struct spinlock lock;               // MLFQ 동기화를 위한 락
};

//MLFQ 추가
// 개별 큐를 나타내는 구조체
// typedef struct Queue {
//     struct proc procs[NPROC];
//     int head;
//     int tail;
//     int size;
// } Queue;

// // MLFQ 구조체 - 4개의 레벨 큐와 spinlock을 포함
// typedef struct MLFQ {
//     Queue queues[NQUEUE];
//     struct spinlock lock;  // MLFQ 접근을 위한 락
// } MLFQ;


//mlfq, time_quantum  전역 변수 extern 선언
extern struct mlfq mlfq;
extern int time_quantum[];

extern int log_enabled; // log_enabled 변수를 외부에서 참조 가능하게 선언

// remove_from_queue 함수 프로토타입 선언
// struct proc* remove_from_queue(int level, int pid);

int get_time_quantum(int level);
// void increase_priority_level(struct proc *p);


// mlfql 확인하는 함수 프로토타입 선언
// int is_mlfq_empty();

// scheduler를 위한 함수 프로토 타입
void init_mlfq(void);
// struct proc* dequeue(int level); 
// void enqueue(int level, struct proc* p);
// void adjust_priority_and_queue(struct proc* p, int level);
void add_to_queue(struct proc *p);
void delete_from_queue(struct proc *p);
void increase_priority_level(struct proc *p);
void decrease_priority_level(struct proc *p);