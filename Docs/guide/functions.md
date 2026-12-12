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

Overloads must have distinct parameter type lists; changing only the return type does not create a new overload. A call with no matching overload or an ambiguous match is a compile-time error. The `main` function cannot be overloaded.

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

Another file can import this module and call `publicValue`, but a direct call to `doubleValue` from that file is a compile-time error. Use a regular `func` for functions that should be available to importing files.

## External Functions (`externo`)

An `externo func` declaration is also private to the Glue source file where it appears, by default. It can be called from that file, but importing the file does not grant access to the declaration. Declare the external function in each Glue source file that needs to call it:

```c
externo func int nativeDouble(int value);

func int main() {
    return nativeDouble(21);
}
```

This file-level visibility rule does not change the external ABI: `nativeDouble` still refers to an externally linked implementation, such as a function supplied by a linked C source file.

Pass extra arguments to the native linker with the repeatable `--link-arg` compiler option. For example, link a program against `libsodium` with:

```sh
glue program.glue --link-arg -lsodium
```

For a library installed outside the linker's default search paths, pass its directory separately, for example `--link-arg -L/opt/sodium/lib`. Each option passes one argument to `clang`, so repeat it for additional flags. This option applies to native compilation and cannot be used with `--jit`.