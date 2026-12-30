# Memory Management

Glue provides explicit memory allocation through two built-in operations:

- `alloc<T>(count)` allocates storage for `count` elements of type `T` and returns a nullable `OwnedPtr<T>`.
- `free(handle)` releases memory owned by an `OwnedPtr<T>`.

An allocation can fail, so its result is nullable. Check it against `nulo` before dereferencing it. An owner is released explicitly with `free(owner)` or automatically when its lexical scope ends.

## Basic Allocation

```c
func int main() {
    OwnedPtr<int> values = alloc<int>(4);

    if (values != nulo) {
        // Allocated memory is uninitialized! Write before reading.
        values[0] = 13;
        values[1] = 27;

        int first = values[0];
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

`alloc<int>(4)` allocates four `int` elements, not four bytes. Its result has type `OwnedPtr<int>` because allocation can fail. Inside `if (values != nulo)`, the compiler narrows the owner to a non-null value.

::: info
- **Specify the element type.** Supported element types are `byte`, `small`, `int`, `long`, `float`, `double`, and `bool`/`boolean`. But `string` and pointer element types are not supported.
- **`OwnedPtr<string>` is allowed.** This restriction applies only to `alloc<string>(...)`; string owners can be returned by library functions such as `concat`.
- **Store the result directly in an `OwnedPtr<T>` variable.** An allocation result cannot be discarded or nested in another call.
::: 


::: warning
If calculating `count * sizeof(T)` would overflow, or if the allocator cannot provide the requested memory, `alloc` returns `nulo`. In all cases, check the result before dereferencing it.
:::



## Buffer Capacity and `reserve`

`capacity(owner)` returns the number of elements currently allocated for an `OwnedPtr<T>`. `reserve(owner, count)` ensures that the buffer can hold at least `count` elements and returns `true` on success:

```c
func int main() {
    OwnedPtr<int> values = alloc<int>(2);
    if (values == nulo) {
        return 1;
    }

    values[0] = 10;
    values[1] = 20;

    if (!reserve(values, 4)) {
        return 2;
    }
    values[2] = 30;

    free(values);
    return 0;
}
```

The requested count is a capacity, not a logical length. `reserve` does not add elements or initialize newly allocated space, so write an element before reading it and track the number of used elements separately if needed. If the current capacity is already large enough, the call succeeds without shrinking or moving the buffer. A negative count, size overflow, or failed allocation returns `false`; on failure, the existing owner and its contents remain valid. Calling `reserve` on an empty owner with a positive count attempts to allocate a buffer.

## Releasing Memory

- `free` accepts only an `OwnedPtr<T>` variable, or the literal `nulo`.
- Release an allocation exactly once. After `free(values)`, do not use `values`. The compiler reports use of a released allocation handle.
- After freeing a handle, you may assign a new, direct result of `alloc<T>(...)` to the same variable.
- A still-live owner is released automatically when its lexical scope ends. Use `free` to release it earlier.

::: info
 `free(nulo)` is a **safe no-op**. It is valid to call free even when an allocation failed and the variable contains nulo.
::: 


```c
func int main() {
    OwnedPtr<int> values = alloc<int>(4);
    if (values == nulo) {
        return 1;
    }
    values[0] = 7;
    free(values);

    values = alloc<int>(8);
    if (values == nulo) {
        return 2;
    }
    values[0] = 9;
    free(values);
    return 0;
}
```


## Allocation Handles and Ownership

`OwnedPtr<T>` represents exclusive ownership of memory created by `alloc` or transferred from a C function. Ordinary `Ptr<T>` and `NuloPtr<T>` do not carry ownership and cannot be passed to `free`.

An `OwnedPtr<T>` cannot be copied. Transfer it explicitly with `move(owner)` when passing it to a Glue function or returning it:

```c
func consume(OwnedPtr<int> values) {
    // The parameter owns the allocation for this function's scope.
}

func OwnedPtr<int> makeValues() {
    OwnedPtr<int> values = alloc<int>(2);
    if (values != nulo) {
        values[0] = 13;
    }
    return move(values);
}

func int main() {
    OwnedPtr<int> values = makeValues();
    consume(move(values));
    return 0;
}
```

After `move(owner)`, the source is invalid and cannot be read, moved again, or freed. A function parameter of type `OwnedPtr<T>` becomes the new owner. The function may free it, return it with `move`, or pass it onward with `move`.

The compiler emits a `free` for each still-live owner when its lexical scope ends, including function parameters and locals. An explicit `free(owner)` clears the handle, so scope-exit cleanup is then a harmless no-op. Returning an owner evaluates the return value first and then cleans up other owners in the function's active scopes. Use `return move(owner)` to preserve the returned allocation.

An owner-producing function may return `nulo("reason")` when it has no allocation to transfer. Read that reason with `getReason(owner)`; this does not consume the owner, and the reason is preserved by `move`:

```c
func OwnedPtr<int> noValues() {
    return nulo("allocation was not attempted");
}

