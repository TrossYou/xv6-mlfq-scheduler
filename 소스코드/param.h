#define NPROC        64  // maximum number of processes
#define KSTACKSIZE 4096  // size of per-process kernel stack
#define NCPU          8  // maximum number of CPUs
#define NOFILE       16  // open files per process
#define NFILE       100  // open files per system
#define NINODE       50  // maximum number of active i-nodes
#define NDEV         10  // maximum major device number
#define ROOTDEV       1  // device number of file system root disk
#define MAXARG       32  // max exec arguments
#define MAXOPBLOCKS  10  // max # of blocks any FS op writes
#define LOGSIZE      (MAXOPBLOCKS*3)  // max data blocks in on-disk log
#define NBUF         (MAXOPBLOCKS*3)  // size of disk block cache
#define FSSIZE       1000  // size of file system in blocks

//proc.c - scheduler 상수 추가
#define NQUEUE     4	//queue의 개수
#define QUANTUM_0 10  //0번 큐의 time quantum
#define QUANTUM_1 20  //1번 큐의 time quantum
#define QUANTUM_2 40  //2번 큐의 time quantum
#define QUANTUM_3 80  //3번 큐의 time quantum
