# Input & Output

Glue provides built-in functions for writing to and reading from the console.


## Standard Output: `shout(...)`

`shout` accepts multiple comma-separated values and writes them to standard output:

```c
shout("Dog ", "Pedro", " is ", 4, " years old.");
```

## Standard Input: `shin()`

`shin()` reads a string from standard input:

```c
string name = shin("Enter your name: "); // A prompt is optional
shout("Welcome, ", name, "!");
```

Each call to `shin()` gets a separate 1024-byte buffer. One call does not overwrite the text returned by another. Glue keeps these buffers until the program exits, even after a variable leaves scope. Do not free a string returned by `shin()` yourself.

Use `buffin` to read into an allocated `OwnedPtr<byte>` buffer. Your program owns this buffer and releases it with `free`. Give each call its own buffer if you need to keep multiple inputs. A prompt is optional:

```c
OwnedPtr<byte> nameBuffer = alloc<byte>(80);
OwnedPtr<byte> surnameBuffer = alloc<byte>(80);

string name = buffin(nameBuffer, "Enter your name: ");
string surname = buffin(surnameBuffer, "Enter your surname: ");
shout("Welcome, ", name, " ", surname, "!");

free(nameBuffer);
free(surnameBuffer);
```

`buffin(buffer)` reads without showing a prompt. It reads a full line, including spaces, and removes the final newline. The returned `string` uses the supplied buffer, so finish using it before you free the buffer. The buffer size limits how much input can be read.

