# Conditions and Loops

Use `if` and `else` to choose which instructions run. Use `while` to repeat instructions while a condition is true.


## The `if` / `else` Statement

An `if` statement checks a condition and runs one block when it is true. An optional `else` block runs when the condition is false:

```c
func int main() {
    int score = 85;

    if (score >= 50) {
        shout("Passed the exam!");
    } else {
        shout("Failed the exam.");
    }

    return 0;
}
```


## The `while` Loop

The `while` loop repeats its block as long as the condition is true:

```c
func int main() {
    int i = 0;

    while (i < 5) {
        shout("Current index: ", i);
        i = i + 1;
    }

    return 0;
}
```


## Operators and Their Order

Glue supports these math, comparison, and logic operators:

- **Arithmetic**: `+`, `-`, `*`, `/`
- **Comparison**: `==`, `!=`, `<`, `<=`, `>`, `>=`
- **Logical**: `!`, `&&`, `||`
- **Grouping**: Parentheses `(` `)`

### Operator Precedence
Glue evaluates these operators in this order:
1. Literals, identifiers, and parenthesized expressions `( ... )`
2. Multiplicative: `*`, `/`
3. Additive: `+`, `-`
4. Relational / Comparison: `==`, `!=`, `<`, `<=`, `>`, `>=`
5. Logical AND: `&&`
6. Logical OR: `||`

::: tip Automatic Type Promotion
When an operation combines different number types, Glue uses the wider type for the result.

For the complete type promotion table and additional examples, see [Types & Mutability Type Promotion](/guide/syntax-and-types#type-promotion).
:::

