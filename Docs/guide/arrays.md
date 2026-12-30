# Arrays

An array stores several values of the same type. The built-in array type has a fixed size and one dimension. Write the type, size in square brackets, name, and starting values in braces:

```c
int[3] scores = {10, 20, 30};
```

The size must be a positive number written directly in the code. The list of starting values cannot be longer than the array.

## Reading and Updating Elements

Use a number in square brackets to read or change an element. The first element has index `0`:

```c
func int main() {
    int[3] scores = {10, 20, 30};

    int firstScore = scores[0];
    scores[1] = 25;
    shout(firstScore, " ", scores[1]);

    return 0;
}
```

Array indices must be numbers. Glue checks the index while the program runs and prevents access outside the array. To work with element addresses and pointer arithmetic, see [Pointers](/guide/pointers).

:::info Limitations
You can create, read, and change arrays. Glue does not yet let you pass an array to a function or return one from a function.
:::