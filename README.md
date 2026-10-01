<div align="center">

# xv6 커널에 4단계 다단계 피드백 큐 스케줄러를 직접 구현한 과제

### xv6-mlfq-scheduler

2024.02–06 · 개인 · 숭실대 운영체제 과제 · C

</div>

---

xv6의 Round-Robin 스케줄러를 분석하고, 4단계 MLFQ 스케줄러와 Aging을 커널 코드 수준에서 구현했습니다.

## 개요

기존 xv6의 단순 Round-Robin 방식은 모든 프로세스를 동일하게 처리해  
I/O bound 프로세스의 응답 시간이 길어지고 기아(Starvation) 현상이 발생하는 한계가 있었다.

이를 해결하기 위해 프로세스의 CPU 사용 패턴에 따라 동적으로 우선순위를 조정하는  
**4단계 MLFQ 스케줄러**를 커널 코드 수준에서 직접 설계·구현했다.

---

## 기술 스택

`C` `xv6 (UNIX V6 clone)` `QEMU` `Makefile` `GDB`

---

## 핵심 구현 내용

### 1. 4단계 큐 설계

| 레벨 | Time Quantum | 설명 |
|------|-------------|------|
| Level 0 | 10 ticks | 최고 우선순위 |
| Level 1 | 20 ticks | |
| Level 2 | 40 ticks | |
| Level 3 | 80 ticks | 최저 우선순위 |

- CPU를 오래 사용한 프로세스는 하위 큐로 강등
- I/O bound 프로세스는 높은 우선순위 유지

### 2. struct proc 구조체 확장

```c
int q_level;        // 현재 큐 레벨 (0~3)
int cpu_burst;      // 누적 CPU 사용 시간
int cpu_wait;       // 누적 대기 시간
int io_wait_time;   // I/O 대기 시간
int end_time;       // 종료 시간 기록
```

### 3. Aging 메커니즘

- 대기 시간이 **250틱 이상**인 프로세스를 상위 큐로 강제 승격
- 낮은 우선순위에서 무한 대기하는 기아 현상 방지

### 4. 커스텀 시스템 콜

- `set_proc_info` 시스템 콜을 커널에 직접 추가
- 테스트 프로그램에서 스케줄링 결과 검증에 활용

---

## 실행 환경

```bash
# QEMU 환경에서 빌드 및 실행
make qemu
```

---

## 결과

- I/O bound · CPU bound 프로세스 혼재 환경에서 동적 우선순위 스케줄러 **에러 없이 완벽 동작**
- Aging 메커니즘으로 기아 현상 방지 확인
- I/O bound 프로세스 응답 시간 개선 효과를 **그래프·도표로 분석한 보고서 작성** (`#2_20212899_가.docx`)
