#include <unistd.h>
#include <string.h>

#define BUFFER_SIZE 128

#define WELCOME_MSG "Welcome to the ENSEA Shell.\nTo exit, type 'exit'.\n"
#define PROMPT "enseash %\n"

int main(void) {

    // Display welcome message
    write(STDOUT_FILENO, WELCOME_MSG, strnlen(WELCOME_MSG, BUFFER_SIZE));

    // Display the shell prompt
    write(STDOUT_FILENO, PROMPT, strnlen(PROMPT, BUFFER_SIZE));

    return 0;
}