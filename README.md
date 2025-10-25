# MyShell

A basic Unix shell implementation in C++ with pipelines, I/O redirection, and background processes.

---

## Requirements

- **OS**: Linux/macOS/Unix
- **Compiler**: g++ with C++11 support
---

## Files

```
myshell/
├── command.h          # Command structures
├── command.cc         # Main logic (parse, execute, signals)
├── tokenizer.h        # Token definitions
├── tokenizer.cc       # Tokenization
├── Makefile           # Makefile to run and build the program from
├── README.md          # Documentation
└── myshell            # Executable file (Main program)
```

---

## Installation

```bash
# Compile from makefile
make

# Run from makefile
make run
# Or run after Build manual
./myshell
```

---
---

## How It Works

1. **Tokenize** input into tokens
2. **Parse** tokens into Command structure  
3. **Fork** child processes
4. **Setup** I/O redirections with `dup2()`
5. **Execute** with `execvp()`
6. **Wait** for completion or run in background

---
## Usage

### Basic Commands
```bash
myshell> ls -l
myshell> cat file.txt
myshell> pwd
```

### Pipelines
```bash
myshell> ls -l | grep txt
myshell> cat file.txt | grep error | wc -l
```

### Input/Output Redirection
```bash
myshell> cat < input.txt              # Input from file
myshell> ls > output.txt              # Output to file (overwrite)
myshell> echo "text" >> output.txt    # Append to file
myshell> ls /fake 2> errors.txt       # Error to file
```

### Background Processes
```bash
myshell> sleep 10 &
[myshell] background pid 1234
myshell>  # Prompt returns immediately
```

### Combined
```bash
myshell> cat < input.txt | grep pattern > output.txt 2> errors.txt
myshell> ls -l | grep txt > files.txt &
```

---

## Built-in Commands

### `exit`
Exit the shell
```bash
myshell> exit
```

### `cd [directory]`
Change directory
```bash
myshell> cd /home/user    # Go to path
myshell> cd documents     # Relative path
myshell> cd               # Go to HOME
myshell> cd ..            # Go up
```

---

## Features

✅ Pipelines (`|`)  
✅ Input redirection (`<`)  
✅ Output redirection (`>`, `>>`)  
✅ Error redirection (`2>`)  
✅ Background processes (`&`)  
✅ Built-in `cd` and `exit`  
✅ Signal handling (Ctrl+C kills command, not shell)  
✅ Automatic zombie process cleanup  
✅ Process logging to `log.txt`

---
