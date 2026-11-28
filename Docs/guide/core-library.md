# Core Library

The Glue core library is defined in `libs/core.glue`. Import it explicitly with `import core;` before using its functions:

```c
import core;

func int main() {
    int number = toInt("42");
    shout(number);
    return 0;
}
```

The library provides these helpers:

| Function | Description |
| :--- | :--- |
| `equals(string, string)` | Checks whether two strings are equal. |
| `abortar(string)` | Stops execution and reports the supplied error message. |
| `isNumeric(string)` | Checks whether a string represents a numeric value. |
| `isNumeric(int)`, `isNumeric(double)`, `isNumeric(float)` | Overloads for numeric values; these return `true`. |
| `toInt(string)`, `toInt(double)`, `toInt(float)` | Converts a string or floating-point value to `int`. |
| `toDouble(string)`, `toDouble(int)` | Converts a string or integer to `double`. |
| `toFloat(string)`, `toFloat(int)` | Converts a string or integer to `float`. |
| `random(int, int)` | Returns a random integer for the given bounds. |

String conversion functions validate string input with `isNumeric` and call `abortar` when it is invalid. The core library declares external runtime functions for string comparison, numeric checks and conversions, aborting, and random number generation.

Console input and output functions such as `shout(...)` and `shin()` are language-provided and are documented in [Input & Output](/guide/functions-and-io); they are not defined in `core.glue`.