# Monorax for VS Code / VSCodium

Editor support for `.rax` files:

- **File icon**: the Monorax logo next to every `.rax` file.
- **Syntax highlighting**: keywords, types, numbers, operators, `##`
  comments, function names after `cell`, and shape names (after `shape`,
  and `Point p` or `Point(x: 1)`). A `;` is shown as an error.
- **Orbit and Args stand out**: `Orbit` (a file's global variables) and
  `Args` (the program's command-line options) are shown in bold and in
  colors of their own (orange and teal by default), whatever the color
  theme.
- **Editing help**: `Ctrl+/` toggles a `##` comment, and brackets are closed
  and indented for you.
- **Live error checking**: the Monorax parser runs as you type, and its error
  is underlined in the editor and listed in the Problems panel
  (`Ctrl+Shift+M`). A file without errors shows the parser's warnings
  instead (such as a scroll that is opened but never used).

## Installing

From the top folder of Monorax:

```sh
editors/vscode/install.sh
```

It packs this folder and installs it in every VSCodium and VS Code it finds
(the Flatpak version of VSCodium too). It needs python3. Then reload the
window: `Ctrl+Shift+P` → **Developer: Reload Window**.

Run it again after changing a file in this folder: the editor uses a copy.

The checking is done by the Monorax parser, `build/parser`, which
`bin/monorax` builds the first time it compiles a program. **After changing a
file in `src/compiler/`, compile any program** so the editor doesn't keep
checking with the old one. The extension uses the first parser it finds:

1. the one in the setting `monorax.parserPath`: normally `build/parser` in
   the open folder;
2. the one of the `monorax` command in `~/.local/bin`, so programs in any
   folder are checked (see
   [Installing Monorax](../../docs/getting-started/install.md)).

## How the checking works

[`extension.js`](extension.js) writes the editor's current text to a
temporary file, runs `parser` on it, and reads the error from stderr:

```
[ERROR 1 - Expected }, Got end of file on ln 3]
```

The parser gives a line but no column, so the extension underlines the first
match of the `Got` token on that line (or the end of the line for `newline`
and `end of file`). The parser stops at its first error, so a file shows at
most one error at a time. A file that compiles may get warnings, one per
line:

```
[WARNING - scroll log is opened but never used: ... on ln 4]
```

Each becomes a warning on its whole line (a warning in a fetched file goes
on its `fetch` line, like an error).

## Settings

| Setting | Default | What it does |
|---|---|---|
| `monorax.parserPath` | `${workspaceFolder}/build/parser` | Which parser program to run (user settings only: a folder's own settings can't change it) |
| `monorax.checkWhileTyping` | `true` | Turn off to check only on open and save |
| `monorax.highlightOrbit` | `true` | Show `Orbit` and `Args` in bold and in their own colors |

Their colors are the theme colors `monorax.orbitForeground` and
`monorax.argsForeground`. To pick others, add them to your settings:

```json
"workbench.colorCustomizations": {
    "monorax.orbitForeground": "#40C4FF",
    "monorax.argsForeground": "#FF80AB"
}
```

## Files

| File | What it is |
|---|---|
| `package.json` | Tells the editor about the language, file extension, icon and settings |
| `install.sh` | Packs the extension and installs it in the editors it finds |
| `extension.js` | Runs the parser and shows its errors and warnings; colors `Orbit` and `Args` |
| `syntaxes/monorax.tmLanguage.json` | Highlighting rules. Keep the keywords in step with `KEYWORDS[]` in `src/compiler/lexer.c` |
| `language-configuration.json` | Comment style, brackets, indentation |
| `icons/monorax.svg` | File icon: the flat logo, cropped and with thicker lines so it shows at 16 px |
