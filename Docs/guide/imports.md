# Importing Glue Files

Use an `import` statement at the top level to include functions from another Glue source file:

```c
import core;

func int main() {
    shout(toInt("5"));
    return 0;
}
```

An import uses a module name, not a file path or extension. For `import math;`, the compiler looks for `math.glue` in the project's `libs` directory:

```text
project/
├── libs/
│   └── math.glue
└── src/
    └── main.glue
```

All Glue files you import must be placed directly in `libs`. Imports can also be used inside library files to include their dependencies. The compiler loads the imported files and their transitive imports as part of the compilation.

For example, import the standard `core` library with `import core;`; this resolves to `libs/core.glue`. See [Core Library](/guide/core-library) for the functions it provides.