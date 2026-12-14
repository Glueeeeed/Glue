# Memory Management

Glue provides explicit memory allocation through two built-in operations:

- `alloc<T>(count)` allocates storage for `count` elements of type `T` and returns a `NuloPtr<T>`.
- `free(handle)` releases memory allocated by `alloc`.

An allocation can fail, so its result is nullable. Check it against `nulo` before dereferencing it. Every successful allocation should be released exactly once when it is no longer needed.

## Basic Allocation

```c
func int main() {
    NuloPtr<int> values = alloc<int>(4);

    if (values != nulo) {
        // Allocated memory is uninitialized! Write before reading.
        values[0] = 13;
        values[1] = 27;

        int first = *values;
        free(values);

        if (first == 13) {
            return 0;
        }
    } else {
        // Allocation may fail.
        return 1;
    }

    return 2;
}
```

`alloc<int>(4)` allocates four `int` elements, not four bytes. Its result has type `NuloPtr<int>` because allocation can fail. Inside `if (values != nulo)`, the compiler narrows the pointer to a non-null value so it can be dereferenced.

::: info
- **Specify the element type.** Supported types are `byte`, `small`, `int`, `long`, `float`, `double`, and `bool/boolean` `string` and pointer element types are not supported.
- **Store the result directly in a `NuloPtr<T>` variable.** An allocation result cannot be discarded or nested in another call.
::: 


::: warning
If calculating `count * sizeof(T)` would overflow, or if the allocator cannot provide the requested memory, `alloc` returns `nulo`. In all cases, check the result before dereferencing it.
:::



## Releasing Memory

- `free` accepts only a variable holding a result from `alloc<T>(...)`, or the literal `nulo`.
- Release an allocation exactly once. After `free(values)`, do not use `values`. The compiler reports use of a released allocation handle.
- After freeing a handle, you may assign a new, direct result of `alloc<T>(...)` to the same variable.
- Memory is not released automatically when a variable leaves scope. The program is responsible for calling `free`.

::: info
 `free(nulo)` is a **safe no-op**. It is valid to call free even when an allocation failed and the variable contains nulo.
::: 


```c
func int main() {
    NuloPtr<int> values = alloc<int>(4);
    if (values == nulo) {
        return 1;
    }
    *values = 7;
    free(values);

    values = alloc<int>(8);
    if (values == nulo) {
        return 2;
    }
    *values = 9;
    free(values);
    return 0;
}
```


## Allocation Handles and Ownership

`NuloPtr<T>` alone does not say who owns the memory. It may point to a local variable, data from another source, or memory created by `alloc`. The compiler therefore tracks the origin of allocation handles and allows `free` only for a handle created by `alloc`.

In the current implementation, an allocation handle cannot be copied, passed to a Glue function, or returned from a function. These restrictions prevent multiple variables from appearing to own the same allocation and help catch double-free and use-after-free errors.

::: warning
 The ownership tracking is a compile-time safeguard. It does not track the allocation length or make pointer arithmetic bounds-checked. Keep the original handle in its variable, manage its lifetime explicitly, and track the length separately.
::: 


See [Pointers](pointers.md) for ordinary and nullable pointers, dereferencing, and pointer arithmetic.