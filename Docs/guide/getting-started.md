# Getting Started with Glue

Glue is a small, statically typed programming language. It compiles programs into native executables with LLVM.

This guide explains how to build the Glue compiler from source and compile your first program. If you have a ready to use package, follow [Run a Prebuilt Glue Package](/guide/precompiled-binaries).


## What You Need to Build Glue

To build the compiler from source, install:

- A C++20 compiler. Supported options include GCC 11 or later, Clang 13 or later, and MSVC 2019 or 2022.
- CMake 3.20 or later.
- LLVM 22 and Clang, including their development files.

:::info 
Visual Studio Code is optional. You can use it to edit Glue files with our language extension.
[Glue Lang Support Extension](https://github.com/Glueeeeed/Glue-VsCode/releases)
::: 

::: warning
LLVM 22 is required for all features and optimizations in Glue.
Versions newer than 22 may be incompatible because LLVM drastically changes its API with each new version.
:::


## Install Build Dependencies

::: code-group

```bash [macOS]
# Install LLVM 22 and CMake via Homebrew
brew install llvm@22 cmake

# CMake will automatically locate Homebrew LLVM using brew --prefix llvm@22
```

```bash [Linux (Ubuntu / Debian)]
# Install build tools, CMake, and LLVM/Clang 22
sudo apt update
sudo apt install -y build-essential cmake llvm-22-dev clang-22 libclang-22-dev
```

```bash [Linux (Fedora / RHEL)]
# Install build tools, CMake, and LLVM/Clang 22
sudo dnf install -y gcc-c++ cmake llvm22-devel clang22
```

```bash [Linux (Arch Linux)]
# Arch Linux natively tracks latest stable LLVM.
# To pin version 22, install it from AUR (e.g. using yay):
yay -S --needed base-devel cmake llvm22 clang22
```

```powershell [Windows]
# Instead of package managers, download the files directly to ensure all required components are included:

# 1. Go to the official LLVM releases page (https://github.com/llvm/llvm-project/releases/tag/llvmorg-22.1.8) and download the archive for version 22.1.8.

# 2. Extract the downloaded archive and move its entire contents to `C:\Program Files\LLVM`.

# Ensure Visual Studio with "Desktop development with C++" is installed.

# If LLVM is not in standard paths, set LLVM_DIR environment variable:

$env:LLVM_DIR = "C:\Program Files\LLVM\lib\cmake\llvm"
```

:::


## Building the Compiler

Clone the repository, then use CMake to build the compiler:

::: code-group

```bash [Linux / macOS]
mkdir build && cd build
cmake ..
cmake --build .
```

```powershell [Windows (PowerShell / CMD)]
mkdir build
cd build
cmake ..
cmake --build . --config Release
```

:::


::: info
 **Troubleshooting: LNK1181 Error (Windows)**

*If you encounter a linker error stating that it cannot open `diaguids.lib` at a specific Visual Studio path `(for example: C:\Program Files\Microsoft Visual Studio\2022\Enterprise\DIA SDK\lib\amd64\diaguids.lib)`, apply the following fix:*


**Locate the File:** *Search your current Visual Studio installation directory to find the actual location of the `diaguids.lib` file.*


**Recreate the Path:** *Manually create the missing folder structure* `(C:\Program Files\Microsoft Visual Studio\2022\Enterprise\DIA SDK\lib\amd64\)` *exactly as shown in the error message, and copy the `diaguids.lib` file into that directory to satisfy the linker path.*

:::

After the build succeeds, find the `glue` executable in the build directory. On Windows, its name is `glue.exe`.


## Your First Glue Program

Create a file named `main.glue` with this program:

```c
func int main() {
    shout("Hello from Glue!");
    return 0;
}
```

### Compiling and Running

Pass the source file to the compiler:

::: code-group

```bash [Linux / macOS]
./glue main.glue
```

```powershell [Windows]
.\glue.exe main.glue
```
:::
