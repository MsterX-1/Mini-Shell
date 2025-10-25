#include "command.h"
#include "tokenizer.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cerrno>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <signal.h>
#include <time.h>
#include <vector>
#include <string>
#include <iostream>

static const char *LOG_FILE = "log.txt";

static void sigchld_handler(int /*sig*/)
{   
    // ignore Ctrl-C in shell; log child terminations
    // Reap all dead children and append lines to log file.
    // waitpid in a loop and write a small message.
    int status;
    pid_t pid;
    while ((pid = waitpid(-1, &status, WNOHANG)) > 0)// wait for any child process, 0 if no child terminated
    {
        // log line
        char buf[256];
        time_t t = time(NULL);
        struct tm tm;
        localtime_r(&t, &tm);
        int len = snprintf(buf, sizeof(buf), "[%04d-%02d-%02d %02d:%02d:%02d] Child %d terminated\n",
                           tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
                           tm.tm_hour, tm.tm_min, tm.tm_sec, (int)pid);

        // append to log file
        int fd = open(LOG_FILE, O_WRONLY | O_CREAT | O_APPEND, 0644);
        if (fd != -1)
        {
            ssize_t w = write(fd, buf, (size_t)len);
            (void)w;
            close(fd);
        }
    }
}
// append_log: write a timestamped line to LOG_FILE for a reaped child
static void append_log(pid_t pid, int status)
{
    char buf[256];
    time_t t = time(NULL);
    struct tm tm;
    localtime_r(&t, &tm);
    int len = snprintf(buf, sizeof(buf), "[%04d-%02d-%02d %02d:%02d:%02d] Child %d terminated\n",
                       tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
                       tm.tm_hour, tm.tm_min, tm.tm_sec, (int)pid);

    int fd = open(LOG_FILE, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd != -1)
    {
        ssize_t w = write(fd, buf, (size_t)len);
        (void)w;
        close(fd);
    }
}

void parse(std::vector<Token> &tokens)
{
    // Clear previous state
    Command::_currentCommand.clear();

    // Start a new simple command to fill
    SimpleCommand *cur = new SimpleCommand();
    Command::_currentSimpleCommand = cur;

    for (size_t i = 0; i < tokens.size(); ++i)
    {
        Token tk = tokens[i];

        if (tk.type == TOKEN_EOF)
        {
            // End of input: insert last simple command if it has arguments
            if (cur->_numberOfArguments > 0)
                Command::_currentCommand.insertSimpleCommand(cur);
            else
                delete cur;
            break;
        }

        switch (tk.type)
        {
        case TOKEN_COMMAND:
        case TOKEN_ARGUMENT:
            // duplicate string so clear() can free it later
            cur->insertArgument(strdup(tk.value.c_str()));
            break;

        case TOKEN_PIPE:
            // pipe: finalize current simple command and start a new one
            if (cur->_numberOfArguments == 0)
            {
                fprintf(stderr, "myshell: syntax error near unexpected token `|`\n");
                delete cur;
                return;
            }
            Command::_currentCommand.insertSimpleCommand(cur);
            cur = new SimpleCommand();
            Command::_currentSimpleCommand = cur;
            break;

        case TOKEN_REDIRECT: // ">"
            if (i + 1 >= tokens.size() || tokens[i + 1].type == TOKEN_EOF)
            {
                fprintf(stderr, "myshell: syntax error: expected filename after '>'\n");
                delete cur;
                return;
            }
            ++i;
            if (Command::_currentCommand._outFile)
                free(Command::_currentCommand._outFile);
            Command::_currentCommand._outFile = strdup(tokens[i].value.c_str());
            Command::_currentCommand._append = 0;
            break;

        case TOKEN_APPEND: // ">>"
            if (i + 1 >= tokens.size() || tokens[i + 1].type == TOKEN_EOF)
            {
                fprintf(stderr, "myshell: syntax error: expected filename after '>>'\n");
                delete cur;
                return;
            }
            ++i;
            if (Command::_currentCommand._outFile)
                free(Command::_currentCommand._outFile);
            Command::_currentCommand._outFile = strdup(tokens[i].value.c_str());
            Command::_currentCommand._append = 1;
            break;

        case TOKEN_INPUT: // "<"
            if (i + 1 >= tokens.size() || tokens[i + 1].type == TOKEN_EOF)
            {
                fprintf(stderr, "myshell: syntax error: expected filename after '<'\n");
                delete cur;
                return;
            }
            ++i;
            if (Command::_currentCommand._inputFile)
                free(Command::_currentCommand._inputFile);
            Command::_currentCommand._inputFile = strdup(tokens[i].value.c_str());
            break;

        case TOKEN_ERROR: // "2>"
            if (i + 1 >= tokens.size() || tokens[i + 1].type == TOKEN_EOF)
            {
                fprintf(stderr, "myshell: syntax error: expected filename after '2>'\n");
                delete cur;
                return;
            }
            ++i;
            if (Command::_currentCommand._errFile)
                free(Command::_currentCommand._errFile);
            Command::_currentCommand._errFile = strdup(tokens[i].value.c_str());
            break;

        case TOKEN_REDIRECT_AND_ERROR: // ">>&" treat as redirect both to same file
            if (i + 1 >= tokens.size() || tokens[i + 1].type == TOKEN_EOF)
            {
                fprintf(stderr, "myshell: syntax error: expected filename after '>>&'\n");
                delete cur;
                return;
            }
            ++i;
            if (Command::_currentCommand._outFile)
                free(Command::_currentCommand._outFile);
            if (Command::_currentCommand._errFile)
                free(Command::_currentCommand._errFile);
            Command::_currentCommand._outFile = strdup(tokens[i].value.c_str());
            Command::_currentCommand._errFile = strdup(tokens[i].value.c_str());
            Command::_currentCommand._out_error = 1;
            break;

        case TOKEN_BACKGROUND: // "&"
            Command::_currentCommand._background = 1;
            break;

        default:
            break;
        }
    } 

    // Execute the built command
    Command::_currentCommand.execute();
}