func int main() {
    OwnedPtr<int> original = noValues();
    OwnedPtr<int> values = move(original);
    shout(getReason(values));
    return 0;
}
```

## Returning an Owner from C

An `externo` function may return `OwnedPtr<T>`. Glue lowers it to `void` in the C ABI and adds three hidden output parameters rather than returning its internal aggregate by value: `T **out_data`, `size_t *out_capacity`, and `const char **out_reason`. Capacity is measured in elements, not bytes:

```c
externo func OwnedPtr<int> createValues();

func int main() {
    OwnedPtr<int> values = createValues();
    if (values == nulo) {
        return 1;
    }

    int first = values[0];
    free(values);
    if (first == 42) {
        return 0;
    }
    return 2;
}
```

The matching C function has this shape:

```c
#include <stddef.h>
#include <stdlib.h>

void createValues(int **out_data, size_t *out_capacity, const char **out_reason) {
    int *data = malloc(2 * sizeof(*data));
    if (data == NULL) {
        *out_data = NULL;
        *out_capacity = 0;
        *out_reason = "allocation failed in C";
        return;
    }

    data[0] = 42;
    data[1] = 7;
    *out_data = data;
    *out_capacity = 2; /* Number of int elements, not bytes. */
    *out_reason = "created by C";
}
```

The returned pointer, capacity, and reason become one Glue `OwnedPtr<int>`. Read the reason with `getReason(owner)`. Return `NULL` with capacity `0` to represent `nulo`; setting `*out_reason` still lets the empty owner carry a reason. If `*out_reason` is `NULL`, Glue uses an empty string. The reason must point to a null-terminated string that remains valid while the Glue owner may be used. For functions with ordinary C parameters, Glue places all three hidden output pointers before those declared parameters. The returned allocation must be compatible with C `free`, because Glue's `free` and scope-exit cleanup use that allocator.

The reason is not passed to C when an `OwnedPtr<T>` is passed as a function parameter; that parameter is still expanded to `(T *, size_t)`.

## Passing an Owner to C

An `externo` function may also accept `OwnedPtr<T>`. Pass a live owner with `move(owner)` so the transfer is explicit:

```c
externo func int consume_values(OwnedPtr<int> values);

func int main() {
    OwnedPtr<int> values = alloc<int>(2);
    if (values != nulo) {
        values[0] = 13;
        values[1] = 27;

        return consume_values(move(values));
    }
    return 1;
}
```

The matching C function receives two ordinary parameters for this owner, the element pointer and its capacity in elements:

```c
#include <stddef.h>
#include <stdlib.h>

int consume_values(int *values, size_t capacity) {
    if (values == NULL) {
        return capacity == 0 ? 0 : 1;
    }

    int result = capacity == 2 && values[0] == 13 && values[1] == 27 ? 0 : 1;
    free(values);
    return result;
}
```

After the call, the C function owns the allocation: it must free it or transfer it onward, and Glue will not release the moved-from variable during scope cleanup. Passing a live owner without `move(owner)` is rejected. Passing `nulo` is allowed and becomes `NULL, 0`. The owner reason is not part of the parameters passed to C; if C returns an `OwnedPtr<T>`, it can provide a reason through the hidden `out_reason` slot.

For example, this Glue declaration:

```c
externo func OwnedPtr<int> transform(OwnedPtr<int> input, int flags);
```

has this C ABI shape:

```c
void transform(int **out_data, size_t *out_capacity, const char **out_reason,
               int *input, size_t input_capacity, int flags);
```

The three hidden return slots come first. Declared parameters then follow in order, with each `OwnedPtr<T>` expanded in place to `(T *, size_t)`; ordinary parameters keep their declared C representation.

::: warning
 `OwnedPtr<T>` stores its allocation capacity in elements, and `owner[index]` checks the index against that capacity at runtime. This check does not cover pointer arithmetic such as `*(owner + index)`, or ordinary `Ptr<T>`/`NuloPtr<T>` values, which do not carry capacity metadata. Keep the original owner handle for `free` and use indexed access when you need the bounds check.
::: 


See [Pointers](pointers.md) for ordinary and nullable pointers, dereferencing, and pointer arithmetic.