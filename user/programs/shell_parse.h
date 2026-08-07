#ifndef MINIRV_SHELL_PARSE_H
#define MINIRV_SHELL_PARSE_H

#include "../include/limits.h"

enum shell_parse_status
{
    SHELL_PARSE_OK = 0,
    SHELL_PARSE_TOO_LONG = -1,
    SHELL_PARSE_TOO_MANY_ARGUMENTS = -2,
    SHELL_PARSE_TOO_MANY_COMMANDS = -3,
    SHELL_PARSE_MISSING_COMMAND = -4,
    SHELL_PARSE_MISSING_REDIRECT = -5,
    SHELL_PARSE_DUPLICATE_REDIRECT = -6,
    SHELL_PARSE_BAD_REDIRECT_POSITION = -7,
    SHELL_PARSE_UNSUPPORTED = -8
};

struct shell_command
{
    int argument_count;
    char *arguments[MINIRV_USER_MAX_ARGUMENTS + 1];
    char *input_path;
    char *output_path;
};

struct shell_pipeline
{
    int command_count;
    struct shell_command commands[MINIRV_USER_MAX_PIPELINE_COMMANDS];
    char storage[MINIRV_USER_MAX_COMMAND_LENGTH];
};

int shell_parse_line(const char *line, struct shell_pipeline *pipeline);
const char *shell_parse_error(int status);

#endif