SimpleCommand::SimpleCommand()
{
    _numberOfAvailableArguments = 5;
    _numberOfArguments = 0;
    _arguments = (char **)malloc(_numberOfAvailableArguments * sizeof(char *));
}

void SimpleCommand::insertArgument(char *argument)
{
    if (_numberOfAvailableArguments == _numberOfArguments + 1)
    {
        _numberOfAvailableArguments *= 2;
        _arguments = (char **)realloc(_arguments, _numberOfAvailableArguments * sizeof(char *));
    }
    _arguments[_numberOfArguments] = argument;
    _arguments[_numberOfArguments + 1] = NULL;
    _numberOfArguments++;
}

Command::Command()
{
    _numberOfAvailableSimpleCommands = 1;
    _numberOfSimpleCommands = 0;
    _simpleCommands = (SimpleCommand **)malloc(_numberOfAvailableSimpleCommands * sizeof(SimpleCommand *));
    _outFile = 0;
    _inputFile = 0;
    _errFile = 0;
    _out_error = 0;
    _background = 0;
    _append = 0;
}

void Command::insertSimpleCommand(SimpleCommand *simpleCommand)
{
    if (_numberOfAvailableSimpleCommands == _numberOfSimpleCommands)
    {
        _numberOfAvailableSimpleCommands *= 2;
        _simpleCommands = (SimpleCommand **)realloc(_simpleCommands, _numberOfAvailableSimpleCommands * sizeof(SimpleCommand *));
    }
    _simpleCommands[_numberOfSimpleCommands] = simpleCommand;
    _numberOfSimpleCommands++;
}

void Command::clear()
{
    for (int i = 0; i < _numberOfSimpleCommands; ++i)
    {
        for (int j = 0; j < _simpleCommands[i]->_numberOfArguments; ++j)
            free(_simpleCommands[i]->_arguments[j]);
        free(_simpleCommands[i]->_arguments);
        free(_simpleCommands[i]);
    }
    _numberOfSimpleCommands = 0;

    if (_outFile)
    {
        free(_outFile);
        _outFile = 0;
    }
    if (_inputFile)
    {
        free(_inputFile);
        _inputFile = 0;
    }
    if (_errFile)
    {
        free(_errFile);
        _errFile = 0;
    }
    _out_error = 0;
    _background = 0;
    _append = 0;
}

void Command::print()
{
    printf("\n\n");
    printf("              COMMAND TABLE                \n");
    printf("\n");
    printf("  #   Simple Commands\n");
    printf("  --- ----------------------------------------------------------\n");
    for (int i = 0; i < _numberOfSimpleCommands; ++i)
    {
        printf("  %-3d ", i);
        for (int j = 0; j < _simpleCommands[i]->_numberOfArguments; ++j)
            printf("\"%s\" \t", _simpleCommands[i]->_arguments[j]);
    }
    printf("\n\n");
    printf("  Output       Input        Error        Err&Out       Background\n");
    printf("  ------------ ------------ ------------ ------------ ------------\n");
    printf("  %-12s %-12s %-12s %-12s %-12s\n",
           _outFile ? _outFile : "default",
           _inputFile ? _inputFile : "default",
           _errFile ? _errFile : "default",
           _out_error ? (_outFile ? _outFile : "default") : "default",
           _background ? "YES" : "NO");
    printf("\n\n");
}

