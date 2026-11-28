# apogui

apogui is a modern frontend for [equalizer apo](https://sourceforge.net/projects/equalizerapo/)

![the main window](docs/screenshots/main.png)

| find your headphones | about |
| --- | --- |
| ![picking a headphone eq from autoeq](docs/screenshots/headphones.png) | ![about window](docs/screenshots/about.png) |

## what you need

- windows 10 or 11
- [equalizer apo](https://sourceforge.net/projects/equalizerapo/) installed on your output device

## install

grab `ApoGUI-Setup.msi` from the [latest release](https://github.com/erorndev/apogui/releases/latest) for a normal install (start menu, uninstall from settings, no admin needed)

or since its portable, you can just download `ApoGUI.exe` and run it

### where is stuff

| what | where |
| --- | --- |
| user eq | `apogui.yaml` in apo's config folder |
| per-device eqs | `apogui-devices\` in the same folder |
| presets | `apogui-presets\` in the same folder |
| what apo reads | `apogui.txt` |
| app settings | `%APPDATA%\ApoGUI\settings.yaml` |

### command line

| option | what it does |
| --- | --- |
| `--tray` | start hidden in the tray |
| `--preset <name>` | apply a preset |

## keyboard

| key | action |
| --- | --- |
| tab, shift+tab | select the next or previous band |
| arrow keys | move the selected band (shift for fine steps) |
| page up, page down | change q |
| space | turn the selected band on or off |
| enter, f2 | type a value |
| insert, delete | add or remove a band |
| ctrl+z, ctrl+y | undo, redo |
| hold b | compare with the eq off |

## building it yourself

you'll need visual studio 2022 (or the build tools) with the c++ workload, cmake 3.24+ and ninja

```powershell
git clone --recursive https://github.com/erorndev/apogui.git
cmake --preset release
cmake --build --preset release
ctest --preset release
```

the exe ends up in `build\release\ApoGUI.exe`. if you cloned without `--recursive`, run `git submodule update --init --recursive` first

## honorable mention

none of this works without [equalizer apo](https://sourceforge.net/projects/equalizerapo/), and the headphone data comes from [autoeq](https://github.com/jaakkopasanen/AutoEq). i also use [yoga](https://github.com/facebook/yoga), [rapidyaml](https://github.com/biojppm/rapidyaml), [kiss fft](https://github.com/mborgerding/kissfft) and [catch2](https://github.com/catchorg/Catch2).
