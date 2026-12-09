# Pointers

Glue supports non-nullable pointers through the generic `Ptr<T>` type. `T` can be `byte`, `small`, `int`, `long`, `float`, `double`, `bool`/`boolean`, `string`, or another supported pointer type. A pointer stores the address of a value of type `T` and it must be initialized when declared.

## Getting an Address and Dereferencing

Use the address-of operator `&` to get the address of a mutable value or array element. Use the unary `*` operator to read or update the value at that address:

```c
int value = 10;
Ptr<int> pointer = &value;

int copy = *pointer; // Read the value: 10
*pointer = 20;       // Update value; value is now 20
```

The operand of `&` must be a mutable location of a supported value type. You cannot take the address of a literal, a computed value, or a `const` variable. Pointer types must match exactly; for example, `Ptr<float>` cannot be assigned to `Ptr<int>`.

Pointers can point to other pointers as well:

```c
int value = 10;
Ptr<int> pointer = &value;
Ptr<Ptr<int>> pointerToPointer = &pointer;

int copy = **pointerToPointer;
```

## Pointers to Array Elements

Take the address of an array element to traverse or update the array through a pointer:

```c
int[4] values = {10, 20, 30, 40};
Ptr<int> cursor = &values[0];

int first = *cursor;       // 10
cursor = cursor + 1;       // Move to values[1]
int second = *cursor;      // 20
*cursor = 25;              // Update values[1]
```

Pointer offsets count elements, not bytes. `pointer + count` and `count + pointer` move forward, while `pointer - count` moves backward. Subtracting two pointers returns a `long` distance in elements:

```c
int[4] values = {10, 20, 30, 40};
Ptr<int> start = &values[0];
Ptr<int> finish = &values[3];
long distance = finish - start; // 3
```

Pointers can also be compared for equality with `==` and `!=`.

## Nullable Pointers

Use `NuloPtr<T>` when a pointer may have no value. A nullable pointer can be initialized or assigned to `nulo`, and compared with `nulo` using `==` or `!=`:

```c
int value = 10;
NuloPtr<int> pointer = nulo;
pointer = &value;

if (pointer != nulo) {
    int copy = *pointer; // The null check narrows pointer to Ptr<int> here
}
```

Do not dereference a `NuloPtr<T>` before checking it. Dereference is only allowed after narrowing the pointer to a non-null value, for example with `if (pointer != nulo)`. The check protects against dereferencing `nulo`.

Function overloading cannot distinguish signatures based only on nullability. For example, you cannot overload `func` with `int` and `int?` parameters, or with `Ptr<int>` and `NuloPtr<int>` parameters; use different function names or another distinguishing parameter type instead.

## Passing and Returning Pointers

Pointers can be used as function parameters and return values. The type must match exactly:

```c
func int readPointer(Ptr<int> pointer) {
    return *pointer;
}

func Ptr<int> passThrough(Ptr<int> pointer) {
    return pointer;
}

func int main() {
    int value = 10;
    Ptr<int> pointer = &value;
    *pointer = 20;

    int[4] values = {10, 20, 30, 40};
    Ptr<int> cursor = &values[0];
    cursor = cursor + 1;
    *cursor = 25;

    Ptr<int> returned = passThrough(cursor);
    long distance = (cursor + 2) - cursor;

    if (readPointer(pointer) == 20 && values[1] == 25 &&
        *returned == 25 && returned == cursor && distance == 2) {
        return 0;
    } else {
        return 1;
    }
}
```

## Passing Pointers to External C Functions

An external function can accept a pointer parameter directly. The pointer is passed as an address using the platform C ABI; Glue does not add ownership, bounds, or nullability metadata. Declare the function in an imported Glue module and provide its matching C source:

```c
// In the Glue module:
externo func set_value(Ptr<int> value);

// In the matching C source:
#include <stdint.h>
void set_value(int32_t *value) {
    *value = 42;
}
```

For `Ptr<string>`, the C parameter is `char **`, because Glue strings are represented as `char *`; for `Ptr<Ptr<int>>`, use `int32_t **`. Use C types with matching width and representation for numeric values, such as `int8_t *`, `int16_t *`, `int32_t *`, and `int64_t *` for Glue's integer types.

### Passing Nullable Pointers to C

`NuloPtr<T>` crosses the C boundary as a pointer to a nullable-value structure, not as a raw `T *`. Define a matching structure in C and declare the Glue parameter with `NuloPtr<T>`:

```c
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint8_t has_value;
    void *value;
    const char *reason;
} GlueNullablePtr;

void inspect_pointer(const GlueNullablePtr *pointer) {
    if (pointer == NULL || !pointer->has_value) {
        return; // Glue value was nulo
    }

    int32_t *value = (int32_t *)pointer->value;
    *value = 42;
}
```

```c
externo func void inspect_pointer(NuloPtr<int> pointer);
```

Check `has_value` before using `value`. For `NuloPtr<int>`, `value` points to an `int32_t`; for `NuloPtr<string>`, it points to a Glue string variable, so cast it to `char **`. When `has_value` is nonzero, `value` must point to a valid object of the corresponding type.

A nullable pointer returned from C uses a hidden output parameter at the start of the C function's parameter list. Reuse the `GlueNullablePtr` definition above:

```c
void find_pointer(GlueNullablePtr *result, int32_t key) {
    static int32_t stored_value = 42;
    result->has_value = key == 0 ? 0 : 1;
    result->value = result->has_value ? &stored_value : NULL;
    result->reason = "";
}
```

```c
externo func NuloPtr<int> find_pointer(int key);
```

The returned payload must remain valid while Glue may use the pointer; do not return the address of a local C variable. See [Nullable values in C `externo` functions](null-safety.md#nullable-values-in-c-externo-functions) for the shared nullable structure and return-value convention.

::: warning Warning

`Ptr<T>` is non-nullable: it cannot be initialized with or assigned `nulo`. Pointers to `const` values are not supported yet. A pointer's pointee type is preserved for dereference and arithmetic; offsets count elements of `T`, not bytes.

Pointers do not extend the lifetime of the values they refer to. Do not use a pointer after its variable has gone out of scope, and do not return a pointer to a local variable. Pointer arithmetic and dereferencing also do not have the array bounds checks provided by ordinary array indexing. A pointer may point one element past the end of an array, but it must not be dereferenced there; subtracting pointers is only valid when they refer to the same array (or its one-past-the-end position).

:::