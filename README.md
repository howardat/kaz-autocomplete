# KazType

A keyboard input method for macOS and Windows that lets you type Kazakh on a regular Russian
keyboard. Type `казакстан` and get `қазақстан`. A small neural network on your computer puts in
the Kazakh letters as you type. Nothing is sent over the internet.

| You type | It can become |
|---|---|
| к | к, қ |
| г | г, ғ |
| н | н, ң |
| о | о, ө |
| у | у, ұ, ү |
| а | а, ә |
| и | и, і |
| х | х, һ |

## Install

Download the installer for your system from
[Releases](https://github.com/howardat/kaz-autocomplete/releases/latest). To update, run a newer
installer over the old one.

### macOS 13 or newer

1. Download `KazType-<version>.pkg` and open it.
2. The installer is not notarized, so macOS blocks it the first time. Open
   **System Settings > Privacy & Security** and click **Open Anyway**.
3. The installer adds **Қазақша (KazType)** to the input menu. If it is missing, log out and
   back in.

To remove it, run `sudo rm -rf "/Library/Input Methods/KazType.app"`, then log out and back in.

### Windows 10 and 11

1. Download `KazType-Setup-<version>.exe` and run it. It asks for administrator rights.
2. It is not code-signed, so SmartScreen warns. Choose **More info > Run anyway**.
3. Press **Win+Space** and pick **Kazakh – KazType**.
4. Apps that were already open see it after you restart them.

To remove it, use **Settings > Apps**. x64 apps emulated on ARM64 are not supported.

## Use

1. Switch to KazType in the input menu (macOS) or with **Win+Space** (Windows).
2. Type with Russian letters. The current word is underlined and already converted.
3. **Space** or punctuation accepts the word. **Return** accepts it without a new line.
4. If KazType is unsure, it shows a list. Press **1–9** or **↑/↓** to pick another word.
   **Esc** keeps exactly what you typed.
5. When you pick a word other than the first one, KazType remembers it and offers it first next
   time. Your choices are saved in:
   - macOS: `~/Library/Application Support/KazType/user_dict.json`
   - Windows: `%APPDATA%\KazType\user_dict.tsv`

The KazType menu has two more items. On macOS, open the input menu. On Windows, right-click the
KazType icon in the taskbar, next to the clock.

- **Correct Typos**: when it is checked, a word KazType does not know is replaced with the
  closest known Kazakh word, so `казакстн` becomes `қазақстан`. The word you typed stays in the
  list. It is off by default.
- **Check for Updates**: KazType checks for a new version once a day. When there is one, the menu
  shows **Install KazType <version>**. Click it to download the installer to Downloads and open
  it. On Windows, the settings and the last check are kept in `HKCU\Software\KazType`.

Keys are read with the Russian layout you used before switching to KazType. If there is none,
it uses Russian – PC.

## How it works

Each typed word goes through a character-level BiLSTM tagger. For every ambiguous letter it
predicts which Kazakh letter it stands for, using the letters around it and the words before
it. The top candidates are shown, with your earlier choices ranked first. The model has the same
weights on both systems: Core ML on macOS, and plain C++ with int8 math on Windows.

## Repository layout

```
transliteration_rules.yaml  which Kazakh letters each Russian letter can become (source of truth)
ml/                         Python: dataset, training, evaluation, export to both platforms
macos/
  Sources/KazCore/          conversion, model, vocabulary, user dictionary (unit-tested)
  Sources/KazType/          the input method app (InputMethodKit): keys, candidates, input menu
  Resources/                exported model: KazTagger.mlpackage, vocab.json; words.txt for typos
  Tests/                    unit tests
windows/
  core/                     conversion, int8 model, user dictionary in portable C++ (unit-tested)
  tsf/                      Text Services Framework DLL: keys, candidate window, taskbar menu,
                            updates, registration
  Resources/kaztype.bin     exported model; words.txt comes from macos/Resources
  installer/                Inno Setup script
  tests/                    core tests
.github/workflows/          CI for both platforms, and releases on v* tags
```

## Build from source

### macOS

Needs only the Xcode Command Line Tools (`xcode-select --install`).

```sh
cd macos
make test       # unit tests
make install    # build, sign ad hoc, copy to ~/Library/Input Methods, register and enable
make pkg        # universal installer -> build/KazType-<version>.pkg
make uninstall
```

After `make install`, log out and back in if KazType does not appear.

### Windows

Needs Visual Studio 2022 with **Desktop development with C++**, and CMake. The installer also
needs Inno Setup 6.3+ (`winget install JRSoftware.InnoSetup`). In PowerShell:

```powershell
cd windows
.\build.ps1                                                  # x64, x86, arm64 + tests + installer -> dist\
powershell -ExecutionPolicy Bypass -File dist\install.ps1    # as administrator
powershell -ExecutionPolicy Bypass -File dist\uninstall.ps1
```

### The C++ core on any system

The Windows core and its tests also build on macOS and Linux, which is the quickest way to try a
change to the conversion logic:

```sh
cd windows && cmake -B build && cmake --build build && ctest --test-dir build
```

## Make changes

Both platforms have their own copy of the conversion code: `macos/Sources/KazCore/Converter.swift`
and `windows/core/Converter.cpp`. Keep them in step, and add a test on each side
(`macos/Tests/` and `windows/tests/core_tests.cpp`).

- **Always convert a word one way.** Add it to the `fixed` table at the top of both converters.
  For example, `"ия": "иә"` makes `ия` always become `иә`.
- **Change which letters a Russian letter can become.** Edit `transliteration_rules.yaml`, then
  retrain and export the model (below). The list order is the model's output, so changing it
  needs a new model.
- **Change keys, the candidate list or the input menu.** On macOS see
  `macos/Sources/KazType/InputController.swift`. On Windows see `windows/tsf/`.
- **Change the version.** macOS: `CFBundleShortVersionString` in `macos/Info.plist`.
  Windows: `ProductVersion` in `windows/tsf/KazType.rc`.

## Train the model

Needs [uv](https://docs.astral.sh/uv/). Training runs on Apple silicon (MPS).

```sh
uv run python -m ml.data           # ~150M characters from kz-transformers/multidomain-kazakh-dataset -> data/
uv run python -m ml.train          # train the tagger -> data/model.pt
uv run python -m ml.export         # -> macos/Resources/{KazTagger.mlpackage,vocab.json}
uv run python -m ml.eval --coreml  # accuracy and speed against the targets
uv run python -m ml.export_win     # -> windows/Resources/kaztype.bin, and checks its int8 accuracy
uv run python -m ml.wordlist       # known words for Correct Typos -> macos/Resources/words.txt
```

Targets: at least 97% top-1 and 99.5% top-3 word accuracy on held-out words with ambiguous
letters, under 10 ms per word, and a model under 5 MB.

## Release

Push a tag like `v0.1.3`. CI builds both installers and publishes them as a GitHub Release.

## Contribute

Issues and pull requests are welcome. Please run the tests for the platform you changed before
opening a pull request.

## License

[MIT](LICENSE)
