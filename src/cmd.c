// SPDX-License-Identifier: BSD-3-Clause

#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>

#include <fcntl.h>
#include <unistd.h>

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>

#include "cmd.h"
#include "utils.h"

#define READ		0
#define WRITE		1

/**
 * Internal change-directory command.
 */
static bool shell_cd(word_t *dir)
{
	/* TODO: Execute cd. */
	char *dir_path;

	if (dir == NULL)
		return 1;

	if (dir->next_word)
		return 1;

	dir_path = get_word(dir);

	if (dir_path == NULL)
		return 0;

	if (chdir(dir_path))
		return 0;
	free(dir_path);
	return 1;
}

/**
 * Internal exit/quit command.
 */
static int shell_exit(void)
{
	/* TODO: Execute exit/quit. */
	exit(0);

	return 0; /* TODO: Replace with actual exit code. */
}

/**
 * Parse a simple command (internal, environment variable assignment,
 * external command).
 */
static int parse_simple(simple_command_t *s, int level, command_t *father)
{
	/* TODO: Sanity checks. */

	if (s == NULL || s->verb == NULL)
		return -1;

	/* TODO: If builtin command, execute the command. */
	char *command = get_word(s->verb);

	if (command == NULL)
		return -1;

	if (strcmp(command, "exit") == 0) {
		free(command);
		shell_exit();
		return 0;
	}
	if (strcmp(command, "cd") == 0) {
		free(command);
		if (shell_cd(s->params))
			return 0;
		return -1;
	}
	/* TODO: If variable assignment, execute the assignment and return
	 * the exit status.
	 */
	if (strchr(command, '=')) {
		char *poz_eq = strchr(command, '=');

		if (poz_eq == NULL)
			return -1;
		// lungimea pt. key
		int key_len = poz_eq - command;
		char *key = (char *)malloc(key_len + 1);

		if (key == NULL)
			return -1;

		for (int i = 0; i < key_len; i++)
			key[i] = command[i];
		key[key_len] = '\0';

		// value
		char *val = poz_eq + 1;

		if (*val == '\0') {
			free(key);
			return -1;
		}
		if (setenv(key, val, 1) != 0) {
			free(key);
			return -1;
		}
		free(key);
		return 0;
	}
	/* TODO: If external command:
	 *   1. Fork new process
	 *     2c. Perform redirections in child
	 *     3c. Load executable in child
	 *   2. Wait for child
	 *   3. Return exit status
	 */
	int argc = 0;
	char **argv = get_argv(s, &argc);

	if (argv == NULL)
		return -1;

	pid_t pid;

	pid = fork();

	if (pid == -1)
		return -1;

	int status_curent;

	if (pid) {
		if (waitpid(pid, &status_curent, 0) == -1)
			return -1;
	} else {
		// proces copil ( redirectionari )
		if (s->in) {
			char *fileIn = get_word(s->in);
			int file_descript_in = open(fileIn, O_RDONLY);

			dup2(file_descript_in, STDIN_FILENO);
			close(file_descript_in);
		}

		if (s->out && s->err && strcmp(get_word(s->out), get_word(s->err)) == 0) {
			char *file = get_word(s->out);
			int O_FLAGS = O_WRONLY | O_CREAT | O_TRUNC;
			int file_descript_out_err = open(file, O_FLAGS, 0644);

			dup2(file_descript_out_err, STDOUT_FILENO);
			dup2(file_descript_out_err, STDERR_FILENO);
			close(file_descript_out_err);
		} else {
			if (s->out) {
				int flags = O_WRONLY | O_CREAT;

				if (s->io_flags & IO_OUT_APPEND)
					flags |= O_APPEND;
				else
					flags |= O_TRUNC;
				char *fileOut = get_word(s->out);
				int file_descript_out = open(fileOut, flags, 0644);

				dup2(file_descript_out, STDOUT_FILENO);
				close(file_descript_out);
			}
			if (s->err) {
				int flags = O_WRONLY | O_CREAT;

				if (s->io_flags & IO_ERR_APPEND)
					flags |= O_APPEND;
				else
					flags |= O_TRUNC;
				char *fileErr = get_word(s->err);
				int file_descript_err = open(fileErr, flags, 0644);

				dup2(file_descript_err, STDERR_FILENO);
				close(file_descript_err);
			}
		}

		execvp(argv[0], argv);
		for (int i = 0; i < argc; i++)
			free(argv[i]);
		free(argv);
		exit(errno);
	}
	return WEXITSTATUS(status_curent); /* TODO: Replace with actual exit status. */
}

