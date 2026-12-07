#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define BUFFER_SIZE 128

#define WELCOME_MSG "Welcome to the ENSEA Shell.\nTo exit, type 'exit'.\n"
#define PROMPT "enseash % "
#define FORK_ERROR_MSG "Error: fork failed.\n"
#define EXIT_CMD "exit"
#define BYE_MSG "Bye bye...\n"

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

            // the child ended with failure
            if (WIFEXITED(status) && WEXITSTATUS(status) != 0) {
                snprintf(message, BUFFER_SIZE, "code exit: %d\n", WEXITSTATUS(status));
                write(STDOUT_FILENO, message, strnlen(message, BUFFER_SIZE));
            // child terminated because of a signal
            } else if (WIFSIGNALED(status)) {
                snprintf(message, BUFFER_SIZE, "signal exit: %d\n", WTERMSIG(status));
                write(STDOUT_FILENO, message, strnlen(message, BUFFER_SIZE));
            }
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
        execute_command(command);
    }

    return 0;
}