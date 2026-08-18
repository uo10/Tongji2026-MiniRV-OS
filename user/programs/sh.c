#include "../include/file.h"
#include "../include/limits.h"
#include "../include/runtime.h"
#include "shell_parse.h"

static int shell_is_builtin(const char *name)
{
    return
        minirv_strcmp(name, "cd") == 0 ||
        minirv_strcmp(name, "exit") == 0 ||
        minirv_strcmp(name, "help") == 0;
}

static void shell_report(const char *operation, int error)
{
    (void)minirv_puts(2, "sh: ");
    (void)minirv_puts(2, operation);
    (void)minirv_puts(2, ": ");
    (void)minirv_put_line(2, minirv_error_string(error));
}

static int shell_parse_exit_status(const char *text, int *result)
{
    int value;
    int index;

    if (text == 0 || text[0] == '\0')
    {
        return -1;
    }
    value = 0;
    for (index = 0; text[index] != '\0'; index++)
    {
        if (text[index] < '0' || text[index] > '9' || value > 25)
        {
            return -1;
        }
        value = value * 10 + (text[index] - '0');
        if (value > 255)
        {
            return -1;
        }
    }
    *result = value;
    return 0;
}

static int shell_run_builtin(struct shell_pipeline *pipeline)
{
    struct shell_command *command;
    int status;

    command = &pipeline->commands[0];
    if (pipeline->command_count != 1 ||
        !shell_is_builtin(command->arguments[0]))
    {
        return 0;
    }
    if (command->input_path != 0 || command->output_path != 0)
    {
        (void)minirv_put_line(2, "sh: builtins do not support redirection");
        return 1;
    }
    if (minirv_strcmp(command->arguments[0], "cd") == 0)
    {
        if (command->argument_count != 2)
        {
            (void)minirv_put_line(2, "usage: cd path");
            return 1;
        }
        status = minirv_chdir(command->arguments[1]);
        if (status < 0)
        {
            shell_report("cd", status);
        }
        return 1;
    }
    if (minirv_strcmp(command->arguments[0], "help") == 0)
    {
        (void)minirv_put_line(
            1, "builtins: cd exit help");
        (void)minirv_put_line(
            1, "programs: echo cat mkdir rm ls");
        (void)minirv_put_line(
            1, "syntax: command [args] [< input] [> output] [| command]");
        return 1;
    }
    status = 0;
    if (
        command->argument_count > 2 ||
        (command->argument_count == 2 &&
         shell_parse_exit_status(command->arguments[1], &status) < 0))
    {
        (void)minirv_put_line(2, "usage: exit [0-255]");
        return 1;
    }
    minirv_exit(status);
}

static void shell_close_pipes(int pipes[][2], int count)
{
    int index;

    for (index = 0; index < count; index++)
    {
        if (pipes[index][0] >= 0)
        {
            (void)minirv_close(pipes[index][0]);
            pipes[index][0] = -1;
        }
        if (pipes[index][1] >= 0)
        {
            (void)minirv_close(pipes[index][1]);
            pipes[index][1] = -1;
        }
    }
}

static int shell_redirect(int source, int destination)
{
    int duplicated;

    if (source == destination)
    {
        return 0;
    }
    (void)minirv_close(destination);
    duplicated = minirv_dup(source);
    if (duplicated != destination)
    {
        if (duplicated >= 0)
        {
            (void)minirv_close(duplicated);
        }
        return duplicated < 0 ? duplicated : -11;
    }
    return 0;
}

static int shell_configure_child(
    const struct shell_pipeline *pipeline,
    int command_index,
    int pipes[][2])
{
    const struct shell_command *command;
    int descriptor;
    int status;

    command = &pipeline->commands[command_index];
    if (command_index != 0)
    {
        status = shell_redirect(pipes[command_index - 1][0], 0);
        if (status < 0)
        {
            return status;
        }
    }
    if (command_index + 1 != pipeline->command_count)
    {
        status = shell_redirect(pipes[command_index][1], 1);
        if (status < 0)
        {
            return status;
        }
    }
    if (command->input_path != 0)
    {
        descriptor = minirv_open(command->input_path, MINIRV_OPEN_READ);
        if (descriptor < 0)
        {
            return descriptor;
        }
        status = shell_redirect(descriptor, 0);
        (void)minirv_close(descriptor);
        if (status < 0)
        {
            return status;
        }
    }
    if (command->output_path != 0)
    {
        descriptor = minirv_create(command->output_path);
        if (descriptor < 0)
        {
            return descriptor;
        }
        status = shell_redirect(descriptor, 1);
        (void)minirv_close(descriptor);
        if (status < 0)
        {
            return status;
        }
    }
    return 0;
}