/**
 * Process two commands in parallel, by creating two children.
 */
static bool run_in_parallel(command_t *cmd1, command_t *cmd2, int level,
		command_t *father)
{
	/* TODO: Execute cmd1 and cmd2 simultaneously. */
	pid_t pid1, pid2;

	pid1 = fork();
	if (pid1 == -1)
		return false;

	if (pid1 == 0) {
		level = level + 1;
		exit(parse_command(cmd1, level, father));
	}
	pid2 = fork();
	if (pid2 == -1)
		return false;

	if (pid2 == 0) {
		level = level + 1;
		exit(parse_command(cmd2, level, father));
	}

	int ret1, ret2;

	if (waitpid(pid1, &ret1, 0) == -1)
		return false;

	if (waitpid(pid2, &ret2, 0) == -1)
		return false;

	bool rez1 = false;

	if (WIFEXITED(ret1) && WEXITSTATUS(ret1) == 0)
		rez1 = true;

	bool rez2 = false;

	if (WIFEXITED(ret2) && WEXITSTATUS(ret2) == 0)
		rez2 = true;

	if (rez1 && rez2)
		return true;
	return false; /* TODO: Replace with actual exit status. */
}

/**
 * Run commands by creating an anonymous pipe (cmd1 | cmd2).
 */
static bool run_on_pipe(command_t *cmd1, command_t *cmd2, int level,
		command_t *father)
{
	/* TODO: Redirect the output of cmd1 to the input of cmd2. */
	int pipefd[2];
	pid_t pid1, pid2;

	if (pipe(pipefd) == -1)
		return false;

	pid1 = fork();
	if (pid1 == -1) {
		close(pipefd[0]);
		close(pipefd[1]);
		return false;
	}
	if (pid1 == 0) {
		close(pipefd[0]);
		dup2(pipefd[1], STDOUT_FILENO);
		close(pipefd[1]);
		level = level + 1;
		exit(parse_command(cmd1, level, father));
	}

	pid2 = fork();
	if (pid2 == -1) {
		close(pipefd[0]);
		close(pipefd[1]);
		return false;
	}
	if (pid2 == 0) {
		close(pipefd[1]);
		dup2(pipefd[0], STDIN_FILENO);
		close(pipefd[0]);
		level = level + 1;
		exit(parse_command(cmd2, level, father));
	}

	close(pipefd[0]);
	close(pipefd[1]);

	if (waitpid(pid1, NULL, 0) == -1)
		return false;

	int ret2 = 0;

	if (waitpid(pid2, &ret2, 0) == -1)
		return false;

	if (WIFEXITED(ret2) && WIFEXITED(ret2) == 0)
		return true;
	else
		return false;
	/* TODO: Replace with actual exit status. */
}

/**
 * Parse and execute a command.
 */
int parse_command(command_t *c, int level, command_t *father)
{
	/* TODO: sanity checks */
	if (c == NULL)
		return -1;

	if (c->op == OP_NONE) {
		/* TODO: Execute a simple command. */
		int rezultat = parse_simple(c->scmd, level, father);
		return rezultat; /* TODO: Replace with actual exit code of command. */
	}

	switch (c->op) {
	case OP_SEQUENTIAL:
		/* TODO: Execute the commands one after the other. */
		level = level + 1;
		parse_command(c->cmd1, level, c);
		return parse_command(c->cmd2, level, c);

	case OP_PARALLEL:
		/* TODO: Execute the commands simultaneously. */
		level = level + 1;
		int ret = run_in_parallel(c->cmd1, c->cmd2, level, c);
		return ret;

	case OP_CONDITIONAL_NZERO:
		/* TODO: Execute the second command only if the first one
		 * returns non zero.
		 */
		level = level + 1;
		int ret1 = parse_command(c->cmd1, level, c);

		if (ret1 != 0)
			return parse_command(c->cmd2, level, c);
		return ret1;

	case OP_CONDITIONAL_ZERO:
		/* TODO: Execute the second command only if the first one
		 * returns zero.
		 */
		level = level + 1;
		ret1 = parse_command(c->cmd1, level, c);
		if (ret1 == 0)
			return parse_command(c->cmd2, level, c);
		return ret1;

	case OP_PIPE:
		/* TODO: Redirect the output of the first command to the
		 * input of the second.
		 */
		level = level + 1;
		return run_on_pipe(c->cmd1, c->cmd2, level, c);

	default:
		return SHELL_EXIT;
	}

	return 0; /* TODO: Replace with actual exit code of command. */
}
