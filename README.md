# Installation and Launch Instructions

The program is built from a single file, `maze_game.cpp`, using any standard C++17 compiler. A `Makefile` is included for convenient one-command compilation.

---

# Build

## Windows

* Install **MinGW-w64** (for example via WinLibs) or **MSYS2**.
* In a terminal (`cmd`, PowerShell, or MSYS), run:

```bash
g++ -std=c++17 -O2 -o maze_game.exe maze_game.cpp
```

* Or simply use:

```bash
mingw32-make
```

(if GNU Make is installed).

---

## Linux

* Install the compiler and Make utility:

### Ubuntu / Debian

```bash
apt install g++ make
```

### Fedora

```bash
dnf install gcc-c++ make
```

### ALT Linux

```bash
apt-get install gcc-c++ make
```

### Arch Linux

```bash
pacman -S gcc make
```

* Compile the program:

```bash
g++ -std=c++17 -O2 -o maze_game maze_game.cpp
```

* Or use:

```bash
make
```

---

## macOS

* Install Xcode Command Line Tools:

```bash
xcode-select --install
```

* Compile the program:

```bash
g++ -std=c++17 -O2 -o maze_game maze_game.cpp
```

* Or use:

```bash
make
```

---

# Launch

* **Windows**

```bash
maze_game.exe
```

or with a custom maze size:

```bash
maze_game.exe 20 40
```

* **Linux / macOS**

```bash
./maze_game
```

or:

```bash
./maze_game 20 40
```

If the program is launched without arguments, it will ask for the maze size. You can enter `"rows columns"` or simply press `Enter` to use the default size `12×22`.

---

# Controls in Build Mode

* **Arrow Keys** — move the cursor around the maze.
* **SPACE** — place or remove a wall under the cursor.
* **S / E** — set the start / exit point at the cursor position.
* **ENTER** — start the wave pathfinding algorithm.
* **C** — clear only the walls (borders remain).
* **R** — fully reset the maze.
* **K / L** — save / load the maze (`maze.txt`).
* **1, 2, 3, 4** — load one of the built-in examples (`open`, `zigzag`, `spiral`, `rooms`).
* **Q** — quit the program.

---

# Controls in Solve Mode (Animation)

* **+ / -** — speed up / slow down the animation.
* **SPACE** — pause and switch to step-by-step mode
  (pressing `SPACE` again shows the next frame).
* **A** — resume automatic animation from step-by-step mode.
* **R** — return to maze editing mode.
* **Q** — quit the program.
