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