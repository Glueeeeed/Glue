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
shout("Enter your name: ");
string name = shin();
shout("Welcome, ", name, "!");
```

