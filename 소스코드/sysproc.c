#include "types.h"
#include "x86.h"
#include "defs.h"
#include "date.h"
#include "param.h"
#include "memlayout.h"
#include "mmu.h"
#include "proc.h"
#include "fs.h" //file.h에 필요 - NDIRECT와 관련된 파일 시스템 정의
#include "spinlock.h" //sleeplock.h에 필요
#include "sleeplock.h" //file.h에 필요- sleeplock 관련
#include "file.h"
#include "fcntl.h" //whence 상수 정수

int
sys_fork(void)
{
  return fork();
}

int
sys_exit(void)
{
  exit();
  return 0;  // not reached
}

int
sys_wait(void)
{
  return wait();
}

int
sys_kill(void)
{
  int pid;

  if(argint(0, &pid) < 0)
    return -1;
  return kill(pid);
}

int
sys_getpid(void)
{
  return myproc()->pid;
}

int
sys_sbrk(void)
{
  int addr;
  int n;

  if(argint(0, &n) < 0)
    return -1;
  addr = myproc()->sz;
  if(growproc(n) < 0)
    return -1;
  return addr;
}

int
sys_sleep(void)
{
  int n;
  uint ticks0;

  if(argint(0, &n) < 0)
    return -1;
  acquire(&tickslock);
  ticks0 = ticks;
  while(ticks - ticks0 < n){
    if(myproc()->killed){
      release(&tickslock);
      return -1;
    }
    sleep(&ticks, &tickslock);
  }
  release(&tickslock);
  return 0;
}

// return how many clock tick interrupts have occurred
// since start.
int
sys_uptime(void)
{
  uint xticks;

  acquire(&tickslock);
  xticks = ticks;
  release(&tickslock);
  return xticks;
}

//os_project#1
off_t
sys_lseek(void){
	int fd;
	int offset; 
	int whence;
	struct file *f;

	//전달받은 인자를 변수에 저장
	if(argint(0, &fd)<0 || argint(1, &offset)<0 || argint(2, &whence)<0){
		return -1; //실패한 경우
	}

	//fd를 이용해 현재 프로세스의 열린 파일 배열에서 파일을 찾음
	if((f = myproc()->ofile[fd]) == 0){
		return -1; //파일이 유효하지 않을 경우
	}

	//whence에 따라 offset 계산
	switch(whence){
		case 0: //SEEK_SET
			f->off = offset;
			break;
		case 1: //SEEK_CUR
			f->off += offset;
			break;
		case 2: //SEEK_CUR
			f->off = f->ip->size + offset;
			break;
		default:
			return -1;
	}

	//offset의크기 확인
	if(f->off<0 || f->off > f->ip->size){
		return -1;
	}
	return (off_t)f->off;
}

int
sys_set_proc_info(void){
  int q_level, cpu_burst, cpu_wait, io_wait_time, end_time;
	
  if(argint(0, &q_level) < 0 || argint(1, &cpu_burst) < 0 ||
		  argint(2, &cpu_wait) < 0 || argint(3, &io_wait_time) < 0 ||
		  argint(4, &end_time) < 0){
		  return -1;
  }

	struct proc *p = myproc();

	// mlfq lock을 획득
	acquire(&mlfq.lock);

	// 기존 큐에서 제거하고 새 q_level에 맞는 큐로 이동
	if(p->q_level != q_level){
		delete_from_queue(p);
		p->q_level = q_level;
		add_to_queue(p);
	}

	// 락 해제
	release(&mlfq.lock);

	// 프로세스의 스케줄링 관련 변수 초기화
	p->cpu_burst = cpu_burst;
	p->cpu_wait = cpu_wait;
	p->io_wait_time = io_wait_time;
	p->end_time = end_time;
	p->time_quantum = time_quantum[p->q_level];
	p->cpu_used = 0;

// 디버그 메시지 출력
#ifdef DEBUG
	cprintf("Set process %d's info complete\n", p->pid);
#endif
	return 0;
}
