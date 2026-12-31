# C Interoperability

This page describes how Glue values cross the boundary to native C functions declared with `externo`. The C declarations must match the Glue declarations and the platform calling convention. Use fixed width C types when a numeric width matters.

An external function keeps the name written in its Glue declaration. For example, `externo func int nativeDouble(int value)` refers to a C function named `nativeDouble`. The C implementation must be provided when linking the program. External functions require native compilation and do not work with `--jit`.

A Glue function declared without a result type corresponds to a C function returning `void`.

## Direct values

### Numbers and booleans

Glue `byte` corresponds to C `int8_t`. Glue `small` corresponds to `int16_t`. Glue `int` corresponds to `int32_t`. Glue `long` corresponds to `int64_t`. Glue `float` and `double` correspond to C `float` and `double`.

Glue `bool` and its alias `boolean` correspond to C `bool` from `<stdbool.h>`. Glue does not support nullable boolean values.

### Strings

Glue `string` is a pointer to a null terminated character sequence. Use `const char *` in C when the function only reads the string. A string passed from Glue is borrowed, so C must not free it. A string returned from C must remain valid while Glue may use it.

### Ordinary pointers

`Ptr<T>` crosses the boundary as a direct C pointer to `T`. The C type for `T` follows the mappings above. For example, `Ptr<int>` is `int32_t *`, and `Ptr<float>` is `float *`.

`Ptr<string>` is `char **` because it points to a Glue variable whose value is a string pointer. `Ptr<Ptr<int>>` is `int32_t **`. Each additional pointer level adds one `*` to the corresponding C type.

Glue treats `Ptr<T>` as non nullable. It does not track the pointed memory ownership, lifetime, or bounds. The C function and its caller must agree on how long the address remains valid.

## Nullable values

Glue represents a nullable value such as `int?` with a pointer to a C structure. It does not pass the structure by value. The structure has a `uint8_t has_value` field, a `value` field with the C type of the underlying Glue value, and a `const char *reason` field.

For `int?`, the structure is:

```c
#include <stdint.h>

typedef struct {
    uint8_t has_value;
    int32_t value;
    const char *reason;
} GlueNullableInt;
```

The `value` field uses the matching type for the nullable base type. Use `int8_t` for `byte`, `int16_t` for `small`, `int32_t` for `int`, `int64_t` for `long`, `float` for `float`, `double` for `double`, and `const char *` for `string`. Boolean nullability is not supported.

For example, C receives a nullable parameter through a pointer to that structure:

```c
void inspect_number(const GlueNullableInt *number);
```

The matching Glue declaration is `externo func void inspect_number(int? number)`. Set `has_value` to `0` for `nulo` and to `1` when `value` is present. `reason` is a null terminated string. A null `reason` is treated as an empty string. Any non null reason or string pointer must remain valid while Glue uses it.

A nullable result uses the same structure as its first hidden C parameter. The C function must fill in all fields:

```c
externo func int? find_number(int key);
```

```c
void find_number(GlueNullableInt *result, int32_t key) {
    result->has_value = key != 0;
    result->value = key;
    result->reason = "";
}
```

### Nullable pointers

`NuloPtr<T>` is a nullable pointer. It uses the same three field structure, with `void *value` because the stored address can point to any supported element type:

```c
#include <stdint.h>

typedef struct {
    uint8_t has_value;
    void *value;
    const char *reason;
} GlueNullablePtr;
```

For `NuloPtr<int>`, cast `value` to `int32_t *` before dereferencing it. For `NuloPtr<string>`, the address points to a Glue string variable, so cast `value` to `char **`. Check `has_value` before using the address.

`NuloPtr<T>` and `Ptr<T>?` describe the same nullable pointer representation. The `value` field of `string?` is the string data pointer itself. The `value` field of `NuloPtr<string>` points to a variable that stores a string pointer.

## Owned pointers

`OwnedPtr<T>` crosses the C boundary through a pointer to a four field structure. The fields are `uint8_t has_value`, a pointer named `value`, `const char *reason`, and `size_t capacity`. Include `<stdint.h>` and `<stddef.h>` for these field types.

For `OwnedPtr<int>`, the C structure is:

```c
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint8_t has_value;
    int32_t *value;
    const char *reason;
    size_t capacity;
} GlueOwnedInt;
```

For ordinary element types, `value` is a pointer to the C representation of `T`. For example, `OwnedPtr<float>` uses `float *value`, and `OwnedPtr<Ptr<int>>` uses `int32_t **value`. `OwnedPtr<string>` represents an owned text buffer and uses `char *value`.

The `capacity` field counts Glue elements, not bytes. A null owner uses `has_value` set to `0` and capacity `0`. A present owner uses `has_value` set to `1`, a valid data pointer, and the number of available elements. The reason is a borrowed null terminated string. If it is null, Glue uses an empty string.

### Returning an owner

A C function that returns `OwnedPtr<T>` has a `void` return type. Glue adds a pointer to the result structure as the first C parameter, before the parameters declared in Glue. The C function must initialize every field of that structure.

```c
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

void create_values(GlueOwnedInt *result) {
    result->has_value = 0;
    result->value = NULL;
    result->reason = "allocation failed in C";
    result->capacity = 0;

    int32_t *data = malloc(2 * sizeof(*data));
    if (data == NULL) {
        return;
    }

    data[0] = 42;
    data[1] = 7;
    result->has_value = 1;
    result->value = data;
    result->reason = "created by C";
    result->capacity = 2;
}
```

The matching Glue declaration is `externo func OwnedPtr<int> create_values()`. The memory returned in `value` must be compatible with C `free`, since Glue releases an untransferred owner with that allocator.

### Passing an owner

An `OwnedPtr<T>` parameter is passed as one pointer to its structure. Transfer the owner from Glue with `move(owner)`. After the call, C owns the allocation and must free it or transfer it onward. Glue will not free the moved owner.

```c
#include <stdint.h>
#include <stdlib.h>

int32_t consume_values(const GlueOwnedInt *values) {
    if (!values->has_value || values->value == NULL) {
        return 0;
    }

    int32_t result = values->capacity == 2 && values->value[0] == 13 && values->value[1] == 27 ? 0 : 1;
    free(values->value);
    return result;
}
```

The matching Glue declaration is `externo func int consume_values(OwnedPtr<int> values)`. C may read the owner fields through the structure pointer. The structure is temporary, so copy any field that must outlive the call. The allocation itself remains valid after the call until C frees it or returns ownership through another compatible function.

## Function parameters and results

Ordinary values and ordinary `Ptr<T>` values use their direct C representation. Nullable parameters and `OwnedPtr<T>` parameters use a pointer to the corresponding structure. Parameters remain in their declared order.

An ordinary non nullable result uses its direct C return type. A nullable result or an `OwnedPtr<T>` result uses `void` and a hidden pointer to its result structure as the first C parameter. Declared parameters follow that hidden parameter in their original order.

For example, the Glue declaration below:

```c
externo func OwnedPtr<int> transform(OwnedPtr<int> input, int flags);
```

has this C signature:

```c
void transform(GlueOwnedInt *result, const GlueOwnedInt *input, int32_t flags);
```

The C and Glue declarations must use matching structure fields and matching C types. Do not pack the structures or reorder their fields. The structure layout follows the target platform C rules, and `size_t` follows the target platform pointer width.