#include "types.h"
#include "stat.h"
#include "user.h"
#include "scheduler_test.h"

int main(void) {
    start_scheduler_test("test1-3", 2, 0, 0, 0, 300, 3); // 프로세스 1개, q_level = 0
    exit();
}