#include "shell_parse.h"

#define SHELL_MAX_TOKENS 64

static int shell_is_space(char character)
{
    return character == ' ' || character == '\t' ||
        character == '\r' || character == '\n';
}

static int shell_is_operator(char character)
{
    return character == '<' || character == '>' || character == '|';
}

static int shell_token_is(const char *token, char character)
{
    return token[0] == character && token[1] == '\0';
}

static int shell_tokenize(
    const char *line,
    struct shell_pipeline *pipeline,
    char *tokens[SHELL_MAX_TOKENS],
    int *token_count)
{
    static char input_operator[] = "<";
    static char output_operator[] = ">";
    static char pipe_operator[] = "|";
    unsigned long input;
    unsigned long output;
    int count;

    input = 0UL;
    output = 0UL;
    count = 0;
    while (line[input] != '\0')
    {
        while (shell_is_space(line[input]))
        {
            input++;
        }
        if (line[input] == '\0')
        {
            break;
        }
        if (
            line[input] == '&' || line[input] == ';' ||
            line[input] == '\\' || line[input] == '\'' ||
            line[input] == '"')
        {
            return SHELL_PARSE_UNSUPPORTED;
        }
        if (count >= SHELL_MAX_TOKENS)
        {
            return SHELL_PARSE_TOO_MANY_ARGUMENTS;
        }
        if (shell_is_operator(line[input]))
        {
            tokens[count++] = line[input] == '<'
                ? input_operator
                : (line[input] == '>' ? output_operator : pipe_operator);
            input++;
            continue;
        }
        if (output >= sizeof(pipeline->storage) - 1UL)
        {
            return SHELL_PARSE_TOO_LONG;
        }
        tokens[count++] = &pipeline->storage[output];
        while (
            line[input] != '\0' && !shell_is_space(line[input]) &&
            !shell_is_operator(line[input]))
        {
            if (
                line[input] == '&' || line[input] == ';' ||
                line[input] == '\\' || line[input] == '\'' ||
                line[input] == '"')
            {
                return SHELL_PARSE_UNSUPPORTED;
            }
            if (output >= sizeof(pipeline->storage) - 1UL)
            {
                return SHELL_PARSE_TOO_LONG;
            }
            pipeline->storage[output++] = line[input++];
        }
        pipeline->storage[output++] = '\0';
    }
    *token_count = count;
    return SHELL_PARSE_OK;
}

static void shell_clear_pipeline(struct shell_pipeline *pipeline)
{
    unsigned long index;
    unsigned long length;

    length = sizeof(*pipeline);
    for (index = 0UL; index < length; index++)
    {
        ((unsigned char *)pipeline)[index] = 0U;
    }
}

int shell_parse_line(const char *line, struct shell_pipeline *pipeline)
{
    char *tokens[SHELL_MAX_TOKENS];
    struct shell_command *command;
    int token_count;
    int token;
    int status;

    if (line == 0 || pipeline == 0)
    {
        return SHELL_PARSE_MISSING_COMMAND;
    }
    shell_clear_pipeline(pipeline);
    status = shell_tokenize(line, pipeline, tokens, &token_count);
    if (status < 0)
    {
        return status;
    }
    if (token_count == 0)
    {
        return SHELL_PARSE_OK;
    }
    pipeline->command_count = 1;
    command = &pipeline->commands[0];
    for (token = 0; token < token_count; token++)
    {
        if (shell_token_is(tokens[token], '|'))
        {
            if (command->argument_count == 0)
            {
                return SHELL_PARSE_MISSING_COMMAND;
            }
            if (pipeline->command_count >= MINIRV_USER_MAX_PIPELINE_COMMANDS)
            {
                return SHELL_PARSE_TOO_MANY_COMMANDS;
            }
            command->arguments[command->argument_count] = 0;
            command = &pipeline->commands[pipeline->command_count++];
            continue;
        }
        if (
            shell_token_is(tokens[token], '<') ||
            shell_token_is(tokens[token], '>'))
        {
            int input_redirect = shell_token_is(tokens[token], '<');
            char **path = input_redirect
                ? &command->input_path
                : &command->output_path;

            token++;
            if (
                token >= token_count ||
                shell_token_is(tokens[token], '<') ||
                shell_token_is(tokens[token], '>') ||
                shell_token_is(tokens[token], '|'))
            {
                return SHELL_PARSE_MISSING_REDIRECT;
            }
            if (*path != 0)
            {
                return SHELL_PARSE_DUPLICATE_REDIRECT;
            }
            *path = tokens[token];
            continue;
        }
        if (command->argument_count >= MINIRV_USER_MAX_ARGUMENTS)
        {
            return SHELL_PARSE_TOO_MANY_ARGUMENTS;
        }
        command->arguments[command->argument_count++] = tokens[token];
    }
    if (command->argument_count == 0)
    {
        return SHELL_PARSE_MISSING_COMMAND;
    }
    command->arguments[command->argument_count] = 0;
    for (token = 0; token < pipeline->command_count; token++)
    {
        command = &pipeline->commands[token];
        if (
            (command->input_path != 0 && token != 0) ||
            (command->output_path != 0 &&
             token != pipeline->command_count - 1))
        {
            return SHELL_PARSE_BAD_REDIRECT_POSITION;
        }
    }
    return SHELL_PARSE_OK;
}

const char *shell_parse_error(int status)
{
    switch (status)
    {
        case SHELL_PARSE_TOO_LONG: return "command is too long";
        case SHELL_PARSE_TOO_MANY_ARGUMENTS: return "too many arguments";
        case SHELL_PARSE_TOO_MANY_COMMANDS: return "too many pipeline commands";
        case SHELL_PARSE_MISSING_COMMAND: return "missing command";
        case SHELL_PARSE_MISSING_REDIRECT: return "missing redirect path";
        case SHELL_PARSE_DUPLICATE_REDIRECT: return "duplicate redirect";
        case SHELL_PARSE_BAD_REDIRECT_POSITION: return "invalid pipeline redirect";
        case SHELL_PARSE_UNSUPPORTED: return "unsupported shell syntax";
        default: return "parse error";
    }
}
