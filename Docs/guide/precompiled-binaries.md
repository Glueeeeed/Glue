# Run a Prebuilt Glue Package

Use this guide if you downloaded a ready to use Glue package. You do not need to build the Glue compiler or install LLVM separately. You will need the system development tools that Glue uses to link your program.

Download the package for your operating system from the [Glue releases page](https://github.com/Glueeeeed/Glue/releases).

## Linux

### Install the system linker tools

The package includes Glue and Clang. Your system still needs the C development libraries used to create native programs.

On Ubuntu or Debian, run:

```bash
sudo apt update
sudo apt install build-essential
```

On Fedora, run:

```bash
sudo dnf install gcc glibc-devel
```

### Extract the package and prepare the terminal

The following commands assume the archive is in `~/Downloads`. Change the archive name if your download uses a different name.

```bash
tar -xJf ~/Downloads/glue-linux-x86_64.tar.xz -C ~/Downloads
cd ~/Downloads/glue-linux-x86_64/bin
export PATH="$PWD/../toolchain/llvm-22/bin:$PATH"
export LD_LIBRARY_PATH="$PWD/../toolchain/llvm-22/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
```

Check that the terminal finds the Clang included with Glue:

```bash
command -v clang
clang --version
```

The path printed by `command -v clang` should point inside the extracted Glue package.

### Run a program

From the package's `bin` directory, run:

```bash
./glue /path/to/main.glue --run
```

Replace `/path/to/main.glue` with the location of your source file. The `--run` option compiles the file and starts the program.

### Keep the toolchain ready in new terminals

To avoid setting the paths again, add these lines to `~/.bashrc`. Set `GLUE_PACKAGE` to the directory where you extracted the package.

```bash
export GLUE_PACKAGE="$HOME/Downloads/glue-linux-x86_64"
export PATH="$GLUE_PACKAGE/toolchain/llvm-22/bin:$PATH"
export LD_LIBRARY_PATH="$GLUE_PACKAGE/toolchain/llvm-22/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
```

Save the file, reload it, and move to the package's `bin` directory:

```bash
source ~/.bashrc
cd "$GLUE_PACKAGE/bin"
```

## Windows

Download the Windows x86_64 package from the [releases page](https://github.com/Glueeeeed/Glue/releases). If it is a `.tar.xz` archive, use 7-Zip to extract it twice, first the `.xz` file and then the resulting `.tar` file.

### Install a Windows C++ toolchain

Glue includes Clang, but creating a native program also needs the Windows SDK, a linker, and C/C++ runtime libraries. Choose one of these options:

- **Visual Studio:** Install Visual Studio or Visual Studio Build Tools with the **Desktop development with C++** workload and a Windows 10 or Windows 11 SDK. Start an **x64 Native Tools Command Prompt** or **Developer PowerShell for Visual Studio** before using Glue.
- **MinGW:** Install an x64 MinGW-w64 toolchain and add its `bin` directory to `PATH`. If Clang cannot find the MinGW libraries or linker, use the Visual Studio option.

### Prepare the terminal

Open PowerShell in the extracted package's `bin` directory. Update the path if you chose a different download or extraction location.

```powershell
cd "$HOME\Downloads\glue-windows-x86_64\bin"
$llvmBin = (Resolve-Path ..\toolchain\llvm-22\bin).Path
$env:PATH = "$llvmBin;$env:PATH"
Get-Command clang
clang --version
```

`Get-Command clang` should point to `clang.exe` inside the Glue package. On Windows, `PATH` also helps Clang find its DLL files.

### Run a program

From the package's `bin` directory, run:

```powershell
.\glue.exe C:\path\to\main.glue --run
```

Replace `C:\path\to\main.glue` with the location of your source file. Keep using the Visual Studio developer terminal when you use its linker and Windows SDK.

### Keep Clang ready in new terminals

Add the full path to `toolchain\llvm-22\bin` to your user `Path` environment variable. Open a new terminal after saving the change. If you use MinGW, add its `bin` directory to `Path` as well.

## If Windows blocks the program

First confirm that the package came from the official releases page. Check its checksum if one is provided. If Windows Smart App Control still blocks Glue, read Microsoft's [Smart App Control FAQ](https://support.microsoft.com/en-us/windows/security/threat-malware-protection/smart-app-control-frequently-asked-questions) before changing any security setting. Turning Smart App Control off reduces protection for other applications too.