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

The operand of `&` must be a mutable value of a supported type. You cannot take the address of a literal, a calculated value, or a `const` variable. Pointer types must match exactly. For example, you cannot assign `Ptr<float>` to `Ptr<int>`.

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

Function overloading cannot distinguish functions by nullability alone. For example, you cannot overload `func` with `int` and `int?` parameters, or with `Ptr<int>` and `NuloPtr<int>` parameters. Use different function names or another parameter type to tell them apart.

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

An `externo` function can accept a `Ptr<T>` directly as a C pointer. A nullable pointer such as `NuloPtr<T>` uses a C structure instead. Glue does not track pointer ownership, lifetime, or bounds. See [C interoperability](c-abi.md) for the C type of each pointer, the nullable pointer structure, and parameter and return rules.

::: warning

`Ptr<T>` cannot be initialized with or assigned `nulo`. Pointers to `const` values are not supported yet. A pointer keeps its value type when you read through it or do pointer arithmetic. Offsets count elements of `T`, not bytes.

Pointers do not extend the lifetime of the values they refer to. Do not use a pointer after its variable has gone out of scope, and do not return a pointer to a local variable. Pointer arithmetic and dereferencing also do not have the array bounds checks provided by ordinary array indexing. A pointer may point one element past the end of an array, but it must not be dereferenced there. Subtracting pointers is only valid when they refer to the same array (or its one-past-the-end position).

:::