#ifndef SCHEDULER_TEST_H
#define SCHEDULER_TEST_H

void start_scheduler_test(const char *test_name, int q_level, int cpu_burst, int cpu_wait_time, int io_wait_time, int end_time, int num_procs);

#endif