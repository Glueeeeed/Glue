# Arrays

Glue supports fixed-size, one-dimensional arrays. Declare an element type, the array size in square brackets, then the variable name and an initializer in braces:

```c
int[3] scores = {10, 20, 30};
```

The size must be a positive numeric literal. The initializer cannot contain more elements than the declared size.

## Reading and Updating Elements

Use a zero-based index in square brackets to read or update an element:

```c
func int main() {
    int[3] scores = {10, 20, 30};

    int firstScore = scores[0];
    scores[1] = 25;
    shout(firstScore, " ", scores[1]);

    return 0;
}
```

Array indices must be numeric. Runtime bounds checks prevent accessing an index outside the array. For lower-level traversal through element addresses and pointer arithmetic, see [Pointers](/guide/pointers).

:::info Limitations
Arrays can be declared, indexed, and updated, but passing arrays to functions as arguments and returning arrays from functions are not supported yet.
:::