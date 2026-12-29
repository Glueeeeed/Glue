# Importing Glue Files

Use `import` near the top of a file when you want to use functions from another Glue file:

```c
import core;

func int main() {
    shout(toInt("5"));
    return 0;
}
```

Write the module name after `import`. Do not include the path or file extension. For `import math;`, Glue looks for `math.glue` in the project's `libs` directory:

```text
project/
├── libs/
│   └── math.glue
└── src/
    └── main.glue
```

Put every imported Glue file directly in `libs`. A library file can also import other files it needs. Glue loads those files as part of the same compilation.

For example, `import core;` loads the standard library from `libs/core.glue`. See [Core Library](/guide/core-library) to learn what it provides.