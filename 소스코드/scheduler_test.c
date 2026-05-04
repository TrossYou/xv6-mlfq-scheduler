#include "types.h"
#include "stat.h"
#include "user.h"

void start_scheduler_test(const char *test_name, int q_level, int cpu_burst, int cpu_wait_time, int io_wait_time, int end_time, int num_procs) {
    int pids[num_procs]; //생성된 프로세스의 PID를 저장할 배열

    for (int i = 0; i < num_procs; i++) {
        int pid = fork();
        if (pid == 0) {
            int result = set_proc_info(q_level, cpu_burst, cpu_wait_time, io_wait_time, end_time);
            if (result == -1) {
                printf(1, "Failed to call set_proc_info\n");
                exit();
            }
            while (1); // 자식 프로세스 실행 유지
        }else{
            pids[i] = pid; // 부모 프로세스에는 생성된 자식 PID를 배열에 저장
        }
    }

    for (int i = num_procs-1; i >=0; i--) {
        wait(); // 모든 자식 프로세스 종료 대기
    }

    printf(1, "end of scheduler_test\n");
}