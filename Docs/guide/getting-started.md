# Getting Started with Glue

Welcome to **Glue** a minimalist, statically typed procedural programming language that compiles directly to native binaries via LLVM.

This guide walks you through installing dependencies, building the Glue compiler from source, and compiling your first program on **Linux**, **macOS**, and **Windows**.

## Download Precompiled Binaries

The precompiled release archives bundle the Glue compiler and LLVM/Clang toolchain. You do not need to install LLVM separately, but the system linker, SDK, and C/C++ development libraries are still required to produce native programs.

[Download Glue Compiler (v0.0.3)](https://github.com/Glueeeeed/Glue/releases/tag/v0.0.3)

::: info Runtime & Linker Prerequisites
Linking native binaries requires **`clang`** from the toolchain included in the compiler package, along with standard system development libraries for your host platform:
- **Bundled Toolchain:** Use **`clang`** provided inside the compiler package's toolchain to link compiled object files into final executables (rather than relying solely on an unconfigured external linker).
- **Windows:** Install Visual Studio Build Tools with the **Desktop development with C++** workload, or an x64 MinGW-w64 toolchain, so the Windows SDK, linker, and C/C++ runtime/development libraries are available.
- **Linux:** Ensure **GCC** and the standard C library development headers (**`glibc`** / `libc6-dev`) are available on your system so `clang` can resolve system symbols and startup routines.
:::


## Using the Precompiled Linux Binary

These steps are for the prebuilt release package; you do not need to build Glue or install LLVM separately. Download the Linux x86_64 archive from the [release page](https://github.com/Glueeeeed/Glue/releases/tag/v0.0.3), then extract it. The commands below assume the archive is in `~/Downloads`:

### Prerequisites

The package includes Glue and LLVM/Clang, but compiling a native program still needs your system's C toolchain and C library development files. For example, on Fedora install `gcc` and `glibc-devel`:

```bash
sudo dnf install gcc glibc-devel
```

On Ubuntu or Debian, install the equivalent toolchain and development files:

```bash
sudo apt update
sudo apt install build-essential
```

### Go to the package's `bin` directory

Extract the archive and run Glue from the package's `bin` directory:

```bash
tar -xJf ~/Downloads/glue-linux-x86_64.tar.xz -C ~/Downloads
cd ~/Downloads/glue-linux-x86_64/bin
```

Change `~/Downloads` and the archive name if you saved the release elsewhere.

### Configure the bundled toolchain

In the same terminal, add the bundled Clang and its shared libraries to the environment:

```bash
export PATH="$PWD/../toolchain/llvm-22/bin:$PATH"
export LD_LIBRARY_PATH="$PWD/../toolchain/llvm-22/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
command -v clang
clang --version
```

The `command -v clang` result should point inside the extracted Glue package.

### Run a Glue program

```bash
./glue main.glue --run
```

If you need to hide known non-fatal system-library warnings, you can redirect standard error:

```bash
./glue main.glue --run 2>/dev/null
```

This also hides actual errors written to standard error, so use it only when diagnosing output is not needed.

### Optional: persist the Bash configuration

To avoid entering the exports in every terminal, add them to `~/.bashrc`. Use the absolute path where you extracted the package:

```bash
export GLUE_PACKAGE="$HOME/Downloads/glue-linux-x86_64"
export PATH="$GLUE_PACKAGE/toolchain/llvm-22/bin:$PATH"
export LD_LIBRARY_PATH="$GLUE_PACKAGE/toolchain/llvm-22/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
```

Save the file, then reload it and start Glue from the package's `bin` directory:

```bash
source ~/.bashrc
cd "$GLUE_PACKAGE/bin"
```

## Using the Precompiled Windows Binary

These steps are for the prebuilt Windows x86_64 release package. Download it from the [release page](https://github.com/Glueeeeed/Glue/releases/tag/v0.0.3) and extract the `.tar.xz` archive with 7-Zip (extract the `.xz`, then extract the resulting `.tar`). You should end up with a `glue-windows-x86_64` package folder.

### Prerequisites

The package includes Glue and Clang, but native linking still needs Windows C/C++ development libraries, a linker, and the Windows SDK. Choose one of these toolchains:

- **Visual Studio (recommended):** Install Visual Studio Build Tools or Visual Studio with the **Desktop development with C++** workload and a Windows 10/11 SDK. Open an **x64 Native Tools Command Prompt** or **Developer PowerShell for Visual Studio** before running Glue so the linker and SDK environment is configured.
- **MinGW:** Install an x64 MinGW-w64 toolchain that provides the C/C++ compiler, runtime libraries, and linker. Add its `bin` directory to `PATH` as well. If Clang cannot find the MinGW libraries or linker, use the Visual Studio toolchain above.

### Go to the package's `bin` directory

In PowerShell, change to `bin` inside the extracted package. Adjust the path if you extracted the archive elsewhere:

```powershell
cd "$HOME\Downloads\glue-windows-x86_64\bin"
```

### Configure the bundled toolchain

Add the package's bundled Clang directory to `PATH` for this PowerShell session, then verify that the bundled compiler is found:

```powershell
$llvmBin = (Resolve-Path ..\toolchain\llvm-22\bin).Path
$env:PATH = "$llvmBin;$env:PATH"
Get-Command clang
clang --version
```

`Get-Command clang` should resolve to `clang.exe` inside the extracted Glue package. Windows uses `PATH` both to find Clang and to locate its DLL dependencies; there is no `LD_LIBRARY_PATH` setting on Windows.

### Run a Glue program

```powershell
.\glue.exe main.glue --run
```

### Optional: persist the Clang path

To make the bundled Clang available in new terminals, add the **absolute** path to `toolchain\llvm-22\bin` to your user `Path`:

1. Open **Edit environment variables for your account** from the Start menu.
2. Select the user `Path`, choose **Edit** → **New**, and enter a path such as `C:\Users\YourName\Downloads\glue-windows-x86_64\toolchain\llvm-22\bin`.
3. If you use MinGW, add its x64 `bin` directory as another user `Path` entry.
4. Save the changes and open a new terminal. Continue to use the Visual Studio developer terminal when using the MSVC linker and Windows SDK.

### If Windows Smart App Control blocks Glue

First make sure the archive came from the official release page and verify checksum. If Windows Security still specifically blocks `glue.exe`. Open **Windows Security -> App & browser control -> Smart App Control settings** and set it to **Off**. Check Microsoft's [Smart App Control FAQ](https://support.microsoft.com/en-us/windows/security/threat-malware-protection/smart-app-control-frequently-asked-questions) for current behavior on your Windows version before changing the setting.


::: info 
 Turning it off **Windows Smart App Control** lowers protection for other untrusted applications too.
:::

## System Requirements To Build From Sources

To build the Glue compiler, ensure you have the following installed on your machine:
- **C++ Compiler**: Supporting `C++20` standard (GCC 11+, Clang 13+, or MSVC 2019/2022)
- **CMake**: Version `3.20` or higher
- **LLVM & Clang**: Developer libraries, headers, and `clang` (LLVM 22 required)
- **Visual Studio Code (Optional)**: `1.75` or higher

:::info 
Visual Studio Code is not required to build Glue, but it is recommended for editing Glue source code, you can download our official extension for Syntax Highlighting and Code Completion from GitHub.
[Glue Lang Support Extension](https://github.com/Glueeeeed/Glue-VsCode/releases/tag/v0.0.6)
::: 

::: warning
LLVM 22 is required for all features and optimizations in Glue.
Versions newer than 22 may be incompatible because LLVM drastically changes its API with each new version.
:::


## Installing Dependencies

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

Clone the repository and compile the project using CMake across any platform:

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

Upon a successful build, the `glue` (or `glue.exe` on Windows) compiler executable will be available in your build directory.


## Your First Glue Program

Create a source file named `main.glue`:

```c
func int main() {
    shout("Hello from Glue!");
    return 0;
}
```

### Compiling and Running

Invoke the compiler by passing your source file:

::: code-group

```bash [Linux / macOS]
./glue main.glue
```

```powershell [Windows]
.\glue.exe main.glue
```
:::