// Helper: handle built-ins (exit, cd). Returns true if shell handled it (no fork needed).
static bool handle_builtin_if_any(Command &cmd)
{
    if (cmd._numberOfSimpleCommands == 0)
        return false;

    // Only handle built-ins for single simple-command cases here.
    if (cmd._numberOfSimpleCommands == 1)
    {
        char **argv = cmd._simpleCommands[0]->_arguments;// array of arguments of first simple command 
        if (!argv || !argv[0])// no command given or empty
            return false;

        // exit
        if (strcmp(argv[0], "exit") == 0)
        {
            printf("Good bye!!\n");
            // clean up: clear memory and exit
            cmd.clear();
            exit(0);
        }

        // cd
        if (strcmp(argv[0], "cd") == 0)
        {
            const char *target = getenv("HOME");
            if (cmd._simpleCommands[0]->_numberOfArguments >= 2)
                target = cmd._simpleCommands[0]->_arguments[1];

            printf("Changing to directory '%s'\n", target);

            if (chdir(target) < 0)// change directory failed
            {
                fprintf(stderr, "myshell: cd: %s: %s\n", target, strerror(errno));
            }
            else
            {
                char cwd[1024];// get current working directory after change from chdir, function getcwd()
                if (getcwd(cwd, sizeof(cwd)) != NULL)
                    printf("You are now in %s\n", cwd);
            }

            cmd.clear();
            return true;
        }
    }

    return false;
}

