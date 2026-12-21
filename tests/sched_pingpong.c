#include "kernel/types.h"
#include "user/user.h"

#define ROUNDS 20000

int
main(void)
{
  int request[2], response[2];
  if (pipe(request) < 0 || pipe(response) < 0)
    exit(1);

  int pid = fork();
  if (pid < 0)
    exit(1);

  char token = 'x';
  if (pid == 0) {
    close(request[1]);
    close(response[0]);
    for (int round = 0; round < ROUNDS; round++) {
      if (read(request[0], &token, 1) != 1 ||
          write(response[1], &token, 1) != 1)
        exit(1);
    }
    exit(0);
  }

  close(request[0]);
  close(response[1]);
  printf("PINGPONG READY\n");
  char command[8];
  if (read(0, command, sizeof(command)) <= 0)
    exit(1);

  uint start = uptime();
  for (int round = 0; round < ROUNDS; round++) {
    if (write(request[1], &token, 1) != 1 ||
        read(response[0], &token, 1) != 1)
      exit(1);
  }
  uint elapsed = (uint)uptime() - start;

  close(request[1]);
  close(response[0]);
  int status = -1;
  if (wait(&status) != pid || status != 0)
    exit(1);
  printf("PINGPONG DONE rounds=%d guest_ticks=%d\n", ROUNDS, (int)elapsed);
  exit(0);
}
