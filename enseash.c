#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define BUFFER_SIZE 128
#define MAX_ARGS 32
#define CMD_NOT_FOUND_CODE 127
#define MS_PER_SEC 1000L
#define NS_PER_MS 1000000L

#define WELCOME_MSG "Welcome to the ENSEA Shell.\nTo exit, type 'exit'.\n"
#define INITIAL_PROMPT "enseash % "
#define EXIT_PROMPT_FMT "enseash [exit:%d|%ldms] %% "
#define SIGN_PROMPT_FMT "enseash [sign:%d|%ldms] %% "
#define FORK_ERROR_MSG "Error: fork failed.\n"
#define CMD_NOT_FOUND_MSG "Command does not exist.\n"
#define EXIT_CMD "exit"
#define BYE_MSG "Bye bye...\n"
#define DELIMITERS " \t"
#define REDIR_ERROR_MSG "Redirection error\n"

// calculates elapsed time in milliseconds between start and end
long compute_elapsed_ms(struct timespec start, struct timespec end) {
  long seconds = end.tv_sec - start.tv_sec;
  long nanoseconds = end.tv_nsec - start.tv_nsec;
  return (seconds * MS_PER_SEC) + (nanoseconds / NS_PER_MS);
}

// depending on the redirection type, the function opens the file
// and uses dup2 to redirect stdin / stdout to the file
void handle_redirection(char* redir_type, char* name_file) {
  int fd_file, flags, ret_dup;

  if (redir_type[0] == '<') {
    flags = O_RDONLY;
    fd_file = open(name_file, flags);
    ret_dup = dup2(fd_file, STDIN_FILENO);

    if (fd_file == -1 || ret_dup == -1) {
      write(STDERR_FILENO, REDIR_ERROR_MSG, sizeof(REDIR_ERROR_MSG) - 1);
      exit(EXIT_FAILURE);
    }
    close(fd_file);
  } else if (redir_type[0] == '>') {
    flags = O_CREAT | O_TRUNC | O_WRONLY;
    mode_t mode = S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH;
    fd_file = open(name_file, flags, mode);
    ret_dup = dup2(fd_file, STDOUT_FILENO);

    if (fd_file == -1 || ret_dup == -1) {
      write(STDERR_FILENO, REDIR_ERROR_MSG, sizeof(REDIR_ERROR_MSG) - 1);
      exit(EXIT_FAILURE);
    }
    close(fd_file);
  }
}

// splits the command string into an array of arguments
int parse_arguments(char* command, char* args[], char** redir_type,
                    char** name_file) {
  int i = 0;
  *redir_type = NULL;
  *name_file = NULL;
  char* token = strtok(command, DELIMITERS);

  while (token != NULL && i < MAX_ARGS - 1) {
    if (strncmp(token, "<", 2) == 0 || strncmp(token, ">", 2) == 0) {
      *redir_type = token;
      *name_file = strtok(NULL, DELIMITERS);
      if (*name_file == NULL) {
        return -1;
      }
    } else {
      args[i++] = token;
    }
    token = strtok(NULL, DELIMITERS);
  }
  args[i] = NULL;
  return 0;
}

// runs the command in a child process and updates the prompt with status and
// time
void execute_command(char* command, char* prompt) {
  struct timespec start_time, end_time;
  char* args[MAX_ARGS];
  char* redir_type;
  char* name_file;
  int status;

  if (parse_arguments(command, args, &redir_type, &name_file) == -1) {
    write(STDERR_FILENO, REDIR_ERROR_MSG, sizeof(REDIR_ERROR_MSG) - 1);
    return;
  }
  if (args[0] == NULL) {
    return;
  }

  clock_gettime(CLOCK_MONOTONIC, &start_time);
  pid_t pid = fork();

  switch (pid) {
    // fork didn't work
    case -1:
      write(STDERR_FILENO, FORK_ERROR_MSG, sizeof(FORK_ERROR_MSG) - 1);
      break;

    // inside the child
    case 0:
      if (redir_type != NULL) {
        handle_redirection(redir_type, name_file);
      }
      execvp(args[0], args);
      // the command does not exist or failed to execute
      write(STDERR_FILENO, CMD_NOT_FOUND_MSG, sizeof(CMD_NOT_FOUND_MSG) - 1);
      exit(CMD_NOT_FOUND_CODE);

    default:
      wait(&status);
      clock_gettime(CLOCK_MONOTONIC, &end_time);
      long elapsed_ms = compute_elapsed_ms(start_time, end_time);

      // update prompt based on how the child terminated
      if (WIFEXITED(status)) {
        int exit_code = WEXITSTATUS(status);
        if (exit_code == CMD_NOT_FOUND_CODE) {
          strncpy(prompt, INITIAL_PROMPT, BUFFER_SIZE);
        } else {
          snprintf(prompt, BUFFER_SIZE, EXIT_PROMPT_FMT, exit_code, elapsed_ms);
        }
      } else if (WIFSIGNALED(status)) {
        snprintf(prompt, BUFFER_SIZE, SIGN_PROMPT_FMT, WTERMSIG(status),
                 elapsed_ms);
      }
      break;
  }
}

int main(void) {
  char command[BUFFER_SIZE];
  char prompt[BUFFER_SIZE] = INITIAL_PROMPT;
  ssize_t bytes_read;

  write(STDOUT_FILENO, WELCOME_MSG, sizeof(WELCOME_MSG) - 1);

  while (1) {
    write(STDOUT_FILENO, prompt, strnlen(prompt, BUFFER_SIZE));
    bytes_read = read(STDIN_FILENO, command, BUFFER_SIZE - 1);

    // Ctrl+D or read error
    if (bytes_read <= 0) {
      write(STDOUT_FILENO, "\n", 1);
      write(STDOUT_FILENO, BYE_MSG, sizeof(BYE_MSG) - 1);
      break;
    }

    // Null-terminate the buffer
    command[bytes_read] = '\0';

    // Remove trailing newline, spaces, and tabs
    while (bytes_read > 0 &&
           (command[bytes_read - 1] == '\n' || command[bytes_read - 1] == ' ' ||
            command[bytes_read - 1] == '\t')) {
      command[bytes_read - 1] = '\0';
      bytes_read--;
    }

    // Ignore empty lines or lines containing only spaces/tabs
    if (bytes_read == 0) {
      continue;
    }

    // check for 'exit' command
    if (strncmp(command, EXIT_CMD, BUFFER_SIZE) == 0) {
      write(STDOUT_FILENO, BYE_MSG, sizeof(BYE_MSG) - 1);
      break;
    }

    execute_command(command, prompt);
  }

  return 0;
}