#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define BUFFER_SIZE 128
#define CMD_NOT_FOUND_CODE 127

#define WELCOME_MSG "Welcome to the ENSEA Shell.\nTo exit, type 'exit'.\n"
#define INITIAL_PROMPT "enseash % "
#define EXIT_PROMPT_FMT "enseash [exit:%d] %% "
#define SIGN_PROMPT_FMT "enseash [sign:%d] %% "
#define FORK_ERROR_MSG "Error: fork failed.\n"
#define CMD_NOT_FOUND_MSG "Command does not exist.\n"
#define EXIT_CMD "exit"
#define BYE_MSG "Bye bye...\n"

// runs the command in a child process
void execute_command(char* command, char* prompt) {
    pid_t pid = fork();
    int status;

    switch (pid) {
        // fork didn't work
        case -1:
            write(STDERR_FILENO, FORK_ERROR_MSG, sizeof(FORK_ERROR_MSG) - 1);
            break;

        // inside the child
        case 0:
            execlp(command, command, (char*)NULL);
            // the command does not exist or failed to execute
            write(STDERR_FILENO, CMD_NOT_FOUND_MSG, sizeof(CMD_NOT_FOUND_MSG) - 1);
            exit(CMD_NOT_FOUND_CODE);

        default:
            wait(&status);

            // update prompt based on how the child terminated
            if (WIFEXITED(status)) {
                int exit_code = WEXITSTATUS(status);
                if (exit_code == CMD_NOT_FOUND_CODE) {
                    strncpy(prompt, INITIAL_PROMPT, BUFFER_SIZE);
                } else {
                    snprintf(prompt, BUFFER_SIZE, EXIT_PROMPT_FMT, exit_code);
                }
            } else if (WIFSIGNALED(status)) {
                snprintf(prompt, BUFFER_SIZE, SIGN_PROMPT_FMT, WTERMSIG(status));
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
        while (bytes_read > 0 && (command[bytes_read - 1] == '\n' ||
                                  command[bytes_read - 1] == ' ' ||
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