static void shell_execute_child(
    const struct shell_pipeline *pipeline,
    int command_index,
    int pipes[][2])
{
    const struct shell_command *command;
    char path[MINIRV_USER_MAX_COMMAND_LENGTH];
    minirv_size_t length;
    int status;

    status = shell_configure_child(pipeline, command_index, pipes);
    shell_close_pipes(pipes, pipeline->command_count - 1);
    if (status < 0)
    {
        shell_report("redirection", status);
        minirv_exit(126);
    }
    command = &pipeline->commands[command_index];
    if (shell_is_builtin(command->arguments[0]))
    {
        (void)minirv_put_line(2, "sh: builtin cannot be used in a pipeline");
        minirv_exit(2);
    }
    if (command->arguments[0][0] == '/')
    {
        status = minirv_exec(
            command->arguments[0],
            (const char *const *)command->arguments);
    }
    else
    {
        length = minirv_strlen(command->arguments[0]);
        if (length + 2UL > sizeof(path))
        {
            (void)minirv_put_line(2, "sh: program name is too long");
            minirv_exit(127);
        }
        path[0] = '/';
        (void)minirv_memcpy(path + 1, command->arguments[0], length + 1UL);
        status = minirv_exec(
            path, (const char *const *)command->arguments);
    }
    shell_report(command->arguments[0], status);
    minirv_exit(127);
}

static void shell_execute_pipeline(struct shell_pipeline *pipeline)
{
    int pipes[MINIRV_USER_MAX_PIPELINE_COMMANDS - 1][2];
    int children;
    int index;
    int process;
    int status;

    for (index = 0; index < MINIRV_USER_MAX_PIPELINE_COMMANDS - 1; index++)
    {
        pipes[index][0] = -1;
        pipes[index][1] = -1;
    }
    for (index = 0; index < pipeline->command_count - 1; index++)
    {
        status = minirv_pipe(pipes[index]);
        if (status < 0)
        {
            shell_report("pipe", status);
            shell_close_pipes(pipes, pipeline->command_count - 1);
            return;
        }
    }
    children = 0;
    for (index = 0; index < pipeline->command_count; index++)
    {
        process = minirv_fork();
        if (process < 0)
        {
            shell_report("fork", process);
            break;
        }
        if (process == 0)
        {
            shell_execute_child(pipeline, index, pipes);
        }
        children++;
    }
    shell_close_pipes(pipes, pipeline->command_count - 1);
    while (children > 0)
    {
        if (minirv_wait(&status) > 0)
        {
            children--;
        }
    }
}

static void shell_discard_line(void)
{
    char buffer[32];
    minirv_ssize_t length;
    int index;

    for (;;)
    {
        length = minirv_read(0, buffer, sizeof(buffer));
        if (length <= 0)
        {
            return;
        }
        for (index = 0; index < length; index++)
        {
            if (buffer[index] == '\r' || buffer[index] == '\n')
            {
                return;
            }
        }
    }
}

static int shell_read_line(char buffer[MINIRV_USER_MAX_COMMAND_LENGTH])
{
    minirv_ssize_t length;
    int index;

    length = minirv_read(0, buffer, MINIRV_USER_MAX_COMMAND_LENGTH - 1UL);
    if (length <= 0)
    {
        return (int)length;
    }
    buffer[length] = '\0';
    for (index = 0; index < length; index++)
    {
        if (buffer[index] == '\r' || buffer[index] == '\n')
        {
            buffer[index] = '\0';
            return 1;
        }
    }
    if (length == MINIRV_USER_MAX_COMMAND_LENGTH - 1)
    {
        shell_discard_line();
        (void)minirv_put_line(2, "sh: command is too long");
        return -1;
    }
    return 1;
}

int main(void)
{
    char line[MINIRV_USER_MAX_COMMAND_LENGTH];
    struct shell_pipeline pipeline;
    int status;

    (void)minirv_puts(
        1, "\036@@EVENT {\"type\":\"boot\",\"stage\":\"shell\"}\037");
    (void)minirv_put_line(1, "MiniRV-OS shell");
    for (;;)
    {
        (void)minirv_puts(1, "$ ");
        status = shell_read_line(line);
        if (status == 0)
        {
            return 0;
        }
        if (status < 0)
        {
            continue;
        }
        status = shell_parse_line(line, &pipeline);
        if (status < 0)
        {
            (void)minirv_puts(2, "sh: ");
            (void)minirv_put_line(2, shell_parse_error(status));
            continue;
        }
        if (pipeline.command_count == 0)
        {
            continue;
        }
        if (shell_run_builtin(&pipeline) == 0)
        {
            shell_execute_pipeline(&pipeline);
        }
    }
}
