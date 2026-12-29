# Core Library

The Glue core library is defined in `libs/core.glue`. Import it with `import core;` before using its functions:

```c
import core;

func int main() {
    int? parsed = toInt("42");
    if (!isNulo(parsed)) {
        shout(noNulo(parsed));
    }
    return 0;
}
```

## String and execution functions

### `equals`

`equals(string str1, string str2)` returns `boolean`. It returns `true` when the two strings have identical contents and `false` otherwise. The comparison is case-sensitive.

```c
import core;

func int main() {
    shout(equals("Glue", "Glue")); // true
    shout(equals("Glue", "glue")); // false
    return 0;
}
```

### `abortar`

`abortar(string msg)` terminates program execution and passes `msg` as the error message. Use it when execution cannot safely continue.

```c
import core;

func int main() {
    abortar("Unable to continue");
    return 0;
}
```

## Numeric functions

### `isNumeric`

`isNumeric(string value)` returns `boolean`. It returns `true` when the complete string can be parsed as a finite number, and `false` for an empty string, invalid text, trailing non-numeric characters, or a non-finite value.

```c
import core;

func int main() {
    shout(isNumeric("12.5"));    // true
    shout(isNumeric("12cats"));  // false
    return 0;
}
```

### `toInt`

`toInt` has three overloads:

| Signature | Result | Description |
| :--- | :--- | :--- |
| `toInt(string value)` | `int?` | Parses numeric text. Returns `nulo` with a reason if the text is not numeric. Use integer-formatted strings: this overload uses integer parsing, so decimal or exponent text may be reduced to its integer prefix (for example, `"12.5"` becomes `12`). |
| `toInt(double value)` | `int` | Converts a `double` to an integer by truncating the fractional part toward zero. |
| `toInt(float value)` | `int` | Converts a `float` to an integer by truncating the fractional part toward zero. |

```c
import core;

func int main() {
    int? parsed = toInt("42");
    if (isNulo(parsed)) {
        shout(getReason(parsed));
    } else {
        shout(noNulo(parsed)); // 42
    }

    shout(toInt(7.9));  // 7
    shout(toInt(-7.9)); // -7
    return 0;
}
```

### `toDouble`

`toDouble` has two overloads:

| Signature | Result | Description |
| :--- | :--- | :--- |
| `toDouble(string value)` | `double?` | Parses numeric text. Returns `nulo` with a reason if the complete string is not a finite number. |
| `toDouble(int value)` | `double` | Converts an integer to a `double`. |

```c
import core;

func int main() {
    double? parsed = toDouble("3.125");
    if (!isNulo(parsed)) {
        shout(noNulo(parsed)); // 3.125
    }

    shout(toDouble(42)); // 42.0
    return 0;
}
```

### `toFloat`

`toFloat` has two overloads:

| Signature | Result | Description |
| :--- | :--- | :--- |
| `toFloat(string value)` | `float?` | Parses numeric text. Returns `nulo` with a reason if the complete string is not a finite number. |
| `toFloat(int value)` | `float` | Converts an integer to a `float`. The result may be rounded to the nearest representable value. |

```c
import core;

func int main() {
    float? parsed = toFloat("2.5");
    if (!isNulo(parsed)) {
        shout(noNulo(parsed)); // 2.5
    }

    shout(toFloat(42)); // 42.0
    return 0;
}
```

### `random`

`random(int min, int max)` returns a pseudo-random `int` between the two bounds, inclusive. If `min` is greater than `max`, the bounds are swapped.

```c
import core;

func int main() {
    int number = random(1, 10); // Any integer from 1 through 10
    shout(number);
    return 0;
}
```

## Nullable-value functions

These helpers work with nullable types (types written with `?`). The available overloads are listed individually below.

### `getReason`

`getReason` returns the reason string stored in a nullable value. It is overloaded for all **nullable** types and also accepts `OwnedPtr<T>`. Use it to inspect why a value is `nulo`, such as after a failed conversion or an owner-producing function returned `nulo("reason")`.

```c
import core;

func OwnedPtr<int> noValues() {
    return nulo("allocation was not attempted");
}

func int main() {
    int? parsed = toInt("not a number");
    if (isNulo(parsed)) {
        shout(getReason(parsed)); // Cannot parse: invalid number
    }

    OwnedPtr<int> values = noValues();
    shout(getReason(values)); // allocation was not attempted
    return 0;
}
```

`getReason` does not consume an `OwnedPtr<T>`. If ownership was transferred with `move`, call it on the variable that received the owner.

### `isNulo`

`isNulo` returns `boolean`: `true` if the nullable value is `nulo`, otherwise `false`. It is overloaded for all **nullable** types.

```c
import core;

func int main() {
    int? value = nulo;
    shout(isNulo(value)); // true
    return 0;
}
```

### `noNulo`

`noNulo` extracts the non-null value from a nullable value. It is overloaded for all **nullable** types, each overload returns the corresponding non-nullable type. If the argument is `nulo`, the function aborts execution instead of returning a value.

```c
import core;

func int main() {
    int? value = toInt("42");
    if (!isNulo(value)) {
        int number = noNulo(value);
        shout(number); // 42
    }
    return 0;
}
```

## Numeric pointer helpers

These functions update the number stored at a `Ptr<T>`. Pass a mutable variable's address with `&`. Use the pointer and step type shown in the table.

### `inc` and `dec`

`inc` adds one to the pointed value. `dec` subtracts one. Both functions also have overloads that add or subtract a step:

| Pointer type | Step type |
| :--- | :--- |
| `Ptr<long>` | `int` |
| `Ptr<int>` | `int` |
| `Ptr<small>` | `small` |
| `Ptr<byte>` | `byte` |
| `Ptr<double>` | `int` |
| `Ptr<float>` | `int` |

```c
import core;

func int main() {
    int score = 10;
    inc(&score);       // 11
    inc(&score, 4);    // 15
    dec(&score, 3);    // 12
    shout(score);
    return 0;
}
```

### `sum`, `sub`, `mul`, and `div`

These functions add, subtract, multiply, or divide the pointed value by the supplied number. They support `long`, `int`, `small`, and `byte`. The pointer type and the second argument must match. These helpers do not have `float` or `double` overloads. Use a nonzero divisor with `div`.

```c
import core;

func int main() {
    int value = 12;
    sum(&value, 4);  // 16
    sub(&value, 2);  // 14
    mul(&value, 3);  // 42
    div(&value, 7);  // 6
    shout(value);
    return 0;
}
```