void Command::execute()
{
    print();

    if (_numberOfSimpleCommands == 0)
    {
        prompt();
        return;
    }

    // Built-ins first ( cd or exit)
    if (handle_builtin_if_any(*this))
    {
        prompt();
        return;
    }

    // Setup signal handling: parent (shell) ignores SIGINT
    signal(SIGINT, SIG_IGN);// ignore Ctrl-C in shell

    // Install SIGCHLD handler to log child termination (re-entrant)
    struct sigaction sa;
    sa.sa_handler = sigchld_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    sigaction(SIGCHLD, &sa, NULL);

    int n = _numberOfSimpleCommands;
    std::vector<int> pipes; // size 2*(n-1) if n>1
    if (n > 1)
    {
        pipes.resize(2 * (n - 1));
        for (int i = 0; i < n - 1; ++i)
        {
            if (pipe(&pipes[2 * i]) == -1)
            {
                perror("myshell: pipe");
                clear();
                prompt();
                return;
            }
        }
    }

    std::vector<pid_t> pids;
    pids.reserve(n);// allocate space for n child pids

    for (int i = 0; i < n; ++i)
    {
        pid_t pid = fork();
        if (pid < 0)// fork failed
        {
            perror("myshell: fork");
            // cleanup pipes
            for (int fd : pipes)
                close(fd);
            // wait for already created children
            for (pid_t cp : pids)
                waitpid(cp, NULL, 0);
            clear();
            prompt();
            return;
        }

        if (pid == 0)
        {
            // CHILD PROCESS
            // restore default SIGINT so child can be interrupted normally
            signal(SIGINT, SIG_DFL);

            // stdin redirection: if not first command, read from previous pipe
            if (i > 0)
            {
                int read_end = pipes[2 * (i - 1)];
                if (dup2(read_end, STDIN_FILENO) == -1)
                {
                    perror("myshell: dup2 stdin");
                    _exit(1);
                }
            }
            else
            {
                // first command: maybe input redirection
                if (_inputFile)
                {
                    int fd = open(_inputFile, O_RDONLY);
                    if (fd == -1)
                    {
                        fprintf(stderr, "myshell: cannot open input file '%s': %s\n", _inputFile, strerror(errno));
                        _exit(1);
                    }
                    if (dup2(fd, STDIN_FILENO) == -1)
                    {
                        perror("myshell: dup2 input");
                        close(fd);
                        _exit(1);
                    }
                    close(fd);
                }
            }

            // stdout redirection: if not last command, write to current pipe
            if (i < n - 1)
            {
                int write_end = pipes[2 * i + 1];
                if (dup2(write_end, STDOUT_FILENO) == -1)
                {
                    perror("myshell: dup2 stdout");
                    _exit(1);
                }
            }
            else
            {
                // last command: maybe output redirection
                if (_outFile)
                {
                    int flags = O_WRONLY | O_CREAT;
                    if (_append)
                        flags |= O_APPEND;
                    else
                        flags |= O_TRUNC;
                    int fd = open(_outFile, flags, 0644);
                    if (fd == -1)
                    {
                        fprintf(stderr, "myshell: cannot open output file '%s': %s\n", _outFile, strerror(errno));
                        _exit(1);
                    }
                    if (dup2(fd, STDOUT_FILENO) == -1)
                    {
                        perror("myshell: dup2 output");
                        close(fd);
                        _exit(1);
                    }
                    close(fd);
                }
            }

            // stderr redirection
            if (_errFile)
            {
                int fd = open(_errFile, O_WRONLY | O_CREAT | O_TRUNC, 0644);
                if (fd == -1)
                {
                    fprintf(stderr, "myshell: cannot open error file '%s': %s\n", _errFile, strerror(errno));
                    _exit(1);
                }
                if (dup2(fd, STDERR_FILENO) == -1)
                {
                    perror("myshell: dup2 err");
                    close(fd);
                    _exit(1);
                }
                close(fd);
            }
            else if (_out_error && _outFile)
            {
                int flags = O_WRONLY | O_CREAT;
                if (_append)
                    flags |= O_APPEND;
                else
                    flags |= O_TRUNC;
                int fd = open(_outFile, flags, 0644);
                if (fd == -1)
                {
                    fprintf(stderr, "myshell: cannot open output file for err '%s': %s\n", _outFile, strerror(errno));
                    _exit(1);
                }
                if (dup2(fd, STDERR_FILENO) == -1)
                {
                    perror("myshell: dup2 err-to-out");
                    close(fd);
                    _exit(1);
                }
                close(fd);
            }

            // Close all pipe fds in child
            for (int fd : pipes)
                close(fd);

            // Prepare argv and exec
            char **argv = _simpleCommands[i]->_arguments;
            if (!argv || !argv[0])
            {
                fprintf(stderr, "myshell: empty command\n");
                _exit(1);
            }
            execvp(argv[0], argv);
            // exec failed
            fprintf(stderr, "myshell: failed to execute '%s': %s\n", argv[0], strerror(errno));
            _exit(1);
        }
        else
        {
            // PARENT
            pids.push_back(pid);
            // parent doesn't need pipe ends used by child
            if (i > 0)
            {
                // close read end of previous pipe (parent side)
                close(pipes[2 * (i - 1)]);
            }
            if (i < n - 1)
            {
                // close write end for parent (we only close after fork to keep pipe usable)
                close(pipes[2 * i + 1]);
            }
        }
    } // end for each simple command

    // Parent: wait logic
    if (!_background)
    {
        if (!pids.empty())
        {
            // Wait for the last child and log it
            pid_t last = pids.back();
            int status;
            if (waitpid(last, &status, 0) > 0)
            {
                append_log(last, status);
            }

            // Wait (blocking) for the other children and log each
            for (size_t i = 0; i + 1 < pids.size(); ++i)
            {
                int st;
                pid_t wp = waitpid(pids[i], &st, 0);
                if (wp > 0)
                    append_log(wp, st);
            }
        }
    }
    else
    {
        if (!pids.empty())
            printf("[myshell] background pid %d\n", (int)pids.back());
    }

    // Done: cleanup and prompt again
    clear();
    prompt();
}

void Command::prompt()
{
    // Ensure shell ignores Ctrl-C and logs child termination
    signal(SIGINT, SIG_IGN);
    struct sigaction sa;
    sa.sa_handler = sigchld_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    sigaction(SIGCHLD, &sa, NULL);

    printf("myshell>");
    fflush(stdout);
    std::string input;
    while (true)
    {
        if (!std::getline(std::cin, input))
        {
            // EOF (Ctrl-D)
            printf("\n");
            break;
        }
        std::vector<Token> tokens = tokenize(input);
        parse(tokens);
        // prompt() will be called again from execute(); but if parse/execute return to loop, print prompt
        printf("myshell>");
        fflush(stdout);
    }
}

Command Command::_currentCommand;
SimpleCommand *Command::_currentSimpleCommand = nullptr;

int main()
{
    // Initial signal setup
    signal(SIGINT, SIG_IGN); // ignore Ctrl-C in shell
    struct sigaction sa;
    sa.sa_handler = sigchld_handler; // get called every time a child terminates
    sigemptyset(&sa.sa_mask); // no additional signals blocked
    sa.sa_flags = SA_RESTART; // restart syscalls if possible and keep waiting children until reaped
    sigaction(SIGCHLD, &sa, NULL); // install handler

    Command::_currentCommand.prompt();
    
    return 0;
}
