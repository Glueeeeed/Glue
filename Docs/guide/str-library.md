# String Library

The `str` library is defined in `libs/str.glue`. Import it with `import str;` to join strings or get a string's length.

## `concat`

`concat(string str1, string str2)` joins the two strings and returns a new `OwnedPtr<string>`. The result may be `nulo` if Glue cannot create it, so check the owner before reading the text. Use `*result` to access the string. Glue releases the allocation automatically when its owner leaves scope. See the [memory management guide](alloc.md) to learn more about owners.

## `length`

`length(string val)` returns the number of bytes in the string. A UTF-8 character can use more than one byte, so this is not a count of visible characters. It returns `-1` if the byte count is too large to fit in an `int`.

```c
import str;

func int main() {
    OwnedPtr<string> message = concat("Hello, ", "Glue!");
    if (message == nulo) {
        return 1;
    }

    shout(*message);             // Hello, Glue!
    shout(length(*message));     // 12
    return 0;
}
```


## `toUpper` Returns a modified string with all letters capitalized.


```c
import str;

func int main() {
    OwnedPtr<string> upper = toUpper("Hello");
    if (upper == nulo) {
        return 1;
    }

    shout(*upper);             // HELLO
    return 0;
}
```


## `toLower` Returns a modified string in which all letters are lowercase.


```c
import str;

func int main() {
    OwnedPtr<string> lower = toLower("HELLO");
    if (lower == nulo) {
        return 1;
    }

    shout(*lower);             // hello
    return 0;
}
```