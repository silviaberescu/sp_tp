#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define BUFFER_SIZE 128

#define WELCOME_MSG "Welcome to the ENSEA Shell.\nTo exit, type 'exit'.\n"
#define PROMPT "enseash % "
#define FORK_ERROR_MSG "Error: fork failed.\n"

// runs the command in a child process
void execute_command(char* command) {
  pid_t pid = fork();
  int status;

  switch (pid) {
      // fork didn't work
    case -1:
      write(STDERR_FILENO, FORK_ERROR_MSG, sizeof(FORK_ERROR_MSG) - 1);
      break;

      // inside the child
    case 0:
      // runs the command
      execlp(command, command, (char*)NULL);
      // the command failed
      exit(EXIT_FAILURE);

    default:
      pid = wait(&status);
      char message[BUFFER_SIZE];

      // the child ended normally
      if (WIFEXITED(status)) {
        snprintf(message, BUFFER_SIZE, "code exit: %d\n", WEXITSTATUS(status));
        // child terminated because of a signal
      } else if (WIFSIGNALED(status)) {
        snprintf(message, BUFFER_SIZE, "signal exit: %d\n", WTERMSIG(status));
      }
      write(STDOUT_FILENO, message, strnlen(message, BUFFER_SIZE));
      break;
  }
}

int main(void) {
  char command[BUFFER_SIZE];
  ssize_t bytes_read;

  write(STDOUT_FILENO, WELCOME_MSG, sizeof(WELCOME_MSG) - 1);

  while (1) {
    write(STDOUT_FILENO, PROMPT, sizeof(PROMPT) - 1);

    bytes_read = read(STDIN_FILENO, command, BUFFER_SIZE - 1);
    // nothing to read anymore
    if (bytes_read <= 1) {
      continue;
    }

    // remove the '\n' at the end
    // when the command is read, we also have the \n at the end
    command[bytes_read - 1] = '\0';

    execute_command(command);
  }

  return 0;
}