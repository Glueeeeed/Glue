# Functions

Declare a function with `func`, a return type, a name, parameters, and a body. If the return type is omitted, the function returns `void`:

```c
func int add(int left, int right) {
    return left + right;
}

func printDivider() {
    shout("--------------------");
}
```

An executable program needs a `main` function that returns `int` and ends with a return statement:

```c
func int main() {
    printDivider();
    shout(add(10, 25));
    return 0;
}
```

## Function Overloading

Glue allows multiple functions to share a name when their parameter types differ. The compiler selects an overload using the argument count and types at each call:

```c
func int identify(int value) {
    return value;
}

func string identify(string value) {
    return value;
}

func int main() {
    shout(identify(42));
    shout(identify("hello"));
    return 0;
}
```

Each overload must use a different list of parameter types. Changing only the return type is not enough. The compiler reports an error if no overload matches or if more than one overload could match. You cannot overload `main`.

## Private Functions

Prefix a top-level function declaration with `privado` to make it private to the source file where it is declared. Functions in that file can call it, but importing the file does not make the private function available to the importer:

```c
privado func int doubleValue(int value) {
    return value * 2;
}

func int publicValue(int value) {
    return doubleValue(value);
}
```

Another file can import this module and call `publicValue`. It cannot call `doubleValue` directly. Use a regular `func` for functions that should be available to other files.

## External Functions (`externo`)

An `externo func` declaration is available only in the Glue source file where it appears. Importing that file does not make the declaration available elsewhere. Add the declaration to every Glue file that needs to call the external function:

```c
externo func int nativeDouble(int value);

func int main() {
    return nativeDouble(21);
}
```

This visibility rule does not change how the external function is linked. `nativeDouble` still refers to an implementation provided outside Glue, such as a function in a linked C file.

For the C representation of Glue parameters and results, see [C interoperability](c-abi.md).

Pass extra arguments to the native linker with the repeatable `--link-arg` compiler option. For example, link a program against `libsodium` with:

```sh
glue program.glue --link-arg -lsodium
```

If the library is outside the linker's usual search paths, also pass its directory. For example, use `--link-arg -L/opt/sodium/lib`. Each `--link-arg` passes one value to `clang`, so add it again for every extra linker option. This works with native compilation, not with `--jit`.