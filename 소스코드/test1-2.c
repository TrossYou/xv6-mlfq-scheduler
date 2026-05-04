#include "types.h"
#include "stat.h"
#include "user.h"
#include "scheduler_test.h"

int main(void) {
    start_scheduler_test("test1-2", 1, 0, 0, 0, 500, 1); // 프로세스 1개, q_level = 0
    exit();
}