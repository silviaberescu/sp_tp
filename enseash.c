#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define BUFFER_SIZE 128
#define MAX_ARGS 32
#define MAX_JOBS 32
#define CMD_NOT_FOUND_CODE 127
#define MS_PER_SEC 1000L
#define NS_PER_MS 1000000L

#define WELCOME_MSG "Welcome to the ENSEA Shell.\nTo exit, type 'exit'.\n"
#define INITIAL_PROMPT "enseash % "
#define EXIT_PROMPT_FMT "enseash [exit:%d|%ldms] %% "
#define EXIT_PROMPT_SEC_FMT "enseash [exit:%d|%lds] %% "
#define SIGN_PROMPT_FMT "enseash [sign:%d|%ldms] %% "
#define BG_PROMPT_FMT "enseash [%d&] %% "
#define BG_START_FMT "[%d] %d\n"
#define BG_END_FMT "[%d]+  Ended: %s\n"
#define FORK_ERROR_MSG "Error: fork failed.\n"
#define CMD_NOT_FOUND_MSG "Command does not exist.\n"
#define EXIT_CMD "exit"
#define BYE_MSG "Bye bye...\n"
#define DELIMITERS " \t"
#define REDIR_ERROR_MSG "Redirection error\n"

// a) Data structure for background processes
typedef struct {
  int job_id;
  pid_t pid;
  char command[BUFFER_SIZE];
  struct timespec start_time;
  int active;
} bg_job_t;

bg_job_t bg_jobs[MAX_JOBS];
int next_job_id = 1;

// calculates elapsed time in milliseconds between start and end
long compute_elapsed_ms(struct timespec start, struct timespec end) {
  long seconds = end.tv_sec - start.tv_sec;
  long nanoseconds = end.tv_nsec - start.tv_nsec;
  return (seconds * MS_PER_SEC) + (nanoseconds / NS_PER_MS);
}

int count_active_jobs(void) {
  int count = 0;
  for (int i = 0; i < MAX_JOBS; i++) {
    if (bg_jobs[i].active) {
      count++;
    }
  }
  return count;
}

void add_bg_job(pid_t pid, const char* full_cmd, struct timespec start_time) {
  for (int i = 0; i < MAX_JOBS; i++) {
    if (!bg_jobs[i].active) {
      bg_jobs[i].job_id = next_job_id++;
      bg_jobs[i].pid = pid;
      strncpy(bg_jobs[i].command, full_cmd, BUFFER_SIZE - 1);
      bg_jobs[i].command[BUFFER_SIZE - 1] = '\0';
      bg_jobs[i].start_time = start_time;
      bg_jobs[i].active = 1;

      char msg[BUFFER_SIZE];
      int len =
          snprintf(msg, sizeof(msg), BG_START_FMT, bg_jobs[i].job_id, pid);
      write(STDOUT_FILENO, msg, len);
      return;
    }
  }
}

void format_status_prompt(char* prompt, int status, long elapsed_ms) {
  if (WIFEXITED(status)) {
    int exit_code = WEXITSTATUS(status);
    if (exit_code == CMD_NOT_FOUND_CODE) {
      strncpy(prompt, INITIAL_PROMPT, BUFFER_SIZE);
    } else if (elapsed_ms >= MS_PER_SEC && elapsed_ms % MS_PER_SEC == 0) {
      snprintf(prompt, BUFFER_SIZE, EXIT_PROMPT_SEC_FMT, exit_code,
               elapsed_ms / MS_PER_SEC);
    } else {
      snprintf(prompt, BUFFER_SIZE, EXIT_PROMPT_FMT, exit_code, elapsed_ms);
    }
  } else if (WIFSIGNALED(status)) {
    snprintf(prompt, BUFFER_SIZE, SIGN_PROMPT_FMT, WTERMSIG(status),
             elapsed_ms);
  }
}

// b, c, d) Non-blocking wait4 to reap finished background jobs
void check_background_jobs(char* prompt) {
  int status;
  struct rusage usage;
  struct timespec end_time;
  pid_t finished_pid;

  while ((finished_pid = wait4(-1, &status, WNOHANG, &usage)) > 0) {
    clock_gettime(CLOCK_MONOTONIC, &end_time);

    for (int i = 0; i < MAX_JOBS; i++) {
      if (bg_jobs[i].active && bg_jobs[i].pid == finished_pid) {
        char msg[BUFFER_SIZE * 2];
        int len = snprintf(msg, sizeof(msg), BG_END_FMT, bg_jobs[i].job_id,
                           bg_jobs[i].command);
        write(STDOUT_FILENO, msg, len);

        long elapsed_ms = compute_elapsed_ms(bg_jobs[i].start_time, end_time);
        format_status_prompt(prompt, status, elapsed_ms);
        bg_jobs[i].active = 0;
        break;
      }
    }
  }

  int active = count_active_jobs();
  if (active > 0) {
    snprintf(prompt, BUFFER_SIZE, BG_PROMPT_FMT, active);
  } else if (next_job_id > 1 && strstr(prompt, "&]") != NULL) {
    strncpy(prompt, INITIAL_PROMPT, BUFFER_SIZE);
  }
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
  struct rusage usage;
  char full_cmd[BUFFER_SIZE];
  char* args[MAX_ARGS];
  char* redir_type;
  char* name_file;
  int status;
  int is_background = 0;

  strncpy(full_cmd, command, BUFFER_SIZE - 1);
  full_cmd[BUFFER_SIZE - 1] = '\0';

  // check for trailing '&'
  size_t len = strnlen(command, BUFFER_SIZE);
  if (len > 0 && command[len - 1] == '&') {
    is_background = 1;
    command[len - 1] = '\0';
  }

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
      if (is_background) {
        add_bg_job(pid, full_cmd, start_time);
        snprintf(prompt, BUFFER_SIZE, BG_PROMPT_FMT, count_active_jobs());
      } else {
        wait4(pid, &status, 0, &usage);
        clock_gettime(CLOCK_MONOTONIC, &end_time);
        long elapsed_ms = compute_elapsed_ms(start_time, end_time);
        format_status_prompt(prompt, status, elapsed_ms);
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
    check_background_jobs(prompt);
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